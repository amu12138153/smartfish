#include <QApplication>

#include "ui/mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    const QString port = app.arguments().value(
        1,
        "/dev/ttyUSB0"
    );

    MainWindow window(port);

    window.show();

    return app.exec();
}