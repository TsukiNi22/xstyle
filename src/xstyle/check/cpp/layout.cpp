/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file layout.cpp

File Description:
##  C++: layout (braces, spacing, namespaces)
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/cpp/Cpp.hpp"
#include "xstyle/Tools.hpp"
#include <unordered_set>
#include <cctype>
#include <regex>

namespace xstyle::check::cxx { // namespace start

/* checks: layout */
_hot void braces_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex testMacro(R"(^[A-Z_][A-Z0-9_]*\s*\()");
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<std::string>& code = file.getCode();
    const std::vector<std::string>& comments = file.getComments();

    for (const xstyle::Brace& brace: file.getBraces()) {
        const std::size_t open = brace.openLine;
        const std::string before = code[open].substr(0, brace.openColumn);
        const std::string after = code[open].substr(brace.openColumn + 1);

        // Function: brace on its own line (multi-line bodies only, test macros excepted)
        if (brace.kind == xstyle::Scope::Function && brace.closeLine != open && !xstyle::is_blank(before) && xstyle::is_blank(after)
            && !std::regex_search(brace.header, testMacro)) {
            const std::string signature = rstrip_(lines[open].substr(0, brace.openColumn));
            const std::string indent = xstyle::indentation(lines[brace.headerLine == NO_INDEX ? open : brace.headerLine]);
            issues.add(file, open, brace.openColumn, "CPP-BRACE-FUNCTION", "Function brace on the signature line", "",
                xstyle::check::replace_lines(open, 1, {signature, indent + "{" + lines[open].substr(brace.openColumn + 1)}));
        }

        // Class / namespace / control / lambda: brace on the same line
        const bool sameLineKind = brace.kind == xstyle::Scope::Class || brace.kind == xstyle::Scope::Struct || brace.kind == xstyle::Scope::Enum
            || brace.kind == xstyle::Scope::Namespace || brace.kind == xstyle::Scope::Extern || brace.kind == xstyle::Scope::Control || brace.kind == xstyle::Scope::Lambda;
        if (sameLineKind && xstyle::is_blank(before) && !brace.header.empty()) {
            const std::size_t previous = previous_code_(file, open);
            if (previous == NO_INDEX) continue;
            if (!xstyle::is_blank(comments[previous])) {
                issues.add(file, open, brace.openColumn, "CPP-BRACE-OWN-LINE", "Opening brace alone on its line", "move the { at the end of the previous line");
                continue;
            }
            issues.add(file, open, brace.openColumn, "CPP-BRACE-OWN-LINE", "Opening brace alone on its line", "",
                xstyle::check::replace_lines(previous, open - previous + 1, {rstrip_(lines[previous]) + " {" + rstrip_(lines[open].substr(brace.openColumn + 1))}));
        }
    }

    // } newline else / catch
    static const std::regex elseStart(R"(^\s*(else|catch)\b)");
    for (std::size_t i = 1; i < code.size(); ++i) {
        std::smatch match;
        if ((code[i].find("else") == std::string::npos && code[i].find("catch") == std::string::npos) || !std::regex_search(code[i], match, elseStart)) continue;
        const std::size_t previous = previous_code_(file, i);
        if (previous == NO_INDEX || xstyle::trim(code[previous]) != "}" || !xstyle::is_blank(comments[previous])) continue;
        issues.add(file, i, static_cast<std::size_t>(match.position(1)), "CPP-ELSE-LINE", match[1].str() + " not on the closing brace line", "",
            xstyle::check::replace_lines(previous, i - previous + 1, {rstrip_(lines[previous]) + " " + xstyle::trim(lines[i])}));
    }
}

