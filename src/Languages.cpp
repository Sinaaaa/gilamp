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
    {SCE_P_STRINGEOL, Error}, {SCE_P_WORD, Keyword}, {SCE_P_WORD2, Keyword2},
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
