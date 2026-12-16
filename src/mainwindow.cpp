#include "mainwindow.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QCheckBox>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QGraphicsDropShadowEffect>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QKeySequenceEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QPainter>
#include <QPalette>
#include <QPlainTextEdit>
#include <QStyle>
#include <QStyleOptionGraphicsItem>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSessionManager>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QTextStream>
#include <QVBoxLayout>
#include <QWidget>

namespace {
QLabel *sectionTitle(const QString &text, QWidget *parent)
{
    auto *title = new QLabel(text, parent);
    title->setObjectName("sectionTitle");
    return title;
}

QFrame *card(QWidget *parent)
{
    auto *frame = new QFrame(parent);
    frame->setObjectName("card");
    frame->setFrameShape(QFrame::StyledPanel);
    auto *shadow = new QGraphicsDropShadowEffect(frame);
    shadow->setBlurRadius(18);
    shadow->setColor(QColor(0, 0, 0, 70));
    shadow->setOffset(0, 4);
    frame->setGraphicsEffect(shadow);
    return frame;
}

constexpr auto kDbusService = "org.phantom.VirtualDisplay";
constexpr auto kDbusPath = "/org/phantom/VirtualDisplay";
constexpr auto kResetAction = "resetDisplays";
const QStringList kResetActionId{kDbusService, kResetAction, "Phantom", "Reset Phantom displays"};

QString systemdQuote(const QString &value)
{
    QString quoted = value;
    quoted.replace("\\", "\\\\");
    quoted.replace("\"", "\\\"");
    quoted.replace("\n", "\\n");
    return "\"" + quoted + "\"";
}

QString shellQuote(const QString &value)
{
    QString quoted = value;
    quoted.replace("'", "'\"'\"'");
    return "'" + quoted + "'";
}

QString persistentUnitDirectory()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
        .filePath("systemd/user");
}

QString persistentUnitPath(const QString &unit)
{
    return QDir(persistentUnitDirectory()).filePath(unit + ".service");
}

QString persistentSettingsPrefix(const QString &output)
{
    return "displays/" + output + "/";
}

QString profileSettingsPrefix(const QString &profile)
{
    return "profiles/" + profile + "/";
}

bool validProfileName(const QString &profile)
{
    static const QRegularExpression validProfile("^[A-Za-z0-9 _-]{1,32}$");
    return validProfile.match(profile).hasMatch();
}

QString autostartPath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation))
        .filePath("autostart/org.phantom.VirtualDisplay.desktop");
}

QString processName(const QString &path)
{
    return QFileInfo(path).fileName().toLower();
}

bool processIsRunning(const QStringList &names, bool requireStreamingMarker = false)
{
    const QDir proc("/proc");
    const QStringList processIds = proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &processId : processIds) {
        bool numeric = false;
        processId.toLongLong(&numeric);
        if (!numeric) continue;

        QFile comm(proc.filePath(processId + "/comm"));
        if (!comm.open(QIODevice::ReadOnly)) continue;
        const QString commName = QString::fromUtf8(comm.readAll()).trimmed().toLower();

        QFile cmdline(proc.filePath(processId + "/cmdline"));
        if (!cmdline.open(QIODevice::ReadOnly)) continue;
        const QList<QByteArray> arguments = cmdline.readAll().split('\0');
        QStringList commandParts;
        for (const QByteArray &argument : arguments) {
            if (!argument.isEmpty()) commandParts << QString::fromUtf8(argument).toLower();
        }
        if (commandParts.isEmpty()) continue;

        const QString executable = processName(commandParts.constFirst());
        if (!requireStreamingMarker && (names.contains(commName) || names.contains(executable))) {
            return true;
        }

        if (requireStreamingMarker && commName.contains("steam") &&
            commandParts.join(' ').contains("streaming")) {
            return true;
        }
    }
    return false;
}

bool sunshineIsRunning()
{
    return processIsRunning({"sunshine"});
}

bool moonlightIsRunning()
{
    return processIsRunning({"moonlight", "moonlight-qt"});
}

bool steamRemotePlayIsRunning()
{
    return processIsRunning({"steam"}, true);
}

bool runSystemctl(const QStringList &arguments, QString *error)
{
    QProcess process;
    process.start("systemctl", QStringList{"--user"} + arguments);
    if (!process.waitForStarted(1500) || !process.waitForFinished(5000)) {
        process.kill();
        if (error) *error = "systemctl could not run or timed out.";
        return false;
    }
    if (process.exitCode() != 0) {
        if (error) *error = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
        return false;
    }
    return true;
}

class GlobalShortcutAdaptor final : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kglobalaccel.Component")
    Q_PROPERTY(QString friendlyName READ friendlyName)
    Q_PROPERTY(QString uniqueName READ uniqueName)

public:
    explicit GlobalShortcutAdaptor(QObject *parent) : QDBusAbstractAdaptor(parent) {}

    QString friendlyName() const
    {
        return "Phantom";
    }

    QString uniqueName() const
    {
        return kDbusService;
    }

public slots:
    void invokeShortcut(const QString &shortcut)
    {
        emit shortcutInvoked(shortcut);
    }

signals:
    void shortcutInvoked(const QString &shortcut);
};

class MonitorTile final : public QGraphicsRectItem
{
public:
    MonitorTile(const QRectF &rect, const QString &name, const QString &mode, bool enabled)
        : QGraphicsRectItem(rect), name_(name), mode_(mode), enabled_(enabled)
    {
        setData(0, name);
        setFlag(QGraphicsItem::ItemIsSelectable, true);
        setToolTip(name + "\n" + mode + (enabled ? "\nEnabled" : "\nDisabled"));
    }

    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override
    {
        Q_UNUSED(widget)
        const bool selected = option->state & QStyle::State_Selected;
        const QPalette colors = QApplication::palette();
        const QColor accent = colors.color(QPalette::Highlight);
        const QColor foreground = colors.color(enabled_ ? QPalette::Active : QPalette::Disabled,
                                               enabled_ ? QPalette::ButtonText : QPalette::Text);
        const QColor surface = colors.color(enabled_ ? QPalette::Button : QPalette::Window);
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(selected ? accent : colors.color(QPalette::Mid), selected ? 3 : 1.5));
        painter->setBrush(selected ? colors.color(QPalette::Highlight) : surface);
        painter->drawRoundedRect(rect(), 10, 10);

        const QRectF screen = rect().adjusted(8, 8, -8, -8);
        painter->setPen(QPen(selected ? accent : colors.color(QPalette::Mid), 1.5));
        painter->setBrush(selected ? colors.color(QPalette::Highlight) : colors.color(QPalette::Base));
        painter->drawRoundedRect(screen, 6, 6);

        const qreal textWidth = screen.width() - 16;
        QFont titleFont = painter->font();
        titleFont.setPointSizeF(10.5);
        titleFont.setBold(true);
        painter->setFont(titleFont);
        painter->setPen(selected ? colors.color(QPalette::HighlightedText) : foreground);
        const QString title = QFontMetrics(titleFont).elidedText(name_, Qt::ElideMiddle, qMax(1, int(textWidth)));
        painter->drawText(QRectF(screen.left() + 8, screen.top() + 10, textWidth, 26), Qt::AlignCenter, title);

        QFont detailFont = painter->font();
        detailFont.setPointSizeF(9.5);
        detailFont.setBold(false);
        painter->setFont(detailFont);
        const QString detail = QFontMetrics(detailFont).elidedText(mode_, Qt::ElideRight, qMax(1, int(textWidth)));
        painter->drawText(QRectF(screen.left() + 8, screen.top() + 38, textWidth, 24), Qt::AlignCenter, detail);
    }

private:
    QString name_;
    QString mode_;
    bool enabled_ = false;
};

