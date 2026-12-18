/**************************************************************\
Edition:
##  @date 13/11/2026 by @author Tsukini

File Name:
##  @file asm.cpp

File Description:
##  Rules of the assembly (NASM, x86-64): layout, names, declarations,
##  functions (ABI, stack frame and alignment, fall through, unreachable code), syscalls.
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/Checks.hpp"
#include "xstyle/Tools.hpp"
#include <unordered_map>
#include <unordered_set>
#include <filesystem>
#include <functional>
#include <algorithm>
#include <optional>
#include <charconv>
#include <numeric>
#include <cctype>
#include <deque>
#include <regex>
#include <map>
#include <set>

// What a line holds
enum class Kind {
    Blank,
    Comment, // comment only
    Section,
    Directive, // global / extern / bits / default / align...
    Preprocessor, // %define / %macro / %if...
    Data, // db / resb / equ / times (with or without its label)
    Code, // a label and / or an instruction
};

// A line of the file, parsed from its masked code
struct AsmLine {
    Kind kind = Kind::Blank;
    std::string label; // label of the line (name: / name db ...), empty if none
    std::size_t labelColumn = 0;
    std::string mnemonic; // instruction (lower case), prefix rep / lock skipped
    std::size_t mnemonicColumn = 0;
    std::vector<std::string> operands;
    std::string word; // first word of a directive / preprocessor line (lower case)
    std::string argument; // rest of a directive line (trimmed)
    bool comment = false; // has a trailing comment after the code
    std::size_t codeEnd = 0; // end of the code (trailing spaces excluded)
    std::size_t commentColumn = 0;
    bool macro = false; // in a %macro ... %endmacro (both lines included)
};

// A function: a code label (not a local one, not a jump label) up to the next one
struct AsmFunction {
    std::string name;
    std::size_t start = 0; // line of its label
    std::size_t end = 0; // first line after it
    bool global = false;
};

// Values of the constants of the file (equ / %define / %assign)
using Constants = std::unordered_map<std::string, long>;

// Macros of the file and of its %include files: name (lower case) -> its instruction lines
using Macros = std::unordered_map<std::string, std::vector<AsmLine>>;

// What the %include files of a file give (their own %include followed too)
struct Included {
    Constants constants;
    Macros macros;
};

// A callee-saved register at a point of a function: its entry value, changed, or not known
enum class Saved {
    Kept,
    Changed,
    Unknown,
};

// The stack at a point of a function, from its entry
struct StackState {
    std::optional<long> depth; // bytes pushed / reserved since the entry (push: +8), none when not known
    std::optional<long> misalign; // rsp mod 16 (a call needs 0), none when not known
    std::optional<long> frameDepth; // depth copied in rbp by mov rbp, rsp, none if rbp holds no frame
    std::optional<long> frameMisalign;
    std::map<long, std::string> slots; // depth -> callee-saved register whose entry value was pushed there ("": another value)
    std::map<std::string, Saved> saved; // rbx, rbp, r12-r15
    std::map<std::string, std::size_t> changed; // line of the change of a register not restored
    std::set<std::string> stored; // callee-saved registers saved with a mov [rsp / rbp ...], reg
    bool operator==(const StackState& other) const = default;
};

// A problem found by the stack analysis
struct StackFinding {
    std::size_t line;
    std::string code;
    std::string message;
    std::string hint;
    std::vector<std::string> through; // global aliases of the label the path starts from (exit0), empty from the entry of the function
};

/* tools */
_hot static std::string lower_(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
    return s;
}

_hot static std::string family_(const std::string& operand) // 64-bit register of a general register (eax -> rax), empty if not one
{
    static const std::unordered_map<std::string, std::string> families = [] {
        std::unordered_map<std::string, std::string> map;
        const std::vector<std::pair<std::string, std::vector<std::string>>> legacy = {
            {"rax", {"eax", "ax", "al", "ah"}}, {"rbx", {"ebx", "bx", "bl", "bh"}}, {"rcx", {"ecx", "cx", "cl", "ch"}}, {"rdx", {"edx", "dx", "dl", "dh"}},
            {"rsi", {"esi", "si", "sil"}}, {"rdi", {"edi", "di", "dil"}}, {"rbp", {"ebp", "bp", "bpl"}}, {"rsp", {"esp", "sp", "spl"}}};
        for (const auto &[full, parts]: legacy) {
            map[full] = full;
            for (const std::string& part: parts)
                map[part] = full;
        }
        for (int n = 8; n <= 15; ++n) {
            const std::string full = "r" + std::to_string(n);
            for (const std::string& suffix: {"", "d", "w", "b", "l"})
                map[full + suffix] = full;
        }
        return map;
    }();
    const std::string key = lower_(xstyle::trim(operand));
    return families.contains(key) ? families.at(key) : "";
}

_hot static bool register_name_(const std::string& word) // any register (general, segment, vector, rip...)
{
    static const std::regex other(R"(^(?:[xyz]mm[0-9]+|k[0-7]|st[0-7]?|mm[0-7]|[c-gs]s|rip|eip|ip|cr[0-8]|dr[0-7])$)");
    return !family_(word).empty() || std::regex_match(lower_(word), other);
}

_hot static std::vector<std::string> registers_in_(const std::string& operand) // general registers read through an operand ([rdi + 8] -> rdi)
{
    static const std::regex word(R"([A-Za-z_]\w*)");
    std::vector<std::string> found;
    for (std::sregex_iterator it(operand.begin(), operand.end(), word); it != std::sregex_iterator(); ++it) {
        const std::string family = family_((*it)[0].str());
        if (!family.empty()) found.push_back(family);
    }
    return found;
}

_hot static bool snake_(const std::string& name) // snake_case, leading / trailing _ included (_index, name_)
{
    static const std::regex snake(R"(^_*[a-z][a-z0-9_]*$)");
    return std::regex_match(name, snake);
}

_hot static bool upper_snake_(const std::string& name) // UPPER_SNAKE, leading / trailing _ included (_INDEX, NAME_)
{
    static const std::regex upper(R"(^_*[A-Z][A-Z0-9_]*$)");
    return std::regex_match(name, upper);
}

_hot static std::string to_snake_(const std::string& name)
{
    std::string snake;
    for (std::size_t i = 0; i < name.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        if (std::isupper(c) && i > 0 && std::islower(static_cast<unsigned char>(name[i - 1]))) snake += '_';
        snake += static_cast<char>(std::tolower(c));
    }
    return snake;
}

_hot static bool jump_(const std::string& mnemonic)
{
    return (mnemonic.starts_with("j") && mnemonic != "jmp") || mnemonic == "jmp" || mnemonic.starts_with("loop");
}

_hot static bool terminal_(const std::string& mnemonic) // never continues to the next line
{
    static const std::unordered_set<std::string> words = {"ret", "retn", "retf", "retq", "iret", "iretd", "iretq", "jmp", "hlt", "ud2", "sysret", "sysexit"};
    return words.contains(mnemonic);
}

_hot static bool return_(const std::string& mnemonic) // back to the caller
{
    return mnemonic == "ret" || mnemonic == "retn" || mnemonic == "retq";
}

_hot static bool writes_(const std::string& mnemonic) // writes its first operand
{
    static const std::unordered_set<std::string> words = {"mov", "movzx", "movsx", "movsxd", "movabs", "movd", "movq", "lea", "pop", "add", "sub", "adc", "sbb",
        "and", "or", "xor", "not", "neg", "inc", "dec", "shl", "shr", "sal", "sar", "rol", "ror", "rcl", "rcr", "shld", "shrd", "shlx", "shrx", "sarx", "rorx",
        "imul", "xchg", "xadd", "bswap", "popcnt", "lzcnt", "tzcnt", "bsf", "bsr", "andn", "blsi", "blsr", "blsmsk", "bzhi", "pdep", "pext", "crc32", "mulx",
        "cmpxchg", "rdrand", "rdseed", "pextrb", "pextrw", "pextrd", "pextrq", "movmskps", "movmskpd", "pmovmskb", "cvtsd2si", "cvttsd2si", "cvtss2si",
        "cvttss2si", "btc", "btr", "bts", "in", "adcx", "adox"};
    return words.contains(mnemonic) || mnemonic.starts_with("cmov") || mnemonic.starts_with("set");
}

_hot static std::string syscall_name_(const long number) // x86-64 Linux
{
    static const std::map<long, std::string> names = {
        {0, "read"}, {1, "write"}, {2, "open"}, {3, "close"}, {4, "stat"}, {5, "fstat"}, {6, "lstat"}, {7, "poll"}, {8, "lseek"}, {9, "mmap"}, {10, "mprotect"},
        {11, "munmap"}, {12, "brk"}, {13, "rt_sigaction"}, {14, "rt_sigprocmask"}, {15, "rt_sigreturn"}, {16, "ioctl"}, {17, "pread64"}, {18, "pwrite64"},
        {19, "readv"}, {20, "writev"}, {21, "access"}, {22, "pipe"}, {23, "select"}, {24, "sched_yield"}, {25, "mremap"}, {26, "msync"}, {27, "mincore"},
        {28, "madvise"}, {29, "shmget"}, {30, "shmat"}, {31, "shmctl"}, {32, "dup"}, {33, "dup2"}, {34, "pause"}, {35, "nanosleep"}, {36, "getitimer"},
        {37, "alarm"}, {38, "setitimer"}, {39, "getpid"}, {40, "sendfile"}, {41, "socket"}, {42, "connect"}, {43, "accept"}, {44, "sendto"}, {45, "recvfrom"},
        {46, "sendmsg"}, {47, "recvmsg"}, {48, "shutdown"}, {49, "bind"}, {50, "listen"}, {51, "getsockname"}, {52, "getpeername"}, {53, "socketpair"},
        {54, "setsockopt"}, {55, "getsockopt"}, {56, "clone"}, {57, "fork"}, {58, "vfork"}, {59, "execve"}, {60, "exit"}, {61, "wait4"}, {62, "kill"},
        {63, "uname"}, {72, "fcntl"}, {73, "flock"}, {74, "fsync"}, {76, "truncate"}, {77, "ftruncate"}, {78, "getdents"}, {79, "getcwd"}, {80, "chdir"},
        {81, "fchdir"}, {82, "rename"}, {83, "mkdir"}, {84, "rmdir"}, {85, "creat"}, {86, "link"}, {87, "unlink"}, {88, "symlink"}, {89, "readlink"},
        {90, "chmod"}, {91, "fchmod"}, {92, "chown"}, {95, "umask"}, {96, "gettimeofday"}, {97, "getrlimit"}, {102, "getuid"}, {104, "getgid"}, {105, "setuid"},
        {106, "setgid"}, {107, "geteuid"}, {108, "getegid"}, {110, "getppid"}, {186, "gettid"}, {201, "time"}, {202, "futex"}, {217, "getdents64"},
        {228, "clock_gettime"}, {230, "clock_nanosleep"}, {231, "exit_group"}, {257, "openat"}, {262, "newfstatat"}, {293, "pipe2"}, {318, "getrandom"},
        {319, "memfd_create"}, {322, "execveat"}};
    return names.contains(number) ? names.at(number) : "";
}

