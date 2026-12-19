#include <QApplication>
#include "MainWindow.h"
#include "ModernStyle.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setStyle(new ModernStyle);   // flat combos/spinboxes/buttons/header, before any widget exists
    QApplication::setApplicationName(QStringLiteral("GiLamp"));
    QApplication::setDesktopFileName(QStringLiteral("gilamp"));      // matches gilamp.desktop (Wayland app-id / taskbar icon)
    // window icon: set by MainWindow once the window is up (the icon-theme lookup is slow-ish)

    const QStringList args = app.arguments();
    MainWindow w(args.size() > 1 ? args.at(1) : QString());
    w.show();               // window first; everything heavy is deferred (see MainWindow)
    return app.exec();
}
