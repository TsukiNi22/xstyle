/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file functions.cpp

File Description:
##  Assembly (NASM): functions that never return, unreachable code, frames, fall through, registers comment
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/asm/Asm.hpp"
#include "xstyle/Tools.hpp"
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <regex>
#include <set>

namespace xstyle::check::nasm { // namespace start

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

_hot bool ends_(const std::vector<AsmLine>& lines, const std::size_t i, const Constants& constants, const std::unordered_set<std::string>& noreturn)
{
    // Never goes on to the next line: ret / jmp / hlt / ud2..., the exit syscall, a call of a function that never returns
    const AsmLine& line = lines[i];
    if (terminal_(line.mnemonic)) return true;
    if (line.mnemonic == "call" && !line.operands.empty() && noreturn.contains(target_(line.operands[0]))) return true;
    return exit_syscall_(lines, i, constants);
}

_hot std::unordered_set<std::string> noreturn_(const std::vector<AsmLine>& lines, const std::vector<AsmFunction>& functions, const Constants& constants)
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

_hot void unreachable_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const Constants& constants, const std::unordered_set<std::string>& noreturn,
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
            issues.add(file, i, line.mnemonicColumn, "ASM-UNREACHABLE", "Never run: after the " + lines[after].mnemonic + " line " + std::to_string(after + 1)
                + ", no label before it", "remove it, or put the label that leads here");
            done = true;
        }
        if (after == NO_INDEX && ends_(lines, i, constants, noreturn)) {
            after = i;
            done = false;
        }
    }
}

// What the instructions of a function use
struct FunctionUse {
    std::set<std::string> written;
    std::set<std::string> inputs; // registers read before written
    std::size_t framePush = NO_INDEX; // push rbp / enter
    bool stack = false; // another push / pop, rsp changed, [rbp / [rsp], a call
};

_hot static void inputs_(const AsmLine& line, const std::string& destination, FunctionUse& use) // the registers an instruction reads
{
    static const std::unordered_set<std::string> writeOnly = {"mov", "movzx", "movsx", "movsxd", "movabs", "lea", "pop"};
    const std::string& m = line.mnemonic;
    const std::vector<std::string>& ops = line.operands;
    const bool zeroing = (m == "xor" || m == "sub") && ops.size() == 2 && destination != "" && destination == family_(ops[1]);

    for (std::size_t o = 0; o < ops.size() && !zeroing; ++o) { // xor rax, rax: written, not read
        if (o == 0 && !destination.empty() && (writeOnly.contains(m) || m.starts_with("set"))) continue; // written, not read
        for (const std::string& reg: registers_in_(ops[o]))
            if (!use.written.contains(reg) && reg != "rsp" && reg != "rbp") use.inputs.insert(reg);
    }
    if ((m == "mul" || m == "div" || m == "idiv" || m == "cdq" || m == "cqo" || m == "cdqe" || (m == "imul" && ops.size() == 1)) && !use.written.contains("rax")) use.inputs.insert("rax");
}

_hot static void stack_use_(const AsmLine& line, const std::size_t i, const std::string& destination, FunctionUse& use)
{
    const std::string& m = line.mnemonic;
    const std::vector<std::string>& ops = line.operands;

    if (m == "push" && ops.size() == 1 && !family_(ops[0]).empty()) {
        if (family_(ops[0]) == "rbp" && use.framePush == NO_INDEX) use.framePush = i;
        else use.stack = true;
    }
    if (m == "enter" && use.framePush == NO_INDEX) use.framePush = i; // push rbp / mov rbp, rsp / sub rsp, N
    if ((m == "pop" && (ops.empty() || family_(ops[0]) != "rbp")) || m == "call" || m == "enter") use.stack = true;
    if ((m == "sub" || m == "add" || m == "and") && destination == "rsp") use.stack = true;
    for (const std::string& op: ops)
        for (const std::string& reg: registers_in_(op))
            if (op.find('[') != std::string::npos && (reg == "rsp" || reg == "rbp")) use.stack = true; // [rbp + 8], [esp]
}

_hot _nodiscard static bool read_only_(const std::string& mnemonic) // does not write its first operand
{
    static const std::unordered_set<std::string> readOnly = {"cmp", "test", "push", "bt", "call", "jmp"};
    return readOnly.contains(mnemonic);
}

_hot static void outputs_(const AsmLine& line, const std::string& destination, FunctionUse& use) // the registers an instruction writes
{
    const std::string& m = line.mnemonic;
    const std::vector<std::string>& ops = line.operands;
    std::vector<std::string> outputs;

    if (!destination.empty() && !read_only_(m) && !jump_(m)) outputs.push_back(destination);
    if (m == "xchg" && ops.size() == 2 && !family_(ops[1]).empty()) outputs.push_back(family_(ops[1]));
    if (m == "mul" || m == "div" || m == "idiv" || m == "cqo" || m == "cdq" || (m == "imul" && ops.size() == 1)) outputs.insert(outputs.end(), {"rax", "rdx"});
    if (m == "call" || m == "syscall") outputs.insert(outputs.end(), {"rax", "rcx", "r11"});
    use.written.insert(outputs.begin(), outputs.end());
}