_hot static bool number_(const std::string& text, long& value) // 12, 0x1F, 1Fh, 0b101, 101b, 0o17, 17q (never throws)
{
    std::string t = lower_(xstyle::trim(text));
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

_hot static bool evaluate_(const std::string& text, std::size_t& at, const Constants& constants, long& value, const std::size_t level) // a precedence level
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

_hot static bool evaluate_(const std::string& text, const Constants& constants, long& value) // value of a constant expression (8 * 4, SIZE + 8), false if unknown
{
    std::size_t at = 0;
    if (!evaluate_(text, at, constants, value, 0)) return false;
    while (at < text.size() && std::isspace(static_cast<unsigned char>(text[at]))) ++at;
    return at == text.size();
}

_hot static std::string target_(const std::string& operand) // label of a jump / call operand (short .loop -> .loop), empty for a register or a memory operand
{
    static const std::regex label(R"(^(?:(?:short|near|far|strict|rel)\s+)*([A-Za-z_.?$@][\w.?$@#~]*)(?:\s+wrt\s+\S+)?$)", std::regex::icase);
    std::smatch match;
    const std::string text = xstyle::trim(operand);
    if (!std::regex_match(text, match, label) || register_name_(match[1].str())) return "";
    return match[1].str();
}

_hot static std::string section_name_(const AsmLine& line)
{
    return line.argument.substr(0, line.argument.find_first_of(" \t:"));
}

_hot static bool exit_syscall_(const std::vector<AsmLine>& lines, const std::size_t i, const Constants& constants)
{
    // syscall (int 0x80: 32-bit) after the mov of the exit number in rax: 60, 231 (1 for int 0x80) or a SYS_EXIT / SYS_EXIT_GROUP name
    static const std::regex names(R"(^(?:sys_?|__nr_)?exit(?:_group)?$)", std::regex::icase);
    long number = -1;
    const bool legacy = lines[i].mnemonic == "int" && lines[i].operands.size() == 1 && evaluate_(lines[i].operands[0], constants, number) && number == 0x80;
    if (lines[i].mnemonic != "syscall" && !legacy) return false;
    for (std::size_t k = i; k-- > 0 && k + 12 > i;) {
        const AsmLine& line = lines[k];
        if (line.macro) continue;
        if (!line.mnemonic.empty()) {
            if (line.mnemonic == "call" || line.mnemonic == "syscall" || jump_(line.mnemonic) || terminal_(line.mnemonic)) return false;
            if (!line.operands.empty() && family_(line.operands[0]) == "rax" && writes_(line.mnemonic)) {
                if (line.mnemonic != "mov" || line.operands.size() != 2) return false;
                const std::string value = xstyle::trim(line.operands[1]);
                if (std::regex_match(value, names)) return true;
                return evaluate_(value, constants, number) && (legacy ? number == 1 : number == 60 || number == 231);
            }
        }
        if (!line.label.empty()) return false; // another path joins here
    }
    return false;
}

_hot static bool ends_(const std::vector<AsmLine>& lines, const std::size_t i, const Constants& constants, const std::unordered_set<std::string>& noreturn)
{
    // Never goes on to the next line: ret / jmp / hlt / ud2..., the exit syscall, a call of a function that never returns
    const AsmLine& line = lines[i];
    if (terminal_(line.mnemonic)) return true;
    if (line.mnemonic == "call" && !line.operands.empty() && noreturn.contains(target_(line.operands[0]))) return true;
    return exit_syscall_(lines, i, constants);
}

/* parse */
_hot static std::vector<AsmLine> parse_(const xstyle::SourceFile& file)
{
    static const std::unordered_set<std::string> directives = {"section", "segment", "global", "extern", "bits", "default", "align", "alignb", "cpu", "org",
        "use16", "use32", "use64", "common", "static", "absolute", "struc", "endstruc", "istruc", "iend", "at"};
    static const std::unordered_set<std::string> data = {"db", "dw", "dd", "dq", "dt", "do", "dy", "dz", "resb", "resw", "resd", "resq", "rest", "reso", "resy",
        "resz", "incbin", "times", "equ"};
    static const std::unordered_set<std::string> prefixes = {"rep", "repe", "repz", "repne", "repnz", "lock"};
    static const std::regex label(R"(^\s*([A-Za-z_.?$@][\w.?$@#~]*)\s*:(?!:))");
    static const std::regex word(R"(^\s*([%A-Za-z_.?$@][\w.?$@#~]*))");
    const std::vector<std::string>& code = file.getCode();
    const std::vector<std::string>& comments = file.getComments();
    std::vector<AsmLine> lines(code.size());

    for (std::size_t i = 0; i < code.size(); ++i) {
        AsmLine& line = lines[i];
        std::string text = code[i];
        const std::size_t end = text.find_last_not_of(' ');
        line.codeEnd = end == std::string::npos ? 0 : end + 1;
        line.comment = !xstyle::is_blank(comments[i]) && line.codeEnd > 0;
        line.commentColumn = comments[i].find_first_not_of(' ');
        if (xstyle::is_blank(text)) {
            line.kind = xstyle::is_blank(comments[i]) ? Kind::Blank : Kind::Comment;
            continue;
        }
        if (xstyle::trim(text).starts_with("[")) { // [section .text] / [bits 64]
            const std::string inner = xstyle::trim(text).substr(1);
            line.word = lower_(inner.substr(0, inner.find_first_of(" ]")));
            line.argument = xstyle::trim(inner.substr(line.word.size(), inner.find(']') == std::string::npos ? std::string::npos : inner.find(']') - line.word.size()));
            line.kind = line.word == "section" || line.word == "segment" ? Kind::Section : Kind::Directive;
            continue;
        }

        std::smatch match;
        std::size_t position = 0;
        if (std::regex_search(text, match, label)) {
            line.label = match[1].str();
            line.labelColumn = static_cast<std::size_t>(match.position(1));
            position = static_cast<std::size_t>(match.position(0) + match.length(0));
            line.kind = Kind::Code;
        }
        std::string rest = text.substr(position);
        if (!std::regex_search(rest, match, word)) continue;
        std::string first = match[1].str();
        std::size_t firstColumn = position + static_cast<std::size_t>(match.position(1));
        std::string after = rest.substr(static_cast<std::size_t>(match.position(1) + match.length(1)));

        if (first.starts_with("%")) {
            line.kind = Kind::Preprocessor;
            line.word = lower_(first);
            line.argument = xstyle::trim(after);
            continue;
        }
        if (line.label.empty() && directives.contains(lower_(first))) {
            line.word = lower_(first);
            line.argument = xstyle::trim(after);
            line.kind = line.word == "section" || line.word == "segment" ? Kind::Section : Kind::Directive;
            continue;
        }
        // name db ... (a data label without its colon)
        std::smatch second;
        if (line.label.empty() && std::regex_search(after, second, word) && data.contains(lower_(second[1].str()))) {
            line.label = first;
            line.labelColumn = firstColumn;
            line.kind = Kind::Data;
            line.word = lower_(second[1].str());
            line.argument = xstyle::trim(after.substr(static_cast<std::size_t>(second.position(1) + second.length(1))));
            continue;
        }
        if (data.contains(lower_(first))) {
            line.kind = Kind::Data;
            line.word = lower_(first);
            line.argument = xstyle::trim(after);
            continue;
        }

        // Instruction (rep / lock prefix skipped)
        if (prefixes.contains(lower_(first)) && std::regex_search(after, second, word)) {
            firstColumn += static_cast<std::size_t>(match.length(1)) + static_cast<std::size_t>(second.position(1));
            first = second[1].str();
            after = after.substr(static_cast<std::size_t>(second.position(1) + second.length(1)));
        }
        line.kind = Kind::Code;
        line.mnemonic = lower_(first);
        line.mnemonicColumn = firstColumn;
        std::string current;
        int depth = 0;
        for (const char c: after) {
            if (c == '[' || c == '(') ++depth;
            if (c == ']' || c == ')') --depth;
            if (c == ',' && depth == 0) {
                line.operands.push_back(xstyle::trim(current));
                current.clear();
                continue;
            }
            current += c;
        }
        if (!xstyle::trim(current).empty()) line.operands.push_back(xstyle::trim(current));
    }

    // The lines of a macro definition (checked where the macro is used)
    bool macro = false;
    for (AsmLine& line: lines) {
        if (line.kind == Kind::Preprocessor && (line.word == "%macro" || line.word == "%imacro")) macro = true;
        line.macro = macro;
        if (line.kind == Kind::Preprocessor && line.word == "%endmacro") macro = false;
    }
    return lines;
}

_hot static Constants constants_(const std::vector<AsmLine>& lines, Constants constants) // NAME equ / %define / %assign with a known value, added to constants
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

_hot static Macros macros_(const std::vector<AsmLine>& lines) // %macro name ... %endmacro -> its instruction lines
{
    Macros macros;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].kind != Kind::Preprocessor || (lines[i].word != "%macro" && lines[i].word != "%imacro")) continue;
        const std::string name = lower_(lines[i].argument.substr(0, lines[i].argument.find_first_of(" \t")));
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

_hot static void included_(const std::vector<AsmLine>& lines, const std::vector<std::string>& text, const std::filesystem::path& from, const std::filesystem::path& checked,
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

/* checks: file */
_hot static void header_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    // The ;** header (;File Name: then ;**  name.asm) or the @file of the C one
    static const std::regex fileTag(R"(@file\s+(\S+))");
    static const std::regex fileTitle(R"(^\s*[;#]+\s*File Name\s*:)");
    static const std::regex fileValue(R"(^\s*[;#]+\*+\s+(\S+))");
    const std::vector<std::string>& lines = file.getLines();
    const std::string name = file.getPath().filename().string();

    std::size_t first = 0;
    while (first < lines.size() && xstyle::is_blank(lines[first])) ++first;
    if (first >= lines.size()) return;
    for (std::size_t i = first; i < std::min(lines.size(), first + 40); ++i) {
        std::smatch match;
        std::size_t at = i;
        bool found = std::regex_search(lines[i], match, fileTag);
        if (!found && std::regex_search(lines[i], fileTitle) && i + 1 < lines.size() && std::regex_search(lines[i + 1], match, fileValue)) {
            found = true;
            at = i + 1;
        }
        if (!found) continue;
        if (match[1].str() != name) {
            const std::size_t column = static_cast<std::size_t>(match.position(1));
            issues.push_back(xstyle::check::make_issue(file, at, column, "ASM-HEADER-FILE", "File name " + match[1].str() + " of the header in " + name, "",
                xstyle::check::replace_line(at, lines[at].substr(0, column) + name + lines[at].substr(column + static_cast<std::size_t>(match.length(1))))));
        }
        if (xstyle::trim(lines[first]).starts_with(";") || xstyle::trim(lines[first]).starts_with("#")) return;
        break;
    }
    xstyle::Issue issue = xstyle::check::make_issue(file, first, 0, "ASM-HEADER", "No file header",
        "--fix asks the banner (none / default / text) and the description, or --header none|default|<text> [--header-desc \"...\"]");
    issue.mode = xstyle::FixMode::Ask;
    issues.push_back(issue);
}

_hot static void sections_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues)
{
    // Order of the sections; a global with its label in the file, an extern used (wherever they are written)
    static const std::vector<std::string> order = {".data", ".rodata", ".bss", ".text"};
    std::size_t rank = 0;
    std::set<std::string> seen;
    std::unordered_map<std::string, std::size_t> globals;
    std::unordered_map<std::string, std::size_t> externs;
    std::unordered_set<std::string> labels;

    for (std::size_t i = 0; i < lines.size(); ++i) {
        const AsmLine& line = lines[i];
        if (!line.label.empty()) labels.insert(line.label);
        if (line.kind == Kind::Section) {
            const std::string section = section_name_(line);
            const std::vector<std::string>::const_iterator it = std::find(order.begin(), order.end(), section);
            if (it == order.end() || !seen.insert(section).second) continue;
            const std::size_t current = static_cast<std::size_t>(it - order.begin());
            if (current < rank)
                issues.push_back(xstyle::check::make_issue(file, i, 0, "ASM-SECTION-ORDER", "section " + section + " after section " + order[rank], "order: .data, .rodata, .bss, .text"));
            rank = std::max(rank, current);
            continue;
        }
        if (line.kind != Kind::Directive || (line.word != "global" && line.word != "extern")) continue;
        for (const std::string& symbol: xstyle::split(line.argument, ',')) {
            const std::string name = xstyle::trim(symbol.substr(0, symbol.find(':')));
            if (!name.empty()) (line.word == "extern" ? externs : globals)[name] = i;
        }
    }
    for (const auto &[name, line]: globals)
        if (!labels.contains(name))
            issues.push_back(xstyle::check::make_issue(file, line, 0, "ASM-SYMBOL-DECL", "global " + name + " without its label in this file", "define " + name + ": or remove the global"));
    for (const auto &[name, line]: externs) {
        bool used = false;
        const std::regex reference("(^|[^\\w.])" + name + "\\b");
        for (std::size_t i = 0; i < lines.size() && !used; ++i)
            used = i != line && std::regex_search(file.getCode()[i], reference);
        if (!used) issues.push_back(xstyle::check::make_issue(file, line, 0, "ASM-SYMBOL-DECL", "extern " + name + " never used", "remove it"));
    }
}