QString outputCategory(const QString &name)
{
    if (name.startsWith("Virtual-Phantom-")) return "Phantom-managed";
    if (name.startsWith("Virtual-") || name.startsWith("Meta-")) return "Other virtual";
    return "Physical";
}
}

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle("Phantom — Virtual Displays");
    setMinimumSize(820, 640);
    resize(1080, 760);

    auto *central = new QWidget(this);
    central->setObjectName("appBackground");
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(18, 12, 18, 12);
    root->setSpacing(10);

    auto *header = new QVBoxLayout;
    header->setSpacing(2);
    auto *titleBlock = new QVBoxLayout;
    auto *title = new QLabel("Phantom", central);
    title->setObjectName("appTitle");
    title->setAlignment(Qt::AlignCenter);
    auto *subtitle = new QLabel("Virtual displays for KDE Plasma", central);
    subtitle->setObjectName("appSubtitle");
    subtitle->setAlignment(Qt::AlignCenter);
    titleBlock->addWidget(title);
    titleBlock->addWidget(subtitle);
    titleBlock->setSpacing(0);
    header->addLayout(titleBlock);
    auto *headerActions = new QHBoxLayout;
    headerActions->addStretch();
    auto *settingsButton = new QPushButton("Settings", central);
    settingsButton->setObjectName("secondaryButton");
    auto *diagnosticsButton = new QPushButton("Diagnostics", central);
    diagnosticsButton->setObjectName("secondaryButton");
    headerActions->addWidget(diagnosticsButton);
    headerActions->addWidget(settingsButton);
    headerActions->addStretch();
    header->addLayout(headerActions);
    root->addLayout(header);

    auto *scrollArea = new QScrollArea(central);
    scrollArea->setObjectName("pageScrollArea");
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    auto *page = new QWidget(scrollArea);
    page->setObjectName("pageContent");
    page->setMaximumWidth(1100);
    auto *content = new QHBoxLayout(page);
    content->setContentsMargins(6, 8, 6, 12);
    content->setSpacing(16);
    auto *leftColumn = new QVBoxLayout;
    leftColumn->setSpacing(14);
    auto *rightColumn = new QVBoxLayout;
    rightColumn->setSpacing(14);
    scrollArea->setWidget(page);
    root->addWidget(scrollArea, 1);

    auto *configurationCard = card(page);
    configurationCard->setObjectName("configurationCard");
    auto *configurationLayout = new QVBoxLayout(configurationCard);
    configurationLayout->setContentsMargins(18, 16, 18, 16);
    configurationLayout->setSpacing(10);
    configurationLayout->addWidget(sectionTitle("Create a virtual display", configurationCard));
    auto *configurationSubtitle = new QLabel(
        "Set a name, mode, refresh rate, and optional VNC password.", configurationCard);
    configurationSubtitle->setObjectName("sectionSubtitle");
    configurationSubtitle->setWordWrap(true);
    configurationLayout->addWidget(configurationSubtitle);

    auto *form = new QFormLayout;
    form->setContentsMargins(0, 4, 0, 0);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    form->setRowWrapPolicy(QFormLayout::DontWrapRows);
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(8);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    nameEdit_ = new QLineEdit("Stream", configurationCard);
    nameEdit_->setMaxLength(32);
    nameEdit_->setToolTip("Letters, numbers, hyphens, and underscores only.");
    passwordEdit_ = new QLineEdit(configurationCard);
    passwordEdit_->setEchoMode(QLineEdit::Password);
    passwordEdit_->setPlaceholderText("Optional");
    passwordEdit_->setToolTip("Passed to krfb-virtualmonitor as --password.");
    resolutionBox_ = new QComboBox(configurationCard);
    resolutionBox_->setEditable(true);
    resolutionBox_->addItems({"1920x1080", "2560x1440", "3840x2160", "1280x720", "1600x900"});
    refreshBox_ = new QComboBox(configurationCard);
    refreshBox_->setEditable(true);
    refreshBox_->addItems({"60", "75", "90", "120", "144", "165", "240"});
    form->addRow("Display name", nameEdit_);
    form->addRow("VNC password", passwordEdit_);
    form->addRow("Resolution", resolutionBox_);
    form->addRow("Refresh rate (Hz)", refreshBox_);
    configurationLayout->addLayout(form);
    leftColumn->addWidget(configurationCard);

    auto *profilesCard = card(page);
    profilesCard->setObjectName("profilesCard");
    auto *profilesLayout = new QVBoxLayout(profilesCard);
    profilesLayout->setContentsMargins(18, 16, 18, 16);
    profilesLayout->setSpacing(8);
    profilesLayout->addWidget(sectionTitle("Profiles", profilesCard));
    profileBox_ = new QComboBox(profilesCard);
    profileBox_->setEditable(true);
    profileBox_->setInsertPolicy(QComboBox::NoInsert);
    profileStartOnLogin_ = new QCheckBox("Start this profile on login", profilesCard);
    auto *profileActions = new QHBoxLayout;
    auto *saveProfileButton = new QPushButton("Save", profilesCard);
    saveProfileButton->setObjectName("secondaryButton");
    auto *startProfileButton = new QPushButton("Start", profilesCard);
    startProfileButton->setObjectName("primaryButton");
    auto *deleteProfileButton = new QPushButton("Delete", profilesCard);
    deleteProfileButton->setObjectName("dangerButton");
    profileActions->addWidget(saveProfileButton);
    profileActions->addWidget(startProfileButton);
    profileActions->addWidget(deleteProfileButton);
    auto *profileForm = new QFormLayout;
    profileForm->setContentsMargins(0, 0, 0, 0);
    profileForm->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    profileForm->setRowWrapPolicy(QFormLayout::DontWrapRows);
    profileForm->setHorizontalSpacing(12);
    profileForm->setVerticalSpacing(8);
    profileForm->addRow("Profile", profileBox_);
    profileForm->addRow("", profileStartOnLogin_);
    profileForm->addRow("", profileActions);
    profilesLayout->addLayout(profileForm);
    leftColumn->addWidget(profilesCard);

    auto *actionsCard = card(page);
    actionsCard->setObjectName("actionsCard");
    auto *actionsLayout = new QHBoxLayout(actionsCard);
    actionsLayout->setContentsMargins(12, 10, 12, 10);
    actionsLayout->setSpacing(10);
    startButton_ = new QPushButton("Create display", actionsCard);
    startButton_->setObjectName("primaryButton");
    stopButton_ = new QPushButton("Stop selected", actionsCard);
    stopButton_->setObjectName("dangerButton");
    actionsLayout->addWidget(startButton_, 1);
    actionsLayout->addWidget(stopButton_, 1);
    leftColumn->addWidget(actionsCard);
    leftColumn->addStretch();

    outputsList_ = new QListWidget(central);
    outputsList_->setToolTip("KScreen outputs currently visible to the compositor.");
    outputsList_->hide();
    auto *displayCard = card(page);
    displayCard->setObjectName("displayCard");
    auto *displayLayout = new QVBoxLayout(displayCard);
    displayLayout->setContentsMargins(18, 16, 18, 16);
    displayLayout->setSpacing(10);
    auto *displayHeader = new QHBoxLayout;
    auto *displayTitleBlock = new QVBoxLayout;
    displayTitleBlock->addWidget(sectionTitle("Display layout", displayCard));
    auto *displaySubtitle = new QLabel(
        "Phantom-managed, other virtual, and physical outputs. Select a display to manage it.", displayCard);
    displaySubtitle->setObjectName("sectionSubtitle");
    displaySubtitle->setWordWrap(true);
    displayTitleBlock->addWidget(displaySubtitle);
    displayTitleBlock->setSpacing(2);
    auto *refreshButton = new QPushButton("Refresh", displayCard);
    refreshButton->setObjectName("secondaryButton");
    displayHeader->addLayout(displayTitleBlock);
    displayHeader->addStretch();
    displayHeader->addWidget(refreshButton);
    displayLayout->addLayout(displayHeader);

    displayScene_ = new QGraphicsScene(this);
    displayMap_ = new QGraphicsView(displayScene_, displayCard);
    displayMap_->setObjectName("displayCanvas");
    displayMap_->setMinimumHeight(230);
    displayMap_->setRenderHint(QPainter::Antialiasing);
    displayMap_->setFrameShape(QFrame::NoFrame);
    displayMap_->setAlignment(Qt::AlignCenter);
    displayLayout->addWidget(displayMap_, 1);
    displayLayout->addWidget(outputsList_, 1);
    rightColumn->addWidget(displayCard);

    auto *safetyCard = card(page);
    safetyCard->setObjectName("safetyCard");
    auto *safetyLayout = new QVBoxLayout(safetyCard);
    safetyLayout->setContentsMargins(18, 16, 18, 16);
    safetyLayout->setSpacing(8);
    safetyLayout->addWidget(sectionTitle("Display safety", safetyCard));
    safetyLayout->addWidget(new QLabel("Profile assigned to selected display", safetyCard));
    displayProfileBox_ = new QComboBox(safetyCard);
    displayProfileBox_->setToolTip(
        "Associate a saved profile with this display. The assigned profile is shown on its display tile.");
    auto *assignLayout = new QHBoxLayout;
    assignLayout->addWidget(displayProfileBox_, 1);
    assignProfileButton_ = new QPushButton("Assign", safetyCard);
    assignProfileButton_->setObjectName("secondaryButton");
    assignLayout->addWidget(assignProfileButton_);
    safetyLayout->addLayout(assignLayout);
    disableOtherDisplays_ = new QCheckBox("Disable other displays", safetyCard);
    disableOtherDisplays_->setToolTip("Keep the selected output enabled and disable the other enabled outputs. Confirm within the configured timeout or the previous display setup is restored.");
    safetyLayout->addWidget(disableOtherDisplays_);
    startOnLogin_ = new QCheckBox("Start selected display at boot", safetyCard);
    startOnLogin_->setToolTip("Create an enabled user-systemd service so this Phantom virtual display starts automatically at boot.");
    safetyLayout->addWidget(startOnLogin_);
    rightColumn->addWidget(safetyCard);
    rightColumn->addStretch();
    content->addLayout(leftColumn, 5);
    content->addLayout(rightColumn, 6);

    statusLabel_ = new QLabel("Ready", central);
    statusLabel_->setObjectName("statusLabel");
    statusLabel_->setWordWrap(true);
    statusLabel_->setMinimumHeight(42);
    root->addWidget(statusLabel_);
    setCentralWidget(central);

    QPalette palette = QApplication::palette();
    palette.setColor(QPalette::Window, QColor("#121318"));
    palette.setColor(QPalette::WindowText, QColor("#e6e1e9"));
    palette.setColor(QPalette::Base, QColor("#1b1b22"));
    palette.setColor(QPalette::AlternateBase, QColor("#25242c"));
    palette.setColor(QPalette::Text, QColor("#e6e1e9"));
    palette.setColor(QPalette::Button, QColor("#302e37"));
    palette.setColor(QPalette::ButtonText, QColor("#e6e1e9"));
    palette.setColor(QPalette::Highlight, QColor("#d0bcff"));
    palette.setColor(QPalette::HighlightedText, QColor("#381e72"));
    palette.setColor(QPalette::Mid, QColor("#49454f"));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#938f99"));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor("#938f99"));
    QApplication::setPalette(palette);

    qApp->setStyleSheet(
        "QWidget { color: #e6e1e9; font-family: 'Noto Sans', 'DejaVu Sans'; font-size: 13px; }"
        "QWidget#appBackground { background: #121318; }"
        "QWidget#pageContent { background: transparent; }"
        "QScrollArea#pageScrollArea { background: transparent; border: none; }"
        "QLabel#appTitle { font-size: 29px; font-weight: 750; color: #f2ecf4; }"
        "QLabel#appSubtitle, QLabel#sectionSubtitle { color: #c9c3cf; font-size: 12px; }"
        "QFrame#card { background: #1b1b22; border: 1px solid #35343d; border-radius: 22px; }"
        "QFrame#configurationCard { background: #211d2b; border-color: #403650; }"
        "QFrame#profilesCard { background: #1c2028; border-color: #343c48; }"
        "QFrame#actionsCard { background: #242019; border-color: #49402f; }"
        "QFrame#displayCard { background: #1a2028; border-color: #343e4a; }"
        "QFrame#safetyCard { background: #241d25; border-color: #493743; }"
        "QLabel#sectionTitle { color: #f2ecf4; font-size: 18px; font-weight: 700; }"
        "QFrame#divider { color: #49454f; min-height: 1px; max-height: 1px; }"
        "QLineEdit, QComboBox, QKeySequenceEdit { background: #25242c; color: #e6e1e9;"
        "border: 1px solid #49454f; border-radius: 12px; padding: 8px 12px; min-height: 22px; }"
        "QLineEdit:hover, QComboBox:hover, QKeySequenceEdit:hover { border-color: #938f99; }"
        "QLineEdit:focus, QComboBox:focus, QKeySequenceEdit:focus { border: 2px solid #d0bcff; }"
        "QComboBox::drop-down { border: none; width: 32px; }"
        "QComboBox QAbstractItemView { background: #25242c; color: #e6e1e9;"
        "selection-background-color: #4f378b; selection-color: #f2ecf4;"
        "border: 1px solid #49454f; border-radius: 12px; padding: 6px; }"
        "QPushButton { background: transparent; color: #d0bcff; border: none;"
        "border-radius: 20px; padding: 9px 16px; min-height: 20px; font-weight: 650; }"
        "QPushButton:hover { background: #302e37; }"
        "QPushButton:pressed { background: #3a3546; }"
        "QPushButton:disabled { color: #79747e; background: #25242c; }"
        "QPushButton#primaryButton { background: #d0bcff; color: #381e72; }"
        "QPushButton#primaryButton:hover { background: #dfd0ff; }"
        "QPushButton#primaryButton:pressed { background: #bca4f2; }"
        "QPushButton#secondaryButton { background: #332d41; color: #eaddff; }"
        "QPushButton#secondaryButton:hover { background: #40384f; }"
        "QPushButton#dangerButton { background: #690005; color: #ffdad6; }"
        "QPushButton#dangerButton:hover { background: #850b12; }"
        "QCheckBox { spacing: 10px; color: #e6e1e9; font-weight: 550; }"
        "QCheckBox::indicator { width: 18px; height: 18px; border: 2px solid #938f99;"
        "border-radius: 6px; background: #25242c; }"
        "QCheckBox::indicator:hover { border-color: #d0bcff; }"
        "QCheckBox::indicator:checked { background: #d0bcff; border-color: #d0bcff; }"
        "QCheckBox::indicator:disabled { background: #25242c; border-color: #49454f; }"
        "QGraphicsView#displayCanvas { background: #15171c; border: 1px solid #343e4a;"
        "border-radius: 18px; }"
        "QListWidget { background: #15171c; border: 1px solid #343e4a;"
        "border-radius: 18px; padding: 8px; }"
        "QListWidget::item { border-radius: 10px; padding: 8px; }"
        "QListWidget::item:selected { background: #343e4a; color: #e6e1e9; }"
        "QLabel#statusLabel { background: #332d41; border: 1px solid #4f378b; border-radius: 20px;"
        "padding: 13px 18px; color: #eaddff; font-weight: 600; }"
        "QLabel#statusLabel[error=\"true\"] { background: #690005; border-color: #93000a; color: #ffdad6; }"
        "QDialog { background: #121318; }"
        "QDialog QLabel { color: #e6e1e9; }"
        "QPlainTextEdit { background: #1b1b22; border: 1px solid #35343d; border-radius: 16px;"
        "padding: 12px; color: #e6e1e9; selection-background-color: #4f378b; }"
        "QMenu { background: #1b1b22; border: 1px solid #35343d; border-radius: 16px; padding: 8px; }"
        "QMenu::item { padding: 9px 28px 9px 14px; border-radius: 9px; }"
        "QMenu::item:selected { background: #332d41; color: #eaddff; }"
        "QScrollBar:vertical { background: #121318; width: 12px; margin: 4px; }"
        "QScrollBar::handle:vertical { background: #49454f; border-radius: 5px; min-height: 30px; }"
        "QScrollBar::handle:vertical:hover { background: #79747e; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
        "QToolTip { background: #302d35; color: #f2ecf4; border: 1px solid #49454f;"
        "border-radius: 8px; padding: 7px 10px; }");

    modeTimer_ = new QTimer(this);
    modeTimer_->setInterval(750);
    streamingTimer_ = new QTimer(this);
    streamingTimer_->setInterval(2000);
    safetyTimer_ = new QTimer(this);
    safetyTimer_->setInterval(5000);
    connect(safetyTimer_, &QTimer::timeout, this, &MainWindow::checkOutputSafety);
    connect(startButton_, &QPushButton::clicked, this, [this] {
        pendingDisableOtherDisplays_ = false;
        startDisplay();
    });
    connect(stopButton_, &QPushButton::clicked, this, &MainWindow::stopDisplay);
    connect(refreshButton, &QPushButton::clicked, this, &MainWindow::refreshOutputs);
    connect(settingsButton, &QPushButton::clicked, this, &MainWindow::showSettings);
    connect(diagnosticsButton, &QPushButton::clicked, this, &MainWindow::showDiagnostics);

    trayMenu_ = new QMenu(this);
    auto *showAction = trayMenu_->addAction("Show Phantom");
    auto *createAction = trayMenu_->addAction("Create display");
    auto *stopAction = trayMenu_->addAction("Stop selected");
    auto *resetAction = trayMenu_->addAction("Restore physical displays");
    trayMenu_->addSeparator();
    profileMenu_ = trayMenu_->addMenu("Profiles");
    trayMenu_->addSeparator();
    auto *diagnosticsAction = trayMenu_->addAction("Diagnostics");
    auto *settingsAction = trayMenu_->addAction("Settings");
    auto *quitAction = trayMenu_->addAction("Quit");
    connect(showAction, &QAction::triggered, this, &MainWindow::showWindow);
    connect(createAction, &QAction::triggered, this, [this] {
        pendingDisableOtherDisplays_ = false;
        startDisplay();
    });
    connect(stopAction, &QAction::triggered, this, &MainWindow::stopDisplay);
    connect(resetAction, &QAction::triggered, this, &MainWindow::resetDisplays);
    connect(diagnosticsAction, &QAction::triggered, this, &MainWindow::showDiagnostics);
    connect(settingsAction, &QAction::triggered, this, &MainWindow::showSettings);
    connect(quitAction, &QAction::triggered, qApp, &QCoreApplication::quit);
    connect(saveProfileButton, &QPushButton::clicked, this, &MainWindow::saveProfile);
    connect(assignProfileButton_, &QPushButton::clicked, this, [this] {
        const QString output = selectedOutputName();
        if (!output.startsWith("Virtual-Phantom-")) {
            setStatus("Select a Phantom-managed virtual display to assign a profile.", true);
            return;
        }
        const QString profile = displayProfileBox_->currentData().toString();
        QSettings settings;
        const QString key = persistentSettingsPrefix(output) + "profile";
        if (profile.isEmpty()) settings.remove(key);
        else settings.setValue(key, profile);
        settings.sync();
        if (settings.status() != QSettings::NoError) {
            setStatus("Could not save the display's assigned profile.", true);
            return;
        }
        setStatus(profile.isEmpty()
                      ? "Removed the profile assignment from " + output + "."
                      : "Assigned profile " + profile + " to " + output + ".");
    });
    connect(startProfileButton, &QPushButton::clicked, this, [this] {
        startProfile(profileBox_->currentText().trimmed());
    });
    connect(deleteProfileButton, &QPushButton::clicked, this, &MainWindow::deleteProfile);
    connect(profileBox_, qOverload<int>(&QComboBox::activated), this, [this](int index) {
        loadProfile(profileBox_->itemText(index));
    });

    trayIcon_ = new QSystemTrayIcon(QApplication::windowIcon(), this);
    trayIcon_->setToolTip("Phantom — Virtual Displays");
    trayIcon_->setContextMenu(trayMenu_);
    connect(trayIcon_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::DoubleClick || reason == QSystemTrayIcon::Trigger) {
            showWindow();
        }
    });
    trayIcon_->show();

    auto *shortcutAdaptor = new GlobalShortcutAdaptor(this);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.registerService(kDbusService) && bus.registerObject(kDbusPath, this, QDBusConnection::ExportAdaptors)) {
        connect(shortcutAdaptor, &GlobalShortcutAdaptor::shortcutInvoked, this, [this](const QString &shortcut) {
            if (shortcut == kResetAction) resetDisplays();
        });
    } else {
        qWarning("Could not register the Phantom DBus service: %s", qPrintable(bus.lastError().message()));
        notifyUser("Phantom shortcut unavailable",
                   "The reset shortcut service could not be registered: " + bus.lastError().message(), true);
    }

    QSettings settings;
    resetShortcut_ = QKeySequence(settings.value("shortcuts/resetDisplays", "Ctrl+Alt+R").toString());
    QString shortcutError;
    if (!resetShortcut_.isEmpty() && !registerGlobalShortcut(resetShortcut_, &shortcutError)) {
        qWarning("Could not register the display reset shortcut: %s", qPrintable(shortcutError));
        notifyUser("Phantom shortcut unavailable", shortcutError, true);
    }
    if (settings.value("safety/recoveryPending", false).toBool()) {
        previouslyEnabledOutputs_ = settings.value("safety/previousEnabledOutputs").toStringList();
        safetyTargetOutput_ = settings.value("safety/targetOutput").toString();
        if (!previouslyEnabledOutputs_.isEmpty() && !safetyTargetOutput_.isEmpty()) {
            disabledPhysicalOutput_ = true;
            const int timeout = qBound(10, settings.value("safety/recoveryTimeoutSeconds", 30).toInt(), 120);
            safetyRecoveryGraceUntilMs_ = QDateTime::currentMSecsSinceEpoch() + timeout * 1000LL;
            safetyTimer_->start();
        } else {
            clearSafetyRecoveryState();
        }
    }

    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        QString error;
        if (!restorePhysicalDisplays(&error)) {
            qWarning("Could not restore physical displays before Phantom exited: %s",
                     qPrintable(error));
        }
    });
    connect(qApp, &QGuiApplication::commitDataRequest, this, [this](QSessionManager &) {
        QString error;
        if (!restorePhysicalDisplays(&error)) {
            qWarning("Could not restore physical displays before session shutdown: %s",
                     qPrintable(error));
        }
    });
    connect(disableOtherDisplays_, &QCheckBox::toggled, this, [this](bool enabled) {
        const QString selected = selectedOutputName();
        if (selected.isEmpty()) {
            disableOtherDisplays_->blockSignals(true);
            disableOtherDisplays_->setChecked(false);
            disableOtherDisplays_->blockSignals(false);
            setStatus("Select an output first.", true);
            return;
        }
        QString error;
        if (!setOnlySelectedOutput(selected, enabled, &error)) {
            disableOtherDisplays_->blockSignals(true);
            disableOtherDisplays_->setChecked(!enabled);
            disableOtherDisplays_->blockSignals(false);
            setStatus("Could not change the display configuration: " + error, true);
            notifyUser("Display change failed", error, true);
            return;
        }
        if (enabled && disabledPhysicalOutput_) {
            QMessageBox confirmation(this);
            confirmation.setIcon(QMessageBox::Warning);
            confirmation.setWindowTitle("Confirm display change");
            QAbstractButton *keepChanges = confirmation.addButton("Keep changes", QMessageBox::AcceptRole);
            QAbstractButton *restoreDisplays = confirmation.addButton("Re-enable displays", QMessageBox::RejectRole);
            confirmation.setDefaultButton(qobject_cast<QPushButton *>(restoreDisplays));
            confirmation.setEscapeButton(restoreDisplays);
            int secondsRemaining = 30;
            auto updateConfirmationText = [&confirmation, &selected, &secondsRemaining] {
                confirmation.setText(QString("Can you still see %1? Confirm within %2 seconds to keep this display setup. Otherwise, the previous displays will be restored.")
                                         .arg(selected).arg(secondsRemaining));
            };
            QSettings settings;
            secondsRemaining = qBound(10, settings.value("safety/recoveryTimeoutSeconds", 30).toInt(), 120);
            updateConfirmationText();
            notifyUser("Confirm display change",
                       QString("Confirm within %1 seconds or the previous displays will be restored.")
                           .arg(secondsRemaining));
            QTimer confirmationTimer;
            confirmationTimer.setInterval(1000);
            connect(&confirmationTimer, &QTimer::timeout, &confirmation, [&] {
                if (--secondsRemaining <= 0) {
                    confirmation.done(0);
                    return;
                }
                updateConfirmationText();
                if (secondsRemaining == 10) {
                    notifyUser("Display change confirmation",
                               "10 seconds remain to keep the new display setup.", true);
                }
            });
            confirmationTimer.start();
            confirmation.exec();
            confirmationTimer.stop();
            if (confirmation.clickedButton() != keepChanges) {
                QString restoreError;
                const bool restored = setOnlySelectedOutput({}, false, &restoreError);
                disableOtherDisplays_->blockSignals(true);
                disableOtherDisplays_->setChecked(false);
                disableOtherDisplays_->blockSignals(false);
                setStatus(restored ? "No confirmation received. Previously enabled displays were restored."
                                   : "Could not restore the previous display setup: " + restoreError,
                          !restored);
                if (restored) {
                    notifyUser("Physical displays restored",
                               "The display change was not confirmed; previous outputs are active again.");
                } else {
                    notifyUser("Display recovery failed", restoreError, true);
                }
                refreshOutputs();
                return;
            }
        }
        setStatus(enabled ? "Showing only " + selected + "." : "Restored previously enabled displays.");
        if (enabled) {
            notifyUser("Display setup changed", "Showing only " + selected + ".");
        } else {
            notifyUser("Displays restored", "Previously enabled displays are active again.");
        }
        refreshOutputs();
    });
    connect(startOnLogin_, &QCheckBox::toggled, this, [this](bool enabled) {
        const QString selected = selectedOutputName();
        if (selected.isEmpty()) {
            pendingPersistence_ = enabled;
            return;
        }
        if (!selected.startsWith("Virtual-Phantom-")) {
            startOnLogin_->blockSignals(true);
            startOnLogin_->setChecked(false);
            startOnLogin_->blockSignals(false);
            setStatus("Select a Phantom virtual display to configure startup.", true);
            return;
        }
        QString error;
        if (!setPersistentOutput(selected, enabled, &error)) {
            startOnLogin_->blockSignals(true);
            startOnLogin_->setChecked(!enabled);
            startOnLogin_->blockSignals(false);
            setStatus(error, true);
            return;
        }
        setStatus(error.isEmpty()
                      ? (enabled ? "Enabled startup for " + selected + "."
                                 : "Disabled startup for " + selected + ".")
                      : error,
                  !error.isEmpty());
    });
    connect(displayScene_, &QGraphicsScene::selectionChanged, this, [this] {
        const QString selected = selectedOutputName();
        if (!selected.isEmpty()) setStatus("Selected " + selected + ".");
        updatePersistenceToggle();
        updateDisplayProfileControl();
        updateTrayActions();
    });
    connect(modeTimer_, &QTimer::timeout, this, [this] {
        QString error;
        const QString custom = QString("output.%1.addCustomMode.%2.%3.%4.full")
                                   .arg(pendingOutput_).arg(pendingWidth_).arg(pendingHeight_)
                                   .arg(pendingRefresh_ * 1000);
        if (runKScreenDoctor({custom}, &error)) {
            const QString mode = QString("output.%1.mode.%2@%3")
                                     .arg(pendingOutput_).arg(pendingMode_).arg(pendingRefresh_);
            if (!runKScreenDoctor({mode}, &error)) {
                modeTimer_->stop();
                setStatus("Display created, but the requested mode could not be selected: " + error, true);
                notifyUser("Virtual display setup failed", error, true);
                refreshProfiles();
                refreshOutputs();
                return;
            }
            modeTimer_->stop();
            setStatus(QString("Created %1 at %2 @ %3 Hz.").arg(pendingOutput_, pendingMode_).arg(pendingRefresh_));
            notifyUser("Virtual display created",
                       QString("%1 is ready at %2 @ %3 Hz.").arg(pendingOutput_, pendingMode_).arg(pendingRefresh_));
            refreshOutputs();
            if (streamingStopRequested_) {
                stopStreamingDisplay();
                return;
            }
            confirmCreatedDisplay();
            return;
        }
        if (++modeAttempts_ >= 12) {
            modeTimer_->stop();
            setStatus("Display started, but KWin did not expose it in time. Refresh the list and retry the mode if needed. " + error, true);
            notifyUser("Virtual display setup failed",
                       "KWin did not expose the new display in time. " + error, true);
            refreshOutputs();
            refreshProfiles();
            if (streamingStopRequested_) stopStreamingDisplay();
        }

    });
    connect(streamingTimer_, &QTimer::timeout, this, &MainWindow::updateStreamingIntegration);
    refreshOutputs();
    updateStreamingIntegration();
    QTimer::singleShot(0, this, [this] {
        QStringList issues;
        diagnosticsReport(&issues, false);
        if (!issues.isEmpty()) {
            setStatus(QString("Startup checks found %1 issue(s). Open Diagnostics for details.")
                          .arg(issues.size()), true);
        }
    });
}

