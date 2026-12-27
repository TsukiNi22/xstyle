set(TARGET unit_tests)

# =========================
# Compilateur & Standard
# =========================
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}) # TARGET destination

# =========================
# Requirement
# =========================
if(CMAKE_CROSSCOMPILING)
    find_package(GTest CONFIG QUIET) # built for the target in the sysroot (ex: mingw64-unit-tests image)
endif()
if(CMAKE_CROSSCOMPILING AND NOT GTest_FOUND)
    # No GTest package for the target (ex: MinGW): built from the sources
    include(FetchContent)
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/releases/download/v1.17.0/googletest-1.17.0.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP ON
    )
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
elseif(NOT CMAKE_CROSSCOMPILING)
    find_package(GTest REQUIRED)
endif()

# =========================
# Sources
# =========================
# Project sources: the library target when it exists, else the shared list of the parent (never its entry point)
set(SRC_PROJECT "")
if(NOT XSTYLE_PACKAGE_LIB)
    set(SRC_PROJECT ${SRC_SHARED})
    list(TRANSFORM SRC_PROJECT PREPEND ${CMAKE_SOURCE_DIR}/)
endif()

set(SRC
    # Rules
    xstyle/engine/Rules.cpp
    # Checks
    xstyle/check/Comments.cpp
    xstyle/check/cpp/Functions.cpp
    xstyle/check/cpp/Preprocessor.cpp
)
add_executable(${TARGET} ${SRC} ${SRC_PROJECT})

# =========================
# Dependencies
# =========================
target_include_directories(${TARGET} PRIVATE ../include/ ${CMAKE_BINARY_DIR}/generated .)
target_link_libraries(${TARGET} PRIVATE utils::utils x::app GTest::gtest GTest::gtest_main)
if(XSTYLE_PACKAGE_LIB)
    target_link_libraries(${TARGET} PRIVATE ${TARGET_LIB})
endif()
if(WIN32)
    target_link_options(${TARGET} PRIVATE -static-libgcc -static-libstdc++ -static) # standalone .exe (no MinGW runtime dll)
endif()

# =========================
# Modes
# =========================
target_compile_options(${TARGET} PRIVATE -g -ggdb3)
if(NOT WIN32)
    # libutils_asan.a needs the AddressSanitizer runtime at the link
    target_compile_options(${TARGET} PRIVATE $<$<CONFIG:Asan>:-fsanitize=address -fno-omit-frame-pointer>)
    target_link_options(${TARGET} PRIVATE $<$<CONFIG:Asan>:-fsanitize=address>)
endif()

include(GoogleTest)
if(CMAKE_CROSSCOMPILING)
    # Listed when ctest runs (CMAKE_CROSSCOMPILING_EMULATOR, ex: wine), not at the build
    gtest_discover_tests(${TARGET}
        DISCOVERY_MODE PRE_TEST
        DISCOVERY_TIMEOUT 120 # first start of wine
    )
else()
    gtest_discover_tests(${TARGET})
endif()

