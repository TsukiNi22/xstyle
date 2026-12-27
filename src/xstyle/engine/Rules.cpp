/**************************************************************\
Edition:
##  @date 06/10/2026 by @author Tsukini

File Name:
##  @file Rules.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/engine/Rules.hpp"
#include "xstyle/Tools.hpp"
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>
#include <regex>

/* catalogue */
_cold const std::vector<xstyle::Rule>& xstyle::rules(void)
{
    static const std::vector<xstyle::Rule> catalogue = {
        // Mandatory (always displayed, never counted: not in the exit status, the hooks nor the totals)
        {"R34",                xstyle::Severity::Mandatory,    xstyle::FixMode::Force,  "*",            "Rule 34: if it exists, there is porn of it. No exceptions"},

        // Generic (every language)
        {"G-CRLF",             xstyle::Severity::Major,        xstyle::FixMode::Auto,   "*",            "Windows line endings (CRLF), use LF"},
        {"G-TAB",              xstyle::Severity::Major,        xstyle::FixMode::Auto,   "*",            "Tab used for the indentation, use 4 spaces (except Makefile recipes)"},
        {"G-TRAILING",         xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "*",            "Trailing whitespace"},
        {"G-EMPTY-LINES",      xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "*",            "Two or more consecutive empty lines, one is the maximum"},
        {"G-EOF-NEWLINE",      xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "*",            "No newline at the end of the file"},
        {"G-EOF-EMPTY",        xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "*",            "Empty lines at the end of the file"},
        {"G-TODO",             xstyle::Severity::Minor,        xstyle::FixMode::Manual, "*",            "TODO / FIXME / XXX tag, describe the limitation in a normal comment instead"},
        {"G-UNUSED-IGNORE",    xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "*",            "Suppression comment (xstyle: ignore / ignore-next / ignore-file / off) that silences nothing, remove it"},
        {"G-INDENT",           xstyle::Severity::Negligible,   xstyle::FixMode::Manual, "cpp,c,py,sh,lua,js,rs,cmake", "Indentation that is not a multiple of 4 spaces"},

        // C++
        {"CPP-USING-NAMESPACE", xstyle::Severity::Unforgivable, xstyle::FixMode::Manual, "cpp",         "using namespace, always write the fully qualified names"},
        {"CPP-GUARD-MISSING",  xstyle::Severity::Major,        xstyle::FixMode::Auto,   "cpp",          "Header without include guard (#ifndef NAME_H / #define NAME_H)"},
        {"CPP-PRAGMA-ONCE",    xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "cpp",          "#pragma once instead of the include guard NAME_H"},
        {"CPP-GUARD-NAME",     xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "cpp",          "Include guard not named after the file (Name.hpp -> NAME_H)"},
        {"CPP-ENDIF-COMMENT",  xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "cpp",          "Guard #endif without its /* NAME_H */ comment"},
        {"CPP-PREPRO-INDENT",  xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "cpp",          "#if block not at the indent of the code around with its content one level more (directives: 4 per #if / guard level)"},
        {"CPP-HEADER",         xstyle::Severity::Minor,        xstyle::FixMode::Ask,    "cpp",          "Missing file header (cpp-class scripts/header.py)"},
        {"CPP-HEADER-FILE",    xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "cpp",          "@file of the header is not the name of the file"},
        {"CPP-NULL",           xstyle::Severity::Major,        xstyle::FixMode::Auto,   "cpp",          "NULL instead of nullptr"},
        {"CPP-C-CAST",         xstyle::Severity::Major,        xstyle::FixMode::Auto,   "cpp",          "C cast, use static_cast (only (void) is allowed)"},
        {"CPP-AUTO",           xstyle::Severity::Major,        xstyle::FixMode::Manual, "cpp",          "auto, write the type (allowed: iterators, structured bindings)"},
        {"CPP-USING-STD",      xstyle::Severity::Major,        xstyle::FixMode::Manual, "cpp",          "using std::x, always write std::x"},
        {"CPP-TYPEDEF",        xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "cpp",          "typedef, use using Name = Type"},
        {"CPP-BRACE-FUNCTION", xstyle::Severity::Major,        xstyle::FixMode::Auto,   "cpp",          "Function opening brace on the signature line, it goes on its own line"},
        {"CPP-BRACE-OWN-LINE", xstyle::Severity::Major,        xstyle::FixMode::Auto,   "cpp",          "Opening brace of a class / namespace / control block on its own line, it goes on the same line"},
        {"CPP-ELSE-LINE",      xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "cpp",          "else / catch not on the closing brace line (} else {)"},
        {"CPP-KEYWORD-SPACE",  xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "cpp",          "No space between if / for / while / switch / catch and the parenthesis"},
        {"CPP-PAREN-SPACE",    xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "cpp",          "Space inside the parentheses of a control statement"},
        {"CPP-COLON-SPACE",    xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "cpp",          "Space before ':' of a range-for, an inheritance or an enum base"},
        {"CPP-PTR-REF",        xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "cpp",          "& / * glued to the name instead of the type (const T& name, char* buf)"},
        {"CPP-VOID-PARAM",     xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "cpp",          "Empty parameter list, write (void)"},
        {"CPP-THIS",           xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "cpp",          "Member accessed without this->"},
        {"CPP-NAMESPACE-NESTED", xstyle::Severity::Minor,      xstyle::FixMode::Manual, "cpp",          "Nested namespace blocks, use namespace a::b {"},
        {"CPP-NAMESPACE-COMMENT", xstyle::Severity::Negligible, xstyle::FixMode::Auto,   "cpp",          "Namespace block without // namespace start / // namespace end"},
        {"CPP-NAMESPACE-INDENT", xstyle::Severity::Minor,      xstyle::FixMode::Manual, "cpp",          "Content of a namespace indented (it is not)"},
        {"CPP-INCLUDE-ORDER",  xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "cpp",          "Include order: personal libs (+ defines), project, external; longest name first"},
        {"CPP-CLASS-NAME",     xstyle::Severity::Major,        xstyle::FixMode::Manual, "cpp",          "Class / struct / enum not in PascalCase"},
        {"CPP-MEMBER-NAME",    xstyle::Severity::Minor,        xstyle::FixMode::Manual, "cpp",          "Class data member not named _camelCase"},
        {"CPP-MACRO-NAME",     xstyle::Severity::Minor,        xstyle::FixMode::Manual, "cpp",          "Macro not in UPPER_SNAKE (or _lower for attribute / section macros)"},
        {"CPP-ONE-LINER",      xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "cpp",          "One-liner body not written {statement}; (an empty one: { /* Nothing */ };)"},
        {"CPP-EMPTY-BODY",     xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "cpp",          "Empty constructor / destructor / operator of a class on several lines (one line: sig: init { /* Nothing */ }; // comment)"},
        {"CPP-ONELINER-ALIGN", xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "cpp",          "One-liner functions of a group not aligned tight: their { right after the longest signature + 1 (lengths far apart: one column per level of 2+ lines)"},
        {"CPP-INIT-COLON",     xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "cpp",          "Init list on the line of its constructor: its : glued to the ) (Name(int a): _a{a})"},
        {"CPP-ACCESS-ORDER",   xstyle::Severity::Negligible,   xstyle::FixMode::Manual, "cpp",          "public before private / protected in a class"},
        {"CPP-SINGLE-STATEMENT", xstyle::Severity::Minor,      xstyle::FixMode::Manual, "cpp",          "Single statement function defined in the .cpp, define it inline in the header"},
        {"CPP-DOXYGEN",        xstyle::Severity::Minor,        xstyle::FixMode::Manual, "cpp",          "Doxygen comment (@brief, @param, ///, /**), short plain comments only"},
        {"CPP-UNCHECKED-RETURN", xstyle::Severity::Minor,      xstyle::FixMode::Manual, "cpp",          "Result of a function returning a value ignored (free functions of the project, libc / POSIX): use it or cast the call to (void)"},

        // C++ comments (cpp-comments)
        {"CPP-INCLUDE-COMMENT", xstyle::Severity::Minor,      xstyle::FixMode::Manual, "cpp",          "Include of a header without its trailing comment listing what is used"},
        {"CPP-COMMENT-ALIGN",  xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "cpp",          "Trailing comments of an include block not aligned on one column"},
        {"CPP-EMPTY-SECTION",  xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "cpp",          "Section separator / class block with nothing linked to it"},
        {"CPP-CLASS-BLOCK",    xstyle::Severity::Minor,        xstyle::FixMode::Manual, "cpp",          "Declaration in the wrong class block: Pre-Function = declared only (body in the .cpp), Function = defined in the header, Constructor / Destructor = theirs, data members before the blocks (Operator: free)"},
        {"CPP-ORPHAN-GROUP",   xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "cpp",          "/* group */ label with nothing under it"},

        // C (the layout rules of the C++ on the .c and the .h of a C project, then the C ones)
        {"C-GUARD-MISSING",    xstyle::Severity::Major,        xstyle::FixMode::Auto,   "c",            "Header without include guard (#ifndef NAME_H / #define NAME_H)"},
        {"C-PRAGMA-ONCE",      xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "c",            "#pragma once instead of the include guard NAME_H"},
        {"C-GUARD-NAME",       xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "c",            "Include guard not named after the file (name.h -> NAME_H)"},
        {"C-ENDIF-COMMENT",    xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "c",            "Guard #endif without its /* NAME_H */ comment"},
        {"C-PREPRO-INDENT",    xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "c",            "#if block not at the indent of the code around with its content one level more (directives: 4 per #if / guard level)"},
        {"C-HEADER",           xstyle::Severity::Minor,        xstyle::FixMode::Ask,    "c",            "Missing file header (XARTANIA banner, none or a text: asked by --fix, like the C++)"},
        {"C-HEADER-FILE",      xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "c",            "@file of the header is not the name of the file"},
        {"C-BRACE-FUNCTION",   xstyle::Severity::Major,        xstyle::FixMode::Auto,   "c",            "Function opening brace on the signature line, it goes on its own line"},
        {"C-BRACE-OWN-LINE",   xstyle::Severity::Major,        xstyle::FixMode::Auto,   "c",            "Opening brace of a struct / union / enum / control block on its own line, it goes on the same line"},
        {"C-ELSE-LINE",        xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "c",            "else not on the closing brace line (} else {)"},
        {"C-KEYWORD-SPACE",    xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "c",            "No space between if / for / while / switch and the parenthesis"},
        {"C-PAREN-SPACE",      xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "c",            "Space inside the parentheses of a control statement"},
        {"C-PTR-REF",          xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "c",            "* glued to the name instead of the type (char* buf, like the C++)"},
        {"C-VOID-PARAM",       xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "c",            "Empty parameter list, write (void)"},
        {"C-INCLUDE-ORDER",    xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "c",            "Include order: personal libs (+ defines), project, external; longest name first"},
        {"C-MACRO-NAME",       xstyle::Severity::Minor,        xstyle::FixMode::Manual, "c",            "Macro not in UPPER_SNAKE (or _lower for attribute / section macros)"},
        {"C-DOXYGEN",          xstyle::Severity::Minor,        xstyle::FixMode::Manual, "c",            "Doxygen comment (@brief, @param, ///, /**), short plain comments only"},
        {"C-INCLUDE-COMMENT",  xstyle::Severity::Minor,        xstyle::FixMode::Manual, "c",            "Include of a header without its trailing comment listing what is used"},
        {"C-COMMENT-ALIGN",    xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "c",            "Trailing comments of an include block not aligned on one column"},
        {"C-EMPTY-SECTION",    xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "c",            "Section separator with nothing linked to it"},
        {"C-ORPHAN-GROUP",     xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "c",            "/* group */ label with nothing under it"},
        {"C-UNCHECKED-RETURN", xstyle::Severity::Minor,        xstyle::FixMode::Manual, "c",            "Result of a function returning a value ignored (functions of the project, libc / POSIX): use it or cast the call to (void)"},
        {"C-TYPE-NAME",        xstyle::Severity::Major,        xstyle::FixMode::Manual, "c",            "struct / union / enum not in snake_case ending with _s / _u / _e, typedef not ending with _t, enum value not in UPPER_SNAKE"},
        {"C-TYPEDEF",          xstyle::Severity::Minor,        xstyle::FixMode::Manual, "c",            "struct / union / enum of a header without its typedef (typedef struct x_s {...} x_t;)"},
        {"C-MEMBER-NAME",      xstyle::Severity::Minor,        xstyle::FixMode::Manual, "c",            "Field of a struct / union not in snake_case"},
        {"C-NULL",             xstyle::Severity::Major,        xstyle::FixMode::Auto,   "c",            "nullptr instead of NULL"},
        {"C-AUTO",             xstyle::Severity::Major,        xstyle::FixMode::Manual, "c",            "auto / __auto_type, write the type"},
        {"C-ONE-LINER",        xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "c",            "One-liner body of a header not written {statement} (an empty one: { /* Nothing */ }), no ; after it like in C++: not ISO C"},
        {"C-ONELINER-ALIGN",   xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "c",            "One-liner functions of a group not aligned tight: their { right after the longest signature + 1 (lengths far apart: one column per level)"},
        {"C-FUNC-NAME",        xstyle::Severity::Minor,        xstyle::FixMode::Manual, "c",            "Function, parameter or variable not in snake_case (global const: UPPER_SNAKE allowed)"},
        {"C-PTR-CHECK",        xstyle::Severity::Minor,        xstyle::FixMode::Manual, "c",            "Pointer parameter of a non static function dereferenced (p->, p[, *p) before being checked (if (!ptr) return KO;)"},
        {"C-FUNC-LENGTH",      xstyle::Severity::Minor,        xstyle::FixMode::Manual, "c",            "Function body longer than 40 lines of code (empty and comment lines not counted)"},
        {"C-NESTING",          xstyle::Severity::Minor,        xstyle::FixMode::Manual, "c",            "Control blocks (if / for / while / switch / do / else) nested more than 4 levels deep (a bare { } is not a level)"},

        // Assembly (NASM x86-64; a GAS file only gets ASM-HEADER and the generic rules)
        {"ASM-HEADER",         xstyle::Severity::Minor,        xstyle::FixMode::Ask,    "asm",          "Missing file header (;** lines: Edition, File Name, File Description; XARTANIA banner, none or a text, asked by --fix)"},
        {"ASM-HEADER-FILE",    xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "asm",          "File name of the header (;File Name: / @file) is not the name of the file"},
        {"ASM-SECTION-ORDER",  xstyle::Severity::Minor,        xstyle::FixMode::Manual, "asm",          "Sections not in the order .data, .rodata, .bss, .text"},
        {"ASM-SYMBOL-DECL",    xstyle::Severity::Minor,        xstyle::FixMode::Manual, "asm",          "global without its label in the file, extern never used (written anywhere)"},
        {"ASM-INDENT",         xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "asm",          "Indentation: section / function label at 0, their content at 4 (the items under a data label: 4 or 8, like the first one); a loop label at the level of its code, its body (up to its last backward jump) one more; another local label (.exit) one level less than the code around it; a comment alone on its line is not checked"},
        {"ASM-COMMENT-ALIGN",  xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "asm",          "Trailing ; comments of consecutive lines not aligned on one column (only when 3 lines or more end on the column; lines already aligned together kept, a line can join them; up to 3 spaces before a moved ; once aligned: minor, 4-5: negligible, 6 or more: not reported)"},
        {"ASM-CASE",           xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "asm",          "Mnemonic, register, size or directive not in lower case (MOV RAX -> mov rax)"},
        {"ASM-LABEL-NAME",     xstyle::Severity::Minor,        xstyle::FixMode::Manual, "asm",          "Label not in snake_case (local: .snake_case), a leading / trailing _ allowed (_name, ._name)"},
        {"ASM-LOCAL-LABEL",    xstyle::Severity::Minor,        xstyle::FixMode::Manual, "asm",          "Label only jumped to from its function: make it local (.name)"},
        {"ASM-CONST-NAME",     xstyle::Severity::Minor,        xstyle::FixMode::Manual, "asm",          "equ constant not in UPPER_SNAKE (the size of a data item, msg_size equ $ - msg, may be snake_case), %define / %assign / %macro not in snake_case / UPPER_SNAKE (a leading / trailing _ allowed), alias of a label (exit equ _start.exit) not in snake_case"},
        {"ASM-DATA-NAME",      xstyle::Severity::Minor,        xstyle::FixMode::Manual, "asm",          "Data label (.data / .rodata / .bss) not in snake_case (a leading / trailing _ allowed) or named like a register"},
        {"ASM-DATA-ALIGN",     xstyle::Severity::Unforgivable, xstyle::FixMode::Force,  "asm",          "Data item (dw / dd / dq / do / dy / dz, resX, times) not aligned on its size in its section (offset counted from the start of the section, align / alignb followed, constants of the %include files evaluated) or in a section aligned on less (NASM: .data / .rodata / .bss 4, another name 1): alignb N inserted before it with --force"},
        {"ASM-DATA-STRADDLE",  xstyle::Severity::Unforgivable, xstyle::FixMode::Force,  "asm",          "Small data item (2 to 8 bytes: resb 2, dw 1, 2, resd 1 after a resb 1...) crossing an 8 bytes boundary in its section (resb 7 then resb 2), or able to cross it because its section is aligned on less than 8: read / written in two parts (not atomic, split lock); a padding-free order of the section proposed when one exists, alignb N (next power of 2 of its size) inserted before it with --force"},
        {"ASM-DATA-SIZE",      xstyle::Severity::Unforgivable, xstyle::FixMode::Manual, "asm",          "global name:data N whose N is not the number of bytes reserved after name (up to the next label, align or section): a C extern / copy relocation reads or copies N bytes"},
        {"ASM-DATA-OVERFLOW",  xstyle::Severity::Unforgivable, xstyle::FixMode::Manual, "asm",          "db / dw / dd value (constant expression) out of the range of its unit (db 256, dw -40000): NASM only warns and keeps the low bytes"},
        {"ASM-REG-COMMENT",    xstyle::Severity::Minor,        xstyle::FixMode::Force,  "asm",          "Function label without the comment of its registers (; in: rdi, rsi | out: rax), written from the registers read / written with --force"},
        {"ASM-FALLTHROUGH",    xstyle::Severity::Major,        xstyle::FixMode::Manual, "asm",          "Function falling through into the next one (its last instruction is not ret / jmp / the exit syscall / a call that never returns)"},
        {"ASM-CALLEE-SAVED",   xstyle::Severity::Unforgivable, xstyle::FixMode::Manual, "asm",          "Function (_start excepted) changing rbx or r12-r15 without restoring it before a ret, or popping the saved registers in the wrong order (System V ABI)"},
        {"ASM-STACK-RESTORE",  xstyle::Severity::Unforgivable, xstyle::FixMode::Manual, "asm",          "ret (or tail jmp) with rsp not back at its entry value (push / sub rsp not undone) or rbp changed and not restored"},
        {"ASM-STACK-ALIGN",    xstyle::Severity::Major,        xstyle::FixMode::Manual, "asm",          "call with rsp not 16-byte aligned (System V: rsp + 8 is 16-aligned at the entry of a function, rsp at _start); the macros and constants of the %include files are followed"},
        {"ASM-UNREACHABLE",    xstyle::Severity::Major,        xstyle::FixMode::Manual, "asm",          "Instructions never run: after ret / jmp / the exit syscall / a call that never returns, before the next label (ud2 / int3 / hlt / nop ignored)"},
        {"ASM-FRAME",          xstyle::Severity::Major,        xstyle::FixMode::Manual, "asm",          "push rbp without pop rbp / leave before a ret reached after it (the jumps are followed), or pop rbp / leave without push rbp"},
        {"ASM-FRAME-UNUSED",   xstyle::Severity::Negligible,   xstyle::FixMode::Manual, "asm",          "Stack frame (push rbp / mov rbp, rsp) of a function using no stack: no other push / pop, no call, no [rbp] / [rsp], rsp unchanged"},
        {"ASM-SYSCALL-COMMENT", xstyle::Severity::Minor,      xstyle::FixMode::Auto,   "asm",          "mov rax, N of a syscall without the comment of its name (; write), written by --fix"},
        {"ASM-ZERO-XOR",       xstyle::Severity::Negligible,   xstyle::FixMode::Force,  "asm",          "mov reg, 0: xor reg, reg (shorter; the flags change: --force)"},

        // CMake (cmake-style)
        {"CMAKE-SECTION-ORDER", xstyle::Severity::Minor,      xstyle::FixMode::Manual, "cmake",        "Sections not in the cmake-style order"},
        {"CMAKE-BANNER",       xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "cmake",        "Section banner not '# ' + 25 '='"},
        {"CMAKE-COMPILER-ORDER", xstyle::Severity::Major,     xstyle::FixMode::Force,  "cmake",        "set(CMAKE_CXX_COMPILER) after project(): ignored, it goes before"},
        {"CMAKE-GLOB-SOURCES", xstyle::Severity::Major,        xstyle::FixMode::Manual, "cmake",        "Sources collected with file(GLOB), list them in set(SRC ...)"},
        {"CMAKE-UNREGISTERED", xstyle::Severity::Major,        xstyle::FixMode::Force,  "cmake",        "Source file of src/ missing from set(SRC ...)"},

        // libutils (installed and used by the project)
        {"LU-INCLUDE",         xstyle::Severity::Major,        xstyle::FixMode::Auto,   "cpp",          "libutils header included directly, use #define _Section + <utils/utils.hpp>"},
        {"LU-BARE-INCLUDE",    xstyle::Severity::Major,        xstyle::FixMode::Auto,   "cpp",          "<utils/utils.hpp> without any #define _Section before it"},
        {"LU-SECTION",         xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "cpp",          "libutils section used without its #define before <utils/utils.hpp>"},
        {"LU-ATTRIBUTE",       xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "cpp",          "Standard attribute with a libutils macro equivalent ([[nodiscard]] -> _nodiscard)"},
        {"LU-MIGRATION",       xstyle::Severity::Major,        xstyle::FixMode::Auto,   "cpp",          "Deprecated libutils name (migration alias), use the new name"},
        {"LU-EXCEPTION",       xstyle::Severity::Major,        xstyle::FixMode::Manual, "cpp",          "Standard exception thrown, use utils::exception::ErrorException"},
        {"LU-ARGS",            xstyle::Severity::Minor,        xstyle::FixMode::Manual, "cpp",          "Arguments parsed by hand, use utils::arguments::ArgParser"},
        {"LU-ANSI",            xstyle::Severity::Minor,        xstyle::FixMode::Manual, "cpp",          "Raw ANSI escape sequence, use utils::iomanip"},
        {"LU-SOCKET",          xstyle::Severity::Minor,        xstyle::FixMode::Manual, "cpp",          "Raw BSD socket, use utils::network (TCPSocket, Server, Client)"},
        {"LU-SYSCALL",         xstyle::Severity::Minor,        xstyle::FixMode::Manual, "cpp",          "Raw pipe / dup / fork / epoll / shm / dlopen, use utils::encapsulation"},
        {"LU-THREADS",         xstyle::Severity::Minor,        xstyle::FixMode::Manual, "cpp",          "Hand made thread pool, use utils::pool::Cluster or utils::system::Scheduler"},
        {"LU-ANGLE",           xstyle::Severity::Minor,        xstyle::FixMode::Manual, "cpp",          "Degree / radian conversion by hand, use utils::math::trigo"},
        {"LU-BASE64",          xstyle::Severity::Minor,        xstyle::FixMode::Manual, "cpp",          "Hand made base64, use utils::smanip::codec::Base64Codec"},
        {"LU-VERBOSE",         xstyle::Severity::Minor,        xstyle::FixMode::Manual, "cpp",          "Hand made verbose flag, use utils::verbose (set_verbose, onBasicVerbose)"},
        {"LU-DISTANCE",        xstyle::Severity::Minor,        xstyle::FixMode::Manual, "cpp",          "Hand made string distance, use utils::algorithms::c2dmp"},

        // Python
        {"PY-WILDCARD-IMPORT", xstyle::Severity::Major,        xstyle::FixMode::Manual, "py",           "from x import *, import the names explicitly"},
        {"PY-BARE-EXCEPT",     xstyle::Severity::Major,        xstyle::FixMode::Manual, "py",           "Bare except:, catch the exceptions expected"},
        {"PY-TYPE-HINTS",      xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "py",           "Function without type hints (added when certain: literal defaults, None / literal returns)"},
        {"PY-PRINT-ERROR",     xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "py",           "print(..., file=stderr), use stderr.write"},
        {"PY-OPEN-ENCODING",   xstyle::Severity::Minor,        xstyle::FixMode::Force,  "py",           "open() of a text file without encoding=\"utf-8\""},

        // Rust (rustfmt conventions + no panic / unwrap in the library code)
        {"RS-UNWRAP",          xstyle::Severity::Major,        xstyle::FixMode::Manual, "rs",           ".unwrap() outside of the tests, propagate with ? (and a context) or handle the error"},
        {"RS-PANIC",           xstyle::Severity::Major,        xstyle::FixMode::Manual, "rs",           "panic! / process::exit in a library file, todo! / unimplemented! left anywhere"},
        {"RS-GLOB-IMPORT",     xstyle::Severity::Major,        xstyle::FixMode::Manual, "rs",           "use path::*, import the names explicitly (super::* and preludes excepted)"},
        {"RS-NAMING",          xstyle::Severity::Minor,        xstyle::FixMode::Manual, "rs",           "fn / variables snake_case, types PascalCase, const / static UPPER_SNAKE"},
        {"RS-UNSAFE",          xstyle::Severity::Minor,        xstyle::FixMode::Manual, "rs",           "unsafe block without a // SAFETY: comment explaining why it is sound"},
        {"RS-PRINT-ERROR",     xstyle::Severity::Minor,        xstyle::FixMode::Auto,   "rs",           "Error printed with println!, use eprintln! (stderr)"},
        {"RS-DBG",             xstyle::Severity::Minor,        xstyle::FixMode::Manual, "rs",           "dbg! left in the code"},

        // Shell
        {"SH-SHEBANG",         xstyle::Severity::Minor,        xstyle::FixMode::Manual, "sh",           "Script without shebang (#!/bin/bash)"},
        {"SH-STRICT",          xstyle::Severity::Minor,        xstyle::FixMode::Force,  "sh",           "Bash script without set -euo pipefail"},
        {"SH-TEST",            xstyle::Severity::Negligible,   xstyle::FixMode::Auto,   "sh",           "[ ] test in a bash script, use [[ ]]"},
    };
    return catalogue;
}

