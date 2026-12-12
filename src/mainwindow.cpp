#include "mainwindow.h"

#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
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
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionGraphicsItem>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QWidget>

namespace {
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
    backend_ = currentBackend();

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    auto *intro = new QLabel(
        "Create a virtual display for remote play and streaming.\n"
        "KDE Plasma uses KRFB and KScreen; GNOME uses Mutter and vmon.", central);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto *settings = new QGroupBox("New virtual display", central);
    auto *form = new QFormLayout(settings);
    nameEdit_ = new QLineEdit("Stream", settings);
    nameEdit_->setMaxLength(32);
    nameEdit_->setToolTip("Letters, numbers, hyphens, and underscores only.");
    passwordEdit_ = new QLineEdit(settings);
    passwordEdit_->setEchoMode(QLineEdit::Password);
    passwordEdit_->setPlaceholderText("Optional (KDE only)");
    passwordEdit_->setToolTip("Passed to krfb-virtualmonitor as --password.");
    resolutionBox_ = new QComboBox(settings);
    resolutionBox_->setEditable(true);
    resolutionBox_->addItems({"1920x1080", "2560x1440", "3840x2160", "1280x720", "1600x900"});
    refreshBox_ = new QComboBox(settings);
    refreshBox_->setEditable(true);
    refreshBox_->addItems({"60", "75", "90", "120", "144", "165", "240"});
    form->addRow("Display name", nameEdit_);
    form->addRow("VNC password", passwordEdit_);
    form->addRow("Resolution", resolutionBox_);
    form->addRow("Refresh rate (Hz)", refreshBox_);
    layout->addWidget(settings);

