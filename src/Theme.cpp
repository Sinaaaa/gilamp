#include "Theme.h"

static QColor C(const char *h) { return QColor(QString::fromLatin1(h)); }

// ---- Contextual-pass audit (2026-12) -------------------------------------------------------
// Each family below was checked against its upstream definition (official VS Code theme,
// tmTheme, or the vim/nvim original): which colour class/type names, obj.prop, calls,
// ALL_CAPS constants, declaration keywords, this/self, support variables (console/window)
// and primitive types take there. Where upstream has no distinct association for a slot,
// the Noctis association is the fallback (class/support = Link italic, ALL_CAPS =
// Attribute italic, declaration = Tag, primitive type = Type italic).
// applyCtx sets colour from the audited category. Font style: property, function
// and declaration take that category's style, but the five kinds Noctis italicizes
// (class, ALL_CAPS, this/self, support, primitive type) must actually come out
// italic. Borrowing the colour category's style is not enough: in Nord, Bluloco,
// Cobalt2 and Gruvbox every non-comment category is upright, so the
// fallback borrowed the colour and silently dropped the italic. Where the donor
// category is upright, borrow Comment's italic instead (Doc's, in the few themes
// whose comments are upright too; that also makes Python docstrings italic there).
// Callers may still override the *Fs fields where upstream splits them.
static void applyCtx(Theme &t, Languages::Cat cls, Languages::Cat prop, Languages::Cat fn,
                     Languages::Cat cnst, Languages::Cat decl, Languages::Cat ths,
                     Languages::Cat sup, Languages::Cat typ)
{
    auto italicDonor = [&t](Languages::Cat c) {
        if (t.fontStyle[c] & Languages::FsItalic) return c;
        if (t.fontStyle[Languages::Comment] & Languages::FsItalic) return Languages::Comment;
        t.fontStyle[Languages::Doc] = Languages::FsItalic;
        return Languages::Doc;
    };
    t.ctxClass = cls;       t.ctxClassFs = italicDonor(cls);
    t.ctxProperty = prop;   t.ctxPropertyFs = prop;
    t.ctxFunction = fn;     t.ctxFunctionFs = fn;
    t.ctxConstant = cnst;   t.ctxConstantFs = italicDonor(cnst);
    t.ctxDecl = decl;       t.ctxDeclFs = decl;
    t.ctxThis = ths;        t.ctxThisFs = italicDonor(ths);
    t.ctxSupport = sup;     t.ctxSupportFs = italicDonor(sup);
    t.ctxType = typ;        t.ctxTypeFs = italicDonor(typ);
}

// Tokyo Night follows tokyonight.nvim italics instead of the Noctis fallback:
// generic keywords italic (fontStyle[Keyword] in each builder below),
// declaration keywords magenta upright via Attribute, and class names,
// ALL_CAPS, this/self, support variables and primitive types upright.
// applyCtx would force fallback italics onto those five kinds, so their
// *Fs fields are pinned back to upright donors here.
static void applyTokyoCtx(Theme &t)
{
    using namespace Languages;
    applyCtx(t, Default, Operator, Function, Constant, Attribute, This, Default, Keyword);
    t.ctxClassFs = Default;     // class names = foreground, upright
    t.ctxConstantFs = Constant; // ALL_CAPS orange, upright
    t.ctxThisFs = This;         // this/self red, upright
    t.ctxSupportFs = Default;   // support variables = foreground, upright
    t.ctxTypeFs = Attribute;    // primitive types: Keyword colour, upright style
}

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
    t.syntax[Keyword]   = C("#9d7cd8"); // @keyword purple, italic; decl magenta via Attribute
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
    t.fontStyle[Keyword] = FsItalic; // generic keywords; decl upright via Attribute
    t.fontStyle[Heading] = FsBold;
    applyTokyoCtx(t); // class names = foreground upstream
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
    t.fontStyle[Keyword] = FsItalic; // generic keywords; decl upright via Attribute
    t.fontStyle[Heading] = FsBold;
    applyTokyoCtx(t); // class names = foreground upstream
    return t;
}