# Command line: the issues of a file written by the test (never committed: its issues would block the hook)
if(XSTYLE_PACKAGE_BIN AND NOT CMAKE_CROSSCOMPILING)
    set(CLI_FILE ${CMAKE_BINARY_DIR}/tests/cli/sample.py)
    add_test(NAME Cli.ReportsIssues
        COMMAND sh -c "mkdir -p $(dirname $1) && printf 'x = 1  \\n\\tpass\\n' > $1 && $0 --rtk --r34 $1; exit 0" $<TARGET_FILE:xstyle> ${CLI_FILE}
    )
    set_tests_properties(Cli.ReportsIssues PROPERTIES PASS_REGULAR_EXPRESSION "G-TRAILING.*|G-TAB")
    # A .h of a C project (outside of any git repository) is C even when checked alone
    add_test(NAME Cli.HeaderOfCProject
        COMMAND sh -c "d=$(mktemp -d) && mkdir -p $d/src $d/include && printf 'int f(void);\\n' > $d/src/f.c && printf 'typedef int f_t;\\n' > $d/include/f.h && cd $d && $0 --rtk --r34 -c TYPEDEF include; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.HeaderOfCProject PROPERTIES PASS_REGULAR_EXPRESSION "= 0 issues" FAIL_REGULAR_EXPRESSION "TYPEDEF ")
    # A .h written for C in a C++ project is C (typedef struct / enum, __cplusplus tested), one holding C++ stays C++
    add_test(NAME Cli.CHeaderOfCppProject
        COMMAND sh -c "d=$(mktemp -d) && cd $d && printf 'int f(void);\\n' > f.cpp && printf 'typedef enum a_e {\\n    A,\\n} a_t;\\n' > a.h && printf '#ifdef __cplusplus\\nextern \\042C\\042 {\\n#endif\\ntypedef int b_t;\\n#ifdef __cplusplus\\n}\\n#endif\\n' > b.h && printf 'namespace n {\\ntypedef struct c_s {\\n    int v;\\n} c_t;\\n}\\n' > c.h && printf 'typedef int d_t;\\n' > d.h && $0 --rtk --r34 -c CPP-TYPEDEF,CPP-CLASS-NAME .; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.CHeaderOfCppProject PROPERTIES PASS_REGULAR_EXPRESSION ">c.h.*2:1 CPP-TYPEDEF.*2:16 CPP-CLASS-NAME.*>d.h.*1:1 CPP-TYPEDEF.*= 3 issues" FAIL_REGULAR_EXPRESSION ">a.h;>b.h")
    # The C only rules: names, pointer dereferenced before its check
    add_test(NAME Cli.CRules
        COMMAND sh -c "d=$(mktemp -d) && printf 'typedef struct Node {\\n    int v;\\n} Node;\\n\\nint getValue(Node* node)\\n{\\n    return node->v;\\n}\\n' > $d/f.c && $0 --rtk --r34 -c C-TYPE-NAME,C-FUNC-NAME,C-PTR-CHECK $d/f.c; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.CRules PROPERTIES PASS_REGULAR_EXPRESSION "= 4 issues")
    # The C versions of the C++ rules: typedef, fields, NULL, auto, one-liners (no ; after them)
    add_test(NAME Cli.CTwinRules
        COMMAND sh -c "d=$(mktemp -d) && printf 'struct node_s {\\n    int nodeValue;\\n    int ok, *next[2];\\n    void (*onEvent)(int id);\\n};\\n\\ntypedef struct good_s {\\n    unsigned int bits: 3;\\n} good_t;\\n\\nstatic inline int one(void) { return 1; };\\nstatic inline int three(void) {return 3;}\\n' > $d/f.h && printf 'void f(void)\\n{\\n    char* p = nullptr;\\n    auto x = 1;\\n}\\n' > $d/f.c && cd $d && $0 --rtk --r34 -c C-TYPEDEF,C-MEMBER-NAME,C-NULL,C-AUTO,C-ONE-LINER,C-ONELINER-ALIGN . && true; $0 --rtk --r34 --fix C-NULL,C-ONE-LINER,C-ONELINER-ALIGN . > /dev/null; grep -h -e NULL -e inline f.c f.h; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.CTwinRules PROPERTIES PASS_REGULAR_EXPRESSION "C-NULL.*C-AUTO.*1:1 C-TYPEDEF.*2:9 C-MEMBER-NAME.*4:12 C-MEMBER-NAME.*C-ONE-LINER.*C-ONELINER-ALIGN.*char\\* p = NULL;.*one\\(void\\)   {return 1;}\n.*three\\(void\\) {return 3;}" FAIL_REGULAR_EXPRESSION "Field ok;Field next;Field bits;CPP-")
    # The .h of an assembly library tested in C++ are C, the ones of its tests holding C++ stay C++
    add_test(NAME Cli.HeaderOfAsmProject
        COMMAND sh -c "d=$(mktemp -d) && mkdir $d/tests && cd $d && printf 'section .text\\n' > f.asm && printf 'int f(void);\\n' > f.h && printf 'int g(void);\\n' > tests/g.cpp && printf 'class A {};\\n' > tests/h.h && $0 --rtk --r34 -r -c C-GUARD-MISSING,CPP-GUARD-MISSING .; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.HeaderOfAsmProject PROPERTIES PASS_REGULAR_EXPRESSION ">f.h.* C-GUARD-MISSING.*>tests/h.h.* CPP-GUARD-MISSING.*= 2 issues")
    # The result of a function of the project ignored (C and C++), (void) accepted, a qualified call reported at its ::
    add_test(NAME Cli.UncheckedReturn
        COMMAND sh -c "d=$(mktemp -d) && printf 'int f(void);\\n\\nvoid g(void)\\n{\\n    f();\\n    (void)f();\\n    ::f();\\n}\\n' > $d/f.cpp && cd $d && $0 --rtk --r34 -c CPP-UNCHECKED-RETURN f.cpp; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.UncheckedReturn PROPERTIES PASS_REGULAR_EXPRESSION "5:5 CPP-UNCHECKED-RETURN.*7:5 CPP-UNCHECKED-RETURN.*= 2 issues")
    # Assembly (NASM): a function falling through, a syscall number without its name
    add_test(NAME Cli.AsmRules
        COMMAND sh -c "d=$(mktemp -d) && printf 'section .text\\n    global first\\n\\nfirst:\\n    mov rax, 1\\n    syscall\\n\\n_second:\\n    ret\\n' > $d/f.asm && $0 --rtk --r34 -c ASM-FALLTHROUGH,ASM-SYSCALL-COMMENT $d/f.asm; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.AsmRules PROPERTIES PASS_REGULAR_EXPRESSION "5:5 ASM-SYSCALL-COMMENT.*6:5 ASM-FALLTHROUGH.*= 2 issues")
    # Assembly stack: call not 16-byte aligned, saved registers popped in the wrong order, a path leaving a push behind
    add_test(NAME Cli.AsmStack
        COMMAND sh -c "d=$(mktemp -d) && printf 'section .text\\n    global f, g\\n    extern h\\n\\nf:\\n    push r12\\n    push r13\\n    call h\\n    pop r12\\n    pop r13\\n    ret\\n\\ng:\\n    push rbx\\n    test rdi, rdi\\n    jz .exit\\n    pop rbx\\n.exit:\\n    ret\\n' > $d/f.asm && $0 --rtk --r34 -c ASM-STACK-ALIGN,ASM-STACK-RESTORE,ASM-CALLEE-SAVED $d/f.asm; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.AsmStack PROPERTIES PASS_REGULAR_EXPRESSION "8:5 ASM-STACK-ALIGN.*9:5 ASM-CALLEE-SAVED.*10:5 ASM-CALLEE-SAVED.*19:5 ASM-STACK-RESTORE.*= 4 issues")
    # Assembly: a callee-saved register changed and not restored, restored through a mov to the stack (not reported)
    add_test(NAME Cli.AsmCalleeSaved
        COMMAND sh -c "d=$(mktemp -d) && printf 'section .text\\n    global f, g\\n\\nf:\\n    mov rbx, rdi\\n    ret\\n\\ng:\\n    sub rsp, 8\\n    mov [rsp], r12\\n    mov r12, rdi\\n    mov r12, [rsp]\\n    add rsp, 8\\n    ret\\n' > $d/f.asm && $0 --rtk --r34 -c ASM-CALLEE-SAVED,ASM-STACK-RESTORE $d/f.asm; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.AsmCalleeSaved PROPERTIES PASS_REGULAR_EXPRESSION "6:5 ASM-CALLEE-SAVED.*rbx.*= 1 issues")
    # Assembly frame: a ret only reached before the push rbp (jump of a macro of another function) not reported, one reached with rbp pushed is (jump, jump of a macro)
    add_test(NAME Cli.AsmFramePaths
        COMMAND sh -c "d=$(mktemp -d) && printf '%%macro check 1\\n    jz %%1\\n%%endmacro\\n\\nsection .text\\n    global f, g, h\\n    extern k\\n\\nf:\\n    check g.error\\n    jmp g\\n\\ng:\\n    push rbp\\n    mov rbp, rsp\\n    call k\\n    pop rbp\\n.exit:\\n    ret\\n.error:\\n    mov rax, -1\\n    ret\\n\\nh:\\n    push rbp\\n    mov rbp, rsp\\n    call k\\n    jz .a\\n    check .b\\n    pop rbp\\n    ret\\n.a:\\n    ret\\n.b:\\n    ret\\n' > $d/f.asm && $0 --rtk --r34 -c ASM-FRAME,ASM-STACK-RESTORE $d/f.asm; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.AsmFramePaths PROPERTIES PASS_REGULAR_EXPRESSION "33:5 ASM-STACK-RESTORE.*35:5 ASM-FRAME.*= 2 issues")
    # Assembly: instructions never run after a ret, ud2 after the exit syscall not reported
    add_test(NAME Cli.AsmUnreachable
        COMMAND sh -c "d=$(mktemp -d) && printf 'section .text\\n    global f, g\\n\\nf:\\n    mov eax, 60\\n    syscall\\n    ud2\\n\\ng:\\n    xor eax, eax\\n    ret\\n    mov eax, 1\\n    ret\\n' > $d/f.asm && $0 --rtk --r34 -c ASM-UNREACHABLE $d/f.asm; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.AsmUnreachable PROPERTIES PASS_REGULAR_EXPRESSION "12:5 ASM-UNREACHABLE.*= 1 issues")
    # Assembly header: the ;** header of the file accepted, its file name checked
    add_test(NAME Cli.AsmHeader
        COMMAND sh -c "d=$(mktemp -d) && printf ';****;\\n;File Name:\\n;**  g.asm\\n;****;\\n\\nsection .text\\n' > $d/f.asm && $0 --rtk --r34 -c ASM-HEADER,ASM-HEADER-FILE $d/f.asm; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.AsmHeader PROPERTIES PASS_REGULAR_EXPRESSION "3:6 ASM-HEADER-FILE.*= 1 issues")
    # Assembly %include: the macros / constants of an include file (found under include/*/ of the repository) followed by the stack analysis, a macro of the file using one too
    add_test(NAME Cli.AsmInclude
        COMMAND sh -c "d=$(mktemp -d) && mkdir -p $d/.git $d/include/p/utils $d/src && printf '%%define PAD 8\\n%%macro pad 0\\n    sub rsp, PAD\\n%%endmacro\\n%%macro unpad 0\\n    add rsp, PAD\\n%%endmacro\\n' > $d/include/p/utils/m.inc && printf '%%include \\047utils/m.inc\\047\\n\\n%%macro inner 0\\n    pad\\n%%endmacro\\n\\nsection .text\\n    global f, g, k\\n    extern h\\n\\nf:\\n    pad\\n    call h\\n    unpad\\n    ret\\n\\ng:\\n    inner\\n    call h\\n    unpad\\n    ret\\n\\nk:\\n    call h\\n    ret\\n' > $d/src/f.asm && $0 --rtk --r34 -c ASM-STACK-ALIGN,ASM-STACK-RESTORE $d/src/f.asm; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.AsmInclude PROPERTIES PASS_REGULAR_EXPRESSION "24:5 ASM-STACK-ALIGN.*= 1 issues")
    # Assembly trailing comments: proposed only with 3 lines or more on the column (a run alone or joining lines already aligned); spaces before a moved ; up to 3 minor, 4-5 negligible, 6 or more not reported
    add_test(NAME Cli.AsmCommentAlign
        COMMAND sh -c "d=$(mktemp -d) && printf 'section .text\\n    global f\\n\\nf:\\n    mov eax, 1 ; a\\n    mov ecx, 2  ; b\\n    mov edx, 3  ; c\\n\\n    mov eax, 1 ; a\\n    lea rdi, [rsp] ; b\\n    mov ecx, 2   ; c\\n\\n    mov eax, 1 ; a\\n    mov ecx, 2  ; b\\n\\n    mov eax, 1 ; a\\n    mov ecx, 2          ; b\\n\\n    mov eax, 1 ; a\\n    mov rcx, rdx ; b\\n    mov edx, 3 ; c\\n\\n    mov eax, 1      ; a\\n    mov ecx, 2       ; b\\n    mov edx, 3        ; c\\n    ret\\n' > $d/f.asm && $0 --rtk --r34 -c ASM-COMMENT-ALIGN $d/f.asm; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.AsmCommentAlign PROPERTIES PASS_REGULAR_EXPRESSION "5:16 ASM-COMMENT-ALIGN m .*2 spaces before a ; once aligned, 3 lines.*9:16 ASM-COMMENT-ALIGN n .*5 spaces before.*= 2 issues")
    # Assembly data alignment: an item at an offset not multiple of its size, a section aligned on less (NASM default, reported once), align / alignb followed, constants evaluated
    add_test(NAME Cli.AsmDataAlign
        COMMAND sh -c "d=$(mktemp -d) && printf 'N equ 4\\n\\nsection .data\\n    flag: db 1\\n    ptr: dq 0\\n    align 8\\n    table: dq 1, 2\\n    name: db 97, 98, 99\\n    count: dd 0\\n\\nsection .rodata\\n    one: dq 1\\n    two: dq 2\\n\\nsection .bss\\n    code: resb 1\\n    alignb 8\\n    funcs: resq N + 1\\n    last: resd 1\\n    big: reso 1\\n    pad: times 3 resb 1\\n    after: resw 1\\n' > $d/f.asm && $0 --rtk --r34 -c ASM-DATA-ALIGN $d/f.asm; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.AsmDataAlign PROPERTIES PASS_REGULAR_EXPRESSION "5:5 ASM-DATA-ALIGN U f dq ptr at offset 1 of .data.*9:5 ASM-DATA-ALIGN U f dd count at offset 35.*12:5 ASM-DATA-ALIGN U f dq one needs 8 but section .rodata is aligned on 4 only .NASM default.*20:5 ASM-DATA-ALIGN U f reso big at offset 52.*22:5 ASM-DATA-ALIGN U f resw after at offset 71.*= 5 issues")
    # Assembly data: a small reservation across an 8 bytes block (order without padding proposed), a section able to make it cross, :data size, db value out of range
    add_test(NAME Cli.AsmDataStraddle
        COMMAND sh -c "d=$(mktemp -d) && printf 'section .data\\n    global pair:data 8\\n    pair: dw 1, 2\\n    big: db 256\\n\\nsection .bss align=8\\n    x: resb 7\\n    y: resb 2\\n    z: resb 1\\n\\nsection .bss2\\n    p: resb 3\\n\\nsection .tbss\\n    c: resb 1\\n    d: resd 1\\n' > $d/f.asm && $0 --rtk --r34 -c ASM-DATA-ALIGN,ASM-DATA-STRADDLE,ASM-DATA-SIZE,ASM-DATA-OVERFLOW $d/f.asm; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.AsmDataStraddle PROPERTIES PASS_REGULAR_EXPRESSION "2:12 ASM-DATA-SIZE U -.*4:5 ASM-DATA-OVERFLOW U -.*8:5 ASM-DATA-STRADDLE U f resb y .2 bytes. at offset 7 of .bss crosses an 8 bytes boundary.*reorder .bss: x, z, y.*12:5 ASM-DATA-STRADDLE U f resb p .3 bytes. at offset 0 can cross.*aligned on 1 only.*16:5 ASM-DATA-ALIGN U f.*resd d at offset 1 of .tbss.*reorder .tbss: d, c.*db 256 does not fit in a byte.*global pair:data 8 but pair holds 4 bytes.*= 5 issues")
    # Assembly names: a leading / trailing _ allowed, %assign / %define / %macro in snake_case or UPPER_SNAKE, equ in UPPER_SNAKE; a comment alone not indented
    add_test(NAME Cli.AsmNames
        COMMAND sh -c "d=$(mktemp -d) && printf '%%assign _index 0\\n%%define name_ 1\\n%%macro _set_args 0\\n%%endmacro\\n_SIZE equ 8\\nlower equ 1\\nMixed_Name equ 2\\n\\nsection .text\\n    global f\\n\\n    ;jmp f\\nf:\\n    ret\\n' > $d/f.asm && $0 --rtk --r34 -c ASM-CONST-NAME,ASM-INDENT $d/f.asm; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.AsmNames PROPERTIES PASS_REGULAR_EXPRESSION "6:1 ASM-CONST-NAME.*7:1 ASM-CONST-NAME.*= 2 issues")
    # Assembly data / local labels: a leading _ allowed (_argc, ._exit), the size of a data item in snake_case, a register name / upper case still reported
    add_test(NAME Cli.AsmUnderscore
        COMMAND sh -c "d=$(mktemp -d) && printf 'section .rodata\\n    _msg: db 1\\n    _msg_size equ $ - _msg\\n    msg_len equ $-_msg\\n    __table_: db 2\\n    _Bad: db 3\\n    rax: db 4\\n    _other equ 5\\n\\nsection .text\\n    global f\\n\\nf:\\n    jz ._exit\\n    jz ._Bad\\n._Bad:\\n    nop\\n._exit:\\n    ret\\n' > $d/f.asm && $0 --rtk --r34 -c ASM-DATA-NAME,ASM-CONST-NAME,ASM-LABEL-NAME $d/f.asm; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.AsmUnderscore PROPERTIES PASS_REGULAR_EXPRESSION "6:5 ASM-DATA-NAME.*_bad.*7:5 ASM-DATA-NAME.*8:5 ASM-CONST-NAME.*16:1 ASM-LABEL-NAME.*= 4 issues")
    # Assembly tables: the items under a data label at 4 or 8, all like the first one; without label above, at 4
    add_test(NAME Cli.AsmTableIndent
        COMMAND sh -c "d=$(mktemp -d) && printf 'section .data\\n        dw 9\\n    a:\\n        dw 1\\n\\n        ; note\\n        dw 2\\n    dw 3\\n    b:\\n    dw 4\\n        dw 5\\n    c: dw 6\\n        dw 7\\n    d:\\n      dw 8\\n        e: dw 1\\n' > $d/f.asm && $0 --rtk --r34 -c ASM-INDENT $d/f.asm; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.AsmTableIndent PROPERTIES PASS_REGULAR_EXPRESSION "2:1 ASM-INDENT.*8:1 ASM-INDENT.*11:1 ASM-INDENT.*15:1 ASM-INDENT.*16:1 ASM-INDENT.*= 5 issues")
    # Suppression comments: off / on region, ignore-next N, skip-file (not counted)
    add_test(NAME Cli.Directives
        COMMAND sh -c "d=$(mktemp -d) && printf 'a = 1  \\n# xstyle: off G-TRAILING\\nb = 2  \\n# xstyle: on\\nc = 3  \\n# xstyle: ignore-next 2\\nd = 4  \\ne = 5  \\nf = 6  \\n' > $d/f.py && printf '# xstyle: skip-file\\nx = 1  \\n' > $d/g.py && $0 --rtk --r34 -c G-TRAILING $d; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.Directives PROPERTIES PASS_REGULAR_EXPRESSION "1:6 G-TRAILING.*5:6 G-TRAILING.*9:6 G-TRAILING.*= 3 issues in 1 files")
    # A suppression comment that silences nothing (G-UNUSED-IGNORE), removed by --fix with the on of its off region
    add_test(NAME Cli.UnusedIgnore
        COMMAND sh -c "d=$(mktemp -d) && printf 'a = 1 # xstyle: ignore G-TRAILING\\n# xstyle: off G-TAB\\nb = 2\\n# xstyle: on\\n  c = 3 # xstyle: ignore G-INDENT\\n' > $d/f.py && $0 --rtk --r34 -c G-UNUSED-IGNORE $d/f.py; $0 --rtk --r34 --fix G-UNUSED-IGNORE $d/f.py >/dev/null; cat $d/f.py; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.UnusedIgnore PROPERTIES PASS_REGULAR_EXPRESSION "1:7 G-UNUSED-IGNORE.*2:1 G-UNUSED-IGNORE.*= 2 issues.*a = 1\nb = 2\n  c = 3 # xstyle")
    # Paths ignored: .gitignore (default), .xignore of a sub-directory, rules ignored by path (.xignore, --ignore-path), counted as ignored
    add_test(NAME Cli.IgnoredPaths
        COMMAND sh -c "d=$(mktemp -d) && cd $d && git init -q . && mkdir -p src/gen tests data && for f in src/a.py src/gen/b.py tests/c.py data/d.py top.py; do printf 'x = 1  \\n' > $f; done && printf 'data/\\n' > .gitignore && printf 'gen/\\n' > src/.xignore && printf 'tests/**:G-TRAILING\\n' > .xignore && $0 --rtk --r34 --ignore-path 'top.py:G' --show-ignored; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.IgnoredPaths PROPERTIES PASS_REGULAR_EXPRESSION ">src/a.py.*~ tests/c.py:1:6 G-TRAILING [(]path[)].*~ top.py:1:6 G-TRAILING [(]path[)].*= 1 issues in 3 files.*ignored 2 [(]path 2[)]")
    # .xconfig: default options, exclude, [[path]] tables (an array on several lines), the command line wins
    add_test(NAME Cli.Xconfig
        COMMAND sh -c "d=$(mktemp -d) && cd $d && mkdir -p src lib && printf 'x = 1  \\n\\ty = 2\\n' > src/a.py && cp src/a.py lib/b.py && cp src/a.py c.py && printf 'severity = \\\"major\\\" # G-TAB only\\nexclude = [\\\"lib/\\\"]\\n[[path]]\\nmatch = \\\"src/**\\\"\\nignore = [\\n    \\\"G-TAB\\\",\\n]\\n' > .xconfig && $0 --rtk --r34; $0 --rtk --r34 -s minor; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.Xconfig PROPERTIES PASS_REGULAR_EXPRESSION "2:1 G-TAB.*= 1 issues in 2 files.*ignored 1 [(]path 1[)].*= 3 issues in 2 files")
    # --add-ignore: a comment on the line of the issues left, never in a string nor when the comment itself removes the issue
    add_test(NAME Cli.AddIgnore
        COMMAND sh -c "d=$(mktemp -d) && printf 'x = 1  \\ns = \\\"\\\"\\\"a  \\nb\\\"\\\"\\\"\\n\\ndef f(a):\\n    return a\\n' > $d/a.py && $0 --rtk --r34 --add-ignore $d/a.py; cat $d/a.py; rm -rf $d; exit 0" $<TARGET_FILE:xstyle>
    )
    set_tests_properties(Cli.AddIgnore PROPERTIES PASS_REGULAR_EXPRESSION "added 1 ignore comments.*ignored 1 [(]comment 1[)].*x = 1  .*def f[(]a[)]: # xstyle: ignore PY-TYPE-HINTS")
    add_test(NAME Cli.Version COMMAND $<TARGET_FILE:xstyle> --version)
    add_test(NAME Cli.ListRulesColumns COMMAND $<TARGET_FILE:xstyle> --list-rules --no-color)
    set_tests_properties(Cli.ListRulesColumns PROPERTIES PASS_REGULAR_EXPRESSION "cmake  +Indentation that is not a multiple of 4")
    set_tests_properties(Cli.Version PROPERTIES PASS_REGULAR_EXPRESSION "xstyle ${PROJECT_VERSION}")
endif()
