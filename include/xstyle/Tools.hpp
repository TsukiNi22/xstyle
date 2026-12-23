/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Tools.hpp

File Description:
##  String and environment tools
\**************************************************************/

#ifndef TOOLS_H
    #define TOOLS_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>  // _hot, _cold, _nodiscard
    #include <string_view>      // std::string_view
    #include <filesystem>       // std::filesystem::path
    #include <algorithm>        // std::min
    #include <utility>          // std::pair
    #include <cctype>           // std::isalnum, std::isspace
    #include <string>           // std::string
    #include <vector>           // std::vector

namespace xstyle { // namespace start
//----------------------------------------------------------------//
/* PROTOTYPE */

/* environment */
_cold _nodiscard bool env_flag(const char* name); // set, not empty nor 0
_cold _nodiscard std::filesystem::path home_path(void); // $HOME (empty if not set)

/* string */
_hot _nodiscard std::string trim(const std::string& s);
_hot _nodiscard std::vector<std::string> split(const std::string& s, const char separator);
_hot _nodiscard std::string lower(std::string s);
_cold _nodiscard std::string truncate(const std::string& s, const std::size_t max); // at most max characters (UTF-8) then ...
_hot _nodiscard bool is_constant_name(std::string_view name); // UPPER_SNAKE
// The comma separated parts of text from `from` as <start, end>, brackets skipped, up to the bracket closing the list (or the end): at least one
_hot _nodiscard std::vector<std::pair<std::size_t, std::size_t>> split_top(std::string_view text, const std::size_t from = 0);
_hot _nodiscard std::vector<std::string> split_list(std::string_view text, const std::size_t from = 0); // the same parts trimmed, a trailing comma allowed
_hot _nodiscard bool glob_match(std::string_view pattern, std::string_view text); // * and ? jokers
_cold _nodiscard std::string pad(const std::string& s, const std::size_t width, const bool right = false); // to width columns (right: aligned to the right)
_hot _nodiscard inline std::string indentation(const std::string& line) {return line.substr(0, std::min(line.find_first_not_of(" \t"), line.size()));}; // leading whitespace
_hot _nodiscard inline bool is_blank(const std::string& s)              {return s.find_first_not_of(" \t") == std::string::npos;};
_hot _nodiscard inline bool is_word(const char c)                       {return std::isalnum(static_cast<unsigned char>(c)) || c == '_';};
_hot _nodiscard inline bool is_space(const char c)                      {return std::isspace(static_cast<unsigned char>(c));};

// The items (strings or characters) one after the other, the separator between two
template<typename Items>
_nodiscard std::string join(const Items& items, const std::string_view separator)
{
    std::string text;
    for (const typename Items::value_type& item: items) {
        if (!text.empty()) text += separator;
        text += item;
    }
    return text;
}

} // namespace end
#endif /* TOOLS_H */