/* checks: data alignment */
_hot static long section_align_(const std::string& name) // alignment NASM (elf64) gives a section from its name alone (exact names only)
{
    static const std::unordered_map<std::string, long> aligns = {{".text", 16}, {".data", 4}, {".rodata", 4}, {".bss", 4}, {".tdata", 4}, {".tbss", 4},
        {".ldata", 4}, {".lrodata", 4}, {".lbss", 4}, {".preinit_array", 8}, {".init_array", 8}, {".fini_array", 8}};
    return aligns.contains(name) ? aligns.at(name) : 1;
}

_hot static std::vector<std::string> data_operands_(const std::string& argument) // operands of a db / dw ... line, split on the commas outside the strings
{
    std::vector<std::string> operands;
    std::string current;
    char quote = 0;

    for (std::size_t i = 0; i < argument.size(); ++i) {
        const char c = argument[i];
        if (quote != 0) {
            current += c;
            if (quote == '`' && c == '\\' && i + 1 < argument.size()) current += argument[++i];
            else if (c == quote) quote = 0;
            continue;
        }
        if (c == '\'' || c == '"' || c == '`') quote = c;
        if (c == ',') {
            operands.push_back(xstyle::trim(current));
            current.clear();
            continue;
        }
        current += c;
    }
    operands.push_back(xstyle::trim(current));
    return operands;
}

_hot static bool data_size_(const std::string& word, const std::string& argument, const Constants& constants, long& size, long& need, std::string& item) // bytes of a data line (db 1, 2 / resq N / times N dq 0) and the alignment its items need, false when not known
{
    static const std::unordered_map<char, std::pair<long, long>> units = {{'b', {1, 1}}, {'w', {2, 2}}, {'d', {4, 4}}, {'q', {8, 8}}, {'t', {10, 16}}, {'o', {16, 16}},
        {'y', {32, 32}}, {'z', {64, 64}}}; // size, alignment (a tword is a long double: 16)
    static const std::regex times(R"(^(.*?)\b(d[bwdqtoyz]|res[bwdqtoyz])\b(.*)$)", std::regex::icase);
    static const std::regex repeat(R"(\bdup\b)", std::regex::icase);
    std::smatch match;
    long count = 0;

    if (word == "times") {
        if (!std::regex_match(argument, match, times) || !evaluate_(match[1].str(), constants, count) || count < 0) return false;
        if (!data_size_(lower_(match[2].str()), xstyle::trim(match[3].str()), constants, size, need, item)) return false;
        size *= count;
        return true;
    }
    const bool reserve = word.starts_with("res");
    if ((reserve ? word.size() != 4 : word.size() != 2 || word[0] != 'd') || !units.contains(word.back())) return false;
    const auto [unit, alignment] = units.at(word.back());
    need = alignment;
    item = word;
    if (reserve) {
        if (!evaluate_(argument, constants, count) || count < 0) return false;
        size = count * unit;
        return true;
    }

    // One unit per operand, a string its characters padded to the unit
    size = 0;
    for (const std::string& operand: data_operands_(argument)) {
        if (operand.empty() || std::regex_search(operand, repeat)) return false;
        const char first = operand.front();
        if ((first != '\'' && first != '"' && first != '`') || operand.size() < 2 || operand.back() != first) {
            size += unit;
            continue;
        }
        long chars = 0;
        for (std::size_t k = 1; k + 1 < operand.size(); ++k, ++chars) {
            if (first != '`' || operand[k] != '\\') continue;
            ++k; // \n, \x41, \101: one byte
            if (k + 1 < operand.size() && operand[k] == 'x')
                for (int digit = 0; digit < 2 && k + 2 < operand.size() && std::isxdigit(static_cast<unsigned char>(operand[k + 1])); ++digit) ++k;
            else
                for (int digit = 0; digit < 2 && k + 2 < operand.size() && operand[k] >= '0' && operand[k] <= '7' && operand[k + 1] >= '0' && operand[k + 1] <= '7'; ++digit) ++k;
        }
        size += (chars + unit - 1) / unit * unit;
    }
    return true;
}

_hot static long ceil_power_(const long size) // smallest power of 2 >= size (3 -> 4)
{
    long power = 1;
    while (power < size) power <<= 1;
    return power;
}

_hot static bool has_string_(const std::string& argument)
{
    return argument.find_first_of("'\"`") != std::string::npos;
}

_hot static long block_need_(const AsmLine& line, const long size) // alignment keeping a reserved item of 2 to 8 bytes in one 8 bytes block (resb 3: 4), 1 for the others (a db list is an array of bytes)
{
    const bool reserve = line.word.starts_with("res") || line.word == "times";
    return reserve && size >= 2 && size <= 8 && !has_string_(line.argument) ? ceil_power_(size) : 1;
}

// A data label of a section (name: followed by its items, up to the next label)
struct DataOwner {
    std::string label;
    std::size_t line = 0;
    long size = 0;
    long need = 1; // alignment it needs: its items, a small item kept in one 8 bytes block
    bool known = true;
};

_hot static std::unordered_map<std::string, std::string> data_owners_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const Constants& constants,
    const std::unordered_map<std::string, long>& aligns, xstyle::check::Issues& issues) // the order of each section that needs no padding (label list, empty if none), the :data sizes checked
{
    static const std::regex sized(R"(^\s*([A-Za-z_.?$@][\w.?$@#~]*)\s*:\s*(?:data|object)\s+(.+?)\s*$)", std::regex::icase);
    static const std::unordered_set<std::string> neutral = {"%define", "%xdefine", "%assign", "%undef", "%macro", "%imacro", "%endmacro"};
    std::unordered_map<std::string, std::pair<std::size_t, long>> declared; // global name:data N -> its line, N
    std::unordered_map<std::string, std::vector<DataOwner>> owners;
    std::unordered_map<std::string, bool> reorderable;
    std::string current = ".text";
    DataOwner* owner = nullptr;
    bool skipping = false;

    for (std::size_t i = 0; i < lines.size(); ++i) {
        const AsmLine& line = lines[i];
        if (line.macro) continue;
        if (line.kind == Kind::Directive && line.word == "global") {
            for (const std::string& symbol: xstyle::split(line.argument, ',')) {
                std::smatch match;
                long size = 0;
                if (std::regex_match(symbol, match, sized) && evaluate_(match[2].str(), constants, size)) declared[match[1].str()] = {i, size};
            }
            continue;
        }
        if (line.kind == Kind::Section) {
            current = section_name_(line);
            owner = nullptr;
            skipping = false;
            reorderable[current] = !reorderable.contains(current); // a section opened twice: its items are not in one block
            continue;
        }
        bool& clean = reorderable.try_emplace(current, true).first->second;
        if (line.kind == Kind::Directive) {
            if (line.word == "struc" || line.word == "absolute") skipping = true;
            if (line.word == "endstruc") skipping = false;
            if (line.word == "align" || line.word == "alignb" || line.word == "istruc") {
                owner = nullptr;
                clean = false;
            }
            continue;
        }
        if (skipping) continue;
        if (line.kind == Kind::Preprocessor) {
            if (!neutral.contains(line.word)) {
                owner = nullptr;
                clean = false;
            }
            continue;
        }
        if (line.kind == Kind::Data && line.word == "equ") continue;
        if ((line.kind == Kind::Code || line.kind == Kind::Data) && !line.label.empty() && !line.label.starts_with(".")) {
            owners[current].push_back({line.label, i});
            owner = &owners[current].back();
        }
        if (line.kind == Kind::Code) {
            if (!line.mnemonic.empty()) {
                owner = nullptr;
                clean = false;
            }
            continue;
        }
        if (line.kind != Kind::Data) continue;
        long size = 0;
        long need = 1;
        std::string item;
        const bool known = data_size_(line.word, line.argument, constants, size, need, item);
        if (owner == nullptr || !known) {
            clean = false;
            if (owner != nullptr) owner->known = false;
            continue;
        }
        owner->size += size;
        owner->need = std::max({owner->need, need, block_need_(line, size)});
    }

    // global name:data N: N must be the bytes reserved after name (a C extern reads N bytes, a copy relocation copies N)
    for (const auto &[section, list]: owners)
        for (const DataOwner& entry: list) {
            if (!declared.contains(entry.label) || !entry.known) continue;
            const auto [line, size] = declared.at(entry.label);
            if (size == entry.size) continue;
            const std::size_t column = file.getLines()[line].find(entry.label);
            issues.push_back(xstyle::check::make_issue(file, line, column == std::string::npos ? 0 : column, "ASM-DATA-SIZE", "global " + entry.label + ":data " +
                std::to_string(size) + " but " + entry.label + " holds " + std::to_string(entry.size) + " bytes (" + section + ", line " + std::to_string(entry.line + 1) + ")",
                entry.label + ":data " + std::to_string(entry.size) + " (or the size of its items)"));
        }

    // An order without padding: the first one (from the current order) where every item lands aligned, 8 labels at most (8! orders)
    std::unordered_map<std::string, std::string> orders;
    for (const auto &[section, list]: owners) {
        if (!reorderable[section] || list.size() < 2 || list.size() > 8) continue;
        if (!std::all_of(list.begin(), list.end(), [](const DataOwner& entry) {return entry.known;})) continue;
        std::vector<std::size_t> order(list.size());
        std::iota(order.begin(), order.end(), 0);
        const std::function<bool()> fits = [&list, &order] {
            long offset = 0;
            for (const std::size_t index: order) {
                if (offset % list[index].need != 0) return false;
                offset += list[index].size;
            }
            return true;
        };
        if (fits()) continue; // already without padding (the section alignment is reported apart)
        bool found = false;
        while (!found && std::next_permutation(order.begin(), order.end())) found = fits();
        if (!found) continue;
        std::string names;
        long need = 1;
        for (const std::size_t index: order) {
            names += (names.empty() ? "" : ", ") + list[index].label;
            need = std::max(need, list[index].need);
        }
        const long base = aligns.contains(section) ? aligns.at(section) : 1;
        orders[section] = "reorder " + section + ": " + names + (base < need ? " + section " + section + " align=" + std::to_string(need) : "");
    }
    return orders;
}

_hot static void data_values_(const xstyle::SourceFile& file, const std::size_t i, const AsmLine& line, const std::size_t column, xstyle::check::Issues& issues,
    const Constants& constants) // a db / dw / dd value that does not fit its unit (db 256): NASM only warns and truncates it
{
    static const std::regex times(R"(^(.*?)\b(d[bwd])\b(.*)$)", std::regex::icase);
    static const std::unordered_map<std::string, std::pair<int, std::string>> units = {{"db", {8, "byte"}}, {"dw", {16, "word"}}, {"dd", {32, "dword"}}};
    std::string word = line.word;
    std::string argument = line.argument;
    std::smatch match;

    if (word == "times") {
        if (!std::regex_match(line.argument, match, times)) return;
        word = lower_(match[2].str());
        argument = xstyle::trim(match[3].str());
    }
    if (!units.contains(word)) return;
    const auto &[bits, name] = units.at(word);
    const long low = -(1L << (bits - 1));
    const long high = (1L << bits) - 1;
    for (const std::string& operand: data_operands_(argument)) {
        long value = 0;
        if (operand.empty() || has_string_(operand) || !evaluate_(operand, constants, value) || (value >= low && value <= high)) continue;
        issues.push_back(xstyle::check::make_issue(file, i, column, "ASM-DATA-OVERFLOW", word + " " + operand + (operand == std::to_string(value) ? "" : " (" + std::to_string(value) + ")") + " does not fit in a " + name + " (" +
            std::to_string(low) + " to " + std::to_string(high) + "): NASM keeps the low " + std::to_string(bits / 8) + " byte(s)", "a larger unit or a value in range"));
    }
}

