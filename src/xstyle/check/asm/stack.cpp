/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file stack.cpp

File Description:
##  Assembly (NASM): each function followed path by path (stack alignment, rsp and callee-saved registers restored)
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/asm/Asm.hpp"
#include "xstyle/Tools.hpp"
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <algorithm>
#include <optional>
#include <regex>
#include <deque>
#include <map>
#include <set>

namespace xstyle::check::nasm { // namespace start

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

    _hot inline void prune(void) {if (this->depth) std::erase_if(this->slots, [this](const std::pair<const long, std::string>& slot) {return slot.first > *this->depth;});}; // popped slots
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
_hot static void move_rsp_(StackState& state, const long bytes) // rsp -= bytes
{
    if (state.depth) *state.depth += bytes;
    if (state.misalign) state.misalign = ((*state.misalign - bytes) % 16 + 16) % 16;
    state.prune();
}

_hot static void lose_rsp_(StackState& state) // rsp not known
{
    state.depth.reset();
    state.misalign.reset();
}

_hot static void lose_frame_(StackState& state) // rbp holds no frame
{
    state.frameDepth.reset();
    state.frameMisalign.reset();
}

_hot static void set_saved_(StackState& state, const std::string& reg, const Saved status, const std::size_t line) // the status of a callee-saved register
{
    if (!state.saved.contains(reg)) return;
    if (status != Saved::Changed) {
        state.saved[reg] = status;
        state.changed.erase(reg);
    } else if (state.saved[reg] == Saved::Kept) { // an unknown one stays unknown
        state.saved[reg] = Saved::Changed;
        state.changed[reg] = line;
    }
}

_hot _nodiscard static std::vector<std::string> through_(const std::string& alias)
{
    return alias.empty() ? std::vector<std::string>() : std::vector<std::string>{alias};
}

/* checks: stack */
_hot static void step_push_(StackState& state, const std::string& m, const std::vector<std::string>& ops)
{
    const std::string reg = m == "push" && ops.size() == 1 && family_(ops[0]) == xstyle::lower(xstyle::trim(ops[0])) ? family_(ops[0]) : "";

    move_rsp_(state, 8);
    if (state.depth) state.slots[*state.depth] = state.saved.contains(reg) && state.saved[reg] == Saved::Kept ? reg : "";
}

_hot static void step_pop_(StackState& state, const std::string& m, const std::vector<std::string>& ops, const std::size_t line,
    std::vector<StackFinding>* findings, const std::string& alias)
{
    const std::string reg = m == "pop" && ops.size() == 1 ? family_(ops[0]) : "";

    if (state.saved.contains(reg)) {
        Saved status = Saved::Unknown;
        if (state.depth && state.slots.contains(*state.depth)) {
            const std::string slot = state.slots.at(*state.depth);
            if (slot == reg) status = Saved::Kept;
            else if (slot.empty()) status = Saved::Changed;
            else if (findings)
                findings->push_back({line, "ASM-CALLEE-SAVED", "pop " + reg + " takes the " + slot + " pushed there", "pop in the reverse order of the push", through_(alias)});
        }
        set_saved_(state, reg, status, line);
    }
    if (reg == "rbp") lose_frame_(state);
    if (reg == "rsp") return lose_rsp_(state);
    move_rsp_(state, -8);
}

_hot static void step_call_(const StackState& state, const std::size_t line, std::vector<StackFinding>* findings, const std::string& alias)
{
    if (findings && state.misalign && *state.misalign != 0)
        findings->push_back({line, "ASM-STACK-ALIGN", "call with rsp not 16-byte aligned (8 bytes off" + (!state.depth ? std::string("")
            : *state.depth == 0 ? std::string(", nothing pushed / reserved since the entry") : ", " + std::to_string(*state.depth) + " bytes pushed / reserved since the entry") + ")",
            "push / sub rsp, 8 once more or less before it (System V: rsp + 8 is 16-aligned at the entry of a function, rsp at _start)", through_(alias)});
}

// rsp: sub / add / and / lea / mov rsp, rbp
_hot static void step_rsp_(StackState& state, const std::string& m, const std::vector<std::string>& ops, const Constants& constants)
{
    static const std::regex address(R"(^(?:qword\s+)?\[\s*(rsp|rbp)\s*(?:([+-])(.*))?\]$)", std::regex::icase);
    long value = 0;

    if ((m == "sub" || m == "add") && ops.size() == 2 && evaluate_(ops[1], constants, value)) return move_rsp_(state, m == "sub" ? value : -value);
    if (m == "and" && ops.size() == 2) {
        const bool aligned = evaluate_(ops[1], constants, value) && (value & 15) == 0;
        state.depth.reset();
        state.misalign = aligned ? std::optional<long>(0) : std::nullopt;
        return;
    }
    if (m == "mov" && ops.size() == 2 && xstyle::lower(xstyle::trim(ops[1])) == "rbp") {
        state.depth = state.frameDepth;
        state.misalign = state.frameMisalign;
        state.prune();
        return;
    }
    std::smatch match;
    const std::string source = ops.size() == 2 ? xstyle::trim(ops[1]) : "";
    if (m == "lea" && std::regex_match(source, match, address) && (!match[2].matched || evaluate_(match[3].str(), constants, value))) {
        const long offset = match[2].matched ? (match[2].str() == "-" ? -value : value) : 0; // rsp = base + offset
        if (xstyle::lower(match[1].str()) == "rsp") return move_rsp_(state, -offset);
        state.depth = state.frameDepth ? std::optional<long>(*state.frameDepth - offset) : std::nullopt;
        state.misalign = state.frameMisalign ? std::optional<long>(((*state.frameMisalign + offset) % 16 + 16) % 16) : std::nullopt;
        state.prune();
        return;
    }
    if (writes_(m)) lose_rsp_(state);
}

// The registers written
_hot static void step_written_(StackState& state, const std::string& m, const std::vector<std::string>& ops, const std::string& destination, const std::size_t line)
{
    std::vector<std::string> written;

    if (writes_(m) && !(m == "imul" && ops.size() == 1) && !destination.empty()) written.push_back(destination);
    if ((m == "xchg" || m == "xadd" || m == "mulx") && ops.size() >= 2 && !family_(ops[1]).empty()) written.push_back(family_(ops[1]));
    if (m == "cpuid") written.push_back("rbx");
    for (const std::string& reg: written) {
        if (reg == "rsp") lose_rsp_(state);
        if (reg == "rbp") lose_frame_(state);
        // mov rbx, [rsp + 8] after a mov [rsp + 8], rbx: may be its restore
        const bool restore = m == "mov" && ops.size() == 2 && state.stored.contains(reg) && ops[1].find('[') != std::string::npos;
        set_saved_(state, reg, restore ? Saved::Unknown : Saved::Changed, line);
    }
}

// What an instruction does to the stack and to the callee-saved registers (the problems found added to findings when given)
_hot static void step_(StackState& state, const std::string& m, const std::vector<std::string>& ops, const std::size_t line, const Constants& constants,
    std::vector<StackFinding>* findings, const std::string& alias)
{
    if (m == "push" || m == "pushf" || m == "pushfq") return step_push_(state, m, ops);
    if (m == "pop" || m == "popf" || m == "popfq") return step_pop_(state, m, ops, line, findings, alias);
    if (m == "leave") {
        step_(state, "mov", {"rsp", "rbp"}, line, constants, findings, alias);
        return step_(state, "pop", {"rbp"}, line, constants, findings, alias);
    }
    if (m == "enter") {
        step_(state, "push", {"rbp"}, line, constants, findings, alias);
        step_(state, "mov", {"rbp", "rsp"}, line, constants, findings, alias);
        return step_(state, "sub", {"rsp", ops.empty() ? "0" : ops[0]}, line, constants, findings, alias);
    }
    if (m == "call") return step_call_(state, line, findings, alias);

    const std::string destination = ops.empty() ? "" : family_(ops[0]);
    if (destination == "rsp" && xstyle::lower(xstyle::trim(ops[0])) == "rsp") return step_rsp_(state, m, ops, constants);
    // rbp = rsp: the frame
    if (m == "mov" && destination == "rbp" && ops.size() == 2 && family_(ops[1]) == "rsp") {
        state.frameDepth = state.depth;
        state.frameMisalign = state.misalign;
        return set_saved_(state, "rbp", Saved::Changed, line);
    }
    // mov [rsp + 8], rbx: a callee-saved register kept in the stack without push
    if (m == "mov" && ops.size() == 2 && ops[0].find('[') != std::string::npos && state.saved.contains(family_(ops[1]))) {
        const std::vector<std::string> bases = registers_in_(ops[0]);
        if (std::find(bases.begin(), bases.end(), "rsp") != bases.end() || std::find(bases.begin(), bases.end(), "rbp") != bases.end()) state.stored.insert(family_(ops[1]));
        return;
    }
    step_written_(state, m, ops, destination, line);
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

// The file read for the stack analysis
struct StackFile {
    const std::vector<AsmLine>& lines;
    const Constants& constants;
    const std::unordered_set<std::string>& noreturn;
    Macros macros; // the ones of the %include files, then the ones of the file
    std::unordered_set<std::string> globals;
    std::unordered_set<std::string> externs;
    std::unordered_map<std::string, std::string> exported; // function.label -> its global alias (exit equ _start.exit)
    std::unordered_set<std::string> functionNames;
};

// The paths of a function
struct StackGraph {
    const AsmFunction& function;
    std::vector<std::size_t> code; // its instructions
    std::unordered_map<std::string, std::size_t> labels; // label -> its first instruction
    std::vector<std::pair<std::size_t, std::string>> entries; // other entries: <instruction, global alias>
    std::vector<std::vector<std::size_t>> next; // instructions reached from each one
    std::vector<std::size_t> callers; // paths leading to each one
};

_hot static StackFile stack_file_(const std::vector<AsmLine>& lines, const std::vector<AsmFunction>& functions, const Constants& constants,
    const Macros& included, const std::unordered_set<std::string>& noreturn)
{
    StackFile source{lines, constants, noreturn, included, {}, {}, {}, {}};

    for (auto &[name, body]: macros_(lines))
        source.macros[name] = std::move(body);
    for (const AsmLine& line: lines)
        if (line.kind == Kind::Directive && (line.word == "global" || line.word == "extern"))
            for (const std::string& name: symbols_(line.argument))
                (line.word == "global" ? source.globals : source.externs).insert(name);
    for (const AsmLine& line: lines)
        if (line.kind == Kind::Data && line.word == "equ" && source.globals.contains(line.label) && line.argument.find('.', 1) != std::string::npos) source.exported[line.argument] = line.label;
    for (const AsmFunction& function: functions)
        source.functionNames.insert(function.name);
    return source;
}

// Its instructions; not followed with conditional assembly or times (the lines run are not known)
_hot static bool followed_code_(const std::vector<AsmLine>& lines, StackGraph& graph)
{
    bool followed = true;

    for (std::size_t i = graph.function.start; i < graph.function.end; ++i) {
        const AsmLine& line = lines[i];
        if (line.macro) continue;
        if (line.kind == Kind::Preprocessor && (line.word.starts_with("%if") || line.word.starts_with("%el") || line.word == "%rep")) followed = false;
        if (line.kind == Kind::Data && line.word == "times") followed = false;
        if (line.kind == Kind::Code && !line.mnemonic.empty()) graph.code.push_back(i);
    }
    return followed && !graph.code.empty();
}

_hot static void labels_(const StackFile& source, StackGraph& graph)
{
    const std::vector<std::size_t>& code = graph.code;
    const AsmFunction& function = graph.function;

    for (std::size_t i = function.start; i < function.end; ++i) {
        const AsmLine& line = source.lines[i];
        if (line.macro || line.kind != Kind::Code || line.label.empty()) continue;
        const std::size_t at = static_cast<std::size_t>(std::lower_bound(code.begin(), code.end(), i) - code.begin());
        if (at >= code.size()) continue;
        graph.labels[line.label] = at;
        if (line.label.starts_with(".")) graph.labels[function.name + line.label] = at;
        const std::string full = line.label.starts_with(".") ? function.name + line.label : line.label;
        if (i != function.start && (source.exported.contains(full) || source.globals.contains(full)))
            graph.entries.push_back({at, source.exported.contains(full) ? source.exported.at(full) : full});
    }
}

// The paths: next instruction, jump targets, nothing after a ret / a jmp out of the function / the exit
_hot static void paths_(const StackFile& source, StackGraph& graph)
{
    const std::vector<std::size_t>& code = graph.code;

    graph.next.resize(code.size());
    graph.callers.resize(code.size(), 0);
    for (std::size_t c = 0; c < code.size(); ++c) {
        const AsmLine& line = source.lines[code[c]];
        const std::string target = line.operands.empty() ? "" : target_(line.operands.back());
        if (jump_(line.mnemonic) && graph.labels.contains(target)) graph.next[c].push_back(graph.labels.at(target));
        if (!ends_(source.lines, code[c], source.constants, source.noreturn) && c + 1 < code.size()) graph.next[c].push_back(c + 1);
        for (const std::size_t n: graph.next[c])
            ++graph.callers[n];
    }
}

// A macro (of the file or of an %include file): its lines, %1... replaced by the arguments, the macros it uses expanded too
_hot static void expand_(const StackFile& source, StackState& state, const std::string& mnemonic, const std::vector<std::string>& operands, const std::size_t at,
    std::vector<StackFinding>* findings, const std::string& alias, const std::size_t depth)
{
    static constexpr std::size_t MACRO_DEPTH = 16; // a macro using itself: not expanded deeper

    if (!source.macros.contains(mnemonic) || depth >= MACRO_DEPTH) return step_(state, mnemonic, operands, at, source.constants, findings, alias);
    for (const AsmLine& inner: source.macros.at(mnemonic)) {
        std::vector<std::string> ops = inner.operands;
        for (std::string& op: ops)
            for (std::size_t a = operands.size(); a > 0; --a) {
                const std::string parameter = "%" + std::to_string(a);
                for (std::size_t from = op.find(parameter); from != std::string::npos; from = op.find(parameter, from + operands[a - 1].size()))
                    op.replace(from, parameter.size(), operands[a - 1]);
            }
        expand_(source, state, inner.mnemonic, ops, at, findings, alias, depth + 1);
    }
}

_hot static void run_(const StackFile& source, const StackGraph& graph, StackState& state, const std::size_t c, std::vector<StackFinding>* findings, const std::string& alias)
{
    const std::size_t at = graph.code[c];

    expand_(source, state, source.lines[at].mnemonic, source.lines[at].operands, at, findings, alias, 0);
}

// The states of each instruction from an entry, until nothing changes (bounded: a state only loses what it knows)
_hot static std::vector<std::vector<StackState>> states_(const StackFile& source, const StackGraph& graph, const std::size_t entry, const std::string& alias)
{
    const std::vector<std::size_t>& code = graph.code;
    const bool start = graph.function.name == "_start";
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
        if (c != entry && graph.callers[c] == 0 && add_(in[c], unknown_())) work.push_back(c);

    for (std::size_t rounds = 0; !work.empty() && rounds < 64 * code.size() + 64; ++rounds) {
        const std::size_t c = work.front();
        work.pop_front();
        for (StackState state: std::vector<StackState>(in[c])) {
            run_(source, graph, state, c, nullptr, alias);
            for (const std::size_t n: graph.next[c])
                if (add_(in[n], state) && std::find(work.begin(), work.end(), n) == work.end()) work.push_back(n);
        }
    }
    return in;
}

// At a ret / a tail call: rsp, rbp and the callee-saved registers restored
_hot static void exit_(const StackFile& source, const StackGraph& graph, StackState& state, const std::size_t at, std::vector<StackFinding>& findings)
{
    const AsmLine& line = source.lines[at];
    const std::string& name = graph.function.name;
    const std::string target = line.operands.empty() ? "" : target_(line.operands[0]);
    const bool tail = line.mnemonic == "jmp" && !graph.labels.contains(target) && !source.noreturn.contains(target)
        && (source.functionNames.contains(target) || source.externs.contains(target));

    if (!return_(line.mnemonic) && !tail) return;
    const std::string what = tail ? "jmp " + target + " (tail call)" : line.mnemonic;
    if (state.depth && *state.depth != 0)
        findings.push_back({at, "ASM-STACK-RESTORE", what + " with rsp " + std::to_string(std::abs(*state.depth)) + " bytes " + (*state.depth > 0 ? "below" : "above")
            + " its value at the entry of " + name, *state.depth > 0 ? "pop / add rsp what was pushed / reserved before it" : "more pop / add rsp than push / sub rsp: the return address is lost", {}});
    if (state.saved["rbp"] == Saved::Changed)
        findings.push_back({at, "ASM-STACK-RESTORE", what + " with rbp changed line " + std::to_string(state.changed["rbp"] + 1) + " and not restored", "push rbp before the change, pop rbp (or leave) before it", {}});
    std::string regs;
    std::size_t first = NO_INDEX;
    for (const std::string& reg: {"rbx", "r12", "r13", "r14", "r15"})
        if (state.saved[reg] == Saved::Changed) {
            regs += (regs.empty() ? "" : ", ") + std::string(reg);
            first = std::min(first, state.changed[reg]);
        }
    if (!regs.empty())
        findings.push_back({at, "ASM-CALLEE-SAVED", what + " with " + regs + " changed (line " + std::to_string(first + 1) + ") and not restored",
            "push it at the start of " + name + ", pop it before each ret (System V: rbx, rbp, r12-r15 are kept by the callee)", {}});
}

// The paths from an entry followed, their problems (from the final states) added to the ones found
_hot static void follow_(const StackFile& source, const StackGraph& graph, const std::size_t entry, const std::string& alias,
    std::map<std::pair<std::size_t, std::string>, StackFinding>& found)
{
    const std::vector<std::vector<StackState>> in = states_(source, graph, entry, alias);
    const bool returns = graph.function.name != "_start" && alias.empty();
    std::vector<StackFinding> findings;

    for (std::size_t c = 0; c < graph.code.size(); ++c) {
        for (StackState state: in[c]) {
            if (returns) exit_(source, graph, state, graph.code[c], findings);
            run_(source, graph, state, c, &findings, alias);
        }
    }
    for (const StackFinding& finding: findings) { // one per line and rule: from the entry of the function, else every alias it is called through
        const std::pair<std::size_t, std::string> key = {finding.line, finding.code};
        if (!found.contains(key) || finding.through.empty()) found[key] = finding;
        else if (!found.at(key).through.empty() && std::find(found.at(key).through.begin(), found.at(key).through.end(), alias) == found.at(key).through.end())
            found[key].through.push_back(alias);
    }
}

_hot std::set<std::size_t> stack_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const std::vector<AsmFunction>& functions,
    const Constants& constants, const Macros& included, const std::unordered_set<std::string>& noreturn, xstyle::check::Issues& issues)
{
    // Each function followed from its entry, path by path (a label: the states of its paths merged, what differs is not known any more):
    // rsp 16-aligned at each call, rsp back and rbp, rbx, r12-r15 restored at each ret, the saved registers popped in the reverse order
    // Returns the ret lines reported (ASM-FRAME does not report them again)
    std::set<std::size_t> reported;
    std::map<std::pair<std::size_t, std::string>, StackFinding> found;
    const StackFile source = stack_file_(lines, functions, constants, included, noreturn);

    for (const AsmFunction& function: functions) {
        StackGraph graph{function, {}, {}, {}, {}, {}};
        if (!followed_code_(lines, graph)) continue;
        labels_(source, graph);
        paths_(source, graph);
        follow_(source, graph, 0, "", found);
        for (const std::pair<std::size_t, std::string>& path: graph.entries)
            follow_(source, graph, path.first, path.second, found);
    }
    for (const auto &[key, finding]: found) {
        std::string through;
        for (const std::string& alias: finding.through)
            through += (through.empty() ? " (called through " : ", ") + alias;
        if (finding.code == "ASM-STACK-RESTORE") reported.insert(finding.line);
        const std::size_t column = lines[finding.line].mnemonic.empty() ? 0 : lines[finding.line].mnemonicColumn;
        issues.add(file, finding.line, column, finding.code, finding.message + through + (through.empty() ? "" : ")"), finding.hint);
    }
    return reported;
}

} // namespace end
