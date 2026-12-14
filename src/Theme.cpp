#include "Theme.h"
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>

static QColor C(const char *h) { return QColor(QString::fromLatin1(h)); }

// ---- shared Tokyo Night syntax/UI, from the supplied tables ----
// Night and Storm share every colour except Editor Background:
//   Night = #1a1b26, Storm = #24283b. Light has its own table.
static Theme baseDark(const QString &name, const QColor &editorBg)
{
    Theme t; t.name = name;
    t.editorBackground = editorBg; t.editorForeground = C("#a9b1d6");
    t.caret = C("#c0caf5"); t.selection = C("#7aa2f7"); t.selectionText = C("#1a1b26");
    t.lineNumber = C("#565f89"); t.lineNumberBackground = editorBg;
    t.fold = C("#565f89"); t.foldBackground = editorBg;
    t.window = editorBg; t.windowText = C("#c0caf5");
    t.base = editorBg; t.alternateBase = (editorBg == C("#1a1b26")) ? C("#24283b") : C("#1a1b26");
    t.text = C("#a9b1d6"); t.button = t.alternateBase; t.buttonText = C("#c0caf5");
    t.highlight = C("#7aa2f7"); t.highlightedText = C("#1a1b26");
    t.mid = C("#565f89"); t.midlight = C("#9aa5ce"); t.dark = C("#1a1b26");
    t.shadow = C("#000000"); t.link = C("#7dcfff");
    t.syntax[Languages::Default]  = C("#c0caf5"); // variables, class names
    t.syntax[Languages::Comment]  = C("#565f89");
    t.syntax[Languages::Keyword]  = C("#bb9af7"); // control keywords, storage types
    t.syntax[Languages::Keyword2] = C("#7aa2f7"); // function names, types, CSS properties
    t.syntax[Languages::String]   = C("#9ece6a"); // strings, CSS class names
    t.syntax[Languages::Number]   = C("#ff9e64"); // numbers, booleans
    t.syntax[Languages::Preproc]  = C("#7dcfff"); // import/export, markdown headings
    t.syntax[Languages::Operator] = C("#c0caf5"); // operators/punctuation stay light, like VS Code
    t.syntax[Languages::Special]  = C("#2ac3de"); // language support functions
    t.syntax[Languages::Error]    = C("#f7768e"); // this, HTML elements, regex groups
    t.syntax[Languages::Heading]  = C("#7dcfff");
    return t;
}
static Theme baseLight()
{
    Theme t; t.name = QStringLiteral("Tokyo Night Light");
    t.editorBackground = C("#e6e7ed"); t.editorForeground = C("#343b58");
    t.caret = C("#343b58"); t.selection = C("#2959aa"); t.selectionText = C("#ffffff");
    t.lineNumber = C("#6c6e75"); t.lineNumberBackground = C("#e6e7ed");
    t.fold = C("#6c6e75"); t.foldBackground = C("#e6e7ed");
    t.window = C("#e6e7ed"); t.windowText = C("#343b58");
    t.base = C("#e6e7ed"); t.alternateBase = C("#d5d6db");
    t.text = C("#343b58"); t.button = C("#d5d6db"); t.buttonText = C("#343b58");
    t.highlight = C("#2959aa"); t.highlightedText = C("#ffffff");
    t.mid = C("#6c6e75"); t.midlight = C("#40434f"); t.dark = C("#343b58");
    t.shadow = C("#000000"); t.link = C("#0f4b6e");
    t.syntax[Languages::Default]  = C("#343b58");
    t.syntax[Languages::Comment]  = C("#6c6e75");
    t.syntax[Languages::Keyword]  = C("#5a3e8e");
    t.syntax[Languages::Keyword2] = C("#2959aa");
    t.syntax[Languages::String]   = C("#385f0d");
    t.syntax[Languages::Number]   = C("#965027");
    t.syntax[Languages::Preproc]  = C("#0f4b6e");
    t.syntax[Languages::Operator] = C("#343b58");
    t.syntax[Languages::Special]  = C("#006c86");
    t.syntax[Languages::Error]    = C("#8c4351");
    t.syntax[Languages::Heading]  = C("#2959aa");
    return t;
}

