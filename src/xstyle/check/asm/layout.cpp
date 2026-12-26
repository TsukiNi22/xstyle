/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file layout.cpp

File Description:
##  Assembly (NASM): layout (header, sections, indentation, comments, case, instructions)
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/asm/Asm.hpp"
#include "xstyle/Tools.hpp"
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <algorithm>
#include <cctype>
#include <regex>
#include <map>
#include <set>

namespace xstyle::check::nasm { // namespace start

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

/* checks: file */
_hot void header_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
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
            const std::size_t column = xstyle::start_of(match, 1);
            issues.add(file, at, column, "ASM-HEADER-FILE", "File name " + match[1].str() + " of the header in " + name, "",
                xstyle::check::replace_line(at, lines[at].substr(0, column) + name + lines[at].substr(column + xstyle::length_of(match, 1))));
        }
        if (xstyle::trim(lines[first]).starts_with(";") || xstyle::trim(lines[first]).starts_with("#")) return;
        break;
    }
    xstyle::Issue& issue = issues.add(file, first, 0, "ASM-HEADER", "No file header",
        "--fix asks the banner (none / default / text) and the description, or --header none|default|<text> [--header-desc \"...\"]");
    issue.mode = xstyle::FixMode::Ask;
}

_hot void sections_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues)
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
                issues.add(file, i, 0, "ASM-SECTION-ORDER", "section " + section + " after section " + order[rank], "order: .data, .rodata, .bss, .text");
            rank = std::max(rank, current);
            continue;
        }
        if (line.kind != Kind::Directive || (line.word != "global" && line.word != "extern")) continue;
        for (const std::string& name: symbols_(line.argument))
            if (!name.empty()) (line.word == "extern" ? externs : globals)[name] = i;
    }
    for (const auto &[name, line]: globals)
        if (!labels.contains(name))
            issues.add(file, line, 0, "ASM-SYMBOL-DECL", "global " + name + " without its label in this file", "define " + name + ": or remove the global");
    for (const auto &[name, line]: externs) {
        bool used = false;
        const std::regex reference("(^|[^\\w.])" + name + "\\b");
        for (std::size_t i = 0; i < lines.size() && !used; ++i)
            used = i != line && std::regex_search(file.getCode()[i], reference);
        if (!used) issues.add(file, line, 0, "ASM-SYMBOL-DECL", "extern " + name + " never used", "remove it");
    }
}

/* checks: layout */
_hot void indentation_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues)
{
    // Section / function label: 0; section content, global / extern / instructions: 4
    // A loop label (target of a backward jump): at the level of its code, its body one more up to its last backward jump
    // Another local label (.exit, a forward jump): one level less than the code around it, the code after it stays at its level
    // Data: 4; the items without label under a data label: 4 or 8 (a table), all of them like the first one
    // A comment alone on its line is not checked (commented code, a note for the line above or below)
    const std::vector<std::string>& text = file.getLines();
    std::string section;
    struct Loop {
        std::string label;
        std::size_t end; // its last backward jump
    };
    std::vector<Loop> loops;
    std::size_t table = NO_INDEX; // level of the items under the last data label, NO_INDEX: no label yet, 0: no item yet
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
            table = NO_INDEX;
        } else if (section.empty()) {
            expected = 0; // before any section: extern, constants...
        } else if (!code) {
            expected = 4;
            if (!line.label.empty()) {
                table = 0;
            } else if (line.kind == Kind::Data && table != NO_INDEX) {
                if (table == 0) table = xstyle::indentation(text[i]).size() == 8 ? 8 : 4;
                expected = table;
            }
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
        issues.add(file, i, 0, "ASM-INDENT", "Indented by " + std::to_string(indent) + " instead of " + std::to_string(expected), "",
            xstyle::check::replace_line(i, std::string(expected, ' ') + text[i].substr(std::min(text[i].size(), indent))));
    }
}

_hot void comments_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues)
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
        xstyle::Issue& issue = issues.add(file, at, lines[at].commentColumn, "ASM-COMMENT-ALIGN", "Trailing comments of a block not aligned on one column ("
            + std::to_string(bestGap) + (bestGap == 1 ? " space" : " spaces") + " before a ; once aligned, " + std::to_string(to - from) + " lines aligned)", "",
            xstyle::check::replace_lines(first, last - first, fixed));
        issue.suggestion.clear(); // the preview: every line on the column once aligned (the lines kept included, to see what they are aligned on)
        for (std::size_t k = from; k < to && k - from < PREVIEW_LINES; ++k)
            issue.suggestion += (k == from ? "" : "\n") + (k < first || k >= last ? text[k] : fixed[k - first]);
        if (to - from > PREVIEW_LINES) issue.suggestion += "\n... (+" + std::to_string(to - from - PREVIEW_LINES) + " lines)";
        if (bestGap <= COMMENT_CLOSE) issue.severity = xstyle::Severity::Minor;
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

_hot void case_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues)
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
            const std::size_t at = xstyle::lower(code).find(line.word);
            if (at != std::string::npos && code.compare(at, line.word.size(), line.word) != 0) words.push_back({at, line.word.size()});
        }
        if (line.kind == Kind::Code && !line.mnemonic.empty()) {
            const std::size_t from = line.mnemonicColumn + line.mnemonic.size();
            const std::string operands = code.substr(std::min(from, code.size()));
            for (std::sregex_iterator it(operands.begin(), operands.end(), identifier); it != std::sregex_iterator(); ++it) {
                const std::string name = (*it)[0].str();
                if (name == xstyle::lower(name) || (!register_name_(name) && !sizes.contains(xstyle::lower(name)))) continue;
                words.push_back({from + xstyle::start_of(*it), name.size()});
            }
        }
        if (words.empty()) continue;
        std::string fixed = text[i];
        for (const auto &[column, length]: words)
            for (std::size_t k = column; k < column + length && k < fixed.size(); ++k)
                fixed[k] = static_cast<char>(std::tolower(static_cast<unsigned char>(fixed[k])));
        issues.add(file, i, words.front().first, "ASM-CASE", "Upper case mnemonic / register / directive", "", xstyle::check::replace_line(i, fixed));
    }
}

_hot void instructions_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues)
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
            issues.add(file, i, line.mnemonicColumn, "ASM-ZERO-XOR", "mov " + reg + ", 0", "", fix);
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
                issues.add(file, k, previous.mnemonicColumn, "ASM-SYSCALL-COMMENT", "Syscall " + std::to_string(number) + " without the comment of its name", "mov rax, " + previous.operands[1] + " ; name");
            else
                issues.add(file, k, previous.mnemonicColumn, "ASM-SYSCALL-COMMENT", "Syscall " + std::to_string(number) + " (" + name + ") without the comment of its name", "",
                    xstyle::check::replace_line(k, text[k].substr(0, previous.codeEnd) + " ; " + name));
            break;
        }
    }
}

} // namespace end
