# Changelog
All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

| Scope | Content |
| ----- | ------- |
| `In Progress` | Work that hasn't been completed yet (typically listed under [pre-release]) |
| `Added`       | New features, files, or sections introduced in this release |
| `Removed`     | Existing features, files, or sections that have been deleted |
| `Changed`     | Existing features or sections that were modified (behavior, structure, or content) |
| `Fixed`       | Bugs or issues that have been resolved |

> [!NOTE]
> The `(unofficial)` version are sub-versions (typically fixes) that don't have associated tag.
> A package built at this version is not guaranteed!

---

## v1.9.0 - 2026-12-27
### Changed
- C headers: a `.h` is C in a project of C / assembly sources whose only C++ ones are in its `tests/` (`test/`), and in any project when it is written for C (`typedef struct` / `enum` / `union` or `__cplusplus` tested, no C++ outside of its `#ifdef __cplusplus` parts): `C-*` rules instead of the `CPP-*` ones, their `ignore` comments have to be renamed (`CPP-GUARD-MISSING` -> `C-GUARD-MISSING`) or removed

### Fixed
- `ASM-FRAME`: a `ret` that no path reaches with `rbp` pushed (an `.error` label only jumped to before the `push rbp`, by a macro of another function...) is no more reported, the jumps of the macros are followed
- `CPP-TYPEDEF` / `CPP-CLASS-NAME` reported on the C headers of an assembly library
- `CPP-ONE-LINER` reported on the C files, asking for a `;` after the function (not ISO C)

### Added
- C versions of C++ rules: `C-TYPEDEF` (type of a header without its `typedef ... x_t`), `C-MEMBER-NAME` (fields in snake_case), `C-NULL` (`nullptr` -> `NULL`), `C-AUTO` (`auto` / `__auto_type`), `C-ONE-LINER` (`{statement}` without `;`) and `C-ONELINER-ALIGN`

## v1.8.2 - 2026-12-26
### Changed
- `ASM-INDENT`: the items without label under a data label (a table) may be indented one level more than it (4 or 8 spaces, all of them like the first one), `--fix` no more moves them back

## v1.8.1 - 2026-12-26
### Changed
- `ASM-DATA-NAME`: a leading / trailing `_` is allowed on the data labels (`_argc`, `__array_start`), upper case and register names still reported
- `ASM-LABEL-NAME`: a leading `_` is allowed on the local labels (`._exit`)
- `ASM-CONST-NAME`: the size of a data item (`_msg_size equ $ - _msg`) may be snake_case like its label, the other `equ` stay UPPER_SNAKE

## v1.8.0 - 2026-12-25
### Changed
- `libx` >= 0.8.0 is required
- The DEB packages are built on Debian 13 and the Arch ones on Arch Linux, the packages are installed in a clean container of their distribution before publication
- Windows: the setup, the zip and the version resource of `xstyle.exe` come from libx
### Removed
- `scripts/bundle_windows.sh`, `scripts/smoke_windows.ps1` and the own NSIS script
### Fixed
- `CPP-THIS`: `--fix` added `this->` in static members of a class whose head holds parentheses (template default `sizeof(T)`, `alignas`, base list), and in static members declared on several lines or with parentheses before their name, which did not compile