// Registers read before written (its inputs), stack use
_hot static FunctionUse function_use_(const std::vector<AsmLine>& lines, const std::vector<std::size_t>& body)
{
    FunctionUse use;

    for (const std::size_t i: body) {
        const AsmLine& line = lines[i];
        const std::string destination = line.operands.empty() ? "" : family_(line.operands[0]);
        inputs_(line, destination, use);
        stack_use_(line, i, destination, use);
        outputs_(line, destination, use);
    }
    return use;
}

// A pop rbp / leave without push rbp
_hot static void frame_without_push_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const std::vector<std::size_t>& body,
    const AsmFunction& function, xstyle::check::Issues& issues)
{
    bool restoredFrame = false;

    for (const std::size_t i: body) {
        const std::string& m = lines[i].mnemonic;
        if (m == "leave" || (m == "pop" && !lines[i].operands.empty() && family_(lines[i].operands[0]) == "rbp")) restoredFrame = true;
    }
    if (!restoredFrame) return;
    for (const std::size_t i: body)
        if (lines[i].mnemonic == "leave" || lines[i].mnemonic == "pop") {
            if (lines[i].mnemonic == "pop" && family_(lines[i].operands.empty() ? "" : lines[i].operands[0]) != "rbp") continue;
            issues.add(file, i, lines[i].mnemonicColumn, "ASM-FRAME", lines[i].mnemonic + " of rbp without its push rbp in " + function.name,
                "push rbp / mov rbp, rsp at the start, or remove it");
            break;
        }
}

_hot _nodiscard static bool frame_push_(const AsmLine& line)
{
    return line.mnemonic == "enter" || (line.mnemonic == "push" && !line.operands.empty() && family_(line.operands[0]) == "rbp");
}

_hot _nodiscard static bool frame_pop_(const AsmLine& line)
{
    return line.mnemonic == "leave" || (line.mnemonic == "pop" && !line.operands.empty() && family_(line.operands[0]) == "rbp");
}

// The labels an instruction jumps to, the ones of the macro it calls too ("" for a target not known: jmp rax)
_hot static void jumps_(const AsmLine& line, const Macros& macros, std::set<std::string>& targets, const std::size_t depth)
{
    static constexpr std::size_t MACRO_DEPTH = 16; // a macro using itself: not followed deeper

    if (jump_(line.mnemonic)) targets.insert(line.operands.empty() ? "" : target_(line.operands.back()));
    if (depth >= MACRO_DEPTH || !macros.contains(line.mnemonic)) return;
    for (AsmLine inner: macros.at(line.mnemonic)) {
        for (std::string& op: inner.operands) // %1: the argument given
            for (std::size_t a = 0; a < line.operands.size(); ++a)
                if (xstyle::trim(op) == "%" + std::to_string(a + 1)) op = line.operands[a];
        jumps_(inner, macros, targets, depth + 1);
    }
}

// The instructions (positions in body) a path reaches between a push rbp and its pop rbp / leave
_hot static std::set<std::size_t> framed_(const std::vector<AsmLine>& lines, const std::vector<std::size_t>& body, const AsmFunction& function, const Macros& macros)
{
    std::unordered_map<std::string, std::size_t> labels; // label -> its first instruction
    std::vector<std::size_t> work;
    std::set<std::size_t> framed;
    bool followed = true; // conditional assembly: the lines run are not known, every instruction is kept

    for (std::size_t i = function.start; i < function.end; ++i) {
        const AsmLine& line = lines[i];
        if (line.macro) continue;
        if (line.kind == Kind::Preprocessor && (line.word.starts_with("%if") || line.word.starts_with("%el") || line.word == "%rep")) followed = false;
        const std::size_t at = static_cast<std::size_t>(std::lower_bound(body.begin(), body.end(), i) - body.begin());
        if (line.kind != Kind::Code || line.label.empty() || at >= body.size()) continue;
        labels[line.label] = at;
        if (line.label.starts_with(".")) labels[function.name + line.label] = at;
    }
    for (std::size_t b = 0; b < body.size(); ++b) {
        if (!followed) framed.insert(b);
        else if (frame_push_(lines[body[b]])) work.push_back(b + 1);
    }
    while (!work.empty()) {
        const std::size_t b = work.back();
        work.pop_back();
        if (b >= body.size() || frame_pop_(lines[body[b]]) || !framed.insert(b).second) continue;
        std::set<std::string> targets;
        jumps_(lines[body[b]], macros, targets, 0);
        for (const auto &[label, at]: labels)
            if (targets.contains(label) || targets.contains("")) work.push_back(at);
        if (!terminal_(lines[body[b]].mnemonic)) work.push_back(b + 1);
    }
    return framed;
}

