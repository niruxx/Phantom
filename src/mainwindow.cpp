#include "mainwindow.h"

#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QFontMetrics>
#include <QFormLayout>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QKeySequenceEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionGraphicsItem>
#include <QRegularExpression>
#include <QSessionManager>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QWidget>

namespace {
constexpr auto kDbusService = "org.phantom.VirtualDisplay";
constexpr auto kDbusPath = "/org/phantom/VirtualDisplay";
constexpr auto kResetAction = "resetDisplays";
const QStringList kResetActionId{kDbusService, kResetAction, "Phantom", "Reset Phantom displays"};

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
}

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle("Phantom — Virtual Displays");
    setMinimumSize(580, 560);

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    auto *intro = new QLabel(
        "Create a virtual display for remote play and streaming.\n"
        "Phantom currently supports KDE Plasma on Wayland.", central);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto *settingsGroup = new QGroupBox("New virtual display", central);
    auto *form = new QFormLayout(settingsGroup);
    nameEdit_ = new QLineEdit("Stream", settingsGroup);
    nameEdit_->setMaxLength(32);
    nameEdit_->setToolTip("Letters, numbers, hyphens, and underscores only.");
    passwordEdit_ = new QLineEdit(settingsGroup);
    passwordEdit_->setEchoMode(QLineEdit::Password);
    passwordEdit_->setPlaceholderText("Optional");
    passwordEdit_->setToolTip("Passed to krfb-virtualmonitor as --password.");
    resolutionBox_ = new QComboBox(settingsGroup);
    resolutionBox_->setEditable(true);
    resolutionBox_->addItems({"1920x1080", "2560x1440", "3840x2160", "1280x720", "1600x900"});
    refreshBox_ = new QComboBox(settingsGroup);
    refreshBox_->setEditable(true);
    refreshBox_->addItems({"60", "75", "90", "120", "144", "165", "240"});
    form->addRow("Display name", nameEdit_);
    form->addRow("VNC password", passwordEdit_);
    form->addRow("Resolution", resolutionBox_);
    form->addRow("Refresh rate (Hz)", refreshBox_);
    layout->addWidget(settingsGroup);

    auto *actions = new QHBoxLayout;
    startButton_ = new QPushButton("Create display", central);
    stopButton_ = new QPushButton("Stop selected", central);
    auto *refreshButton = new QPushButton("Refresh list", central);
    auto *settingsButton = new QPushButton("Settings", central);
    actions->addWidget(startButton_);
    actions->addWidget(stopButton_);
    actions->addWidget(refreshButton);
    actions->addWidget(settingsButton);
    layout->addLayout(actions);

    outputsList_ = new QListWidget(central);
    outputsList_->setToolTip("KScreen outputs currently visible to the compositor.");
    outputsList_->hide();
    layout->addWidget(new QLabel("Displays — select one to manage", central));
    displayScene_ = new QGraphicsScene(this);
    displayMap_ = new QGraphicsView(displayScene_, central);
    displayMap_->setMinimumHeight(260);
    displayMap_->setMaximumHeight(360);
    displayMap_->setRenderHint(QPainter::Antialiasing);
    displayMap_->setBackgroundBrush(palette().color(QPalette::Window));
    displayMap_->setFrameShape(QFrame::StyledPanel);
    displayMap_->setAlignment(Qt::AlignCenter);
    layout->addWidget(displayMap_);
    layout->addWidget(outputsList_, 1);
    disableOtherDisplays_ = new QCheckBox("Disable other displays", central);
    disableOtherDisplays_->setToolTip("Keep the selected output enabled and disable the other enabled outputs. If a physical display is disabled, confirm within 30 seconds or the previous display setup is restored.");
    layout->addWidget(disableOtherDisplays_);
    statusLabel_ = new QLabel("Ready", central);
    statusLabel_->setWordWrap(true);
    layout->addWidget(statusLabel_);
    setCentralWidget(central);

    modeTimer_ = new QTimer(this);
    modeTimer_->setInterval(750);
    connect(startButton_, &QPushButton::clicked, this, &MainWindow::startDisplay);
    connect(stopButton_, &QPushButton::clicked, this, &MainWindow::stopDisplay);
    connect(refreshButton, &QPushButton::clicked, this, &MainWindow::refreshOutputs);
    connect(settingsButton, &QPushButton::clicked, this, &MainWindow::showSettings);

    auto *shortcutAdaptor = new GlobalShortcutAdaptor(this);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.registerService(kDbusService) && bus.registerObject(kDbusPath, this, QDBusConnection::ExportAdaptors)) {
        connect(shortcutAdaptor, &GlobalShortcutAdaptor::shortcutInvoked, this, [this](const QString &shortcut) {
            if (shortcut == kResetAction) resetDisplays();
        });
    } else {
        qWarning("Could not register the Phantom DBus service: %s", qPrintable(bus.lastError().message()));
    }

    QSettings settings;
    resetShortcut_ = QKeySequence(settings.value("shortcuts/resetDisplays", "Ctrl+Alt+R").toString());
    QString shortcutError;
    if (!resetShortcut_.isEmpty() && !registerGlobalShortcut(resetShortcut_, &shortcutError)) {
        qWarning("Could not register the display reset shortcut: %s", qPrintable(shortcutError));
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
            updateConfirmationText();
            QTimer confirmationTimer;
            confirmationTimer.setInterval(1000);
            connect(&confirmationTimer, &QTimer::timeout, &confirmation, [&] {
                if (--secondsRemaining <= 0) {
                    confirmation.done(0);
                    return;
                }
                updateConfirmationText();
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
                refreshOutputs();
                return;
            }
        }
        setStatus(enabled ? "Showing only " + selected + "." : "Restored previously enabled displays.");
        refreshOutputs();
    });
    connect(displayScene_, &QGraphicsScene::selectionChanged, this, [this] {
        const QString selected = selectedOutputName();
        if (!selected.isEmpty()) setStatus("Selected " + selected + ".");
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
                refreshOutputs();
                return;
            }
            modeTimer_->stop();
            setStatus(QString("Created %1 at %2 @ %3 Hz.").arg(pendingOutput_, pendingMode_).arg(pendingRefresh_));
            refreshOutputs();
            confirmCreatedDisplay();
            return;
        }
        if (++modeAttempts_ >= 12) {
            modeTimer_->stop();
            setStatus("Display started, but KWin did not expose it in time. Refresh the list and retry the mode if needed. " + error, true);
            refreshOutputs();
        }
    });
    refreshOutputs();
}

