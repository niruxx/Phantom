#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QIcon>
#include <QStyleFactory>
#include <QMessageBox>
#include <QSettings>
#include <QTextStream>
#include <QTimer>

int main(int argc, char *argv[])
{
    const bool hadStyleOverride = qEnvironmentVariableIsSet("QT_STYLE_OVERRIDE");
    const QByteArray previousStyleOverride = qgetenv("QT_STYLE_OVERRIDE");
    qputenv("QT_STYLE_OVERRIDE", "Fusion");
    QApplication app(argc, argv);
    if (hadStyleOverride) qputenv("QT_STYLE_OVERRIDE", previousStyleOverride);
    else qunsetenv("QT_STYLE_OVERRIDE");
    QApplication::setApplicationName("Phantom");
    QApplication::setApplicationVersion("0.1.0");
    QApplication::setOrganizationName("Phantom");
    QApplication::setWindowIcon(QIcon::fromTheme("org.phantom.VirtualDisplay"));
    QApplication::setStyle(QStyleFactory::create("Fusion"));

    QCommandLineParser parser;
    parser.setApplicationDescription("KDE Plasma virtual display manager");
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption listProfilesOption("list-profiles", "List saved display profiles.");
    const QCommandLineOption startProfileOption("start-profile", "Start a saved display profile.", "name");
    parser.addOption(listProfilesOption);
    parser.addOption(startProfileOption);
    parser.process(app);
    if (parser.isSet(listProfilesOption)) {
        QTextStream output(stdout);
        for (const QString &profile : MainWindow::profileNames()) output << profile << '\n';
        return 0;
    }
    MainWindow window;
    QString profileToStart = parser.value(startProfileOption);
    if (profileToStart.isEmpty()) {
        QSettings settings;
        profileToStart = settings.value("startup/profile").toString();
    }
    if (!profileToStart.isEmpty()) {
        QTimer::singleShot(0, &window, [&window, profileToStart] {
            window.startProfile(profileToStart);
        });
    }
    if (window.startsMinimized()) {
        window.hide();
    } else {
        window.show();
    }
    return app.exec();
}
