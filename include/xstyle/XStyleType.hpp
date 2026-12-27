/**************************************************************\
Edition:
##  @date 06/10/2026 by @author Tsukini

File Name:
##  @file XStyleType.hpp

File Description:
##  Types shared by every part of xstyle (rules, issues, fixes, options, project)
\**************************************************************/

#ifndef XSTYLETYPE_H
    #define XSTYLETYPE_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #include <unordered_set>    // std::unordered_set
    #include <string_view>      // std::string_view
    #include <filesystem>       // std::filesystem::path
    #include <optional>         // std::optional
    #include <utility>          // std::pair
    #include <cstdint>          // std::uint8_t
    #include <string>           // std::string
    #include <vector>           // std::vector
    #include <map>              // std::map

namespace xstyle { // namespace start
//----------------------------------------------------------------//
/* ENUM */

enum class Severity: std::uint8_t {
    Negligible,
    Minor,
    Major,
    Unforgivable,
    Mandatory, // never counted (exit status, hooks, totals), only displayed: R34
};

enum class Language: std::uint8_t {
    Cpp,
    C,
    Python,
    Shell,
    Lua,
    JavaScript,
    Rust,
    CMake,
    Makefile,
    Yaml,
    Json,
    Markdown,
    Asm, // NASM (.asm, .s, .S; a GAS file only gets the generic rules)
    Other,
};

enum class FixMode: std::uint8_t {
    Manual, // hint only
    Auto, // safe fix, applied by --fix
    Force, // can change the behavior, applied by --fix --force
    Dangerous, // guessed (types...), can be wrong: applied by --fix --dangerous-force
    Ask, // applied by --fix after a question (or the matching option)
};

enum class FixKind: std::uint8_t {
    Replace, // replace [line, line + count) by lines
    FinalNewline, // add the missing final newline
    Crlf, // convert every CRLF to LF
};

enum class LinkMode: std::uint8_t {
    File, // file://<path> (OSC 8)
    Vscode, // vscode://file/<path>:<line>:<column>
    None,
};

enum class Format: std::uint8_t {
    Text,
    Markdown,
    Json,
};

enum class DirectiveKind: std::uint8_t {
    Ignore, // xstyle: ignore [CODES]: this line
    IgnoreNext, // xstyle: ignore-next [N] [CODES]: the next N lines (1 by default)
    IgnoreFile, // xstyle: ignore-file [CODES]: the whole file
    SkipFile, // xstyle: skip-file: the file is not checked nor counted
    Off, // xstyle: off [CODES]: up to the next xstyle: on (or the end of the file)
    On, // xstyle: on [CODES]: closes the off regions (of these codes)
};

//----------------------------------------------------------------//
/* STRUCT */

struct Rule {
    std::string_view code;
    xstyle::Severity severity = xstyle::Severity::Minor;
    xstyle::FixMode fix = xstyle::FixMode::Manual; // best fix available (a given issue can be less)
    std::string_view languages; // "*" = every language, else <lang>,<lang> (cpp, c, py, sh...)
    std::string_view description;
};

struct RuleDoc {
    std::string_view link; // documentation of the rule, shown as a green link with the issue
    std::string_view details; // longer explanation, shown by --explain
};

struct Fix {
    xstyle::FixKind kind = xstyle::FixKind::Replace;
    std::size_t line = 0; // first replaced line (0-based)
    std::size_t count = 1; // number of replaced lines (0 = insertion before line)
    std::vector<std::string> lines; // new content
    bool unsafe = false; // can change the behavior: only with --force
    bool dangerous = false; // guessed, can be wrong: only with --dangerous-force
};

struct Issue {
    std::string file; // path displayed (relative when possible)
    std::filesystem::path path; // absolute path (hyperlinks)
    std::size_t line = 0; // 1-based, 0 = whole file
    std::size_t column = 0; // 1-based, 0 = whole line
    std::string code;
    xstyle::Severity severity = xstyle::Severity::Minor;
    std::string message;
    std::string source; // line content (empty for whole file)
    std::string suggestion; // proposed fix, as text
    std::string link; // documentation of the rule (hyperlink)
    std::optional<xstyle::Fix> fix; // automatic fix (only for fixable rules)
    xstyle::FixMode mode = xstyle::FixMode::Manual; // how this issue can be fixed
    std::string ignoredBy; // empty: reported, else comment | path | rule (counted, listed by --show-ignored)
};

struct Directive {
    xstyle::DirectiveKind kind = xstyle::DirectiveKind::Ignore;
    std::size_t line = 0; // 1-based line of the comment
    std::vector<std::string> codes; // codes / prefixes / patterns (empty = every rule)
    std::size_t first = 0; // first line covered (1-based, 0 = the whole file, its line 0 issues included)
    std::size_t last = 0; // last line covered (1-based, inclusive)
};

struct AppliedFix {
    std::string code;
    std::size_t line = 0; // 1-based, before the fix
    std::vector<std::string> before;
    std::vector<std::string> after;
};

struct Migration {
    std::string from; // utils::network::socket::is_ip | isloaded (member)
    std::string to; // utils::network::is_ip | isLoaded (member)
    bool member = false; // called with . or ->
};

struct ProjectInfo {
    std::filesystem::path root; // git root, else the working directory
    bool libutilsInstalled = false;
    std::filesystem::path libutilsInclude; // <prefix>/include (contains utils/utils.hpp)
    std::string libutilsVersion = "[unknown]";
    bool libutilsUsed = false; // find_package(utils) or utils.hpp included by the project
    bool isLibutils = false; // the project is libutils itself
    std::vector<xstyle::Migration> migrations; // parsed from the installed headers
    std::unordered_set<std::string> attributeMacros; // _hot, _cold... (installed headers or fallback)
    bool cProject = false; // C / assembly sources and no C++ ones outside of the tests in the whole project: its .h are C
    bool cppTests = false; // C++ sources in the tests of a cProject: a .h holding C++ stays C++
    std::unordered_set<std::string> returning; // free functions of the project returning a value (their result must be used or cast to (void))
    std::unordered_set<std::string> voidFunctions; // free functions of the project returning void (a name in both sets is ambiguous: never reported)
    std::unordered_set<std::string> helpers; // unqualified free functions named name_ (declared in a header: called without this->)
    std::unordered_set<std::string> staticMethods; // Class::name of the static member functions (their out of line body has no this)
    std::unordered_set<std::string> namespaces; // every component of the namespace names
    std::unordered_set<std::string> classes; // class / struct names
};

struct Options {
    std::vector<std::filesystem::path> paths;
    bool recursive = false;
    bool fix = false;
    bool dryRun = false;
    bool force = false; // also the fixes that can change the behavior
    bool dangerous = false; // also the guessed fixes (implies force)
    std::optional<std::string> header; // banner of the missing file headers: none | default | <text> (asked when not given)
    std::string headerDescription; // empty = default description
    std::vector<std::string> fixCodes; // empty = every fixable code
    std::vector<std::string> codes; // only these codes / prefixes (empty = every code)
    std::vector<std::string> ignored; // never these codes / prefixes
    std::vector<std::string> excludes; // path patterns skipped (substring or * glob)
    bool inlineIgnores = true; // the xstyle: ... comments, the .xignore files and the [[path]] of .xconfig (--no-inline-ignore: off)
    std::vector<std::string> ignorePaths; // --ignore-path GLOB[:CODES] (no codes: every rule)
    bool gitignore = true; // the files ignored by git are skipped (--no-gitignore: checked)
    bool showIgnored = false; // --show-ignored: list the issues ignored, not only their count
    bool addIgnore = false; // --add-ignore: write xstyle: ignore CODE on the lines of the issues left
    std::vector<xstyle::Language> languages; // empty = every known language
    bool topOnly = false; // only the most used language
    xstyle::Severity minSeverity = xstyle::Severity::Negligible; // reported from this one
    std::vector<xstyle::FixMode> modes; // only these fix levels (empty = every level)
    bool changedOnly = false; // --diff / --staged: only the changed lines
    std::string diffRef = "HEAD"; // --diff=<ref>
    bool staged = false;
    std::map<std::filesystem::path, std::vector<std::pair<std::size_t, std::size_t>>> changedLines; // file -> <first, last> lines (1-based)
    bool commit = false; // commit the fixed files only
    bool commitAll = false; // commit every tracked change + the fixes
    std::string commitMessage; // empty: chore(style): apply the xstyle fixes
    xstyle::Severity failOn = xstyle::Severity::Negligible; // exit 1 from this one
    bool r34 = false; // --r34: Rule 34 read, understood and accepted (the mandatory R34 is not displayed)
    std::optional<std::filesystem::path> report; // report file
    std::optional<xstyle::Format> format; // report format (default: from the extension)
    bool summaryOnly = false;
    bool rtk = false; // compact output for an AI: one line per issue, no color / source / table
    bool color = true;
    xstyle::LinkMode link = xstyle::LinkMode::File;
    std::string libutils = "auto"; // auto | on | off
};

} // namespace end
#endif /* XSTYLETYPE_H */
