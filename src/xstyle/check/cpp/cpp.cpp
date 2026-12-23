/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file cpp.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/cpp/Cpp.hpp"
#include "xstyle/Tools.hpp"
#include <cctype>

namespace xstyle::check::cxx { // namespace start

/* tools */
_hot std::string rstrip_(const std::string& s)
{
    std::size_t last = s.find_last_not_of(" \t");
    return last == std::string::npos ? "" : s.substr(0, last + 1);
}

_hot std::size_t matching_(const std::string& code, const std::size_t open) // index of the matching ')' / ']' (npos if not on the line)
{
    const char opening = code[open];
    const char closing = opening == '(' ? ')' : ']';
    int depth = 0;

    for (std::size_t j = open; j < code.size(); ++j) {
        if (code[j] == opening) ++depth;
        if (code[j] == closing && --depth == 0) return j;
    }
    return std::string::npos;
}

_hot std::string previous_word_(const std::string& code, std::size_t pos) // identifier ending right before pos (spaces skipped)
{
    while (pos > 0 && xstyle::is_space(code[pos - 1])) --pos;
    std::size_t end = pos;
    while (pos > 0 && xstyle::is_word(code[pos - 1])) --pos;
    return code.substr(pos, end - pos);
}

_hot std::size_t previous_code_(const xstyle::SourceFile& file, std::size_t line) // previous line with code (NO_INDEX if none)
{
    while (line > 0) {
        --line;
        if (!xstyle::is_blank(file.getCode()[line])) return line;
    }
    return NO_INDEX;
}

_hot std::string guard_name_(const xstyle::SourceFile& file)
{
    std::string guard;
    for (const char c: file.getPath().stem().string())
        if (std::isalnum(static_cast<unsigned char>(c))) guard += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        else if (c == '+') guard += 'P'; // c++20.hpp -> CPP20_H
    return guard + "_H";
}

} // namespace end

/* checks */
_hot void xstyle::check::cpp(const xstyle::SourceFile& file, const xstyle::ProjectInfo& project, xstyle::check::Issues& issues)
{
    cxx::usage_(file, issues);
    cxx::names_(file, issues);
    cxx::braces_(file, issues);
    cxx::spacing_(file, issues);
    cxx::functions_(file, project, issues);
    cxx::returns_(file, project, issues);
    if (file.getLanguage() == xstyle::Language::Cpp) cxx::casts_(file, issues);
    if (file.getLanguage() == xstyle::Language::Cpp) cxx::oneliners_(file, issues);
    cxx::header_(file, issues);
    if (file.isHeader()) cxx::guard_(file, issues);
    cxx::preprocessor_(file, issues);
    cxx::includes_(file, project, issues);
    cxx::namespaces_(file, issues);
    cxx::classes_(file, issues);
    cxx::doxygen_(file, issues);
    xstyle::check::comments(file, issues);
}