_cold const xstyle::RuleDoc* xstyle::find_doc(std::string_view code)
{
    static const std::vector<std::pair<std::string_view, xstyle::RuleDoc>> docs = {
        {"R34", {"https://en.wikipedia.org/wiki/Rule_34",
            "Shown once per run, for the whole project, until it is acknowledged. Acknowledge it with: the integer 34, or r34 (any case) in an identifier, a string or a comment of a checked file, "
            "a file named R34.md in the working directory, the flag --r34 or XSTYLE_R34=1. It is never counted: the exit status, --fail-on, -s and the pre-commit hook ignore it; "
            "-c / -i / -m select it like any other rule. --fix --force writes R34.md (a long explanation of the rule), which acknowledges it; an existing R34.md is never replaced."}},
    };

    for (const auto &[name, doc]: docs)
        if (name == code) return &doc;
    return nullptr;
}

_cold const xstyle::Rule* xstyle::find_rule(std::string_view code)
{
    for (const xstyle::Rule& rule: xstyle::rules())
        if (rule.code == code) return &rule;
    return nullptr;
}

_cold bool xstyle::rule_applies(const xstyle::Rule& rule, const xstyle::Language language)
{
    if (rule.languages == "*") return true;

    std::string_view id = xstyle::language_id(language);
    std::string_view list = rule.languages;
    while (!list.empty()) {
        std::size_t comma = list.find(',');
        if (list.substr(0, comma) == id) return true;
        if (comma == std::string_view::npos) break;
        list.remove_prefix(comma + 1);
    }
    return false;
}

