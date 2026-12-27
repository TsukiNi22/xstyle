+++
title = "Languages"
summary = "Which files xstyle checks, and which rules each language gets."
section = "reference"
order = 3
keywords = "languages files extensions cpp c asm nasm assembly gas python shell rust lua javascript typescript cmake makefile yaml json markdown templates"
+++

## Files and rules {#files}

| Language | Files | Rules |
|---|---|---|
| C++ | `.cpp .cc .cxx .hpp .hh .hxx .ipp .tpp .inl .h` | generic + `CPP-*` + `LU-*` ([libutils installed and used](page:libutils-rules#when)) |
| C | `.c` (+ [the C headers](#special)) | generic + `C-*`: the layout rules shared with the C++ under their own `C-` code, then the C rules (names, typedef, `NULL`, one-liners, pointer checks, length, nesting) |
| Assembly (NASM x86-64) | `.asm .nasm .s .S` | generic + `ASM-*` (a GAS file, AT&T or `.intel_syntax`: `ASM-HEADER` and the generic rules only) |
| Rust | `.rs` | generic + `RS-*` |
| Python | `.py` | generic + `PY-*` |
| Shell | `.sh .bash` | generic + `SH-*` |
| Lua, JS / TS, CMake | `.lua`, `.js .mjs .ts .tsx .jsx`, `CMakeLists.txt .cmake` | generic (+ `CMAKE-*` for CMake) |
| Makefile, YAML | `Makefile .mk`, `.yml .yaml` | generic (no indentation by 4, Makefile recipe tabs allowed) |
| JSON, Markdown | `.json`, `.md` | generic (Markdown: trailing spaces allowed) |

Any other file is skipped when a directory is scanned; given explicitly, it gets the basic generic rules. `-l cpp,c,asm,py,sh,rs,lua,js,cmake,make,yaml,json,md` keeps some languages, `-t` only the most used one.

## Special cases {#special}

- **C headers**: a `.h` is C when the whole project (its git root, else the working directory) has C or assembly sources and no C++ ones outside of its `tests/` (`test/`), even when the header is checked alone. In any other project, it is C when it is written for C: a `typedef struct` / `enum` / `union` or a test of `__cplusplus`, and no C++ (`namespace`, `class`, `template`, `::`...) outside of its `#ifdef __cplusplus` parts.
- **Ignored result** (`CPP-UNCHECKED-RETURN` / `C-UNCHECKED-RETURN`): the free functions declared in the project are read from its sources once per run, plus a libc / POSIX list; `(void)f(x);` ignores a result on purpose.
- **Assembly**: a loop label (`.loop`, target of a backward jump) sits at the level of its code, its body one level more up to its last backward jump; another local label (`.exit`) sits one level less than the code around it. A function is a code label that is not only jumped to. The stack is followed path by path from each function entry: `ASM-STACK-ALIGN` at each `call`, `ASM-STACK-RESTORE` / `ASM-CALLEE-SAVED` at each `ret`; `ASM-FRAME` only reports a `ret` that a path reaches with `rbp` still pushed (the jumps of the macros followed too). The macros and constants of the `%include` files are expanded too (a macro of the file using one included): the file is looked for next to the including file, then in each directory from the checked file up to the root of its repository, with its `include/`, `include/*/` and `inc/` sub-directories. The items under a data label (a table) are at its level or one more, all like the first one. A comment alone on its line keeps the indent it has. Trailing comments: lines whose `;` is on the column of another line of the block are kept (already aligned together), the other consecutive lines are aligned together or join the lines already aligned just before / after them, only when 3 lines or more end on the column (2 lines are not worth a move); the severity comes from the spaces left before a moved `;` once aligned: up to 3 minor, 4-5 negligible, 6 or more not reported (another group on purpose); the preview shows the whole block once aligned. Names: a leading / trailing `_` is allowed, `%define` / `%assign` / `%macro` in snake_case or UPPER_SNAKE, `equ` in UPPER_SNAKE. Data alignment (`ASM-DATA-ALIGN`): the offset of each data item is counted from the start of its section (strings, `times N`, `resX N` with the constants evaluated; an instruction, a macro or a `%if` makes it unknown until the next `align`), an item must start on a multiple of its size (`dw` 2, `dd` 4, `dq` 8, `dt` / `do` 16, `dy` 32, `dz` 64) and its section be aligned on as much: NASM gives `.text` 16, `.data` / `.rodata` / `.bss` / `.tdata` / `.tbss` 4, the `*_array` 8, any other name 1, and raises a section to its largest `align` / `alignb`. A reservation of 2 to 8 bytes (`resX`, `times`) must stay in one 8 bytes block (`ASM-DATA-STRADDLE`: `resb 7` then `resb 2`), its section aligned on 8 when it could cross otherwise; both rules propose the first order of the section's labels (8 at most) that needs no padding (`reorder .bss: x, z, y`). `global name:data N` must match the bytes reserved after `name` (`ASM-DATA-SIZE`) and a `db` / `dw` / `dd` value fit its unit (`ASM-DATA-OVERFLOW`).
- **Rust tests**: the `#[cfg(test)]` module, `tests/`, `benches/` and `examples/` may `unwrap` and `panic`.
- **Templates**: a file with `{{NAME}}` placeholders is not valid code yet, only the generic rules are checked there.
- **Skipped paths**: hidden folders, `build*`, `cmake-build-*`, `third_party`, `extern`, `vendor`, `node_modules` and the `generated_*` files; `-e` adds more.

The rules of each family are listed in [the rules](page:rules#generic).
