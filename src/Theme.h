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
    // Opaque caret-line colour: alternateBase blended 65% into the editor
    // background. The Scintilla caret line and the search results panel
    // share this exact calculation, so the panel is darker or lighter
    // than the editor exactly as the active line is, theme by theme.
    QColor caretLineBackground() const
    {
        const double k = 0.65;   // strength of the tint
        return QColor(qRound(editorBackground.red()   + (alternateBase.red()   - editorBackground.red())   * k),
                      qRound(editorBackground.green() + (alternateBase.green() - editorBackground.green()) * k),
                      qRound(editorBackground.blue()  + (alternateBase.blue()  - editorBackground.blue())  * k));
    }
    // Syntax, indexed by Languages::Cat
    // Section-title accent (Preferences): the theme's own orange. Picks, among the syntax colours, the
    // most saturated one whose hue lies within 40 degrees of orange (30); themes with no orange at all
    // (e.g. a purple Number) fall back to the Constant colour. Call after hotSwapGreenPurple().
    QColor headingAccent() const
    {
        QColor best = syntax[Languages::Constant];
        double bestScore = -1;
        for (int i = 0; i < Languages::CatCount; ++i) {
            if (i == Languages::Comment || i == Languages::Default) continue;
            const QColor c = syntax[i];
            const double h = c.hslHueF() * 360.0, sat = c.hslSaturationF();
            if (h < 0 || sat < 0.35) continue;
            const double dist = qAbs(h - 30.0);
            if (dist > 40.0) continue;
            const double score = sat * (1.0 - dist / 40.0);
            if (score > bestScore) { bestScore = score; best = c; }
        }
        return best;
    }
    QColor syntax[Languages::CatCount];
    // Font style per category: Languages::FsBold | Languages::FsItalic
    int fontStyle[Languages::CatCount] = {};
    // Contextual recolour pass (MainWindow.cpp): which category colour each
    // contextual kind takes. Defaults are the semantic categories; every theme
    // family overrides them from its upstream audit (applyCtx in Theme.cpp).
    Languages::Cat ctxClass    = Languages::Type;     // class/type names
    Languages::Cat ctxProperty = Languages::Property; // obj.prop, object keys
    Languages::Cat ctxFunction = Languages::Function; // calls and definitions
    Languages::Cat ctxConstant = Languages::Constant; // ALL_CAPS names
    Languages::Cat ctxDecl     = Languages::Keyword;  // var/let/const/class/function...
    Languages::Cat ctxThis     = Languages::This;     // this/super/self
    Languages::Cat ctxSupport  = Languages::Default;  // console/window/document...
    Languages::Cat ctxType     = Languages::Keyword;  // primitive types lexed as keywords (int, void...)
    // Which category's font style (bold/italic) each contextual kind takes.
    // Separate from the colour above: Noctis class names take the Link colour
    // but the Class italic, declaration keywords the Tag colour and no bold.
    Languages::Cat ctxClassFs    = Languages::Type;   // matches ctxClass colour by default
    Languages::Cat ctxPropertyFs = Languages::Property;
    Languages::Cat ctxFunctionFs = Languages::Function;
    Languages::Cat ctxConstantFs = Languages::Constant;
    Languages::Cat ctxDeclFs     = Languages::Keyword;
    Languages::Cat ctxThisFs     = Languages::This;
    Languages::Cat ctxSupportFs  = Languages::Default;
    Languages::Cat ctxTypeFs     = Languages::Keyword;

    // Hue-based "hot swap", applied at runtime on top of ANY theme (built-in, edited or future):
    // every syntax colour that is mostly green becomes the theme's own orange (slightly golden so
    // strings stay distinguishable from numbers), every mostly-purple one becomes a faded pink of
    // the same lightness. Theme files on disk are never touched.
    void hotSwapGreenPurple();

    static QStringList builtinNames();    // Tokyo Night (Storm/Night/Moon/Light), Catppuccin (4), ...
    static QStringList names();           // same as builtinNames(), for the preferences dropdown
    static Theme builtin(const QString &name);   // unknown name -> Tokyo Night Storm
};