_cold bool xstyle::match_code(std::string_view code, std::string_view pattern)
{
    if (pattern == "*" || pattern == code) return true;
    if (pattern.ends_with('*')) return code.starts_with(pattern.substr(0, pattern.size() - 1));
    // CPP -> every CPP-*, CPP-NAMESPACE -> every CPP-NAMESPACE-*
    return code.size() > pattern.size() && code.starts_with(pattern) && code[pattern.size()] == '-';
}

_hot bool xstyle::matches_any(std::string_view code, const std::vector<std::string>& patterns)
{
    return std::any_of(patterns.begin(), patterns.end(), [code](const std::string& pattern) {return xstyle::match_code(code, pattern);});
}

_cold bool xstyle::is_code_pattern(const std::string& text)
{
    static const std::regex pattern(R"(^(\*|[A-Z][A-Z0-9]*(-[A-Z0-9]+)*-?\*?)$)");
    return std::regex_match(text, pattern);
}

/* names */
_cold std::string_view xstyle::severity_name(const xstyle::Severity severity)
{
    switch (severity) {
        case xstyle::Severity::Mandatory:    return "mandatory";
        case xstyle::Severity::Unforgivable: return "unforgivable";
        case xstyle::Severity::Major:        return "major";
        case xstyle::Severity::Minor:        return "minor";
        default:                             return "negligible";
    }
}