void MainWindow::startDisplay()
{
    if (modeTimer_->isActive() || (virtualMonitor_ && virtualMonitor_->state() != QProcess::NotRunning)) {
        setStatus("A display is already being created.", true);
        return;
    }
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
    for (int i = 0; i < outputsList_->count(); ++i) {
        if (outputsList_->item(i)->text().contains(pendingOutput_)) {
            setStatus("A virtual output with that name already exists. Choose another name or stop the existing display.", true);
            return;
        }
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

    virtualMonitor_ = new QProcess(this);
    virtualMonitor_->setProgram("systemd-run");
    QStringList arguments{"--user", "--unit=" + pendingUnit_, "--collect",
                          QStandardPaths::findExecutable("krfb-virtualmonitor"), "--name", displayName,
                          "--resolution", pendingMode_};
    if (!passwordEdit_->text().isEmpty()) arguments << "--password" << passwordEdit_->text();
    virtualMonitor_->setArguments(arguments);
    connect(virtualMonitor_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        setStatus("Could not start a user service. Install systemd and the display backend required by this desktop.", true);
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
    if (!stopDisplayUnit(output, &error)) {
        setStatus(error, true);
        return;
    }
    setStatus("Disabled " + output + ".");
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
    if (!arguments.isEmpty() && !runKScreenDoctor(arguments, error)) return false;
    previouslyEnabledOutputs_ = toRestore;
    disabledPhysicalOutput_ = physicalOutputWillBeDisabled;
    return true;
}

bool MainWindow::restorePhysicalDisplays(QString *error)
{
    if (!disabledPhysicalOutput_) return true;

    if (!setOnlySelectedOutput({}, false, error)) return false;
    disableOtherDisplays_->blockSignals(true);
    disableOtherDisplays_->setChecked(false);
    disableOtherDisplays_->blockSignals(false);
    return true;
}

void MainWindow::resetDisplays()
{
    QString error;
    if (!restorePhysicalDisplays(&error)) {
        setStatus("Could not restore physical displays: " + error, true);
        return;
    }

    QString output = selectedOutputName();
    if (!output.startsWith("Virtual-Phantom-")) {
        for (QGraphicsItem *item : displayScene_->items()) {
            const QString name = item->data(0).toString();
            if (name.startsWith("Virtual-Phantom-")) {
                output = name;
                break;
            }
        }
    }
    if (output.startsWith("Virtual-Phantom-")) {
        if (!stopDisplayUnit(output, &error)) {
            setStatus(error, true);
            return;
        }
        setStatus("Restored physical displays and disabled " + output + ".");
    } else {
        setStatus("Restored physical displays.");
    }
    refreshOutputs();
}

void MainWindow::showSettings()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Phantom Settings");
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel("Reset display shortcut", &dialog));
    auto *shortcutEdit = new QKeySequenceEdit(resetShortcut_, &dialog);
    shortcutEdit->setClearButtonEnabled(true);
    layout->addWidget(shortcutEdit);
    layout->addWidget(new QLabel(
        "This global shortcut restores physical displays and stops the selected Phantom virtual display.",
        &dialog));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const QKeySequence shortcut = shortcutEdit->keySequence();
        QString error;
        if (!registerGlobalShortcut(shortcut, &error)) {
            QMessageBox::warning(&dialog, "Shortcut unavailable", error);
            return;
        }
        QSettings settings;
        settings.setValue("shortcuts/resetDisplays", shortcut.toString(QKeySequence::PortableText));
        resetShortcut_ = shortcut;
        dialog.accept();
    });
    dialog.exec();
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
    QMessageBox confirmation(this);
    confirmation.setIcon(QMessageBox::Warning);
    confirmation.setWindowTitle("Confirm virtual display");
    QAbstractButton *keepDisplay = confirmation.addButton("Keep display", QMessageBox::AcceptRole);
    QAbstractButton *deleteDisplay = confirmation.addButton("Delete display", QMessageBox::RejectRole);
    confirmation.setDefaultButton(qobject_cast<QPushButton *>(keepDisplay));
    confirmation.setEscapeButton(deleteDisplay);
    int secondsRemaining = 30;
    auto updateConfirmationText = [&confirmation, &output, &secondsRemaining] {
        confirmation.setText(QString("Keep %1? It will be deleted in %2 seconds unless you confirm.")
                                 .arg(output).arg(secondsRemaining));
    };
    updateConfirmationText();
    QTimer confirmationTimer;
    confirmationTimer.setInterval(1000);
    connect(&confirmationTimer, &QTimer::timeout, &confirmation, [&] {
        if (--secondsRemaining <= 0) {
            confirmation.done(0);
            return;
        }
        updateConfirmationText();
    });
    confirmationTimer.start();
    confirmation.exec();
    confirmationTimer.stop();

    if (confirmation.clickedButton() == keepDisplay) {
        setStatus("Confirmed " + output + ".");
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
    refreshOutputs();
}