_hot void spacing_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex keyword(R"(\b(if|for|while|switch|catch)\()");
    static const std::regex keywordParen(R"(\b(if|for|while|switch|catch)\s*\()");
    static const std::regex forHead(R"(\bfor\s*\()");
    static const std::regex inheritance(R"(\b(?:class|struct|enum\s+class|enum\s+struct|enum)\s+(?:_\w+(?:\([^)]*\))?\s+)*\w+(?:\s+final)?(\s+):(?!:))");
    static const std::unordered_set<std::string> types = {"int", "char", "bool", "void", "float", "double", "long", "short", "unsigned", "signed", "auto", "size_t",
        "wchar_t", "char8_t", "char16_t", "char32_t", "const", "ssize_t"};
    static const std::unordered_set<std::string> qualifiers = {"const", "static", "inline", "constexpr", "volatile", "mutable", "extern", "unsigned", "signed",
        "typename", "struct", "class", "virtual", "explicit", "long", "short", "friend", "register", "thread_local"};
    static const std::unordered_set<std::string> keywords = {"return", "case", "throw", "delete", "else", "co_return", "co_yield", "sizeof", "new", "and", "or", "not",
        "operator", "goto", "typeid", "decltype"};
    const bool cpp = file.getLanguage() == xstyle::Language::Cpp;
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<std::string>& code = file.getCode();
    const std::vector<xstyle::LineInfo>& info = file.getInfo();

    for (std::size_t i = 0; i < code.size(); ++i) {
        if (info[i].preprocessor) continue;
        const std::string& line = code[i];
        std::smatch match;

        const bool parenthesis = line.find('(') != std::string::npos;

        // if( -> if (
        if (parenthesis && std::regex_search(line, match, keyword)) {
            std::string fixed = lines[i];
            std::vector<std::size_t> positions;
            for (std::sregex_iterator it(line.begin(), line.end(), keyword); it != std::sregex_iterator(); ++it)
                positions.push_back(static_cast<std::size_t>(it->position(1) + it->length(1)));
            for (std::size_t p = positions.size(); p > 0; --p)
                fixed.insert(positions[p - 1], " ");
            issues.add(file, i, static_cast<std::size_t>(match.position(0)), "CPP-KEYWORD-SPACE", "No space after " + match[1].str(), "",
                xstyle::check::replace_line(i, fixed));
        }

        // if ( x ) -> if (x)
        for (std::sregex_iterator it(line.begin(), parenthesis ? line.end() : line.begin(), keywordParen); it != std::sregex_iterator(); ++it) {
            const std::size_t open = static_cast<std::size_t>(it->position(0) + it->length(0) - 1);
            const std::size_t close = matching_(line, open);
            if (close == std::string::npos || close == open + 1) continue;
            const bool spaceOpen = line[open + 1] == ' ';
            const bool spaceClose = line[close - 1] == ' ' && line[close - 2] != ';';
            if ((!spaceOpen && !spaceClose) || xstyle::is_blank(line.substr(open + 1, close - open - 1))) continue;
            std::string inner = lines[i].substr(open + 1, close - open - 1);
            inner = xstyle::trim(inner);
            issues.add(file, i, open, "CPP-PAREN-SPACE", "Space inside the parentheses of " + (*it)[1].str(), "",
                xstyle::check::replace_line(i, lines[i].substr(0, open + 1) + inner + lines[i].substr(close)));
            break;
        }
        // for (T x : list) -> for (T x: list)
        if (cpp && line.find("for") != std::string::npos && std::regex_search(line, match, forHead)) {
            const std::size_t open = static_cast<std::size_t>(match.position(0) + match.length(0) - 1);
            const std::size_t close = matching_(line, open);
            int depth = 0;
            for (std::size_t j = open + 1; j < close && close != std::string::npos; ++j) {
                if (line[j] == '(' || line[j] == '[' || line[j] == '{' || line[j] == '<') ++depth;
                if (line[j] == ')' || line[j] == ']' || line[j] == '}' || line[j] == '>') --depth;
                if (line[j] == ';') break;
                if (depth != 0 || line[j] != ':' || line[j + 1] == ':' || line[j - 1] == ':' || line[j - 1] != ' ') continue;
                std::size_t start = j;
                while (start > open + 1 && line[start - 1] == ' ') --start;
                issues.add(file, i, start, "CPP-COLON-SPACE", "Space before the ':' of the range-for", "",
                    xstyle::check::replace_line(i, lines[i].substr(0, start) + lines[i].substr(j)));
                break;
            }
        }

        // class A : public B -> class A: public B
        if (cpp && line.find(':') != std::string::npos && std::regex_search(line, match, inheritance)) {
            const std::size_t start = static_cast<std::size_t>(match.position(1));
            issues.add(file, i, start, "CPP-COLON-SPACE", "Space before the ':' of the base", "",
                xstyle::check::replace_line(i, lines[i].substr(0, start) + lines[i].substr(start + static_cast<std::size_t>(match.length(1)))));
        }

        // Type &name -> Type& name (declarations only): every & / * after a space and glued to an identifier
        struct Glued {
            std::size_t spaces; // first space before the symbol
            std::size_t symbol;
            std::size_t length; // length of the symbol (& / && / * / **)
        };
        std::vector<Glued> found;
        for (std::size_t j = line.find_first_of("&*"); j != std::string::npos; j = line.find_first_of("&*", j + 1)) {
            std::size_t length = 1;
            while (j + length < line.size() && line[j + length] == line[j] && length < 2) ++length;
            const std::size_t next = j + length;
            if (j == 0 || !xstyle::is_space(line[j - 1]) || next >= line.size() || !(std::isalpha(static_cast<unsigned char>(line[next])) || line[next] == '_')) {
                j = next - 1;
                continue;
            }
            std::size_t typeEnd = j;
            while (typeEnd > 0 && xstyle::is_space(line[typeEnd - 1])) --typeEnd;
            if (typeEnd == 0) continue;
            std::size_t typeStart = typeEnd;
            std::string last;
            if (line[typeEnd - 1] == '>') {
                // Template type: back to the matching '<' then its name
                int depth = 0;
                bool opened = false;
                while (typeStart > 0 && !opened) {
                    --typeStart;
                    if (line[typeStart] == '>') ++depth;
                    if (line[typeStart] == '<' && --depth == 0) opened = true;
                }
                if (!opened) continue;
                while (typeStart > 0 && (xstyle::is_word(line[typeStart - 1]) || line[typeStart - 1] == ':')) --typeStart;
                last = ">";
            } else {
                while (typeStart > 0 && (xstyle::is_word(line[typeStart - 1]) || line[typeStart - 1] == ':')) --typeStart;
                const std::string type = line.substr(typeStart, typeEnd - typeStart);
                last = type.substr(type.rfind(':') == std::string::npos ? 0 : type.rfind(':') + 1);
                if (last.empty() || keywords.contains(last)) continue;
                const bool typeLike = types.contains(last) || type.find("::") != std::string::npos || std::isupper(static_cast<unsigned char>(last[0])) || last.ends_with("_t");
                if (!typeLike) continue;
            }
            // What is before the type: start of a declaration only
            std::size_t k = typeStart;
            while (k > 0 && xstyle::is_space(line[k - 1])) --k;
            const char previous = k == 0 ? '\0' : line[k - 1];
            const std::string word = previous_word_(line, k);
            const bool declarationStart = previous == '\0' || previous == '(' || previous == ',' || previous == '{' || previous == ';' || previous == '}'
                || previous == '<' || (xstyle::is_word(previous) && (qualifiers.contains(word) || word.starts_with("_")));
            if (!declarationStart) continue;
            found.push_back({typeEnd, j, length});
            j = next - 1;
        }
        std::string fixed = lines[i];
        for (std::size_t f = found.size(); f > 0; --f)
            fixed.replace(found[f - 1].spaces, found[f - 1].symbol + found[f - 1].length - found[f - 1].spaces, line.substr(found[f - 1].symbol, found[f - 1].length) + " ");
        if (!found.empty())
            issues.add(file, i, found[0].symbol, "CPP-PTR-REF", "& / * glued to the name instead of the type", "", xstyle::check::replace_line(i, fixed));
    }
}

