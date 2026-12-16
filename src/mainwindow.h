#pragma once

#include <QMainWindow>
#include <QKeySequence>
#include <QProcess>
#include <QStringList>
#include <QTimer>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QCheckBox;
class QGraphicsScene;
class QGraphicsView;
class QKeySequenceEdit;
class QMenu;
class QPlainTextEdit;
class QSystemTrayIcon;

class MainWindow final : public QMainWindow
{
public:
    explicit MainWindow(QWidget *parent = nullptr);
    bool startsMinimized() const;
    static QStringList profileNames();
    void startProfile(const QString &profile);

private:
    void startDisplay();
    void stopDisplay();
    void refreshOutputs();
    bool setOnlySelectedOutput(const QString &selectedOutput, bool enabled, QString *error = nullptr);
    bool restorePhysicalDisplays(QString *error = nullptr);
    bool stopDisplayUnit(const QString &output, QString *error = nullptr);
    bool setPersistentOutput(const QString &output, bool enabled, QString *error = nullptr);
    bool removePersistentOutput(const QString &output, QString *error = nullptr);
    bool ensureUserLinger(QString *error = nullptr);
    void checkOutputSafety();
    void notifyUser(const QString &title, const QString &message, bool error = false);
    void clearSafetyRecoveryState();
    void updatePersistenceToggle();
    void resetDisplays();
    void showSettings();
    void showDiagnostics();
    QString diagnosticsReport(QStringList *issues, bool includeLogs) const;
    void showWindow();
    void hideWindow();
    void updateTrayActions();
    void refreshProfiles();
    void saveProfile();
    void deleteProfile();
    void loadProfile(const QString &profile);
    void updateProfileTrayMenu();
    void updateStreamingIntegration();
    void beginStreamingSession();
    void finishStreamingSession();
    void stopStreamingDisplay();
    void setAutostartEnabled(bool enabled, QString *error = nullptr);
    void closeEvent(QCloseEvent *event) override;
    bool registerGlobalShortcut(const QKeySequence &shortcut, QString *error = nullptr);
    void confirmCreatedDisplay();

private:
    void setStatus(const QString &message, bool error = false);
    bool runKScreenDoctor(const QStringList &arguments, QString *error = nullptr);
    bool hasDisplayConflict(const QString &output, QString *error = nullptr) const;
    bool isPlasmaSession() const;
    QString selectedOutputName() const;
    void updateDisplayProfileControl();

    QLineEdit *nameEdit_ = nullptr;
    QLineEdit *passwordEdit_ = nullptr;
    QCheckBox *disableOtherDisplays_ = nullptr;
    QCheckBox *startOnLogin_ = nullptr;
    QCheckBox *startMinimized_ = nullptr;
    QCheckBox *autostartEnabled_ = nullptr;
    QCheckBox *profileStartOnLogin_ = nullptr;
    QCheckBox *sunshineEnabled_ = nullptr;
    QCheckBox *moonlightEnabled_ = nullptr;
    QCheckBox *steamEnabled_ = nullptr;
    QGraphicsScene *displayScene_ = nullptr;
    QGraphicsView *displayMap_ = nullptr;
    QStringList previouslyEnabledOutputs_;
    QStringList recentOperations_;
    bool disabledPhysicalOutput_ = false;
    QComboBox *resolutionBox_ = nullptr;
    QComboBox *refreshBox_ = nullptr;
    QComboBox *profileBox_ = nullptr;
    QComboBox *displayProfileBox_ = nullptr;
    QComboBox *sunshineProfile_ = nullptr;
    QComboBox *moonlightProfile_ = nullptr;
    QComboBox *steamProfile_ = nullptr;
    QListWidget *outputsList_ = nullptr;
    QLabel *statusLabel_ = nullptr;
    QPushButton *startButton_ = nullptr;
    QPushButton *stopButton_ = nullptr;
    QPushButton *assignProfileButton_ = nullptr;
    QProcess *virtualMonitor_ = nullptr;
    QTimer *modeTimer_ = nullptr;
    QTimer *streamingTimer_ = nullptr;
    QTimer *safetyTimer_ = nullptr;
    QString pendingOutput_;
    QString pendingMode_;
    QString pendingUnit_;
    int pendingWidth_ = 0;
    int pendingHeight_ = 0;
    int pendingRefresh_ = 0;
    int modeAttempts_ = 0;
    bool pendingPersistence_ = false;
    bool persistenceConfiguredForNextStart_ = false;
    bool pendingDisableOtherDisplays_ = false;
    bool streamingSessionActive_ = false;
    bool streamingStopRequested_ = false;
    bool streamingConfirmationActive_ = false;
    QString streamingManagedOutput_;
    QString safetyTargetOutput_;
    qint64 safetyRecoveryGraceUntilMs_ = 0;
    int safetyRecoveryFailures_ = 0;
    bool safetyRecoveryAlerted_ = false;
    QKeySequence resetShortcut_;
    QSystemTrayIcon *trayIcon_ = nullptr;
    QMenu *trayMenu_ = nullptr;
    QMenu *profileMenu_ = nullptr;
};