bool MainWindow::startsMinimized() const
{
    QSettings settings;
    return settings.value("startup/minimized", false).toBool();
}

QStringList MainWindow::profileNames()
{
    QSettings settings;
    settings.beginGroup("profiles");
    QStringList profiles = settings.childGroups();
    settings.endGroup();
    profiles.sort(Qt::CaseInsensitive);
    return profiles;
}

void MainWindow::refreshProfiles()
{
    const QString previous = profileBox_->currentText();
    profileBox_->clear();
    profileBox_->addItems(profileNames());
    const int previousIndex = profileBox_->findText(previous);
    if (previousIndex >= 0) {
        profileBox_->setCurrentIndex(previousIndex);
    } else {
        QSettings settings;
        const QString lastUsed = settings.value("profiles/lastUsed").toString();
        const int lastUsedIndex = profileBox_->findText(lastUsed);
        if (lastUsedIndex >= 0) profileBox_->setCurrentIndex(lastUsedIndex);
    }
    if (profileBox_->count() > 0) loadProfile(profileBox_->currentText());
    updateProfileTrayMenu();
    updateDisplayProfileControl();
}

void MainWindow::saveProfile()
{
    const QString profile = profileBox_->currentText().trimmed();
    if (!validProfileName(profile)) {
        setStatus("Enter a profile name using letters, numbers, spaces, hyphens, or underscores.", true);
        return;
    }
    const auto resolution = QRegularExpression("^(\\d{3,5})x(\\d{3,5})$")
                                .match(resolutionBox_->currentText().trimmed());
    static const QRegularExpression validName("^[A-Za-z0-9_-]{1,32}$");
    bool refreshOk = false;
    const int refresh = refreshBox_->currentText().trimmed().toInt(&refreshOk);
    if (!validName.match(nameEdit_->text().trimmed()).hasMatch() ||
        !resolution.hasMatch() || !refreshOk || refresh < 24 || refresh > 360) {
        setStatus("Enter a valid display name, resolution, and refresh rate before saving the profile.", true);
        return;
    }

    QSettings settings;
    const QString prefix = profileSettingsPrefix(profile);
    settings.setValue(prefix + "name", nameEdit_->text().trimmed());
    settings.setValue(prefix + "resolution", resolutionBox_->currentText().trimmed());
    settings.setValue(prefix + "refresh", refresh);
    settings.setValue(prefix + "password", passwordEdit_->text());
    settings.setValue(prefix + "startOnLogin", profileStartOnLogin_->isChecked());
    settings.setValue(prefix + "disableOtherDisplays", disableOtherDisplays_->isChecked());
    settings.setValue("profiles/lastUsed", profile);
    settings.sync();
    QFile settingsFile(settings.fileName());
    if (!settingsFile.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        setStatus("Could not secure the saved profile.", true);
        return;
    }

    if (profileStartOnLogin_->isChecked()) {
        QString error;
        settings.setValue("startup/profile", profile);
        settings.sync();
        setAutostartEnabled(true, &error);
        if (!error.isEmpty()) {
            setStatus("Profile saved, but login startup could not be enabled: " + error, true);
            return;
        }
    } else if (settings.value("startup/profile").toString() == profile) {
        settings.remove("startup/profile");
        settings.sync();
    }

    refreshProfiles();
    setStatus("Saved profile " + profile + ".");
}

