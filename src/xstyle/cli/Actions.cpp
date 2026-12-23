/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Actions.cpp

File Description:
##  What xstyle does besides checking: file headers, ignore comments, commit, R34, libutils reference
\**************************************************************/

#define _Exception
#define _Attribute
#define _Arguments
#include <utils/utils.hpp>
#include "xstyle/report/Reporter.hpp"
#include "xstyle/generate/Header.hpp"
#include "xstyle/project/Project.hpp"
#include "xstyle/check/Checks.hpp"
#include "xstyle/generate/R34.hpp"
#include "xstyle/engine/Rules.hpp"
#include "xstyle/project/Git.hpp"
#include "xstyle/cli/Core.hpp"
#include "xstyle/Tools.hpp"
#include <functional>
#include <algorithm>
#include <iostream>
#include <unistd.h>
#include <fstream>
#include <regex>
#include <map>

/* tools */
_cold static std::filesystem::path libutils_skill_(void)
{
    // libutils skill of the ai-utils repository: $XSTYLE_LIBUTILS_SKILL, else the installed skills (~/.claude/skills), else the clone
    if (const char* env = std::getenv("XSTYLE_LIBUTILS_SKILL"))
        return env;
    const std::filesystem::path base = xstyle::home_path();
    const std::filesystem::path installed = base / ".claude" / "skills" / "libutils";
    if (std::filesystem::exists(installed / "reference"))
        return installed;
    return base / "personal_delivery" / "other" / "ai-utils" / "libutils" / "libutils";
}

/* fix */
_cold std::vector<xstyle::AppliedFix> xstyle::Core::header_(const xstyle::Checker& checker, xstyle::SourceFile& source)
{
    // Missing file header: --header, else asked when there is a terminal (skipped otherwise)
    const bool assembly = source.getLanguage() == xstyle::Language::Asm;
    const std::string code = assembly ? "ASM-HEADER" : source.getLanguage() == xstyle::Language::C ? "C-HEADER" : "CPP-HEADER";
    if ((!source.isCLike() && !assembly) || !checker.wants(code)) return {};
    const std::vector<xstyle::Issue> issues = checker.check(source);
    if (std::none_of(issues.begin(), issues.end(), [&code](const xstyle::Issue& issue) {return issue.code == code;})) return {};

    std::string banner;
    std::string description = this->_options.headerDescription;
    if (this->_options.header) {
        banner = *this->_options.header;
    } else if (this->_headerAnswer) {
        banner = this->_headerAnswer->first;
        description = this->_headerAnswer->second;
    } else {
        if (!::isatty(::fileno(stdin))) return {};
        std::string answer;
        std::cerr << source.getDisplay() << ": no file header. Banner: [n]one, [d]efault (XARTANIA), [t]ext, [s]kip"
            << " (upper case: same answer for the next files) > " << std::flush;
        if (!std::getline(std::cin, answer) || answer.empty()) return {};
        const char choice = answer[0];
        const char lowerChoice = static_cast<char>(std::tolower(static_cast<unsigned char>(choice)));
        if (lowerChoice == 's') {
            if (choice == 'S') this->_headerAnswer = {"", ""};
            return {};
        }
        banner = lowerChoice == 'n' ? "none" : "default";
        if (lowerChoice == 't') {
            std::cerr << "Banner text > " << std::flush;
            if (!std::getline(std::cin, banner) || xstyle::trim(banner).empty()) banner = "default";
        }
        std::cerr << "Description (empty: the default one) > " << std::flush;
        (void)std::getline(std::cin, description);
        if (std::isupper(static_cast<unsigned char>(choice))) this->_headerAnswer = {banner, description};
    }
    if (banner.empty()) return {}; // skip for every file
    if (!xstyle::banner_available() && xstyle::lower(banner) != "none") {
        std::cerr << "xstyle: built without the banner font, header written without banner" << std::endl;
        banner = "none";
    }

    const std::string file = source.getPath().filename().string();
    std::vector<std::string> header = assembly ? xstyle::make_line_header(file, banner, description, source.isGas() ? "#" : ";") : xstyle::make_header(file, banner, description);
    header.push_back("");
    source.apply({xstyle::Fix{xstyle::FixKind::Replace, 0, 0, header, false}});
    return {xstyle::AppliedFix{code, 1, {}, header}};
}

