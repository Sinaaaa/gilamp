#pragma once
#include <QColor>
#include <QString>
#include <QStringList>
#include "Languages.h"

// A theme is a built-in colour set (see Theme.cpp). Nothing is read from or written to disk.
// It controls the WHOLE window, not just code:
//   UI      Qt palette colours (window, text, button, highlight, ...)
//   Editor  background, foreground, caret, selection, line numbers, fold margin
//   Syntax  one colour per kind of syntax element (see Languages::Cat)
//   Style   font style (bold / italic) per syntax category
struct Theme {
    QString name;
    // UI (Qt palette)
    QColor window, windowText, base, alternateBase, text, button, buttonText;
    QColor highlight, highlightedText, mid, midlight, dark, shadow, link;
    // Editor
    QColor editorBackground, editorForeground, caret, selection, selectionText;
    QColor lineNumber, lineNumberBackground, fold, foldBackground;
    // Syntax, indexed by Languages::Cat
    QColor syntax[Languages::CatCount];
    // Font style per category: Languages::FsBold | Languages::FsItalic
    int fontStyle[Languages::CatCount] = {};

    // Hue-based "hot swap", applied at runtime on top of ANY theme (built-in, edited or future):
    // every syntax colour that is mostly green becomes the theme's own orange (slightly golden so
    // strings stay distinguishable from numbers), every mostly-purple one becomes a faded pink of
    // the same lightness. Theme files on disk are never touched.
    void hotSwapGreenPurple();

    static QStringList builtinNames();    // Tokyo Night (Storm/Night/Light), Catppuccin (4), ...
    static QStringList names();           // same as builtinNames(), for the preferences dropdown
    static Theme builtin(const QString &name);   // unknown name -> Tokyo Night Storm
};