void MainWindow::refreshOutputs()
{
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
            auto *tile = new MonitorTile(QRectF(0, 0, width, height), screen.name, screen.mode, true);
            tile->setPos((screen.x - minX) * scale, (screen.y - minY) * scale);
            displayScene_->addItem(tile);
        }
        qreal sceneHeight = (maxY - minY) * scale;
        qreal disabledX = 0;
        const qreal disabledY = sceneHeight + 28;
        qreal disabledHeight = 0;
        for (const Screen &screen : screens) {
            if (screen.enabled || !screen.connected || screen.width <= 0 || screen.height <= 0) continue;
            const qreal tileWidth = screen.width * scale;
            const qreal tileHeight = screen.height * scale;
            auto *tile = new MonitorTile(QRectF(0, 0, tileWidth, tileHeight), screen.name,
                                         screen.mode.isEmpty() ? "Disabled" : screen.mode + " · disabled", false);
            tile->setPos(disabledX, disabledY);
            displayScene_->addItem(tile);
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
            auto *tile = new MonitorTile(QRectF(0, 0, tileWidth, tileHeight), screen.name,
                                         screen.mode.isEmpty() ? "Disabled" : screen.mode + " · disabled", false);
            tile->setPos(disabledX, 0);
            displayScene_->addItem(tile);
            disabledX += tileWidth + 16;
            disabledHeight = qMax(disabledHeight, tileHeight);
        }
        displayScene_->setSceneRect(0, 0, qMax<qreal>(1, disabledX), qMax<qreal>(1, disabledHeight));
    }
    if (outputsList_->count() == 0) outputsList_->addItem("No outputs found");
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

bool MainWindow::isPlasmaSession() const
{
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
    return desktop.contains("KDE", Qt::CaseInsensitive) ||
           desktop.contains("Plasma", Qt::CaseInsensitive);
}

void MainWindow::setStatus(const QString &message, bool error)
{
    statusLabel_->setText(message);
    statusLabel_->setStyleSheet(error ? "color: #b42318" : "");
}

#include "mainwindow.moc"