// A frame: pop rbp / leave before each ret, a frame not needed
_hot static void frame_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const std::vector<std::size_t>& body, const AsmFunction& function,
    const FunctionUse& use, const Macros& macros, const std::set<std::size_t>& restored, xstyle::check::Issues& issues)
{
    const std::size_t framePush = use.framePush;
    const std::set<std::size_t> framed = framed_(lines, body, function, macros);

    for (std::size_t b = 0; b < body.size(); ++b) {
        if (!lines[body[b]].mnemonic.starts_with("ret") || restored.contains(body[b]) || !framed.contains(b)) continue; // no path with rbp pushed
        bool found = false;
        for (std::size_t k = b; k-- > 0;) {
            const AsmLine& previous = lines[body[k]];
            if (body[k] == framePush || terminal_(previous.mnemonic)) break;
            if (frame_pop_(previous)) {
                found = true;
                break;
            }
        }
        if (!found)
            issues.add(file, body[b], lines[body[b]].mnemonicColumn, "ASM-FRAME", "ret without pop rbp / leave (rbp pushed line " + std::to_string(framePush + 1) + ")",
                "pop rbp (or leave) before the ret");
    }
    if (!use.stack)
        issues.add(file, framePush, lines[framePush].mnemonicColumn, "ASM-FRAME-UNUSED", "Stack frame of " + function.name + " not needed (no other push / pop, no call, rsp and [rbp] unused)",
            "remove push rbp / mov rbp, rsp and its pop rbp");
}

_hot _nodiscard static bool returns_value_(const std::vector<AsmLine>& lines, const std::vector<std::size_t>& body) // rax set before a ret
{
    for (std::size_t b = 0; b < body.size(); ++b) {
        if (!lines[body[b]].mnemonic.starts_with("ret")) continue;
        for (std::size_t k = b; k-- > 0;) {
            const AsmLine& previous = lines[body[k]];
            if (terminal_(previous.mnemonic) || jump_(previous.mnemonic)) break;
            if (previous.mnemonic == "call" || previous.mnemonic == "syscall" || (!previous.operands.empty() && family_(previous.operands[0]) == "rax"
                && !read_only_(previous.mnemonic)))
                return true;
        }
    }
    return false;
}

// Its registers on the line of its label: ; in: rdi, rsi | out: rax
_hot static void registers_comment_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const std::vector<std::size_t>& body,
    const AsmFunction& function, const std::set<std::string>& inputs, xstyle::check::Issues& issues)
{
    if (lines[function.start].comment) return;
    const bool output = returns_value_(lines, body);
    std::string in;

    for (const std::string& reg: {"rdi", "rsi", "rdx", "rcx", "r8", "r9", "rax", "rbx", "r10", "r11", "r12", "r13", "r14", "r15"})
        if (inputs.contains(reg)) in += (in.empty() ? "" : ", ") + std::string(reg);
    const std::string comment = "; in: " + (in.empty() ? std::string("-") : in) + " | out: " + (output ? "rax" : "-");
    xstyle::Fix fix = xstyle::check::replace_line(function.start, file.getLines()[function.start].substr(0, lines[function.start].codeEnd) + " " + comment);
    fix.unsafe = true; // registers guessed from the code: check them
    issues.add(file, function.start, lines[function.start].labelColumn, "ASM-REG-COMMENT", "Function " + function.name + " without the comment of its registers", "", fix);
}

/* checks: functions */
_hot void functions_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const std::vector<AsmFunction>& functions, const Constants& constants,
    const std::unordered_set<std::string>& noreturn, const Macros& macros, const std::set<std::size_t>& restored, xstyle::check::Issues& issues)
{
    for (std::size_t f = 0; f < functions.size(); ++f) {
        const AsmFunction& function = functions[f];
        std::vector<std::size_t> body; // its instruction lines (not the ones of a macro defined in it)
        for (std::size_t i = function.start; i < function.end; ++i)
            if (!lines[i].macro && !lines[i].mnemonic.empty()) body.push_back(i);
        if (body.empty()) continue;

        // Stack frame: push rbp ... pop rbp / leave before each ret
        const FunctionUse use = function_use_(lines, body);
        if (use.framePush == NO_INDEX) frame_without_push_(file, lines, body, function, issues);
        else frame_(file, lines, body, function, use, macros, restored, issues);

        // Fall through: the last instruction never continues into the next function
        const AsmLine& last = lines[body.back()];
        if (!ends_(lines, body.back(), constants, noreturn))
            issues.add(file, body.back(), last.mnemonicColumn, "ASM-FALLTHROUGH",
                f + 1 < functions.size() && functions[f + 1].start == function.end ? "Function " + function.name + " falls through into " + functions[f + 1].name : "Function " + function.name + " ends without ret / jmp",
                "end it with ret (or jmp / the exit syscall)");

        registers_comment_(file, lines, body, function, use.inputs, issues);
    }
}

} // namespace end
