#pragma once
#include <QString>
struct Config {
    QString fontFamily = QStringLiteral("Monospace");
    int     fontSize   = 11;
    QString gutterFontFamily = QStringLiteral("Monospace");
    int     gutterFontSize   = 10;
    int     gutterDefaultWidth = -1;
    QString menuFontFamily = QStringLiteral("Sans Serif");
    QString theme = QStringLiteral("Tokyo Night Storm");
    int     menuFontSize = 11;
    static QString path();
    void load();
    void save() const;
};
