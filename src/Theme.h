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
//   [Syntax] default, comment, keyword, keyword2, string, number,
//            preproc, operator, special, error, heading
// Any key left out falls back to the matching built-in Tokyo Night value.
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
    // Geany-style: keywords and builtins italic instead of bold.
    // True for Catppuccin (matches Geany), false for Tokyo Night (VS Code style).
    bool italicKeywords = false;

    static QString dir();                 // <config>/Gilamp/themes/
    static QStringList builtinNames();    // Tokyo Night, Tokyo Night Storm, Tokyo Night Light
    static QStringList names();           // files on disk, or builtins if folder missing
    // Create themes/ + the 3 sample files, but ONLY if the folder does not
    // exist yet. Called when the theme dropdown is first opened, never at
    // startup, so a user who never touches themes gets no folder at all.
    static bool ensureSamples();
    static Theme load(const QString &name);   // builtin fallback if no file
    static Theme builtin(const QString &name);
};