void MainWindow::loadProfile(const QString &profile)
{
    if (!validProfileName(profile)) return;
    QSettings settings;
    const QString prefix = profileSettingsPrefix(profile);
    if (!settings.contains(prefix + "resolution")) return;

    nameEdit_->setText(settings.value(prefix + "name").toString());
    resolutionBox_->setCurrentText(settings.value(prefix + "resolution").toString());
    refreshBox_->setCurrentText(settings.value(prefix + "refresh").toString());
    passwordEdit_->setText(settings.value(prefix + "password").toString());
    profileStartOnLogin_->setChecked(settings.value(prefix + "startOnLogin", false).toBool());
    pendingDisableOtherDisplays_ = settings.value(prefix + "disableOtherDisplays", false).toBool();
    settings.setValue("profiles/lastUsed", profile);
    settings.sync();
    setStatus("Loaded profile " + profile + ".");
}

void MainWindow::deleteProfile()
{
    const QString profile = profileBox_->currentText().trimmed();
    if (!validProfileName(profile)) {
        setStatus("Select a valid profile to delete.", true);
        return;
    }
    if (QMessageBox::question(this, "Delete profile",
                              "Delete profile " + profile + "?",
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    QSettings settings;
    settings.remove(profileSettingsPrefix(profile));
    if (settings.value("startup/profile").toString() == profile) {
        settings.remove("startup/profile");
    }
    if (settings.value("profiles/lastUsed").toString() == profile) {
        settings.remove("profiles/lastUsed");
    }
    settings.beginGroup("displays");
    const QStringList displayGroups = settings.childGroups();
    settings.endGroup();
    for (const QString &output : displayGroups) {
        const QString assignmentKey = persistentSettingsPrefix(output) + "profile";
        if (settings.value(assignmentKey).toString() == profile) settings.remove(assignmentKey);
    }
    settings.sync();
    refreshProfiles();
    setStatus("Deleted profile " + profile + ".");
}

void MainWindow::startProfile(const QString &profile)
{
    if (!validProfileName(profile) || !profileNames().contains(profile)) {
        setStatus("Select a valid profile to start.", true);
        return;
    }
    loadProfile(profile);
    pendingDisableOtherDisplays_ = QSettings().value(
        profileSettingsPrefix(profile) + "disableOtherDisplays", false).toBool();
    pendingPersistence_ = profileStartOnLogin_->isChecked();
    persistenceConfiguredForNextStart_ = true;
    startDisplay();
}

void MainWindow::updateProfileTrayMenu()
{
    if (!profileMenu_) return;
    profileMenu_->clear();
    const QStringList profiles = profileNames();
    if (profiles.isEmpty()) {
        profileMenu_->addAction("No saved profiles")->setEnabled(false);
        return;
    }
    for (const QString &profile : profiles) {
        QAction *action = profileMenu_->addAction("Start " + profile);
        connect(action, &QAction::triggered, this, [this, profile] {
            startProfile(profile);
        });
    }
}

void MainWindow::startDisplay()
{
    if (modeTimer_->isActive() || (virtualMonitor_ && virtualMonitor_->state() != QProcess::NotRunning)) {
        setStatus("A display is already being created.", true);
        return;
    }
    if (!persistenceConfiguredForNextStart_) {
        pendingPersistence_ = startOnLogin_->isChecked();
    }
    persistenceConfiguredForNextStart_ = false;
    if (qEnvironmentVariable("XDG_SESSION_TYPE") != "wayland" || !isPlasmaSession()) {
        QMessageBox::warning(this, "Unsupported desktop", "Phantom supports KDE Plasma Wayland sessions.");
        return;
    }
    if (QStandardPaths::findExecutable("krfb-virtualmonitor").isEmpty() ||
        QStandardPaths::findExecutable("kscreen-doctor").isEmpty()) {
        QMessageBox::warning(this, "KDE backend unavailable",
                             "KDE virtual displays require krfb-virtualmonitor and kscreen-doctor.");
        return;
    }

    const QString name = nameEdit_->text().trimmed();
    static const QRegularExpression validName("^[A-Za-z0-9_-]{1,32}$");
    const auto resolution = QRegularExpression("^(\\d{3,5})x(\\d{3,5})$").match(resolutionBox_->currentText().trimmed());
    bool refreshOk = false;
    const int refresh = refreshBox_->currentText().trimmed().toInt(&refreshOk);
    if (!validName.match(name).hasMatch() || !resolution.hasMatch() || !refreshOk || refresh < 24 || refresh > 360) {
        setStatus("Enter a valid name, resolution (for example 1920x1080), and refresh rate from 24 to 360 Hz.", true);
        return;
    }

    const QString displayName = "Phantom-" + name;
    pendingOutput_ = "Virtual-" + displayName;
    pendingUnit_ = "phantom-vdisplay-" + displayName;
    QString conflictError;
    if (hasDisplayConflict(pendingOutput_, &conflictError)) {
        setStatus(conflictError, true);
        return;
    }
    pendingWidth_ = resolution.captured(1).toInt();
    pendingHeight_ = resolution.captured(2).toInt();
    if (pendingWidth_ < 320 || pendingWidth_ > 16384 || pendingHeight_ < 200 || pendingHeight_ > 16384) {
        setStatus("Resolution must be between 320x200 and 16384x16384.", true);
        return;
    }
    pendingMode_ = QString("%1x%2").arg(pendingWidth_).arg(pendingHeight_);
    pendingRefresh_ = refresh;
    modeAttempts_ = 0;
    QSettings settings;
    const QString prefix = persistentSettingsPrefix(pendingOutput_);
    settings.setValue(prefix + "executable", QStandardPaths::findExecutable("krfb-virtualmonitor"));
    settings.setValue(prefix + "displayName", displayName);
    settings.setValue(prefix + "mode", pendingMode_);
    settings.setValue(prefix + "refresh", pendingRefresh_);
    settings.setValue(prefix + "password", passwordEdit_->text());
    settings.setValue(prefix + "persistent", false);
    settings.sync();
    QFile settingsFile(settings.fileName());
    if (!settingsFile.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        setStatus("Could not secure the saved display configuration.", true);
        return;
    }

    virtualMonitor_ = new QProcess(this);
    virtualMonitor_->setProgram("systemd-run");
    QStringList arguments{"--user", "--unit=" + pendingUnit_, "--collect",
                          QStandardPaths::findExecutable("krfb-virtualmonitor"), "--name", displayName,
                          "--resolution", pendingMode_};
    if (!passwordEdit_->text().isEmpty()) arguments << "--password" << passwordEdit_->text();
    virtualMonitor_->setArguments(arguments);
    connect(virtualMonitor_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        setStatus("Could not start a user service. Install systemd and the display backend required by this desktop.", true);
        notifyUser("Virtual display service failed",
                   "Could not start the user service. Check systemd and the display backend.", true);
    });
    connect(virtualMonitor_, &QProcess::started, this, [this] {
        setStatus("Display service started; waiting for KWin to register the output…");
        modeTimer_->start();
    });
    connect(virtualMonitor_, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus) {
        if (exitCode != 0) {
            if (modeTimer_->isActive()) modeTimer_->stop();
            const QString details = QString::fromLocal8Bit(virtualMonitor_->readAllStandardError()).trimmed();
            const QString message = details.isEmpty()
                ? "systemd-run could not start the virtual display service. Check the user journal for details."
                : "systemd-run could not start the virtual display service: " + details;
            setStatus(message, true);
            notifyUser("Virtual display service failed", message, true);
        }
        refreshOutputs();
        virtualMonitor_->deleteLater();
        virtualMonitor_ = nullptr;
    });
    virtualMonitor_->start();
}

void MainWindow::stopDisplay()
{
    const QString output = selectedOutputName();
    if (!output.startsWith("Virtual-Phantom-")) {
        setStatus("Select a Phantom-managed virtual display. Physical and unrelated outputs cannot be stopped here.", true);
        return;
    }
    QString error;
    QSettings displaySettings;
    const bool persistent = displaySettings.value(persistentSettingsPrefix(output) + "persistent", false).toBool();
    if (persistent && !removePersistentOutput(output, &error)) {
        setStatus(error, true);
        notifyUser("Virtual display could not be stopped", error, true);
        return;
    }
    if (!persistent && !stopDisplayUnit(output, &error)) {
        setStatus(error, true);
        notifyUser("Virtual display could not be stopped", error, true);
        return;
    }
    displaySettings.remove(persistentSettingsPrefix(output));
    displaySettings.sync();
    setStatus("Disabled " + output + ".");
    notifyUser("Virtual display deleted", output + " has been stopped.");
    refreshOutputs();
}

bool MainWindow::stopDisplayUnit(const QString &output, QString *error)
{
    if (!output.startsWith("Virtual-Phantom-")) {
        if (error) *error = "Select a Phantom-managed virtual display.";
        return false;
    }
    const QString unit = "phantom-vdisplay-" + output.mid(QString("Virtual-").size());
    QProcess service;
    service.start("systemctl", {"--user", "stop", unit + ".service"});
    if (!service.waitForStarted(1500) || !service.waitForFinished(5000) || service.exitCode() != 0) {
        if (error) *error = "Could not stop the Phantom display service. Check that the user service is running.";
        return false;
    }
    return true;
}

