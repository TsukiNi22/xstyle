/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file values.cpp

File Description:
##  Assembly (NASM): numbers, constant expressions, constants and macros of the file and its %include
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/asm/Asm.hpp"
#include "xstyle/Tools.hpp"
#include <filesystem>
#include <functional>
#include <algorithm>
#include <optional>
#include <charconv>
#include <cctype>
#include <regex>
#include <set>

namespace xstyle::check::nasm { // namespace start

_hot bool number_(const std::string& text, long& value) // 12, 0x1F, 1Fh, 0b101, 101b, 0o17, 17q (never throws)
{
    std::string t = xstyle::lower(xstyle::trim(text));
    t.erase(std::remove(t.begin(), t.end(), '_'), t.end());
    if (t.empty() || !std::isdigit(static_cast<unsigned char>(t[0]))) return false;
    int base = 10;
    if (t.size() > 2 && (t.starts_with("0x") || t.starts_with("0h"))) {
        base = 16;
        t = t.substr(2);
    } else if (t.size() > 2 && (t.starts_with("0b") || t.starts_with("0y"))) {
        base = 2;
        t = t.substr(2);
    } else if (t.size() > 2 && (t.starts_with("0o") || t.starts_with("0q"))) {
        base = 8;
        t = t.substr(2);
    } else if (t.size() > 1 && (t.back() == 'h' || t.back() == 'x')) {
        base = 16;
        t.pop_back();
    } else if (t.size() > 1 && (t.back() == 'b' || t.back() == 'y')) {
        base = 2;
        t.pop_back();
    } else if (t.size() > 1 && (t.back() == 'q' || t.back() == 'o')) {
        base = 8;
        t.pop_back();
    } else if (t.size() > 1 && t.back() == 'd') {
        t.pop_back();
    }
    unsigned long long parsed = 0;
    const auto [end, error] = std::from_chars(t.data(), t.data() + t.size(), parsed, base);
    if (error != std::errc() || end != t.data() + t.size()) return false;
    value = static_cast<long>(parsed);
    return true;
}

_hot bool evaluate_(const std::string& text, std::size_t& at, const Constants& constants, long& value, const std::size_t level) // a precedence level
{
    static const std::vector<std::vector<std::string>> operators = {{"|"}, {"^"}, {"&"}, {"<<", ">>"}, {"+", "-"}, {"*", "/", "%"}};
    const std::function<void()> skip = [&text, &at] {while (at < text.size() && std::isspace(static_cast<unsigned char>(text[at]))) ++at;};

    if (level == operators.size()) { // - ~ + term, ( expression ), number, constant
        skip();
        if (at >= text.size()) return false;
        if (text[at] == '-' || text[at] == '~' || text[at] == '+') {
            const char sign = text[at++];
            if (!evaluate_(text, at, constants, value, level)) return false;
            value = sign == '-' ? -value : sign == '~' ? ~value : value;
            return true;
        }
        if (text[at] == '(') {
            ++at;
            if (!evaluate_(text, at, constants, value, 0)) return false;
            skip();
            if (at >= text.size() || text[at] != ')') return false;
            ++at;
            return true;
        }
        const std::size_t start = at;
        while (at < text.size() && (std::isalnum(static_cast<unsigned char>(text[at])) || text[at] == '_' || text[at] == '.')) ++at;
        const std::string word = text.substr(start, at - start);
        if (constants.contains(word)) {
            value = constants.at(word);
            return true;
        }
        return number_(word, value);
    }
    if (!evaluate_(text, at, constants, value, level + 1)) return false;
    for (;;) {
        skip();
        std::string found;
        for (const std::string& op: operators[level])
            if (text.compare(at, op.size(), op) == 0) found = op;
        if (found.empty()) return true;
        at += found.size();
        long right = 0;
        if (!evaluate_(text, at, constants, right, level + 1)) return false;
        if ((found == "/" || found == "%") && right == 0) return false;
        if ((found == "<<" || found == ">>") && (right < 0 || right > 63)) return false;
        if (found == "|") value |= right;
        else if (found == "^") value ^= right;
        else if (found == "&") value &= right;
        else if (found == "<<") value = static_cast<long>(static_cast<unsigned long>(value) << right);
        else if (found == ">>") value >>= right;
        else if (found == "+") value += right;
        else if (found == "-") value -= right;
        else if (found == "*") value *= right;
        else if (found == "/") value /= right;
        else value %= right;
    }
}

_hot bool evaluate_(const std::string& text, const Constants& constants, long& value) // value of a constant expression (8 * 4, SIZE + 8), false if unknown
{
    std::size_t at = 0;
    if (!evaluate_(text, at, constants, value, 0)) return false;
    while (at < text.size() && std::isspace(static_cast<unsigned char>(text[at]))) ++at;
    return at == text.size();
}

_hot Constants constants_(const std::vector<AsmLine>& lines, Constants constants) // NAME equ / %define / %assign with a known value, added to constants
{
    for (const AsmLine& line: lines) {
        if (line.macro) continue;
        std::string name;
        std::string value;
        if (line.kind == Kind::Data && line.word == "equ" && !line.label.empty()) {
            name = line.label;
            value = line.argument;
        } else if (line.kind == Kind::Preprocessor && (line.word == "%define" || line.word == "%xdefine" || line.word == "%assign")) {
            const std::size_t space = line.argument.find_first_of(" \t");
            if (space == std::string::npos) continue;
            name = line.argument.substr(0, space);
            value = xstyle::trim(line.argument.substr(space));
        }
        long number = 0;
        if (!name.empty() && name.find('(') == std::string::npos && evaluate_(value, constants, number)) constants[name] = number;
    }
    return constants;
}

_hot Macros macros_(const std::vector<AsmLine>& lines) // %macro name ... %endmacro -> its instruction lines
{
    Macros macros;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].kind != Kind::Preprocessor || (lines[i].word != "%macro" && lines[i].word != "%imacro")) continue;
        const std::string name = xstyle::lower(lines[i].argument.substr(0, lines[i].argument.find_first_of(" \t")));
        std::vector<AsmLine>& body = macros[name];
        body.clear(); // defined again: the last one
        for (std::size_t k = i + 1; k < lines.size() && !(lines[k].kind == Kind::Preprocessor && lines[k].word == "%endmacro"); ++k)
            if (!lines[k].mnemonic.empty()) body.push_back(lines[k]);
    }
    return macros;
}

