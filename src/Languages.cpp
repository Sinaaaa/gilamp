#include "Languages.h"
#include "SciLexer.h"

#include <QFileInfo>
#include <cstring>
#include <string>

namespace Languages {

#define N(a) int(sizeof(a) / sizeof((a)[0]))

// ---------------------------------------------------------------- style maps
// Rule of thumb (follows the Tokyo Night / Catppuccin VS Code themes): colour by the KIND of
// element, not by the lexer's own style name. Every style a lexer can emit should be listed;
// unlisted styles fall back to the plain editor foreground.
static const StyleMap kCpp[] = {
    {SCE_C_COMMENT, Comment}, {SCE_C_COMMENTLINE, Comment}, {SCE_C_COMMENTDOC, Comment},
    {SCE_C_COMMENTLINEDOC, Comment}, {SCE_C_COMMENTDOCKEYWORD, Comment}, {SCE_C_COMMENTDOCKEYWORDERROR, Error},
    {SCE_C_PREPROCESSORCOMMENT, Comment}, {SCE_C_PREPROCESSORCOMMENTDOC, Comment}, {SCE_C_TASKMARKER, Comment},
    {SCE_C_NUMBER, Number}, {SCE_C_USERLITERAL, Number},
    {SCE_C_WORD, Keyword}, {SCE_C_WORD2, Type}, {SCE_C_GLOBALCLASS, Constant},   // set 3 = true/false/null...
    {SCE_C_STRING, String}, {SCE_C_CHARACTER, String}, {SCE_C_VERBATIM, String}, {SCE_C_STRINGRAW, String},
    {SCE_C_TRIPLEVERBATIM, String}, {SCE_C_HASHQUOTEDSTRING, String}, {SCE_C_UUID, String},
    {SCE_C_REGEX, Regex}, {SCE_C_STRINGEOL, Error}, {SCE_C_ESCAPESEQUENCE, Escape},
    {SCE_C_PREPROCESSOR, Preproc}, {SCE_C_OPERATOR, Operator}, {SCE_C_IDENTIFIER, Default},
};
// JavaScript/TypeScript (and Java/C#, which share the entry): same as kCpp except doc-comment
// keywords (@param, @returns...) take Tag, as in the VS Code themes, instead of comment colour.
static const StyleMap kJs[] = {
    {SCE_C_COMMENT, Comment}, {SCE_C_COMMENTLINE, Comment}, {SCE_C_COMMENTDOC, Comment},
    {SCE_C_COMMENTLINEDOC, Comment}, {SCE_C_COMMENTDOCKEYWORD, Tag}, {SCE_C_COMMENTDOCKEYWORDERROR, Error},
    {SCE_C_PREPROCESSORCOMMENT, Comment}, {SCE_C_PREPROCESSORCOMMENTDOC, Comment}, {SCE_C_TASKMARKER, Comment},
    {SCE_C_NUMBER, Number}, {SCE_C_USERLITERAL, Number},
    {SCE_C_WORD, Keyword}, {SCE_C_WORD2, Type}, {SCE_C_GLOBALCLASS, Constant},
    {SCE_C_STRING, String}, {SCE_C_CHARACTER, String}, {SCE_C_VERBATIM, String}, {SCE_C_STRINGRAW, String},
    {SCE_C_TRIPLEVERBATIM, String}, {SCE_C_HASHQUOTEDSTRING, String}, {SCE_C_UUID, String},
    {SCE_C_REGEX, Regex}, {SCE_C_STRINGEOL, Error}, {SCE_C_ESCAPESEQUENCE, Escape},
    {SCE_C_PREPROCESSOR, Preproc}, {SCE_C_OPERATOR, Operator}, {SCE_C_IDENTIFIER, Default},
};
static const StyleMap kPython[] = {
    {SCE_P_COMMENTLINE, Comment}, {SCE_P_COMMENTBLOCK, Comment}, {SCE_P_NUMBER, Number},
    {SCE_P_STRING, String}, {SCE_P_CHARACTER, String}, {SCE_P_TRIPLE, Doc}, {SCE_P_TRIPLEDOUBLE, Doc},
    {SCE_P_FSTRING, String}, {SCE_P_FCHARACTER, String}, {SCE_P_FTRIPLE, String}, {SCE_P_FTRIPLEDOUBLE, String},
    {SCE_P_STRINGEOL, Error}, {SCE_P_WORD, Keyword}, {SCE_P_WORD2, Builtin}, {SCE_P_IDENTIFIER, Default},
    {SCE_P_CLASSNAME, Type}, {SCE_P_DEFNAME, Function}, {SCE_P_DECORATOR, Function}, {SCE_P_OPERATOR, Operator},
};
static const StyleMap kMake[] = {
    {SCE_MAKE_COMMENT, Comment}, {SCE_MAKE_PREPROCESSOR, Preproc}, {SCE_MAKE_IDENTIFIER, Property},
    {SCE_MAKE_OPERATOR, Operator}, {SCE_MAKE_TARGET, Function}, {SCE_MAKE_IDEOL, Error},
};
static const StyleMap kBash[] = {
    {SCE_SH_ERROR, Error}, {SCE_SH_COMMENTLINE, Comment}, {SCE_SH_NUMBER, Number}, {SCE_SH_WORD, Keyword},
    {SCE_SH_STRING, String}, {SCE_SH_CHARACTER, String}, {SCE_SH_OPERATOR, Operator},
    {SCE_SH_IDENTIFIER, Default}, {SCE_SH_SCALAR, Default}, {SCE_SH_PARAM, Default}, {SCE_SH_BACKTICKS, Preproc},
    {SCE_SH_HERE_DELIM, Preproc}, {SCE_SH_HERE_Q, String},
};
static const StyleMap kRust[] = {
    {SCE_RUST_COMMENTBLOCK, Comment}, {SCE_RUST_COMMENTLINE, Comment}, {SCE_RUST_COMMENTBLOCKDOC, Comment},
    {SCE_RUST_COMMENTLINEDOC, Comment}, {SCE_RUST_NUMBER, Number}, {SCE_RUST_WORD, Keyword},
    {SCE_RUST_WORD2, Type}, {SCE_RUST_WORD3, Type}, {SCE_RUST_WORD4, Constant}, {SCE_RUST_WORD5, This},
    {SCE_RUST_STRING, String}, {SCE_RUST_STRINGR, String}, {SCE_RUST_CHARACTER, String},
    {SCE_RUST_BYTESTRING, String}, {SCE_RUST_BYTESTRINGR, String}, {SCE_RUST_BYTECHARACTER, String},
    {SCE_RUST_MACRO, Function}, {SCE_RUST_LIFETIME, Keyword}, {SCE_RUST_OPERATOR, Operator},
    {SCE_RUST_LEXERROR, Error}, {SCE_RUST_IDENTIFIER, Default},
};
static const StyleMap kJson[] = {
    {SCE_JSON_NUMBER, Number}, {SCE_JSON_STRING, String}, {SCE_JSON_STRINGEOL, Error},
    {SCE_JSON_PROPERTYNAME, Property}, {SCE_JSON_ESCAPESEQUENCE, Escape}, {SCE_JSON_LINECOMMENT, Comment},
    {SCE_JSON_BLOCKCOMMENT, Comment}, {SCE_JSON_OPERATOR, Operator}, {SCE_JSON_KEYWORD, Constant},
    {SCE_JSON_LDKEYWORD, Keyword}, {SCE_JSON_ERROR, Error},
};
static const StyleMap kCMake[] = {
    {SCE_CMAKE_COMMENT, Comment}, {SCE_CMAKE_STRINGDQ, String}, {SCE_CMAKE_STRINGLQ, String},
    {SCE_CMAKE_STRINGRQ, String}, {SCE_CMAKE_COMMANDS, Function}, {SCE_CMAKE_PARAMETERS, Keyword},
    {SCE_CMAKE_VARIABLE, Default}, {SCE_CMAKE_USERDEFINED, Function}, {SCE_CMAKE_WHILEDEF, Keyword},
    {SCE_CMAKE_FOREACHDEF, Keyword}, {SCE_CMAKE_IFDEFINEDEF, Keyword}, {SCE_CMAKE_MACRODEF, Keyword},
    {SCE_CMAKE_STRINGVAR, Default}, {SCE_CMAKE_NUMBER, Number},
};
static const StyleMap kProps[] = {
    {SCE_PROPS_COMMENT, Comment}, {SCE_PROPS_SECTION, Heading}, {SCE_PROPS_ASSIGNMENT, Operator},
    {SCE_PROPS_DEFVAL, Constant}, {SCE_PROPS_KEY, Property},
};
static const StyleMap kYaml[] = {
    {SCE_YAML_COMMENT, Comment}, {SCE_YAML_IDENTIFIER, Property}, {SCE_YAML_KEYWORD, Constant},
    {SCE_YAML_NUMBER, Number}, {SCE_YAML_REFERENCE, Preproc}, {SCE_YAML_DOCUMENT, Keyword},
    {SCE_YAML_TEXT, String}, {SCE_YAML_ERROR, Error}, {SCE_YAML_OPERATOR, Operator},
};
static const StyleMap kMarkdown[] = {
    {SCE_MARKDOWN_HEADER1, Heading}, {SCE_MARKDOWN_HEADER2, Heading}, {SCE_MARKDOWN_HEADER3, Heading},
    {SCE_MARKDOWN_HEADER4, Heading}, {SCE_MARKDOWN_HEADER5, Heading}, {SCE_MARKDOWN_HEADER6, Heading},
    {SCE_MARKDOWN_STRONG1, Default, FsBold}, {SCE_MARKDOWN_STRONG2, Default, FsBold},
    {SCE_MARKDOWN_EM1, Default, FsItalic}, {SCE_MARKDOWN_EM2, Default, FsItalic},
    {SCE_MARKDOWN_CODE, String}, {SCE_MARKDOWN_CODE2, String}, {SCE_MARKDOWN_CODEBK, String},
    {SCE_MARKDOWN_LINK, Link}, {SCE_MARKDOWN_BLOCKQUOTE, Comment},
    {SCE_MARKDOWN_ULIST_ITEM, Operator}, {SCE_MARKDOWN_OLIST_ITEM, Operator}, {SCE_MARKDOWN_HRULE, Operator},
};
// Lua keyword sets (see kLua* below): 0 keywords -> Keyword, 1 basic functions -> Builtin,
// 2 library members (string/table/math/...) -> Builtin, 3 nil/true/false -> Constant,
// 4 self/_G/_VERSION -> This. Sets 5-7 are unused.
// IDENTIFIER is Default: it used to be unmapped, which is why every variable could end up
// in whatever colour the previous style left behind.
static const StyleMap kLua[] = {
    {SCE_LUA_COMMENT, Comment}, {SCE_LUA_COMMENTLINE, Comment}, {SCE_LUA_COMMENTDOC, Comment},
    {SCE_LUA_NUMBER, Number},
    {SCE_LUA_WORD, Keyword}, {SCE_LUA_WORD2, Builtin}, {SCE_LUA_WORD3, Builtin},
    {SCE_LUA_WORD4, Constant}, {SCE_LUA_WORD5, This},
    {SCE_LUA_WORD6, Default}, {SCE_LUA_WORD7, Default}, {SCE_LUA_WORD8, Default},
    {SCE_LUA_STRING, String}, {SCE_LUA_CHARACTER, String}, {SCE_LUA_LITERALSTRING, String},
    {SCE_LUA_STRINGEOL, Error}, {SCE_LUA_PREPROCESSOR, Preproc}, {SCE_LUA_OPERATOR, Operator},
    {SCE_LUA_LABEL, Constant}, {SCE_LUA_IDENTIFIER, Default},
};
static const StyleMap kSql[] = {
    {SCE_SQL_COMMENT, Comment}, {SCE_SQL_COMMENTLINE, Comment}, {SCE_SQL_COMMENTDOC, Comment},
    {SCE_SQL_COMMENTLINEDOC, Comment}, {SCE_SQL_COMMENTDOCKEYWORD, Comment},
    {SCE_SQL_COMMENTDOCKEYWORDERROR, Error}, {SCE_SQL_NUMBER, Number}, {SCE_SQL_WORD, Keyword},
    {SCE_SQL_WORD2, Type}, {SCE_SQL_STRING, String}, {SCE_SQL_CHARACTER, String},
    {SCE_SQL_OPERATOR, Operator}, {SCE_SQL_IDENTIFIER, Default}, {SCE_SQL_SQLPLUS, Preproc},
    {SCE_SQL_SQLPLUS_COMMENT, Comment}, {SCE_SQL_SQLPLUS_PROMPT, Preproc},
};
// CSS / SCSS / LESS. No keyword lists are supplied, so EVERY property is reported as
// UNKNOWN_IDENTIFIER and every :pseudo as UNKNOWN_PSEUDOCLASS. They used to map to Error,
// which painted all properties red; they are ordinary properties/pseudo-classes here.
//   .tasks / &.sticky -> Class (green)     li, a -> Type (teal)     #id -> Tag (red)
//   background-color -> Property (blue)    .8rem, none -> Constant (orange)
//   @include / !important -> Keyword       :hover -> Attribute (purple)
static const StyleMap kCss[] = {
    {SCE_CSS_COMMENT, Comment}, {SCE_CSS_TAG, Type}, {SCE_CSS_CLASS, Class},
    {SCE_CSS_PSEUDOCLASS, Attribute}, {SCE_CSS_UNKNOWN_PSEUDOCLASS, Attribute},
    {SCE_CSS_PSEUDOELEMENT, Attribute}, {SCE_CSS_EXTENDED_PSEUDOCLASS, Attribute},
    {SCE_CSS_EXTENDED_PSEUDOELEMENT, Attribute},
    {SCE_CSS_OPERATOR, Operator},
    {SCE_CSS_IDENTIFIER, Property}, {SCE_CSS_IDENTIFIER2, Property}, {SCE_CSS_IDENTIFIER3, Property},
    {SCE_CSS_EXTENDED_IDENTIFIER, Property}, {SCE_CSS_UNKNOWN_IDENTIFIER, Property},
    {SCE_CSS_VALUE, Constant}, {SCE_CSS_ATTRIBUTE, Attribute}, {SCE_CSS_ID, Tag},
    {SCE_CSS_DOUBLESTRING, String}, {SCE_CSS_SINGLESTRING, String}, {SCE_CSS_IMPORTANT, Keyword},
    {SCE_CSS_DIRECTIVE, Keyword}, {SCE_CSS_VARIABLE, Default},
};
static const StyleMap kRuby[] = {
    {SCE_RB_COMMENTLINE, Comment}, {SCE_RB_POD, Comment}, {SCE_RB_NUMBER, Number},
    {SCE_RB_WORD, Keyword}, {SCE_RB_WORD_DEMOTED, Keyword}, {SCE_RB_STRING, String},
    {SCE_RB_CHARACTER, String}, {SCE_RB_CLASSNAME, Type}, {SCE_RB_DEFNAME, Function},
    {SCE_RB_OPERATOR, Operator}, {SCE_RB_IDENTIFIER, Default}, {SCE_RB_REGEX, Regex},
    {SCE_RB_GLOBAL, Default}, {SCE_RB_SYMBOL, String}, {SCE_RB_MODULE_NAME, Type},
    {SCE_RB_INSTANCE_VAR, Default}, {SCE_RB_CLASS_VAR, Default}, {SCE_RB_BACKTICKS, Preproc},
    {SCE_RB_DATASECTION, Preproc}, {SCE_RB_ERROR, Error},
    {SCE_RB_HERE_DELIM, Preproc}, {SCE_RB_HERE_Q, String}, {SCE_RB_HERE_QQ, String},
    {SCE_RB_HERE_QX, String}, {SCE_RB_STRING_Q, String}, {SCE_RB_STRING_QQ, String},
    {SCE_RB_STRING_QX, String}, {SCE_RB_STRING_QR, Regex}, {SCE_RB_STRING_QW, String},
};
static const StyleMap kPerl[] = {
    {SCE_PL_COMMENTLINE, Comment}, {SCE_PL_POD, Comment}, {SCE_PL_NUMBER, Number},
    {SCE_PL_WORD, Keyword}, {SCE_PL_STRING, String}, {SCE_PL_CHARACTER, String},
    {SCE_PL_PUNCTUATION, Operator}, {SCE_PL_PREPROCESSOR, Preproc}, {SCE_PL_OPERATOR, Operator},
    {SCE_PL_IDENTIFIER, Default}, {SCE_PL_SCALAR, Default}, {SCE_PL_ARRAY, Default},
    {SCE_PL_HASH, Default}, {SCE_PL_SYMBOLTABLE, Default}, {SCE_PL_REGEX, Regex},
    {SCE_PL_REGSUBST, Regex}, {SCE_PL_LONGQUOTE, String}, {SCE_PL_BACKTICKS, Preproc},
    {SCE_PL_DATASECTION, Preproc}, {SCE_PL_ERROR, Error},
    {SCE_PL_HERE_DELIM, Preproc}, {SCE_PL_HERE_Q, String}, {SCE_PL_HERE_QQ, String},
    {SCE_PL_HERE_QX, String}, {SCE_PL_STRING_Q, String}, {SCE_PL_STRING_QQ, String},
    {SCE_PL_STRING_QX, String}, {SCE_PL_STRING_QR, Regex}, {SCE_PL_STRING_QW, String},
    {SCE_PL_POD_VERB, Comment},
};
static const StyleMap kPowerShell[] = {
    {SCE_POWERSHELL_COMMENT, Comment}, {SCE_POWERSHELL_COMMENTSTREAM, Comment},
    {SCE_POWERSHELL_STRING, String}, {SCE_POWERSHELL_CHARACTER, String},
    {SCE_POWERSHELL_NUMBER, Number}, {SCE_POWERSHELL_VARIABLE, Default},
    {SCE_POWERSHELL_OPERATOR, Operator}, {SCE_POWERSHELL_IDENTIFIER, Default},
    {SCE_POWERSHELL_KEYWORD, Keyword}, {SCE_POWERSHELL_CMDLET, Function},
    {SCE_POWERSHELL_ALIAS, Function}, {SCE_POWERSHELL_FUNCTION, Function},
    {SCE_POWERSHELL_HERE_STRING, String}, {SCE_POWERSHELL_HERE_CHARACTER, String},
};
static const StyleMap kBatch[] = {
    {SCE_BAT_COMMENT, Comment}, {SCE_BAT_WORD, Keyword}, {SCE_BAT_LABEL, Function},
    {SCE_BAT_HIDE, Comment}, {SCE_BAT_COMMAND, Builtin}, {SCE_BAT_IDENTIFIER, Default},
    {SCE_BAT_OPERATOR, Operator},
};
static const StyleMap kDiff[] = {
    {SCE_DIFF_COMMENT, Comment}, {SCE_DIFF_COMMAND, Keyword}, {SCE_DIFF_HEADER, Heading},
    {SCE_DIFF_POSITION, Preproc}, {SCE_DIFF_DELETED, Error}, {SCE_DIFF_ADDED, String},
    {SCE_DIFF_CHANGED, Property},
};
// hypertext (html/php/vue) and xml share the SCE_H_* styles; <script> content is SCE_HJ_*,
// PHP code is SCE_HPHP_* (both were unmapped before, so JS-in-HTML and all PHP were uncoloured).
static const StyleMap kMarkup[] = {
    {SCE_H_TAG, Tag}, {SCE_H_TAGUNKNOWN, Tag}, {SCE_H_TAGEND, Tag},
    {SCE_H_ATTRIBUTE, Attribute}, {SCE_H_ATTRIBUTEUNKNOWN, Attribute},
    {SCE_H_NUMBER, Number}, {SCE_H_DOUBLESTRING, String}, {SCE_H_SINGLESTRING, String}, {SCE_H_VALUE, String},
    {SCE_H_COMMENT, Comment}, {SCE_H_ENTITY, Escape}, {SCE_H_CDATA, String},
    {SCE_H_XMLSTART, Preproc}, {SCE_H_XMLEND, Preproc}, {SCE_H_QUESTION, Preproc},
    {SCE_H_SGML_COMMAND, Preproc}, {SCE_H_SGML_1ST_PARAM, Preproc}, {SCE_H_SGML_DOUBLESTRING, String},
    {SCE_H_SGML_COMMENT, Comment},
    // JavaScript inside <script>
    {SCE_HJ_COMMENT, Comment}, {SCE_HJ_COMMENTLINE, Comment}, {SCE_HJ_COMMENTDOC, Comment},
    {SCE_HJ_NUMBER, Number}, {SCE_HJ_WORD, Default}, {SCE_HJ_KEYWORD, Keyword},
    {SCE_HJ_DOUBLESTRING, String}, {SCE_HJ_SINGLESTRING, String}, {SCE_HJ_SYMBOLS, Operator},
    {SCE_HJ_STRINGEOL, Error}, {SCE_HJ_REGEX, Regex},
    // PHP
    {SCE_HPHP_HSTRING, String}, {SCE_HPHP_SIMPLESTRING, String}, {SCE_HPHP_WORD, Keyword},
    {SCE_HPHP_NUMBER, Number}, {SCE_HPHP_VARIABLE, Default}, {SCE_HPHP_HSTRING_VARIABLE, Default},
    {SCE_HPHP_COMMENT, Comment}, {SCE_HPHP_COMMENTLINE, Comment}, {SCE_HPHP_OPERATOR, Operator},
    {SCE_HPHP_DEFAULT, Default},   // PHP identifiers/function/class names
};

// ------------------------------------------------------------------ keywords
static const char *kCppKw =
    "alignas alignof and and_eq asm auto bitand bitor break case catch class compl concept const "
    "bool char char8_t char16_t char32_t double float int long short signed unsigned void wchar_t "
    "consteval constexpr constinit const_cast continue co_await co_return co_yield decltype default "
    "delete do dynamic_cast else enum explicit export extern for friend goto if inline mutable "
    "namespace new noexcept not not_eq operator or or_eq private protected public register "
    "reinterpret_cast requires return sizeof static static_assert static_cast struct switch template "
    "this thread_local throw try typedef typeid typename union using virtual volatile while xor xor_eq "
    "override final";
// std/sys types only; primitives (int, bool, void...) live in kCppKw so they colour like
// keywords, as in Tokyo Night / Catppuccin. Set 1 -> Type.
static const char *kCppTypes =
    "size_t ssize_t ptrdiff_t intptr_t uintptr_t int8_t int16_t int32_t int64_t uint8_t uint16_t "
    "uint32_t uint64_t nullptr_t string string_view wstring vector map set unordered_map unordered_set "
    "array deque list pair tuple optional variant function span unique_ptr shared_ptr weak_ptr";
// Set 3 (SCE_C_GLOBALCLASS) is used as "language constants" -> Constant (orange).
static const char *kCppConsts = "true false nullptr NULL";
static const char *kJsKw =
    "async await break case catch class const continue debugger default delete do else export extends "
    "finally for from function if implements import in instanceof interface let new of "
    "package private protected public return static super switch this throw try typeof var void "
    "while with yield type enum readonly abstract as declare namespace";
// Set 1 -> Type: TS primitive types plus the built-in classes (String(12345), new Promise...).
static const char *kJsTypes =
    "any boolean number string symbol never unknown object bigint "
    "Array Boolean Date Error Function Map Number Object Promise RegExp Set String Symbol BigInt";
// Set 2 -> doc-comment keywords (@param...), coloured Tag by kJs.
static const char *kJsDocKw =
    "param returns return type author deprecated throws throw see link example since version "
    "todo fixme note warning internal public private protected readonly override abstract";
static const char *kJsConsts = "true false null undefined NaN Infinity";
static const char *kPyKw =
    "False None True and as assert async await break class continue def del elif else except finally "
    "for from global if import in is lambda nonlocal not or pass raise return try while with yield match case";
static const char *kPyBuiltins =
    "abs all any bool bytes dict enumerate filter float format frozenset getattr hasattr input int "
    "isinstance iter len list map max min next object open print range repr reversed round set "
    "setattr sorted str sum super tuple type zip self cls";
#define BASH_KEYWORDS \
    "if then else elif fi case esac for select while until do done in function time coproc " \
    "break continue return exit export local readonly declare unset shift source alias eval exec " \
    "cd echo printf read set test trap true false"
static const char *kBashKw = BASH_KEYWORDS;
// Arch PKGBUILD (a bash script): the variables and functions makepkg looks for are coloured as keywords too
static const char *kPkgbuildKw = BASH_KEYWORDS
    " pkgname pkgbase pkgver pkgrel epoch pkgdesc arch url license groups depends makedepends checkdepends"
    " optdepends provides conflicts replaces backup options install changelog source noextract validpgpkeys"
    " md5sums sha1sums sha224sums sha256sums sha384sums sha512sums b2sums"
    " prepare build check package pkgdir srcdir";
// Makefile directives (lexer word set 0): coloured as preprocessor when they start a line
static const char *kMakeDirectives = "include sinclude ifeq ifneq ifdef ifndef else endif define endef export unexport override vpath undefine";
static const char *kRustKw =
    "as async await break const continue crate dyn else enum extern fn for if impl in let loop "
    "match mod move mut pub ref return static struct super trait type unsafe use where while";
static const char *kRustConsts = "true false";
static const char *kRustSelf = "self Self";
static const char *kRustTypes =
    "bool char f32 f64 i8 i16 i32 i64 i128 isize u8 u16 u32 u64 u128 usize str String Vec Option Result Box";
static const char *kLuaKw =
    "and break do else elseif end for function goto if in local not or repeat return then until while";
static const char *kLuaConsts = "nil true false";
static const char *kLuaSelf = "self _G _VERSION";
// Set 1: basic functions + library names (so `table.` / `math.` colour too).
static const char *kLuaBuiltins =
    "assert collectgarbage dofile error getmetatable ipairs load loadfile next pairs pcall print "
    "rawequal rawget rawset require select setmetatable tonumber tostring type xpcall "
    "coroutine debug io math os package string table utf8";
// Set 2: members of string/table/math/coroutine/debug/io/os/package, merged into one list
// (one colour anyway) so sets 3 and 4 are free for constants and self.
static const char *kLuaLibs =
    "byte char dump find format gmatch gsub len lower match rep reverse sub upper "
    "concat insert maxn pack remove sort unpack "
    "abs acos asin atan atan2 ceil cos cosh deg exp floor fmod frexp huge ldexp log log10 "
    "max min modf pi pow rad random randomseed sin sinh sqrt tan tanh "
    "create resume running status wrap yield "
    "debug gethook getinfo getlocal getregistry getupvalue sethook setlocal setupvalue traceback "
    "close flush input lines open output popen read tmpfile write "
    "clock date difftime execute exit getenv rename setlocale time tmpname "
    "config cpath loaded loadlib path preload searchers seeall";
// QML via the "cpp" lexer: this Lexilla build has NO qml lexer
// (no QML style constants constants in its SciLexer.h, so the dedicated lexer
// cannot even compile). The cpp lexer is the fallback — it already
// handles // and /* */ comments, strings, numbers and operators, and
// its word lists give us exactly what QML needs:
//   set 0 -> SCE_C_WORD (Keyword), set 1 -> SCE_C_WORD2 (Type),
//   set 3 -> SCE_C_GLOBALCLASS (Constant).
// QML declarative words and JS words are merged into set 0, QML/Qt types
// and JS types into set 1, so `property`/`signal`/`import`/`if`/`for`
// are Keyword, `Rectangle`/`Item`/`Text` are Type, `true`/`false`/`null`
// are Constant. What we lose vs a real qml lexer: `onClicked:` labels
// are plain identifiers, not a distinct style. Everything else colours.
static const char *kQmlKw =
    "import as property signal readonly required function var enum alias pragma "
    "component default "
    "async await break case catch class const continue debugger default delete do else export extends "
    "finally for from function if implements import in instanceof interface let new of "
    "package private protected public return static super switch this throw try typeof var void "
    "while with yield type enum readonly abstract as declare namespace";
static const char *kQmlConsts = "true false null undefined NaN Infinity";
// QML/Qt Quick types — the things that appear as `Rectangle { }`, `Text { }`.
// Keep to the common QtQuick / QtQuick.Controls / QtQuick.Layouts set;
// unknown type names still colour as Default identifiers, never as errors.
static const char *kQmlTypes =
    "Item Rectangle Text Image BorderImage AnimatedImage AnimatedSprite "
    "MouseArea Flickable ListView GridView PathView Repeater Loader Component "
    "Column Row Grid Flow StackView SwipeView TabBar TabButton SplitView "
    "Button CheckBox RadioButton Slider Switch TextField TextArea ComboBox "
    "SpinBox Dial RangeSlider ProgressBar BusyIndicator ScrollBar ScrollView "
    "Menu MenuItem MenuBar ToolBar ToolButton Dialog Popup Drawer "
    "ApplicationWindow Window "
    "Timer ShaderEffect ShaderEffectSource Canvas Path PathLine PathArc "
    "PathCurve PathQuad PathCubic PathSvg "
    "PropertyAnimation NumberAnimation ColorAnimation RotationAnimation "
    "SequentialAnimation ParallelAnimation PauseAnimation AnchorAnimation "
    "Behavior Transition State PropertyChanges "
    "QtObject Connections Binding "
    "int double real bool string color url date var list alias "
    "QtQuick QtQuick.Controls QtQuick.Layouts QtQuick.Window QtQml "
    "any boolean number string symbol never unknown object Array Map Set Promise";
static const char *kGoKw = "break case chan const continue default defer else fallthrough for func go goto if import interface map package range return select struct switch type var";
static const char *kGoConsts = "true false nil iota";
static const char *kGoTypes = "bool byte complex64 complex128 error float32 float64 int int8 int16 int32 int64 rune string uint uint8 uint16 uint32 uint64 uintptr";
static const char *kSwiftKw = "associatedtype class deinit enum extension fileprivate func import init inout internal let open operator private precedencegroup protocol public rethrows static struct subscript typealias var break case catch continue default defer do else fallthrough for guard if in repeat return throw switch where while as false is nil self Self super throws true try";
static const char *kKotlinKw = "as break class continue do else false for fun if in interface is null object package return super this throw true try typealias typeof val var when while by catch constructor delegate dynamic final get import init out private protected public set where data sealed crossinline noinline reified";
static const char *kDartKw = "abstract as assert async await break case catch class const continue covariant default deferred do dynamic else enum export extends extension external factory false final finally for Function get hide if implements import in interface is late library mixin new null of on operator part required rethrow return set show static super switch sync this throw true try type typedef var void while with yield";
static const char *kScalaKw = "abstract case catch class def do else extends false final finally for forSome if implicit import lazy match new null object override package private protected return sealed super this throw trait try true type val var while with yield";
static const char *kPhpKw = "abstract and array as break callable case catch class clone const continue declare default do else elseif enddeclare endfor endforeach endif endswitch endwhile extends final finally fn for foreach function global goto if implements include include_once instanceof insteadof interface isset list match namespace new or print private protected public readonly require require_once return static switch throw trait try unset use var while xor yield from echo";
static const char *kSqlKw = "select from where insert into update delete create table drop alter join left right inner outer full cross on group by order having limit offset distinct as and or not null primary key foreign references index view trigger procedure function begin commit rollback transaction union all case when then else end exists between like in is values set";
static const char *kRubyKw = "alias and begin BEGIN break case class def defined do else elsif end END ensure false for if in module next nil not or redo rescue retry return self super then true undef unless until when while yield";
static const char *kRubyBuiltins = "puts print p require require_relative attr_accessor attr_reader attr_writer include extend prepend lambda proc loop raise frozen";
static const char *kPerlKw = "sub my our local use package print say if else elsif unless while until for foreach given when default continue last next redo return goto die warn open close chomp chop split join push pop shift unshift keys values each exists delete defined undef bless tied tie scalar wantarray";
static const char *kPowerShellKw = "begin break catch class continue data do dynamicparam else elseif end enum exit filter finally for foreach from function hidden if in inlinescript invoke local param parallel process return sequence static switch throw trap try until using while workflow";
static const char *kBatchKw = "echo rem set if for goto call exit pause shift cd dir cls copy del move ren type";
static const char *kSqlTypes =
    "int integer bigint smallint tinyint varchar char text date datetime timestamp boolean bool "
    "decimal numeric float double real blob json uuid serial";
static const char *kJsonKw = "true false null";
static const char *kYamlKw = "true false yes no on off null";
static const char *kCMakeCmds =
    "add_custom_command add_custom_target add_definitions add_dependencies add_executable add_library "
    "add_subdirectory add_test cmake_minimum_required cmake_policy configure_file else elseif endforeach "
    "endfunction endif endmacro endwhile execute_process file find_library find_package find_path "
    "foreach function get_filename_component if include include_directories install link_directories "
    "list macro mark_as_advanced message option project return set set_property set_target_properties "
    "string target_compile_definitions target_compile_options target_include_directories "
    "target_link_libraries unset while";
static const char *kCMakeParams =
    "PRIVATE PUBLIC INTERFACE STATIC SHARED MODULE REQUIRED COMPONENTS QUIET ON OFF TRUE FALSE "
    "STATUS FATAL_ERROR WARNING CACHE PARENT_SCOPE GLOB RECURSE";

// ------------------------------------------------------------------- table
static const Lang kLangs[] = {
    {"C/C++",     "c h cc cpp cxx hpp hh hxx ino cu cuh", "cpp",    {kCppKw, kCppTypes, nullptr, kCppConsts}, kCpp, N(kCpp)},
    // backquoted strings: JS template literals (whole literal String, ${} not split out);
    // escape.sequence: \n etc. inside strings take Escape instead of String.
    {"JavaScript","js mjs cjs ts jsx tsx java cs",        "cpp",    {kJsKw, kJsTypes, kJsDocKw, kJsConsts}, kJs, N(kJs),
     "lexer.cpp.backquoted.strings=1;lexer.cpp.escape.sequence=1"},
    {"QML",       "qml",                                    "cpp",    {kQmlKw, kQmlTypes, nullptr, kQmlConsts}, kCpp, N(kCpp)},
    {"Lua",       "lua",                                    "lua",    {kLuaKw, kLuaBuiltins, kLuaLibs, kLuaConsts, kLuaSelf}, kLua, N(kLua)},
    {"Go",        "go",                                     "cpp",    {kGoKw, kGoTypes, nullptr, kGoConsts}, kCpp, N(kCpp), nullptr, 4, true},   // gofmt uses tabs
    {"Swift",     "swift",                                  "cpp",    {kSwiftKw, nullptr, nullptr}, kCpp, N(kCpp)},
    {"Kotlin",    "kt kts",                                 "cpp",    {kKotlinKw, nullptr, nullptr},kCpp, N(kCpp)},
    {"Dart",      "dart",                                   "cpp",    {kDartKw, nullptr, nullptr},  kCpp, N(kCpp)},
    {"Scala",     "scala sc",                               "cpp",    {kScalaKw, nullptr, nullptr}, kCpp, N(kCpp)},
    {"Objective-C","m mm",                                  "cpp",    {kCppKw, kCppTypes, nullptr}, kCpp, N(kCpp)},
    {"Groovy",    "groovy gradle",                          "cpp",    {kJsKw, nullptr, nullptr},    kCpp, N(kCpp)},
    {"PHP",       "php phtml php3 php4 php5 phps",         "hypertext", {nullptr, kJsKw, nullptr, nullptr, kPhpKw}, kMarkup, N(kMarkup)},
    {"Vue",       "vue",                                    "hypertext", {nullptr, kJsKw}, kMarkup, N(kMarkup)},
    {"SQL",       "sql mysql pgsql psql sqlite",            "sql",    {kSqlKw, kSqlTypes, nullptr}, kSql, N(kSql)},
    {"CSS",       "css",                                    "css",    {nullptr, nullptr, nullptr}, kCss, N(kCss)},
    {"SCSS",      "scss",                                   "css",    {nullptr, nullptr, nullptr}, kCss, N(kCss), "lexer.css.scss.language=1"},
    {"LESS",      "less",                                   "css",    {nullptr, nullptr, nullptr}, kCss, N(kCss), "lexer.css.less.language=1"},
    {"Ruby",      "rb rake gemfile",                        "ruby",   {kRubyKw, kRubyBuiltins, nullptr}, kRuby, N(kRuby)},
    {"Perl",      "pl pm t",                                "perl",   {kPerlKw, nullptr, nullptr},  kPerl, N(kPerl)},
    {"PowerShell","ps1 psm1 psd1",                          "powershell", {kPowerShellKw, nullptr, nullptr}, kPowerShell, N(kPowerShell)},
    {"Batch",     "bat cmd",                                "batch",  {kBatchKw, nullptr, nullptr},kBatch, N(kBatch)},
    {"Diff",      "diff patch",                             "diff",   {nullptr, nullptr, nullptr},  kDiff, N(kDiff)},
    {"Python",    "py pyw",                               "python", {kPyKw, kPyBuiltins, nullptr},kPython, N(kPython)},
    {"Shell",     "sh bash zsh profile bashrc zshrc",     "bash",   {kBashKw, nullptr, nullptr},  kBash, N(kBash)},
    {"PKGBUILD",  "pkgbuild",                             "bash",   {kPkgbuildKw, nullptr, nullptr}, kBash, N(kBash)},
    {"Rust",      "rs",                                   "rust",   {kRustKw, kRustTypes, nullptr, kRustConsts, kRustSelf}, kRust, N(kRust)},
    {"JSON",      "json jsonc",                           "json",   {kJsonKw, nullptr, nullptr},  kJson, N(kJson)},
    {"Makefile",  "makefile gnumakefile mk mak",          "makefile", {kMakeDirectives, nullptr, nullptr}, kMake, N(kMake), nullptr, 4, true},   // recipes REQUIRE a real tab
    {"CMake",     "cmake cmakelists.txt",                 "cmake",  {kCMakeCmds, kCMakeParams, nullptr}, kCMake, N(kCMake)},
    {"Config",    "conf ini cfg properties desktop service", "props", {nullptr, nullptr, nullptr}, kProps, N(kProps)},
    {"YAML",      "yml yaml",                             "yaml",   {kYamlKw, nullptr, nullptr},  kYaml, N(kYaml)},
    {"Markdown",  "md markdown",                          "markdown", {nullptr, nullptr, nullptr},kMarkdown, N(kMarkdown)},
    {"HTML",      "html htm xhtml",                       "hypertext", {nullptr, kJsKw}, kMarkup, N(kMarkup)},
    {"XML",       "xml svg ui qrc xsl xslt",              "xml",    {nullptr, nullptr, nullptr},  kMarkup, N(kMarkup)},
};

static bool listHas(const char *list, const std::string &word)
{
    const std::string hay = std::string(" ") + list + " ";
    return hay.find(" " + word + " ") != std::string::npos;
}

const Lang *forFile(const QString &fileName)
{
    const QFileInfo fi(fileName);
    const std::string name = fi.fileName().toLower().toStdString();
    const std::string ext  = fi.suffix().toLower().toStdString();
    for (const Lang &l : kLangs)
        if (listHas(l.exts, name) || (!ext.empty() && listHas(l.exts, ext)))
            return &l;
    return nullptr;
}

CommentStyle commentStyle(const Lang *l)
{
    CommentStyle cs;
    if (!l) return cs;
    static const struct { const char *name, *marker; } kLine[] = {
        {"C/C++", "//"}, {"JavaScript", "//"}, {"QML", "//"}, {"Go", "//"}, {"Swift", "//"}, {"Kotlin", "//"},
        {"Dart", "//"}, {"Scala", "//"}, {"Objective-C", "//"}, {"Groovy", "//"}, {"PHP", "//"}, {"Rust", "//"},
        {"SCSS", "//"}, {"LESS", "//"},
        {"Lua", "--"}, {"SQL", "--"},
        {"Ruby", "#"}, {"Perl", "#"}, {"PowerShell", "#"}, {"Python", "#"}, {"Shell", "#"}, {"PKGBUILD", "#"},
        {"Makefile", "#"}, {"CMake", "#"}, {"Config", "#"}, {"YAML", "#"},
        {"Batch", "REM"},
    };
    for (const auto &m : kLine)
        if (std::strcmp(l->name, m.name) == 0) { cs.line = m.marker; return cs; }
    static const struct { const char *name, *open, *close; } kBlock[] = {
        {"CSS", "/*", "*/"}, {"HTML", "<!--", "-->"}, {"XML", "<!--", "-->"}, {"Markdown", "<!--", "-->"},
    };
    for (const auto &m : kBlock)
        if (std::strcmp(l->name, m.name) == 0) { cs.open = m.open; cs.close = m.close; return cs; }
    return cs;
}

const char *catKey(Cat c)
{
    static const char *keys[CatCount] = {
        "default", "comment", "keyword", "function", "type", "class", "string", "doc", "number", "constant",
        "property", "tag", "attribute", "preproc", "operator", "builtin", "this", "escape", "regex",
        "link", "error", "heading"
    };
    return keys[c];
}

} // namespace Languages