_cold std::optional<xstyle::Severity> xstyle::parse_severity(const std::string& name)
{
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});

    if (lower == "unforgivable" || lower == "u" || lower == "i") return xstyle::Severity::Unforgivable;
    if (lower == "major" || lower == "ma" || lower == "m") return xstyle::Severity::Major;
    if (lower == "minor" || lower == "mi") return xstyle::Severity::Minor;
    if (lower == "negligible" || lower == "n") return xstyle::Severity::Negligible;
    return std::nullopt;
}

_cold std::string_view xstyle::language_name(const xstyle::Language language)
{
    switch (language) {
        case xstyle::Language::Cpp:        return "C++";
        case xstyle::Language::C:          return "C";
        case xstyle::Language::Python:     return "Python";
        case xstyle::Language::Shell:      return "Shell";
        case xstyle::Language::Lua:        return "Lua";
        case xstyle::Language::JavaScript: return "JavaScript / TypeScript";
        case xstyle::Language::Rust:       return "Rust";
        case xstyle::Language::CMake:      return "CMake";
        case xstyle::Language::Makefile:   return "Makefile";
        case xstyle::Language::Yaml:       return "YAML";
        case xstyle::Language::Json:       return "JSON";
        case xstyle::Language::Markdown:   return "Markdown";
        case xstyle::Language::Asm:        return "Assembly (NASM)";
        default:                           return "Other";
    }
}

