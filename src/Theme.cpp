#include "Theme.h"
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>

static QColor C(const char *h) { return QColor(QString::fromLatin1(h)); }

// ---- Tokyo Night, colour-for-colour from the official VS Code theme ----
// (enkia/tokyo-night-vscode-theme, Storm json + website screenshot). Night and Storm share
// every colour except Editor Background (Night = #1a1b26, Storm = #24283b) and the comment
// colour. Scope -> category: keyword/storage = purple, entity.name.function = blue,
// support.class/type = teal, string = green, constant.numeric/constant.language/css values =
// orange, keyword.operator + punctuation = light cyan, entity.name.tag = red, html attribute =
// purple, variable.language (this/self) = red, css class = green, css property = blue.
static Theme baseDark(const QString &name, const QColor &editorBg, const QColor &comment)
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
    using namespace Languages;
    t.syntax[Default]   = C("#c0caf5"); // variables
    t.syntax[Comment]   = comment;
    t.syntax[Keyword]   = C("#bb9af7"); // keyword, storage.type
    t.syntax[Function]  = C("#7aa2f7"); // entity.name.function
    t.syntax[Type]      = C("#2ac3de"); // support.class / support.type, css tags
    t.syntax[Class]     = C("#9ece6a"); // css class selectors
    t.syntax[String]    = C("#9ece6a");
    t.syntax[Doc]       = C("#9ece6a"); // python """ blocks: the theme's usual green
    t.syntax[Number]    = C("#ff9e64"); // constant.numeric
    t.syntax[Constant]  = C("#ff9e64"); // constant.language, css values
    t.syntax[Property]  = C("#7aa2f7"); // css property names, json keys
    t.syntax[Tag]       = C("#f7768e"); // entity.name.tag
    t.syntax[Attribute] = C("#bb9af7"); // html attributes, css pseudo-classes
    t.syntax[Preproc]   = C("#73daca"); // meta.preprocessor
    t.syntax[Operator]  = C("#89ddff"); // keyword.operator, punctuation
    t.syntax[Builtin]   = C("#2ac3de"); // support.function
    t.syntax[This]      = C("#f7768e"); // variable.language
    t.syntax[Escape]    = C("#89ddff"); // constant.character.escape
    t.syntax[Regex]     = C("#b4f9f8"); // string.regexp
    t.syntax[Link]      = C("#73daca"); // markdown links
    t.syntax[Error]     = C("#ff5370"); // invalid
    t.syntax[Heading]   = C("#89ddff"); // markdown h1
    t.fontStyle[Comment] = FsItalic;
    t.fontStyle[Heading] = FsBold;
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
    using namespace Languages;
    t.syntax[Default]   = C("#343b58");
    t.syntax[Comment]   = C("#888b94");
    t.syntax[Keyword]   = C("#65359d");
    t.syntax[Function]  = C("#2959aa");
    t.syntax[Type]      = C("#006c86");
    t.syntax[Class]     = C("#385f0d");
    t.syntax[String]    = C("#385f0d");
    t.syntax[Doc]       = C("#385f0d");
    t.syntax[Number]    = C("#965027");
    t.syntax[Constant]  = C("#965027");
    t.syntax[Property]  = C("#2959aa");
    t.syntax[Tag]       = C("#8c4351");
    t.syntax[Attribute] = C("#65359d");
    t.syntax[Preproc]   = C("#33635c");
    t.syntax[Operator]  = C("#006c86");
    t.syntax[Builtin]   = C("#006c86");
    t.syntax[This]      = C("#8c4351");
    t.syntax[Escape]    = C("#363c4d");
    t.syntax[Regex]     = C("#3e6968");
    t.syntax[Link]      = C("#33635c");
    t.syntax[Error]     = C("#942f2f");
    t.syntax[Heading]   = C("#363c4d");
    t.fontStyle[Comment] = FsItalic;
    t.fontStyle[Heading] = FsBold;
    return t;
}

