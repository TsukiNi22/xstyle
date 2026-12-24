/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file preprocessor.cpp

File Description:
##  C++: file header, include guard, preprocessor indentation and include order
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/cpp/Cpp.hpp"
#include "xstyle/Tools.hpp"
#include <unordered_set>
#include <algorithm>
#include <cctype>
#include <regex>

namespace xstyle::check::cxx { // namespace start

/* checks: file structure */
_hot void header_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex fileTag(R"(@file\s+(\S+))");
    const std::vector<std::string>& lines = file.getLines();
    const std::string name = file.getPath().filename().string();

    std::size_t first = 0;
    while (first < lines.size() && xstyle::is_blank(lines[first])) ++first;
    if (first >= lines.size()) return;
    bool hasFile = false;
    for (std::size_t i = first; i < std::min(lines.size(), first + 40); ++i) {
        std::smatch match;
        if (!std::regex_search(lines[i], match, fileTag)) continue;
        hasFile = true;
        if (match[1].str() != name)
            issues.add(file, i, xstyle::start_of(match, 1), "CPP-HEADER-FILE", "@file " + match[1].str() + " in " + name, "",
                xstyle::check::replace_line(i, lines[i].substr(0, xstyle::start_of(match, 1)) + name + lines[i].substr(xstyle::end_of(match, 1))));
        break;
    }
    if (xstyle::trim(lines[first]).starts_with("/*") && hasFile) return;

    // Fixed by the Core: --fix asks the banner / description (or --header)
    xstyle::Issue& issue = issues.add(file, first, 0, "CPP-HEADER", "No file header",
        "--fix asks the banner (none / default / text) and the description, or --header none|default|<text> [--header-desc \"...\"]");
    issue.mode = xstyle::FixMode::Ask;
}

_hot void guard_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex ifndef(R"(^\s*#\s*ifndef\s+(\w+))");
    static const std::regex define(R"(^\s*#\s*define\s+(\w+))");
    static const std::regex endif(R"(^\s*#\s*endif\b)");
    static const std::regex pragma(R"(^\s*#\s*pragma\s+once\b)");
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<xstyle::LineInfo>& info = file.getInfo();
    const std::string expected = guard_name_(file);

    std::vector<std::size_t> directives;
    for (std::size_t i = 0; i < lines.size(); ++i)
        if (info[i].preprocessor && xstyle::trim(file.getCode()[i]).starts_with("#")) directives.push_back(i);

    // Content wrapped by a new guard: after the file header
    std::size_t start = 0;
    while (start < lines.size() && xstyle::is_blank(file.getCode()[start]) && !info[start].preprocessor) ++start;
    std::smatch match;
    if (!directives.empty() && std::regex_search(lines[directives[0]], pragma)) {
        std::vector<std::string> fixed = {"#ifndef " + expected, "    #define " + expected};
        fixed.insert(fixed.end(), lines.begin() + static_cast<std::ptrdiff_t>(directives[0] + 1), lines.end());
        while (!fixed.empty() && xstyle::is_blank(fixed.back())) fixed.pop_back();
        fixed.push_back("#endif /* " + expected + " */");
        issues.add(file, directives[0], 0, "CPP-PRAGMA-ONCE", "#pragma once", "#ifndef " + expected + " / #define " + expected + " ... #endif /* " + expected + " */",
            xstyle::check::replace_lines(directives[0], lines.size() - directives[0], fixed));
        return;
    }
    const bool guarded = directives.size() >= 2 && std::regex_search(lines[directives[0]], match, ifndef);
    std::smatch defined;
    if (!guarded || !std::regex_search(lines[directives[1]], defined, define) || defined[1].str() != match[1].str()) {
        std::vector<std::string> fixed = {"#ifndef " + expected, "    #define " + expected, ""};
        fixed.insert(fixed.end(), lines.begin() + static_cast<std::ptrdiff_t>(start), lines.end());
        while (!fixed.empty() && xstyle::is_blank(fixed.back())) fixed.pop_back();
        fixed.push_back("");
        fixed.push_back("#endif /* " + expected + " */");
        issues.add(file, start < lines.size() ? start : NO_INDEX, 0, "CPP-GUARD-MISSING", "Header without include guard", "",
            xstyle::check::replace_lines(start, lines.size() - start, fixed));
        return;
    }

    // Name of the guard & comment of the #endif
    const std::string current = match[1].str();
    const std::size_t last = directives.back();
    const bool closes = std::regex_search(lines[last], endif);
    std::string separated; // fixed_string.hpp -> FIXED_STRING_H is accepted too
    for (const char c: file.getPath().stem().string())
        separated += std::isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : '_';
    separated += "_H";
    if (current != expected && current != separated && !current.ends_with("_" + expected) && !current.ends_with("_" + separated)) {
        const std::regex word("\\b" + current + "\\b");
        std::vector<std::string> fixed(lines.begin() + static_cast<std::ptrdiff_t>(directives[0]), lines.end());
        for (const std::size_t line: {directives[0], directives[1], last}) // only the guard lines, never the code
            if (line != last || closes) fixed[line - directives[0]] = std::regex_replace(fixed[line - directives[0]], word, expected);
        issues.add(file, directives[0], xstyle::start_of(match, 1), "CPP-GUARD-NAME", "Guard " + current + " instead of " + expected, "rename " + current + " -> " + expected,
            xstyle::check::replace_lines(directives[0], lines.size() - directives[0], fixed));
    }
    if (closes && file.getComments()[last].find(current) == std::string::npos && file.getComments()[last].find(expected) == std::string::npos) {
        issues.add(file, last, 0, "CPP-ENDIF-COMMENT", "Guard #endif without its comment", "",
            xstyle::check::replace_line(last, "#endif /* " + current + " */"));
    }
}