_hot static void data_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const Constants& constants, xstyle::check::Issues& issues)
{
    // Where each data item starts in its section: an item not aligned on its size (dq: 8) reported, the alignment of the section included (NASM: .data / .bss 4)
    // A small item (2 to 8 bytes) must stay in one 8 bytes block (resb 7 then resb 2: its 2 bytes on two qwords)
    static const std::regex attribute(R"(\balign\s*=\s*(\S+))", std::regex::icase);
    static const std::unordered_set<std::string> neutral = {"%define", "%xdefine", "%assign", "%undef", "%macro", "%imacro", "%endmacro"};
    struct Place {
        std::optional<long> offset; // bytes from a point aligned on base, none when not known
        long base = 1;
        bool start = true; // base is the alignment of the section (not an align after an unknown size)
        bool reported = false; // alignment of the section already reported
    };
    const std::vector<std::string>& text = file.getLines();
    const std::function<long(const std::string&)> power = [&constants](const std::string& value) {
        long number = 0;
        const std::string first = xstyle::trim(value.substr(0, value.find(',')));
        return evaluate_(first, constants, number) && number > 0 && (number & (number - 1)) == 0 ? number : 0L;
    };

    // Alignment of each section: its name, align=N, every align / alignb in it (NASM raises the section to it)
    std::unordered_map<std::string, long> aligns;
    std::string current = ".text";
    aligns[current] = section_align_(current);
    for (const AsmLine& line: lines) {
        if (line.macro) continue;
        if (line.kind == Kind::Section) {
            current = section_name_(line);
            if (!aligns.contains(current)) aligns[current] = section_align_(current);
            std::smatch match;
            if (std::regex_search(line.argument, match, attribute)) aligns[current] = std::max(aligns[current], power(match[1].str()));
        } else if (line.kind == Kind::Directive && (line.word == "align" || line.word == "alignb")) {
            aligns[current] = std::max(aligns[current], power(line.argument));
        }
    }
    const std::unordered_map<std::string, std::string> orders = data_owners_(file, lines, constants, aligns, issues);

    std::unordered_map<std::string, Place> places;
    current = ".text";
    places[current] = {0, aligns[current]};
    bool skipping = false; // struc ... endstruc, absolute
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const AsmLine& line = lines[i];
        if (line.macro) continue;
        if (line.kind == Kind::Section) {
            current = section_name_(line);
            skipping = false;
            if (!places.contains(current)) places[current] = {0, aligns[current]};
            continue;
        }
        Place& place = places[current];
        if (line.kind == Kind::Directive) {
            if (line.word == "struc" || line.word == "absolute") skipping = true;
            if (line.word == "endstruc") skipping = false;
            if (skipping) continue;
            if (line.word == "istruc") place.offset.reset();
            if (line.word != "align" && line.word != "alignb") continue;
            const long n = power(line.argument);
            if (n == 0) place.offset.reset();
            else if (!place.offset || n > place.base) place = {0, n, false, place.reported};
            else place.offset = (*place.offset + n - 1) / n * n;
            continue;
        }
        if (skipping) continue;
        if (line.kind == Kind::Preprocessor) {
            if (!neutral.contains(line.word)) place.offset.reset();
            continue;
        }
        if (line.kind == Kind::Code) {
            if (!line.mnemonic.empty()) place.offset.reset(); // an instruction or a macro: size not known
            continue;
        }
        if (line.kind != Kind::Data || line.word == "equ") continue;

        long size = 0;
        long need = 1;
        std::string item;
        const bool known = data_size_(line.word, line.argument, constants, size, need, item);
        const std::string indent = text[i].substr(0, text[i].find_first_not_of(" \t"));
        const std::size_t column = line.label.empty() ? indent.size() : line.labelColumn;
        const std::string order = orders.contains(current) ? orders.at(current) : "";
        data_values_(file, i, line, column, issues, constants);
        bool reported = false;
        if (place.offset && need > 1 && !item.empty()) {
            const long offset = *place.offset;
            const long bit = offset == 0 ? need : offset & -offset;
            const std::string name = item + (line.label.empty() ? "" : " " + line.label);
            const std::string directive = (item.starts_with("res") ? "alignb " : "align ") + std::to_string(need);
            xstyle::Fix fix = xstyle::check::replace_lines(i, 0, {indent + directive});
            fix.unsafe = true; // the items after it move: an access by label + offset changes
            reported = true;
            if (bit < need) {
                issues.push_back(xstyle::check::make_issue(file, i, column, "ASM-DATA-ALIGN", name + " at offset " + std::to_string(offset) + " of " + current + ": aligned on " +
                    std::to_string(std::min(bit, place.base)) + " only, needs " + std::to_string(need), directive + " before it (or " + (order.empty() ? "the larger items first" : order) + ")", fix));
            } else if (place.base < need && place.start && !place.reported) {
                place.reported = true;
                issues.push_back(xstyle::check::make_issue(file, i, column, "ASM-DATA-ALIGN", name + " needs " + std::to_string(need) + " but section " + current + " is aligned on " +
                    std::to_string(place.base) + " only" + (section_align_(current) == place.base ? " (NASM default)" : ""), "section " + current + " align=" + std::to_string(need) +
                    " (or " + directive + " before it)", fix));
            } else if (place.base < need && !place.start) {
                issues.push_back(xstyle::check::make_issue(file, i, column, "ASM-DATA-ALIGN", name + " after an align " + std::to_string(place.base) + ": aligned on " +
                    std::to_string(place.base) + " only, needs " + std::to_string(need), directive + " before it", fix));
            } else {
                reported = false;
            }
        }

        // A small item across two 8 bytes blocks: read / written in two parts, not atomic, a split lock when the line of cache is crossed
        if (!reported && place.offset && known && block_need_(line, size) > 1 && !item.empty()) {
            const long offset = *place.offset;
            const long block = block_need_(line, size);
            const long worst = place.base >= 8 ? offset % 8 : offset % place.base + 8 - place.base; // the farthest it can start in its block, the section placed anywhere it may be
            if (worst + size > 8) {
                const std::string name = item + (line.label.empty() ? "" : " " + line.label);
                const std::string directive = (item.starts_with("res") ? "alignb " : "align ") + std::to_string(block);
                xstyle::Fix fix = xstyle::check::replace_lines(i, 0, {indent + directive});
                fix.unsafe = true;
                if (place.base >= 8 || offset % 8 + size > 8) {
                    issues.push_back(xstyle::check::make_issue(file, i, column, "ASM-DATA-STRADDLE", name + " (" + std::to_string(size) + " bytes) at offset " + std::to_string(offset) +
                        " of " + current + " crosses an 8 bytes boundary (bytes " + std::to_string(offset % 8) + " to " + std::to_string(offset % 8 + size - 1) + " of its block)",
                        directive + " before it (or " + (order.empty() ? "the larger items first" : order) + ")", fix));
                } else if (!place.reported) {
                    place.reported = place.start;
                    issues.push_back(xstyle::check::make_issue(file, i, column, "ASM-DATA-STRADDLE", name + " (" + std::to_string(size) + " bytes) at offset " + std::to_string(offset) +
                        " can cross an 8 bytes boundary: " + (place.start ? "section " + current + " is" : "it follows an align " + std::to_string(place.base) + ",") +
                        " aligned on " + std::to_string(place.base) + " only" + (place.start && section_align_(current) == place.base ? " (NASM default)" : ""),
                        (place.start ? "section " + current + " align=8 (or " + directive + " before it)" : directive + " before it"), fix));
                }
            }
        }
        if (known && place.offset) place.offset = *place.offset + size;
        else place.offset.reset();
    }
}

/* checks: layout */
_hot static void indentation_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues)
{
    // Section / function label: 0; section content, global / extern / instructions: 4
    // A loop label (target of a backward jump): at the level of its code, its body one more up to its last backward jump
    // Another local label (.exit, a forward jump): one level less than the code around it, the code after it stays at its level
    // A comment alone on its line is not checked (commented code, a note for the line above or below)
    const std::vector<std::string>& text = file.getLines();
    std::string section;
    struct Loop {
        std::string label;
        std::size_t end; // its last backward jump
    };
    std::vector<Loop> loops;
    std::vector<std::size_t> levels(lines.size(), NO_INDEX); // expected indent of each line checked

    for (std::size_t i = 0; i < lines.size(); ++i) {
        const AsmLine& line = lines[i];
        if (line.macro || line.kind == Kind::Blank || line.kind == Kind::Comment || line.kind == Kind::Preprocessor) continue;
        while (!loops.empty() && loops.back().end < i) loops.pop_back();

        std::size_t expected = 0;
        const bool code = section.starts_with(".text") || section.empty();
        if (line.kind == Kind::Section) {
            section = section_name_(line);
            loops.clear();
        } else if (section.empty()) {
            expected = 0; // before any section: extern, constants...
        } else if (!code) {
            expected = 4;
        } else if (line.kind == Kind::Code && !line.label.empty() && !line.label.starts_with(".")) {
            loops.clear(); // a function
        } else if (line.kind == Kind::Code && !line.label.empty()) {
            const std::size_t level = 4 + 4 * loops.size(); // level of the code around it
            std::size_t last = NO_INDEX; // last backward jump to it
            for (std::size_t k = i + 1; k < lines.size(); ++k) {
                if (lines[k].kind == Kind::Code && !lines[k].macro && !lines[k].label.empty() && !lines[k].label.starts_with(".")) break;
                if (!lines[k].macro && jump_(lines[k].mnemonic) && !lines[k].operands.empty() && target_(lines[k].operands.back()) == line.label) last = k;
            }
            expected = last == NO_INDEX ? level - 4 : level;
            if (last != NO_INDEX) loops.push_back({line.label, last});
        } else {
            expected = 4 + 4 * loops.size();
        }
        levels[i] = expected;
    }

    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::size_t expected = levels[i];
        const std::size_t indent = xstyle::indentation(text[i]).size();
        if (expected == NO_INDEX || indent == expected || text[i].find('\t') < text[i].find_first_not_of(" \t")) continue;
        issues.push_back(xstyle::check::make_issue(file, i, 0, "ASM-INDENT", "Indented by " + std::to_string(indent) + " instead of " + std::to_string(expected), "",
            xstyle::check::replace_line(i, std::string(expected, ' ') + text[i].substr(std::min(text[i].size(), indent)))));
    }
}

