/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file asm.cpp

File Description:
##  Rules of the assembly (NASM, x86-64): layout, names, declarations,
##  functions (ABI, stack frame and alignment, fall through, unreachable code), syscalls
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/asm/Asm.hpp"
#include "xstyle/Tools.hpp"
#include <filesystem>
#include <set>

/* checks */
_hot void xstyle::check::assembly(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    nasm::header_(file, issues);
    if (file.isGas()) return; // GAS syntax: the header and the generic rules only
    const std::vector<nasm::AsmLine> lines = nasm::parse_(file);
    // The constants and macros of the %include files (found from the directory of the file up to the root of its repository)
    nasm::Included included;
    std::set<std::filesystem::path> seen;
    std::error_code error;
    const std::filesystem::path path = std::filesystem::absolute(file.getPath(), error);
    seen.insert(std::filesystem::weakly_canonical(path, error));
    nasm::included_(lines, file.getLines(), path, path, seen, included);
    const nasm::Constants constants = nasm::constants_(lines, included.constants);
    nasm::sections_(file, lines, issues);
    nasm::data_(file, lines, constants, issues);
    nasm::indentation_(file, lines, issues);
    nasm::comments_(file, lines, issues);
    nasm::case_(file, lines, issues);
    const std::vector<nasm::AsmFunction> functions = nasm::names_(file, lines, issues);
    const std::unordered_set<std::string> noreturn = nasm::noreturn_(lines, functions, constants);
    const std::set<std::size_t> restored = nasm::stack_(file, lines, functions, constants, included.macros, noreturn, issues);
    nasm::Macros macros = included.macros; // the ones of the file win
    for (auto &[name, body]: nasm::macros_(lines))
        macros[name] = std::move(body);
    nasm::unreachable_(file, lines, constants, noreturn, issues);
    nasm::functions_(file, lines, functions, constants, noreturn, macros, restored, issues);
    nasm::instructions_(file, lines, issues);
}
