/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Asm.hpp

File Description:
##  Internal types and functions of the assembly (NASM) checks
\**************************************************************/

#ifndef ASM_H
    #define ASM_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>   // _hot
    #include "../Checks.hpp"     // xstyle::check::Issues, xstyle::SourceFile
    #include <unordered_map>     // std::unordered_map
    #include <unordered_set>     // std::unordered_set
    #include <filesystem>        // std::filesystem::path
    #include <optional>          // std::optional
    #include <string>            // std::string
    #include <vector>            // std::vector
    #include <map>               // std::map
    #include <set>               // std::set

namespace xstyle::check::nasm { // namespace start
//----------------------------------------------------------------//
/* TYPEDEF */

// What a line holds
enum class Kind {
    Blank,
    Comment, // comment only
    Section,
    Directive, // global / extern / bits / default / align...
    Preprocessor, // %define / %macro / %if...
    Data, // db / resb / equ / times (with or without its label)
    Code, // a label and / or an instruction
};

// A line of the file, parsed from its masked code
struct AsmLine {
    Kind kind = Kind::Blank;
    std::string label; // label of the line (name: / name db ...), empty if none
    std::size_t labelColumn = 0;
    std::string mnemonic; // instruction (lower case), prefix rep / lock skipped
    std::size_t mnemonicColumn = 0;
    std::vector<std::string> operands;
    std::string word; // first word of a directive / preprocessor line (lower case)
    std::string argument; // rest of a directive line (trimmed)
    bool comment = false; // has a trailing comment after the code
    std::size_t codeEnd = 0; // end of the code (trailing spaces excluded)
    std::size_t commentColumn = 0;
    bool macro = false; // in a %macro ... %endmacro (both lines included)
};

// A function: a code label (not a local one, not a jump label) up to the next one
struct AsmFunction {
    std::string name;
    std::size_t start = 0; // line of its label
    std::size_t end = 0; // first line after it
    bool global = false;
};

// Values of the constants of the file (equ / %define / %assign)
using Constants = std::unordered_map<std::string, long>;

// Macros of the file and of its %include files: name (lower case) -> its instruction lines
using Macros = std::unordered_map<std::string, std::vector<AsmLine>>;

// What the %include files of a file give (their own %include followed too)
struct Included {
    Constants constants;
    Macros macros;
};

//----------------------------------------------------------------//
/* PROTOTYPE */

/* parse */
_hot std::string family_(const std::string& operand); // 64-bit register of a general register (eax -> rax), empty if not one
_hot bool register_name_(const std::string& word); // any register (general, segment, vector, rip...)
_hot std::vector<std::string> registers_in_(const std::string& operand); // general registers read through an operand ([rdi + 8] -> rdi)
_hot bool terminal_(const std::string& mnemonic); // never continues to the next line
_hot bool writes_(const std::string& mnemonic); // writes its first operand
_hot std::string target_(const std::string& operand); // label of a jump / call operand (short .loop -> .loop), empty for a register or a memory operand
_hot std::vector<std::string> symbols_(const std::string& argument); // names of a global / extern line (name:type -> name)
_hot std::vector<AsmLine> parse_(const xstyle::SourceFile& file);

_hot inline bool jump_(const std::string& mnemonic)        {return mnemonic.starts_with("j") || mnemonic.starts_with("loop");};
_hot inline bool return_(const std::string& mnemonic)      {return mnemonic == "ret" || mnemonic == "retn" || mnemonic == "retq";}; // back to the caller
_hot inline std::string section_name_(const AsmLine& line) {return line.argument.substr(0, line.argument.find_first_of(" \t:"));};

/* values */
_hot bool number_(const std::string& text, long& value); // 12, 0x1F, 1Fh, 0b101, 101b, 0o17, 17q (never throws)
_hot bool evaluate_(const std::string& text, std::size_t& at, const Constants& constants, long& value, const std::size_t level); // a precedence level
_hot bool evaluate_(const std::string& text, const Constants& constants, long& value); // value of a constant expression (8 * 4, SIZE + 8), false if unknown
_hot Constants constants_(const std::vector<AsmLine>& lines, Constants constants); // NAME equ / %define / %assign with a known value, added to constants
_hot Macros macros_(const std::vector<AsmLine>& lines); // %macro name ... %endmacro -> its instruction lines
_hot void included_(const std::vector<AsmLine>& lines, const std::vector<std::string>& text, const std::filesystem::path& from, const std::filesystem::path& checked,
    std::set<std::filesystem::path>& seen, Included& into);

/* data */
_hot void data_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const Constants& constants, xstyle::check::Issues& issues);

/* layout */
_hot void header_(const xstyle::SourceFile& file, xstyle::check::Issues& issues);
_hot void sections_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues);
_hot void indentation_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues);
_hot void comments_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues);
_hot void case_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues);
_hot void instructions_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues);

/* names */
_hot std::vector<AsmFunction> names_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, xstyle::check::Issues& issues);

/* stack */
_hot std::set<std::size_t> stack_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const std::vector<AsmFunction>& functions,
    const Constants& constants, const Macros& included, const std::unordered_set<std::string>& noreturn, xstyle::check::Issues& issues);

/* functions */
_hot bool ends_(const std::vector<AsmLine>& lines, const std::size_t i, const Constants& constants, const std::unordered_set<std::string>& noreturn);
_hot std::unordered_set<std::string> noreturn_(const std::vector<AsmLine>& lines, const std::vector<AsmFunction>& functions, const Constants& constants);
_hot void unreachable_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const Constants& constants, const std::unordered_set<std::string>& noreturn,
    xstyle::check::Issues& issues);
_hot void functions_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const std::vector<AsmFunction>& functions, const Constants& constants,
    const std::unordered_set<std::string>& noreturn, const Macros& macros, const std::set<std::size_t>& restored, xstyle::check::Issues& issues);

} // namespace end
#endif /* ASM_H */
