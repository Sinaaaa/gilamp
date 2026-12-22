#pragma once
#include <QString>
struct Config {
    QString fontFamily = QStringLiteral("Monospace");
    int     fontSize   = 11;
    QString gutterFontFamily = QStringLiteral("Monospace");
    int     gutterFontSize   = 10;
    QString menuFontFamily = QStringLiteral("Sans Serif");
    QString theme = QStringLiteral("Tokyo Night Storm");
    int     rubberSpeed = 20;          // rubberband (drag-select) auto-scroll gear 1, lines per second
    double  rubberGear2 = 2.0;         // speed factor once the scroll has run for 3 seconds
    double  rubberGear3 = 5.0;         // speed factor 5 seconds after gear 2 (8 seconds total)
    int     rubberHorizontalSpeed = 50;   // horizontal rubberband auto-scroll, pixels per second, no gears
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
    int     searchHeightPct  = 20;   // results bar height after a search, % of window
    static QString path();
    void load();
    bool save() const;   // false if the file could not be written (e.g. root-owned config)
    // Italic fallback cache in the same file ([Cache] italicKey / italicFamily).
    // Goes through Config so root runs restore ownership exactly like save() does.
    static QString italicCacheFamily(const QString &key);
    static void saveItalicCache(const QString &key, const QString &family);
};
