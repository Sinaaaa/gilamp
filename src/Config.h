#pragma once
#include <QString>

// Stored in ~/.config/Gilamp/gilamp.conf (INI). Created with defaults on first launch.
struct Config {
    // Text font: the opened file only.
    QString fontFamily = QStringLiteral("Monospace");
    int     fontSize   = 11;
    // Gutter font: line numbers + fold boxes only. Size 10 is the baseline:
    // at 10 the fold boxes are the old 16px, and they scale proportionally
    // with this size (20 -> 32px boxes, 5 -> 8px boxes). This IS a setting,
    // so it is persisted -- unlike the dragged gutter WIDTH / hidden state,
    // which stays session-only and is never written to disk.
    QString gutterFontFamily = QStringLiteral("Monospace");
    int     gutterFontSize   = 10;

    static QString path();
    void load();              // creates the file if missing
    void save() const;
};
