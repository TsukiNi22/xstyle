/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file names.cpp

File Description:
##  Assembly (NASM): names (constants, data labels, functions, local labels)
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/asm/Asm.hpp"
#include "xstyle/Tools.hpp"
#include <unordered_map>
#include <unordered_set>
#include <cctype>
#include <regex>

namespace xstyle::check::nasm { // namespace start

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

// The labels of a file and how they are used
struct LabelUses {
    std::unordered_set<std::string> globals;
    std::unordered_map<std::string, std::size_t> calls; // label -> referenced by a call / a non jump instruction
    std::unordered_map<std::string, std::vector<std::size_t>> jumps; // label -> lines jumping to it
    std::vector<std::pair<std::size_t, std::string>> codeLabels; // <line, name> of the non local labels of the text sections
};

_hot static std::unordered_set<std::string> defined_(const std::vector<AsmLine>& lines) // labels of the file and extern
{
    std::unordered_set<std::string> symbols;

    for (const AsmLine& line: lines) {
        if (line.kind == Kind::Code && !line.label.empty()) symbols.insert(line.label);
        if (line.kind == Kind::Data && line.word != "equ" && !line.label.empty()) symbols.insert(line.label);
        if (line.kind == Kind::Directive && line.word == "extern")
            for (const std::string& name: symbols_(line.argument))
                symbols.insert(name);
    }
    return symbols;
}

// Names (a leading / trailing _ always allowed): equ in UPPER_SNAKE, %define / %xdefine / %assign / %macro in snake_case or UPPER_SNAKE,
// an alias of a label (exit equ _start.exit) named like a label
_hot static void constant_name_(const xstyle::SourceFile& file, const std::size_t i, const AsmLine& line, const std::unordered_set<std::string>& symbols,
    xstyle::check::Issues& issues)
{
    static const std::regex identifier(R"(^[A-Za-z_.?$@][\w.?$@#~]*$)");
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
    if (constant.empty() || constant.find('%') != std::string::npos || valid) return; // a name built by a macro (%1_size) is not checked
    const std::size_t column = file.getCode()[i].find(constant);
    issues.add(file, i, column == std::string::npos ? 0 : column, "ASM-CONST-NAME",
        alias ? "Alias " + constant + " of the label " + line.argument + " not in snake_case" : macro ? "Macro " + constant + " not in snake_case / UPPER_SNAKE"
            : "Constant " + constant + " not in UPPER_SNAKE",
        alias ? "rename it " + to_snake_(constant) + " (named like a label)" : macro ? "rename it in snake_case or UPPER_SNAKE (a leading / trailing _ allowed)"
            : "rename it in UPPER_SNAKE (a leading / trailing _ allowed)");
}

// Data labels: snake_case without leading _, never a register name
_hot static void data_name_(const xstyle::SourceFile& file, const std::size_t i, const AsmLine& line, xstyle::check::Issues& issues)
{
    static const std::regex data(R"(^[a-z][a-z0-9_]*$)");

    if (line.kind != Kind::Data || line.word == "equ" || line.label.empty() || (std::regex_match(line.label, data) && !register_name_(line.label))) return;
    const std::string snake = to_snake_(line.label);
    const std::string suggestion = snake.find_first_not_of('_') == std::string::npos ? snake : snake.substr(snake.find_first_not_of('_'));
    issues.add(file, i, line.labelColumn, "ASM-DATA-NAME",
        "Data label " + line.label + (register_name_(line.label) ? " is a register name" : line.label.starts_with("_") ? " starts with _" : " not in snake_case"),
        register_name_(line.label) ? "rename it (" + line.label + "_value...)" : "rename it " + suggestion);
}

_hot static void references_(const std::size_t i, const AsmLine& line, LabelUses& uses) // the labels an instruction refers to
{
    for (const std::string& operand: line.operands) {
        const std::string target = xstyle::trim(operand.substr(operand.find_last_of(" [") == std::string::npos ? 0 : operand.find_last_of(" [") + 1));
        const std::string name = target.substr(0, target.find_first_of("]+-*"));
        if (jump_(line.mnemonic)) uses.jumps[name].push_back(i);
        else uses.calls[name] = i;
    }
}

// Each code label: a function (called, global, referenced) or a jump label of the function above it
_hot static std::vector<AsmFunction> labelled_functions_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const LabelUses& uses,
    xstyle::check::Issues& issues)
{
    const std::vector<std::pair<std::size_t, std::string>>& codeLabels = uses.codeLabels;
    std::vector<AsmFunction> functions;

    for (std::size_t k = 0; k < codeLabels.size(); ++k) {
        const auto &[line, name] = codeLabels[k];
        const bool global = uses.globals.contains(name);
        const std::size_t next = k + 1 < codeLabels.size() ? codeLabels[k + 1].first : lines.size();
        bool jumpLabel = !global && !uses.calls.contains(name) && uses.jumps.contains(name) && !functions.empty();
        if (jumpLabel)
            for (const std::size_t from: uses.jumps.at(name)) // only from the function above it or from its own lines (a loop)
                jumpLabel = jumpLabel && from > functions.back().start && from < next;
        if (jumpLabel) {
            issues.add(file, line, lines[line].labelColumn, "ASM-LOCAL-LABEL", "Jump label " + name + " not local", "." + to_snake_(name.starts_with("_") ? name.substr(1) : name)
                + ": (a label only jumped to from its function)");
            continue;
        }
        if (!functions.empty()) functions.back().end = line;
        functions.push_back({name, line, lines.size(), global});
        if (name != "_start" && name != "main" && !snake_(name))
            issues.add(file, line, lines[line].labelColumn, "ASM-LABEL-NAME", "Label " + name + " not in snake_case", "rename it " + to_snake_(name));
    }
    // A function ends at the next section too
    for (AsmFunction& function: functions)
        for (std::size_t i = function.start + 1; i < function.end; ++i)
            if (lines[i].kind == Kind::Section) {
                function.end = i;
                break;
            }
    return functions;
}

/* checks: names */
_hot std::vector<AsmFunction> names_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues)
{
    static const std::regex local(R"(^\.\.?@?[a-z][a-z0-9_]*$)");
    const std::unordered_set<std::string> symbols = defined_(lines);
    LabelUses uses;
    std::string section;

    for (std::size_t i = 0; i < lines.size(); ++i) {
        const AsmLine& line = lines[i];
        if (line.kind == Kind::Section) section = section_name_(line);
        if (line.kind == Kind::Directive && line.word == "global")
            for (const std::string& name: symbols_(line.argument))
                uses.globals.insert(name);

        constant_name_(file, i, line, symbols, issues);
        data_name_(file, i, line, issues);

        if (line.kind == Kind::Code && !line.macro && !line.label.empty() && !line.label.starts_with(".") && (section.starts_with(".text") || section.empty()))
            uses.codeLabels.push_back({i, line.label});
        if (!line.mnemonic.empty()) references_(i, line, uses);
    }
    std::vector<AsmFunction> functions = labelled_functions_(file, lines, uses, issues);

    // Local labels: .snake_case
    for (std::size_t i = 0; i < lines.size(); ++i)
        if (lines[i].kind == Kind::Code && lines[i].label.starts_with(".") && !std::regex_match(lines[i].label, local))
            issues.add(file, i, lines[i].labelColumn, "ASM-LABEL-NAME", "Local label " + lines[i].label + " not in snake_case",
                "rename it ." + to_snake_(lines[i].label.substr(1)));
    return functions;
}

} // namespace end
