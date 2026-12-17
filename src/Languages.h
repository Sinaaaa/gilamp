#pragma once
#include <QString>

// Table-driven language definitions: file extension -> Lexilla lexer, keyword sets,
// and which lexer style ids get which colour category.
namespace Languages {

// Colour categories. These are the "kinds of syntax element" every theme colours; the order
// here must match catKey() in Languages.cpp (it is also the key order in theme .ini files).
// Reference colours are Tokyo Night Storm (VS Code) so you can see what each one is for.
enum Cat {
    Default,    // plain identifiers and variables                     #c0caf5
    Comment,    // comments (italic)                                   #5f6996
    Keyword,    // if/for/return/class/struct, primitive types (int)   #bb9af7
    Function,   // function names/definitions, macros, decorators      #7aa2f7
    Type,       // type names, std types, CSS element selectors (li)   #2ac3de
    Class,      // CSS class selectors (.foo, &.foo)                   #9ece6a
    String,     // string and char literals                            #9ece6a
    Doc,        // Python """ / ''' blocks: the theme's usual green (exempt from the green->orange swap)
    Number,     // numeric literals                                    #ff9e64
    Constant,   // true/false/null/nil, CSS values, JSON literals      #ff9e64
    Property,   // CSS properties, JSON/YAML/INI keys                  #7aa2f7
    Tag,        // HTML/XML tags, CSS #id                              #f7768e
    Attribute,  // HTML attributes, CSS :pseudo-classes, [attr]        #bb9af7
    Preproc,    // #include/#define, XML/DOCTYPE headers, YAML refs    #73daca
    Operator,   // operators and punctuation                           #89ddff
    Builtin,    // built-in/library functions (print, math.floor)      #2ac3de
    This,       // this / self                                         #f7768e
    Escape,     // \n, \x41, &amp; and other escapes                   #89ddff
    Regex,      // regex literals                                      #b4f9f8
    Link,       // markdown links                                      #73daca
    Error,      // lexer errors, unterminated strings, diff removals   #ff5370
    Heading,    // markdown headings, INI [sections] (bold)            #89ddff
    CatCount
};

// Font style bits (theme [Style] section; a StyleMap entry may override its category)
enum { FsNone = 0, FsBold = 1, FsItalic = 2 };

struct StyleMap { int style; Cat cat; int fs = -1; };   // fs -1 = use the theme's style for the category

struct Lang {
    const char *name;          // shown nowhere yet, handy for a future status bar
    const char *exts;          // space separated, lowercase, or full file names
    const char *lexer;         // Lexilla lexer name
    const char *keywords[9];   // keyword sets 0..8 (nullptr = unused; Lua uses 8)
    const StyleMap *styles;
    int nStyles;
    const char *props = nullptr;   // extra lexer properties: "key=value;key=value"
    int  tabWidth = 4;             // columns per indent step / tab stop (also the indentation-guide spacing)
    bool useTabs = false;          // false: Tab key inserts spaces; true: it inserts a real tab (Makefile, Go)
};

// nullptr = plain text
const Lang *forFile(const QString &fileName);

// Key used for a category in theme files ("keyword", "function", ...)
const char *catKey(Cat c);

// How a language writes comments. `line` set: line comments ("//", "#", "--", "REM").
// Only `open`/`close` set: block comments only ("/* */", "<!-- -->"). All null: no comment syntax (plain text, JSON, ...).
struct CommentStyle { const char *line = nullptr; const char *open = nullptr; const char *close = nullptr; };
CommentStyle commentStyle(const Lang *l);

} // namespace Languages