bool MainWindow::hasDisplayConflict(const QString &output, QString *error) const
{
    QProcess outputsProcess;
    outputsProcess.start("kscreen-doctor", {"-j"});
    if (!outputsProcess.waitForStarted(1500) || !outputsProcess.waitForFinished(4000) ||
        outputsProcess.exitCode() != 0) {
        outputsProcess.kill();
        if (error) *error = "Could not verify the current outputs before creating a display.";
        return true;
    }

    const QJsonDocument document = QJsonDocument::fromJson(outputsProcess.readAllStandardOutput());
    if (!document.isObject() || !document.object().value("outputs").isArray()) {
        if (error) *error = "KScreen returned an invalid output list; Phantom cannot safely check for duplicate names.";
        return true;
    }
    for (const QJsonValue &value : document.object().value("outputs").toArray()) {
        if (value.toObject().value("name").toString() == output) {
            if (error) *error = "An output named " + output + " already exists. Choose another name or stop the existing display.";
            return true;
        }
    }

    QSettings settings;
    if (settings.value(persistentSettingsPrefix(output) + "persistent", false).toBool()) {
        if (error) *error = output + " already has a persistent display service configured.";
        return true;
    }

    if (QStandardPaths::findExecutable("systemctl").isEmpty()) {
        if (error) *error = "systemctl is unavailable, so Phantom cannot check for an existing display service.";
        return true;
    }
    const QString unit = "phantom-vdisplay-" + output.mid(QString("Virtual-").size()) + ".service";
    QProcess serviceProcess;
    serviceProcess.start("systemctl", {"--user", "is-active", unit});
    if (!serviceProcess.waitForStarted(1500) || !serviceProcess.waitForFinished(4000)) {
        serviceProcess.kill();
        if (error) *error = "Could not verify whether a Phantom display service with that name is already running.";
        return true;
    }
    const QString serviceState = QString::fromLocal8Bit(serviceProcess.readAllStandardOutput()).trimmed();
    if (serviceState == "active" || serviceState == "activating" ||
        serviceState == "deactivating" || serviceState == "failed") {
        if (error) *error = "A Phantom service for " + output + " already exists. Stop or inspect it before reusing this name.";
        return true;
    }
    if (serviceState != "inactive" && serviceState != "unknown") {
        if (error) {
            const QString details = QString::fromLocal8Bit(serviceProcess.readAllStandardError()).trimmed();
            *error = details.isEmpty()
                ? "Phantom could not determine whether the display service name is already in use."
                : "Could not verify the display service: " + details;
        }
        return true;
    }
    return false;
}

bool MainWindow::runKScreenDoctor(const QStringList &arguments, QString *error)
{
    QProcess process;
    process.start("kscreen-doctor", arguments);
    if (!process.waitForStarted(1500) || !process.waitForFinished(4000)) {
        if (error) *error = "kscreen-doctor could not run or timed out.";
        process.kill();
        return false;
    }
    if (process.exitCode() != 0) {
        if (error) *error = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
        return false;
    }
    return true;
}

bool MainWindow::setOnlySelectedOutput(const QString &selectedOutput, bool enabled, QString *error)
{
    if (!enabled) {
        QStringList arguments;
        for (const QString &id : previouslyEnabledOutputs_) arguments << "output." + id + ".enable";
        if (!arguments.isEmpty() && !runKScreenDoctor(arguments, error)) return false;
        previouslyEnabledOutputs_.clear();
        disabledPhysicalOutput_ = false;
        safetyTargetOutput_.clear();
        safetyRecoveryGraceUntilMs_ = 0;
        safetyTimer_->stop();
        safetyRecoveryFailures_ = 0;
        safetyRecoveryAlerted_ = false;
        clearSafetyRecoveryState();
        return true;
    }

    QProcess process;
    process.start("kscreen-doctor", {"-j"});
    if (!process.waitForStarted(1500) || !process.waitForFinished(4000) || process.exitCode() != 0) {
        if (error) *error = "Could not read the current output configuration.";
        process.kill();
        return false;
    }
    const QJsonDocument document = QJsonDocument::fromJson(process.readAllStandardOutput());
    const QJsonArray outputs = document.isObject() ? document.object().value("outputs").toArray() : QJsonArray();
    if (outputs.isEmpty()) {
        if (error) *error = "KScreen returned no output configuration.";
        return false;
    }
    QStringList arguments;
    QStringList toRestore;
    bool physicalOutputWillBeDisabled = false;
    bool foundSelectedOutput = false;
    for (const QJsonValue &value : outputs) {
        const QJsonObject output = value.toObject();
        const QString id = output.value("id").toVariant().toString();
        if (output.value("name").toString() == selectedOutput) {
            foundSelectedOutput = output.value("enabled").toBool();
            continue;
        }
        if (!output.value("enabled").toBool()) continue;
        if (id.isEmpty()) continue;
        toRestore << id;
        arguments << "output." + id + ".disable";
        const QString name = output.value("name").toString();
        if (!name.startsWith("Virtual-") && !name.startsWith("Meta-")) physicalOutputWillBeDisabled = true;
    }
    if (!foundSelectedOutput) {
        if (error) *error = "The selected output was not found or is already disabled.";
        return false;
    }
    if (physicalOutputWillBeDisabled) {
        QSettings settings;
        settings.setValue("safety/recoveryPending", true);
        settings.setValue("safety/previousEnabledOutputs", toRestore);
        settings.setValue("safety/targetOutput", selectedOutput);
        settings.sync();
        if (settings.status() != QSettings::NoError) {
            clearSafetyRecoveryState();
            if (error) *error = "Could not save the display recovery state.";
            return false;
        }
    }
    if (!arguments.isEmpty() && !runKScreenDoctor(arguments, error)) {
        if (physicalOutputWillBeDisabled) {
            previouslyEnabledOutputs_ = toRestore;
            disabledPhysicalOutput_ = true;
            safetyTargetOutput_ = selectedOutput;
            safetyTimer_->start();
        }
        return false;
    }
    previouslyEnabledOutputs_ = toRestore;
    disabledPhysicalOutput_ = physicalOutputWillBeDisabled;
    safetyTargetOutput_ = physicalOutputWillBeDisabled ? selectedOutput : QString();
    safetyRecoveryGraceUntilMs_ = 0;
    safetyRecoveryFailures_ = 0;
    safetyRecoveryAlerted_ = false;
    if (physicalOutputWillBeDisabled) safetyTimer_->start();
    return true;
}

bool MainWindow::restorePhysicalDisplays(QString *error)
{
    if (!disabledPhysicalOutput_) return true;

    if (!setOnlySelectedOutput({}, false, error)) return false;
    notifyUser("Physical displays restored", "Previously enabled physical displays are active again.");
    disableOtherDisplays_->blockSignals(true);
    disableOtherDisplays_->setChecked(false);
    disableOtherDisplays_->blockSignals(false);
    return true;
}

void MainWindow::clearSafetyRecoveryState()
{
    QSettings settings;
    settings.remove("safety/recoveryPending");
    settings.remove("safety/previousEnabledOutputs");
    settings.remove("safety/targetOutput");
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qWarning("Could not clear the saved display recovery state.");
    }
}

void MainWindow::checkOutputSafety()
{
    if (!disabledPhysicalOutput_ || safetyTargetOutput_.isEmpty()) {
        safetyTimer_->stop();
        return;
    }

    QProcess process;
    process.start("kscreen-doctor", {"-j"});
    if (!process.waitForStarted(1000) || !process.waitForFinished(2000) || process.exitCode() != 0) {
        process.kill();
        ++safetyRecoveryFailures_;
    } else {
        const QJsonDocument document = QJsonDocument::fromJson(process.readAllStandardOutput());
        const QJsonArray outputs = document.isObject()
            ? document.object().value("outputs").toArray() : QJsonArray();
        bool targetEnabled = false;
        bool physicalOutputVisible = false;
        for (const QJsonValue &value : outputs) {
            const QJsonObject output = value.toObject();
            if (!output.value("enabled").toBool()) continue;
            const QString name = output.value("name").toString();
            if (name == safetyTargetOutput_) targetEnabled = true;
            if (!name.startsWith("Virtual-") && !name.startsWith("Meta-")) {
                physicalOutputVisible = true;
            }
        }
        if (targetEnabled) {
            safetyRecoveryFailures_ = 0;
            safetyRecoveryAlerted_ = false;
            safetyRecoveryGraceUntilMs_ = 0;
            safetyTimer_->setInterval(physicalOutputVisible ? 5000 : 8000);
            return;
        }
    }

    if (safetyRecoveryGraceUntilMs_ > QDateTime::currentMSecsSinceEpoch()) return;

    const int retryLimit = qBound(1, QSettings().value("safety/recoveryRetries", 3).toInt(), 10);
    if (safetyRecoveryFailures_ >= retryLimit) {
        safetyTimer_->setInterval(5000);
        if (!safetyRecoveryAlerted_) {
            safetyRecoveryAlerted_ = true;
            notifyUser("Display recovery delayed",
                       "Phantom cannot verify or restore the display setup yet. It will keep retrying.",
                       true);
        }
    }
    QString error;
    if (!restorePhysicalDisplays(&error)) {
        ++safetyRecoveryFailures_;
        if (safetyRecoveryFailures_ >= retryLimit && !safetyRecoveryAlerted_) {
            safetyRecoveryAlerted_ = true;
            notifyUser("Display recovery failed",
                       "Could not restore the previous outputs. Phantom will keep retrying: " + error,
                       true);
        }
        if (safetyRecoveryFailures_ >= retryLimit) safetyTimer_->setInterval(5000);
        return;
    }
    safetyTimer_->stop();
    setStatus("The virtual output disappeared. Phantom restored the previous display setup.");
    refreshOutputs();
}

bool MainWindow::ensureUserLinger(QString *error)
{
    QProcess process;
    process.start("loginctl", {"enable-linger", qEnvironmentVariable("USER")});
    if (!process.waitForStarted(1500) || !process.waitForFinished(5000)) {
        process.kill();
        if (error) *error = "Could not enable user startup at boot.";
        return false;
    }
    if (process.exitCode() != 0) {
        if (error) *error = "The system could not enable user startup at boot. "
                            "The display will still start when you log in.";
        return false;
    }
    return true;
}

bool MainWindow::setPersistentOutput(const QString &output, bool enabled, QString *error)
{
    const QString unit = "phantom-vdisplay-" + output.mid(QString("Virtual-").size());
    const QString unitPath = persistentUnitPath(unit);
    QSettings settings;
    const QString prefix = persistentSettingsPrefix(output);

    if (!enabled) {
        if (!runSystemctl({"disable", unit + ".service"}, error)) return false;
        if (!runSystemctl({"stop", unit + ".service"}, error)) return false;
        QFile::remove(unitPath);
        if (!runSystemctl({"daemon-reload"}, error)) return false;
        settings.setValue(prefix + "persistent", false);
        settings.sync();

        const QString executable = settings.value(prefix + "executable").toString();
        const QString displayName = settings.value(prefix + "displayName").toString();
        const QString mode = settings.value(prefix + "mode").toString();
        const QString password = settings.value(prefix + "password").toString();
        if (executable.isEmpty() || displayName.isEmpty() || mode.isEmpty()) {
            if (error) *error = "The saved display configuration is incomplete.";
            return false;
        }
        QStringList arguments{"--user", "--unit=" + unit, "--collect", executable,
                              "--name", displayName, "--resolution", mode};
        if (!password.isEmpty()) arguments << "--password" << password;
        QProcess process;
        process.start("systemd-run", arguments);
        if (!process.waitForStarted(1500) || !process.waitForFinished(5000) || process.exitCode() != 0) {
            if (error) *error = "The display was disabled at startup but could not be restarted.";
            return false;
        }
        return true;
    }

    const QString executable = settings.value(prefix + "executable").toString();
    const QString displayName = settings.value(prefix + "displayName").toString();
    const QString mode = settings.value(prefix + "mode").toString();
    const int refresh = settings.value(prefix + "refresh").toInt();
    const QString password = settings.value(prefix + "password").toString();
    if (executable.isEmpty() || displayName.isEmpty() || mode.isEmpty() || refresh < 24 || refresh > 360) {
        if (error) *error = "The saved display configuration is incomplete.";
        return false;
    }

    QDir directory(persistentUnitDirectory());
    if (!directory.mkpath(".")) {
        if (error) *error = "Could not create the user-systemd directory.";
        return false;
    }

    const QString helperPath = directory.filePath("phantom-apply-mode");
    QFile helper(helperPath);
    if (!helper.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = "Could not create the persistent display mode helper.";
        return false;
    }
    QTextStream helperStream(&helper);
    helperStream << "#!/bin/sh\n"
                 << "for attempt in 1 2 3 4 5 6 7 8 9 10 11 12; do\n"
                 << "  if " << shellQuote(QStandardPaths::findExecutable("kscreen-doctor"))
                 << " \"output.$1.addCustomMode.$2.$3.$4.full\" >/dev/null 2>&1 && "
                 << shellQuote(QStandardPaths::findExecutable("kscreen-doctor"))
                 << " \"output.$1.mode.$2x$3@$4\" >/dev/null 2>&1; then\n"
                 << "    exit 0\n"
                 << "  fi\n"
                 << "  sleep 1\n"
                 << "done\n"
                 << "exit 0\n";
    helper.close();
    helper.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    const QString modeParts = mode;
    const QStringList dimensions = modeParts.split('x');
    if (dimensions.size() != 2) {
        if (error) *error = "The saved display resolution is invalid.";
        return false;
    }

    QFile unitTemplate(":/phantom/phantom-vdisplay.service.in");
    if (!unitTemplate.open(QIODevice::ReadOnly)) {
        if (error) *error = "Could not read the packaged Phantom display service template.";
        return false;
    }
    QString unitContents = QString::fromUtf8(unitTemplate.readAll());
    unitContents.replace("@DISPLAY_NAME@", displayName);
    unitContents.replace("@EXECUTABLE@", systemdQuote(executable));
    unitContents.replace("@RESOLUTION@", systemdQuote(mode));
    unitContents.replace("@PASSWORD_ARGS@",
                         password.isEmpty() ? QString() : " --password " + systemdQuote(password));
    unitContents.replace("@MODE_HELPER@", systemdQuote(helperPath));
    unitContents.replace("@OUTPUT@", systemdQuote(output));
    unitContents.replace("@WIDTH@", systemdQuote(dimensions.at(0)));
    unitContents.replace("@HEIGHT@", systemdQuote(dimensions.at(1)));
    unitContents.replace("@REFRESH@", systemdQuote(QString::number(refresh)));

    QFile unitFile(unitPath);
    if (!unitFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = "Could not create the persistent display service.";
        return false;
    }
    QTextStream unitStream(&unitFile);
    unitStream << unitContents;
    unitFile.close();
    unitFile.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    if (!runSystemctl({"stop", unit + ".service"}, error)) {
        QProcess status;
        status.start("systemctl", {"--user", "is-active", unit + ".service"});
        status.waitForFinished(1500);
        if (status.exitCode() == 0) return false;
    }
    if (!runSystemctl({"daemon-reload"}, error) ||
        !runSystemctl({"enable", "--now", unit + ".service"}, error)) {
        return false;
    }
    settings.setValue(prefix + "persistent", true);
    settings.sync();
    QFile settingsFile(settings.fileName());
    if (!settingsFile.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        if (error) *error = "Could not secure the saved display configuration.";
        return false;
    }

    QString lingerError;
    if (!ensureUserLinger(&lingerError)) {
        if (error) *error = lingerError;
        return true;
    }
    return true;
}

