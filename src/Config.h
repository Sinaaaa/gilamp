#pragma once
#include <QString>

// Stored in ~/.config/Gilamp/gilamp.conf (INI). Created with defaults on first launch.
struct Config {
    QString fontFamily = QStringLiteral("Monospace");
    int     fontSize   = 11;

    static QString path();
    void load();              // creates the file if missing
    void save() const;
};
