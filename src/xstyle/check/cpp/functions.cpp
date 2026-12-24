/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file functions.cpp

File Description:
##  C++: functions (parameters, this->, ignored results, casts)
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/cpp/Cpp.hpp"
#include "xstyle/project/Project.hpp"
#include "xstyle/Tools.hpp"
#include <unordered_set>
#include <cctype>
#include <regex>
#include <set>

namespace xstyle::check::cxx { // namespace start

_hot static bool in_function_(const xstyle::SourceFile& file, const std::size_t line, std::size_t& function)
{
    // Walk the enclosing braces up to the function
    std::size_t b = file.getInfo()[line].brace;
    while (b != NO_INDEX) {
        const xstyle::Brace& brace = file.getBraces()[b];
        if (brace.kind == xstyle::Scope::Function) {
            function = b;
            return true;
        }
        b = brace.parent;
    }
    return false;
}

_hot static bool member_function_(const xstyle::SourceFile& file, const std::size_t function)
{
    // Defined in a class, or out of line with a qualified name (Class::method)
    const xstyle::Brace& brace = file.getBraces()[function];
    if (brace.parent != NO_INDEX) {
        const xstyle::Scope parent = file.getBraces()[brace.parent].kind;
        if (parent == xstyle::Scope::Class || parent == xstyle::Scope::Struct) return true;
    }
    // The name only: a :: of the return type (std::string name_(void)) qualifies nothing
    static const std::regex qualified(R"(::\s*(?:~?\w+|operator\b[^(]*)\s*$)");
    const std::size_t open = brace.header.find('(');
    return open != std::string::npos && std::regex_search(brace.header.substr(0, open), qualified);
}

// Names known from the whole project and from this file alone
_hot static bool known_(const std::unordered_set<std::string>& project, const std::unordered_set<std::string>& local, const std::string& name)
{
    return project.contains(name) || local.contains(name);
}

// No this in this body: static (here or in its class), friend, or a free function (unqualified or qualified by a namespace)
_hot static bool without_this_(const xstyle::SourceFile& file, const std::size_t function, const xstyle::ProjectInfo& project, const xstyle::ProjectInfo& local)
{
    static const std::regex friendWord(R"(\bfriend\b)");
    // <return type> [Qualifier::]name, not the rest of a constructor init list
    static const std::regex definition(R"(^[^,:].*[\s*&>]((?:\w+(?:<[^<>]*>)?::)*)(\w+)\s*$)");
    static const std::regex arguments(R"(<[^<>]*>)");
    const xstyle::Brace& brace = file.getBraces()[function];
    std::smatch match;

    if (brace.isStatic || std::regex_search(brace.header, friendWord)) return true;
    const xstyle::Scope parent = brace.parent == NO_INDEX ? xstyle::Scope::Global : file.getBraces()[brace.parent].kind;
    if (parent == xstyle::Scope::Class || parent == xstyle::Scope::Struct) return false;
    const std::size_t open = brace.header.find('(');
    if (open == std::string::npos) return false;
    std::string head = brace.header.substr(0, open);
    const std::size_t conversion = head.find("operator");
    if (conversion != std::string::npos) head.resize(conversion + 8); // operator bool: bool is not the name
    if (!std::regex_search(head, match, definition)) return false; // constructor, destructor, conversion operator
    std::string qualifier = std::regex_replace(match[1].str(), arguments, "");
    if (qualifier.empty()) return true;
    qualifier.resize(qualifier.size() - 2);
    const std::string owner = qualifier.substr(qualifier.rfind(':') + 1); // npos + 1 = 0: no :: left
    if (known_(project.namespaces, local.namespaces, owner) && !known_(project.classes, local.classes, owner)) return true;
    return known_(project.staticMethods, local.staticMethods, owner + "::" + match[2].str());
}

// The function bodies of the file that have no this
_hot static std::set<std::size_t> bodies_without_this_(const xstyle::SourceFile& file, const xstyle::ProjectInfo& project)
{
    xstyle::ProjectInfo local;
    std::set<std::size_t> bodies;

    xstyle::scan_scopes(file, local);
    for (std::size_t b = 0; b < file.getBraces().size(); ++b)
        if (file.getBraces()[b].kind == xstyle::Scope::Function && without_this_(file, b, project, local)) bodies.insert(b);
    return bodies;
}

// Free functions defined in the file (static helpers name_ are called without this->), and local lambdas named name_
_hot static std::set<std::string> free_functions_(const xstyle::SourceFile& file, const xstyle::ProjectInfo& project)
{
    static const std::regex functionName(R"((\w+)\s*\()");
    static const std::regex lambdaName(R"(\b([a-z]\w*_)\s*=\s*\[)");
    const std::vector<xstyle::Brace>& braces = file.getBraces();
    std::set<std::string> freeFunctions;

    for (const std::string& line: file.getCode())
        for (std::sregex_iterator it(line.begin(), line.end(), lambdaName); it != std::sregex_iterator(); ++it)
            freeFunctions.insert((*it)[1].str());
    for (const xstyle::Brace& brace: braces) {
        if (brace.kind != xstyle::Scope::Function || (brace.parent != NO_INDEX && braces[brace.parent].kind != xstyle::Scope::Namespace)) continue;
        for (std::sregex_iterator it(brace.header.begin(), brace.header.end(), functionName); it != std::sregex_iterator(); ++it) {
            if (project.attributeMacros.contains((*it)[1].str())) continue;
            freeFunctions.insert((*it)[1].str());
            break;
        }
    }
    return freeFunctions;
}

// f() -> f(void) for declarations / definitions (constructors, destructors, operators and calls excepted)
_hot static void void_param_(const xstyle::SourceFile& file, const std::size_t i, xstyle::check::Issues& issues)
{
    static const std::regex emptyParams(R"(\(\s*\)\s*(?:const|noexcept|override|final|volatile|&|\s)*(?:=\s*(?:0|default|delete)\s*)?(?:;|\{|:|->|$))");
    static const std::regex prefixNoise(R"(\[\[[^\]]*\]\]|\b_\w+(?:\([^()]*\))?|\b(?:inline|static|virtual|explicit|constexpr|consteval|constinit|friend|extern)\b|template\s*<[^>]*>)");
    static const std::regex emptyParens(R"(\(\s*\))");
    const std::string& line = file.getCode()[i];
    std::smatch match;

    if (!std::regex_search(line, emptyParens) || !std::regex_search(line, match, emptyParams)) return;
    // Name: the qualified identifier right before the parentheses
    const std::size_t open = xstyle::start_of(match);
    std::size_t start = open;
    while (start > 0 && xstyle::is_space(line[start - 1])) --start;
    const std::size_t nameEnd = start;
    while (start > 0 && (xstyle::is_word(line[start - 1]) || line[start - 1] == ':' || line[start - 1] == '~')) --start;
    const std::string prefix = xstyle::trim(std::regex_replace(line.substr(0, start), prefixNoise, " "));
    const std::string name = line.substr(start, nameEnd - start);
    const std::size_t scope = name.rfind("::");
    const std::string last = scope == std::string::npos ? name : name.substr(scope + 2);
    const std::string outer = scope == std::string::npos ? "" : name.substr(0, scope);
    const std::string owner = outer.substr(outer.rfind(':') + 1); // npos + 1 = 0: no :: left
    const bool typeLike = !prefix.empty() && (xstyle::is_word(prefix.back()) || prefix.back() == '>' || prefix.back() == '*' || prefix.back() == '&')
        && !prefix.ends_with("->") && !prefix.ends_with(".") && prefix.find('{') == std::string::npos
        && prefix.find('=') == std::string::npos && prefix.find('(') == std::string::npos && !prefix.ends_with("return") && !prefix.ends_with("new")
        && !prefix.ends_with("else") && !prefix.ends_with("throw") && !prefix.ends_with("delete") && !prefix.ends_with("case");
    if (name.empty() || !typeLike || last.starts_with("~") || last == owner || name.find("operator") != std::string::npos) return;
    issues.add(file, i, open, "CPP-VOID-PARAM", "Empty parameter list of " + name, "",
        xstyle::check::replace_line(i, file.getLines()[i].substr(0, open + 1) + "void" + file.getLines()[i].substr(line.find(')', open))));
}

// The code of a line in a member function body
struct Segment {
    std::size_t start;
    std::size_t end;
    bool member; // the body is a member function (calls of name_() need this-> too)
};

// The bodies started on a previous line, then the bodies opened on this line
_hot static std::vector<Segment> segments_(const xstyle::SourceFile& file, const std::size_t i, const std::set<std::size_t>& withoutThis)
{
    const std::vector<xstyle::Brace>& braces = file.getBraces();
    const bool inFunction = file.getInfo()[i].inFunction;
    const std::size_t size = file.getCode()[i].size();
    std::vector<Segment> segments;
    std::size_t function = NO_INDEX;

    if (inFunction && in_function_(file, i, function) && !withoutThis.contains(function)) segments.push_back({0, size, member_function_(file, function)});
    for (std::size_t b = 0; b < braces.size() && !inFunction; ++b) {
        if (braces[b].openLine != i || braces[b].kind != xstyle::Scope::Function || withoutThis.contains(b)) continue;
        segments.push_back({braces[b].openColumn + 1, braces[b].closeLine == i ? braces[b].closeColumn : size, member_function_(file, b)});
    }
    return segments;
}

// Columns of the members (_name) and of the calls of private methods (name_()) of a segment
_hot static void accesses_(const std::string& line, const Segment& part, const xstyle::ProjectInfo& project, const std::set<std::string>& freeFunctions,
    std::set<std::size_t>& positions)
{
    static const std::regex member(R"((^|[^\w.>:])(_[a-z][A-Za-z0-9_]*)\b)");
    static const std::regex privateCall(R"((^|[^\w.>:~])([a-z]\w*_)\s*\()");
    const std::string segment = std::string(part.start, ' ') + line.substr(part.start, part.end - part.start);

    if (segment.find('_') == std::string::npos) return;
    for (std::sregex_iterator it(segment.begin(), segment.end(), member); it != std::sregex_iterator(); ++it) {
        const std::size_t pos = xstyle::start_of(*it, 2);
        std::size_t next = pos + xstyle::length_of(*it, 2);
        while (next < line.size() && xstyle::is_space(line[next])) ++next;
        if ((next < line.size() && line[next] == '(') || project.attributeMacros.contains((*it)[2].str())) continue; // attribute macro
        positions.insert(pos);
    }
    if (!part.member) return;
    for (std::sregex_iterator it(segment.begin(), segment.end(), privateCall); it != std::sregex_iterator(); ++it)
        if (!freeFunctions.contains((*it)[2].str()) && !project.helpers.contains((*it)[2].str()) && !project.attributeMacros.contains((*it)[2].str()))
            positions.insert(xstyle::start_of(*it, 2));
}

// this-> on every member access
_hot static void this_access_(const xstyle::SourceFile& file, const std::size_t i, const xstyle::ProjectInfo& project, const std::set<std::string>& freeFunctions,
    const std::set<std::size_t>& withoutThis, xstyle::check::Issues& issues)
{
    // SLOT() / SIGNAL() of Qt stringify their argument: this-> inside would name another method
    static const std::regex stringified(R"(\b(?:SIGNAL|SLOT)\s*\()");
    const std::string& line = file.getCode()[i];
    std::set<std::size_t> positions;

    for (const Segment& segment: segments_(file, i, withoutThis))
        accesses_(line, segment, project, freeFunctions, positions);
    for (std::sregex_iterator it(line.begin(), line.end(), stringified); it != std::sregex_iterator(); ++it) {
        const std::size_t from = xstyle::start_of(*it, 0);
        std::size_t end = from + xstyle::length_of(*it, 0);
        for (int depth = 1; end < line.size() && depth > 0; ++end) {
            if (line[end] == '(') ++depth;
            else if (line[end] == ')') --depth;
        }
        std::erase_if(positions, [from, end](const std::size_t pos) {return pos >= from && pos < end;});
    }
    std::string fixed = file.getLines()[i];
    for (std::set<std::size_t>::const_reverse_iterator it = positions.rbegin(); it != positions.rend(); ++it)
        fixed.insert(*it, "this->");
    if (!positions.empty())
        issues.add(file, i, *positions.begin(), "CPP-THIS", "Member accessed without this->", "", xstyle::check::replace_line(i, fixed));
}

_hot void functions_(const xstyle::SourceFile& file, const xstyle::ProjectInfo& project, xstyle::check::Issues& issues)
{
    const bool cpp = file.getLanguage() == xstyle::Language::Cpp;
    const std::vector<xstyle::LineInfo>& info = file.getInfo();
    const std::set<std::string> freeFunctions = free_functions_(file, project);
    const std::set<std::size_t> withoutThis = cpp ? bodies_without_this_(file, project) : std::set<std::size_t>{};

    for (std::size_t i = 0; i < file.getCode().size(); ++i) {
        if (info[i].preprocessor) continue;
        if (!info[i].inFunction && info[i].parenDepth == 0) void_param_(file, i, issues);
        if (cpp) this_access_(file, i, project, freeFunctions, withoutThis, issues);
    }
}

_hot void casts_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex cast(R"(\(\s*((?:const\s+)?(?:unsigned\s+|signed\s+)?(?:long\s+long|long\s+double|char|short|int|long|float|double|bool|(?:std::)?(?:size_t|ptrdiff_t|u?int(?:8|16|32|64)_t|uintptr_t|intptr_t)|ssize_t|off_t|[A-Z]\w*(?:::\w+)*\s*\*+|(?:unsigned\s+)?(?:char|void|int)\s*\*+))\s*\)\s*(?=[\w(\-*&!~"']))");
    static const std::regex pointerSpace(R"(\s+\*)");
    static const std::unordered_set<std::string> operators = {"sizeof", "alignof", "decltype", "typeid", "alignas", "_alignas", "noexcept", "static_assert", "requires"};
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<std::string>& code = file.getCode();
    const std::vector<xstyle::LineInfo>& info = file.getInfo();

    for (std::size_t i = 0; i < code.size(); ++i) {
        if (info[i].preprocessor) continue;
        const std::string& line = code[i];
        if (line.find(')') == std::string::npos) continue;
        for (std::sregex_iterator it(line.begin(), line.end(), cast); it != std::sregex_iterator(); ++it) {
            const std::size_t open = xstyle::start_of(*it);
            if (open > 0 && (xstyle::is_word(line[open - 1]) || line[open - 1] == '>' || line[open - 1] == ']' || line[open - 1] == ')')) continue;
            if (operators.contains(previous_word_(line, open))) continue;
            std::string type = std::regex_replace((*it)[1].str(), pointerSpace, "*");
            const std::size_t close = open + xstyle::length_of(*it);

            // Operand: identifier chain with calls / subscripts, or a parenthesized expression
            std::size_t start = close;
            while (start < line.size() && xstyle::is_space(line[start])) ++start;
            std::size_t end = start;
            bool parenthesized = false;
            if (end < line.size() && line[end] == '(') {
                end = matching_(line, end);
                parenthesized = true;
                if (end != std::string::npos) ++end;
            } else {
                while (end != std::string::npos && end < line.size()) {
                    if (xstyle::is_word(line[end]) || (line[end] == ':' && end + 1 < line.size() && line[end + 1] == ':')) {
                        end += line[end] == ':' ? 2 : 1;
                    } else if (line[end] == '.' && end + 1 < line.size() && xstyle::is_word(line[end + 1])) {
                        ++end;
                    } else if (line.compare(end, 2, "->") == 0 && end + 2 < line.size() && xstyle::is_word(line[end + 2])) {
                        end += 2;
                    } else if (line[end] == '(' || line[end] == '[') {
                        end = matching_(line, end);
                        if (end != std::string::npos) ++end;
                    } else {
                        break;
                    }
                }
            }
            const bool pointerCast = type.find('*') != std::string::npos;
            if (end == std::string::npos || end == start) {
                issues.add(file, i, open, "CPP-C-CAST", "C cast (" + type + ")",
                    pointerCast ? "static_cast<" + type + "> (from void*) or reinterpret_cast<" + type + ">" : "static_cast<" + type + ">(...)");
                continue;
            }
            std::string operand = lines[i].substr(start, end - start);
            if (parenthesized) operand = operand.substr(1, operand.size() - 2);
            // A pointer cast may need reinterpret_cast: static_cast is a guess (a wrong one doesn't compile, it never runs wrong)
            xstyle::Fix fix = xstyle::check::replace_line(i, lines[i].substr(0, open) + "static_cast<" + type + ">(" + operand + ")" + lines[i].substr(end));
            fix.dangerous = pointerCast;
            issues.add(file, i, open, "CPP-C-CAST", "C cast (" + type + ")" + (pointerCast ? ", static_cast guessed (reinterpret_cast if it doesn't compile)" : ""), "", fix);
        }
    }
}

_hot void returns_(const xstyle::SourceFile& file, const xstyle::ProjectInfo& project, xstyle::check::Issues& issues)
{
    // A call alone in its statement (name(...);) of a function returning a value: its result is lost (C / C++ free functions)
    static const std::unordered_set<std::string> system = {"malloc", "calloc", "realloc", "strdup", "strndup", "fopen", "fdopen", "freopen", "open", "openat",
        "read", "write", "pread", "pwrite", "pipe", "pipe2", "fork", "dup", "dup2", "chdir", "getline", "getdelim", "fgets", "fread", "fwrite", "scanf", "fscanf",
        "sscanf", "setenv", "unsetenv", "putenv", "pthread_create", "pthread_join", "mkdir", "rmdir", "unlink", "rename", "stat", "lstat", "fstat", "opendir",
        "socket", "bind", "listen", "accept", "connect", "send", "recv", "sendto", "recvfrom", "select", "poll", "epoll_create", "epoll_create1", "epoll_ctl",
        "epoll_wait", "waitpid", "execve", "execvp", "execv", "execl", "execlp", "mmap", "munmap", "ftruncate", "lseek", "kill", "tcgetattr", "tcsetattr",
        "posix_memalign", "realpath", "getcwd", "fseek", "ftell", "ioctl", "shm_open", "sem_open", "dlopen", "dlsym", "strtol", "strtoul", "strtod", "atoi"};
    static const std::regex call(R"(^\s*(::)?((?:\w+::)*)(\w+)\s*\()");
    static const std::regex control(R"(^\s*(?:\}\s*)?(?:else\b.*|do|(?:if|for|while)\s*\(.*\))\s*$)");
    const std::vector<std::string>& code = file.getCode();
    const std::vector<xstyle::LineInfo>& info = file.getInfo();

    for (std::size_t i = 0; i < code.size(); ++i) {
        std::smatch match;
        if (!info[i].inFunction || info[i].preprocessor || info[i].parenDepth > 0 || code[i].find('(') == std::string::npos || !std::regex_search(code[i], match, call)) continue;
        const std::string qualifier = match[2].str();
        const std::string name = match[3].str();
        if (xstyle::is_constant_name(name) || qualifier.starts_with("std::") || project.voidFunctions.contains(name)) continue;
        const bool known = project.returning.contains(name) || (qualifier.empty() && system.contains(name));
        if (!known) continue;

        // The start of a statement: after ; { } : or a control header without braces
        const std::size_t previous = previous_code_(file, i);
        const std::string before = previous == NO_INDEX ? "" : rstrip_(code[previous]);
        if (!before.empty() && std::string(";{}:").find(before.back()) == std::string::npos && !std::regex_match(before, control)) continue;

        // The whole statement: the call, then only its ;
        std::string statement;
        for (std::size_t k = i; k < code.size() && k < i + 12; ++k)
            statement += code[k] + " ";
        const std::size_t open = statement.find('(', xstyle::start_of(match, 3));
        const std::size_t close = matching_(statement, open);
        if (close == std::string::npos || xstyle::trim(statement.substr(close + 1)).rfind(';', 0) != 0) continue;
        // Reported at the start of the whole call: the (void) goes before its qualifier (::, ns::)
        issues.add(file, i, code[i].find_first_not_of(" \t"), "CPP-UNCHECKED-RETURN", "Result of " + name + "() ignored",
            "use it (check the error), or write (void)" + match[1].str() + qualifier + name + "(...); to ignore it on purpose");
    }
}

} // namespace end