    auto *actions = new QHBoxLayout;
    startButton_ = new QPushButton("Create display", central);
    stopButton_ = new QPushButton("Stop selected", central);
    auto *refreshButton = new QPushButton("Refresh list", central);
    actions->addWidget(startButton_);
    actions->addWidget(stopButton_);
    actions->addWidget(refreshButton);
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
    disableOtherDisplays_ = new QCheckBox("Disable other displays (KDE only)", central);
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
    connect(disableOtherDisplays_, &QCheckBox::toggled, this, [this](bool enabled) {
        backend_ = currentBackend();
        if (backend_ != Backend::Kde) {
            disableOtherDisplays_->blockSignals(true);
            disableOtherDisplays_->setChecked(false);
            disableOtherDisplays_->blockSignals(false);
            setStatus("Disabling other displays is currently supported on KDE only.", true);
            return;
        }
        const QString selected = selectedOutputName();
        if (selected.isEmpty()) {
            disableOtherDisplays_->blockSignals(true);
            disableOtherDisplays_->setChecked(false);
            disableOtherDisplays_->blockSignals(false);
            setStatus("Select an output first.", true);
            return;
        }
        QString error;
        if (!setOnlySelectedKdeOutput(selected, enabled, &error)) {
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
                const bool restored = setOnlySelectedKdeOutput({}, false, &restoreError);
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
        if (backend_ == Backend::Gnome) {
            QString error;
            const QStringList outputs = readGnomeOutputNames(&error);
            for (const QString &output : outputs) {
                if (output.startsWith("Meta-") && !pendingExistingOutputs_.contains(output)) {
                    QSettings settings;
                    settings.setValue("gnome/managed/" + output, pendingUnit_);
                    modeTimer_->stop();
                    setStatus("Created " + output + " at " + pendingMode_ + " @ " + QString::number(pendingRefresh_) + " Hz.");
                    refreshOutputs();
                    return;
                }
            }
            if (++modeAttempts_ >= 20) {
                modeTimer_->stop();
                setStatus(error.isEmpty()
                              ? "The GNOME virtual display did not appear. Check that vmon and Mutter's virtual monitor API are available."
                              : "Could not inspect GNOME outputs: " + error,
                          true);
            }
            return;
        }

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
    backend_ = currentBackend();
    if (qEnvironmentVariable("XDG_SESSION_TYPE") != "wayland" || backend_ == Backend::Unsupported) {
        QMessageBox::warning(this, "Unsupported desktop", "Phantom supports KDE Plasma and GNOME Wayland sessions.");
        return;
    }
    if (backend_ == Backend::Gnome && !passwordEdit_->text().isEmpty()) {
        setStatus("VNC passwords are currently supported on KDE only.", true);
        return;
    }
    if (backend_ == Backend::Gnome &&
        (QStandardPaths::findExecutable("vmon").isEmpty() || QStandardPaths::findExecutable("gdctl").isEmpty())) {
        QMessageBox::warning(this, "GNOME backend unavailable",
                             "GNOME virtual displays require the vmon helper and Mutter's gdctl command. See the README for setup details.");
        return;
    }
    if (backend_ == Backend::Kde &&
        (QStandardPaths::findExecutable("krfb-virtualmonitor").isEmpty() ||
         QStandardPaths::findExecutable("kscreen-doctor").isEmpty())) {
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
    if (backend_ == Backend::Gnome) {
        QSettings settings;
        settings.beginGroup("gnome/managed");
        bool alreadyManaged = false;
        for (const QString &key : settings.childKeys()) {
            if (settings.value(key).toString() == pendingUnit_) alreadyManaged = true;
        }
        settings.endGroup();
        if (alreadyManaged) {
            setStatus("A GNOME display with that name is already managed. Stop it first or choose another name.", true);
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
    pendingExistingOutputs_.clear();
    if (backend_ == Backend::Gnome) {
        QString error;
        pendingExistingOutputs_ = readGnomeOutputNames(&error);
        if (!error.isEmpty()) {
            setStatus("Cannot inspect GNOME outputs: " + error, true);
            return;
        }
    }

    virtualMonitor_ = new QProcess(this);
    virtualMonitor_->setProgram("systemd-run");
    if (backend_ == Backend::Kde) {
        QStringList arguments{"--user", "--unit=" + pendingUnit_, "--collect",
                              QStandardPaths::findExecutable("krfb-virtualmonitor"), "--name", displayName,
                              "--resolution", pendingMode_};
        if (!passwordEdit_->text().isEmpty()) arguments << "--password" << passwordEdit_->text();
        virtualMonitor_->setArguments(arguments);
    } else {
        virtualMonitor_->setArguments({"--user", "--unit=" + pendingUnit_, "--collect",
                                       QStandardPaths::findExecutable("vmon"),
                                       pendingMode_ + "@" + QString::number(refresh) + "*"});
    }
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
    QString unit;
    if (backend_ == Backend::Kde && output.startsWith("Virtual-Phantom-")) {
        unit = "phantom-vdisplay-" + output.mid(QString("Virtual-").size());
    } else if (backend_ == Backend::Gnome) {
        QSettings settings;
        unit = settings.value("gnome/managed/" + output).toString();
    }
    if (!unit.startsWith("phantom-vdisplay-")) {
        setStatus("Select a Phantom-managed virtual display. Physical and unrelated outputs cannot be stopped here.", true);
        return;
    }
    QProcess service;
    service.start("systemctl", {"--user", "stop", unit + ".service"});
    if (!service.waitForStarted(1500) || !service.waitForFinished(5000) || service.exitCode() != 0) {
        setStatus("Could not stop the Phantom display service. Check that the user service is running.", true);
        return;
    }
    if (backend_ == Backend::Gnome) {
        QSettings settings;
        settings.remove("gnome/managed/" + output);
    }
    setStatus("Disabled " + output + ".");
    refreshOutputs();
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

bool MainWindow::setOnlySelectedKdeOutput(const QString &selectedOutput, bool enabled, QString *error)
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

void MainWindow::refreshOutputs()
{
    backend_ = currentBackend();
    if (backend_ == Backend::Gnome) {
        displayMap_->hide();
        outputsList_->show();
        QString error;
        const QStringList names = readGnomeOutputNames(&error);
        if (!error.isEmpty()) {
            setStatus("Cannot read GNOME outputs. Make sure gdctl is available in this Wayland session.", true);
            return;
        }
        QSettings settings;
        outputsList_->clear();
        int id = 1;
        for (const QString &name : names) {
            const bool managed = settings.contains("gnome/managed/" + name);
            const QString detail = managed ? "Phantom virtual display" :
                                   name.startsWith("Meta-") ? "GNOME virtual display" : "Connected display";
            outputsList_->addItem(QString("Output: %1 %2  connected  %3").arg(id++).arg(name, detail));
        }
        settings.beginGroup("gnome/managed");
        for (const QString &managedOutput : settings.childKeys()) {
            if (!names.contains(managedOutput)) settings.remove(managedOutput);
        }
        settings.endGroup();
        if (outputsList_->count() == 0) outputsList_->addItem("No outputs found");
        return;
    }

    if (backend_ != Backend::Kde) {
        displayMap_->hide();
        outputsList_->show();
        setStatus("This desktop session is not supported. Use KDE Plasma or GNOME on Wayland.", true);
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

MainWindow::Backend MainWindow::currentBackend() const
{
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
    if (desktop.contains("KDE", Qt::CaseInsensitive)) return Backend::Kde;
    if (desktop.contains("GNOME", Qt::CaseInsensitive)) return Backend::Gnome;
    return Backend::Unsupported;
}

QStringList MainWindow::readGnomeOutputNames(QString *error) const
{
    QProcess process;
    process.start("gdctl", {"show"});
    if (!process.waitForStarted(1500) || !process.waitForFinished(4000)) {
        if (error) *error = "gdctl could not run or timed out.";
        process.kill();
        return {};
    }
    if (process.exitCode() != 0) {
        if (error) *error = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
        return {};
    }
    QString text = QString::fromLocal8Bit(process.readAllStandardOutput());
    text.remove(QRegularExpression("\\x1B\\[[0-?]*[ -/]*[@-~]"));
    const QRegularExpression monitorPattern("\\bMonitor\\s+(\\S+)\\s*\\(");
    QStringList names;
    auto matches = monitorPattern.globalMatch(text);
    while (matches.hasNext()) {
        const QString name = matches.next().captured(1);
        if (!names.contains(name)) names.push_back(name);
    }
    return names;
}

void MainWindow::setStatus(const QString &message, bool error)
{
    statusLabel_->setText(message);
    statusLabel_->setStyleSheet(error ? "color: #b42318" : "");
}
