#include "Languages.h"
#include "SciLexer.h"

#include <QFileInfo>
#include <string>

namespace Languages {

#define N(a) int(sizeof(a) / sizeof((a)[0]))

// ---------------------------------------------------------------- style maps
static const StyleMap kCpp[] = {
    {SCE_C_COMMENT, Comment}, {SCE_C_COMMENTLINE, Comment}, {SCE_C_COMMENTDOC, Comment},
    {SCE_C_COMMENTLINEDOC, Comment}, {SCE_C_COMMENTDOCKEYWORD, Special}, {SCE_C_COMMENTDOCKEYWORDERROR, Error},
    {SCE_C_NUMBER, Number}, {SCE_C_WORD, Keyword}, {SCE_C_WORD2, Keyword2},
    {SCE_C_STRING, String}, {SCE_C_CHARACTER, String}, {SCE_C_VERBATIM, String}, {SCE_C_REGEX, String},
    {SCE_C_STRINGRAW, String}, {SCE_C_STRINGEOL, Error}, {SCE_C_ESCAPESEQUENCE, Special},
    {SCE_C_PREPROCESSOR, Preproc}, {SCE_C_OPERATOR, Operator},
};
static const StyleMap kPython[] = {
    {SCE_P_COMMENTLINE, Comment}, {SCE_P_COMMENTBLOCK, Comment}, {SCE_P_NUMBER, Number},
    {SCE_P_STRING, String}, {SCE_P_CHARACTER, String}, {SCE_P_TRIPLE, String}, {SCE_P_TRIPLEDOUBLE, String},
    {SCE_P_STRINGEOL, Error}, {SCE_P_WORD, Keyword}, {SCE_P_WORD2, Special}, {SCE_P_IDENTIFIER, Default},
    {SCE_P_CLASSNAME, Special}, {SCE_P_DEFNAME, Special}, {SCE_P_DECORATOR, Preproc}, {SCE_P_OPERATOR, Operator},
};
static const StyleMap kBash[] = {
    {SCE_SH_ERROR, Error}, {SCE_SH_COMMENTLINE, Comment}, {SCE_SH_NUMBER, Number}, {SCE_SH_WORD, Keyword},
    {SCE_SH_STRING, String}, {SCE_SH_CHARACTER, String}, {SCE_SH_OPERATOR, Operator},
    {SCE_SH_SCALAR, Special}, {SCE_SH_PARAM, Special}, {SCE_SH_BACKTICKS, Preproc},
    {SCE_SH_HERE_DELIM, Preproc}, {SCE_SH_HERE_Q, String},
};
static const StyleMap kRust[] = {
    {SCE_RUST_COMMENTBLOCK, Comment}, {SCE_RUST_COMMENTLINE, Comment}, {SCE_RUST_COMMENTBLOCKDOC, Comment},
    {SCE_RUST_COMMENTLINEDOC, Comment}, {SCE_RUST_NUMBER, Number}, {SCE_RUST_WORD, Keyword},
    {SCE_RUST_WORD2, Keyword2}, {SCE_RUST_WORD3, Keyword2}, {SCE_RUST_STRING, String},
    {SCE_RUST_STRINGR, String}, {SCE_RUST_CHARACTER, String}, {SCE_RUST_BYTESTRING, String},
    {SCE_RUST_BYTESTRINGR, String}, {SCE_RUST_BYTECHARACTER, String}, {SCE_RUST_MACRO, Preproc},
    {SCE_RUST_LIFETIME, Special}, {SCE_RUST_OPERATOR, Operator}, {SCE_RUST_LEXERROR, Error},
};
static const StyleMap kJson[] = {
    {SCE_JSON_NUMBER, Number}, {SCE_JSON_STRING, String}, {SCE_JSON_STRINGEOL, Error},
    {SCE_JSON_PROPERTYNAME, Keyword2}, {SCE_JSON_ESCAPESEQUENCE, Special}, {SCE_JSON_LINECOMMENT, Comment},
    {SCE_JSON_BLOCKCOMMENT, Comment}, {SCE_JSON_OPERATOR, Operator}, {SCE_JSON_KEYWORD, Keyword},
    {SCE_JSON_LDKEYWORD, Keyword}, {SCE_JSON_ERROR, Error},
};
static const StyleMap kCMake[] = {
    {SCE_CMAKE_COMMENT, Comment}, {SCE_CMAKE_STRINGDQ, String}, {SCE_CMAKE_STRINGLQ, String},
    {SCE_CMAKE_STRINGRQ, String}, {SCE_CMAKE_COMMANDS, Keyword}, {SCE_CMAKE_PARAMETERS, Keyword2},
    {SCE_CMAKE_VARIABLE, Special}, {SCE_CMAKE_USERDEFINED, Preproc}, {SCE_CMAKE_WHILEDEF, Keyword},
    {SCE_CMAKE_FOREACHDEF, Keyword}, {SCE_CMAKE_IFDEFINEDEF, Keyword}, {SCE_CMAKE_MACRODEF, Keyword},
    {SCE_CMAKE_STRINGVAR, Special}, {SCE_CMAKE_NUMBER, Number},
};
static const StyleMap kProps[] = {
    {SCE_PROPS_COMMENT, Comment}, {SCE_PROPS_SECTION, Heading}, {SCE_PROPS_ASSIGNMENT, Operator},
    {SCE_PROPS_DEFVAL, Special}, {SCE_PROPS_KEY, Keyword2},
};
static const StyleMap kYaml[] = {
    {SCE_YAML_COMMENT, Comment}, {SCE_YAML_IDENTIFIER, Keyword2}, {SCE_YAML_KEYWORD, Keyword},
    {SCE_YAML_NUMBER, Number}, {SCE_YAML_REFERENCE, Special}, {SCE_YAML_DOCUMENT, Preproc},
    {SCE_YAML_TEXT, String}, {SCE_YAML_ERROR, Error}, {SCE_YAML_OPERATOR, Operator},
};
static const StyleMap kMarkdown[] = {
    {SCE_MARKDOWN_HEADER1, Heading}, {SCE_MARKDOWN_HEADER2, Heading}, {SCE_MARKDOWN_HEADER3, Heading},
    {SCE_MARKDOWN_HEADER4, Heading}, {SCE_MARKDOWN_HEADER5, Heading}, {SCE_MARKDOWN_HEADER6, Heading},
    {SCE_MARKDOWN_STRONG1, Keyword}, {SCE_MARKDOWN_STRONG2, Keyword},
    {SCE_MARKDOWN_EM1, Special}, {SCE_MARKDOWN_EM2, Special},
    {SCE_MARKDOWN_CODE, String}, {SCE_MARKDOWN_CODE2, String}, {SCE_MARKDOWN_CODEBK, String},
    {SCE_MARKDOWN_LINK, Number}, {SCE_MARKDOWN_BLOCKQUOTE, Comment},
    {SCE_MARKDOWN_ULIST_ITEM, Operator}, {SCE_MARKDOWN_OLIST_ITEM, Operator}, {SCE_MARKDOWN_HRULE, Operator},
};
// Lua, matched to the reference screenshot (VS Code Tokyo Night):
//   WORD  = keywords (local, function, ...) -> purple
//   WORD2 = builtins (print, require, pairs, string/table/...) -> cyan, NOT blue
//   WORD3 = constants (self, _G, _VERSION) -> red, like `this` in the reference
//   WORD4-8 unused by this lexer -> Default, never a colour
//   IDENTIFIER -> Default (light). It was unmapped before, so identifiers
//   fell through to whatever style the lexer last left behind -- in practice
//   the green string colour, which is why every variable name in the
//   screenshot is green and green dominates the whole file.
static const StyleMap kLua[] = {
    {SCE_LUA_COMMENT, Comment}, {SCE_LUA_COMMENTLINE, Comment}, {SCE_LUA_COMMENTDOC, Comment},
    {SCE_LUA_NUMBER, Number},
    {SCE_LUA_WORD, Keyword},
    // WORD2-WORD8 = builtins + every library (string/table/math/coroutine/
    // debug/io/os/package): Special, i.e. GREEN italic in Catppuccin/Geany.
    // NOT String: strings are YELLOW in Geany, builtins are GREEN, and the
    // two must stay separable -- lumping them made "up" green in ours.
    {SCE_LUA_WORD2, Special}, {SCE_LUA_WORD3, Special}, {SCE_LUA_WORD4, Special},
    {SCE_LUA_WORD5, Special}, {SCE_LUA_WORD6, Special}, {SCE_LUA_WORD7, Special},
    {SCE_LUA_WORD8, Special},
    {SCE_LUA_STRING, String}, {SCE_LUA_CHARACTER, String}, {SCE_LUA_LITERALSTRING, String},
    {SCE_LUA_STRINGEOL, Error}, {SCE_LUA_PREPROCESSOR, Preproc}, {SCE_LUA_OPERATOR, Operator},
    {SCE_LUA_LABEL, Special}, {SCE_LUA_IDENTIFIER, Default},
};
static const StyleMap kSql[] = {
    {SCE_SQL_COMMENT, Comment}, {SCE_SQL_COMMENTLINE, Comment}, {SCE_SQL_COMMENTDOC, Comment},
    {SCE_SQL_COMMENTLINEDOC, Comment}, {SCE_SQL_COMMENTDOCKEYWORD, Special},
    {SCE_SQL_COMMENTDOCKEYWORDERROR, Error}, {SCE_SQL_NUMBER, Number}, {SCE_SQL_WORD, Keyword},
    {SCE_SQL_WORD2, Keyword2}, {SCE_SQL_STRING, String}, {SCE_SQL_CHARACTER, String},
    {SCE_SQL_OPERATOR, Operator}, {SCE_SQL_IDENTIFIER, Default}, {SCE_SQL_SQLPLUS, Preproc},
    {SCE_SQL_SQLPLUS_COMMENT, Comment}, {SCE_SQL_SQLPLUS_PROMPT, Preproc},
};
static const StyleMap kCss[] = {
    {SCE_CSS_COMMENT, Comment}, {SCE_CSS_TAG, Keyword},
    {SCE_CSS_CLASS, Keyword2}, {SCE_CSS_PSEUDOCLASS, Keyword2}, {SCE_CSS_UNKNOWN_PSEUDOCLASS, Error},
    {SCE_CSS_OPERATOR, Operator}, {SCE_CSS_IDENTIFIER, Keyword2}, {SCE_CSS_UNKNOWN_IDENTIFIER, Error},
    {SCE_CSS_VALUE, Number}, {SCE_CSS_ATTRIBUTE, Special}, {SCE_CSS_ID, Special},
    {SCE_CSS_DOUBLESTRING, String}, {SCE_CSS_SINGLESTRING, String}, {SCE_CSS_IMPORTANT, Preproc},
    {SCE_CSS_DIRECTIVE, Preproc}, {SCE_CSS_VARIABLE, Special},
};
static const StyleMap kRuby[] = {
    {SCE_RB_COMMENTLINE, Comment}, {SCE_RB_POD, Comment}, {SCE_RB_NUMBER, Number},
    {SCE_RB_WORD, Keyword}, {SCE_RB_WORD_DEMOTED, Keyword2}, {SCE_RB_STRING, String},
    {SCE_RB_CHARACTER, String}, {SCE_RB_CLASSNAME, Special}, {SCE_RB_DEFNAME, Special},
    {SCE_RB_OPERATOR, Operator}, {SCE_RB_IDENTIFIER, Default}, {SCE_RB_REGEX, String},
    {SCE_RB_GLOBAL, Special}, {SCE_RB_SYMBOL, Special}, {SCE_RB_MODULE_NAME, Special},
    {SCE_RB_INSTANCE_VAR, Special}, {SCE_RB_CLASS_VAR, Special}, {SCE_RB_BACKTICKS, Preproc},
    {SCE_RB_DATASECTION, Preproc}, {SCE_RB_ERROR, Error},
    {SCE_RB_HERE_DELIM, Preproc}, {SCE_RB_HERE_Q, String}, {SCE_RB_HERE_QQ, String},
    {SCE_RB_HERE_QX, String}, {SCE_RB_STRING_Q, String}, {SCE_RB_STRING_QQ, String},
    {SCE_RB_STRING_QX, String}, {SCE_RB_STRING_QR, String}, {SCE_RB_STRING_QW, String},
};
static const StyleMap kPerl[] = {
    {SCE_PL_COMMENTLINE, Comment}, {SCE_PL_POD, Comment}, {SCE_PL_NUMBER, Number},
    {SCE_PL_WORD, Keyword}, {SCE_PL_STRING, String}, {SCE_PL_CHARACTER, String},
    {SCE_PL_PUNCTUATION, Operator}, {SCE_PL_PREPROCESSOR, Preproc}, {SCE_PL_OPERATOR, Operator},
    {SCE_PL_IDENTIFIER, Default}, {SCE_PL_SCALAR, Special}, {SCE_PL_ARRAY, Special},
    {SCE_PL_HASH, Special}, {SCE_PL_SYMBOLTABLE, Special}, {SCE_PL_REGEX, String},
    {SCE_PL_REGSUBST, String}, {SCE_PL_LONGQUOTE, String}, {SCE_PL_BACKTICKS, Preproc},
    {SCE_PL_DATASECTION, Preproc}, {SCE_PL_ERROR, Error},
    {SCE_PL_HERE_DELIM, Preproc}, {SCE_PL_HERE_Q, String}, {SCE_PL_HERE_QQ, String},
    {SCE_PL_HERE_QX, String}, {SCE_PL_STRING_Q, String}, {SCE_PL_STRING_QQ, String},
    {SCE_PL_STRING_QX, String}, {SCE_PL_STRING_QR, String}, {SCE_PL_STRING_QW, String},
    {SCE_PL_POD_VERB, Comment},
};
static const StyleMap kPowerShell[] = {
    {SCE_POWERSHELL_COMMENT, Comment}, {SCE_POWERSHELL_COMMENTSTREAM, Comment},
    {SCE_POWERSHELL_STRING, String}, {SCE_POWERSHELL_CHARACTER, String},
    {SCE_POWERSHELL_NUMBER, Number}, {SCE_POWERSHELL_VARIABLE, Special},
    {SCE_POWERSHELL_OPERATOR, Operator}, {SCE_POWERSHELL_IDENTIFIER, Default},
    {SCE_POWERSHELL_KEYWORD, Keyword}, {SCE_POWERSHELL_CMDLET, Keyword2},
    {SCE_POWERSHELL_ALIAS, Keyword2}, {SCE_POWERSHELL_FUNCTION, Special},
    {SCE_POWERSHELL_HERE_STRING, String}, {SCE_POWERSHELL_HERE_CHARACTER, String},
};
static const StyleMap kBatch[] = {
    {SCE_BAT_COMMENT, Comment}, {SCE_BAT_WORD, Keyword}, {SCE_BAT_LABEL, Special},
    {SCE_BAT_HIDE, Comment}, {SCE_BAT_COMMAND, Keyword2}, {SCE_BAT_IDENTIFIER, Default},
    {SCE_BAT_OPERATOR, Operator},
};
static const StyleMap kDiff[] = {
    {SCE_DIFF_COMMENT, Comment}, {SCE_DIFF_COMMAND, Keyword}, {SCE_DIFF_HEADER, Heading},
    {SCE_DIFF_POSITION, Number}, {SCE_DIFF_DELETED, Error}, {SCE_DIFF_ADDED, String},
    {SCE_DIFF_CHANGED, Keyword2},
};
static const StyleMap kMarkup[] = {   // hypertext + xml share the SCE_H_* styles
    {SCE_H_TAG, Keyword}, {SCE_H_TAGUNKNOWN, Keyword}, {SCE_H_TAGEND, Keyword},
    {SCE_H_ATTRIBUTE, Keyword2}, {SCE_H_ATTRIBUTEUNKNOWN, Keyword2},
    {SCE_H_NUMBER, Number}, {SCE_H_DOUBLESTRING, String}, {SCE_H_SINGLESTRING, String},
    {SCE_H_COMMENT, Comment}, {SCE_H_ENTITY, Special}, {SCE_H_CDATA, String},
    {SCE_H_XMLSTART, Preproc}, {SCE_H_XMLEND, Preproc}, {SCE_H_DOUBLESTRING, String},
};

// ------------------------------------------------------------------ keywords
static const char *kCppKw =
    "alignas alignof and and_eq asm auto bitand bitor break case catch class compl concept const "
    "consteval constexpr constinit const_cast continue co_await co_return co_yield decltype default "
    "delete do dynamic_cast else enum explicit export extern false for friend goto if inline mutable "
    "namespace new noexcept not not_eq nullptr operator or or_eq private protected public register "
    "reinterpret_cast requires return sizeof static static_assert static_cast struct switch template "
    "this thread_local throw true try typedef typeid typename union using virtual volatile while xor xor_eq "
    "override final";
static const char *kCppTypes =
    "bool char char8_t char16_t char32_t double float int long short signed unsigned void wchar_t "
    "size_t ssize_t ptrdiff_t intptr_t uintptr_t int8_t int16_t int32_t int64_t uint8_t uint16_t "
    "uint32_t uint64_t string vector map set unique_ptr shared_ptr";
static const char *kJsKw =
    "async await break case catch class const continue debugger default delete do else export extends "
    "false finally for from function if implements import in instanceof interface let new null of "
    "package private protected public return static super switch this throw true try typeof var void "
    "while with yield type enum readonly abstract as declare namespace";
static const char *kJsTypes = "any boolean number string symbol undefined never unknown object Array Map Set Promise";
static const char *kPyKw =
    "False None True and as assert async await break class continue def del elif else except finally "
    "for from global if import in is lambda nonlocal not or pass raise return try while with yield match case";
static const char *kPyBuiltins =
    "abs all any bool bytes dict enumerate filter float format frozenset getattr hasattr input int "
    "isinstance iter len list map max min next object open print range repr reversed round set "
    "setattr sorted str sum super tuple type zip self cls";
static const char *kBashKw =
    "if then else elif fi case esac for select while until do done in function time coproc "
    "break continue return exit export local readonly declare unset shift source alias eval exec "
    "cd echo printf read set test trap true false";
static const char *kRustKw =
    "as async await break const continue crate dyn else enum extern false fn for if impl in let loop "
    "match mod move mut pub ref return self Self static struct super trait true type unsafe use where while";
static const char *kRustTypes =
    "bool char f32 f64 i8 i16 i32 i64 i128 isize u8 u16 u32 u64 u128 usize str String Vec Option Result Box";
static const char *kLuaKw =
    "and break do else elseif end false for function goto if in local nil not or repeat return then true until while _G _VERSION self";
// Lexilla's Lua lexer has 8 keyword sets: 0 keywords, 1 basic functions,
// 2 string, 3 table, 4 math, 5 coroutine, 6 debug, 7 io/os/package.
// Passing only 3 sets (as before) left sets 2..7 empty, so `table`, `math`,
// `string` and their members fell through to plain light text in Geany's
// Catppuccin they are all the same green as strings/builtins.
// Library names themselves live in set 1 so `table.` / `math.` colour too.
static const char *kLuaBuiltins =
    "assert collectgarbage dofile error getmetatable ipairs load loadfile next pairs pcall print "
    "rawequal rawget rawset require select setmetatable tonumber tostring type xpcall "
    "coroutine debug io math os package string table utf8";
static const char *kLuaStringLib =
    "byte char dump find format gmatch gsub len lower match rep reverse sub upper";
static const char *kLuaTableLib = "concat insert maxn pack remove sort unpack";
static const char *kLuaMathLib =
    "abs acos asin atan atan2 ceil cos cosh deg exp floor fmod frexp huge ldexp log log10 "
    "max min modf pi pow rad random randomseed sin sinh sqrt tan tanh";
static const char *kLuaCoroutineLib = "create resume running status wrap yield";
static const char *kLuaDebugLib =
    "debug gethook getinfo getlocal getmetatable getregistry getupvalue "
    "sethook setlocal setmetatable setupvalue traceback";
static const char *kLuaIoOsLib =
    "close flush input lines open output popen read tmpfile write "
    "clock date difftime execute exit getenv remove rename setlocale time tmpname "
    "config cpath loaded loadlib path preload searchers seeall";
static const char *kGoKw = "break case chan const continue default defer else fallthrough for func go goto if import interface map package range return select struct switch type var";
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
    {"C/C++",     "c h cc cpp cxx hpp hh hxx ino cu cuh", "cpp",    {kCppKw, kCppTypes, nullptr}, kCpp, N(kCpp)},
    {"JavaScript","js mjs cjs ts jsx tsx java cs",        "cpp",    {kJsKw, kJsTypes, nullptr},   kCpp, N(kCpp)},
    {"Lua",       "lua",                                    "lua",    {kLuaKw, kLuaBuiltins, kLuaStringLib, kLuaTableLib, kLuaMathLib, kLuaCoroutineLib, kLuaDebugLib, kLuaIoOsLib}, kLua, N(kLua)},
    {"Go",        "go",                                     "cpp",    {kGoKw, kGoTypes, nullptr},   kCpp, N(kCpp)},
    {"Swift",     "swift",                                  "cpp",    {kSwiftKw, nullptr, nullptr}, kCpp, N(kCpp)},
    {"Kotlin",    "kt kts",                                 "cpp",    {kKotlinKw, nullptr, nullptr},kCpp, N(kCpp)},
    {"Dart",      "dart",                                   "cpp",    {kDartKw, nullptr, nullptr},  kCpp, N(kCpp)},
    {"Scala",     "scala sc",                               "cpp",    {kScalaKw, nullptr, nullptr}, kCpp, N(kCpp)},
    {"Objective-C","m mm",                                  "cpp",    {kCppKw, kCppTypes, nullptr}, kCpp, N(kCpp)},
    {"Groovy",    "groovy gradle",                          "cpp",    {kJsKw, nullptr, nullptr},    kCpp, N(kCpp)},
    {"PHP",       "php phtml php3 php4 php5 phps",         "hypertext", {kPhpKw, nullptr, nullptr}, kMarkup, N(kMarkup)},
    {"Vue",       "vue",                                    "hypertext", {kJsKw, nullptr, nullptr}, kMarkup, N(kMarkup)},
    {"SQL",       "sql mysql pgsql psql sqlite",            "sql",    {kSqlKw, nullptr, nullptr},  kSql, N(kSql)},
    {"CSS",       "css scss less",                          "css",    {nullptr, nullptr, nullptr}, kCss, N(kCss)},
    {"Ruby",      "rb rake gemfile",                        "ruby",   {kRubyKw, kRubyBuiltins, nullptr}, kRuby, N(kRuby)},
    {"Perl",      "pl pm t",                                "perl",   {kPerlKw, nullptr, nullptr},  kPerl, N(kPerl)},
    {"PowerShell","ps1 psm1 psd1",                          "powershell", {kPowerShellKw, nullptr, nullptr}, kPowerShell, N(kPowerShell)},
    {"Batch",     "bat cmd",                                "batch",  {kBatchKw, nullptr, nullptr},kBatch, N(kBatch)},
    {"Diff",      "diff patch",                             "diff",   {nullptr, nullptr, nullptr},  kDiff, N(kDiff)},
    {"Python",    "py pyw",                               "python", {kPyKw, kPyBuiltins, nullptr},kPython, N(kPython)},
    {"Shell",     "sh bash zsh profile bashrc zshrc",     "bash",   {kBashKw, nullptr, nullptr},  kBash, N(kBash)},
    {"Rust",      "rs",                                   "rust",   {kRustKw, kRustTypes, nullptr},kRust, N(kRust)},
    {"JSON",      "json jsonc",                           "json",   {kJsonKw, nullptr, nullptr},  kJson, N(kJson)},
    {"CMake",     "cmake cmakelists.txt",                 "cmake",  {kCMakeCmds, kCMakeParams, nullptr}, kCMake, N(kCMake)},
    {"Config",    "conf ini cfg properties desktop service", "props", {nullptr, nullptr, nullptr}, kProps, N(kProps)},
    {"YAML",      "yml yaml",                             "yaml",   {kYamlKw, nullptr, nullptr},  kYaml, N(kYaml)},
    {"Markdown",  "md markdown",                          "markdown", {nullptr, nullptr, nullptr},kMarkdown, N(kMarkdown)},
    {"HTML",      "html htm xhtml",                       "hypertext", {nullptr, nullptr, nullptr}, kMarkup, N(kMarkup)},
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

unsigned color(Cat c, bool dark)
{
    //                                Default   Comment   Keyword   Keyword2  String    Number    Preproc   Operator  Special   Error     Heading
    static const unsigned light[] = {0x24292E, 0x6A737D, 0xD73A49, 0x005CC5, 0x22863A, 0x005CC5, 0xE36209, 0x24292E, 0x6F42C1, 0xCB2431, 0x005CC5};
    static const unsigned darkc[] = {0xC9D1D9, 0x8B949E, 0xFF7B72, 0x79C0FF, 0xA5D6FF, 0x79C0FF, 0xFFA657, 0xC9D1D9, 0xD2A8FF, 0xF85149, 0x79C0FF};
    return (dark ? darkc : light)[c];
}

} // namespace Languages
