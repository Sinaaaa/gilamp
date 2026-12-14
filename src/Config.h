#pragma once
#include <QString>

// Stored in ~/.config/Gilamp/gilamp.conf (INI). Created with defaults on first launch.
struct Config {
    // Text font: the opened file only.
    QString fontFamily = QStringLiteral("Monospace");
    int     fontSize   = 11;
    // Gutter font: line numbers + fold boxes only. Size 10 is the baseline:
    // at 10 the fold boxes are 16px, and they scale proportionally with this size.
    QString gutterFontFamily = QStringLiteral("Monospace");
    int     gutterFontSize   = 10;
    // Gutter DEFAULT width: total gutter width in px (line numbers + fold strip)
    // loaded on every launch. -1 = automatic (fit the line numbers).
    // This is the persisted setting. A DRAG is only a session override:
    // it never overwrites this, and hiding the gutter is never persisted.
    int     gutterDefaultWidth = -1;

    static QString path();
    void load();              // creates the file if missing
    void save() const;
};