static Theme baseMoon()
{
    Theme t; t.name = QStringLiteral("Tokyo Night Moon");
    t.editorBackground = C("#222436"); t.editorForeground = C("#828bb8");
    t.caret = C("#c8d3f5"); t.selection = C("#82aaff"); t.selectionText = C("#1b1d2b");
    t.lineNumber = C("#3b4261"); t.lineNumberBackground = C("#222436");
    t.fold = C("#3b4261"); t.foldBackground = C("#222436");
    t.window = C("#222436"); t.windowText = C("#c8d3f5");
    t.base = C("#222436"); t.alternateBase = C("#1e2030");
    t.text = C("#828bb8"); t.button = C("#1e2030"); t.buttonText = C("#c8d3f5");
    t.highlight = C("#82aaff"); t.highlightedText = C("#1b1d2b");
    t.mid = C("#545c7e"); t.midlight = C("#828bb8"); t.dark = C("#1b1d2b");
    t.shadow = C("#000000"); t.link = C("#86e1fc");
    using namespace Languages;
    t.syntax[Default]   = C("#c8d3f5"); // variables
    t.syntax[Comment]   = C("#636da6");
    t.syntax[Keyword]   = C("#fca7ea"); // @keyword pink, italic; decl magenta via Attribute
    t.syntax[Function]  = C("#82aaff");
    t.syntax[Type]      = C("#65bcff"); // support.class / support.type, css tags
    t.syntax[Class]     = C("#c3e88d"); // css class selectors
    t.syntax[String]    = C("#c3e88d");
    t.syntax[Doc]       = C("#c3e88d");
    t.syntax[Number]    = C("#ff966c");
    t.syntax[Constant]  = C("#ff966c");
    t.syntax[Property]  = C("#82aaff"); // css property names, json keys
    t.syntax[Tag]       = C("#ff757f");
    t.syntax[Attribute] = C("#c099ff"); // html attributes, declaration keywords
    t.syntax[Preproc]   = C("#4fd6be");
    t.syntax[Operator]  = C("#89ddff");
    t.syntax[Builtin]   = C("#65bcff");
    t.syntax[This]      = C("#ff757f"); // variable.language
    t.syntax[Escape]    = C("#89ddff");
    t.syntax[Regex]     = C("#b4f9f8");
    t.syntax[Link]      = C("#4fd6be"); // markdown links
    t.syntax[Error]     = C("#ff007c");
    t.syntax[Heading]   = C("#89ddff");
    t.fontStyle[Comment] = FsItalic;
    t.fontStyle[Keyword] = FsItalic; // generic keywords; decl upright via Attribute
    t.fontStyle[Heading] = FsBold;
    applyTokyoCtx(t); // class names = foreground upstream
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
    t.fontStyle[Class]    = FsItalic;
    t.fontStyle[This]     = FsItalic;
    t.fontStyle[Heading]  = FsBold;
    // Primitive types are storage.type = mauve (Keyword); support = built-in red.
    applyCtx(t, Class, Property, Function, Constant, Keyword, This, Builtin, Keyword);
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
    t.fontStyle[This]    = FsItalic;
    t.fontStyle[Builtin] = FsItalic;
    t.fontStyle[Heading] = FsBold;
    applyCtx(t, Type, Property, Function, Constant, Keyword, This, Builtin, Type);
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
    applyCtx(t, Type, Default, Function, Constant, Keyword, This, Default, Type);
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
    applyCtx(t, Type, Property, Function, Constant, Keyword, This, Builtin, Type);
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
    t.fontStyle[Keyword] = FsItalic;
    t.fontStyle[This]    = FsItalic;
    t.fontStyle[Heading] = FsBold;
    applyCtx(t, Type, Class, Function, Constant, Keyword, This, Builtin, Type);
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
    t.fontStyle[Comment]  = FsItalic;
    t.fontStyle[Function] = FsItalic;
    t.fontStyle[Type]     = FsItalic;
    t.fontStyle[This]     = FsItalic;
    t.fontStyle[Heading]  = FsBold;
    applyCtx(t, Class, Property, Function, Constant, Keyword, This, Builtin, Type);
    t.ctxClassFs = Type;       // yellow class names, type italic
    t.ctxSupportFs = Function; // cyan support names, function italic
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
    applyCtx(t, Type, Property, Function, Constant, Keyword, This, Default, Keyword);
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
    t.fontStyle[Type]     = FsItalic;
    t.fontStyle[This]     = FsItalic;
    t.fontStyle[Constant] = FsItalic;
    t.fontStyle[Attribute] = FsItalic;
    t.fontStyle[Heading]  = FsBold;
    applyCtx(t, Link, Property, Function, Attribute, Keyword, This, Type, Type);
    t.ctxClassFs = Type; // Noctis fallback: italic class names; ALL_CAPS italic via Attribute
    return t;
}
// ---------------------------------------------------------------------------------------------
// Themes ported from their official VS Code definitions (Monokai: Kate Monokai-Pro-CE, see its row).
// One row per theme; every colour is an opaque hex resolved from the source theme (translucent
// colours were blended over the editor background). Row layout:
//   ui[14]   window windowText base alternateBase text button buttonText highlight highlightedText
//            mid midlight dark shadow link
//   ed[9]    background foreground caret selection selectionText lineNumber lineNumberBackground
//            fold foldBackground
//   syn[22]  one colour per Languages::Cat, in enum order
//   fs[22]   font style per Languages::Cat: 0 none, 1 bold, 2 italic, 3 both
// Sources / licences: ayu, One Dark Pro, One Monokai, Cobalt2, Noctis, GitHub and Monokai (subtheme)
// are MIT; Bluloco Dark is LGPL-3.0. Credit the authors in your about/licence notice.
// ---------------------------------------------------------------------------------------------
namespace {
struct Spec {
    const char *name;
    const char *ui[14];
    const char *ed[9];
    const char *syn[Languages::CatCount];
    int fs[Languages::CatCount];
};

const Spec kPorted[] = {
    // ayu-theme/vscode-ayu 1.6.0, ayu-dark.json
    { "Ayu Dark",
      { "#10141c", "#bfbdb6", "#10141c", "#0d1017", "#bfbdb6", "#0d1017", "#bfbdb6", "#1e242f", "#bfbdb6", "#2e3542", "#3d4555", "#0d1017", "#000000", "#e6b450" },
      { "#10141c", "#bfbdb6", "#e6b450", "#193155", "#bfbdb6", "#41495a", "#10141c", "#41495a", "#10141c" },
      { "#bfbdb6", "#5a6673", "#ff8f40", "#ffb454", "#59c2ff", "#ffb454", "#aad94c", "#aad94c", "#d2a6ff", "#d2a6ff", "#39bae6", "#39bae6", "#ffb454", "#ff8f40", "#f29668", "#f07178", "#39bae6", "#95e6cb", "#95e6cb", "#39bae6", "#d95757", "#aad94c" },
      { 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
    // ayu-theme/vscode-ayu 1.6.0, ayu-mirage.json
    { "Ayu Mirage",
      { "#242936", "#cccac2", "#242936", "#1f2430", "#cccac2", "#1f2430", "#cccac2", "#2d3445", "#cccac2", "#444b5a", "#535b6c", "#1f2430", "#000000", "#ffcc66" },
      { "#242936", "#cccac2", "#ffcc66", "#2b4768", "#cccac2", "#4b5362", "#242936", "#4b5362", "#242936" },
      { "#cccac2", "#6e7c8f", "#ffa659", "#ffcd66", "#73d0ff", "#ffcd66", "#d5ff80", "#d5ff80", "#dfbfff", "#dfbfff", "#5ccfe6", "#5ccfe6", "#ffcd66", "#ffa659", "#f29e74", "#f28779", "#5ccfe6", "#95e6cb", "#95e6cb", "#5ccfe6", "#ff6666", "#d5ff80" },
      { 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
    // ayu-theme/vscode-ayu 1.6.0, ayu-light.json
    { "Ayu Light",
      { "#fcfcfc", "#5c6166", "#fcfcfc", "#f8f9fa", "#5c6166", "#f8f9fa", "#5c6166", "#e8eaed", "#5c6166", "#ccd1d7", "#b4bbc5", "#f8f9fa", "#000000", "#f29718" },
      { "#fcfcfc", "#5c6166", "#f29718", "#d7e4f6", "#5c6166", "#ccd1d7", "#fcfcfc", "#ccd1d7", "#fcfcfc" },
      { "#5c6166", "#adaeb1", "#fa8532", "#eba400", "#22a4e6", "#eba400", "#86b300", "#86b300", "#a37acc", "#a37acc", "#55b4d4", "#55b4d4", "#eba400", "#fa8532", "#f2a191", "#f07171", "#55b4d4", "#4cbf99", "#4cbf99", "#55b4d4", "#e65050", "#86b300" },
      { 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
    // primer/github-vscode-theme 6.7.0 (62134a7), built dark-default.json (primitives 11.10.1); app name "GitHub Dark"
    { "GitHub Dark",
      { "#0d1117", "#f0f6fc", "#0d1117", "#010409", "#f0f6fc", "#010409", "#f0f6fc", "#23282f", "#f0f6fc", "#272c33", "#2d3138", "#0d1117", "#000000", "#4493f8" },
      { "#0d1117", "#f0f6fc", "#4493f8", "#1e4273", "#f0f6fc", "#9198a1", "#0d1117", "#9198a1", "#0d1117" },
      { "#f0f6fc", "#9198a1", "#ff7b72", "#d2a8ff", "#ffa657", "#79c0ff", "#a5d6ff", "#a5d6ff", "#79c0ff", "#79c0ff", "#79c0ff", "#7ee787", "#79c0ff", "#ff7b72", "#ff7b72", "#d2a8ff", "#79c0ff", "#ff7b72", "#a5d6ff", "#4493f8", "#f85149", "#79c0ff" },
      { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 } },
    // Binaryify/OneDark-Pro 3.20.7, OneDark-Pro.json
    { "One Dark Pro",
      { "#282c34", "#abb2bf", "#282c34", "#21252b", "#abb2bf", "#21252b", "#abb2bf", "#2c313a", "#d7dae0", "#363c47", "#414855", "#282c34", "#000000", "#61afef" },
      { "#282c34", "#abb2bf", "#528bff", "#404859", "#abb2bf", "#495162", "#282c34", "#495162", "#282c34" },
      { "#abb2bf", "#7f848e", "#c678dd", "#61afef", "#e5c07b", "#d19a66", "#98c379", "#98c379", "#d19a66", "#d19a66", "#abb2bf", "#e06c75", "#d19a66", "#c678dd", "#abb2bf", "#56b6c2", "#e5c07b", "#56b6c2", "#e06c75", "#61afef", "#c24038", "#e06c75" },
      { 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    // uloco/theme-bluloco-dark 3.10.1, bluloco-dark-color-theme.json (LGPL-3.0)
    { "Bluloco Dark",
      { "#282c34", "#abb2bf", "#282c34", "#22252a", "#abb2bf", "#22252a", "#abb2bf", "#2b72c9", "#abb2bf", "#343a44", "#404754", "#2d333d", "#000000", "#3691ff" },
      { "#282c34", "#abb2bf", "#ffcc00", "#1c4670", "#abb2bf", "#636d83", "#282c34", "#636d83", "#282c34" },
      { "#abb2bf", "#636d83", "#10b1fe", "#3fc56b", "#ff6480", "#ff936a", "#f9c859", "#f9c859", "#ff78f8", "#10b1fe", "#ce9887", "#3691ff", "#ff936a", "#10b1fe", "#7a82da", "#3fc56b", "#10b1fe", "#ff936a", "#f9c859", "#3691ff", "#fc2f52", "#f9c859" },
      { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    // wesbos/cobalt2-vscode 2.4.3, cobalt2.json
    { "Cobalt2",
      { "#193549", "#ffffff", "#193549", "#15232d", "#ffffff", "#15232d", "#ffffff", "#193549", "#aaaaaa", "#38586f", "#3b6f91", "#122738", "#000000", "#0088ff" },
      { "#193549", "#ffffff", "#ffc600", "#0050a4", "#ffffff", "#aaaaaa", "#162f42", "#aaaaaa", "#162f42" },
      { "#ffffff", "#0088ff", "#ff9d00", "#ffc600", "#ffc600", "#ffc600", "#a5ff90", "#a5ff90", "#ff628c", "#ff628c", "#80ffbb", "#9effff", "#ffc600", "#9effff", "#ff9d00", "#ff9d00", "#fb94ff", "#ff628c", "#a5ff90", "#0088ff", "#f44542", "#ffc600" },
      { 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    // azemoh/vscode-one-monokai 1.3.0, OneMonokai-color-theme.json (+ included Classic file)
    { "One Monokai",
      { "#282c34", "#abb2bf", "#282c34", "#21252b", "#abb2bf", "#21252b", "#abb2bf", "#2c313a", "#d7dae0", "#3b414d", "#414855", "#2f333d", "#000000", "#61afef" },
      { "#282c34", "#abb2bf", "#f8f8f0", "#4b5263", "#abb2bf", "#495162", "#282c34", "#495162", "#282c34" },
      { "#abb2bf", "#676f7d", "#e06c75", "#98c379", "#61afef", "#98c379", "#e5c07b", "#e5c07b", "#c678dd", "#56b6c2", "#56b6c2", "#e06c75", "#98c379", "#e06c75", "#e06c75", "#98c379", "#e06c75", "#56b6c2", "#e5c07b", "#61afef", "#f8f8f0", "#abb2bf" },
      { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    // Noctis syntax association (all variants; dark / light / Minimus palettes, comment colour
    // per variant): Default = variables & parameters, Property = Type (object properties, type
    // annotations), Attribute = Class (attributes & constants), Function = function calls
    // (declaration colour is Tag/This; one Cat cannot split call from declaration),
    // Constant = numbers & booleans, Builtin = method calls, Escape/Link = "stand out" blue,
    // Regex = interpolated-string colour. Operator = editor foreground: the cpp lexer lumps
    // punctuation in with operators, and in VS Code the punctuation is foreground, only
    // keyword operators are pink. Type is italic. UI/editor colours unchanged from the port.
    // liviuschera/noctis 10.43.3, noctis.json
    { "Noctis",
      { "#052529", "#b2cacd", "#052529", "#041d20", "#b2cacd", "#041d20", "#b2cacd", "#0e6671", "#ebfdff", "#294b50", "#0c545d", "#052529", "#000000", "#40d4e7" },
      { "#052529", "#b2cacd", "#85efff", "#0a464d", "#b2cacd", "#4e6b6e", "#052529", "#4e6b6e", "#052529" },
      { "#e4b781", "#5b858b", "#df769b", "#16a3b6", "#d67e5c", "#d5971a", "#49e9a6", "#49e9a6", "#7060eb", "#7060eb", "#d67e5c", "#e66533", "#d5971a", "#df769b", "#b2cacd", "#49d6e9", "#e66533", "#49ace9", "#16b673", "#49ace9", "#e3541c", "#df769b" },
      { 0, 2, 1, 0, 2, 2, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
    // liviuschera/noctis 10.43.3, azureus.json
    { "Noctis Azureus",
      { "#07273b", "#becfda", "#07273b", "#062132", "#becfda", "#062132", "#becfda", "#0c3f5f", "#ebf7ff", "#063c5d", "#054974", "#07273b", "#000000", "#49ace9" },
      { "#07273b", "#becfda", "#b3e2ff", "#0c4264", "#becfda", "#4d6c80", "#07273b", "#4d6c80", "#07273b" },
      { "#e4b781", "#5988a6", "#df769b", "#16a3b6", "#d67e5c", "#d5971a", "#49e9a6", "#49e9a6", "#7060eb", "#7060eb", "#d67e5c", "#e66533", "#d5971a", "#df769b", "#becfda", "#49d6e9", "#e66533", "#49ace9", "#16b673", "#49ace9", "#e3541c", "#df769b" },
      { 0, 2, 1, 0, 2, 2, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
    // liviuschera/noctis 10.43.3, bordo.json
    { "Noctis Bordo",
      { "#322a2d", "#cbbec2", "#322a2d", "#2c2528", "#cbbec2", "#2c2528", "#cbbec2", "#4b2c37", "#edebff", "#573541", "#633848", "#322a2d", "#000000", "#f18eb0" },
      { "#322a2d", "#cbbec2", "#ffb3cd", "#544349", "#cbbec2", "#715b63", "#322a2d", "#715b63", "#322a2d" },
      { "#e4b781", "#8b747c", "#df769b", "#16a3b6", "#d67e5c", "#d5971a", "#49e9a6", "#49e9a6", "#7060eb", "#7060eb", "#d67e5c", "#e66533", "#d5971a", "#df769b", "#cbbec2", "#49d6e9", "#e66533", "#49ace9", "#16b673", "#49ace9", "#e3541c", "#df769b" },
      { 0, 2, 1, 0, 2, 2, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
    // liviuschera/noctis 10.43.3, hibernus.json
    { "Noctis Hibernus",
      { "#f4f6f6", "#005661", "#f4f6f6", "#e7f2f3", "#005661", "#e7f2f3", "#005661", "#b6e1e7", "#005661", "#c3d2d3", "#96d2da", "#f4f6f6", "#000000", "#00c6e0" },
      { "#f4f6f6", "#005661", "#0092a8", "#d3edf1", "#005661", "#a0abac", "#f4f6f6", "#a0abac", "#f4f6f6" },
      { "#f49725", "#8ca6a6", "#ff5792", "#0095a8", "#b3694d", "#a88c00", "#00b368", "#00b368", "#5842ff", "#5842ff", "#b3694d", "#e64100", "#a88c00", "#ff5792", "#005661", "#00bdd6", "#e64100", "#0094f0", "#009456", "#0094f0", "#ff530f", "#ff5792" },
      { 0, 2, 1, 0, 2, 2, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
    // liviuschera/noctis 10.43.3, lilac.json
    { "Noctis Lilac",
      { "#f2f1f8", "#0c006b", "#f2f1f8", "#edecf8", "#0c006b", "#edecf8", "#0c006b", "#bcb6e7", "#0c006b", "#c1ced5", "#c0b9f3", "#f2f1f8", "#000000", "#00c6e0" },
      { "#f2f1f8", "#0c006b", "#5c49e9", "#d5d1f2", "#0c006b", "#9d9ab1", "#f2f1f8", "#9d9ab1", "#f2f1f8" },
      { "#f49725", "#9995b7", "#ff5792", "#0095a8", "#b3694d", "#a88c00", "#00b368", "#00b368", "#5842ff", "#5842ff", "#b3694d", "#e64100", "#a88c00", "#ff5792", "#0c006b", "#00bdd6", "#e64100", "#0094f0", "#009456", "#0094f0", "#ff530f", "#ff5792" },
      { 0, 2, 1, 0, 2, 2, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
    // liviuschera/noctis 10.43.3, lux.json
    { "Noctis Lux",
      { "#fef8ec", "#005661", "#fef8ec", "#f9f1e1", "#005661", "#f9f1e1", "#005661", "#b6e1e7", "#005661", "#c9d3cd", "#9cd3d4", "#fef8ec", "#000000", "#00c6e0" },
      { "#fef8ec", "#005661", "#0092a8", "#d8eeec", "#005661", "#a0abac", "#fef8ec", "#a0abac", "#fef8ec" },
      { "#f49725", "#8ca6a6", "#ff5792", "#0095a8", "#b3694d", "#a88c00", "#00b368", "#00b368", "#5842ff", "#5842ff", "#b3694d", "#e64100", "#a88c00", "#ff5792", "#005661", "#00bdd6", "#e64100", "#0094f0", "#009456", "#0094f0", "#ff530f", "#ff5792" },
      { 0, 2, 1, 0, 2, 2, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
    // liviuschera/noctis 10.43.3, minimus.json
    { "Noctis Minimus",
      { "#1b2932", "#c5cdd3", "#1b2932", "#17232b", "#c5cdd3", "#17232b", "#c5cdd3", "#2c414e", "#ebf7ff", "#223a49", "#274659", "#1b2932", "#000000", "#5998c0" },
      { "#1b2932", "#c5cdd3", "#b3d2e6", "#2a404d", "#c5cdd3", "#5d6e79", "#1b2932", "#5d6e79", "#1b2932" },
      { "#d3b692", "#5e7887", "#c88da2", "#3f848d", "#be856f", "#b0904f", "#72c09f", "#72c09f", "#7068b1", "#7068b1", "#be856f", "#c37455", "#b0904f", "#c88da2", "#c5cdd3", "#72b7c0", "#c37455", "#5998c0", "#3f8d6c", "#5998c0", "#b16a4e", "#c88da2" },
      { 0, 2, 1, 0, 2, 2, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
    // liviuschera/noctis 10.43.3, obscuro.json
    { "Noctis Obscuro",
      { "#031417", "#b2cacd", "#031417", "#021012", "#b2cacd", "#021012", "#b2cacd", "#0e6671", "#ebfdff", "#284044", "#0a4952", "#031417", "#000000", "#40d4e7" },
      { "#031417", "#b2cacd", "#85efff", "#083940", "#b2cacd", "#4e6b6e", "#031417", "#4e6b6e", "#031417" },
      { "#e4b781", "#5b858b", "#df769b", "#16a3b6", "#d67e5c", "#d5971a", "#49e9a6", "#49e9a6", "#7060eb", "#7060eb", "#d67e5c", "#e66533", "#d5971a", "#df769b", "#b2cacd", "#49d6e9", "#e66533", "#49ace9", "#16b673", "#49ace9", "#e3541c", "#df769b" },
      { 0, 2, 1, 0, 2, 2, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
    // liviuschera/noctis 10.43.3, sereno.json
    { "Noctis Sereno",
      { "#062e32", "#b2cacd", "#062e32", "#052629", "#b2cacd", "#052629", "#b2cacd", "#0e6671", "#ebfdff", "#2a5155", "#0c5963", "#062e32", "#000000", "#40d4e7" },
      { "#062e32", "#b2cacd", "#85efff", "#0a4c54", "#b2cacd", "#4e6b6e", "#062e32", "#4e6b6e", "#062e32" },
      { "#e4b781", "#5b858b", "#df769b", "#16a3b6", "#d67e5c", "#d5971a", "#49e9a6", "#49e9a6", "#7060eb", "#7060eb", "#d67e5c", "#e66533", "#d5971a", "#df769b", "#b2cacd", "#49d6e9", "#e66533", "#49ace9", "#16b673", "#49ace9", "#e3541c", "#df769b" },
      { 0, 2, 1, 0, 2, 2, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
    // liviuschera/noctis 10.43.3, uva.json
    { "Noctis Uva",
      { "#292640", "#c5c2d6", "#292640", "#232136", "#c5c2d6", "#232136", "#c5c2d6", "#332e5c", "#edebff", "#373262", "#413979", "#292640", "#000000", "#998ef1" },
      { "#292640", "#c5c2d6", "#bbb3ff", "#403c63", "#c5c2d6", "#5c5973", "#292640", "#5c5973", "#292640" },
      { "#e4b781", "#716c93", "#df769b", "#16a3b6", "#d67e5c", "#d5971a", "#49e9a6", "#49e9a6", "#7060eb", "#7060eb", "#d67e5c", "#e66533", "#d5971a", "#df769b", "#c5c2d6", "#49d6e9", "#e66533", "#49ace9", "#16b673", "#49ace9", "#e3541c", "#df769b" },
      { 0, 2, 1, 0, 2, 2, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
    // liviuschera/noctis 10.43.3, viola.json
    { "Noctis Viola",
      { "#30243d", "#ccbfd9", "#30243d", "#2b2136", "#ccbfd9", "#2b2136", "#ccbfd9", "#472e60", "#edebff", "#483060", "#573877", "#30243d", "#000000", "#bf8ef1" },
      { "#30243d", "#ccbfd9", "#d9b3ff", "#4d3a61", "#ccbfd9", "#665973", "#30243d", "#665973", "#30243d" },
      { "#e4b781", "#7f659a", "#df769b", "#16a3b6", "#d67e5c", "#d5971a", "#49e9a6", "#49e9a6", "#7060eb", "#7060eb", "#d67e5c", "#e66533", "#d5971a", "#df769b", "#ccbfd9", "#49d6e9", "#e66533", "#49ace9", "#16b673", "#49ace9", "#e3541c", "#df769b" },
      { 0, 2, 1, 0, 2, 2, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
    // Monokai: Kate "Monokai-Pro-CE" theme. text-styles map by name (Normal, Comment, Keyword/
    // ControlFlow, Function, DataType italic, String, DecVal/Float, Constant, Attribute,
    // Preprocessor, Operator, BuiltIn, Variable -> This italic, SpecialChar -> Escape, Error);
    // categories Kate has no style for follow its custom-styles / One Monokai associations:
    // Class = Function, Doc/Regex = String, Property = JSON key, Tag = Keyword, Link = markdown
    // link, Heading = markdown strong/emphasis, bold. Editor: LineNumbers, CurrentLine ->
    // alternateBase (caret-line tint); selection stays #5b595c (Kate TextSelection #19181a is
    // the darkest background step and would make a selection near-invisible here).
    { "Monokai",
      { "#2d2a2e", "#fcfcfa", "#2d2a2e", "#403e41", "#fcfcfa", "#363337", "#fcfcfa", "#5b595c", "#fcfcfa", "#403e41", "#5b595c", "#19181a", "#000000", "#78dce8" },
      { "#2d2a2e", "#fcfcfa", "#fcfcfa", "#5b595c", "#fcfcfa", "#909194", "#2d2a2e", "#727072", "#2d2a2e" },
      { "#fcfcfa", "#939293", "#ff6188", "#a9dc76", "#78dce8", "#a9dc76", "#ffd866", "#ffd866", "#ab9df2", "#ab9df2", "#ff6188", "#ff6188", "#ff6188", "#ff6188", "#fcfcfa", "#78dce8", "#fc9867", "#ab9df2", "#ffd866", "#ab9df2", "#ff6188", "#78dce8" },
      { 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1 } },
};

Theme fromSpec(const Spec &s)
{
    auto col = [](const char *h) { return C(h ? h : "#ff00ff"); };   // magenta = a row is short
    Theme t;
    t.name = QString::fromLatin1(s.name);
    t.window = col(s.ui[0]);  t.windowText = col(s.ui[1]);  t.base = col(s.ui[2]);
    t.alternateBase = col(s.ui[3]);  t.text = col(s.ui[4]);  t.button = col(s.ui[5]);
    t.buttonText = col(s.ui[6]);  t.highlight = col(s.ui[7]);  t.highlightedText = col(s.ui[8]);
    t.mid = col(s.ui[9]);  t.midlight = col(s.ui[10]);  t.dark = col(s.ui[11]);
    t.shadow = col(s.ui[12]);  t.link = col(s.ui[13]);
    t.editorBackground = col(s.ed[0]);  t.editorForeground = col(s.ed[1]);  t.caret = col(s.ed[2]);
    t.selection = col(s.ed[3]);  t.selectionText = col(s.ed[4]);  t.lineNumber = col(s.ed[5]);
    t.lineNumberBackground = col(s.ed[6]);  t.fold = col(s.ed[7]);  t.foldBackground = col(s.ed[8]);
    for (int i = 0; i < Languages::CatCount; ++i) { t.syntax[i] = col(s.syn[i]); t.fontStyle[i] = s.fs[i]; }
    if (t.name.startsWith(QLatin1String("Noctis"))) {
        // Noctis associations for the contextual pass (see the table comment
        // above): class names and support variables take the standout blue
        // (Link), ALL_CAPS constants the mustard (Attribute), declaration
        // keywords the orange (Tag). Property/Function/This already match.
        t.ctxClass = Languages::Link;
        t.ctxConstant = Languages::Attribute;
        t.ctxDecl = Languages::Tag;
        t.ctxSupport = Languages::Link;
        t.ctxType = Languages::Type;   // primitive types: orange italic, not keyword pink bold
        // Font styles: class/support/ALL_CAPS/this italic (Class, Attribute
        // and This categories are italic in the Noctis fs row), declaration
        // keywords upright (Tag), not the bold Keyword style they lex as.
        t.ctxClassFs = Languages::Class;
        t.ctxConstantFs = Languages::Attribute;
        t.ctxDeclFs = Languages::Tag;
        t.ctxSupportFs = Languages::Class;
        t.ctxTypeFs = Languages::Type;
    } else {
        // Audited against each upstream VS Code theme (see applyCtx note at top).
        using namespace Languages;
        if (t.name.startsWith(QLatin1String("Ayu")))
            // class gold, property cyan, this pink italic (fs row), primitive type blue
            applyCtx(t, Class, Property, Function, Constant, Keyword, This, Builtin, Type);
        else if (t.name == QLatin1String("GitHub Dark"))
            // entity.name.type orange, property/support blue, storage red
            applyCtx(t, Type, Property, Function, Constant, Keyword, This, Property, Keyword);
        else if (t.name == QLatin1String("One Dark Pro")) {
            // class yellow, semantic property red, support.variable yellow, this yellow italic
            applyCtx(t, Type, Tag, Function, Constant, Keyword, This, This, Keyword);
            t.fontStyle[This] = FsItalic;   // lexer This style too, not just contextual
        } else if (t.name == QLatin1String("Bluloco Dark"))
            // entity.name.class pink; support not distinct -> Noctis fallback Link
            applyCtx(t, Type, Property, Function, Constant, Keyword, This, Link, Type);
        else if (t.name == QLatin1String("Cobalt2"))
            // class/type yellow, property mint; support -> Noctis fallback Link
            applyCtx(t, Class, Property, Function, Constant, Keyword, This, Link, Type);
        else if (t.name == QLatin1String("One Monokai"))
            // classes blue, types/constants cyan, this red; support -> Noctis fallback Link
            applyCtx(t, Type, Property, Function, Constant, Keyword, This, Link, Constant);
        else if (t.name == QLatin1String("Monokai"))
            // Kate: class green, DataType cyan italic, Variable/this orange italic
            applyCtx(t, Class, Property, Function, Constant, Keyword, This, Builtin, Type);
    }
    return t;
}
} // namespace

Theme Theme::builtin(const QString &name)
{
    if (name == QLatin1String("Tokyo Night")) return baseDark(name, C("#1a1b26"), C("#565f89"));
    if (name == QLatin1String("Tokyo Night Moon")) return baseMoon();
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
    for (const Spec &s : kPorted)
        if (name == QLatin1String(s.name)) return fromSpec(s);
    return baseDark(QStringLiteral("Tokyo Night Storm"), C("#24283b"), C("#5f6996")); // default; comment from the Storm json
}
QStringList Theme::builtinNames()
{
    return {QStringLiteral("Tokyo Night Storm"), QStringLiteral("Tokyo Night"), QStringLiteral("Tokyo Night Moon"),
             QStringLiteral("Tokyo Night Light"),
             QStringLiteral("Catppuccin Frappe"), QStringLiteral("Catppuccin Macchiato"), QStringLiteral("Catppuccin Mocha"),
             QStringLiteral("Catppuccin Latte"), QStringLiteral("Ayu Dark"), QStringLiteral("Ayu Light"),
             QStringLiteral("Ayu Mirage"), QStringLiteral("Bluloco Dark"), QStringLiteral("Cobalt2"),
             QStringLiteral("Dracula"), QStringLiteral("Everforest"), QStringLiteral("GitHub Dark"),
             QStringLiteral("Gruvbox"), QStringLiteral("Kanagawa"), QStringLiteral("Monokai"),
             QStringLiteral("Nightfox"), QStringLiteral("Noctis"), QStringLiteral("Noctis Azureus"),
             QStringLiteral("Noctis Bordo"), QStringLiteral("Noctis Hibernus"), QStringLiteral("Noctis Lilac"),
             QStringLiteral("Noctis Lux"), QStringLiteral("Noctis Minimus"), QStringLiteral("Noctis Obscuro"),
             QStringLiteral("Noctis Sereno"), QStringLiteral("Noctis Uva"), QStringLiteral("Noctis Viola"),
             QStringLiteral("Nord"), QStringLiteral("One Dark Pro"), QStringLiteral("One Monokai"),
             QStringLiteral("Rose Pine") };
}
QStringList Theme::names()
{
    return builtinNames();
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
