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
    bool    hotSwap = true;   // code colours: green -> orange, purple -> faded pink (any theme)
    int     menuFontSize = 11;
    QString searchFontFamily = QStringLiteral("Monospace");   // bottom search-results bar
    int     searchFontSize   = 10;
    int     searchHeightPct  = 20;   // results bar height after a search, % of window
    int     replaceHeightPct = 10;   // results bar height after a replace, % of window
    static QString path();
    void load();
    void save() const;
};
