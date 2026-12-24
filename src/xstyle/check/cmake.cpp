/**************************************************************\
Edition:
##  @date 06/10/2026 by @author Tsukini

File Name:
##  @file cmake.cpp

File Description:
##  CMake checks (cmake-style): section order and banners, compiler before project(), globbed / unregistered sources
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/Checks.hpp"
#include "xstyle/Tools.hpp"
#include <algorithm>
#include <regex>

/* tools */
// Banners (# + 25 =) and section order
_hot static void section_order_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex bannerLine(R"(^#\s*=+\s*$)");
    static const std::regex title(R"(^#\s+(.+?)\s*$)");
    static const std::vector<std::vector<std::string>> order = { // cmake-style section order (several names for one place)
        {"options"}, {"compilateur & standard", "compiler & standard"}, {"requirement", "requirements"}, {"warnings"}, {"sources"},
        {"plugins", "compilation parameters"}, {"special targets"}, {"release"}, {"dependencies"}, {"includes", "headers configuration"}, {"modes"},
        {"installation"}, {"utils"}, {"package building"},
    };
    const std::string banner = "# " + std::string(25, '=');
    const std::vector<std::string>& lines = file.getLines();
    std::size_t rank = 0;
    std::string previous;

    for (std::size_t i = 0; i + 2 < lines.size(); ++i) {
        std::smatch match;
        if (!std::regex_match(lines[i], bannerLine) || !std::regex_match(lines[i + 1], match, title) || !std::regex_match(lines[i + 2], bannerLine)) continue;
        for (const std::size_t b: {i, i + 2})
            if (lines[b] != banner)
                issues.add(file, b, 0, "CMAKE-BANNER", "Section banner not '# ' + 25 '='", "", xstyle::check::replace_line(b, banner));
        const std::string name = xstyle::lower(match[1].str());
        for (std::size_t r = 0; r < order.size(); ++r) {
            if (std::none_of(order[r].begin(), order[r].end(), [&](const std::string& n) {return name.starts_with(n);})) continue;
            if (r < rank)
                issues.add(file, i + 1, 2, "CMAKE-SECTION-ORDER", "Section '" + match[1].str() + "' after '" + previous + "'",
                    "cmake-style order: Options, Compilateur & Standard, Requirement, Warnings, Sources, Special Targets, Release, Dependencies, Modes, Installation, Utils, Package Building");
            else {
                rank = r;
                previous = match[1].str();
            }
            break;
        }
        i += 2;
    }
}

// The compiler is detected by project(): set after it, it is ignored
_hot static void compiler_order_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex compiler(R"(^\s*set\s*\(\s*CMAKE_CXX_COMPILER\b)");
    static const std::regex project(R"(^\s*project\s*\()");
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<std::string>& code = file.getCode();
    std::size_t projectLine = NO_INDEX;

    for (std::size_t i = 0; i < code.size(); ++i) {
        if (projectLine == NO_INDEX && std::regex_search(code[i], project)) projectLine = i;
        if (projectLine == NO_INDEX || i <= projectLine || !std::regex_search(code[i], compiler)) continue;
        std::vector<std::string> fixed(lines.begin() + static_cast<std::ptrdiff_t>(projectLine), lines.begin() + static_cast<std::ptrdiff_t>(i));
        fixed.insert(fixed.begin(), lines[i]);
        xstyle::Fix fix = xstyle::check::replace_lines(projectLine, i - projectLine + 1, fixed);
        fix.unsafe = true; // the compiler really changes (it was ignored)
        issues.add(file, i, 0, "CMAKE-COMPILER-ORDER", "CMAKE_CXX_COMPILER set after project(): ignored", "", fix);
    }
}

// The set(SRC ...) list, NO_INDEX lines if there is none
struct SourceList {
    bool globbed = false;
    std::size_t start = NO_INDEX;
    std::size_t end = NO_INDEX; // line of its )
};

_hot static SourceList source_list_(const xstyle::SourceFile& file, xstyle::check::Issues& issues) // globbed sources are reported on the way
{
    static const std::regex glob(R"(\bfile\s*\(\s*GLOB(?:_RECURSE)?\b)");
    static const std::regex sourceGlob(R"(\*\.(?:cpp|cc|cxx|c|hpp|h)\b)");
    static const std::regex setSrc(R"(^\s*set\s*\(\s*SRC\b)");
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<std::string>& code = file.getCode();
    SourceList list;

    for (std::size_t i = 0; i < code.size(); ++i) {
        if (std::regex_search(code[i], glob) && std::regex_search(lines[i], sourceGlob)) {
            list.globbed = true;
            issues.add(file, i, 0, "CMAKE-GLOB-SOURCES", "Sources globbed (a new file is only built after a re-configure)",
                "explicit set(SRC ...) with group comments (cmake-style)");
        }
        if (list.start == NO_INDEX && std::regex_search(code[i], setSrc)) {
            list.start = i;
            for (std::size_t j = i; j < code.size() && list.end == NO_INDEX; ++j)
                if (code[j].find(')') != std::string::npos) list.end = j;
        }
    }
    return list;
}

// Every source of src/ registered in the list
_hot static void unregistered_(const xstyle::SourceFile& file, const SourceList& list, xstyle::check::Issues& issues)
{
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<std::string>& code = file.getCode();
    const std::filesystem::path dir = file.getPath().parent_path();
    std::error_code error;

    if (list.globbed || list.start == NO_INDEX || list.end == NO_INDEX || !std::filesystem::is_directory(dir / "src", error)) return;
    std::string content;
    for (const std::string& line: lines)
        content += line + "\n";
    std::vector<std::string> unregistered;
    for (std::filesystem::recursive_directory_iterator it(dir / "src", error), end; it != end && !error; it.increment(error)) {
        const std::string extension = it->path().extension().string();
        if (!it->is_regular_file() || (extension != ".cpp" && extension != ".cc" && extension != ".cxx" && extension != ".c")) continue;
        const std::string relative = std::filesystem::relative(it->path(), dir, error).generic_string();
        if (content.find(relative) == std::string::npos) unregistered.push_back(relative);
    }
    std::sort(unregistered.begin(), unregistered.end());
    for (const std::string& source: unregistered) {
        // Added at the end of the list (the group comment is for the user): it changes the build, --force
        const std::string closing = lines[list.end];
        const std::size_t paren = code[list.end].find(')');
        std::vector<std::string> fixed;
        if (xstyle::is_blank(code[list.end].substr(0, paren))) {
            fixed = {"    " + source, closing};
        } else {
            fixed = {closing.substr(0, paren), "    " + source, closing.substr(paren)};
        }
        xstyle::Fix fix = xstyle::check::replace_lines(list.end, 1, fixed);
        fix.unsafe = true;
        issues.add(file, list.start, 0, "CMAKE-UNREGISTERED", source + " is not in set(SRC ...)", "", fix);
    }
}

/* checks */
_hot void xstyle::check::cmake(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    if (file.getPath().filename() != "CMakeLists.txt") return;

    section_order_(file, issues);
    compiler_order_(file, issues);
    unregistered_(file, source_list_(file, issues), issues);
}