_hot static void comments_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues)
{
    // Consecutive lines that all end with a comment (a block stops where two ; of consecutive lines are more than COMMENT_FAR apart):
    // - a line whose ; is on the column of another line of the block is kept (its group is already aligned, it is not moved)
    // - each run of the other consecutive lines: their ; on one column, the longest code + 1 (or further when they already are)
    //   or the column of the lines already aligned just before / after the run (the run joins them)
    // - proposed only when at least ALIGNED_MIN lines end on that column (2 lines are not worth a move)
    // Severity from the spaces left before a ; moved by the fix (the largest of the run): up to COMMENT_CLOSE minor (almost
    // aligned), up to COMMENT_FAR negligible, further not reported (another group on purpose); the preview shows every line aligned
    static constexpr std::size_t ALIGNED_MIN = 3;
    static constexpr std::size_t COMMENT_CLOSE = 3;
    static constexpr std::size_t COMMENT_FAR = 5;
    const std::vector<std::string>& text = file.getLines();
    // a label alone with its comment (its registers, what it does) is not part of a block
    const std::function<bool(std::size_t)> commented = [&lines](const std::size_t i) {return lines[i].comment && !(lines[i].kind == Kind::Code && lines[i].mnemonic.empty());};
    const std::function<std::size_t(std::size_t, std::size_t)> distance = [](const std::size_t a, const std::size_t b) {return a > b ? a - b : b - a;};
    const std::function<std::string(std::size_t, std::size_t)> moved = [&text, &lines](const std::size_t k, const std::size_t column) { // the line k with its ; on column
        return text[k].substr(0, lines[k].codeEnd) + std::string(column - lines[k].codeEnd, ' ') + text[k].substr(lines[k].commentColumn);
    };
    // the run [first, last) of the block [begin, end) on one column
    const std::function<void(std::size_t, std::size_t, std::size_t, std::size_t)> align = [&](const std::size_t first, const std::size_t last, const std::size_t begin, const std::size_t end) {
        std::size_t longest = 0;
        std::size_t lowest = NO_INDEX;
        for (std::size_t k = first; k < last; ++k) {
            longest = std::max(longest, lines[k].codeEnd);
            lowest = std::min(lowest, lines[k].commentColumn);
        }
        std::vector<std::size_t> targets = {std::max(longest + 1, lowest)};
        if (first > begin) targets.push_back(lines[first - 1].commentColumn);
        if (last < end) targets.push_back(lines[last].commentColumn);
        std::size_t best = NO_INDEX; // column chosen
        std::size_t bestGap = NO_INDEX; // spaces before a ; moved, once aligned
        std::size_t from = first; // first and last + 1 lines aligned on the column chosen
        std::size_t to = last;
        for (const std::size_t target: targets) {
            if (target <= longest) continue; // the ; would go into the code
            std::size_t above = first;
            std::size_t below = last;
            while (above > begin && lines[above - 1].commentColumn == target) --above;
            while (below < end && lines[below].commentColumn == target) ++below;
            if (below - above < ALIGNED_MIN) continue;
            std::size_t gap = 0;
            for (std::size_t k = first; k < last; ++k)
                if (lines[k].commentColumn != target) gap = std::max(gap, target - lines[k].codeEnd);
            if (gap == 0 || gap > COMMENT_FAR || gap > bestGap || (gap == bestGap && below - above <= to - from)) continue;
            best = target;
            bestGap = gap;
            from = above;
            to = below;
        }
        if (best == NO_INDEX) return;
        std::size_t at = first; // first line moved
        while (lines[at].commentColumn == best) ++at;
        std::vector<std::string> fixed;
        for (std::size_t k = first; k < last; ++k)
            fixed.push_back(moved(k, best));
        xstyle::Issue issue = xstyle::check::make_issue(file, at, lines[at].commentColumn, "ASM-COMMENT-ALIGN", "Trailing comments of a block not aligned on one column ("
            + std::to_string(bestGap) + (bestGap == 1 ? " space" : " spaces") + " before a ; once aligned, " + std::to_string(to - from) + " lines aligned)", "",
            xstyle::check::replace_lines(first, last - first, fixed));
        issue.suggestion.clear(); // the preview: every line on the column once aligned (the lines kept included, to see what they are aligned on)
        for (std::size_t k = from; k < to && k - from < PREVIEW_LINES; ++k)
            issue.suggestion += (k == from ? "" : "\n") + (k < first || k >= last ? text[k] : fixed[k - first]);
        if (to - from > PREVIEW_LINES) issue.suggestion += "\n... (+" + std::to_string(to - from - PREVIEW_LINES) + " lines)";
        if (bestGap <= COMMENT_CLOSE) issue.severity = xstyle::Severity::Minor;
        issues.push_back(issue);
    };

    for (std::size_t i = 0; i < lines.size();) {
        if (!commented(i)) {
            ++i;
            continue;
        }
        std::size_t end = i;
        std::map<std::size_t, std::size_t> columns; // column of a ; -> its lines in the block
        for (; end < lines.size() && commented(end) && (end == i || distance(lines[end].commentColumn, lines[end - 1].commentColumn) <= COMMENT_FAR); ++end)
            ++columns[lines[end].commentColumn];
        for (std::size_t k = i; k < end;) {
            if (columns.at(lines[k].commentColumn) >= 2) { // already aligned with another line: kept
                ++k;
                continue;
            }
            std::size_t last = k;
            while (last < end && columns.at(lines[last].commentColumn) < 2) ++last;
            align(k, last, i, end);
            k = last;
        }
        i = end;
    }
}

_hot static void case_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues)
{
    // Mnemonics, registers, sizes and directives in lower case (the constants keep their UPPER_SNAKE)
    static const std::unordered_set<std::string> sizes = {"byte", "word", "dword", "qword", "tword", "oword", "yword", "zword", "rel", "abs", "near", "far", "short", "strict"};
    static const std::regex identifier(R"([A-Za-z_]\w*)");
    const std::vector<std::string>& text = file.getLines();

    for (std::size_t i = 0; i < lines.size(); ++i) {
        const AsmLine& line = lines[i];
        std::vector<std::pair<std::size_t, std::size_t>> words; // <column, length> to lower
        const std::string& code = file.getCode()[i];
        if (line.kind == Kind::Code && !line.mnemonic.empty() && code.compare(line.mnemonicColumn, line.mnemonic.size(), line.mnemonic) != 0)
            words.push_back({line.mnemonicColumn, line.mnemonic.size()});
        if ((line.kind == Kind::Section || line.kind == Kind::Directive || line.kind == Kind::Data) && !line.word.empty()) {
            const std::size_t at = lower_(code).find(line.word);
            if (at != std::string::npos && code.compare(at, line.word.size(), line.word) != 0) words.push_back({at, line.word.size()});
        }
        if (line.kind == Kind::Code && !line.mnemonic.empty()) {
            const std::size_t from = line.mnemonicColumn + line.mnemonic.size();
            const std::string operands = code.substr(std::min(from, code.size()));
            for (std::sregex_iterator it(operands.begin(), operands.end(), identifier); it != std::sregex_iterator(); ++it) {
                const std::string name = (*it)[0].str();
                if (name == lower_(name) || (!register_name_(name) && !sizes.contains(lower_(name)))) continue;
                words.push_back({from + static_cast<std::size_t>(it->position(0)), name.size()});
            }
        }
        if (words.empty()) continue;
        std::string fixed = text[i];
        for (const auto &[column, length]: words)
            for (std::size_t k = column; k < column + length && k < fixed.size(); ++k)
                fixed[k] = static_cast<char>(std::tolower(static_cast<unsigned char>(fixed[k])));
        issues.push_back(xstyle::check::make_issue(file, i, words.front().first, "ASM-CASE", "Upper case mnemonic / register / directive", "", xstyle::check::replace_line(i, fixed)));
    }
}

/* checks: names */
_hot static std::vector<AsmFunction> names_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues)
{
    static const std::regex local(R"(^\.\.?@?[a-z][a-z0-9_]*$)");
    static const std::regex data(R"(^[a-z][a-z0-9_]*$)");
    static const std::regex identifier(R"(^[A-Za-z_.?$@][\w.?$@#~]*$)");
    std::unordered_set<std::string> globals;
    std::unordered_set<std::string> symbols; // labels of the file and extern
    std::unordered_map<std::string, std::size_t> calls; // label -> referenced by a call / a non jump instruction
    std::unordered_map<std::string, std::vector<std::size_t>> jumps; // label -> lines jumping to it
    std::vector<std::pair<std::size_t, std::string>> codeLabels; // <line, name> of the non local labels of the text sections
    std::string section;

    for (const AsmLine& line: lines) {
        if (line.kind == Kind::Code && !line.label.empty()) symbols.insert(line.label);
        if (line.kind == Kind::Data && line.word != "equ" && !line.label.empty()) symbols.insert(line.label);
        if (line.kind == Kind::Directive && line.word == "extern")
            for (const std::string& symbol: xstyle::split(line.argument, ','))
                symbols.insert(xstyle::trim(symbol.substr(0, symbol.find(':'))));
    }
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const AsmLine& line = lines[i];
        if (line.kind == Kind::Section) section = section_name_(line);
        if (line.kind == Kind::Directive && line.word == "global")
            for (const std::string& symbol: xstyle::split(line.argument, ','))
                globals.insert(xstyle::trim(symbol.substr(0, symbol.find(':'))));

        // Names (a leading / trailing _ always allowed): equ in UPPER_SNAKE, %define / %xdefine / %assign / %macro in snake_case or UPPER_SNAKE,
        // an alias of a label (exit equ _start.exit) named like a label
        std::string constant;
        bool macro = false;
        bool alias = false;
        if (line.kind == Kind::Data && line.word == "equ") {
            constant = line.label;
            alias = std::regex_match(line.argument, identifier) && (symbols.contains(line.argument) || line.argument.find('.', 1) != std::string::npos);
        }
        if (line.kind == Kind::Preprocessor && (line.word == "%define" || line.word == "%xdefine" || line.word == "%assign" || line.word == "%macro" || line.word == "%imacro")) {
            constant = line.argument.substr(0, line.argument.find_first_of(" \t("));
            macro = true;
        }
        const bool valid = alias ? snake_(constant) : upper_snake_(constant) || (macro && snake_(constant));
        if (!constant.empty() && constant.find('%') == std::string::npos && !valid) { // a name built by a macro (%1_size) is not checked
            const std::size_t column = file.getCode()[i].find(constant);
            issues.push_back(xstyle::check::make_issue(file, i, column == std::string::npos ? 0 : column, "ASM-CONST-NAME",
                alias ? "Alias " + constant + " of the label " + line.argument + " not in snake_case" : macro ? "Macro " + constant + " not in snake_case / UPPER_SNAKE"
                    : "Constant " + constant + " not in UPPER_SNAKE",
                alias ? "rename it " + to_snake_(constant) + " (named like a label)" : macro ? "rename it in snake_case or UPPER_SNAKE (a leading / trailing _ allowed)"
                    : "rename it in UPPER_SNAKE (a leading / trailing _ allowed)"));
        }
        // Data labels: snake_case without leading _, never a register name
        if (line.kind == Kind::Data && line.word != "equ" && !line.label.empty() && (!std::regex_match(line.label, data) || register_name_(line.label))) {
            const std::string snake = to_snake_(line.label);
            const std::string suggestion = snake.find_first_not_of('_') == std::string::npos ? snake : snake.substr(snake.find_first_not_of('_'));
            issues.push_back(xstyle::check::make_issue(file, i, line.labelColumn, "ASM-DATA-NAME",
                "Data label " + line.label + (register_name_(line.label) ? " is a register name" : line.label.starts_with("_") ? " starts with _" : " not in snake_case"),
                register_name_(line.label) ? "rename it (" + line.label + "_value...)" : "rename it " + suggestion));
        }

        if (line.kind == Kind::Code && !line.macro && !line.label.empty() && !line.label.starts_with(".") && (section.starts_with(".text") || section.empty()))
            codeLabels.push_back({i, line.label});
        if (line.mnemonic.empty()) continue;
        for (const std::string& operand: line.operands) {
            const std::string target = xstyle::trim(operand.substr(operand.find_last_of(" [") == std::string::npos ? 0 : operand.find_last_of(" [") + 1));
            const std::string name = target.substr(0, target.find_first_of("]+-*"));
            if (jump_(line.mnemonic)) jumps[name].push_back(i);
            else calls[name] = i;
        }
    }

    // Each code label: a function (called, global, referenced) or a jump label of the function above it
    std::vector<AsmFunction> functions;
    for (std::size_t k = 0; k < codeLabels.size(); ++k) {
        const auto &[line, name] = codeLabels[k];
        const bool global = globals.contains(name);
        const std::size_t next = k + 1 < codeLabels.size() ? codeLabels[k + 1].first : lines.size();
        bool jumpLabel = !global && !calls.contains(name) && jumps.contains(name) && !functions.empty();
        if (jumpLabel)
            for (const std::size_t from: jumps.at(name)) // only from the function above it or from its own lines (a loop)
                jumpLabel = jumpLabel && from > functions.back().start && from < next;
        if (jumpLabel) {
            issues.push_back(xstyle::check::make_issue(file, line, lines[line].labelColumn, "ASM-LOCAL-LABEL", "Jump label " + name + " not local", "." + to_snake_(name.starts_with("_") ? name.substr(1) : name)
                + ": (a label only jumped to from its function)"));
            continue;
        }
        if (!functions.empty()) functions.back().end = line;
        functions.push_back({name, line, lines.size(), global});
        if (name != "_start" && name != "main" && !snake_(name))
            issues.push_back(xstyle::check::make_issue(file, line, lines[line].labelColumn, "ASM-LABEL-NAME", "Label " + name + " not in snake_case", "rename it " + to_snake_(name)));
    }
    // A function ends at the next section too
    for (AsmFunction& function: functions)
        for (std::size_t i = function.start + 1; i < function.end; ++i)
            if (lines[i].kind == Kind::Section) {
                function.end = i;
                break;
            }

    // Local labels: .snake_case
    for (std::size_t i = 0; i < lines.size(); ++i)
        if (lines[i].kind == Kind::Code && lines[i].label.starts_with(".") && !std::regex_match(lines[i].label, local))
            issues.push_back(xstyle::check::make_issue(file, i, lines[i].labelColumn, "ASM-LABEL-NAME", "Local label " + lines[i].label + " not in snake_case",
                "rename it ." + to_snake_(lines[i].label.substr(1))));
    return functions;
}

