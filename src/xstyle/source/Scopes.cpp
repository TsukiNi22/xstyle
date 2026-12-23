/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Scopes.cpp

File Description:
##  Braces of a C-like file: what each one opens (function, class, namespace, control...)
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/source/SourceFile.hpp"
#include "xstyle/Tools.hpp"
#include <functional>
#include <algorithm>
#include <cctype>
#include <regex>

/* tools */
_hot static bool in_body_(const std::vector<xstyle::Brace>& braces, const std::vector<std::size_t>& open) // inside a function or a lambda
{
    return std::any_of(open.begin(), open.end(), [&braces](const std::size_t b) {return braces[b].kind == xstyle::Scope::Function || braces[b].kind == xstyle::Scope::Lambda;});
}

/* scopes */
_hot void xstyle::SourceFile::scopes_(void)
{
    static const std::regex control(R"(^(?:else\s+)?(?:if|for|while|switch|catch)\b|^(?:else|do|try)$)");
    static const std::regex lambda(R"(\[[^\[\]]*\]\s*(?:\([^{}]*\))?\s*(?:mutable|constexpr|noexcept|->[^{}]*|\s)*$)");
    // after the parameters: the qualifiers, a trailing return / requires, and the attributes written after them ([[...]], _lifetimebound of libutils)
    static const std::regex function(R"(\)\s*(?:const|noexcept(?:\([^()]*\))?|override|final|mutable|volatile|&&|&|try|->[^{};]*|requires[^{};]*|\[\[[^\]]*\]\]|_lifetimebound|\s)*$)");
    static const std::regex classHead(R"(\b(class|struct|union)\s+(?:\[\[[^\]]*\]\]\s*|_\w+(?:\([^)]*\))?\s+)*(\w+))");
    static const std::regex namespaceHead(R"(\bnamespace\b\s*([\w:]*))");
    static const std::regex staticWord(R"(\bstatic\b)");
    static const std::regex enumHead(R"(\benum\b)");
    std::vector<std::size_t> stack; // open braces
    std::vector<std::size_t> savedParen; // paren depth of the parent of each open brace
    std::string header;
    std::size_t headerLine = NO_INDEX;
    std::size_t paren = 0;
    xstyle::Scope lastClosed = xstyle::Scope::Global;
    bool continuation = false; // preprocessor line continued by a '\'
    const std::function<void(void)> restart = [&]() {
        header.clear();
        headerLine = NO_INDEX;
    };

    for (std::size_t i = 0; i < this->_code.size(); ++i) {
        const std::string& code = this->_code[i];
        xstyle::LineInfo& info = this->_info[i];
        info.brace = stack.empty() ? NO_INDEX : stack.back();
        info.parenDepth = paren;
        info.inFunction = in_body_(this->_braces, stack);

        // Preprocessor directives are not part of the code structure
        std::string trimmed = xstyle::trim(code);
        if (continuation || (!trimmed.empty() && trimmed[0] == '#')) {
            info.preprocessor = true;
            continuation = !this->_lines[i].empty() && this->_lines[i].back() == '\\';
            continue;
        }

        for (std::size_t j = 0; j < code.size(); ++j) {
            const char c = code[j];
            if (c == '(') {
                ++paren;
            } else if (c == ')') {
                if (paren > 0) --paren;
            } else if (c == ';' && paren == 0) {
                restart();
                continue;
            } else if (c == ':' && paren == 0 && (xstyle::trim(header) == "public" || xstyle::trim(header) == "private" || xstyle::trim(header) == "protected")) {
                // Access specifier: not part of the next declaration
                restart();
                continue;
            } else if (c == '{' && paren > 0 && j + 1 < code.size() && code[j + 1] == '}') {
                header += "{}"; // = {} default argument: the header of the function goes on
                ++j;
                continue;
            } else if (c == '{') {
                xstyle::Brace brace;
                brace.openLine = i;
                brace.openColumn = j;
                brace.headerLine = headerLine == NO_INDEX ? i : headerLine;
                brace.header = xstyle::trim(header);
                brace.parent = stack.empty() ? NO_INDEX : stack.back();
                brace.isStatic = std::regex_search(brace.header, staticWord);

                // What is opened, from the text before the brace
                const xstyle::Scope parent = stack.empty() ? xstyle::Scope::Global : this->_braces[stack.back()].kind;
                const bool inBody = in_body_(this->_braces, stack);
                std::smatch match;
                if (brace.header.find("concept ") != std::string::npos || brace.header.starts_with("requires")) {
                    brace.kind = xstyle::Scope::Init; // requires-expression
                } else if (std::regex_search(brace.header, match, namespaceHead) && !inBody) {
                    brace.kind = xstyle::Scope::Namespace;
                    brace.name = match[1].str();
                } else if (brace.header.starts_with("extern \"") && !inBody) {
                    brace.kind = xstyle::Scope::Extern;
                } else if (std::regex_search(brace.header, enumHead) && brace.header.find('(') == std::string::npos) {
                    brace.kind = xstyle::Scope::Enum;
                } else if (std::regex_search(brace.header, classHead) && brace.header.find('(') == std::string::npos) {
                    // Last match: template<class T> class Name
                    for (std::sregex_iterator it(brace.header.begin(), brace.header.end(), classHead); it != std::sregex_iterator(); ++it) {
                        brace.kind = (*it)[1].str() == "class" ? xstyle::Scope::Class : xstyle::Scope::Struct;
                        brace.name = (*it)[2].str();
                    }
                } else if (std::regex_search(brace.header, lambda) && (inBody || brace.header.find('=') != std::string::npos)) {
                    brace.kind = xstyle::Scope::Lambda;
                } else if (inBody || parent == xstyle::Scope::Control || parent == xstyle::Scope::Block) {
                    if (std::regex_search(brace.header, control)) brace.kind = xstyle::Scope::Control;
                    else if (brace.header.empty() || brace.header.ends_with(")")) brace.kind = xstyle::Scope::Block;
                    else brace.kind = xstyle::Scope::Init;
                } else if (parent == xstyle::Scope::Init || parent == xstyle::Scope::Enum) {
                    brace.kind = xstyle::Scope::Init;
                } else if (brace.header.empty()) {
                    // Body after a constructor init list ending with a brace init (: _a{a}, _b{b})
                    brace.kind = lastClosed == xstyle::Scope::Init ? xstyle::Scope::Function : xstyle::Scope::Block;
                } else if (brace.header.find('(') != std::string::npos && std::regex_search(brace.header, function)) {
                    brace.kind = xstyle::Scope::Function;
                } else {
                    brace.kind = xstyle::Scope::Init;
                }

                this->_braces.push_back(brace);
                stack.push_back(this->_braces.size() - 1);
                savedParen.push_back(paren);
                paren = 0;
                restart();
                continue;
            } else if (c == '}') {
                if (!stack.empty()) {
                    xstyle::Brace& brace = this->_braces[stack.back()];
                    brace.closeLine = i;
                    brace.closeColumn = j;
                    lastClosed = brace.kind;
                    stack.pop_back();
                    paren = savedParen.back();
                    savedParen.pop_back();
                }
                restart();
                continue;
            }
            if (!std::isspace(static_cast<unsigned char>(c)) && headerLine == NO_INDEX) headerLine = i;
            if (headerLine != NO_INDEX) header += c;
        }
        if (headerLine != NO_INDEX) header += ' ';
    }
}