_cold std::vector<xstyle::AppliedFix> xstyle::Core::addIgnore_(const xstyle::Checker& checker, xstyle::SourceFile& source) const
{
    // An ignore directive (codes left on the line) at the end of the line of every issue, in the comment of the language; never on a line that ends
    // in a string / here-document / continuation, an empty line, a line that has a directive already, nor for a whole file issue
    static const std::map<xstyle::Language, std::string> prefixes = {
        {xstyle::Language::Cpp, "//"}, {xstyle::Language::C, "//"}, {xstyle::Language::JavaScript, "//"}, {xstyle::Language::Rust, "//"},
        {xstyle::Language::Python, "#"}, {xstyle::Language::Shell, "#"}, {xstyle::Language::CMake, "#"}, {xstyle::Language::Makefile, "#"},
        {xstyle::Language::Lua, "--"}, {xstyle::Language::Asm, ";"},
    };
    auto prefix = prefixes.find(source.getLanguage());
    if (prefix == prefixes.end()) return {};
    std::map<std::size_t, std::set<std::string>> lines; // 0-based line -> codes
    for (const xstyle::Issue& issue: checker.check(source))
        if (issue.line > 0) lines[issue.line - 1].insert(issue.code);

    std::vector<xstyle::Fix> fixes;
    std::vector<xstyle::AppliedFix> applied;
    const std::vector<std::string>& text = source.getLines();
    for (const auto &[line, codes]: lines) {
        const std::string& current = text[line];
        const std::size_t last = current.find_last_not_of(" \t");
        if (last == std::string::npos || current[last] == '\\' || current.find("xstyle:") != std::string::npos) continue;
        const bool masked = source.getCode()[line].size() > last && source.getCode()[line][last] == ' ' && source.getComments()[line].size() > last && source.getComments()[line][last] == ' ';
        if (masked) continue; // string, here-document: the comment would be data
        const std::string list = xstyle::join(codes, ",");
        const std::string added = current + " " + prefix->second + " xstyle: ignore " + list;
        fixes.push_back(xstyle::Fix{xstyle::FixKind::Replace, line, 1, {added}});
        applied.push_back(xstyle::AppliedFix{list, line + 1, {current}, {added}});
    }
    if (fixes.empty()) return applied;
    source.apply(fixes);

    // A comment that would silence nothing (the comment itself removes the issue: trailing whitespace...) is taken back
    std::vector<xstyle::Fix> back;
    for (const std::size_t line: checker.unused(source)) {
        auto it = std::find_if(applied.begin(), applied.end(), [&](const xstyle::AppliedFix& a) {return a.line == line;});
        if (it == applied.end()) continue;
        back.push_back(xstyle::Fix{xstyle::FixKind::Replace, line - 1, 1, it->before});
        applied.erase(it);
    }
    if (!back.empty()) source.apply(back);
    return applied;
}

/* r34 */
_cold void xstyle::Core::mandatory_(const xstyle::Checker& checker, xstyle::Reporter& reporter, const std::filesystem::path& cwd, xstyle::FixedCodes& fixedCodes) const
{
    // R34 (mandatory): once for the whole project until it is acknowledged, never counted
    if (!checker.shows("R34") || this->_options.r34 || xstyle::r34_file_exists(cwd)) return;
    if (!this->_options.modes.empty() && std::find(this->_options.modes.begin(), this->_options.modes.end(), xstyle::FixMode::Force) == this->_options.modes.end()) return;

    const xstyle::Rule* rule = xstyle::find_rule("R34");
    if (this->_options.fix && this->_options.force && checker.wants("R34")) {
        // --fix --force: R34.md, a long explanation of the rule, in the working directory (it acknowledges the rule)
        if (!this->_options.dryRun) {
            std::ofstream document(cwd / R34_FILE);
            if (!document.is_open()) throw utils::exception::ErrorException(utils::exception::InternalCode::Write, std::string("Can't write ") + R34_FILE);
            document << xstyle::r34_document();
            ++fixedCodes[cwd / R34_FILE]["R34"];
        }
        reporter.addFixes(R34_FILE, {xstyle::AppliedFix{"R34", 1, {}, {std::string("(new file ") + R34_FILE + ")"}}});
    } else {
        xstyle::Issue issue;
        issue.file = ".";
        issue.path = cwd;
        issue.code = "R34";
        issue.severity = rule->severity;
        issue.message = std::string(rule->description);
        issue.link = std::string(xstyle::find_doc("R34")->link);
        issue.suggestion = std::string("xstyle --fix --force writes ") + R34_FILE + " (or the flag --r34, or the integer 34 / r34 in the code); xstyle -x R34 explains it";
        issue.mode = rule->fix;
        reporter.addMandatory(issue);
    }
}

