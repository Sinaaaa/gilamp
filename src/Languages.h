#pragma once
#include <QString>

// Table-driven language definitions: file extension -> Lexilla lexer, keyword sets,
// and which lexer style ids get which colour category.
namespace Languages {

enum Cat { Default, Comment, Keyword, Keyword2, String, Number, Preproc, Operator, Special, Error, Heading, CatCount };

struct StyleMap { int style; Cat cat; };

struct Lang {
    const char *name;          // shown nowhere yet, handy for a future status bar
    const char *exts;          // space separated, lowercase, or full file names
    const char *lexer;         // Lexilla lexer name
    const char *keywords[9];   // keyword sets 0..8 (nullptr = unused; Lua uses 8)
    const StyleMap *styles;
    int nStyles;
};

// nullptr = plain text
const Lang *forFile(const QString &fileName);

// 0xRRGGBB for a colour category
unsigned color(Cat c, bool dark);

} // namespace Languages