_cold std::string_view xstyle::fix_mode_name(const xstyle::FixMode mode)
{
    switch (mode) {
        case xstyle::FixMode::Auto:  return "auto";
        case xstyle::FixMode::Force: return "force";
        case xstyle::FixMode::Dangerous: return "dangerous";
        case xstyle::FixMode::Ask:   return "ask";
        default:                     return "-";
    }
}

_cold std::optional<xstyle::FixMode> xstyle::parse_fix_mode(const std::string& name)
{
    const std::string lower = xstyle::lower(name);
    if (lower == "auto" || lower == "auto-fix") return xstyle::FixMode::Auto;
    if (lower == "force" || lower == "forced" || lower == "force-fix") return xstyle::FixMode::Force;
    if (lower == "ask" || lower == "ask-fix") return xstyle::FixMode::Ask;
    if (lower == "dangerous" || lower == "danger" || lower == "danger-fix") return xstyle::FixMode::Dangerous;
    if (lower == "manual" || lower == "hint") return xstyle::FixMode::Manual;
    return std::nullopt;
}

_cold std::string_view xstyle::language_id(const xstyle::Language language)
{
    switch (language) {
        case xstyle::Language::Cpp:        return "cpp";
        case xstyle::Language::C:          return "c";
        case xstyle::Language::Python:     return "py";
        case xstyle::Language::Shell:      return "sh";
        case xstyle::Language::Lua:        return "lua";
        case xstyle::Language::JavaScript: return "js";
        case xstyle::Language::Rust:       return "rs";
        case xstyle::Language::CMake:      return "cmake";
        case xstyle::Language::Makefile:   return "make";
        case xstyle::Language::Yaml:       return "yaml";
        case xstyle::Language::Json:       return "json";
        case xstyle::Language::Markdown:   return "md";
        case xstyle::Language::Asm:        return "asm";
        default:                           return "other";
    }
}

_cold std::optional<xstyle::Language> xstyle::parse_language(const std::string& name)
{
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});

    if (lower == "c++" || lower == "cxx") lower = "cpp";
    if (lower == "python") lower = "py";
    if (lower == "shell" || lower == "bash") lower = "sh";
    if (lower == "ts" || lower == "javascript" || lower == "typescript") lower = "js";
    if (lower == "rust") lower = "rs";
    if (lower == "makefile") lower = "make";
    if (lower == "yml") lower = "yaml";
    if (lower == "markdown") lower = "md";
    if (lower == "nasm" || lower == "assembly" || lower == "s") lower = "asm";
    for (std::uint8_t i = 0; i <= static_cast<std::uint8_t>(xstyle::Language::Other); ++i) {
        xstyle::Language language = static_cast<xstyle::Language>(i);
        if (xstyle::language_id(language) == lower) return language;
    }
    return std::nullopt;
}
