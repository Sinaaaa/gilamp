#include <QApplication>
#include "MainWindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("GiLamp"));

    const QStringList args = app.arguments();
    MainWindow w(args.size() > 1 ? args.at(1) : QString());
    w.show();               // window first; everything heavy is deferred (see MainWindow)
    return app.exec();
}
