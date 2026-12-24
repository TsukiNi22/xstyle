/**************************************************************\
Edition:
##  @date 06/10/2026 by @author Tsukini

File Name:
##  @file Tools.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/Tools.hpp"
#include <algorithm>
#include <sstream>
#include <cstdlib>

/* environment */
_cold bool xstyle::env_flag(const char* name)
{
    const char* value = std::getenv(name);
    return value && *value && std::string_view(value) != "0";
}

_cold std::filesystem::path xstyle::home_path(void)
{
    const char* home = std::getenv("HOME");
    if (!home) home = std::getenv("USERPROFILE"); // Windows: no HOME out of a shell
    return home ? home : "";
}

/* string */
_hot std::string xstyle::trim(const std::string& s)
{
    std::size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    std::size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

_hot std::vector<std::string> xstyle::split(const std::string& s, const char separator)
{
    std::vector<std::string> parts;
    std::string part;
    std::istringstream stream(s);

    while (std::getline(stream, part, separator))
        if (!xstyle::trim(part).empty()) parts.push_back(xstyle::trim(part));
    return parts;
}

_hot std::string xstyle::lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
    return s;
}

_cold std::string xstyle::truncate(const std::string& s, const std::size_t max)
{
    // Cut on a UTF-8 character boundary (never in the middle of a multi-byte character)
    std::size_t characters = 0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if ((static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) continue;
        if (++characters > max) return s.substr(0, i) + "...";
    }
    return s;
}

_hot bool xstyle::is_constant_name(std::string_view name)
{
    return !name.empty() && std::isupper(static_cast<unsigned char>(name.front())) && std::all_of(name.begin(), name.end(), [](const unsigned char c) {
        return std::isupper(c) || std::isdigit(c) || c == '_';
    });
}

_hot std::vector<std::pair<std::size_t, std::size_t>> xstyle::split_top(std::string_view text, const std::size_t from)
{
    std::vector<std::pair<std::size_t, std::size_t>> parts;
    std::size_t start = from;
    std::size_t i = from;

    for (int depth = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '(' || c == '[' || c == '{') ++depth;
        if ((c == ')' || c == ']' || c == '}') && depth-- == 0) break;
        if (c == ',' && depth == 0) {
            parts.push_back({start, i});
            start = i + 1;
        }
    }
    parts.push_back({start, std::max(start, std::min(i, text.size()))});
    return parts;
}

_hot std::vector<std::string> xstyle::split_list(std::string_view text, const std::size_t from)
{
    std::vector<std::string> parts;

    for (const auto &[a, b]: xstyle::split_top(text, from))
        parts.push_back(xstyle::trim(std::string(text.substr(a, b - a))));
    if (parts.back().empty()) parts.pop_back();
    return parts;
}

_cold std::string xstyle::pad(const std::string& s, const std::size_t width, const bool right)
{
    if (s.size() >= width) return s;
    return right ? std::string(width - s.size(), ' ') + s : s + std::string(width - s.size(), ' ');
}

_hot void xstyle::trim_common(std::vector<std::string>& before, std::vector<std::string>& after)
{
    while (!before.empty() && !after.empty() && before.front() == after.front()) {
        before.erase(before.begin());
        after.erase(after.begin());
    }
    while (!before.empty() && !after.empty() && before.back() == after.back()) {
        before.pop_back();
        after.pop_back();
    }
}

_hot bool xstyle::glob_match(std::string_view pattern, std::string_view text)
{
    // Iterative matching with backtracking on the last '*'
    std::size_t p = 0;
    std::size_t t = 0;
    std::size_t star = std::string_view::npos;
    std::size_t mark = 0;

    while (t < text.size()) {
        if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == text[t])) {
            ++p;
            ++t;
        } else if (p < pattern.size() && pattern[p] == '*') {
            star = p++;
            mark = t;
        } else if (star != std::string_view::npos) {
            p = star + 1;
            t = ++mark;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == '*') ++p;
    return p == pattern.size();
}