// Conditional block of the preprocessor (#if ... #endif)
struct Conditional {
    std::vector<std::size_t> directives; // #if, #elif, #else, #endif lines
    std::size_t parent = NO_INDEX;
    bool guard = false; // include guard of a header: not a level for the code
    bool code = false; // holds code lines (not only directives)
};

// Indent of the code a block placed after this line belongs to (the line opens a scope: one level more)
_hot _nodiscard static std::size_t surrounding_(const std::string& line, const std::string& code)
{
    static const std::regex label(R"(^\s*(public|private|protected|case\b.*|default)\s*:$)");
    static const std::regex scope(R"(^\s*(namespace\b|extern\s+"C"))");
    const std::size_t indent = xstyle::indentation(line).size();
    const std::string text = rstrip_(code);
    if (!text.empty() && text.back() == '{') return std::regex_search(text, scope) ? indent : indent + 4;
    if (std::regex_search(text, label)) return indent + 4;
    return indent;
}

// Conditional blocks of a file and what each of its lines is in
struct Conditionals {
    std::vector<Conditional> blocks;
    std::vector<std::size_t> owner; // line -> innermost block
    std::vector<std::string> words; // line -> its directive, empty if none
};

_hot static bool conditionals_(const xstyle::SourceFile& file, const std::regex& directive, Conditionals& found) // false when unbalanced
{
    const std::vector<std::string>& code = file.getCode();
    const std::vector<xstyle::LineInfo>& info = file.getInfo();
    std::vector<Conditional>& blocks = found.blocks;
    std::vector<std::size_t> stack;

    for (std::size_t i = 0; i < file.getLines().size(); ++i) {
        std::smatch match;
        found.owner[i] = stack.empty() ? NO_INDEX : stack.back();
        if (!info[i].preprocessor || !std::regex_search(code[i], match, directive)) {
            if (!info[i].preprocessor && !xstyle::is_blank(code[i]))
                for (const std::size_t b: stack) blocks[b].code = true;
            continue;
        }
        const std::string word = found.words[i] = match[2].str();
        if (word == "if" || word == "ifdef" || word == "ifndef") {
            blocks.push_back(Conditional{{i}, stack.empty() ? NO_INDEX : stack.back(), false, false});
            stack.push_back(blocks.size() - 1);
            found.owner[i] = stack.back();
        } else if (!stack.empty() && (word == "elif" || word == "else" || word == "elifdef" || word == "elifndef" || word == "endif")) {
            blocks[stack.back()].directives.push_back(i);
            found.owner[i] = stack.back();
            if (word == "endif") stack.pop_back();
        }
    }
    return stack.empty();
}

_hot static void include_guard_(const xstyle::SourceFile& file, Conditionals& found) // #ifndef X / #define X around the whole header
{
    const std::vector<std::string>& code = file.getCode();
    std::vector<Conditional>& blocks = found.blocks;

    if (!file.isHeader() || blocks.empty() || found.words[blocks[0].directives[0]] != "ifndef" || blocks[0].directives.size() != 2) return;
    std::size_t next = blocks[0].directives[0] + 1;
    while (next < file.getLines().size() && xstyle::is_blank(code[next])) ++next;
    if (next < file.getLines().size() && file.getInfo()[next].preprocessor && std::regex_search(xstyle::trim(code[next]), std::regex(R"(^#\s*define\b)")))
        blocks[0].guard = true;
}

_hot _nodiscard static bool directive_of_(const Conditional& block, const std::size_t line) // one of its #if / #else / #endif lines
{
    return std::find(block.directives.begin(), block.directives.end(), line) != block.directives.end();
}

