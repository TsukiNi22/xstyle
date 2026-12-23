/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Mask.cpp

File Description:
##  Masking of a file: its code (comments and string contents blanked) and its comments, per language family
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/source/SourceFile.hpp"
#include "xstyle/Tools.hpp"
#include <algorithm>
#include <cctype>
#include <regex>

/* tools */
_hot static void comment_rest_(const std::string& line, std::string& comment, std::string& code, const std::size_t from) // the line is a comment from there on
{
    comment.replace(from, std::string::npos, line, from);
    std::fill(code.begin() + static_cast<std::ptrdiff_t>(from), code.end(), ' ');
}

/* masks */
_hot void xstyle::SourceFile::maskCLike_(void)
{
    enum class State {Normal, Block, String, Raw, Template};
    State state = State::Normal;
    char quote = '"';
    std::string rawEnd; // )delim" | "## (Rust)
    const bool rust = this->_language == xstyle::Language::Rust;
    std::size_t depth = 0; // nested block comments (Rust)

    for (std::size_t i = 0; i < this->_lines.size(); ++i) {
        const std::string& line = this->_lines[i];
        std::string& code = this->_code[i];
        std::string& comment = this->_comments[i];
        const std::size_t n = line.size();
        this->_info[i].inComment = state == State::Block;

        std::size_t j = 0;
        while (j < n) {
            const char c = line[j];
            const char next = j + 1 < n ? line[j + 1] : '\0';
            switch (state) {
                case State::Block:
                    comment[j] = c;
                    code[j] = ' ';
                    if (rust && c == '/' && next == '*') {
                        comment[j + 1] = '*';
                        code[j + 1] = ' ';
                        ++depth;
                        ++j;
                    } else if (c == '*' && next == '/') {
                        comment[j + 1] = '/';
                        code[j + 1] = ' ';
                        if (depth == 0) state = State::Normal;
                        else --depth;
                        ++j;
                    }
                    ++j;
                    break;
                case State::String:
                case State::Template:
                    if (c == '\\') {
                        code[j] = ' ';
                        if (j + 1 < n) code[j + 1] = ' ';
                        j += 2;
                        break;
                    }
                    if (c == quote) state = State::Normal;
                    else code[j] = ' ';
                    ++j;
                    break;
                case State::Raw:
                    if (line.compare(j, rawEnd.size(), rawEnd) == 0) {
                        j += rawEnd.size();
                        state = State::Normal;
                        break;
                    }
                    code[j++] = ' ';
                    break;
                default:
                    if (c == '/' && next == '/') {
                        comment_rest_(line, comment, code, j);
                        j = n;
                    } else if (c == '/' && next == '*') {
                        comment[j] = '/';
                        comment[j + 1] = '*';
                        code[j] = ' ';
                        code[j + 1] = ' ';
                        state = State::Block;
                        j += 2;
                    } else if (rust && c == 'r' && (next == '"' || next == '#') && (j == 0 || !xstyle::is_word(line[j - 1]) || line[j - 1] == 'b')) {
                        // r"..." / r#"..."# / br"..."
                        std::size_t k = j + 1;
                        while (k < n && line[k] == '#') ++k;
                        if (k >= n || line[k] != '"') {
                            ++j;
                            break;
                        }
                        rawEnd = "\"" + std::string(k - j - 1, '#');
                        state = State::Raw;
                        j = k + 1;
                    } else if (rust && c == '\'') {
                        // 'x' / '\n' is a char, 'a (lifetime / label) is not
                        if (next == '\\' || (j + 2 < n && line[j + 2] == '\'')) {
                            quote = c;
                            state = State::String;
                        }
                        ++j;
                    } else if (c == 'R' && next == '"' && (j == 0 || !xstyle::is_word(line[j - 1]) || line[j - 1] == '8' || line[j - 1] == 'u' || line[j - 1] == 'L' || line[j - 1] == 'U')) {
                        std::size_t open = line.find('(', j + 2);
                        if (open == std::string::npos) {
                            j += 2;
                            break;
                        }
                        rawEnd = ")" + line.substr(j + 2, open - j - 2) + "\"";
                        state = State::Raw;
                        j = open + 1;
                    } else if (c == '"' || (c == '`' && this->_language == xstyle::Language::JavaScript)) {
                        quote = c;
                        state = c == '`' ? State::Template : State::String;
                        ++j;
                    } else if (c == '\'') {
                        // Digit separator (1'000'000) is not a char literal
                        if (j > 0 && std::isxdigit(static_cast<unsigned char>(line[j - 1])) && std::isxdigit(static_cast<unsigned char>(next))
                            && std::isdigit(static_cast<unsigned char>(line[j - 1]))) {
                            ++j;
                            break;
                        }
                        quote = c;
                        state = State::String;
                        ++j;
                    } else {
                        ++j;
                    }
                    break;
            }
        }

        // A plain string / char never continues on the next line (unless escaped): recover
        if (state == State::String && !(rust && quote == '"') && (n == 0 || line[n - 1] != '\\')) state = State::Normal;
    }
}