// ---- Catppuccin, official palette (catppuccin/catppuccin) ----
// Latte | Frappe | Macchiato | Mocha, in that column order in the source table.
// Syntax mapping follows the same convention as the Tokyo Night themes above
// and the Catppuccin editor ports: keywords mauve, functions/types blue,
// strings green, numbers peach, imports sky, builtins teal, self/this red,
// comments the muted overlay, operators/punctuation light text.
struct Cat { const char *base, *mantle, *crust, *surface0, *surface2,
             *overlay0, *overlay2, *text, *subtext1, *subtext0,
             *mauve, *blue, *green, *yellow, *peach, *sky, *teal, *red, *lavender, *sapphire; };
static Theme baseCatppuccin(const QString &name, const Cat &p, bool light)
{
    Theme t; t.name = name;
    t.editorBackground = C(p.base); t.editorForeground = C(p.subtext1);
    t.caret = C(p.text); t.selection = C(p.surface2); t.selectionText = C(p.text);
    t.lineNumber = C(p.overlay0); t.lineNumberBackground = C(p.base);
    t.fold = C(p.overlay0); t.foldBackground = C(p.base);
    t.window = C(p.base); t.windowText = C(p.text);
    t.base = C(p.base); t.alternateBase = C(p.mantle);
    t.text = C(p.subtext1); t.button = C(p.surface0); t.buttonText = C(p.text);
    t.highlight = C(p.mauve); t.highlightedText = light ? C(p.base) : C(p.crust);
    t.mid = C(p.overlay0); t.midlight = C(p.overlay2); t.dark = C(p.crust);
    t.shadow = C("#000000"); t.link = C(p.sapphire);
    t.syntax[Languages::Default]  = C(p.text);
    t.syntax[Languages::Comment]  = C(p.overlay0);
    // Geany's Catppuccin: keywords are RED, not mauve. (Tokyo Night keeps
    // its own purple via baseDark; this is Catppuccin only.)
    t.syntax[Languages::Keyword]  = C(p.red);
    t.syntax[Languages::Keyword2] = C(p.blue);
    // Geany's Catppuccin: strings are YELLOW, builtins are GREEN -- two
    // different colours, not one. That's why String and Special split here.
    t.syntax[Languages::String]   = C(p.yellow);
    t.italicKeywords = true;
    t.syntax[Languages::Number]   = C(p.peach);
    t.syntax[Languages::Preproc]  = C(p.sky);
    t.syntax[Languages::Operator] = C(p.text); // operators/punctuation stay light
    t.syntax[Languages::Special]  = C(p.green); // builtins / libraries
    t.syntax[Languages::Error]    = C(p.red);
    t.syntax[Languages::Heading]  = C(p.mauve);
    (void)p.subtext0;
    return t;
}
Theme Theme::builtin(const QString &name)
{
    if (name == QLatin1String("Tokyo Night")) return baseDark(name, C("#1a1b26"));
    if (name == QLatin1String("Tokyo Night Light")) return baseLight();
    // Catppuccin: base mantle crust surface0 surface2 overlay0 overlay2
    // text subtext1 subtext0 mauve blue green peach sky teal red lavender sapphire
    if (name == QLatin1String("Catppuccin Frappe")) return baseCatppuccin(name,
        {"#303446","#292c3c","#232634","#414559","#626880","#737994","#949cbb",
         "#c6d0f5","#b5bfe2","#a5adce","#ca9ee6","#8caaee","#a6d189","#e5c890","#ef9f76",
         "#99d1db","#81c8be","#e78284","#babbf1","#85c1dc"}, false);
    if (name == QLatin1String("Catppuccin Macchiato")) return baseCatppuccin(name,
        {"#24273a","#1e2030","#181926","#363a4f","#5b6078","#6e738d","#939ab7",
         "#cad3f5","#b8c0e0","#a5adcb","#c6a0f6","#8aadf4","#a6da95","#eed49f","#f5a97f",
         "#91d7e3","#8bd5ca","#ed8796","#b7bdf8","#7dc4e4"}, false);
    if (name == QLatin1String("Catppuccin Mocha")) return baseCatppuccin(name,
        {"#1e1e2e","#181825","#11111b","#313244","#585b70","#6c7086","#9399b2",
         "#cdd6f4","#bac2de","#a6adc8","#cba6f7","#89b4fa","#a6e3a1","#f9e2af","#fab387",
         "#89dceb","#94e2d5","#f38ba8","#b4befe","#74c7ec"}, false);
    if (name == QLatin1String("Catppuccin Latte")) return baseCatppuccin(name,
        {"#eff1f5","#e6e9ef","#dce0e8","#ccd0da","#acb0be","#9ca0b0","#7c7f93",
         "#4c4f69","#5c5f77","#6c6f85","#8839ef","#1e66f5","#40a02b","#df8e1d","#fe640b",
         "#04a5e5","#179299","#d20f39","#7287fd","#209fb5"}, true);
    return baseDark(QStringLiteral("Tokyo Night Storm"), C("#24283b")); // default
}
QStringList Theme::builtinNames()
{
    return { QStringLiteral("Tokyo Night Storm"), QStringLiteral("Tokyo Night"), QStringLiteral("Tokyo Night Light"),
             QStringLiteral("Catppuccin Frappe"), QStringLiteral("Catppuccin Macchiato"),
             QStringLiteral("Catppuccin Mocha"), QStringLiteral("Catppuccin Latte") };
}
QString Theme::dir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
         + QStringLiteral("/Gilamp/themes");
}
QStringList Theme::names()
{
    QDir d(dir());
    if (!d.exists()) return builtinNames();
    QStringList out;
    for (const QString &f : d.entryList({ QStringLiteral("*.ini") }, QDir::Files, QDir::Name)) {
        QSettings s(d.filePath(f), QSettings::IniFormat);
        out << s.value(QStringLiteral("Theme/name"), QFileInfo(f).baseName()).toString();
    }
    return out.isEmpty() ? builtinNames() : out;
}
static void writeSample(const QDir &d, const QString &file, const Theme &t)
{
    QFile f(d.filePath(file));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return;
    const auto hex = [](const QColor &c){ return c.name(QColor::HexRgb).toLatin1(); };
    QByteArray out;
    out += "; Copy this file, rename it, edit the hex values, restart the\n";
    out += "; theme dropdown to pick it up. Missing keys fall back to the built-in\n";
    out += "; Tokyo Night values, so a theme file only needs the keys it changes.\n";
    out += "[Theme]\nname=" + t.name.toUtf8() + "\n\n[UI]\n";
    out += "window=" + hex(t.window) + "\nwindowText=" + hex(t.windowText) + "\nbase=" + hex(t.base)
        + "\nalternateBase=" + hex(t.alternateBase) + "\ntext=" + hex(t.text)
        + "\nbutton=" + hex(t.button) + "\nbuttonText=" + hex(t.buttonText)
        + "\nhighlight=" + hex(t.highlight) + "\nhighlightedText=" + hex(t.highlightedText)
        + "\nmid=" + hex(t.mid) + "\nmidlight=" + hex(t.midlight) + "\ndark=" + hex(t.dark)
        + "\nshadow=" + hex(t.shadow) + "\nlink=" + hex(t.link) + "\n\n[Editor]\n";
    out += "background=" + hex(t.editorBackground) + "\nforeground=" + hex(t.editorForeground)
        + "\ncaret=" + hex(t.caret) + "\nselection=" + hex(t.selection)
        + "\nselectionText=" + hex(t.selectionText) + "\nlineNumber=" + hex(t.lineNumber)
        + "\nlineNumberBackground=" + hex(t.lineNumberBackground) + "\nfold=" + hex(t.fold)
        + "\nfoldBackground=" + hex(t.foldBackground) + "\n\n[Syntax]\n";
    static const char *keys[] = {"default","comment","keyword","keyword2","string","number","preproc","operator","special","error","heading"};
    for (int i = 0; i < Languages::CatCount; ++i) out += QByteArray(keys[i]) + "=" + hex(t.syntax[i]) + "\n";
    f.write(out);
}
bool Theme::ensureSamples()
{
    QDir d(dir());
    if (d.exists()) return false;               // already created once: never overwrite user edits
    if (!d.mkpath(QStringLiteral("."))) return false;
    writeSample(d, QStringLiteral("tokyo-night-storm.ini"), builtin(QStringLiteral("Tokyo Night Storm")));
    writeSample(d, QStringLiteral("tokyo-night.ini"),       builtin(QStringLiteral("Tokyo Night")));
    writeSample(d, QStringLiteral("tokyo-night-light.ini"), builtin(QStringLiteral("Tokyo Night Light")));
    writeSample(d, QStringLiteral("catppuccin-frappe.ini"),     builtin(QStringLiteral("Catppuccin Frappe")));
    writeSample(d, QStringLiteral("catppuccin-macchiato.ini"),  builtin(QStringLiteral("Catppuccin Macchiato")));
    writeSample(d, QStringLiteral("catppuccin-mocha.ini"),      builtin(QStringLiteral("Catppuccin Mocha")));
    writeSample(d, QStringLiteral("catppuccin-latte.ini"),      builtin(QStringLiteral("Catppuccin Latte")));
    return true;
}
Theme Theme::load(const QString &name)
{
    Theme t = builtin(name);
    QDir d(dir());
    if (!d.exists()) return t;
    for (const QString &f : d.entryList({ QStringLiteral("*.ini") }, QDir::Files)) {
        QSettings s(d.filePath(f), QSettings::IniFormat);
        if (s.value(QStringLiteral("Theme/name"), QFileInfo(f).baseName()).toString() != name) continue;
        const auto col = [&](const char *group, const char *key, const QColor &fallback){
            return QColor(s.value(QString::fromLatin1(group) + QLatin1Char('/') + QString::fromLatin1(key),
                                  fallback.name(QColor::HexRgb)).toString());
        };
        t.name = name;
        t.window = col("UI","window",t.window); t.windowText = col("UI","windowText",t.windowText);
        t.base = col("UI","base",t.base); t.alternateBase = col("UI","alternateBase",t.alternateBase);
        t.text = col("UI","text",t.text); t.button = col("UI","button",t.button);
        t.buttonText = col("UI","buttonText",t.buttonText); t.highlight = col("UI","highlight",t.highlight);
        t.highlightedText = col("UI","highlightedText",t.highlightedText); t.mid = col("UI","mid",t.mid);
        t.midlight = col("UI","midlight",t.midlight); t.dark = col("UI","dark",t.dark);
        t.shadow = col("UI","shadow",t.shadow); t.link = col("UI","link",t.link);
        t.editorBackground = col("Editor","background",t.editorBackground);
        t.editorForeground = col("Editor","foreground",t.editorForeground);
        t.caret = col("Editor","caret",t.caret); t.selection = col("Editor","selection",t.selection);
        t.selectionText = col("Editor","selectionText",t.selectionText);
        t.lineNumber = col("Editor","lineNumber",t.lineNumber);
        t.lineNumberBackground = col("Editor","lineNumberBackground",t.lineNumberBackground);
        t.fold = col("Editor","fold",t.fold); t.foldBackground = col("Editor","foldBackground",t.foldBackground);
        static const char *keys[] = {"default","comment","keyword","keyword2","string","number","preproc","operator","special","error","heading"};
        for (int i = 0; i < Languages::CatCount; ++i)
            t.syntax[i] = col("Syntax", keys[i], t.syntax[i]);
        return t;
    }
    return t;
}