bool MainWindow::removePersistentOutput(const QString &output, QString *error)
{
    const QString unit = "phantom-vdisplay-" + output.mid(QString("Virtual-").size());
    if (!runSystemctl({"disable", unit + ".service"}, error)) return false;
    if (!runSystemctl({"stop", unit + ".service"}, error)) return false;
    QFile::remove(persistentUnitPath(unit));
    if (!runSystemctl({"daemon-reload"}, error)) return false;

    QSettings settings;
    settings.setValue(persistentSettingsPrefix(output) + "persistent", false);
    settings.sync();
    return true;
}

void MainWindow::updatePersistenceToggle()
{
    const QString selected = selectedOutputName();
    if (selected.isEmpty()) {
        startOnLogin_->setEnabled(true);
        startOnLogin_->blockSignals(true);
        startOnLogin_->setChecked(pendingPersistence_);
        startOnLogin_->blockSignals(false);
        return;
    }
    const bool managed = selected.startsWith("Virtual-Phantom-");
    startOnLogin_->setEnabled(managed);
    startOnLogin_->blockSignals(true);
    if (managed) {
        QSettings settings;
        startOnLogin_->setChecked(settings.value(persistentSettingsPrefix(selected) + "persistent", false).toBool());
    } else {
        startOnLogin_->setChecked(false);
    }
    startOnLogin_->blockSignals(false);
}

void MainWindow::updateDisplayProfileControl()
{
    const QString output = selectedOutputName();
    const bool managed = output.startsWith("Virtual-Phantom-");
    const QString assignedProfile = managed
        ? QSettings().value(persistentSettingsPrefix(output) + "profile").toString()
        : QString();

    displayProfileBox_->blockSignals(true);
    displayProfileBox_->clear();
    displayProfileBox_->addItem("No profile", QString());
    for (const QString &profile : profileNames()) displayProfileBox_->addItem(profile, profile);
    const int assignedIndex = displayProfileBox_->findData(assignedProfile);
    if (assignedIndex >= 0) displayProfileBox_->setCurrentIndex(assignedIndex);
    else displayProfileBox_->setCurrentIndex(0);
    displayProfileBox_->blockSignals(false);
    displayProfileBox_->setEnabled(managed);
    assignProfileButton_->setEnabled(managed);
    assignProfileButton_->setText(assignedProfile.isEmpty() ? "Assign" : "Update");
}

void MainWindow::resetDisplays()
{
    QString error;
    if (!restorePhysicalDisplays(&error)) {
        setStatus("Could not restore physical displays: " + error, true);
        notifyUser("Display recovery failed", error, true);
        return;
    }

    const QString output = selectedOutputName();
    if (output.startsWith("Virtual-Phantom-")) {
        QSettings settings;
        const bool persistent = settings.value(persistentSettingsPrefix(output) + "persistent", false).toBool();
        if (persistent && !removePersistentOutput(output, &error)) {
            setStatus("Restored physical displays, but could not disable startup for " + output + ": " + error, true);
            return;
        }
        if (!persistent && !stopDisplayUnit(output, &error)) {
            setStatus(error, true);
            notifyUser("Virtual display could not be stopped", error, true);
            return;
        }
        settings.remove(persistentSettingsPrefix(output));
        settings.sync();
        setStatus("Restored physical displays and disabled " + output + ".");
        notifyUser("Virtual display deleted", output + " has been stopped.");
    } else {
        setStatus("Restored physical displays. Select a Phantom display to stop it as well.");
    }
    refreshOutputs();
}

void MainWindow::showSettings()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Phantom Settings");
    dialog.setMinimumWidth(560);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel("Reset display shortcut", &dialog));
    auto *shortcutEdit = new QKeySequenceEdit(resetShortcut_, &dialog);
    shortcutEdit->setClearButtonEnabled(true);
    layout->addWidget(shortcutEdit);
    layout->addWidget(new QLabel(
        "This global shortcut restores physical displays and stops the selected Phantom virtual display.",
        &dialog));

    QSettings startupSettings;
    auto *notificationsEnabled = new QCheckBox("Show desktop notifications", &dialog);
    notificationsEnabled->setChecked(startupSettings.value("notifications/enabled", true).toBool());
    layout->addWidget(notificationsEnabled);
    layout->addWidget(new QLabel("Display recovery", &dialog));
    auto *recoveryTimeout = new QSpinBox(&dialog);
    recoveryTimeout->setRange(10, 120);
    recoveryTimeout->setSuffix(" seconds");
    recoveryTimeout->setValue(qBound(10, startupSettings.value("safety/recoveryTimeoutSeconds", 30).toInt(), 120));
    auto *recoveryRetries = new QSpinBox(&dialog);
    recoveryRetries->setRange(1, 10);
    recoveryRetries->setSuffix(" retries");
    recoveryRetries->setValue(qBound(1, startupSettings.value("safety/recoveryRetries", 3).toInt(), 10));
    auto *recoveryForm = new QFormLayout;
    recoveryForm->addRow("Confirmation timeout", recoveryTimeout);
    recoveryForm->addRow("Recovery retries", recoveryRetries);
    layout->addLayout(recoveryForm);

    startMinimized_ = new QCheckBox("Start minimized in the system tray", &dialog);
    startMinimized_->setChecked(startupSettings.value("startup/minimized", false).toBool());
    layout->addWidget(startMinimized_);
    autostartEnabled_ = new QCheckBox("Start Phantom automatically on login", &dialog);
    autostartEnabled_->setChecked(QFileInfo::exists(autostartPath()));
    layout->addWidget(autostartEnabled_);

    layout->addWidget(new QLabel("Streaming integration", &dialog));
    QSettings streamingSettings;
    const QStringList profiles = profileNames();
    auto addStreamingRule = [&](const QString &label, QCheckBox **enabled,
                                QComboBox **profile, const QString &key) {
        *enabled = new QCheckBox(label, &dialog);
        (*enabled)->setChecked(streamingSettings.value("streaming/" + key + "/enabled", false).toBool());
        *profile = new QComboBox(&dialog);
        (*profile)->addItems(profiles);
        const QString selectedProfile = streamingSettings.value("streaming/" + key + "/profile").toString();
        const int profileIndex = (*profile)->findText(selectedProfile);
        if (profileIndex >= 0) (*profile)->setCurrentIndex(profileIndex);
        layout->addWidget(*enabled);
        layout->addWidget(*profile);
    };
    addStreamingRule("Sunshine", &sunshineEnabled_, &sunshineProfile_, "sunshine");
    addStreamingRule("Moonlight", &moonlightEnabled_, &moonlightProfile_, "moonlight");
    addStreamingRule("Steam Remote Play", &steamEnabled_, &steamProfile_, "steam");

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const QKeySequence shortcut = shortcutEdit->keySequence();
        QString error;
        if (!registerGlobalShortcut(shortcut, &error)) {
            QMessageBox::warning(&dialog, "Shortcut unavailable", error);
            notifyUser("Phantom shortcut unavailable", error, true);
            return;
        }
        QSettings settings;
        settings.setValue("shortcuts/resetDisplays", shortcut.toString(QKeySequence::PortableText));
        settings.setValue("notifications/enabled", notificationsEnabled->isChecked());
        settings.setValue("safety/recoveryTimeoutSeconds", recoveryTimeout->value());
        settings.setValue("safety/recoveryRetries", recoveryRetries->value());
        settings.setValue("startup/minimized", startMinimized_->isChecked());
        settings.setValue("streaming/sunshine/enabled", sunshineEnabled_->isChecked());
        settings.setValue("streaming/sunshine/profile", sunshineProfile_->currentText());
        settings.setValue("streaming/moonlight/enabled", moonlightEnabled_->isChecked());
        settings.setValue("streaming/moonlight/profile", moonlightProfile_->currentText());
        settings.setValue("streaming/steam/enabled", steamEnabled_->isChecked());
        settings.setValue("streaming/steam/profile", steamProfile_->currentText());
        resetShortcut_ = shortcut;
        QString autostartError;
        setAutostartEnabled(autostartEnabled_->isChecked(), &autostartError);
        if (!autostartError.isEmpty()) {
            QMessageBox::warning(&dialog, "Autostart unavailable", autostartError);
            notifyUser("Phantom startup unavailable", autostartError, true);
            return;
        }
        updateStreamingIntegration();
        dialog.accept();
    });
    dialog.exec();
}

void MainWindow::updateStreamingIntegration()
{
    QSettings settings;
    const bool sunshineEnabled = settings.value("streaming/sunshine/enabled", false).toBool();
    const bool moonlightEnabled = settings.value("streaming/moonlight/enabled", false).toBool();
    const bool steamEnabled = settings.value("streaming/steam/enabled", false).toBool();
    const bool active = (sunshineEnabled && sunshineIsRunning()) ||
                        (moonlightEnabled && moonlightIsRunning()) ||
                        (steamEnabled && steamRemotePlayIsRunning());

    if (active && !streamingSessionActive_) {
        streamingSessionActive_ = true;
        beginStreamingSession();
    } else if (!active && streamingSessionActive_) {
        streamingSessionActive_ = false;
        finishStreamingSession();
    } else if (!active && streamingStopRequested_) {
        finishStreamingSession();
    }

    if (sunshineEnabled || moonlightEnabled || steamEnabled) {
        streamingTimer_->start();
    } else {
        streamingTimer_->stop();
    }
}

void MainWindow::beginStreamingSession()
{
    QSettings settings;
    QString profile;
    if (settings.value("streaming/sunshine/enabled", false).toBool() && sunshineIsRunning()) {
        profile = settings.value("streaming/sunshine/profile").toString();
    } else if (settings.value("streaming/moonlight/enabled", false).toBool() && moonlightIsRunning()) {
        profile = settings.value("streaming/moonlight/profile").toString();
    } else if (settings.value("streaming/steam/enabled", false).toBool() && steamRemotePlayIsRunning()) {
        profile = settings.value("streaming/steam/profile").toString();
    }

    if (!profileNames().contains(profile)) {
        setStatus("Streaming integration is enabled, but its profile is missing.", true);
        return;
    }
    loadProfile(profile);
    pendingDisableOtherDisplays_ = settings.value(
        profileSettingsPrefix(profile) + "disableOtherDisplays", false).toBool();
    pendingPersistence_ = false;
    persistenceConfiguredForNextStart_ = true;
    const QString output = "Virtual-Phantom-" + nameEdit_->text().trimmed();
    for (QGraphicsItem *item : displayScene_->items()) {
        if (item->data(0).toString() == output) {
            setStatus("Streaming session detected; the configured display is already active.");
            return;
        }
    }
    streamingManagedOutput_ = output;
    streamingStopRequested_ = false;
    startDisplay();
}

