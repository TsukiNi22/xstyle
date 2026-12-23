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
            issues.add(file, i, static_cast<std::size_t>(match.position(1)), "CPP-HEADER-FILE", "@file " + match[1].str() + " in " + name, "",
                xstyle::check::replace_line(i, lines[i].substr(0, static_cast<std::size_t>(match.position(1))) + name + lines[i].substr(static_cast<std::size_t>(match.position(1) + match.length(1)))));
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
        issues.add(file, directives[0], static_cast<std::size_t>(match.position(1)), "CPP-GUARD-NAME", "Guard " + current + " instead of " + expected, "rename " + current + " -> " + expected,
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

_hot void preprocessor_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex directive(R"(^(\s*)#\s*(\w+))");
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<std::string>& code = file.getCode();
    const std::vector<xstyle::LineInfo>& info = file.getInfo();

    // Blocks & innermost block of each line
    std::vector<Conditional> blocks;
    std::vector<std::size_t> owner(lines.size(), NO_INDEX);
    std::vector<std::string> words(lines.size());
    std::vector<std::size_t> stack;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        std::smatch match;
        owner[i] = stack.empty() ? NO_INDEX : stack.back();
        if (!info[i].preprocessor || !std::regex_search(code[i], match, directive)) {
            if (!info[i].preprocessor && !xstyle::is_blank(code[i]))
                for (const std::size_t b: stack) blocks[b].code = true;
            continue;
        }
        const std::string word = words[i] = match[2].str();
        if (word == "if" || word == "ifdef" || word == "ifndef") {
            blocks.push_back(Conditional{{i}, stack.empty() ? NO_INDEX : stack.back(), false, false});
            stack.push_back(blocks.size() - 1);
            owner[i] = stack.back();
        } else if (!stack.empty() && (word == "elif" || word == "else" || word == "elifdef" || word == "elifndef" || word == "endif")) {
            blocks[stack.back()].directives.push_back(i);
            owner[i] = stack.back();
            if (word == "endif") stack.pop_back();
        }
    }
    if (!stack.empty()) return; // unbalanced: nothing reliable to say

    // Include guard: #ifndef X / #define X around the whole header
    if (file.isHeader() && !blocks.empty() && words[blocks[0].directives[0]] == "ifndef" && blocks[0].directives.size() == 2) {
        std::size_t next = blocks[0].directives[0] + 1;
        while (next < lines.size() && xstyle::is_blank(code[next])) ++next;
        if (next < lines.size() && info[next].preprocessor && std::regex_search(xstyle::trim(code[next]), std::regex(R"(^#\s*define\b)"))) blocks[0].guard = true;
    }

    std::vector<std::size_t> reported; // blocks fixed as a whole (their content isn't checked again)

    // Code blocks: directive at the indent of the code around it, content one level more
    std::vector<std::size_t> target(blocks.size(), 0);
    for (std::size_t b = 0; b < blocks.size(); ++b) {
        Conditional& block = blocks[b];
        if (block.guard || !block.code) continue;
        bool skip = false;
        for (std::size_t p = block.parent; p != NO_INDEX; p = blocks[p].parent)
            for (const std::size_t r: reported) if (p == r) skip = true;
        if (skip) continue;

        // Indent around: previous line of the same level (code, comment or directive), else the content level of the parent block
        const std::size_t first = block.directives.front();
        const std::size_t parent = (block.parent != NO_INDEX && blocks[block.parent].guard) ? NO_INDEX : block.parent;
        std::size_t expected = (parent != NO_INDEX && blocks[parent].code) ? target[parent] + 4 : 0;
        for (std::size_t k = first; k-- > 0;) {
            if (xstyle::is_blank(lines[k]) || owner[k] != block.parent || info[k].inComment) continue;
            if (block.parent != NO_INDEX && k == blocks[block.parent].directives.front()) break; // first line of the parent: its content level
            expected = surrounding_(lines[k], code[k]);
            break;
        }
        target[b] = expected;

        // Content: lowest indent of its code lines
        const std::size_t last = block.directives.back();
        std::size_t lowest = std::string::npos;
        for (std::size_t k = first + 1; k < last; ++k)
            if (!info[k].preprocessor && !xstyle::is_blank(code[k])) lowest = std::min(lowest, xstyle::indentation(lines[k]).size());
        bool wrong = lowest != expected + 4;
        for (const std::size_t d: block.directives) wrong |= xstyle::indentation(lines[d]).size() != expected;
        for (std::size_t k = first + 1; k < last && !wrong; ++k) // directives directly inside: content level
            if (owner[k] == b && words[k] != "" && std::find(block.directives.begin(), block.directives.end(), k) == block.directives.end())
                wrong |= xstyle::indentation(lines[k]).size() != expected + 4;
        if (!wrong) continue;

        // Fix: directives at the level around, the content shifted to one level more
        std::vector<std::string> fixed;
        const long delta = static_cast<long>(expected + 4) - static_cast<long>(lowest);
        for (std::size_t k = first; k <= last; ++k) {
            const std::string body = xstyle::trim(lines[k]);
            if (body.empty()) {fixed.push_back(""); continue;}
            if (std::find(block.directives.begin(), block.directives.end(), k) != block.directives.end()) {fixed.push_back(std::string(expected, ' ') + body); continue;}
            if (owner[k] == b && words[k] != "") {fixed.push_back(std::string(expected + 4, ' ') + body); continue;}
            const long indent = static_cast<long>(xstyle::indentation(lines[k]).size()) + delta;
            fixed.push_back(std::string(static_cast<std::size_t>(std::max(0L, indent)), ' ') + body);
        }
        issues.add(file, first, 0, "CPP-PREPRO-INDENT", "#" + words[first] + " block not at the indent of the code around (" + std::to_string(expected) + ") with its content one level more", "",
            xstyle::check::replace_lines(first, last - first + 1, fixed));
        reported.push_back(b);
    }

    // Directives outside the code blocks: 4 per open #if (guard included), outside of any brace
    std::size_t depth = 0;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        std::smatch match;
        if (!info[i].preprocessor || !std::regex_search(code[i], match, directive)) continue;
        const std::string& word = words[i];
        const bool closing = word == "endif" || word == "else" || word == "elif" || word == "elifdef" || word == "elifndef";
        if (word == "endif" && depth > 0) --depth;
        const std::size_t expected = (closing && word != "endif" && depth > 0 ? depth - 1 : depth) * 4;
        if (word == "if" || word == "ifdef" || word == "ifndef") ++depth;

        // Code blocks have their own rule (above), the code indentation wins inside a brace
        bool coded = false;
        for (std::size_t b = owner[i]; b != NO_INDEX && !coded; b = blocks[b].parent) coded = blocks[b].code && !blocks[b].guard;
        if (info[i].brace != NO_INDEX || coded || match[1].length() == static_cast<std::ptrdiff_t>(expected)) continue;
        issues.add(file, i, 0, "CPP-PREPRO-INDENT", "#" + word + " indented by " + std::to_string(match[1].length()) + " instead of " + std::to_string(expected), "",
            xstyle::check::replace_line(i, std::string(expected, ' ') + xstyle::trim(lines[i])));
    }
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

        // Units: the defines glued to the include below them
        struct Unit {
            int group;
            std::size_t length;
            std::vector<std::string> lines;
        };
        std::vector<Unit> units;
        std::vector<std::string> pending;
        std::size_t includes = 0;
        for (std::size_t k = i; k < end; ++k) {
            pending.push_back(lines[k]);
            if (!std::regex_search(lines[k], match, include)) continue;
            const std::string target = match[2].str();
            const bool personal = !project.isLibutils && (target.starts_with("utils/") || target == "utils.hpp");
            units.push_back(Unit{personal ? 0 : match[1].str() == "\"" ? 1 : 2, target.size(), pending});
            pending.clear();
            ++includes;
        }
        if (pending.empty() && includes >= 2) {
            std::vector<Unit> sorted = units;
            std::stable_sort(sorted.begin(), sorted.end(), [](const Unit& a, const Unit& b) {return a.group != b.group ? a.group < b.group : a.length > b.length;});
            std::vector<std::string> fixed;
            for (const Unit& unit: sorted)
                fixed.insert(fixed.end(), unit.lines.begin(), unit.lines.end());
            if (fixed != std::vector<std::string>(lines.begin() + static_cast<std::ptrdiff_t>(i), lines.begin() + static_cast<std::ptrdiff_t>(end)))
                issues.add(file, i, 0, "CPP-INCLUDE-ORDER", "Includes not in order (personal libs, project, external; longest first)", "",
                    xstyle::check::replace_lines(i, end - i, fixed));
        }
        i = end;
    }
}

} // namespace end