_hot static std::unordered_set<std::string> noreturn_(const std::vector<AsmLine>& lines, const std::vector<AsmFunction>& functions, const Constants& constants)
{
    // The functions that never return: of the C library, and of the file (no ret, the last instruction ends the program or goes into such a function)
    std::unordered_set<std::string> names = {"exit", "_exit", "_Exit", "abort", "quick_exit", "exit_group", "pthread_exit", "__stack_chk_fail", "__assert_fail",
        "longjmp", "siglongjmp", "err", "errx", "verr", "verrx"};
    for (const AsmFunction& function: functions) // a function of the file with one of these names: from its code
        names.erase(function.name);
    for (bool changed = true; changed;) {
        changed = false;
        for (std::size_t f = 0; f < functions.size(); ++f) {
            const AsmFunction& function = functions[f];
            if (names.contains(function.name)) continue;
            std::unordered_set<std::string> labels;
            for (std::size_t i = function.start; i < function.end; ++i)
                if (!lines[i].label.empty()) labels.insert(lines[i].label);
            bool returns = false;
            std::size_t last = NO_INDEX;
            for (std::size_t i = function.start; i < function.end && !returns; ++i) {
                const AsmLine& line = lines[i];
                if (line.macro || line.mnemonic.empty()) continue;
                last = i;
                const std::string target = line.operands.empty() ? "" : target_(line.operands[0]);
                returns = line.mnemonic.starts_with("ret") || line.mnemonic.starts_with("iret") || line.mnemonic == "sysret" || line.mnemonic == "sysexit"
                    || (line.mnemonic == "jmp" && (target.empty() || (!target.starts_with(".") && !labels.contains(target) && !names.contains(target))));
            }
            if (returns || last == NO_INDEX) continue;
            const bool ends = ends_(lines, last, constants, names) || (f + 1 < functions.size() && functions[f + 1].start == function.end && names.contains(functions[f + 1].name));
            if (ends && names.insert(function.name).second) changed = true;
        }
    }
    // exit equ _start.exit: the alias of a label of a function that never returns
    for (const AsmLine& line: lines)
        if (line.kind == Kind::Data && line.word == "equ" && names.contains(line.argument.substr(0, line.argument.find('.')))) names.insert(line.label);
    return names;
}

/* checks: stack */
_hot static void step_(StackState& state, const std::string& m, const std::vector<std::string>& ops, const std::size_t line, const Constants& constants,
    std::vector<StackFinding>* findings, const std::string& alias)
{
    // What an instruction does to the stack and to the callee-saved registers (the problems found added to findings when given)
    const std::string destination = ops.empty() ? "" : family_(ops[0]);
    const std::vector<std::string> through = alias.empty() ? std::vector<std::string>() : std::vector<std::string>{alias};
    const std::function<void(long)> move = [&state](const long bytes) { // rsp -= bytes
        if (state.depth) *state.depth += bytes;
        if (state.misalign) state.misalign = ((*state.misalign - bytes) % 16 + 16) % 16;
        if (state.depth) std::erase_if(state.slots, [&state](const std::pair<const long, std::string>& slot) {return slot.first > *state.depth;});
    };
    const std::function<void()> lost = [&state] {
        state.depth.reset();
        state.misalign.reset();
    };
    const std::function<void(const std::string&, Saved)> set = [&state, line](const std::string& reg, const Saved status) {
        if (!state.saved.contains(reg)) return;
        if (status != Saved::Changed) {
            state.saved[reg] = status;
            state.changed.erase(reg);
        } else if (state.saved[reg] == Saved::Kept) { // an unknown one stays unknown
            state.saved[reg] = Saved::Changed;
            state.changed[reg] = line;
        }
    };

    if (m == "push" || m == "pushf" || m == "pushfq") {
        const std::string reg = m == "push" && ops.size() == 1 && family_(ops[0]) == lower_(xstyle::trim(ops[0])) ? family_(ops[0]) : "";
        move(8);
        if (state.depth) state.slots[*state.depth] = state.saved.contains(reg) && state.saved[reg] == Saved::Kept ? reg : "";
        return;
    }
    if (m == "pop" || m == "popf" || m == "popfq") {
        const std::string reg = m == "pop" && ops.size() == 1 ? family_(ops[0]) : "";
        if (state.saved.contains(reg)) {
            Saved status = Saved::Unknown;
            if (state.depth && state.slots.contains(*state.depth)) {
                const std::string slot = state.slots.at(*state.depth);
                if (slot == reg) status = Saved::Kept;
                else if (slot.empty()) status = Saved::Changed;
                else if (findings)
                    findings->push_back({line, "ASM-CALLEE-SAVED", "pop " + reg + " takes the " + slot + " pushed there", "pop in the reverse order of the push", through});
            }
            set(reg, status);
        }
        if (reg == "rbp") {
            state.frameDepth.reset();
            state.frameMisalign.reset();
        }
        if (reg == "rsp") return lost();
        return move(-8);
    }
    if (m == "leave") {
        step_(state, "mov", {"rsp", "rbp"}, line, constants, findings, alias);
        return step_(state, "pop", {"rbp"}, line, constants, findings, alias);
    }
    if (m == "enter") {
        step_(state, "push", {"rbp"}, line, constants, findings, alias);
        step_(state, "mov", {"rbp", "rsp"}, line, constants, findings, alias);
        return step_(state, "sub", {"rsp", ops.empty() ? "0" : ops[0]}, line, constants, findings, alias);
    }
    if (m == "call") {
        if (findings && state.misalign && *state.misalign != 0)
            findings->push_back({line, "ASM-STACK-ALIGN", "call with rsp not 16-byte aligned (8 bytes off" + (!state.depth ? std::string("")
                : *state.depth == 0 ? std::string(", nothing pushed / reserved since the entry") : ", " + std::to_string(*state.depth) + " bytes pushed / reserved since the entry") + ")",
                "push / sub rsp, 8 once more or less before it (System V: rsp + 8 is 16-aligned at the entry of a function, rsp at _start)", through});
        return;
    }

    // rsp: sub / add / and / lea / mov rsp, rbp
    if (destination == "rsp" && lower_(xstyle::trim(ops[0])) == "rsp") {
        long value = 0;
        if ((m == "sub" || m == "add") && ops.size() == 2 && evaluate_(ops[1], constants, value)) return move(m == "sub" ? value : -value);
        if (m == "and" && ops.size() == 2) {
            const bool aligned = evaluate_(ops[1], constants, value) && (value & 15) == 0;
            state.depth.reset();
            state.misalign = aligned ? std::optional<long>(0) : std::nullopt;
            return;
        }
        if (m == "mov" && ops.size() == 2 && lower_(xstyle::trim(ops[1])) == "rbp") {
            state.depth = state.frameDepth;
            state.misalign = state.frameMisalign;
            if (state.depth) std::erase_if(state.slots, [&state](const std::pair<const long, std::string>& slot) {return slot.first > *state.depth;});
            return;
        }
        static const std::regex address(R"(^(?:qword\s+)?\[\s*(rsp|rbp)\s*(?:([+-])(.*))?\]$)", std::regex::icase);
        std::smatch match;
        const std::string source = ops.size() == 2 ? xstyle::trim(ops[1]) : "";
        if (m == "lea" && std::regex_match(source, match, address) && (!match[2].matched || evaluate_(match[3].str(), constants, value))) {
            const long offset = match[2].matched ? (match[2].str() == "-" ? -value : value) : 0; // rsp = base + offset
            if (lower_(match[1].str()) == "rsp") return move(-offset);
            state.depth = state.frameDepth ? std::optional<long>(*state.frameDepth - offset) : std::nullopt;
            state.misalign = state.frameMisalign ? std::optional<long>(((*state.frameMisalign + offset) % 16 + 16) % 16) : std::nullopt;
            if (state.depth) std::erase_if(state.slots, [&state](const std::pair<const long, std::string>& slot) {return slot.first > *state.depth;});
            return;
        }
        if (writes_(m)) lost();
        return;
    }
    // rbp = rsp: the frame
    if (m == "mov" && destination == "rbp" && ops.size() == 2 && family_(ops[1]) == "rsp") {
        state.frameDepth = state.depth;
        state.frameMisalign = state.misalign;
        return set("rbp", Saved::Changed);
    }
    // mov [rsp + 8], rbx: a callee-saved register kept in the stack without push
    if (m == "mov" && ops.size() == 2 && ops[0].find('[') != std::string::npos && state.saved.contains(family_(ops[1]))) {
        const std::vector<std::string> bases = registers_in_(ops[0]);
        if (std::find(bases.begin(), bases.end(), "rsp") != bases.end() || std::find(bases.begin(), bases.end(), "rbp") != bases.end()) state.stored.insert(family_(ops[1]));
        return;
    }

    // The registers written
    std::vector<std::string> written;
    if (writes_(m) && !(m == "imul" && ops.size() == 1) && !destination.empty()) written.push_back(destination);
    if ((m == "xchg" || m == "xadd" || m == "mulx") && ops.size() >= 2 && !family_(ops[1]).empty()) written.push_back(family_(ops[1]));
    if (m == "cpuid") written.push_back("rbx");
    for (const std::string& reg: written) {
        if (reg == "rsp") lost();
        if (reg == "rbp") {
            state.frameDepth.reset();
            state.frameMisalign.reset();
        }
        // mov rbx, [rsp + 8] after a mov [rsp + 8], rbx: may be its restore
        const bool restore = m == "mov" && ops.size() == 2 && state.stored.contains(reg) && ops[1].find('[') != std::string::npos;
        set(reg, restore ? Saved::Unknown : Saved::Changed);
    }
}

_hot static bool merge_(std::optional<StackState>& into, const StackState& from) // true when the state changed
{
    if (!into) {
        into = from;
        return true;
    }
    StackState merged = *into;
    const std::function<void(std::optional<long>&, const std::optional<long>&)> meet = [](std::optional<long>& a, const std::optional<long>& b) {
        if (a != b) a.reset();
    };
    meet(merged.depth, from.depth);
    meet(merged.misalign, from.misalign);
    meet(merged.frameDepth, from.frameDepth);
    meet(merged.frameMisalign, from.frameMisalign);
    std::erase_if(merged.slots, [&from](const std::pair<const long, std::string>& slot) {return !from.slots.contains(slot.first) || from.slots.at(slot.first) != slot.second;});
    for (auto &[reg, saved]: merged.saved)
        saved = std::max(saved, from.saved.at(reg));
    for (const auto &[reg, line]: from.changed)
        if (!merged.changed.contains(reg) || line < merged.changed.at(reg)) merged.changed[reg] = line;
    merged.stored.insert(from.stored.begin(), from.stored.end());
    if (merged == *into) return false;
    into = merged;
    return true;
}