// Indent around: previous line of the same level (code, comment or directive), else the content level of the parent block
_hot _nodiscard static std::size_t block_indent_(const xstyle::SourceFile& file, const Conditionals& found, const Conditional& block, const std::vector<std::size_t>& target)
{
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<Conditional>& blocks = found.blocks;
    const std::size_t first = block.directives.front();
    const std::size_t parent = (block.parent != NO_INDEX && blocks[block.parent].guard) ? NO_INDEX : block.parent;

    for (std::size_t k = first; k-- > 0;) {
        if (xstyle::is_blank(lines[k]) || found.owner[k] != block.parent || file.getInfo()[k].inComment) continue;
        if (block.parent != NO_INDEX && k == blocks[block.parent].directives.front()) break; // first line of the parent: its content level
        return surrounding_(lines[k], file.getCode()[k]);
    }
    return (parent != NO_INDEX && blocks[parent].code) ? target[parent] + 4 : 0;
}

// The block shifted when its directives are not at the expected indent with its content one level more, true when reported
_hot static bool code_block_(const xstyle::SourceFile& file, const Conditionals& found, const std::size_t b, const std::size_t expected, xstyle::check::Issues& issues)
{
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<std::string>& code = file.getCode();
    const Conditional& block = found.blocks[b];
    const std::size_t first = block.directives.front();
    const std::size_t last = block.directives.back();

    // Content: lowest indent of its code lines
    std::size_t lowest = std::string::npos;
    for (std::size_t k = first + 1; k < last; ++k)
        if (!file.getInfo()[k].preprocessor && !xstyle::is_blank(code[k])) lowest = std::min(lowest, xstyle::indentation(lines[k]).size());
    bool wrong = lowest != expected + 4;
    for (const std::size_t d: block.directives) wrong |= xstyle::indentation(lines[d]).size() != expected;
    for (std::size_t k = first + 1; k < last && !wrong; ++k) // directives directly inside: content level
        if (found.owner[k] == b && found.words[k] != "" && !directive_of_(block, k)) wrong |= xstyle::indentation(lines[k]).size() != expected + 4;
    if (!wrong) return false;

    // Fix: directives at the level around, the content shifted to one level more
    std::vector<std::string> fixed;
    const long delta = static_cast<long>(expected + 4) - static_cast<long>(lowest);
    for (std::size_t k = first; k <= last; ++k) {
        const std::string body = xstyle::trim(lines[k]);
        if (body.empty()) {fixed.push_back(""); continue;}
        if (directive_of_(block, k)) {fixed.push_back(std::string(expected, ' ') + body); continue;}
        if (found.owner[k] == b && found.words[k] != "") {fixed.push_back(std::string(expected + 4, ' ') + body); continue;}
        const long indent = static_cast<long>(xstyle::indentation(lines[k]).size()) + delta;
        fixed.push_back(std::string(static_cast<std::size_t>(std::max(0L, indent)), ' ') + body);
    }
    issues.add(file, first, 0, "CPP-PREPRO-INDENT", "#" + found.words[first] + " block not at the indent of the code around (" + std::to_string(expected) + ") with its content one level more", "",
        xstyle::check::replace_lines(first, last - first + 1, fixed));
    return true;
}

// Code blocks: directive at the indent of the code around it, content one level more
_hot static void code_blocks_(const xstyle::SourceFile& file, const Conditionals& found, xstyle::check::Issues& issues)
{
    const std::vector<Conditional>& blocks = found.blocks;
    std::vector<std::size_t> reported; // blocks fixed as a whole (their content isn't checked again)
    std::vector<std::size_t> target(blocks.size(), 0);

    for (std::size_t b = 0; b < blocks.size(); ++b) {
        const Conditional& block = blocks[b];
        if (block.guard || !block.code) continue;
        bool skip = false;
        for (std::size_t p = block.parent; p != NO_INDEX; p = blocks[p].parent)
            for (const std::size_t r: reported) if (p == r) skip = true;
        if (skip) continue;
        target[b] = block_indent_(file, found, block, target);
        if (code_block_(file, found, b, target[b], issues)) reported.push_back(b);
    }
}