void MainWindow::finishStreamingSession()
{
    if (modeTimer_->isActive() || streamingConfirmationActive_) {
        streamingStopRequested_ = true;
        return;
    }
    stopStreamingDisplay();
}

void MainWindow::stopStreamingDisplay()
{
    QString error;
    if (!restorePhysicalDisplays(&error)) {
        setStatus("Streaming ended, but physical displays could not be restored: " + error, true);
        notifyUser("Display recovery failed",
                   "Streaming ended, but physical displays could not be restored: " + error, true);
    }
    if (!streamingManagedOutput_.isEmpty()) {
        if (!stopDisplayUnit(streamingManagedOutput_, &error)) {
            setStatus("Streaming ended, but the virtual display could not be stopped: " + error, true);
            notifyUser("Virtual display could not be stopped", error, true);
        } else {
            setStatus("Streaming ended; Phantom restored the previous display setup.");
            notifyUser("Virtual display deleted", streamingManagedOutput_ + " was stopped after streaming.");
        }
    }
    streamingManagedOutput_.clear();
    streamingStopRequested_ = false;
    streamingConfirmationActive_ = false;
    refreshOutputs();
}

void MainWindow::showWindow()
{
    show();
    raise();
    activateWindow();
}

void MainWindow::hideWindow()
{
    hide();
}

void MainWindow::updateTrayActions()
{
    if (!trayMenu_) return;
    const QString selected = selectedOutputName();
    trayMenu_->actions().at(1)->setEnabled(true);
    trayMenu_->actions().at(2)->setEnabled(selected.startsWith("Virtual-Phantom-"));
    trayMenu_->actions().at(3)->setEnabled(disabledPhysicalOutput_ ||
                                           selected.startsWith("Virtual-Phantom-"));
}

void MainWindow::setAutostartEnabled(bool enabled, QString *error)
{
    const QString path = autostartPath();
    if (!enabled) {
        if (!QFile::remove(path) && QFileInfo::exists(path)) {
            if (error) *error = "Could not remove the Phantom autostart entry.";
        }
        return;
    }

    QDir directory(QFileInfo(path).absolutePath());
    if (!directory.mkpath(".")) {
        if (error) *error = "Could not create the autostart directory.";
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = "Could not create the Phantom autostart entry.";
        return;
    }
    QTextStream stream(&file);
    const QString executable = systemdQuote(QCoreApplication::applicationFilePath());
    stream << "[Desktop Entry]\n"
           << "Type=Application\n"
           << "Name=Phantom\n"
           << "Comment=Create and manage virtual displays\n"
           << "Exec=" << executable << "\n"
           << "Icon=org.phantom.VirtualDisplay\n"
           << "Terminal=false\n"
           << "X-KDE-autostart-after=panel\n";
    file.close();
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        hideWindow();
        event->ignore();
        trayIcon_->showMessage("Phantom", "Phantom is still running in the system tray.",
                               QSystemTrayIcon::Information, 3000);
        return;
    }
    event->accept();
}

bool MainWindow::registerGlobalShortcut(const QKeySequence &shortcut, QString *error)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        if (error) *error = "The session D-Bus is unavailable.";
        return false;
    }

    QDBusMessage registerMessage = QDBusMessage::createMethodCall(
        "org.kde.kglobalaccel", "/kglobalaccel", "org.kde.KGlobalAccel", "doRegister");
    registerMessage << kResetActionId;
    QDBusReply<void> registerReply = bus.call(registerMessage);
    if (!registerReply.isValid()) {
        if (error) *error = "KGlobalAccel is unavailable. Run Phantom in a KDE Plasma session.";
        return false;
    }

    QList<int> shortcutKeys;
    if (!shortcut.isEmpty()) {
        for (int i = 0; i < shortcut.count(); ++i) {
            shortcutKeys << shortcut[i].toCombined();
        }
    }
    QDBusMessage shortcutMessage = QDBusMessage::createMethodCall(
        "org.kde.kglobalaccel", "/kglobalaccel", "org.kde.KGlobalAccel", "setShortcut");
    shortcutMessage << kResetActionId << QVariant::fromValue(shortcutKeys) << static_cast<quint32>(4);
    QDBusReply<QList<int>> shortcutReply = bus.call(shortcutMessage);
    if (!shortcutReply.isValid()) {
        if (error) *error = "KGlobalAccel rejected the shortcut: " + shortcutReply.error().message();
        return false;
    }
    if (shortcutReply.value() != shortcutKeys) {
        if (error) *error = "That shortcut is already assigned or is unavailable in KDE Plasma.";
        return false;
    }
    return true;
}

void MainWindow::confirmCreatedDisplay()
{
    const QString output = pendingOutput_;
    const QString unit = pendingUnit_;
    streamingConfirmationActive_ = true;
    QMessageBox confirmation(this);
    confirmation.setIcon(QMessageBox::Warning);
    confirmation.setWindowTitle("Confirm virtual display");
    QAbstractButton *keepDisplay = confirmation.addButton("Keep display", QMessageBox::AcceptRole);
    QAbstractButton *deleteDisplay = confirmation.addButton("Delete display", QMessageBox::RejectRole);
    confirmation.setDefaultButton(qobject_cast<QPushButton *>(keepDisplay));
    confirmation.setEscapeButton(deleteDisplay);
    QSettings settings;
    int secondsRemaining = qBound(10, settings.value("safety/recoveryTimeoutSeconds", 30).toInt(), 120);
    auto updateConfirmationText = [&confirmation, &output, &secondsRemaining] {
        confirmation.setText(QString("Keep %1? It will be deleted in %2 seconds unless you confirm.")
                                 .arg(output).arg(secondsRemaining));
    };
    updateConfirmationText();
    notifyUser("Confirm virtual display",
               QString("Keep %1 within %2 seconds or it will be deleted.")
                   .arg(output).arg(secondsRemaining));
    QTimer confirmationTimer;
    confirmationTimer.setInterval(1000);
    connect(&confirmationTimer, &QTimer::timeout, &confirmation, [&] {
        if (--secondsRemaining <= 0) {
            confirmation.done(0);
            return;
        }
        updateConfirmationText();
        if (secondsRemaining == 10) {
            notifyUser("Virtual display confirmation",
                       "10 seconds remain to keep the new display.", true);
        }
    });
    confirmationTimer.start();
    confirmation.exec();
    confirmationTimer.stop();
    streamingConfirmationActive_ = false;

    if (streamingStopRequested_) {
        stopStreamingDisplay();
        return;
    }

    if (confirmation.clickedButton() == keepDisplay) {
        if (pendingPersistence_) {
            QString error;
            if (!setPersistentOutput(output, true, &error)) {
                setStatus("The display was created, but startup persistence could not be enabled: " + error, true);
                return;
            }
            if (!error.isEmpty()) {
                setStatus(error, true);
                return;
            }
        }
        if (pendingDisableOtherDisplays_) {
            disableOtherDisplays_->setChecked(true);
        }
        setStatus("Confirmed " + output + ".");
        notifyUser("Virtual display confirmed", output + " will remain active.");
        return;
    }

    QString restoreError;
    const bool restored = restorePhysicalDisplays(&restoreError);
    QProcess service;
    service.start("systemctl", {"--user", "stop", unit + ".service"});
    if (!service.waitForStarted(1500) || !service.waitForFinished(5000) || service.exitCode() != 0) {
        setStatus("The virtual display was not confirmed and could not be deleted. Stop it manually."
                      + (restored ? QString() : " Physical displays could not be restored: " + restoreError),
                  true);
        return;
    }
    setStatus(restored
                  ? "The virtual display was not confirmed and was deleted."
                  : "The virtual display was deleted, but physical displays could not be restored: " + restoreError,
              !restored);
    notifyUser("Virtual display deleted",
               restored ? output + " was deleted because it was not confirmed."
                        : output + " was deleted, but physical display recovery failed: " + restoreError,
               !restored);
    settings.remove(persistentSettingsPrefix(output));
    settings.sync();
    refreshOutputs();
}

void MainWindow::refreshOutputs()
{
    const QString previouslySelectedOutput = selectedOutputName();
    if (!isPlasmaSession()) {
        displayMap_->hide();
        outputsList_->show();
        setStatus("This desktop session is not supported. Use KDE Plasma on Wayland.", true);
        return;
    }

    displayMap_->show();
    outputsList_->hide();

    QProcess process;
    process.start("kscreen-doctor", {"-j"});
    const bool jsonCommandOk = process.waitForStarted(1500) && process.waitForFinished(4000) && process.exitCode() == 0;
    const QJsonDocument document = jsonCommandOk
        ? QJsonDocument::fromJson(process.readAllStandardOutput())
        : QJsonDocument();
    const QJsonArray jsonOutputs = document.isObject() ? document.object().value("outputs").toArray() : QJsonArray();

    outputsList_->clear();
    displayScene_->clear();
    struct Screen {
        QString name;
        QString mode;
        int id = 0;
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
        bool enabled = false;
        bool connected = false;
    };
    QList<Screen> screens;
    if (!jsonOutputs.isEmpty()) {
        for (const QJsonValue &value : jsonOutputs) {
            const QJsonObject output = value.toObject();
            const QString name = output.value("name").toString();
            if (name.isEmpty()) continue;

            Screen screen;
            screen.name = name;
            screen.id = output.value("id").toInt();
            screen.enabled = output.value("enabled").toBool();
            screen.connected = output.value("connected").toBool();
            const QJsonObject position = output.value("pos").toObject();
            const QJsonObject size = output.value("size").toObject();
            screen.x = position.value("x").toInt();
            screen.y = position.value("y").toInt();
            screen.width = size.value("width").toInt();
            screen.height = size.value("height").toInt();

            QString entry = QString("Output: %1 %2")
                                .arg(output.value("id").toVariant().toString(), name);
            entry += "  " + outputCategory(name);
            if (screen.enabled) entry += "  enabled";
            if (output.value("connected").toBool()) entry += "  connected";

            const QString currentModeId = output.value("currentModeId").toString();
            for (const QJsonValue &modeValue : output.value("modes").toArray()) {
                const QJsonObject mode = modeValue.toObject();
                if (mode.value("id").toString() == currentModeId) {
                    entry += "  current mode: " + mode.value("name").toString();
                    screen.mode = mode.value("name").toString();
                    break;
                }
            }
            outputsList_->addItem(entry);
            screens.push_back(screen);
        }
    } else {
        // Fall back to text output for older KScreen versions without JSON.
        QProcess textProcess;
        textProcess.start("kscreen-doctor", {"-o"});
        if (!textProcess.waitForStarted(1500) || !textProcess.waitForFinished(4000) || textProcess.exitCode() != 0) {
            setStatus("Cannot read outputs. Make sure kscreen-doctor is installed and this is a KDE session.", true);
            return;
        }
        QString output = QString::fromLocal8Bit(textProcess.readAllStandardOutput());
        output.remove(QRegularExpression("\\x1B\\[[0-?]*[ -/]*[@-~]"));
        const auto lines = output.split('\n');
        for (int i = 0; i < lines.size(); ++i) {
            if (!lines[i].startsWith("Output:")) continue;
            QString entry = lines[i].trimmed();
            int j = i + 1;
            while (j < lines.size() && !lines[j].startsWith("Output:")) {
                if (lines[j].contains(" connected") || lines[j].contains(" enabled") || lines[j].contains("Modes:"))
                    entry += "  " + lines[j].trimmed();
                ++j;
            }
            outputsList_->addItem(entry);
        }
    }

    int minX = 0, minY = 0, maxX = 0, maxY = 0;
    bool haveEnabled = false;
    for (const Screen &screen : screens) {
        if (!screen.enabled || !screen.connected || screen.width <= 0 || screen.height <= 0) continue;
        if (!haveEnabled) {
            minX = screen.x; minY = screen.y;
            maxX = screen.x + screen.width; maxY = screen.y + screen.height;
            haveEnabled = true;
        } else {
            minX = qMin(minX, screen.x); minY = qMin(minY, screen.y);
            maxX = qMax(maxX, screen.x + screen.width); maxY = qMax(maxY, screen.y + screen.height);
        }
    }
    if (haveEnabled) {
        // Keep one logical-to-diagram scale for every output. Larger screens stay
        // larger, and the view scrolls instead of shrinking the whole layout.
        const qreal scale = 0.12;
        for (const Screen &screen : screens) {
            if (!screen.enabled || !screen.connected || screen.width <= 0 || screen.height <= 0) continue;
            const qreal width = screen.width * scale;
            const qreal height = screen.height * scale;
            QString details = outputCategory(screen.name) + " · " + screen.mode;
            const QString assignedProfile = QSettings().value(
                persistentSettingsPrefix(screen.name) + "profile").toString();
            if (!assignedProfile.isEmpty()) details += " · " + assignedProfile;
            auto *tile = new MonitorTile(QRectF(0, 0, width, height), screen.name, details, true);
            tile->setPos((screen.x - minX) * scale, (screen.y - minY) * scale);
            displayScene_->addItem(tile);
            if (screen.name == previouslySelectedOutput) tile->setSelected(true);
        }
        qreal sceneHeight = (maxY - minY) * scale;
        qreal disabledX = 0;
        const qreal disabledY = sceneHeight + 28;
        qreal disabledHeight = 0;
        for (const Screen &screen : screens) {
            if (screen.enabled || !screen.connected || screen.width <= 0 || screen.height <= 0) continue;
            const qreal tileWidth = screen.width * scale;
            const qreal tileHeight = screen.height * scale;
            QString details = outputCategory(screen.name) + " · " +
                              (screen.mode.isEmpty() ? QString("Disabled") : screen.mode + " · disabled");
            const QString assignedProfile = QSettings().value(
                persistentSettingsPrefix(screen.name) + "profile").toString();
            if (!assignedProfile.isEmpty()) details += " · " + assignedProfile;
            auto *tile = new MonitorTile(QRectF(0, 0, tileWidth, tileHeight), screen.name, details, false);
            tile->setPos(disabledX, disabledY);
            displayScene_->addItem(tile);
            if (screen.name == previouslySelectedOutput) tile->setSelected(true);
            disabledX += tileWidth + 16;
            disabledHeight = qMax(disabledHeight, tileHeight);
        }
        sceneHeight += disabledX > 0 ? 28 + disabledHeight : 0;
        displayScene_->setSceneRect(0, 0, qMax<qreal>((maxX - minX) * scale, disabledX), sceneHeight);
    } else {
        const qreal scale = 0.12;
        qreal disabledX = 0;
        qreal disabledHeight = 0;
        for (const Screen &screen : screens) {
            if (!screen.connected || screen.width <= 0 || screen.height <= 0) continue;
            const qreal tileWidth = screen.width * scale;
            const qreal tileHeight = screen.height * scale;
            QString details = outputCategory(screen.name) + " · " +
                              (screen.mode.isEmpty() ? QString("Disabled") : screen.mode + " · disabled");
            const QString assignedProfile = QSettings().value(
                persistentSettingsPrefix(screen.name) + "profile").toString();
            if (!assignedProfile.isEmpty()) details += " · " + assignedProfile;
            auto *tile = new MonitorTile(QRectF(0, 0, tileWidth, tileHeight), screen.name, details, false);
            tile->setPos(disabledX, 0);
            displayScene_->addItem(tile);
            if (screen.name == previouslySelectedOutput) tile->setSelected(true);
            disabledX += tileWidth + 16;
            disabledHeight = qMax(disabledHeight, tileHeight);
        }
        displayScene_->setSceneRect(0, 0, qMax<qreal>(1, disabledX), qMax<qreal>(1, disabledHeight));
    }
    if (outputsList_->count() == 0) outputsList_->addItem("No outputs found");
    updatePersistenceToggle();
    updateDisplayProfileControl();
    updateTrayActions();
}