_hot static bool add_(std::vector<StackState>& states, const StackState& from) // true when the states changed
{
    // One state per path (up to 8, then merged into one: what differs is not known any more); a state that knows less than one there adds nothing
    for (const StackState& state: states) {
        std::optional<StackState> merged = state;
        if (!merge_(merged, from)) return false;
    }
    if (states.size() < 8) {
        states.push_back(from);
        return true;
    }
    std::optional<StackState> merged = from;
    for (const StackState& state: states)
        (void)merge_(merged, state);
    states = {*merged};
    return true;
}

_hot static StackState unknown_(void) // nothing known (a label reached from elsewhere)
{
    StackState state;
    for (const std::string& reg: {"rbx", "rbp", "r12", "r13", "r14", "r15"})
        state.saved[reg] = Saved::Unknown;
    return state;
}

_hot static std::set<std::size_t> stack_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const std::vector<AsmFunction>& functions,
    const Constants& constants, const Macros& included, const std::unordered_set<std::string>& noreturn, xstyle::check::Issues& issues)
{
    // Each function followed from its entry, path by path (a label: the states of its paths merged, what differs is not known any more):
    // rsp 16-aligned at each call, rsp back and rbp, rbx, r12-r15 restored at each ret, the saved registers popped in the reverse order
    // Returns the ret lines reported (ASM-FRAME does not report them again)
    static constexpr std::size_t MACRO_DEPTH = 16; // a macro using itself: not expanded deeper
    std::set<std::size_t> reported;
    std::map<std::pair<std::size_t, std::string>, StackFinding> found;
    std::unordered_set<std::string> globals;
    std::unordered_set<std::string> externs;
    std::unordered_map<std::string, std::string> exported; // function.label -> its global alias (exit equ _start.exit)
    Macros macros = included; // the ones of the %include files, then the ones of the file
    for (auto &[name, body]: macros_(lines))
        macros[name] = std::move(body);
    for (const AsmLine& line: lines)
        if (line.kind == Kind::Directive && (line.word == "global" || line.word == "extern"))
            for (const std::string& symbol: xstyle::split(line.argument, ','))
                (line.word == "global" ? globals : externs).insert(xstyle::trim(symbol.substr(0, symbol.find(':'))));
    for (const AsmLine& line: lines)
        if (line.kind == Kind::Data && line.word == "equ" && globals.contains(line.label) && line.argument.find('.', 1) != std::string::npos) exported[line.argument] = line.label;
    std::unordered_set<std::string> functionNames;
    for (const AsmFunction& function: functions)
        functionNames.insert(function.name);

    for (const AsmFunction& function: functions) {
        // Its instructions, its labels; not followed with conditional assembly or times (the lines run are not known)
        std::vector<std::size_t> code;
        bool followed = true;
        for (std::size_t i = function.start; i < function.end; ++i) {
            const AsmLine& line = lines[i];
            if (line.macro) continue;
            if (line.kind == Kind::Preprocessor && (line.word.starts_with("%if") || line.word.starts_with("%el") || line.word == "%rep")) followed = false;
            if (line.kind == Kind::Data && line.word == "times") followed = false;
            if (line.kind == Kind::Code && !line.mnemonic.empty()) code.push_back(i);
        }
        if (!followed || code.empty()) continue;
        std::unordered_map<std::string, std::size_t> labels; // label -> its first instruction
        std::vector<std::pair<std::size_t, std::string>> entries; // other entries: <instruction, global alias>
        for (std::size_t i = function.start; i < function.end; ++i) {
            const AsmLine& line = lines[i];
            if (line.macro || line.kind != Kind::Code || line.label.empty()) continue;
            const std::size_t at = static_cast<std::size_t>(std::lower_bound(code.begin(), code.end(), i) - code.begin());
            if (at >= code.size()) continue;
            labels[line.label] = at;
            if (line.label.starts_with(".")) labels[function.name + line.label] = at;
            const std::string full = line.label.starts_with(".") ? function.name + line.label : line.label;
            if (i != function.start && (exported.contains(full) || globals.contains(full))) entries.push_back({at, exported.contains(full) ? exported.at(full) : full});
        }

        // The paths: next instruction, jump targets, nothing after a ret / a jmp out of the function / the exit
        std::vector<std::vector<std::size_t>> next(code.size());
        std::vector<std::size_t> callers(code.size(), 0);
        for (std::size_t c = 0; c < code.size(); ++c) {
            const AsmLine& line = lines[code[c]];
            const std::string target = line.operands.empty() ? "" : target_(line.operands.back());
            if (jump_(line.mnemonic) && labels.contains(target)) next[c].push_back(labels.at(target));
            if (!ends_(lines, code[c], constants, noreturn) && c + 1 < code.size()) next[c].push_back(c + 1);
            for (const std::size_t n: next[c])
                ++callers[n];
        }

        const bool start = function.name == "_start";
        std::vector<std::pair<std::size_t, std::string>> runs = {{0, ""}};
        runs.insert(runs.end(), entries.begin(), entries.end());
        for (const std::pair<std::size_t, std::string>& path: runs) {
            const std::size_t entry = path.first;
            const std::string alias = path.second;
            // Entry: rsp = 8 mod 16 after the call (0 at _start, from the kernel); through a global alias: called, nothing else known
            StackState initial = unknown_();
            initial.misalign = start && alias.empty() ? 0 : 8;
            if (alias.empty()) {
                initial.depth = 0;
                if (!start)
                    for (auto &[reg, saved]: initial.saved)
                        saved = Saved::Kept;
            }
            std::vector<std::vector<StackState>> in(code.size());
            std::deque<std::size_t> work = {entry};
            in[entry] = {initial};
            for (std::size_t c = 0; c < code.size() && alias.empty(); ++c) // reached from elsewhere (no path seen to it): not known
                if (c != entry && callers[c] == 0 && add_(in[c], unknown_())) work.push_back(c);

            // The states until nothing changes (bounded: a state only loses what it knows)
            // A macro (of the file or of an %include file): its lines, %1... replaced by the arguments, the macros it uses expanded too
            const std::function<void(StackState&, const std::string&, const std::vector<std::string>&, std::size_t, std::vector<StackFinding>*, std::size_t)> expand =
                [&](StackState& state, const std::string& mnemonic, const std::vector<std::string>& operands, const std::size_t at, std::vector<StackFinding>* findings, const std::size_t depth) {
                if (!macros.contains(mnemonic) || depth >= MACRO_DEPTH) return step_(state, mnemonic, operands, at, constants, findings, alias);
                for (const AsmLine& inner: macros.at(mnemonic)) {
                    std::vector<std::string> ops = inner.operands;
                    for (std::string& op: ops)
                        for (std::size_t a = operands.size(); a > 0; --a) {
                            const std::string parameter = "%" + std::to_string(a);
                            for (std::size_t from = op.find(parameter); from != std::string::npos; from = op.find(parameter, from + operands[a - 1].size()))
                                op.replace(from, parameter.size(), operands[a - 1]);
                        }
                    expand(state, inner.mnemonic, ops, at, findings, depth + 1);
                }
            };
            const std::function<void(StackState&, std::size_t, std::vector<StackFinding>*)> run = [&](StackState& state, const std::size_t c, std::vector<StackFinding>* findings) {
                expand(state, lines[code[c]].mnemonic, lines[code[c]].operands, code[c], findings, 0);
            };
            for (std::size_t rounds = 0; !work.empty() && rounds < 64 * code.size() + 64; ++rounds) {
                const std::size_t c = work.front();
                work.pop_front();
                for (StackState state: std::vector<StackState>(in[c])) {
                    run(state, c, nullptr);
                    for (const std::size_t n: next[c])
                        if (add_(in[n], state) && std::find(work.begin(), work.end(), n) == work.end()) work.push_back(n);
                }
            }

            // The problems, from the final states
            std::vector<StackFinding> findings;
            for (std::size_t c = 0; c < code.size(); ++c) {
                for (StackState state: in[c]) {
                    const AsmLine& line = lines[code[c]];
                    const std::string target = line.operands.empty() ? "" : target_(line.operands[0]);
                    const bool tail = line.mnemonic == "jmp" && !labels.contains(target) && !noreturn.contains(target) && (functionNames.contains(target) || externs.contains(target));
                    if ((return_(line.mnemonic) || tail) && !start && alias.empty()) {
                        const std::string what = tail ? "jmp " + target + " (tail call)" : line.mnemonic;
                        if (state.depth && *state.depth != 0)
                            findings.push_back({code[c], "ASM-STACK-RESTORE", what + " with rsp " + std::to_string(std::abs(*state.depth)) + " bytes " + (*state.depth > 0 ? "below" : "above")
                                + " its value at the entry of " + function.name, *state.depth > 0 ? "pop / add rsp what was pushed / reserved before it" : "more pop / add rsp than push / sub rsp: the return address is lost", {}});
                        if (state.saved["rbp"] == Saved::Changed)
                            findings.push_back({code[c], "ASM-STACK-RESTORE", what + " with rbp changed line " + std::to_string(state.changed["rbp"] + 1) + " and not restored", "push rbp before the change, pop rbp (or leave) before it", {}});
                        std::string regs;
                        std::size_t first = NO_INDEX;
                        for (const std::string& reg: {"rbx", "r12", "r13", "r14", "r15"})
                            if (state.saved[reg] == Saved::Changed) {
                                regs += (regs.empty() ? "" : ", ") + std::string(reg);
                                first = std::min(first, state.changed[reg]);
                            }
                        if (!regs.empty())
                            findings.push_back({code[c], "ASM-CALLEE-SAVED", what + " with " + regs + " changed (line " + std::to_string(first + 1) + ") and not restored",
                                "push it at the start of " + function.name + ", pop it before each ret (System V: rbx, rbp, r12-r15 are kept by the callee)", {}});
                    }
                    run(state, c, &findings);
                }
            }
            for (const StackFinding& finding: findings) { // one per line and rule: from the entry of the function, else every alias it is called through
                const std::pair<std::size_t, std::string> key = {finding.line, finding.code};
                if (!found.contains(key) || finding.through.empty()) found[key] = finding;
                else if (!found.at(key).through.empty() && std::find(found.at(key).through.begin(), found.at(key).through.end(), alias) == found.at(key).through.end())
                    found[key].through.push_back(alias);
            }
        }
    }
    for (const auto &[key, finding]: found) {
        std::string through;
        for (const std::string& alias: finding.through)
            through += (through.empty() ? " (called through " : ", ") + alias;
        if (finding.code == "ASM-STACK-RESTORE") reported.insert(finding.line);
        const std::size_t column = lines[finding.line].mnemonic.empty() ? 0 : lines[finding.line].mnemonicColumn;
        issues.push_back(xstyle::check::make_issue(file, finding.line, column, finding.code, finding.message + through + (through.empty() ? "" : ")"), finding.hint));
    }
    return reported;
}

_hot static void unreachable_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const Constants& constants, const std::unordered_set<std::string>& noreturn,
    xstyle::check::Issues& issues)
{
    // The instructions after a ret / jmp / the exit, before the next label (ud2 / int3 / hlt / nop: never reached on purpose, or padding)
    static const std::unordered_set<std::string> markers = {"ud2", "ud1", "ud0", "int3", "int1", "icebp", "hlt", "nop", "pause"};
    std::size_t after = NO_INDEX; // the instruction after which nothing runs
    bool done = false;

    for (std::size_t i = 0; i < lines.size(); ++i) {
        const AsmLine& line = lines[i];
        if (line.macro) continue;
        if (line.kind == Kind::Section || (line.kind == Kind::Preprocessor && (line.word.starts_with("%if") || line.word.starts_with("%el") || line.word.starts_with("%end")
            || line.word == "%rep" || line.word == "%exitrep"))) {
            after = NO_INDEX;
            continue;
        }
        if (line.kind == Kind::Code && !line.label.empty()) after = NO_INDEX;
        if (line.mnemonic.empty()) continue;
        long number = 0;
        const bool marker = markers.contains(line.mnemonic) || (line.mnemonic == "int" && line.operands.size() == 1 && evaluate_(line.operands[0], constants, number) && number == 3);
        if (after != NO_INDEX && !marker && !done) {
            issues.push_back(xstyle::check::make_issue(file, i, line.mnemonicColumn, "ASM-UNREACHABLE", "Never run: after the " + lines[after].mnemonic + " line " + std::to_string(after + 1)
                + ", no label before it", "remove it, or put the label that leads here"));
            done = true;
        }
        if (after == NO_INDEX && ends_(lines, i, constants, noreturn)) {
            after = i;
            done = false;
        }
    }
}