_hot void namespaces_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<std::string>& code = file.getCode();
    const std::vector<std::string>& comments = file.getComments();
    const std::vector<xstyle::Brace>& braces = file.getBraces();

    // The migration blocks (end of the header) have their own layout
    std::size_t migration = lines.size();
    for (std::size_t i = 0; i < lines.size() && migration == lines.size(); ++i)
        if (comments[i].find("MIGRATION") != std::string::npos) migration = i;

    for (std::size_t b = 0; b < braces.size(); ++b) {
        const xstyle::Brace& brace = braces[b];
        if (brace.kind != xstyle::Scope::Namespace || brace.name.empty()) continue;

        // namespace a { namespace b {
        if (brace.parent != NO_INDEX && braces[brace.parent].kind == xstyle::Scope::Namespace && brace.headerLine <= braces[brace.parent].openLine + 1) {
            issues.add(file, brace.openLine, 0, "CPP-NAMESPACE-NESTED", "Nested namespace blocks", "namespace " + braces[brace.parent].name + "::" + brace.name + " {");
            continue;
        }
        if (brace.parent != NO_INDEX || brace.openLine >= migration) continue;

        // // namespace start & // namespace end (a bare "// namespace" is completed, another comment is replaced only with --force)
        for (const bool opening: {true, false}) {
            const std::size_t line = opening ? brace.openLine : brace.closeLine;
            const std::string expected = opening ? "namespace start" : "namespace end";
            if (line == NO_INDEX || comments[line].find(expected) != std::string::npos) continue;
            const std::string message = std::string("Namespace without // ") + expected;
            const std::size_t column = opening ? brace.openColumn : brace.closeColumn;
            const std::string rest = xstyle::trim(code[line].substr(column + 1));
            if (!rest.empty() && rest != ";") {
                issues.add(file, line, column, "CPP-NAMESPACE-COMMENT", message, opening ? "namespace " + brace.name + " { // namespace start" : "} // namespace end");
                continue;
            }
            const std::size_t comment = comments[line].find("//");
            const std::string current = comment == std::string::npos ? "" : xstyle::trim(comments[line].substr(comment + 2));
            const std::string base = comment == std::string::npos ? rstrip_(lines[line]) : rstrip_(lines[line].substr(0, comment));
            xstyle::Fix fix = xstyle::check::replace_line(line, base + " // " + expected);
            fix.unsafe = !xstyle::is_blank(comments[line]) && current != "namespace"; // the comment written there is lost
            issues.add(file, line, column, "CPP-NAMESPACE-COMMENT", message, "", fix);
        }

        // Content not indented (relative to the namespace line, + 4 per #if level opened inside)
        const std::size_t close = brace.closeLine == NO_INDEX ? lines.size() : brace.closeLine;
        const std::size_t base = xstyle::indentation(lines[brace.openLine]).size();
        std::size_t conditional = 0;
        std::size_t previous = brace.openLine;
        for (std::size_t i = brace.openLine + 1; i < close; ++i) {
            const xstyle::LineInfo& info = file.getInfo()[i];
            const std::string directive = xstyle::trim(code[i]);
            if (info.preprocessor && (directive.starts_with("#if"))) ++conditional;
            if (info.preprocessor && directive.starts_with("#endif") && conditional > 0) --conditional;
            if (info.preprocessor || xstyle::is_blank(code[i])) continue;
            const std::string last = xstyle::trim(code[previous]);
            previous = i;
            const bool continued = !last.empty() && std::string("=,<([{+-*/&|?:\\").find(last.back()) != std::string::npos && info.brace == b;
            const std::size_t indent = xstyle::indentation(lines[i]).size();
            if (info.brace != b || info.parenDepth > 0 || continued || indent == base || indent == base + conditional * 4) continue;
            issues.add(file, i, 0, "CPP-NAMESPACE-INDENT", "Namespace content indented", "the content of a namespace starts at column 0");
            break;
        }
    }
}

} // namespace end