// ---- Catppuccin, official palette (catppuccin/catppuccin) ----
// Latte | Frappe | Macchiato | Mocha. Syntax mapping follows the OFFICIAL VS Code port
// (catppuccin/vscode, src/theme/tokens), not Geany's: keywords/storage/primitive types mauve,
// functions blue (italic), types and classes yellow (italic), strings green, numbers and
// constants peach, operators teal, built-ins and this/self red, escapes and regex pink,
// preprocessor yellow, css properties blue, html tags blue, attributes yellow, comments overlay2.
struct Cat { const char *base, *mantle, *crust, *surface0, *surface2,
             *overlay0, *overlay2, *text, *subtext1, *subtext0,
             *mauve, *blue, *green, *yellow, *peach, *sky, *teal, *red, *lavender, *sapphire, *pink; };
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
    using namespace Languages;
    t.syntax[Default]   = C(p.text);
    t.syntax[Comment]   = C(p.overlay2);
    t.syntax[Keyword]   = C(p.mauve);
    t.syntax[Function]  = C(p.blue);
    t.syntax[Type]      = C(p.yellow);
    t.syntax[Class]     = C(p.yellow);
    t.syntax[String]    = C(p.green);
    t.syntax[Doc]       = C(p.green);
    t.syntax[Number]    = C(p.peach);
    t.syntax[Constant]  = C(p.peach);
    t.syntax[Property]  = C(p.blue);
    t.syntax[Tag]       = C(p.blue);
    t.syntax[Attribute] = C(p.yellow);
    t.syntax[Preproc]   = C(p.yellow);
    t.syntax[Operator]  = C(p.teal);
    t.syntax[Builtin]   = C(p.red);
    t.syntax[This]      = C(p.red);
    t.syntax[Escape]    = C(p.pink);
    t.syntax[Regex]     = C(p.pink);
    t.syntax[Link]      = C(p.lavender);
    t.syntax[Error]     = C(p.red);
    t.syntax[Heading]   = C(p.red);
    t.fontStyle[Comment]  = FsItalic;
    t.fontStyle[Function] = FsItalic;
    t.fontStyle[Type]     = FsItalic;
    t.fontStyle[Heading]  = FsBold;
    (void)p.subtext0; (void)p.sky;
    return t;
}
static Theme makeDracula()
{
    Theme t; t.name = QStringLiteral("Dracula");
    t.window = C("#282a36"); t.windowText = C("#f8f8f2");
    t.base = C("#282a36"); t.alternateBase = C("#21222c");
    t.text = C("#f8f8f2"); t.button = C("#343746"); t.buttonText = C("#f8f8f2");
    t.highlight = C("#44475a"); t.highlightedText = C("#f8f8f2");
    t.mid = C("#44475a"); t.midlight = C("#6272a4"); t.dark = C("#191a21");
    t.shadow = C("#191a21"); t.link = C("#8be9fd");
    t.editorBackground = C("#282a36"); t.editorForeground = C("#f8f8f2");
    t.caret = C("#f8f8f2"); t.selection = C("#44475a"); t.selectionText = C("#f8f8f2");
    t.lineNumber = C("#6272a4"); t.lineNumberBackground = C("#282a36");
    t.fold = C("#6272a4"); t.foldBackground = C("#343746");
    using namespace Languages;
    t.syntax[Default]   = C("#f8f8f2");
    t.syntax[Comment]   = C("#6272a4");
    t.syntax[Keyword]   = C("#ff79c6");
    t.syntax[Function]  = C("#50fa7b");
    t.syntax[Type]      = C("#8be9fd");
    t.syntax[Class]     = C("#8be9fd");
    t.syntax[String]    = C("#f1fa8c");
    t.syntax[Doc]       = C("#f1fa8c");
    t.syntax[Number]    = C("#bd93f9");
    t.syntax[Constant]  = C("#bd93f9");
    t.syntax[Property]  = C("#f8f8f2");
    t.syntax[Tag]       = C("#ff79c6");
    t.syntax[Attribute] = C("#50fa7b");
    t.syntax[Preproc]   = C("#ff79c6");
    t.syntax[Operator]  = C("#ff79c6");
    t.syntax[Builtin]   = C("#8be9fd");
    t.syntax[This]      = C("#bd93f9");
    t.syntax[Escape]    = C("#ff79c6");
    t.syntax[Regex]     = C("#ff5555");
    t.syntax[Link]      = C("#8be9fd");
    t.syntax[Error]     = C("#ff5555");
    t.syntax[Heading]   = C("#bd93f9");
    t.fontStyle[Comment] = FsItalic;
    t.fontStyle[Heading] = FsBold;
    return t;
}
static Theme makeEverforest()
{
    Theme t; t.name = QStringLiteral("Everforest");
    t.window = C("#2d353b"); t.windowText = C("#d3c6aa");
    t.base = C("#2d353b"); t.alternateBase = C("#232a2e");
    t.text = C("#d3c6aa"); t.button = C("#343f44"); t.buttonText = C("#d3c6aa");
    t.highlight = C("#543a48"); t.highlightedText = C("#d3c6aa");
    t.mid = C("#7a8478"); t.midlight = C("#859289"); t.dark = C("#232a2e");
    t.shadow = C("#232a2e"); t.link = C("#7fbbb3");
    t.editorBackground = C("#2d353b"); t.editorForeground = C("#d3c6aa");
    t.caret = C("#d3c6aa"); t.selection = C("#543a48"); t.selectionText = C("#d3c6aa");
    t.lineNumber = C("#7a8478"); t.lineNumberBackground = C("#2d353b");
    t.fold = C("#7a8478"); t.foldBackground = C("#343f44");
    using namespace Languages;
    t.syntax[Default]   = C("#d3c6aa");
    t.syntax[Comment]   = C("#859289");
    t.syntax[Keyword]   = C("#e67e80");
    t.syntax[Function]  = C("#a7c080");
    t.syntax[Type]      = C("#dbbc7f");
    t.syntax[Class]     = C("#e69875");
    t.syntax[String]    = C("#a7c080");
    t.syntax[Doc]       = C("#a7c080");
    t.syntax[Number]    = C("#d699b6");
    t.syntax[Constant]  = C("#83c092");
    t.syntax[Property]  = C("#7fbbb3");
    t.syntax[Tag]       = C("#e69875");
    t.syntax[Attribute] = C("#d699b6");
    t.syntax[Preproc]   = C("#d699b6");
    t.syntax[Operator]  = C("#e69875");
    t.syntax[Builtin]   = C("#a7c080");
    t.syntax[This]      = C("#e67e80");
    t.syntax[Escape]    = C("#a7c080");
    t.syntax[Regex]     = C("#a7c080");
    t.syntax[Link]      = C("#7fbbb3");
    t.syntax[Error]     = C("#e67e80");
    t.syntax[Heading]   = C("#e69875");
    t.fontStyle[Comment] = FsItalic;
    t.fontStyle[Heading] = FsBold;
    return t;
}
static Theme makeGruvbox()
{
    Theme t; t.name = QStringLiteral("Gruvbox");
    t.window = C("#282828"); t.windowText = C("#ebdbb2");
    t.base = C("#282828"); t.alternateBase = C("#1d2021");
    t.text = C("#ebdbb2"); t.button = C("#3c3836"); t.buttonText = C("#ebdbb2");
    t.highlight = C("#504945"); t.highlightedText = C("#fbf1c7");
    t.mid = C("#665c54"); t.midlight = C("#7c6f64"); t.dark = C("#1d2021");
    t.shadow = C("#1d2021"); t.link = C("#83a598");
    t.editorBackground = C("#282828"); t.editorForeground = C("#ebdbb2");
    t.caret = C("#ebdbb2"); t.selection = C("#504945"); t.selectionText = C("#fbf1c7");
    t.lineNumber = C("#7c6f64"); t.lineNumberBackground = C("#282828");
    t.fold = C("#665c54"); t.foldBackground = C("#3c3836");
    using namespace Languages;
    t.syntax[Default]   = C("#ebdbb2");
    t.syntax[Comment]   = C("#928374");
    t.syntax[Keyword]   = C("#fb4934");
    t.syntax[Function]  = C("#b8bb26");
    t.syntax[Type]      = C("#fabd2f");
    t.syntax[Class]     = C("#fabd2f");
    t.syntax[String]    = C("#b8bb26");
    t.syntax[Doc]       = C("#b8bb26");
    t.syntax[Number]    = C("#d3869b");
    t.syntax[Constant]  = C("#d3869b");
    t.syntax[Property]  = C("#83a598");
    t.syntax[Tag]       = C("#8ec07c");
    t.syntax[Attribute] = C("#fabd2f");
    t.syntax[Preproc]   = C("#8ec07c");
    t.syntax[Operator]  = C("#fe8019");
    t.syntax[Builtin]   = C("#fe8019");
    t.syntax[This]      = C("#fb4934");
    t.syntax[Escape]    = C("#fe8019");
    t.syntax[Regex]     = C("#b8bb26");
    t.syntax[Link]      = C("#83a598");
    t.syntax[Error]     = C("#fb4934");
    t.syntax[Heading]   = C("#b8bb26");
    t.fontStyle[Comment] = FsItalic;
    t.fontStyle[Heading] = FsBold;
    return t;
}
static Theme makeKanagawa()
{
    Theme t; t.name = QStringLiteral("Kanagawa");
    t.window = C("#1f1f28"); t.windowText = C("#dcd7ba");
    t.base = C("#1f1f28"); t.alternateBase = C("#16161d");
    t.text = C("#c8c093"); t.button = C("#16161d"); t.buttonText = C("#dcd7ba");
    t.highlight = C("#2d4f67"); t.highlightedText = C("#dcd7ba");
    t.mid = C("#54546d"); t.midlight = C("#938aa9"); t.dark = C("#16161d");
    t.shadow = C("#16161d"); t.link = C("#7fb4ca");
    t.editorBackground = C("#1f1f28"); t.editorForeground = C("#dcd7ba");
    t.caret = C("#dcd7ba"); t.selection = C("#2d4f67"); t.selectionText = C("#dcd7ba");
    t.lineNumber = C("#54546d"); t.lineNumberBackground = C("#1f1f28");
    t.fold = C("#54546d"); t.foldBackground = C("#2a2a37");
    using namespace Languages;
    t.syntax[Default]   = C("#dcd7ba");
    t.syntax[Comment]   = C("#727169");
    t.syntax[Keyword]   = C("#957fb8");
    t.syntax[Function]  = C("#7e9cd8");
    t.syntax[Type]      = C("#7aa89f");
    t.syntax[Class]     = C("#e6c384");
    t.syntax[String]    = C("#98bb6c");
    t.syntax[Doc]       = C("#98bb6c");
    t.syntax[Number]    = C("#d27e99");
    t.syntax[Constant]  = C("#ffa066");
    t.syntax[Property]  = C("#e6c384");
    t.syntax[Tag]       = C("#e46876");
    t.syntax[Attribute] = C("#ffa066");
    t.syntax[Preproc]   = C("#7fb4ca");
    t.syntax[Operator]  = C("#c0a36e");
    t.syntax[Builtin]   = C("#7fb4ca");
    t.syntax[This]      = C("#e46876");
    t.syntax[Escape]    = C("#c0a36e");
    t.syntax[Regex]     = C("#c0a36e");
    t.syntax[Link]      = C("#7e9cd8");
    t.syntax[Error]     = C("#e82424");
    t.syntax[Heading]   = C("#7e9cd8");
    t.fontStyle[Comment] = FsItalic;
    t.fontStyle[Heading] = FsBold;
    return t;
}
static Theme makeNightfox()
{
    Theme t; t.name = QStringLiteral("Nightfox");
    t.window = C("#192330"); t.windowText = C("#cdcecf");
    t.base = C("#192330"); t.alternateBase = C("#131a24");
    t.text = C("#cdcecf"); t.button = C("#212e3f"); t.buttonText = C("#cdcecf");
    t.highlight = C("#2b3b51"); t.highlightedText = C("#cdcecf");
    t.mid = C("#526073"); t.midlight = C("#738091"); t.dark = C("#131a24");
    t.shadow = C("#131a24"); t.link = C("#63cdcf");
    t.editorBackground = C("#192330"); t.editorForeground = C("#cdcecf");
    t.caret = C("#cdcecf"); t.selection = C("#2b3b51"); t.selectionText = C("#cdcecf");
    t.lineNumber = C("#526073"); t.lineNumberBackground = C("#192330");
    t.fold = C("#526073"); t.foldBackground = C("#212e3f");
    using namespace Languages;
    t.syntax[Default]   = C("#cdcecf");
    t.syntax[Comment]   = C("#738091");
    t.syntax[Keyword]   = C("#9d79d6");
    t.syntax[Function]  = C("#719cd6");
    t.syntax[Type]      = C("#63cdcf");
    t.syntax[Class]     = C("#dbc077");
    t.syntax[String]    = C("#81b29a");
    t.syntax[Doc]       = C("#81b29a");
    t.syntax[Number]    = C("#f4a261");
    t.syntax[Constant]  = C("#f4a261");
    t.syntax[Property]  = C("#719cd6");
    t.syntax[Tag]       = C("#c94f6d");
    t.syntax[Attribute] = C("#9d79d6");
    t.syntax[Preproc]   = C("#63cdcf");
    t.syntax[Operator]  = C("#aeb6c2");
    t.syntax[Builtin]   = C("#63cdcf");
    t.syntax[This]      = C("#c94f6d");
    t.syntax[Escape]    = C("#63cdcf");
    t.syntax[Regex]     = C("#81b29a");
    t.syntax[Link]      = C("#719cd6");
    t.syntax[Error]     = C("#c94f6d");
    t.syntax[Heading]   = C("#719cd6");
    t.fontStyle[Comment] = FsItalic;
    t.fontStyle[Heading] = FsBold;
    return t;
}
static Theme makeNord()
{
    Theme t; t.name = QStringLiteral("Nord");
    t.window = C("#2e3440"); t.windowText = C("#d8dee9");
    t.base = C("#2e3440"); t.alternateBase = C("#3b4252");
    t.text = C("#e5e9f0"); t.button = C("#3b4252"); t.buttonText = C("#eceff4");
    t.highlight = C("#434c5e"); t.highlightedText = C("#eceff4");
    t.mid = C("#4c566a"); t.midlight = C("#81a1c1"); t.dark = C("#2e3440");
    t.shadow = C("#2e3440"); t.link = C("#88c0d0");
    t.editorBackground = C("#2e3440"); t.editorForeground = C("#d8dee9");
    t.caret = C("#d8dee9"); t.selection = C("#434c5e"); t.selectionText = C("#eceff4");
    t.lineNumber = C("#4c566a"); t.lineNumberBackground = C("#2e3440");
    t.fold = C("#4c566a"); t.foldBackground = C("#3b4252");
    using namespace Languages;
    t.syntax[Default]   = C("#d8dee9");
    t.syntax[Comment]   = C("#616e88");
    t.syntax[Keyword]   = C("#81a1c1");
    t.syntax[Function]  = C("#88c0d0");
    t.syntax[Type]      = C("#8fbcbb");
    t.syntax[Class]     = C("#8fbcbb");
    t.syntax[String]    = C("#a3be8c");
    t.syntax[Doc]       = C("#a3be8c");
    t.syntax[Number]    = C("#b48ead");
    t.syntax[Constant]  = C("#b48ead");
    t.syntax[Property]  = C("#d8dee9");
    t.syntax[Tag]       = C("#81a1c1");
    t.syntax[Attribute] = C("#8fbcbb");
    t.syntax[Preproc]   = C("#5e81ac");
    t.syntax[Operator]  = C("#81a1c1");
    t.syntax[Builtin]   = C("#88c0d0");
    t.syntax[This]      = C("#81a1c1");
    t.syntax[Escape]    = C("#ebcb8b");
    t.syntax[Regex]     = C("#ebcb8b");
    t.syntax[Link]      = C("#88c0d0");
    t.syntax[Error]     = C("#bf616a");
    t.syntax[Heading]   = C("#88c0d0");
    t.fontStyle[Comment] = FsItalic;
    t.fontStyle[Heading] = FsBold;
    return t;
}
static Theme makeRosePine()
{
    Theme t; t.name = QStringLiteral("Rose Pine");
    t.window = C("#191724"); t.windowText = C("#e0def4");
    t.base = C("#191724"); t.alternateBase = C("#1f1d2e");
    t.text = C("#e0def4"); t.button = C("#26233a"); t.buttonText = C("#e0def4");
    t.highlight = C("#403d52"); t.highlightedText = C("#e0def4");
    t.mid = C("#6e6a86"); t.midlight = C("#908caa"); t.dark = C("#191724");
    t.shadow = C("#191724"); t.link = C("#9ccfd8");
    t.editorBackground = C("#191724"); t.editorForeground = C("#e0def4");
    t.caret = C("#e0def4"); t.selection = C("#403d52"); t.selectionText = C("#e0def4");
    t.lineNumber = C("#6e6a86"); t.lineNumberBackground = C("#191724");
    t.fold = C("#6e6a86"); t.foldBackground = C("#1f1d2e");
    using namespace Languages;
    t.syntax[Default]   = C("#e0def4");
    t.syntax[Comment]   = C("#6e6a86");
    t.syntax[Keyword]   = C("#31748f");
    t.syntax[Function]  = C("#ebbcba");
    t.syntax[Type]      = C("#9ccfd8");
    t.syntax[Class]     = C("#9ccfd8");
    t.syntax[String]    = C("#f6c177");
    t.syntax[Doc]       = C("#f6c177");
    t.syntax[Number]    = C("#f6c177");
    t.syntax[Constant]  = C("#31748f");
    t.syntax[Property]  = C("#9ccfd8");
    t.syntax[Tag]       = C("#eb6f92");
    t.syntax[Attribute] = C("#c4a7e7");
    t.syntax[Preproc]   = C("#c4a7e7");
    t.syntax[Operator]  = C("#908caa");
    t.syntax[Builtin]   = C("#eb6f92");
    t.syntax[This]      = C("#eb6f92");
    t.syntax[Escape]    = C("#31748f");
    t.syntax[Regex]     = C("#f6c177");
    t.syntax[Link]      = C("#c4a7e7");
    t.syntax[Error]     = C("#eb6f92");
    t.syntax[Heading]   = C("#c4a7e7");
    t.fontStyle[Comment] = FsItalic;
    t.fontStyle[Heading] = FsBold;
    return t;
}
Theme Theme::builtin(const QString &name)
{
    if (name == QLatin1String("Tokyo Night")) return baseDark(name, C("#1a1b26"), C("#565f89"));
    if (name == QLatin1String("Tokyo Night Light")) return baseLight();
    // Catppuccin: base mantle crust surface0 surface2 overlay0 overlay2
    // text subtext1 subtext0 mauve blue green yellow peach sky teal red lavender sapphire pink
    if (name == QLatin1String("Catppuccin Frappe")) return baseCatppuccin(name,
        {"#303446","#292c3c","#232634","#414559","#626880","#737994","#949cbb",
         "#c6d0f5","#b5bfe2","#a5adce","#ca9ee6","#8caaee","#a6d189","#e5c890","#ef9f76",
         "#99d1db","#81c8be","#e78284","#babbf1","#85c1dc","#f4b8e4"}, false);
    if (name == QLatin1String("Catppuccin Macchiato")) return baseCatppuccin(name,
        {"#24273a","#1e2030","#181926","#363a4f","#5b6078","#6e738d","#939ab7",
         "#cad3f5","#b8c0e0","#a5adcb","#c6a0f6","#8aadf4","#a6da95","#eed49f","#f5a97f",
         "#91d7e3","#8bd5ca","#ed8796","#b7bdf8","#7dc4e4","#f5bde6"}, false);
    if (name == QLatin1String("Catppuccin Mocha")) return baseCatppuccin(name,
        {"#1e1e2e","#181825","#11111b","#313244","#585b70","#6c7086","#9399b2",
         "#cdd6f4","#bac2de","#a6adc8","#cba6f7","#89b4fa","#a6e3a1","#f9e2af","#fab387",
         "#89dceb","#94e2d5","#f38ba8","#b4befe","#74c7ec","#f5c2e7"}, false);
    if (name == QLatin1String("Catppuccin Latte")) return baseCatppuccin(name,
        {"#eff1f5","#e6e9ef","#dce0e8","#ccd0da","#acb0be","#9ca0b0","#7c7f93",
         "#4c4f69","#5c5f77","#6c6f85","#8839ef","#1e66f5","#40a02b","#df8e1d","#fe640b",
         "#04a5e5","#179299","#d20f39","#7287fd","#209fb5","#ea76cb"}, true);
    if (name == QLatin1String("Dracula")) return makeDracula();
    if (name == QLatin1String("Everforest")) return makeEverforest();
    if (name == QLatin1String("Gruvbox")) return makeGruvbox();
    if (name == QLatin1String("Kanagawa")) return makeKanagawa();
    if (name == QLatin1String("Nightfox")) return makeNightfox();
    if (name == QLatin1String("Nord")) return makeNord();
    if (name == QLatin1String("Rose Pine")) return makeRosePine();
    return baseDark(QStringLiteral("Tokyo Night Storm"), C("#24283b"), C("#5f6996")); // default; comment from the Storm json
}
QStringList Theme::builtinNames()
{
    return { QStringLiteral("Tokyo Night Storm"), QStringLiteral("Tokyo Night"), QStringLiteral("Tokyo Night Light"),
             QStringLiteral("Catppuccin Frappe"), QStringLiteral("Catppuccin Macchiato"),
             QStringLiteral("Catppuccin Mocha"), QStringLiteral("Catppuccin Latte"),
             QStringLiteral("Dracula"), QStringLiteral("Everforest"), QStringLiteral("Gruvbox"),
             QStringLiteral("Kanagawa"), QStringLiteral("Nightfox"), QStringLiteral("Nord"),
             QStringLiteral("Rose Pine") };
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
    out += "; Copy this file, rename it, edit the hex values, reopen the\n";
    out += "; theme dropdown to pick it up. Missing keys fall back to the built-in\n";
    out += "; theme of the same name, so a theme file only needs the keys it changes.\n";
    out += "; [Syntax] = one colour per kind of syntax element; [Style] = none, bold, italic or bold italic.\n";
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
    for (int i = 0; i < Languages::CatCount; ++i)
        out += QByteArray(Languages::catKey(Languages::Cat(i))) + "=" + hex(t.syntax[i]) + "\n";
    out += "\n[Style]\n";
    for (int i = 0; i < Languages::CatCount; ++i) {
        const int fs = t.fontStyle[i];
        out += QByteArray(Languages::catKey(Languages::Cat(i))) + "="
            + ((fs & Languages::FsBold) && (fs & Languages::FsItalic) ? "bold italic"
               : (fs & Languages::FsBold) ? "bold" : (fs & Languages::FsItalic) ? "italic" : "none") + "\n";
    }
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
    writeSample(d, QStringLiteral("dracula.ini"),               builtin(QStringLiteral("Dracula")));
    writeSample(d, QStringLiteral("everforest.ini"),            builtin(QStringLiteral("Everforest")));
    writeSample(d, QStringLiteral("gruvbox.ini"),               builtin(QStringLiteral("Gruvbox")));
    writeSample(d, QStringLiteral("kanagawa.ini"),              builtin(QStringLiteral("Kanagawa")));
    writeSample(d, QStringLiteral("nightfox.ini"),              builtin(QStringLiteral("Nightfox")));
    writeSample(d, QStringLiteral("nord.ini"),                  builtin(QStringLiteral("Nord")));
    writeSample(d, QStringLiteral("rose-pine.ini"),             builtin(QStringLiteral("Rose Pine")));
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
        for (int i = 0; i < Languages::CatCount; ++i) {
            const char *key = Languages::catKey(Languages::Cat(i));
            t.syntax[i] = col("Syntax", key, t.syntax[i]);
            if (i == Languages::Doc && !s.contains(QStringLiteral("Syntax/doc")))
                t.syntax[i] = t.syntax[Languages::String];   // older/custom theme files: follow their string colour
            const QString sv = s.value(QStringLiteral("Style/") + QString::fromLatin1(key)).toString().toLower();
            if (!sv.isEmpty())
                t.fontStyle[i] = (sv.contains(QLatin1String("bold")) ? Languages::FsBold : 0)
                               | (sv.contains(QLatin1String("italic")) ? Languages::FsItalic : 0);
        }
        return t;
    }
    return t;
}

void Theme::hotSwapGreenPurple()
{
    // The theme's own orange is its Number colour (orange in Tokyo Night, peach in Catppuccin).
    const QColor num = syntax[Languages::Number];
    const bool numOrange = num.hslSaturationF() > 0.25 && num.hslHue() >= 5 && num.hslHue() <= 50;
    for (int i = 0; i < Languages::CatCount; ++i) {
        if (i == Languages::Doc) continue;                      // docstrings keep the theme's own green
        const QColor c = syntax[i];
        if (c.hslSaturationF() < 0.2) continue;                 // greys stay as they are
        const int h = c.hslHue();                               // 0..359
        if (h >= 70 && h <= 160) {                              // green  -> orange
            if (numOrange)
                syntax[i] = QColor::fromHslF(qMin(45, num.hslHue() + 10) / 360.0, num.hslSaturationF(), num.lightnessF());
            else
                syntax[i] = QColor::fromHslF(30 / 360.0, c.hslSaturationF(), c.lightnessF());
        } else if (h >= 250 && h <= 305) {                      // purple -> faded pink
            syntax[i] = QColor::fromHslF(345 / 360.0, c.hslSaturationF() * 0.65, c.lightnessF());
        }
    }
}