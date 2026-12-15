#pragma once
#include <QColor>
#include <QString>
#include <QStringList>
#include "Languages.h"

// A theme is one .ini file in <config>/Gilamp/themes/.
// Users copy a sample and edit the hex values; no code changes needed.
// Keys are grouped so a theme controls the WHOLE window, not just code:
//   [Theme]  name = ...
//   [UI]     window, windowText, base, alternateBase, text, button,
//            buttonText, highlight, highlightedText, mid, midlight,
//            dark, shadow, link
//   [Editor] background, foreground, caret, selection, selectionText,
//            lineNumber, lineNumberBackground, fold, foldBackground
//   [Syntax] one colour per kind of syntax element (see Languages::Cat):
//            default, comment, keyword, function, type, class, string, doc, number,
//            constant, property, tag, attribute, preproc, operator, builtin,
//            this, escape, regex, link, error, heading
//   [Style]  same keys as [Syntax]; value is none, bold, italic or "bold italic"
// Any key left out falls back to the built-in theme of the same name.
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

    static QString dir();                 // <config>/Gilamp/themes/
    static QStringList builtinNames();    // Tokyo Night (Storm/Night/Light), Catppuccin (4)
    static QStringList names();           // files on disk, or builtins if folder missing
    // Create themes/ + the sample files, but ONLY if the folder does not
    // exist yet. Called when the theme dropdown is first opened, never at
    // startup, so a user who never touches themes gets no folder at all.
    static bool ensureSamples();
    static Theme load(const QString &name);   // builtin fallback if no file
    static Theme builtin(const QString &name);
};