_hot void xstyle::SourceFile::maskHash_(void)
{
    const bool python = this->_language == xstyle::Language::Python;
    const bool shell = this->_language == xstyle::Language::Shell;
    const bool multiLine = shell || this->_language == xstyle::Language::CMake;
    static const std::regex heredocStart(R"(<<-?\s*['"]?(\w+)['"]?)");
    bool inString = false;
    bool triple = false;
    char quote = '"';
    std::string heredoc; // delimiter of the shell here-document in progress

    for (std::size_t i = 0; i < this->_lines.size(); ++i) {
        const std::string& line = this->_lines[i];
        std::string& code = this->_code[i];
        std::string& comment = this->_comments[i];
        const std::size_t n = line.size();
        this->_info[i].inComment = false;

        // Here-document body: data, not code (up to the delimiter alone on its line)
        if (!heredoc.empty()) {
            if (xstyle::trim(line) == heredoc) heredoc.clear();
            else code = std::string(n, ' ');
            continue;
        }

        std::size_t j = 0;
        while (j < n) {
            const char c = line[j];
            if (inString) {
                if (c == '\\' && !(shell && quote == '\'')) {
                    code[j] = ' ';
                    if (j + 1 < n) code[j + 1] = ' ';
                    j += 2;
                    continue;
                }
                if (c == quote && (!triple || line.compare(j, 3, std::string(3, quote)) == 0)) {
                    inString = false;
                    j += triple ? 3 : 1;
                    continue;
                }
                code[j++] = ' ';
                continue;
            }
            if (c == '#' && (!shell || j == 0 || std::isspace(static_cast<unsigned char>(line[j - 1])) || line[j - 1] == ';')) {
                comment_rest_(line, comment, code, j);
                break;
            }
            if (c == '"' || c == '\'') {
                quote = c;
                inString = true;
                triple = python && line.compare(j, 3, std::string(3, c)) == 0;
                j += triple ? 3 : 1;
                continue;
            }
            ++j;
        }

        // Only the shell / cmake strings and the python triple quotes continue on the next line
        if (inString && !triple && !multiLine) inString = false;
        std::smatch match;
        if (shell && !inString && std::regex_search(code, match, heredocStart)) heredoc = match[1].str();
    }
}

_hot void xstyle::SourceFile::maskLua_(void)
{
    bool block = false;

    for (std::size_t i = 0; i < this->_lines.size(); ++i) {
        const std::string& line = this->_lines[i];
        std::string& code = this->_code[i];
        std::string& comment = this->_comments[i];
        const std::size_t n = line.size();
        this->_info[i].inComment = block;

        std::size_t j = 0;
        while (j < n) {
            if (block) {
                comment[j] = line[j];
                code[j] = ' ';
                if (line.compare(j, 2, "]]") == 0) {
                    comment[j + 1] = line[j + 1];
                    code[j + 1] = ' ';
                    block = false;
                    ++j;
                }
                ++j;
                continue;
            }
            if (line.compare(j, 4, "--[[") == 0) {
                block = true;
                continue;
            }
            if (line.compare(j, 2, "--") == 0) {
                comment_rest_(line, comment, code, j);
                break;
            }
            if (line[j] == '"' || line[j] == '\'') {
                const char quote = line[j++];
                while (j < n && line[j] != quote) {
                    if (line[j] == '\\' && j + 1 < n) code[j++] = ' ';
                    code[j++] = ' ';
                }
            }
            ++j;
        }
    }
}

_hot void xstyle::SourceFile::maskAsm_(void)
{
    // NASM: ; to the end of the line, strings in ' " ` (a GAS file: # to the end of the line)
    static const std::regex gasLine(R"(%(?:[re]?(?:ax|bx|cx|dx|si|di|sp|bp)|r(?:[89]|1[0-5])[dwb]?|[abcd][lh])\b|^\s*\.(?:globl|global|text|data|section|intel_syntax|att_syntax|type|size)\b)");
    this->_gas = std::any_of(this->_lines.begin(), this->_lines.end(), [](const std::string& line) {return std::regex_search(line, gasLine);});
    const char mark = this->_gas ? '#' : ';';

    for (std::size_t i = 0; i < this->_lines.size(); ++i) {
        const std::string& line = this->_lines[i];
        std::string& code = this->_code[i];
        std::string& comment = this->_comments[i];
        char quote = '\0';
        for (std::size_t j = 0; j < line.size(); ++j) {
            const char c = line[j];
            if (quote != '\0') {
                if (c == quote) quote = '\0';
                else code[j] = ' ';
                continue;
            }
            if (c == '"' || c == '\'' || c == '`') {
                quote = c;
                continue;
            }
            if (c != mark) continue;
            comment_rest_(line, comment, code, j);
            break;
        }
    }
}