## v1.7.5 - 2026-12-24
### Changed
- `git` is run through [libx](https://github.com/TsukiNi22/libx): building from sources needs `libx` >= 0.7.0 and `libutils` >= 5.3.0 (linked statically, the binary packages gain no dependency)
### Fixed
- `--fix` of the include order moved `windows.h` / `winsock2.h` below the personal libs or the other Windows headers, which broke the Windows build
- `--fix` added `this->` inside static member functions, friend functions and free functions, which did not compile

## v1.7.4 - 2026-12-24
### Fixed
- **Data loss** in the Windows uninstaller: it removed the whole install folder, so files that were already in a folder you chose (installer page, `/D=`) were deleted with it. It now removes only the files it installed, and a folder that holds something else is refused. Before uninstalling a copy of 1.7.3 or older, run the new setup over it first

## v1.7.3 - 2026-12-24
### Fixed
- Windows: the configuration of the user is read from `%USERPROFILE%` when `HOME` is not set (it was looked up from the current directory)
- Windows: the reports are written in UTF-8 on the console
- Windows: arguments, environment and paths with accents are read correctly (UTF-8 code page of the executable)

### Added
- Windows installer (`xstyle-windows-x64-setup.exe`, added to the `PATH`) and zip with the licences of the shipped dlls, attached to the releases, tested on a real Windows by the CI
- Icon and version of `xstyle.exe`

## v1.7.2 - 2026-12-23
### Fixed
- `CPP-CLASS-BLOCK`: `signals:`, `Q_SIGNALS:` and `public slots:` sections of Qt classes, and `Q_OBJECT` above a block marker, no more reported
- `CPP-THIS`: names inside `SIGNAL(...)` / `SLOT(...)` no more taken for members (`--fix` broke the connection)
- A `= {}` default argument no more makes the body of its function read as an initializer list
- `CPP-SINGLE-STATEMENT`: a free function local to the `.cpp` no more reported for the qualified types of its signature
- `CPP-THIS`: a free helper `name_` declared in a header of the project no more taken for a member
- `CPP-UNCHECKED-RETURN`: a qualified call (`::unlink`, `ns::f`) reported at its start, the hint keeping the qualifier (`(void)::unlink`, not `::(void)unlink`)

## v1.7.1 - 2026-12-23
### Changed
- Sources and headers split into one folder per domain
- Options described by one table, shared helpers; same behavior

### Fixed
- `CPP-THIS`: a qualified return type made a free function a member
- `CPP-THIS`: `--fix` no more adds `this->` in such free functions

## v1.7.0 - 2026-12-18
### Added
- `ASM-DATA-STRADDLE` (unforgivable, `--force`): a reservation of 2 to 8 bytes (`resX`, `times`) crossing an 8 bytes boundary of its section (`resb 7` then `resb 2`), or able to cross it in a section aligned on less than 8; `alignb N` inserted before it
- `ASM-DATA-SIZE` (unforgivable): `global name:data N` whose `N` is not the number of bytes reserved after `name`
- `ASM-DATA-OVERFLOW` (unforgivable): a `db` / `dw` / `dd` value out of the range of its unit (`db 256`)
- `ASM-DATA-ALIGN` / `ASM-DATA-STRADDLE`: the first order of the section's labels without padding is proposed (`reorder .bss: x, z, y`)

## v1.6.0 - 2026-12-18
### Added
- `ASM-DATA-ALIGN` (unforgivable, `--force`): a data item (`dw` / `dd` / `dq` / `do` / `dy` / `dz`, `resX`, `times N`) at an offset of its section that is not a multiple of its size (`dq` after a `db`), or needing more than the alignment of its section (NASM: `.data` / `.rodata` / `.bss` 4, another name 1; reported once per section); `align` / `alignb` followed (they raise the section), the constants of the `%include` files evaluated; `--force` inserts `align N` / `alignb N` before it (the items after it move)

## v1.5.0 - 2026-12-11
### Changed
- `ASM-COMMENT-ALIGN`: an alignment is proposed only when 3 lines or more end on the column once aligned (2 lines alone are not reported); the message gives the number of lines aligned

### Added
- `ASM-COMMENT-ALIGN`: a line not aligned can join the lines already aligned together just before / after it (moving 1 line to align 3), when their column is after its code; the column with the fewest spaces before a moved `;` is chosen
- `ASM-COMMENT-ALIGN`: the preview shows every line on the column once aligned, the lines already aligned included

## v1.4.2 - 2026-12-11
### Fixed
- `ASM-COMMENT-ALIGN`: the number of the message and the severity are the spaces left before a moved `;` once aligned (what the fix shows), not the spaces added: up to 3 minor, 4-5 negligible, 6 or more not reported
- `ASM-COMMENT-ALIGN`: the preview of the fix shows the whole block once aligned, the lines that do not move included (what the `;` is aligned on)

## v1.4.1 - 2026-12-11
### Changed
- `ASM-COMMENT-ALIGN`: the severity comes from the spaces the fix would add / remove to move a `;` (the largest move), not from the columns between the comments: up to 3 minor, 4-5 negligible, 6 or more not reported
- `ASM-COMMENT-ALIGN`: the lines whose `;` is on the column of another line of the block are kept (already aligned together): a line next to them is not pulled to their column, only the other consecutive lines are aligned together

## v1.4.0 - 2026-12-11
### Changed
- **[MAJOR]** The assembly stack analysis (`ASM-STACK-ALIGN`, `ASM-STACK-RESTORE`, `ASM-CALLEE-SAVED`) expands the macros and evaluates the constants of the `%include` files: looked for next to the including file, then in each directory from the checked file up to the root of its repository, with its `include/`, `include/*/` and `inc/` sub-directories; a macro using another macro is expanded too
- `ASM-COMMENT-ALIGN`: a gap of 5 columns or more between two `;` starts another block (not reported); the `;` of a block up to 3 columns apart is minor, further negligible
- `ASM-CONST-NAME`: a leading / trailing `_` is allowed (`_index`, `NAME_`); `%define` / `%xdefine` / `%assign` may be snake_case or UPPER_SNAKE like `%macro`, `equ` stays UPPER_SNAKE

### Fixed
- `ASM-STACK-ALIGN`: a `call` after an aligning macro of an `%include` file (`and rsp, -16` in a macro) was reported as not aligned
- `ASM-INDENT`: a comment alone on its line (commented code like `;jmp label`) is not checked any more

## v1.3.0 - 2026-12-10
### Added
- **[MAJOR]** Assembly stack analysis, followed path by path from the entry of each function (the macros of the file expanded, the `equ` / `%define` / `%assign` constants evaluated, the labels exported through `global` / `equ` followed too):
  - `ASM-STACK-ALIGN` (major): `call` with rsp not 16-byte aligned (System V: rsp + 8 aligned at the entry of a function, rsp at `_start`)
  - `ASM-STACK-RESTORE` (unforgivable): `ret` / tail `jmp` with rsp not back at its entry value, or rbp changed and not restored
- `ASM-UNREACHABLE` (major): instructions after `ret` / `jmp` / the exit syscall / a call that never returns, before the next label (`ud2`, `int3`, `hlt`, `nop` ignored)
- The `;**` assembly header (`;Edition:` / `;File Name:` / `;File Description:`, the values behind `;**  `) is accepted and written by `--fix`

### Changed
- **[MAJOR]** `ASM-CALLEE-SAVED` is unforgivable and checks every function (`_start` excepted) path by path: rbx / r12-r15 changed and not restored before a `ret` (a `mov` to the stack counts as a save), the saved registers popped in the wrong order
- `ASM-INDENT`: a loop label sits at the level of its code, its body one level more; another local label (`.exit`) one level less than the code around it
- `ASM-CONST-NAME`: a `%macro` may be snake_case or UPPER_SNAKE, a label alias (`exit equ _start.exit`) is snake_case
- `ASM-DATA-NAME`: a leading `_` is reported with the name to use (`_argc` -> `argc`)
- `ASM-FALLTHROUGH` / `ASM-FRAME`: a call that never returns ends a function, `enter` makes the stack frame

### Removed
- `ASM-LABEL-NAME`: the `_` prefix of the static functions (and its absence on the global ones) is no longer required
- `ASM-SYMBOL-DECL`: no order of `extern` / `global` any more (only a `global` without its label and an `extern` never used)

## v1.2.1 - 2026-11-27
### Fixed
- A member function with an attribute after its qualifiers (`const _lifetimebound {...}`, `const [[clang::lifetimebound]] {...}`) was taken for a declaration without body: `CPP-CLASS-BLOCK` reported it and the checks of the function bodies skipped it

## v1.2.0 - 2026-11-15
### Changed
- Documentation site: the suppression page becomes "Ignoring rules and files" (comments, `.xignore`, `.xconfig`, flags, `--add-ignore`), the options page has an Ignore group, the FAQ points to `.xconfig`
- **[MAJOR]** The files ignored by git are skipped (`git ls-files --others --ignored --exclude-standard`), unless given as argument; `--no-gitignore` (or `gitignore = false` in `.xconfig`) checks them
- `-i` of the command line and `ignore` of `.xconfig` add up
- Version 1.1.0 and 1.2.0 are stable releases (tags `v1.1.0` / `v1.2.0`): the `v1.1.0-pre` / `v1.2.0-pre` tags only published `-pre` packages

### Added
- Suppression comments: `xstyle: off [CODES]` ... `xstyle: on [CODES]` (a region of lines, up to the end of the file without `on`), `xstyle: ignore-next N [CODES]` (the next `N` lines), `xstyle: skip-file` (the file is not checked nor counted)
- `.xignore` files (one per directory, like a `.gitignore`: `*` / `?` / `**`, `name/`, `!pattern`, `#` comments): paths not checked, or `pattern:CODES` to ignore rules there only
- `.xconfig` (TOML, the closest one from the working directory up to the project root): default of the flags (`severity`, `ignore`, `lang`, `libutils`, `gitignore`...; the environment and the command line win), `exclude` / `ignore-path` patterns and `[[path]]` tables (`match` + `ignore = [codes]` or `exclude = true`)
- `--ignore-path 'GLOB[:CODES];...'` (env `XSTYLE_IGNORE_PATH`): rules ignored on some paths only; `--exclude-from FILE`: the `-e` patterns of a file
- `--no-inline-ignore`: audit mode, the suppression comments, the `.xignore` files and the `[[path]]` tables are not read
- Issues ignored counted in the summary (`Ignored N issue(s) silenced (comment, path, rule)`, `| ignored N` in `--rtk`, `ignored` in the JSON and Markdown reports), `--show-ignored` lists them
- `.xignore` of the repository: the generated `docs/search-index.*`
- `--add-ignore`: writes `xstyle: ignore CODE,...` on the line of every issue left (after `-c` / `-s` / `-m`, `-n` previews) to adopt xstyle on old code; never in a string / here-document / continuation, a comment that would silence nothing is taken back
- `G-UNUSED-IGNORE` (minor, auto fix): a suppression comment that silences nothing (compared to every issue of the file, before `-c` / `-s` / `--diff`); `--fix` removes the comment (an `off` region loses its `on` too)
- Workflow: `Dispatch (CI/CD)` notifies [docker-image](https://github.com/TsukiNi22/docker-image) (`xstyle-released` repository dispatch) after a package publication or a `[release]` commit (secret `DOCKER_IMAGE_REPO_TOKEN`)

### Fixed
- A suppression comment of a Markdown file only counts inside a `<!-- -->` comment (an example in a code block or in the text silenced the file); `xstyle: ignore-something` is no longer read as `xstyle: ignore`; the `*` of the `*/` closing `/* xstyle: ignore X */` was read as the pattern of every rule

## v1.1.0 - 2026-11-13
### Changed
- README rules table, documentation site (rules page: C++, C and assembly families; languages page: C headers, ignored results, assembly) regenerated with the C and assembly rules
- Documentation site in the better-html-doc style ([tsukini22.github.io/xstyle/docs](https://tsukini22.github.io/xstyle/docs/)): user guide, concepts (severities and fix levels, fix loop, libutils rules), options and rules generated from `xstyle --help` / `--list-rules`, security, EN / FR with search; sources in `docs/site/` (`docs/scripts/update_rules.py` removed)
- **[MAJOR]** C files no longer get `CPP-*` codes: the layout rules shared with the C++ have their own `C-` code on a C file (`C-GUARD-MISSING`, `C-PTR-REF`, `C-HEADER`... `-c C` / `-i C` select them, `xstyle: ignore C-...`), the `CPP-*` rules are C++ only

### Added
- C rules (`check/c.cpp`): `C-TYPE-NAME` (struct / union / enum `snake_case` with `_s` / `_u` / `_e`, typedef `_t`, enum values `UPPER_SNAKE`), `C-FUNC-NAME` (functions, parameters, variables in `snake_case`), `C-PTR-CHECK` (pointer parameter of a non static function dereferenced before being tested), `C-FUNC-LENGTH` (body over 40 lines of code), `C-NESTING` (more than 4 nested control blocks, a bare `{ }` not counted)
- `CPP-UNCHECKED-RETURN` / `C-UNCHECKED-RETURN`: the result of a function returning a value ignored (`f(x);` alone in its statement): the free functions declared in the project (its sources are read once per run) and a libc / POSIX list (`malloc`, `read`, `write`, `fork`, `pthread_create`...); `(void)f(x);` ignores it on purpose
- Assembly language (NASM x86-64: `.asm`, `.nasm`, `.s`, `.S`; a GAS file only gets its header and the generic rules), `-l asm`: `ASM-HEADER` / `ASM-HEADER-FILE` (the C / C++ header in `;` comments), `ASM-SECTION-ORDER`, `ASM-SYMBOL-DECL` (extern at the top, global right after `section .text`, unused / undefined symbols), `ASM-INDENT` (local blocks up to their last backward jump), `ASM-COMMENT-ALIGN`, `ASM-CASE`, `ASM-LABEL-NAME` (snake_case, static functions `_name`, global ones never), `ASM-LOCAL-LABEL`, `ASM-CONST-NAME`, `ASM-DATA-NAME`, `ASM-REG-COMMENT` (`; in: rdi, rsi | out: rax` written with `--force`), `ASM-FALLTHROUGH`, `ASM-CALLEE-SAVED` (System V), `ASM-FRAME` / `ASM-FRAME-UNUSED` (push rbp / pop rbp on every path, a frame not needed), `ASM-SYSCALL-COMMENT` (the syscall name written by `--fix`), `ASM-ZERO-XOR`

### Fixed
- A `.h` of a C project was checked as C++ when no `.c` was among the files checked (`xstyle include/`, `--staged` on a header only): the whole project is read (its git root, else the working directory) to decide whether its headers are C

## v1.0.0 - 2026-11-09
### Changed
- **[MAJOR]** Own repository [TsukiNi22/xstyle](https://github.com/TsukiNi22/xstyle), moved out of `style/xstyle` of [ai-utils](https://github.com/TsukiNi22/ai-utils) with its history (no longer built by the `setup.sh` of ai-utils)
- Set up from [cpp_project_template](https://github.com/TsukiNi22/cpp_project_template): `CMakeLists.txt` (`SRC` / `SRC_SHARED`, `release` / `install_release` / `package_release` targets, `Debug` / `Asan` / `Optimized` modes), Linux only (no Windows build: POSIX calls)
- The banner font of the file headers is part of the repository (`assets/fonts/ansi_shadow.flf`, embedded at build time) instead of being read from the `cpp-class` skill
- `--libutils-check` finds the reference of the libutils skill at run time (`$XSTYLE_LIBUTILS_SKILL`, `~/.claude/skills/libutils`, then the ai-utils clone) instead of a path fixed at build time

### Added
- RPM / DEB / Arch (pacman) packages `xstyle`, `xstyle-op`, `xstyle-db`, `xstyle-as` (and their `-pre`), signed and published on the `gh-pages` package repository, listed in [my-universe](https://tsukini22.github.io/my-universe/)
- Bash / zsh / fish completion installed by the packages and `cmake --install` (`/usr/share/bash-completion`, `zsh/site-functions`, `fish/vendor_completions.d`)
- `setup.sh`: package repository + GPG key (`--install`, `--pre`, `--no-sudo`)
- Unit tests (GoogleTest: rule catalogue, patterns, names) and command line tests (`ctest`)
- Workflows `Dispatch (CI/CD)`, `Unit Tests (CI)`, `Build (CI)` (with xstyle run on its own sources), `Build - Packages (CI/CD)`, `Release - GitHub (CD)`, `Docs - Pages (CD)`
- Documentation on GitHub Pages (`docs/`: technical page, project graph), xstyle pre-commit hook (`.githooks/pre-commit`)

## v0.4.0 - 2026-10-29 (unofficial)
### Added
- `CPP-ONELINER-ALIGN`: one-liners of a group aligned tight (their `{` right after the longest signature + 1), lengths far apart aligned by levels (auto fix)
- `R34`: Rule 34 reminder shown with the issues, never counted (`Mandatory` severity), hidden by `--r34` / `XSTYLE_R34`
- `CPP-INIT-COLON`: the `:` of an init list glued to the `)` of its constructor (auto fix), `CPP-EMPTY-BODY` joining that way
- `CPP-EMPTY-BODY`: an empty constructor / destructor / operator of a class on one line (`{ /* Nothing */ };`, auto fix)

### Changed
- libutils `v4.1.0`: the libutils checks also read the Windows build (MinGW sysroot of `mingw64-libutils`)

## v0.3.0 - 2026-10-15 (unofficial)
### Changed
- libutils `v4.0.0` required (`find_package(utils 4.0.0)`)

### Added
- `CPP-CLASS-BLOCK`: what each block of a class holds (Pre-Function / Function / Operator / Constructor / Destructor)
- `CPP-PREPRO-INDENT`: the indentation of the `#if` blocks against the code around them

## v0.2.0 - 2026-10-06 (unofficial)
### Added
- `--rtk` compact output for an AI (no color, link, source line nor table; about 5x fewer tokens)
- Changed lines only (`--diff`, `--staged`), commit of the fixes (`--commit`, `--message`), `--libutils-check`, CMake and comment rules
- Fix levels `force`, `ask` and `dangerous` (`--force`, `--dangerous-force`), `-m` / `--mode` to select the issues by fix level, file headers generated (`--header`), template files
- `PY-TYPE-HINTS` adds the hints that are certain
- `-o` writes the report into a file (text, Markdown, JSON) instead of the terminal
- Bash / zsh / fish completion (`--completion`)
- `[auto-fix]` / `[manual]` tag on every issue, Rust support

### Fixed
- `PY-OPEN-ENCODING` reads the arguments up to the matching parenthesis
- `SH-TEST` on mixed lines and test commands, here-documents ignored
- `CPP-EMPTY-SECTION` false positives

## v0.1.0 - 2026-10-06 (unofficial)
### Added
- Coding style checker / fixer (C++ first, libutils aware, Python, shell, generic rules) with severity counters, built and installed by the `setup.sh` of ai-utils

[v1.0.0]: https://github.com/TsukiNi22/xstyle/releases/tag/v1.0.0