_hot static std::optional<std::filesystem::path> include_path_(const std::string& name, const std::filesystem::path& from, const std::filesystem::path& checked)
{
    // NASM looks in the current directory and its -I directories, not known here: the directory of the including file, then each directory
    // from the checked file up to the root of its repository (.git), with its include/, include/*/ and inc/ sub-directories
    std::error_code error;
    std::vector<std::filesystem::path> bases = {from.parent_path()};
    std::filesystem::path dir = checked.parent_path();
    for (std::size_t depth = 0; depth < 16 && !dir.empty(); ++depth) {
        bases.push_back(dir);
        bases.push_back(dir / "include");
        for (std::filesystem::directory_iterator it(dir / "include", error); !error && it != std::filesystem::directory_iterator(); it.increment(error))
            if (it->is_directory(error)) bases.push_back(it->path());
        error.clear();
        bases.push_back(dir / "inc");
        if (std::filesystem::exists(dir / ".git", error) || dir == dir.parent_path()) break;
        dir = dir.parent_path();
    }
    for (const std::filesystem::path& base: bases)
        if (std::filesystem::is_regular_file(base / name, error)) return base / name;
    return std::nullopt;
}

_hot void included_(const std::vector<AsmLine>& lines, const std::vector<std::string>& text, const std::filesystem::path& from, const std::filesystem::path& checked,
    std::set<std::filesystem::path>& seen, Included& into)
{
    // The constants and macros of the %include files, in their order (each one read once, its own %include before it)
    static const std::regex include(R"(%include\s+["'<]([^"'>]+)["'>])", std::regex::icase);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        std::smatch match;
        if (lines[i].macro || lines[i].kind != Kind::Preprocessor || lines[i].word != "%include" || !std::regex_search(text[i], match, include)) continue; // the name: from the text (masked in the code)
        const std::optional<std::filesystem::path> path = include_path_(match[1].str(), from, checked);
        std::error_code error;
        if (!path || !seen.insert(std::filesystem::weakly_canonical(*path, error)).second) continue;
        try {
            const xstyle::SourceFile file(*path, path->string(), xstyle::Language::Asm);
            if (file.isGas()) continue;
            const std::vector<AsmLine> sub = parse_(file);
            included_(sub, file.getLines(), *path, checked, seen, into);
            into.constants = constants_(sub, into.constants);
            for (auto &[macro, body]: macros_(sub))
                into.macros[macro] = std::move(body);
        } catch (const std::exception&) { // not readable: what it defines stays unknown
            continue;
        }
    }
}

} // namespace end
