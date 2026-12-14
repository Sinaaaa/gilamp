#pragma once
#include <QString>
struct Config {
    QString fontFamily = QStringLiteral("Monospace");
    int     fontSize   = 11;
    QString gutterFontFamily = QStringLiteral("Monospace");
    int     gutterFontSize   = 10;
    int     gutterDefaultWidth = -1;
    static QString path();
    void load();
    void save() const;
};
