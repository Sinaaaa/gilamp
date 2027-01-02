// Light highlighting for files that have no language of their own (txt, log, ...).
// Quotes and brackets may span lines. One with no closer within kTextSpanLines is
// ignored, so a line only depends on a bounded stretch of text around it.
#pragma once

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "ILexer.h"
#include "Scintilla.h"

constexpr int kTextSpanLines = 500;
constexpr size_t kTextMaxLine = 40000;   // longer lines (minified data and such) stay plain

namespace TextStyle { enum : char { Default = 0, Paren, Bracket, Quote, Comment, Operator, Removed, Host }; }

// Colours a text that starts at a line start outside any quote. styles must be as long
// as text, and all Default on entry.
// Returns, in order, the line starts that lie inside a quote.
inline std::vector<size_t> styleText(std::string_view text, std::vector<char> &styles)
{
    const size_t n = text.size();
    std::string trimmed;   // the text with over-long lines blanked, made only if there is one
    for (size_t at = 0; at < n; ) {
        size_t e = text.find('\n', at);
        if (e == std::string_view::npos) e = n;
        if (e - at > kTextMaxLine) {
            if (trimmed.empty()) trimmed.assign(text);
            std::fill(trimmed.begin() + at, trimmed.begin() + e, ' ');
        }
        at = e + 1;
    }
    if (!trimmed.empty()) text = trimmed;
    const auto isWord = [&](size_t i) {
        const unsigned char c = text[i];
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80;
    };
    const auto isSpace = [&](size_t i) { return text[i] == ' ' || text[i] == '\t' || text[i] == '\r' || text[i] == '\n'; };
    const auto lineEnd = [&](size_t i) { const size_t e = text.find('\n', i); return e == std::string_view::npos ? n : e + 1; };
    std::vector<size_t> starts{0};
    for (size_t i = 0; i < n; ++i) if (text[i] == '\n') starts.push_back(i + 1);
    const auto lineOf = [&](size_t i) { return size_t(std::upper_bound(starts.begin(), starts.end(), i) - starts.begin()) - 1; };

    // 1. Comment lines and quotes, in one pass: a comment line inside a quote is quoted
    //    text, and a quote mark inside a comment line opens nothing.
    struct Pair { std::string_view open, close; };
    static constexpr Pair kQuotes[] = {
        {"\"", "\""}, {"'", "'"}, {"`", "`"},
        {"\u201C", "\u201D"}, {"\u2018", "\u2019"}, {"\u201E", "\u201C"}, {"\u00AB", "\u00BB"}};
    size_t searched[std::size(kQuotes)] = {};   // no closer before this point: do not rescan it
    bool lineStart = true;
    for (size_t i = 0; i < n; ) {
        if (lineStart) {
            lineStart = false;
            size_t f = i;
            while (f < n && (text[f] == ' ' || text[f] == '\t')) ++f;
            const std::string_view rest = text.substr(f, 3);
            if (rest.substr(0, 1) == "#" || rest.substr(0, 2) == "//" || (rest.substr(0, 2) == "--" && rest != "-->")) {
                const size_t e = lineEnd(i);
                std::fill(styles.begin() + i, styles.begin() + e, TextStyle::Comment);
                i = e;
                lineStart = true;
                continue;
            }
        }
        if (text[i] == '\n') { lineStart = true; ++i; continue; }
        const unsigned char c = text[i];   // cheap test first: most bytes cannot open a quote
        if (c != '"' && c != '\'' && c != '`' && c != 0xE2 && c != 0xC2) { ++i; continue; }
        size_t next = i + 1;
        for (size_t q = 0; q < std::size(kQuotes); ++q) {
            const Pair &p = kQuotes[q];
            if (text.compare(i, p.open.size(), p.open) != 0) continue;
            const bool single = p.open == "'";
            if (single && ((i > 0 && isWord(i - 1)) || i + 1 >= n || isSpace(i + 1))) continue;
            if (p.open == "\"" && i > 0 && text[i - 1] >= '0' && text[i - 1] <= '9') continue;   // 5" pipe
            const size_t last = lineOf(i) + kTextSpanLines + 1;   // first line out of reach
            const std::string_view area = text.substr(0, last < starts.size() ? starts[last] : n);
            const size_t resume = searched[q] >= p.close.size() ? searched[q] - p.close.size() + 1 : 0;
            size_t j = area.find(p.close, std::max(i + p.open.size(), resume));
            while (j != std::string_view::npos) {
                size_t slashes = 0;
                while (j > slashes && text[j - slashes - 1] == '\\') ++slashes;
                const size_t after = j + p.close.size();
                const bool inWord = (single || p.open == "\u2018") && after < n && isWord(after);
                if (slashes % 2 == 0 && !inWord) break;
                j = area.find(p.close, j + 1);
            }
            if (j == std::string_view::npos) { searched[q] = area.size(); continue; }
            next = j + p.close.size();
            std::fill(styles.begin() + i, styles.begin() + next, TextStyle::Quote);
            lineStart = text[next - 1] == '\n';
            break;
        }
        i = next;
    }

    std::vector<size_t> quoted;
    for (size_t at : starts)
        if (at > 0 && at < n && styles[at] == TextStyle::Quote && styles[at - 1] == TextStyle::Quote) quoted.push_back(at);

    // 2. Arrows and comparisons: only exact tokens, so rulers such as ===== stay plain.
    static constexpr std::string_view kOps[] = {
        "->", "=>", "<-", "-->", "<--", "==>", "<==", "<->", "<=>", "==", "===", "!=", "!==", "<=", ">=", "~=", ":="};
    const auto table = [](std::string_view chars) {
        std::array<bool, 256> t{};
        for (unsigned char c : chars) t[c] = true;
        return t;
    };
    const auto isOp = table("-=<>!~:"), isBracket = table("([{<)]}>");
    const auto op = [&](size_t i) { return isOp[static_cast<unsigned char>(text[i])] && styles[i] == TextStyle::Default; };
    for (size_t i = 0; i < n; ) {
        if (!op(i)) { ++i; continue; }
        size_t j = i + 1;
        while (j < n && op(j)) ++j;
        if (std::find(std::begin(kOps), std::end(kOps), text.substr(i, j - i)) != std::end(kOps))
            std::fill(styles.begin() + i, styles.begin() + j, TextStyle::Operator);
        i = j;
    }

    // 3. Brackets: only matched pairs. The innermost pair decides the colour.
    constexpr std::string_view kOpen = "([{<", kClose = ")]}>";
    struct Match { size_t from, to; char style; };
    std::vector<Match> matches;
    std::vector<size_t> open[4];
    for (size_t i = 0; i < n; ++i) {
        if (!isBracket[static_cast<unsigned char>(text[i])] || styles[i] != TextStyle::Default) continue;
        size_t k = kOpen.find(text[i]);
        if (k != std::string_view::npos) {
            if (k == 3 && (i + 1 >= n || isSpace(i + 1))) continue;   // "a < b" is not a bracket
            open[k].push_back(i);
        } else if ((k = kClose.find(text[i])) != std::string_view::npos) {
            if (open[k].empty() || (k == 3 && (i == 0 || isSpace(i - 1)))) continue;
            if (lineOf(i) - lineOf(open[k].back()) <= size_t(kTextSpanLines))
                matches.push_back({open[k].back(), i, k == 0 ? TextStyle::Paren : TextStyle::Bracket});
            open[k].pop_back();
        }
    }
    std::sort(matches.begin(), matches.end(), [](const Match &a, const Match &b) { return a.from < b.from; });
    std::vector<Match> inside;
    size_t m = 0;
    for (size_t i = 0; i < n; ++i) {
        if (m < matches.size() && matches[m].from == i) inside.push_back(matches[m++]);
        while (!inside.empty() && inside.back().to < i) inside.pop_back();   // also copes with ( [ ) ] overlaps
        if (!inside.empty() && styles[i] == TextStyle::Default) styles[i] = inside.back().style;
    }

    // 4. Package log lines: the text between the verb and the next " (", on one line.
    //    Wins over quotes and brackets, so a stray quote higher up cannot hide it.
    struct Verb { std::string_view word; char style; };
    static constexpr Verb kVerbs[] = {{" installed ", TextStyle::Operator},
                                      {" upgraded ", TextStyle::Operator},
                                      {" removed ", TextStyle::Removed}};
    for (size_t l = 0; l < starts.size(); ++l) {
        const std::string_view line = text.substr(starts[l], (l + 1 < starts.size() ? starts[l + 1] : n) - starts[l]);
        for (const Verb &v : kVerbs) {
            const size_t at = line.find(v.word);
            if (at == std::string_view::npos) continue;
            const size_t from = at + v.word.size(), to = line.find(" (", from);
            if (to == std::string_view::npos || styles[starts[l] + from] == TextStyle::Comment) continue;
            std::fill(styles.begin() + starts[l] + from, styles.begin() + starts[l] + to, v.style);
        }
    }
    // 5. Timestamps: date, hour and minute, never seconds. Inside brackets or quotes only
    //    the digits change colour; outside, the dashes and colon do too.
    const auto isDigit = [&](size_t i) { return i < n && text[i] >= '0' && text[i] <= '9'; };
    const auto digits = [&](size_t i, size_t count) {
        for (size_t k = 0; k < count; ++k) if (!isDigit(i + k)) return false;
        return true;
    };
    const auto is = [&](size_t i, char c) { return i < n && text[i] == c; };
    const auto hhmm = [&](size_t i) { return digits(i, 2) && is(i + 2, ':') && digits(i + 3, 2); };
    const auto month = [&](size_t i) {
        static constexpr std::string_view kMonths = "JanFebMarAprMayJunJulAugSepOctNovDec";
        if (i + 3 > n) return false;
        const size_t at = kMonths.find(text.substr(i, 3));
        return at != std::string_view::npos && at % 3 == 0;
    };
    const auto stamp = [&](size_t from, size_t to) {
        for (size_t i = from; i < to; ++i) {
            if (styles[i] == TextStyle::Comment) return;
            if (isDigit(i) || styles[i] == TextStyle::Default) styles[i] = TextStyle::Host;
        }
    };
    for (size_t i = 0; i < n; ++i) {
        const bool startsWord = i == 0 || !isWord(i - 1);
        if (isDigit(i)) {
            const char sep = i + 4 < n ? text[i + 4] : 0;
            if (startsWord && digits(i, 4) && (sep == '-' || sep == '/' || sep == '.') && digits(i + 5, 2)
                    && is(i + 7, sep) && digits(i + 8, 2) && !isDigit(i + 10)) {          // 2027-01-02
                stamp(i, i + 10);
                if ((is(i + 10, ' ') || is(i + 10, 'T')) && hhmm(i + 11)) stamp(i + 11, i + 16);
            } else if (startsWord && digits(i, 2) && is(i + 2, '/') && month(i + 3)
                    && is(i + 6, '/') && digits(i + 7, 4)) {                             // 02/Jan/2027:10:39:11
                stamp(i, i + 11);
                if (is(i + 11, ':') && hhmm(i + 12)) stamp(i + 12, i + 17);
            } else if (startsWord && (i == 0 || (text[i - 1] != ':' && text[i - 1] != '.'))
                    && hhmm(i) && is(i + 5, ':') && digits(i + 6, 2)) {                  // 10:39:11
                stamp(i, i + 5);
            }
        } else if (startsWord && month(i) && is(i + 3, ' ')) {                           // Jan  2 10:39:11
            size_t d = i + 4;
            if (is(d, ' ')) ++d;
            const size_t e = d + (isDigit(d + 1) ? 2 : 1);
            if (isDigit(d) && is(e, ' ') && hhmm(e + 1)) {
                stamp(i, e);
                stamp(e + 1, e + 6);
            }
        }
    }

    // 6. Numbers and plain arithmetic standing alone between spaces, outside brackets and
    //    quotes: 1337, +1100, 13+2=15. Arrows and == keep their own colour. Any other
    //    character (13x+2) means the word is left alone.
    const auto isGap = [&](size_t i) { return i >= n || text[i] == ' ' || text[i] == '\t' || text[i] == '\r' || text[i] == '\n'; };
    constexpr std::string_view kMath = "+-*/=%^<>";
    for (size_t i = 0; i < n; ) {
        if (isGap(i)) { ++i; continue; }
        size_t e = i;
        bool digit = false, math = true;
        for (; !isGap(e); ++e) {
            if (styles[e] == TextStyle::Operator) continue;
            const bool decimal = (text[e] == '.' || text[e] == ',') && e > i && isDigit(e - 1) && isDigit(e + 1);
            if (styles[e] != TextStyle::Default || !(isDigit(e) || decimal || kMath.find(text[e]) != std::string_view::npos))
                math = false;
            else if (isDigit(e))
                digit = true;
        }
        if (math && digit)
            for (size_t k = i; k < e; ++k)
                if (styles[k] == TextStyle::Default) styles[k] = TextStyle::Paren;
        i = e;
    }

    // 7. Links: https:// as a comment, host and last part as 0.5, the path between as try.
    static constexpr std::pair<std::string_view, char> kSchemes[] = {
        {"https://", TextStyle::Comment}, {"http://", TextStyle::Removed}};   // plain http: a warning
    for (const auto &[kScheme, schemeStyle] : kSchemes)
    for (size_t at = text.find(kScheme); at != std::string_view::npos; at = text.find(kScheme, at + 1)) {
        if (styles[at] == TextStyle::Comment) continue;   // comment line
        const size_t host = at + kScheme.size();
        size_t end = std::min(text.find_first_of(" \t\r\n\"'`<>", host), n);
        int parens = 0;
        for (size_t i = host; i < end; ++i) {   // stop at a ")" that the link did not open
            if (text[i] == '(') ++parens;
            else if (text[i] == ')' && parens-- == 0) end = i;
        }
        while (end > host && std::string_view(".,;:!?]}").find(text[end - 1]) != std::string_view::npos) --end;
        const std::string_view link = text.substr(host, end - host);
        const auto paint = [&](size_t from, size_t to, char style) {
            std::fill(styles.begin() + from, styles.begin() + to, style);
        };
        paint(at, host, schemeStyle);
        paint(host, end, TextStyle::Operator);
        paint(host, std::min(text.find_first_of("/?#", host), end), TextStyle::Host);
        const size_t first = link.find('/'), last = link.rfind('/');
        if (first != std::string_view::npos) paint(host + first, host + last + 1, TextStyle::Paren);
    }
    return quoted;
}