/* checks: functions */
_hot static void functions_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const std::vector<AsmFunction>& functions, const Constants& constants,
    const std::unordered_set<std::string>& noreturn, const std::set<std::size_t>& restored, xstyle::check::Issues& issues)
{
    static const std::unordered_set<std::string> writeOnly = {"mov", "movzx", "movsx", "movsxd", "movabs", "lea", "pop"};
    static const std::unordered_set<std::string> readOnly = {"cmp", "test", "push", "bt", "call", "jmp"};
    const std::vector<std::string>& text = file.getLines();

    for (std::size_t f = 0; f < functions.size(); ++f) {
        const AsmFunction& function = functions[f];
        std::vector<std::size_t> body; // its instruction lines (not the ones of a macro defined in it)
        for (std::size_t i = function.start; i < function.end; ++i)
            if (!lines[i].macro && !lines[i].mnemonic.empty()) body.push_back(i);
        if (body.empty()) continue;

        // Registers read before written (its inputs), stack use
        std::set<std::string> written;
        std::set<std::string> inputs;
        std::size_t framePush = NO_INDEX;
        bool stack = false; // another push / pop, rsp changed, [rbp / [rsp], a call
        for (const std::size_t i: body) {
            const AsmLine& line = lines[i];
            const std::string& m = line.mnemonic;
            const std::vector<std::string>& ops = line.operands;
            const std::string destination = ops.empty() ? "" : family_(ops[0]);
            const bool zeroing = (m == "xor" || m == "sub") && ops.size() == 2 && destination != "" && destination == family_(ops[1]);
            for (std::size_t o = 0; o < ops.size() && !zeroing; ++o) { // xor rax, rax: written, not read
                if (o == 0 && !destination.empty() && (writeOnly.contains(m) || m.starts_with("set"))) continue; // written, not read
                for (const std::string& reg: registers_in_(ops[o]))
                    if (!written.contains(reg) && reg != "rsp" && reg != "rbp") inputs.insert(reg);
            }
            if ((m == "mul" || m == "div" || m == "idiv" || m == "cdq" || m == "cqo" || m == "cdqe" || (m == "imul" && ops.size() == 1)) && !written.contains("rax")) inputs.insert("rax");
            if (m == "push" && ops.size() == 1 && !family_(ops[0]).empty()) {
                if (family_(ops[0]) == "rbp" && framePush == NO_INDEX) framePush = i;
                else stack = true;
            }
            if (m == "enter" && framePush == NO_INDEX) framePush = i; // push rbp / mov rbp, rsp / sub rsp, N
            if ((m == "pop" && (ops.empty() || family_(ops[0]) != "rbp")) || m == "call" || m == "enter") stack = true;
            if ((m == "sub" || m == "add" || m == "and") && destination == "rsp") stack = true;
            for (const std::string& op: ops)
                for (const std::string& reg: registers_in_(op))
                    if (op.find('[') != std::string::npos && (reg == "rsp" || reg == "rbp")) stack = true; // [rbp + 8], [esp]

            // What is written
            std::vector<std::string> outputs;
            if (!destination.empty() && !readOnly.contains(m) && !jump_(m)) outputs.push_back(destination);
            if (m == "xchg" && ops.size() == 2 && !family_(ops[1]).empty()) outputs.push_back(family_(ops[1]));
            if (m == "mul" || m == "div" || m == "idiv" || m == "cqo" || m == "cdq" || (m == "imul" && ops.size() == 1)) outputs.insert(outputs.end(), {"rax", "rdx"});
            if (m == "call" || m == "syscall") outputs.insert(outputs.end(), {"rax", "rcx", "r11"});
            written.insert(outputs.begin(), outputs.end());
        }

        // Stack frame: push rbp ... pop rbp / leave before each ret
        bool restoredFrame = false;
        for (const std::size_t i: body) {
            const std::string& m = lines[i].mnemonic;
            if (m == "leave" || (m == "pop" && !lines[i].operands.empty() && family_(lines[i].operands[0]) == "rbp")) restoredFrame = true;
        }
        if (framePush == NO_INDEX && restoredFrame) {
            for (const std::size_t i: body)
                if (lines[i].mnemonic == "leave" || lines[i].mnemonic == "pop") {
                    if (lines[i].mnemonic == "pop" && family_(lines[i].operands.empty() ? "" : lines[i].operands[0]) != "rbp") continue;
                    issues.push_back(xstyle::check::make_issue(file, i, lines[i].mnemonicColumn, "ASM-FRAME", lines[i].mnemonic + " of rbp without its push rbp in " + function.name,
                        "push rbp / mov rbp, rsp at the start, or remove it"));
                    break;
                }
        }
        if (framePush != NO_INDEX) {
            for (std::size_t b = 0; b < body.size(); ++b) {
                if (!lines[body[b]].mnemonic.starts_with("ret") || restored.contains(body[b])) continue;
                bool found = false;
                for (std::size_t k = b; k-- > 0;) {
                    const AsmLine& previous = lines[body[k]];
                    if (body[k] == framePush || terminal_(previous.mnemonic)) break;
                    if (previous.mnemonic == "leave" || (previous.mnemonic == "pop" && !previous.operands.empty() && family_(previous.operands[0]) == "rbp")) {
                        found = true;
                        break;
                    }
                }
                if (!found)
                    issues.push_back(xstyle::check::make_issue(file, body[b], lines[body[b]].mnemonicColumn, "ASM-FRAME", "ret without pop rbp / leave (rbp pushed line " + std::to_string(framePush + 1) + ")",
                        "pop rbp (or leave) before the ret"));
            }
            if (!stack)
                issues.push_back(xstyle::check::make_issue(file, framePush, lines[framePush].mnemonicColumn, "ASM-FRAME-UNUSED", "Stack frame of " + function.name + " not needed (no other push / pop, no call, rsp and [rbp] unused)",
                    "remove push rbp / mov rbp, rsp and its pop rbp"));
        }

        // Fall through: the last instruction never continues into the next function
        const AsmLine& last = lines[body.back()];
        if (!ends_(lines, body.back(), constants, noreturn))
            issues.push_back(xstyle::check::make_issue(file, body.back(), last.mnemonicColumn, "ASM-FALLTHROUGH",
                f + 1 < functions.size() && functions[f + 1].start == function.end ? "Function " + function.name + " falls through into " + functions[f + 1].name : "Function " + function.name + " ends without ret / jmp",
                "end it with ret (or jmp / the exit syscall)"));

        // Its registers on the line of its label: ; in: rdi, rsi | out: rax
        if (lines[function.start].comment) continue;
        bool output = false;
        for (std::size_t b = 0; b < body.size() && !output; ++b) {
            if (!lines[body[b]].mnemonic.starts_with("ret")) continue;
            for (std::size_t k = b; k-- > 0;) {
                const AsmLine& previous = lines[body[k]];
                if (terminal_(previous.mnemonic) || jump_(previous.mnemonic)) break;
                if (previous.mnemonic == "call" || previous.mnemonic == "syscall" || (!previous.operands.empty() && family_(previous.operands[0]) == "rax"
                    && !readOnly.contains(previous.mnemonic))) {
                    output = true;
                    break;
                }
            }
        }
        std::string in;
        for (const std::string& reg: {"rdi", "rsi", "rdx", "rcx", "r8", "r9", "rax", "rbx", "r10", "r11", "r12", "r13", "r14", "r15"})
            if (inputs.contains(reg)) in += (in.empty() ? "" : ", ") + std::string(reg);
        const std::string comment = "; in: " + (in.empty() ? std::string("-") : in) + " | out: " + (output ? "rax" : "-");
        xstyle::Fix fix = xstyle::check::replace_line(function.start, text[function.start].substr(0, lines[function.start].codeEnd) + " " + comment);
        fix.unsafe = true; // registers guessed from the code: check them
        issues.push_back(xstyle::check::make_issue(file, function.start, lines[function.start].labelColumn, "ASM-REG-COMMENT", "Function " + function.name + " without the comment of its registers", "", fix));
    }
}

_hot static void instructions_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues)
{
    const std::vector<std::string>& text = file.getLines();

    for (std::size_t i = 0; i < lines.size(); ++i) {
        const AsmLine& line = lines[i];
        long number = -1;

        // mov reg, 0 -> xor reg, reg (shorter, but the flags change: --force)
        if (line.mnemonic == "mov" && line.operands.size() == 2 && !family_(line.operands[0]).empty() && number_(line.operands[1], number) && number == 0) {
            const std::string reg = line.operands[0];
            const std::size_t end = text[i].find(line.operands[1], line.mnemonicColumn);
            xstyle::Fix fix = xstyle::check::replace_line(i, text[i].substr(0, line.mnemonicColumn) + "xor " + reg + ", " + reg + text[i].substr(end == std::string::npos ? text[i].size() : end + line.operands[1].size()));
            fix.unsafe = true;
            issues.push_back(xstyle::check::make_issue(file, i, line.mnemonicColumn, "ASM-ZERO-XOR", "mov " + reg + ", 0", "", fix));
        }

        // syscall: the mov of its number named in a comment
        if (line.mnemonic != "syscall") continue;
        for (std::size_t k = i; k-- > 0 && k + 9 > i;) {
            const AsmLine& previous = lines[k];
            if (!previous.label.empty() || jump_(previous.mnemonic) || terminal_(previous.mnemonic) || previous.mnemonic == "syscall") break;
            if (previous.mnemonic != "mov" || previous.operands.size() != 2 || family_(previous.operands[0]) != "rax") continue;
            if (previous.comment || !number_(previous.operands[1], number)) break;
            const std::string name = syscall_name_(number);
            if (name.empty())
                issues.push_back(xstyle::check::make_issue(file, k, previous.mnemonicColumn, "ASM-SYSCALL-COMMENT", "Syscall " + std::to_string(number) + " without the comment of its name", "mov rax, " + previous.operands[1] + " ; name"));
            else
                issues.push_back(xstyle::check::make_issue(file, k, previous.mnemonicColumn, "ASM-SYSCALL-COMMENT", "Syscall " + std::to_string(number) + " (" + name + ") without the comment of its name", "",
                    xstyle::check::replace_line(k, text[k].substr(0, previous.codeEnd) + " ; " + name)));
            break;
        }
    }
}

/* checks */
_hot void xstyle::check::assembly(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    header_(file, issues);
    if (file.isGas()) return; // GAS syntax: the header and the generic rules only
    const std::vector<AsmLine> lines = parse_(file);
    // The constants and macros of the %include files (found from the directory of the file up to the root of its repository)
    Included included;
    std::set<std::filesystem::path> seen;
    std::error_code error;
    const std::filesystem::path path = std::filesystem::absolute(file.getPath(), error);
    seen.insert(std::filesystem::weakly_canonical(path, error));
    included_(lines, file.getLines(), path, path, seen, included);
    const Constants constants = constants_(lines, included.constants);
    sections_(file, lines, issues);
    data_(file, lines, constants, issues);
    indentation_(file, lines, issues);
    comments_(file, lines, issues);
    case_(file, lines, issues);
    const std::vector<AsmFunction> functions = names_(file, lines, issues);
    const std::unordered_set<std::string> noreturn = noreturn_(lines, functions, constants);
    const std::set<std::size_t> restored = stack_(file, lines, functions, constants, included.macros, noreturn, issues);
    unreachable_(file, lines, constants, noreturn, issues);
    functions_(file, lines, functions, constants, noreturn, restored, issues);
    instructions_(file, lines, issues);
}
