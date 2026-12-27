/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file classes.cpp

File Description:
##  C++: classes (access order, bodies, one-liners) and Doxygen comments
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/cpp/Cpp.hpp"
#include "xstyle/Tools.hpp"
#include <functional>
#include <algorithm>
#include <cctype>
#include <regex>

namespace xstyle::check::cxx { // namespace start

// Out of line definition of a member: the '::' is in the name before the parameters, not in a type of the signature
_hot _nodiscard static bool member_definition_(const std::string& header)
{
    if (header.find("::operator") != std::string::npos) return true;
    std::size_t angle = 0;
    std::size_t at = 0;

    for (; at < header.size(); ++at) { // the '(' of the parameters: the first one outside of a template
        if (header[at] == '<') ++angle;
        else if (header[at] == '>' && angle > 0) --angle;
        else if (header[at] == '(' && angle == 0) break;
    }
    while (at > 0 && (header[at - 1] == ' ' || header[at - 1] == '\n')) --at;
    const std::size_t space = header.find_last_of(" \t\n", at == 0 ? 0 : at - 1);
    const std::size_t from = space == std::string::npos ? 0 : space + 1;

    return header.substr(from, at - from).find("::") != std::string::npos;
}

_hot _nodiscard static bool in_class_(const std::vector<xstyle::Brace>& braces, const xstyle::Brace& brace) // directly in a class / struct
{
    return brace.parent != NO_INDEX && (braces[brace.parent].kind == xstyle::Scope::Class || braces[brace.parent].kind == xstyle::Scope::Struct);
}

// public before private / protected
_hot static void access_order_(const xstyle::SourceFile& file, const std::size_t b, xstyle::check::Issues& issues)
{
    static const std::regex access(R"(^\s*(public|private|protected)\s*:)");
    const xstyle::Brace& brace = file.getBraces()[b];
    std::size_t publicLine = NO_INDEX;

    for (std::size_t i = brace.openLine + 1; i < brace.closeLine; ++i) {
        std::smatch match;
        if (file.getInfo()[i].brace != b || !std::regex_search(file.getCode()[i], match, access)) continue;
        if (match[1].str() == "public" && publicLine == NO_INDEX) {
            publicLine = i;
        } else if (match[1].str() != "public" && publicLine != NO_INDEX) {
            issues.add(file, publicLine, 0, "CPP-ACCESS-ORDER", "public before " + match[1].str() + " in " + brace.name,
                "private / protected first, then public");
            break;
        }
    }
}

// An empty constructor / destructor / operator of a class on several lines -> one line: sig: init { /* Nothing */ }; // comment
_hot static void empty_body_(const xstyle::SourceFile& file, const xstyle::Brace& brace, xstyle::check::Issues& issues)
{
    static const std::regex special(R"((~?\w+\s*\(|operator\s*\S+\s*\())");
    const std::vector<std::string>& lines = file.getLines();
    std::string comment;    // its body: a comment (/* Nothing */), or nothing; an operator: then its return (return *this;)
    std::string back;
    bool empty = true;

    for (std::size_t i = brace.openLine + 1; i < brace.closeLine && empty; ++i) {
        const std::string t = xstyle::trim(lines[i]);
        if (t.empty()) continue;
        if (t.starts_with("/*") && t.ends_with("*/") && comment.empty() && back.empty()) comment = t;
        else if (t.starts_with("return ") && t.ends_with(";") && t.find(';') == t.size() - 1 && back.empty()) back = t;
        else empty = false;
    }
    const std::string open = xstyle::trim(lines[brace.openLine]);
    const std::string close = xstyle::trim(lines[brace.closeLine]);
    if (!empty || open != "{" || (close != "}" && close != "};") || brace.openLine == 0) return;

    // its signature (with its trailing comment) and its initializer lines (: a{x}, b{y}) above the {
    std::size_t first = brace.openLine - 1;
    std::vector<std::string> inits;
    while (first > 0 && (xstyle::trim(lines[first]).starts_with(":") || xstyle::trim(lines[first]).starts_with(","))) {
        inits.insert(inits.begin(), xstyle::trim(lines[first]));
        --first;
    }
    const std::string signature = lines[first];
    const std::size_t mark = signature.find("//");
    const std::string head = mark == std::string::npos ? signature : signature.substr(0, mark);
    if (!std::regex_search(head, special) || head.find(';') != std::string::npos || head.find('{') != std::string::npos) return;
    std::string joined = head;
    while (!joined.empty() && std::isspace(static_cast<unsigned char>(joined.back()))) joined.pop_back();
    for (const std::string& init: inits) // the : glued to the ) (sig): init), the next ones after their comma
        joined += init.starts_with(",") ? init : init.starts_with(":") && joined.ends_with(")") ? init : " " + init;
    joined += back.empty() ? " { " + (comment.empty() ? std::string("/* Nothing */") : comment) + " };" : " {" + back + "};";
    if (mark != std::string::npos) joined += " " + xstyle::trim(signature.substr(mark));
    issues.add(file, brace.openLine, 0, "CPP-EMPTY-BODY", "Empty constructor / destructor / operator on several lines",
        "one line: its signature, its initializers, { /* Nothing */ }; then its comment",
        xstyle::check::replace_lines(first, brace.closeLine - first + 1, {joined}));
}

// A constructor and its init list on one line in a class: its : glued to the ) -> Name(int a): _a{a} {...};
_hot static void init_colon_(const xstyle::SourceFile& file, const xstyle::Brace& brace, xstyle::check::Issues& issues)
{
    static const std::regex spaced(R"(\)\s+:\s*(?=[A-Za-z_:]))");
    const std::string& line = file.getLines()[brace.openLine];
    const std::string head = file.getCode()[brace.openLine].substr(0, brace.openColumn);
    std::smatch match;

    if (head.find('?') != std::string::npos || !std::regex_search(head, match, spaced)) return;
    const std::size_t at = xstyle::start_of(match);
    issues.add(file, brace.openLine, at, "CPP-INIT-COLON", "Init list colon not glued to the )", "Name(...): _a{a}",
        xstyle::check::replace_line(brace.openLine, line.substr(0, at) + "): " + line.substr(at + xstyle::length_of(match))));
}

// One-liner: {statement}; (C: {statement}, a ; after a function is not ISO C)
_hot static void one_liner_(const xstyle::SourceFile& file, const xstyle::Brace& brace, xstyle::check::Issues& issues)
{
    const std::vector<std::string>& code = file.getCode();
    const xstyle::Scope parent = brace.parent == NO_INDEX ? xstyle::Scope::Global : file.getBraces()[brace.parent].kind;

    if (parent != xstyle::Scope::Class && parent != xstyle::Scope::Struct && !file.isHeader()) return;
    const std::string& line = file.getLines()[brace.openLine];
    if (xstyle::is_blank(code[brace.openLine].substr(0, brace.openColumn))) return; // {body} under the signature: free layout
    const std::string body = line.substr(brace.openColumn + 1, brace.closeColumn - brace.openColumn - 1);
    if (xstyle::is_blank(body) || code[brace.openLine].substr(brace.openColumn + 1, brace.closeColumn - brace.openColumn - 1).find('{') != std::string::npos) return;
    const bool semicolon = brace.closeColumn + 1 < line.size() && line[brace.closeColumn + 1] == ';';
    // a comment only (an empty body): { /* Nothing */ }; else {statement};
    const bool note = xstyle::trim(body).starts_with("/*") && xstyle::trim(body).ends_with("*/");
    const std::string expected = note ? " " + xstyle::trim(body) + " " : xstyle::trim(body);
    const bool ended = file.getLanguage() == xstyle::Language::Cpp;
    if (body == expected && semicolon == ended) return;
    issues.add(file, brace.openLine, brace.openColumn, "CPP-ONE-LINER", (note ? "Empty body not written { /* Nothing */ }" : "One-liner not written {statement}") + std::string(ended ? ";" : ""), "",
        xstyle::check::replace_line(brace.openLine, line.substr(0, brace.openColumn + 1) + expected + (ended ? "};" : "}") + line.substr(brace.closeColumn + (semicolon ? 2 : 1))));
}

// Single statement function in a .cpp -> inline in the header
_hot static void single_statement_(const xstyle::SourceFile& file, const xstyle::Brace& brace, xstyle::check::Issues& issues)
{
    static const std::regex ctor(R"((\w+)::~?(\w+)\s*\()");
    const std::vector<std::string>& code = file.getCode();

    if (brace.parent != NO_INDEX && file.getBraces()[brace.parent].kind != xstyle::Scope::Namespace) return;
    if (brace.isStatic || brace.header.starts_with("template") || brace.header.find("main(") != std::string::npos) return;
    std::smatch match;
    if (std::regex_search(brace.header, match, ctor) && match[1].str() == match[2].str()) return;
    if (!member_definition_(brace.header)) return; // free function local to the .cpp
    std::vector<std::size_t> body;
    for (std::size_t i = brace.openLine + 1; i < brace.closeLine; ++i)
        if (!xstyle::is_blank(code[i])) body.push_back(i);
    if (body.size() != 1) return;
    const std::string statement = xstyle::trim(code[body[0]]);
    if (std::count(statement.begin(), statement.end(), ';') != 1 || !statement.ends_with(";") || statement.find_first_of("{}") != std::string::npos) return;
    issues.add(file, brace.firstLine(), 0, "CPP-SINGLE-STATEMENT",
        "Single statement body defined in the .cpp", "define it as a one-liner in the Function block of the header: _attr inline T f(...) {" + xstyle::trim(file.getLines()[body[0]]) + "};");
}

_hot void classes_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    const std::vector<xstyle::Brace>& braces = file.getBraces();
    const bool source = !file.isHeader();

