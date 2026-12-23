/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file parse.cpp

File Description:
##  Assembly (NASM): a file parsed line by line, registers and mnemonics
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/asm/Asm.hpp"
#include "xstyle/Tools.hpp"
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <cctype>
#include <regex>

namespace xstyle::check::nasm { // namespace start

/* tools */
_hot std::string lower_(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
    return s;
}

_hot std::string family_(const std::string& operand) // 64-bit register of a general register (eax -> rax), empty if not one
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

_hot bool register_name_(const std::string& word) // any register (general, segment, vector, rip...)
{
    static const std::regex other(R"(^(?:[xyz]mm[0-9]+|k[0-7]|st[0-7]?|mm[0-7]|[c-gs]s|rip|eip|ip|cr[0-8]|dr[0-7])$)");
    return !family_(word).empty() || std::regex_match(lower_(word), other);
}

_hot std::vector<std::string> registers_in_(const std::string& operand) // general registers read through an operand ([rdi + 8] -> rdi)
{
    static const std::regex word(R"([A-Za-z_]\w*)");
    std::vector<std::string> found;
    for (std::sregex_iterator it(operand.begin(), operand.end(), word); it != std::sregex_iterator(); ++it) {
        const std::string family = family_((*it)[0].str());
        if (!family.empty()) found.push_back(family);
    }
    return found;
}

_hot bool terminal_(const std::string& mnemonic) // never continues to the next line
{
    static const std::unordered_set<std::string> words = {"ret", "retn", "retf", "retq", "iret", "iretd", "iretq", "jmp", "hlt", "ud2", "sysret", "sysexit"};
    return words.contains(mnemonic);
}

_hot bool writes_(const std::string& mnemonic) // writes its first operand
{
    static const std::unordered_set<std::string> words = {"mov", "movzx", "movsx", "movsxd", "movabs", "movd", "movq", "lea", "pop", "add", "sub", "adc", "sbb",
        "and", "or", "xor", "not", "neg", "inc", "dec", "shl", "shr", "sal", "sar", "rol", "ror", "rcl", "rcr", "shld", "shrd", "shlx", "shrx", "sarx", "rorx",
        "imul", "xchg", "xadd", "bswap", "popcnt", "lzcnt", "tzcnt", "bsf", "bsr", "andn", "blsi", "blsr", "blsmsk", "bzhi", "pdep", "pext", "crc32", "mulx",
        "cmpxchg", "rdrand", "rdseed", "pextrb", "pextrw", "pextrd", "pextrq", "movmskps", "movmskpd", "pmovmskb", "cvtsd2si", "cvttsd2si", "cvtss2si",
        "cvttss2si", "btc", "btr", "bts", "in", "adcx", "adox"};
    return words.contains(mnemonic) || mnemonic.starts_with("cmov") || mnemonic.starts_with("set");
}

_hot std::string target_(const std::string& operand) // label of a jump / call operand (short .loop -> .loop), empty for a register or a memory operand
{
    static const std::regex label(R"(^(?:(?:short|near|far|strict|rel)\s+)*([A-Za-z_.?$@][\w.?$@#~]*)(?:\s+wrt\s+\S+)?$)", std::regex::icase);
    std::smatch match;
    const std::string text = xstyle::trim(operand);
    if (!std::regex_match(text, match, label) || register_name_(match[1].str())) return "";
    return match[1].str();
}

/* parse */
_hot std::vector<AsmLine> parse_(const xstyle::SourceFile& file)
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
        line.operands = xstyle::split_list(after);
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

} // namespace end
