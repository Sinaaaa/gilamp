#pragma once
#include <QString>
struct Config {
    QString fontFamily = QStringLiteral("Monospace");
    int     fontSize   = 11;
    QString gutterFontFamily = QStringLiteral("Monospace");
    int     gutterFontSize   = 10;
    QString menuFontFamily = QStringLiteral("Sans Serif");
    QString theme = QStringLiteral("Tokyo Night Storm");
    int     rubberSpeed = 20;          // rubberband (drag-select) auto-scroll, lines per second
    double  rubberMultiplier = 3.0;    // speed factor once the scroll has run for 3 seconds
    int     rubberFps = 120;           // rubberband render frame rate
    int     vScrollThicknessDivisor = 240;   // vertical painted tab = round(screen width / this), lower = thicker
    int     hScrollThicknessDivisor = 270;   // horizontal painted tab = round(screen height / this), lower = thicker
    int     hScrollMaxLengthDivisor = 48;    // bottom painted tab max length = screen width / this, lower = longer
    int     vScrollMinLengthDivisor = 27;    // right painted tab min length = screen height / this, lower = longer
    bool    hotSwap = true;   // code colours: green -> orange, purple -> faded pink (any theme)
    int     menuFontSize = 11;
    int     menuMarginH = 3;   // space between menu text and the left/right edge of its highlight, px
    int     menuMarginV = 3;   // ... and the top/bottom edge, px (0 = text touches the edge)
    QString searchFontFamily = QStringLiteral("Monospace");   // bottom search-results bar
    int     searchFontSize   = 10;
    int     searchHeightPct  = 20;   // max results bar height after a search, % of window
    static QString path();
    void load();
    void save() const;
};