    for (std::size_t b = 0; b < braces.size(); ++b) {
        const xstyle::Brace& brace = braces[b];
        if (brace.kind == xstyle::Scope::Class && brace.closeLine != NO_INDEX) access_order_(file, b, issues);
        if (brace.kind != xstyle::Scope::Function) continue;

        const bool member = in_class_(braces, brace);
        const bool multiLine = brace.closeLine != NO_INDEX && brace.closeLine > brace.openLine;
        if (member && multiLine) empty_body_(file, brace, issues);
        if (member) init_colon_(file, brace, issues);
        if (brace.closeLine == brace.openLine) one_liner_(file, brace, issues);
        if (source && multiLine) single_statement_(file, brace, issues);
    }
}

_hot void doxygen_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex tags(R"([@\\](brief|param|return|returns|tparam|retval|throws|details)\b)");
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<std::string>& comments = file.getComments();

    for (std::size_t i = 0; i < lines.size(); ++i) {
        std::smatch match;
        if (xstyle::is_blank(comments[i])) continue;
        const std::string comment = xstyle::trim(comments[i]);
        const bool doxygenStart = comment.starts_with("///") || comment.starts_with("//!") || comment.starts_with("/*!")
            || (comment.starts_with("/**") && !comment.starts_with("/***") && !comment.starts_with("/**/"));
        if (doxygenStart || std::regex_search(comments[i], match, tags))
            issues.add(file, i, comments[i].find_first_not_of(' '), "CPP-DOXYGEN", "Doxygen comment", "short plain comment (// What it does), trailing comment on the declaration");
    }
}