constexpr int kTextChanged = 1;   // SCI_PRIVATELEXERCALL after every text change

class TextLexer final : public Scintilla::ILexer5 {
public:
    int SCI_METHOD Version() const override { return Scintilla::lvRelease5; }
    void SCI_METHOD Release() override { delete this; }
    const char *SCI_METHOD PropertyNames() override { return ""; }
    int SCI_METHOD PropertyType(const char *) override { return 0; }
    const char *SCI_METHOD DescribeProperty(const char *) override { return ""; }
    Sci_Position SCI_METHOD PropertySet(const char *, const char *) override { return -1; }
    const char *SCI_METHOD DescribeWordListSets() override { return ""; }
    Sci_Position SCI_METHOD WordListSet(int, const char *) override { return -1; }

    // Line state 1 = the line starts inside a quote, so a scan cannot begin there. The
    // last analysed window is kept, so styling a file in small steps does not rescan it.
    void SCI_METHOD Lex(Sci_PositionU startPos, Sci_Position length, int, Scintilla::IDocument *doc) override
    {
        const Sci_Position size = doc->Length();
        const Sci_Position end = std::min<Sci_Position>(startPos + length, size);
        const Sci_Position startLine = doc->LineFromPosition(startPos);
        const Sci_Position endLine = doc->LineFromPosition(end);
        Sci_Position from = doc->LineStart(startLine);
        if (m_stale || from < m_from || end > m_valid) {
            // After an edit, lines up to 2 * kTextSpanLines above it may change colour: a
            // bracket spans that far, and a quote that far again can swallow its closer.
            const Sci_Position paintLine = m_stale ? std::max<Sci_Position>(0, startLine - 2 * kTextSpanLines) : startLine;
            Sci_Position context = std::max<Sci_Position>(0, paintLine - kTextSpanLines);
            while (context > 0 && doc->GetLineState(context) != 0) --context;
            const Sci_Position validLine = endLine + 2 * kTextSpanLines;
            const auto startOf = [&](Sci_Position line) { return std::min<Sci_Position>(doc->LineStart(line), size); };
            m_base = doc->LineStart(context);
            const Sci_Position stop = startOf(validLine + 2 * kTextSpanLines + 1);
            std::string text(size_t(stop - m_base), '\0');
            doc->GetCharRange(text.data(), m_base, stop - m_base);
            m_styles.assign(text.size(), TextStyle::Default);
            const std::vector<size_t> quotedStarts = styleText(text, m_styles);
            m_from = doc->LineStart(paintLine);
            m_valid = startOf(validLine);
            for (Sci_Position line = paintLine; line <= validLine && startOf(line) < size; ++line) {
                const Sci_Position at = startOf(line) - m_base;
                const int quoted = std::binary_search(quotedStarts.begin(), quotedStarts.end(), size_t(at));
                if (doc->GetLineState(line) != quoted) doc->SetLineState(line, quoted);
            }
            if (m_stale) from = m_from;
            m_stale = false;
        }
        if (end <= from) return;
        doc->StartStyling(from);
        doc->SetStyles(end - from, m_styles.data() + (from - m_base));
    }
    void SCI_METHOD Fold(Sci_PositionU, Sci_Position, int, Scintilla::IDocument *) override {}
    void *SCI_METHOD PrivateCall(int operation, void *) override
    {
        if (operation == kTextChanged) m_stale = true;
        return nullptr;
    }
    int SCI_METHOD LineEndTypesSupported() override { return 0; }
    int SCI_METHOD AllocateSubStyles(int, int) override { return -1; }
    int SCI_METHOD SubStylesStart(int) override { return -1; }
    int SCI_METHOD SubStylesLength(int) override { return 0; }
    int SCI_METHOD StyleFromSubStyle(int subStyle) override { return subStyle; }
    int SCI_METHOD PrimaryStyleFromStyle(int style) override { return style; }
    void SCI_METHOD FreeSubStyles() override {}
    void SCI_METHOD SetIdentifiers(int, const char *) override {}
    int SCI_METHOD DistanceToSecondaryStyles() override { return 0; }
    const char *SCI_METHOD GetSubStyleBases() override { return ""; }
    int SCI_METHOD NamedStyles() override { return 0; }
    const char *SCI_METHOD NameOfStyle(int) override { return ""; }
    const char *SCI_METHOD TagsOfStyle(int) override { return ""; }
    const char *SCI_METHOD DescriptionOfStyle(int) override { return ""; }
    const char *SCI_METHOD GetName() override { return "gilamptext"; }
    int SCI_METHOD GetIdentifier() override { return 1; }   // SCLEX_NULL: plain text
    const char *SCI_METHOD PropertyGet(const char *) override { return ""; }

private:
    std::vector<char> m_styles;                      // window starting at m_base
    Sci_Position m_base = 0, m_from = 0, m_valid = 0;   // exact from m_from to m_valid
    bool m_stale = true;
};
