/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Option.hpp

File Description:
##  A command line option of xstyle: its flag, value, completion, .xconfig key and effect
\**************************************************************/

#ifndef OPTION_H
    #define OPTION_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    #include <functional> // std::function
    #include <optional>   // std::optional
    #include <string>     // std::string
    #include <vector>     // std::vector

namespace xstyle { // namespace start
//----------------------------------------------------------------//
/* TYPEDEF */

using Check = std::function<std::optional<std::string>(const std::string&)>; // std::nullopt: valid, else the error

//----------------------------------------------------------------//
/* STRUCT */

class Core;

struct Option {
    std::string id = {}; // of the flag in the parser
    std::string shortName = {};
    std::string longName = {};
    std::string env = {}; // environment variable giving its default
    std::string value = {}; // name of its value (empty: a switch)
    bool optional = false; // the value can be left out
    xstyle::Check check = {}; // of the value (empty: any)
    std::string complete = {}; // what its value completes: codes, fix, level, lang, modes, file, path or the choices
    bool config = false; // also a key of .xconfig (its long name, without "no-")
    void (*apply)(xstyle::Core& core, const std::string& value) = nullptr;
    std::string description = {};
};

// The options of one section of the help
struct OptionSection {
    std::string title;
    std::vector<xstyle::Option> options;
};

} // namespace end
#endif /* OPTION_H */