/* git */
_cold void xstyle::Core::commit_(const std::filesystem::path& repository, const xstyle::FixedCodes& fixedCodes, const std::set<std::filesystem::path>& dirty) const
{
    // --commit: only the files that had no change before the fixes (their own changes would be mixed in the commit)
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (const auto &[file, _]: fixedCodes) {
        if (dirty.contains(std::filesystem::weakly_canonical(file, error))) {
            std::cerr << "xstyle: " << std::filesystem::proximate(file, error).generic_string() << " had changes before the fixes: not committed (--commit-all to include them)" << std::endl;
            continue;
        }
        files.push_back(file);
    }
    if (files.empty() && !this->_options.commitAll) {
        std::cerr << "xstyle: nothing to commit" << std::endl;
        return;
    }

    // chore(style): apply the xstyle fixes (N issues), one line per rule in the body (committed files only)
    std::map<std::string, std::size_t> codes;
    for (const std::filesystem::path& file: files)
        for (const auto &[code, count]: fixedCodes.at(file))
            codes[code] += count;
    std::size_t total = 0;
    std::string body;
    for (const auto &[code, count]: codes) {
        total += count;
        body += "- " + code + ": " + std::to_string(count) + "\n";
    }
    std::string message = this->_options.commitMessage;
    if (message.empty()) message = "chore(style): apply the xstyle fixes (" + std::to_string(total) + " issue" + (total > 1 ? "s" : "") + ")\n\n" + body;
    if (!xstyle::git::commit(repository, files, message, this->_options.commitAll))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "git commit failed (nothing to commit, hook or identity?)");
    const std::string hash = xstyle::trim(xstyle::git::run(repository, {"log", "-1", "--format=%h %s"}).out);
    if (!this->_options.report) std::cout << "Committed: " << hash << std::endl;
}

/* libutils */
_cold void xstyle::Core::libutilsCheck_(void)
{
    // Reference of the libutils skill (VERSION.md) vs the installed headers and the libutils repository
    static const std::regex version(R"(Version \(`CMakeLists.txt`\) \| `([^`]+)`)");
    static const std::regex hash(R"(\| Commit \| `([0-9a-f]+)`)");
    const std::filesystem::path reference = libutils_skill_() / "reference" / "VERSION.md";
    std::ifstream file(reference);
    const std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    std::smatch match;
    const std::string referenceVersion = std::regex_search(content, match, version) ? match[1].str() : "";
    const std::string referenceHash = std::regex_search(content, match, hash) ? match[1].str() : "";
    if (referenceVersion.empty() || referenceHash.empty()) {
        std::cout << "status: unknown (no reference at " << reference.string() << ")" << std::endl;
        this->_exit = KO;
        return;
    }

    bool upToDate = true;
    bool older = false;     // the libutils installed older than the reference: the library to update, not the reference
    const xstyle::ProjectInfo project = xstyle::detect_project(std::filesystem::current_path());
    std::cout << "reference: " << referenceVersion << " (" << referenceHash.substr(0, 7) << ")" << std::endl;
    if (project.libutilsInstalled) {
        // which way: an older libutils installed (update it), or an older reference (regenerate it)
        const std::function<std::vector<int>(const std::string&)> parts = [](const std::string& v) {
            std::vector<int> n;
            for (const std::string& p: xstyle::split(v.starts_with("v") ? v.substr(1) : v, '.'))
                n.push_back(std::atoi(p.c_str()));
            return n;
        };
        older = parts(project.libutilsVersion) < parts(referenceVersion);
        std::cout << "installed: " << project.libutilsVersion << (project.libutilsVersion == referenceVersion ? "" : older
            ? " (older than the reference: update libutils, libutils-install skill)" : " (newer than the reference)") << std::endl;
        upToDate = upToDate && project.libutilsVersion == referenceVersion;
    } else {
        std::cout << "installed: none" << std::endl;
    }
    const char* env = std::getenv("LIBUTILS");
    const std::filesystem::path repository = env ? env : xstyle::home_path() / "personal_delivery" / "cpp" / "libutils";
    if (xstyle::git::root(repository)) {
        const std::string ahead = xstyle::trim(xstyle::git::run(repository, {"rev-list", "--count", referenceHash + "..HEAD", "--", "include", "src", "CHANGELOG.md"}).out);
        std::cout << "repository: " << repository.string() << ", " << (ahead.empty() ? "?" : ahead) << " commit(s) after the reference" << std::endl;
        upToDate = upToDate && ahead == "0";
    }
    std::cout << "status: " << (upToDate ? "up to date" : older ? "libutils installed is older than the reference (update it: libutils-install skill, libutils.sh update)"
        : "outdated (bash " + (libutils_skill_() / "scripts" / "update.sh").string() + " to regenerate the reference)") << std::endl;
    this->_exit = upToDate ? OK : 1;
}