// Directives outside the code blocks: 4 per open #if (guard included), outside of any brace
_hot static void outer_directives_(const xstyle::SourceFile& file, const Conditionals& found, const std::regex& directive, xstyle::check::Issues& issues)
{
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<xstyle::LineInfo>& info = file.getInfo();
    std::size_t depth = 0;

    for (std::size_t i = 0; i < lines.size(); ++i) {
        std::smatch match;
        if (!info[i].preprocessor || !std::regex_search(file.getCode()[i], match, directive)) continue;
        const std::string& word = found.words[i];
        const bool closing = word == "endif" || word == "else" || word == "elif" || word == "elifdef" || word == "elifndef";
        if (word == "endif" && depth > 0) --depth;
        const std::size_t expected = (closing && word != "endif" && depth > 0 ? depth - 1 : depth) * 4;
        if (word == "if" || word == "ifdef" || word == "ifndef") ++depth;

        // Code blocks have their own rule (above), the code indentation wins inside a brace
        bool coded = false;
        for (std::size_t b = found.owner[i]; b != NO_INDEX && !coded; b = found.blocks[b].parent) coded = found.blocks[b].code && !found.blocks[b].guard;
        if (info[i].brace != NO_INDEX || coded || match[1].length() == static_cast<std::ptrdiff_t>(expected)) continue;
        issues.add(file, i, 0, "CPP-PREPRO-INDENT", "#" + word + " indented by " + std::to_string(match[1].length()) + " instead of " + std::to_string(expected), "",
            xstyle::check::replace_line(i, std::string(expected, ' ') + xstyle::trim(lines[i])));
    }
}

_hot void preprocessor_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex directive(R"(^(\s*)#\s*(\w+))");
    const std::size_t count = file.getLines().size();
    // Blocks & innermost block of each line
    Conditionals found{{}, std::vector<std::size_t>(count, NO_INDEX), std::vector<std::string>(count)};

    if (!conditionals_(file, directive, found)) return; // unbalanced: nothing reliable to say
    include_guard_(file, found);
    code_blocks_(file, found, issues);
    outer_directives_(file, found, directive, issues);
}

// Include unit: the defines glued to the include below them
struct IncludeUnit {
    int group; // -1 kept on top, 0 personal, 1 project, 2 external
    std::size_t length; // longest first
    std::vector<std::string> lines;
};

// The group and rank of an include; a Windows header the others need stays ahead of them, on top when it was before the personal libs
_hot static IncludeUnit include_unit_(const std::smatch& match, const xstyle::ProjectInfo& project, const bool personalSeen)
{
    static const std::unordered_set<std::string> windows = {"windows.h", "winsock2.h", "ws2tcpip.h", "mswsock.h"};
    const std::string target = match[2].str();
    const bool personal = !project.isLibutils && (target.starts_with("utils/") || target == "utils.hpp");
    const int group = personal ? 0 : match[1].str() == "\"" ? 1 : 2;

    if (!windows.contains(xstyle::lower(target))) return IncludeUnit{group, target.size(), {}};
    if (!personalSeen) return IncludeUnit{-1, 0, {}}; // the same rank: their order is kept
    return IncludeUnit{group, std::string::npos, {}};
}

_hot void includes_(const xstyle::SourceFile& file, const xstyle::ProjectInfo& project, xstyle::check::Issues& issues)
{
    static const std::regex include(R"(^\s*#\s*include\s*([<"])([^>"]+)[>"])");
    static const std::regex define(R"(^\s*#\s*define\s+(\w+))");
    const std::vector<std::string>& lines = file.getLines();
    const std::string guard = guard_name_(file);

    std::size_t i = 0;
    while (i < lines.size()) {
        // Block: consecutive #include / #define lines
        std::size_t end = i;
        std::smatch match;
        while (end < lines.size() && (std::regex_search(lines[end], include) || (std::regex_search(lines[end], match, define) && match[1].str() != guard))) ++end;
        if (end == i) {
            ++i;
            continue;
        }

        std::vector<IncludeUnit> units;
        std::vector<std::string> pending;
        std::size_t includes = 0;
        bool personalSeen = false;
        for (std::size_t k = i; k < end; ++k) {
            pending.push_back(lines[k]);
            if (!std::regex_search(lines[k], match, include)) continue;
            units.push_back(include_unit_(match, project, personalSeen));
            units.back().lines = pending;
            personalSeen |= units.back().group == 0;
            pending.clear();
            ++includes;
        }
        if (pending.empty() && includes >= 2) {
            std::vector<IncludeUnit> sorted = units;
            std::stable_sort(sorted.begin(), sorted.end(), [](const IncludeUnit& a, const IncludeUnit& b) {return a.group != b.group ? a.group < b.group : a.length > b.length;});
            std::vector<std::string> fixed;
            for (const IncludeUnit& unit: sorted)
                fixed.insert(fixed.end(), unit.lines.begin(), unit.lines.end());
            if (fixed != std::vector<std::string>(lines.begin() + static_cast<std::ptrdiff_t>(i), lines.begin() + static_cast<std::ptrdiff_t>(end)))
                issues.add(file, i, 0, "CPP-INCLUDE-ORDER", "Includes not in order (personal libs, project, external; longest first)", "",
                    xstyle::check::replace_lines(i, end - i, fixed));
        }
        i = end;
    }
}

} // namespace end