// The one-liner functions of a group (consecutive lines, one indent, outside a function): their { right after the longest signature
// + one space; lengths far apart: levels of 2+ lines (a lone one joins the closest level), each on its own column
_hot void oneliners_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex control(R"(\s*(if|for|while|switch|catch|else|do|return)\b.*)");
    static const std::regex tail(R"(.*\)[\w\s&*:<>,-]*)"); // after its last ): qualifiers only (const, override, noexcept, -> type)
    constexpr std::size_t LEVEL_GAP = 12;                  // columns between two lengths starting a new level
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<std::string>& code = file.getCode();
    const std::vector<xstyle::LineInfo>& info = file.getInfo();
    // its signature's width and the column of its { (NO_INDEX: not a one-liner)
    const std::function<std::pair<std::size_t, std::size_t>(const std::size_t)> oneliner = [&](const std::size_t i) {
        const std::pair<std::size_t, std::size_t> none = {NO_INDEX, NO_INDEX};
        const std::string& c = code[i];
        const std::size_t open = c.find('{');
        if (info[i].preprocessor || info[i].inComment || info[i].inFunction || open == std::string::npos || std::regex_match(c, control)) return none;
        std::size_t width = open;
        while (width > 0 && c[width - 1] == ' ')
            --width;
        const std::string head = c.substr(0, width);
        if (width == open || head.find('(') == std::string::npos || head.find(';') != std::string::npos || !std::regex_match(head, tail)) return none;
        std::size_t depth = 0;
        std::size_t close = open;
        for (; close < c.size(); ++close) {
            if (c[close] == '{') ++depth;
            else if (c[close] == '}' && --depth == 0) break;
        }
        if (close >= c.size() || (xstyle::trim(c.substr(close + 1)) != ";" && !xstyle::trim(c.substr(close + 1)).empty())) return none;
        return std::pair<std::size_t, std::size_t>{width, open};
    };

    for (std::size_t i = 0; i < lines.size();) {
        if (oneliner(i).first == NO_INDEX) {
            ++i;
            continue;
        }
        const std::size_t indent = lines[i].find_first_not_of(' ');
        std::size_t end = i;
        std::vector<std::pair<std::size_t, std::size_t>> group; // {width, open} of each line
        for (; end < lines.size() && oneliner(end).first != NO_INDEX && lines[end].find_first_not_of(' ') == indent; ++end)
            group.push_back(oneliner(end));
        if (group.size() < 2) {
            i = end;
            continue;
        }
        // its levels: the widths sorted, a new one past a gap; a level of one line joins the closest
        std::vector<std::size_t> sorted;
        for (const auto &[width, open]: group)
            sorted.push_back(width);
        std::sort(sorted.begin(), sorted.end());
        std::vector<std::vector<std::size_t>> levels = {{sorted.front()}};
        for (std::size_t k = 1; k < sorted.size(); ++k) {
            if (sorted[k] - sorted[k - 1] > LEVEL_GAP) levels.emplace_back();
            levels.back().push_back(sorted[k]);
        }
        for (bool merged = true; merged && levels.size() > 1;) {
            merged = false;
            for (std::size_t k = 0; k < levels.size() && !merged; ++k) {
                if (levels[k].size() > 1) continue;
                const std::size_t into = k == 0 ? 1 : k + 1 == levels.size() ? k - 1
                    : levels[k].front() - levels[k - 1].back() <= levels[k + 1].front() - levels[k].front() ? k - 1 : k + 1;
                levels[into].push_back(levels[k].front());
                std::sort(levels[into].begin(), levels[into].end());
                levels.erase(levels.begin() + static_cast<std::ptrdiff_t>(k));
                merged = true;
            }
        }
        const std::function<std::size_t(const std::size_t)> column = [&levels](const std::size_t width) {
            for (const std::vector<std::size_t>& level: levels)
                if (width >= level.front() && width <= level.back()) return level.back() + 1;
            return width + 1;
        };
        bool aligned = true;
        for (const auto &[width, open]: group)
            aligned = aligned && open == column(width);
        if (!aligned) {
            std::vector<std::string> fixed;
            for (std::size_t k = 0; k < group.size(); ++k)
                fixed.push_back(lines[i + k].substr(0, group[k].first) + std::string(column(group[k].first) - group[k].first, ' ') + lines[i + k].substr(group[k].second));
            issues.add(file, i, 0, "CPP-ONELINER-ALIGN", "One-liners of a group not aligned tight",
                "their { right after the longest signature + 1 (one column per level of lengths)", xstyle::check::replace_lines(i, end - i, fixed));
        }
        i = end;
    }
}

} // namespace end