QString MainWindow::selectedOutputName() const
{
    if (displayScene_) {
        const auto selected = displayScene_->selectedItems();
        if (!selected.isEmpty()) return selected.first()->data(0).toString();
    }
    const auto *item = outputsList_->currentItem();
    if (!item) return {};
    const auto match = QRegularExpression("^Output: \\d+ (\\S+)").match(item->text());
    return match.hasMatch() ? match.captured(1) : QString();
}

void MainWindow::showDiagnostics()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Phantom Diagnostics");
    dialog.resize(780, 620);
    auto *layout = new QVBoxLayout(&dialog);
    auto *report = new QPlainTextEdit(&dialog);
    report->setReadOnly(true);
    report->setLineWrapMode(QPlainTextEdit::NoWrap);
    layout->addWidget(report);

    auto *buttons = new QDialogButtonBox(&dialog);
    auto *refreshButton = buttons->addButton("Refresh report", QDialogButtonBox::ActionRole);
    auto *copyButton = buttons->addButton("Copy report", QDialogButtonBox::ActionRole);
    auto *closeButton = buttons->addButton(QDialogButtonBox::Close);
    layout->addWidget(buttons);

    auto refreshReport = [this, report] {
        QStringList issues;
        report->setPlainText(diagnosticsReport(&issues, true));
    };
    connect(refreshButton, &QPushButton::clicked, &dialog, refreshReport);
    connect(copyButton, &QPushButton::clicked, &dialog, [report] {
        QApplication::clipboard()->setText(report->toPlainText());
    });
    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    refreshReport();
    dialog.exec();
}

QString MainWindow::diagnosticsReport(QStringList *issues, bool includeLogs) const
{
    if (issues) issues->clear();
    QStringList checks;
    auto addCheck = [&checks, issues](const QString &name, bool passed,
                                      const QString &remediation, bool warning = false) {
        checks << QString("%1 %2").arg(passed ? "[OK]" : (warning ? "[WARN]" : "[FAIL]"), name);
        if (!passed) {
            checks << "    " + remediation;
            if (issues && !warning) issues->append(name + ": " + remediation);
        }
    };
    auto runCommand = [](const QString &program, const QStringList &arguments,
                         QString *standardOutput, QString *error) {
        QProcess process;
        process.start(program, arguments);
        if (!process.waitForStarted(1000)) {
            if (error) *error = process.errorString();
            return false;
        }
        if (!process.waitForFinished(2000)) {
            process.kill();
            process.waitForFinished(500);
            if (error) *error = "Command timed out.";
            return false;
        }
        if (standardOutput) {
            *standardOutput = QString::fromLocal8Bit(process.readAllStandardOutput()).trimmed();
        }
        if (process.exitCode() != 0) {
            if (error) *error = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
            return false;
        }
        return true;
    };

    const bool plasmaWayland = qEnvironmentVariable("XDG_SESSION_TYPE") == "wayland" &&
                              isPlasmaSession();
    addCheck("KDE Plasma Wayland session", plasmaWayland,
             "Log in to KDE Plasma using a Wayland session.");

    const QString krfb = QStandardPaths::findExecutable("krfb-virtualmonitor");
    const QString kscreen = QStandardPaths::findExecutable("kscreen-doctor");
    const QString systemdRun = QStandardPaths::findExecutable("systemd-run");
    const QString systemctl = QStandardPaths::findExecutable("systemctl");
    const QString journalctl = QStandardPaths::findExecutable("journalctl");
    addCheck("KRFB virtual monitor", !krfb.isEmpty(),
             "Install the KDE KRFB package that provides krfb-virtualmonitor.");
    addCheck("KScreen command", !kscreen.isEmpty(),
             "Install the KDE KScreen package that provides kscreen-doctor.");
    addCheck("systemd-run", !systemdRun.isEmpty(),
             "Install systemd and make systemd-run available in PATH.");
    addCheck("systemctl", !systemctl.isEmpty(),
             "Install systemd and make systemctl available in PATH.");
    addCheck("journalctl", !journalctl.isEmpty(),
             "Install systemd to enable service-log collection.", true);

    QDBusConnection bus = QDBusConnection::sessionBus();
    auto dbusServiceAvailable = [&bus](const QString &service) {
        if (!bus.isConnected() || !bus.interface()) return false;
        const QDBusReply<bool> reply = bus.interface()->isServiceRegistered(service);
        return reply.isValid() && reply.value();
    };
    addCheck("Session D-Bus", bus.isConnected(),
             "Start Phantom from the logged-in graphical desktop session.");
    addCheck("KWin D-Bus service", dbusServiceAvailable("org.kde.KWin"),
             "Verify that KWin is running in the Plasma session.");
    addCheck("KGlobalAccel D-Bus service", dbusServiceAvailable("org.kde.kglobalaccel"),
             "Verify that KDE Global Shortcuts is running in the Plasma session.");

    QString commandOutput;
    QString commandError;
    const bool kscreenResponding = !kscreen.isEmpty() &&
        runCommand(kscreen, {"-j"}, &commandOutput, &commandError) &&
        QJsonDocument::fromJson(commandOutput.toUtf8()).object().contains("outputs");
    addCheck("KScreen output service", kscreenResponding,
             "Restart the Plasma session and confirm kscreen-doctor -j returns output data.");

    commandOutput.clear();
    commandError.clear();
    const bool userManagerAvailable = !systemctl.isEmpty() &&
        runCommand(systemctl, {"--user", "show-environment"}, &commandOutput, &commandError);
    addCheck("User systemd manager", userManagerAvailable,
             "Check that the user systemd manager is active in this login session.");

    QSettings settings;
    settings.beginGroup("displays");
    QStringList displayGroups = settings.childGroups();
    settings.endGroup();
    if (displayGroups.isEmpty()) checks << "[INFO] No Phantom display services are configured.";

    if (includeLogs) {
        checks << "" << "Recent Phantom display service health:";
        int checkedUnits = 0;
        for (const QString &output : displayGroups) {
            if (checkedUnits >= 5) break;
            const QString unit = "phantom-vdisplay-" + output.mid(QString("Virtual-").size()) + ".service";
            QString state;
            QString error;
            const bool active = !systemctl.isEmpty() &&
                runCommand(systemctl, {"--user", "is-active", unit}, &state, &error) &&
                state == "active";
            addCheck(unit, active, "Inspect with systemctl --user status " + unit +
                     " and start or repair the service as needed.");
            ++checkedUnits;
        }
        if (displayGroups.size() > checkedUnits) {
            checks << QString("[INFO] Checked %1 of %2 configured display services.")
                          .arg(checkedUnits).arg(displayGroups.size());
        }

        checks << "" << "Recent service logs:";
        if (journalctl.isEmpty()) {
            checks << "journalctl is unavailable.";
        } else if (displayGroups.isEmpty()) {
            checks << "No configured Phantom display services to inspect.";
        } else {
            int loggedUnits = 0;
            for (const QString &output : displayGroups) {
                if (loggedUnits >= 5) break;
                const QString unit = "phantom-vdisplay-" + output.mid(QString("Virtual-").size()) + ".service";
                QString logs;
                QString error;
                checks << "" << unit;
                if (runCommand(journalctl, {"--user", "--unit=" + unit, "--lines=40", "--no-pager"},
                               &logs, &error) && !logs.isEmpty()) {
                    checks << logs;
                } else {
                    checks << (error.isEmpty() ? "No recent journal entries." : error);
                }
                ++loggedUnits;
            }
        }
    }

    QString report;
    QTextStream stream(&report);
    stream << "Phantom diagnostics\n"
           << "Version: " << QCoreApplication::applicationVersion() << '\n'
           << "Qt: " << qVersion() << '\n'
           << "Platform plugin: " << QGuiApplication::platformName() << "\n\n"
           << "Health checks:\n";
    for (const QString &check : checks) stream << check << '\n';
    stream << "\nRecent operations:\n";
    if (recentOperations_.isEmpty()) {
        stream << "No recent operations recorded.\n";
    } else {
        const int first = qMax(0, recentOperations_.size() - 30);
        for (int i = recentOperations_.size() - 1; i >= first; --i) {
            stream << recentOperations_.at(i) << '\n';
        }
    }
    return report;
}

bool MainWindow::isPlasmaSession() const
{
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
    return desktop.contains("KDE", Qt::CaseInsensitive) ||
           desktop.contains("Plasma", Qt::CaseInsensitive);
}

void MainWindow::setStatus(const QString &message, bool error)
{
    recentOperations_ << QString("%1 %2%3")
                             .arg(QDateTime::currentDateTime().toString(Qt::ISODate),
                                  error ? "ERROR " : "", message);
    if (recentOperations_.size() > 100) recentOperations_.removeFirst();
    statusLabel_->setText(message);
    statusLabel_->setProperty("error", error);
    style()->unpolish(statusLabel_);
    style()->polish(statusLabel_);
    if (error && isHidden()) notifyUser("Phantom needs attention", message, true);
}

void MainWindow::notifyUser(const QString &title, const QString &message, bool error)
{
    if (!QSettings().value("notifications/enabled", true).toBool() || !trayIcon_) return;
    trayIcon_->showMessage(title, message,
                           error ? QSystemTrayIcon::Critical : QSystemTrayIcon::Information,
                           error ? 8000 : 5000);
}

#include "mainwindow.moc"
