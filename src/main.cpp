#include "mainwindow.h"

#include <QApplication>
#include <QMessageBox>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName("Phantom");
    QApplication::setApplicationVersion("0.1.0");
    QApplication::setOrganizationName("Phantom");

    MainWindow window;
    window.show();
    return app.exec();
}
