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
#include <algorithm>
#include <cctype>
#include <regex>

/* tools */
_hot static bool in_body_(const std::vector<xstyle::Brace>& braces, const std::vector<std::size_t>& open) // inside a function or a lambda
{
    return std::any_of(open.begin(), open.end(), [&braces](const std::size_t b) {return braces[b].kind == xstyle::Scope::Function || braces[b].kind == xstyle::Scope::Lambda;});
}

// The braces open at a point of the file and the text read since the last declaration
struct ScopeWalk {
    std::vector<std::size_t> stack; // open braces
    std::vector<std::size_t> savedParen; // paren depth of the parent of each open brace
    std::string header;
    std::size_t headerLine = NO_INDEX;
    std::size_t paren = 0;
    xstyle::Scope lastClosed = xstyle::Scope::Global;

    _hot inline void restart(void) {this->header.clear(); this->headerLine = NO_INDEX;}; // next declaration
};

// A class / struct head: the parentheses of a template list, of alignas or of the base list are not the ones of a function
_hot static bool class_head_(const std::string& header)
{
    static const std::regex aligned(R"(\balignas\s*\((?:[^()]|\([^()]*\))*\))");
    static const std::regex arguments(R"(<[^<>]*>)");
    static const std::regex bases(R"((^|[^:]):([^:]|$))");
    std::string head = std::regex_replace(header, aligned, "");
    std::string previous;
    std::smatch match;

    while (head != previous) {
        previous = head;
        head = std::regex_replace(head, arguments, "");
    }
    if (std::regex_search(head, match, bases)) head.resize(static_cast<std::size_t>(match.position(0)) + static_cast<std::size_t>(match.length(1)));
    return head.find('(') == std::string::npos;
}

// What is opened, from the text before the brace
_hot static void kind_(xstyle::Brace& brace, const xstyle::Scope parent, const bool inBody, const xstyle::Scope lastClosed)
{
    static const std::regex control(R"(^(?:else\s+)?(?:if|for|while|switch|catch)\b|^(?:else|do|try)$)");
    static const std::regex lambda(R"(\[[^\[\]]*\]\s*(?:\([^{}]*\))?\s*(?:mutable|constexpr|noexcept|->[^{}]*|\s)*$)");
    // after the parameters: the qualifiers, a trailing return / requires, and the attributes written after them ([[...]], _lifetimebound of libutils)
    static const std::regex function(R"(\)\s*(?:const|noexcept(?:\([^()]*\))?|override|final|mutable|volatile|&&|&|try|->[^{};]*|requires[^{};]*|\[\[[^\]]*\]\]|_lifetimebound|\s)*$)");
    static const std::regex classHead(R"(\b(class|struct|union)\s+(?:\[\[[^\]]*\]\]\s*|alignas\s*\((?:[^()]|\([^()]*\))*\)\s*|_\w+(?:\([^)]*\))?\s+)*(\w+))");
    static const std::regex namespaceHead(R"(\bnamespace\b\s*([\w:]*))");
    static const std::regex enumHead(R"(\benum\b)");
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
    } else if (std::regex_search(brace.header, classHead) && class_head_(brace.header)) {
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
}

_hot static void open_(std::vector<xstyle::Brace>& braces, ScopeWalk& walk, const std::size_t line, const std::size_t column)
{
    static const std::regex staticWord(R"(\bstatic\b)");
    xstyle::Brace brace;

    brace.openLine = line;
    brace.openColumn = column;
    brace.headerLine = walk.headerLine == NO_INDEX ? line : walk.headerLine;
    brace.header = xstyle::trim(walk.header);
    brace.parent = walk.stack.empty() ? NO_INDEX : walk.stack.back();
    brace.isStatic = std::regex_search(brace.header, staticWord);
    kind_(brace, walk.stack.empty() ? xstyle::Scope::Global : braces[walk.stack.back()].kind, in_body_(braces, walk.stack), walk.lastClosed);

    braces.push_back(brace);
    walk.stack.push_back(braces.size() - 1);
    walk.savedParen.push_back(walk.paren);
    walk.paren = 0;
    walk.restart();
}

_hot static void close_(std::vector<xstyle::Brace>& braces, ScopeWalk& walk, const std::size_t line, const std::size_t column)
{
    if (!walk.stack.empty()) {
        xstyle::Brace& brace = braces[walk.stack.back()];
        brace.closeLine = line;
        brace.closeColumn = column;
        walk.lastClosed = brace.kind;
        walk.stack.pop_back();
        walk.paren = walk.savedParen.back();
        walk.savedParen.pop_back();
    }
    walk.restart();
}

/* scopes */
_hot void xstyle::SourceFile::scopes_(void)
{
    ScopeWalk walk;
    bool continuation = false; // preprocessor line continued by a '\'

    for (std::size_t i = 0; i < this->_code.size(); ++i) {
        const std::string& code = this->_code[i];
        xstyle::LineInfo& info = this->_info[i];
        info.brace = walk.stack.empty() ? NO_INDEX : walk.stack.back();
        info.parenDepth = walk.paren;
        info.inFunction = in_body_(this->_braces, walk.stack);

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
                ++walk.paren;
            } else if (c == ')') {
                if (walk.paren > 0) --walk.paren;
            } else if (c == ';' && walk.paren == 0) {
                walk.restart();
                continue;
            } else if (c == ':' && walk.paren == 0 && (xstyle::trim(walk.header) == "public" || xstyle::trim(walk.header) == "private" || xstyle::trim(walk.header) == "protected")) {
                // Access specifier: not part of the next declaration
                walk.restart();
                continue;
            } else if (c == '{' && walk.paren > 0 && j + 1 < code.size() && code[j + 1] == '}') {
                walk.header += "{}"; // = {} default argument: the header of the function goes on
                ++j;
                continue;
            } else if (c == '{') {
                open_(this->_braces, walk, i, j);
                continue;
            } else if (c == '}') {
                close_(this->_braces, walk, i, j);
                continue;
            }
            if (!std::isspace(static_cast<unsigned char>(c)) && walk.headerLine == NO_INDEX) walk.headerLine = i;
            if (walk.headerLine != NO_INDEX) walk.header += c;
        }
        if (walk.headerLine != NO_INDEX) walk.header += ' ';
    }
}
