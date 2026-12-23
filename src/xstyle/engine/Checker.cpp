/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Checker.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/Checks.hpp"
#include "xstyle/engine/Checker.hpp"
#include "xstyle/project/Ignore.hpp"
#include "xstyle/engine/Rules.hpp"
#include "xstyle/Tools.hpp"
#include <functional>
#include <algorithm>
#include <regex>

/* selection */
_hot bool xstyle::Checker::chosen_(std::string_view code, const bool fix) const
{
    // -c / --fix CODES (without -i)
    const std::vector<std::string>& codes = fix && !this->_options.fixCodes.empty() ? this->_options.fixCodes : this->_options.codes;

    if (fix && !this->_options.fixCodes.empty() && !this->_options.codes.empty() && !xstyle::matches_any(code, this->_options.codes)) return false;
    return codes.empty() || xstyle::matches_any(code, codes);
}

_hot bool xstyle::Checker::selected_(std::string_view code, const bool fix) const
{
    return !xstyle::matches_any(code, this->_options.ignored) && this->chosen_(code, fix);
}

/* check */
_hot xstyle::check::Issues xstyle::Checker::raw_(const xstyle::SourceFile& file, bool& templateFile) const
{
    // Every issue of the file, before any selection
    xstyle::check::Issues issues;
    const xstyle::Language language = file.getLanguage();

    // A template ({{NAME}} placeholders) is not valid code yet: only the generic rules
    static const std::regex placeholder(R"(\{\{[A-Z][A-Z0-9_]*\}\})");
    templateFile = std::any_of(file.getLines().begin(), file.getLines().end(), [](const std::string& line) {
        return line.find("{{") != std::string::npos && std::regex_search(line, placeholder);
    });

    xstyle::check::generic(file, issues);
    if (!templateFile) {
        if (file.isCLike()) xstyle::check::cpp(file, this->_project, issues);
        if (language == xstyle::Language::C) xstyle::check::c(file, issues);
        if (language == xstyle::Language::Asm) xstyle::check::assembly(file, issues);
        if (language == xstyle::Language::Cpp && this->_libutils) xstyle::check::libutils(file, this->_project, issues);
        if (language == xstyle::Language::Python) xstyle::check::python(file, issues);
        if (language == xstyle::Language::Shell) xstyle::check::shell(file, issues);
        if (language == xstyle::Language::Rust) xstyle::check::rust(file, issues);
        if (language == xstyle::Language::CMake) xstyle::check::cmake(file, issues);
    }
    return issues;
}

_hot std::vector<std::size_t> xstyle::Checker::unused(const xstyle::SourceFile& file) const
{
    bool templateFile = false;
    xstyle::check::Issues issues = this->raw_(file, templateFile);
    std::vector<std::size_t> lines;
    if (templateFile) return lines;
    const std::size_t count = issues.size();
    this->unused_(file, xstyle::Checker::directives(file), issues);
    for (std::size_t i = count; i < issues.size(); ++i)
        lines.push_back(issues[i].line);
    return lines;
}

_hot std::vector<xstyle::Issue> xstyle::Checker::run_(const xstyle::SourceFile& file, const bool fix, std::vector<xstyle::Issue>* ignored) const
{
    bool templateFile = false;
    xstyle::check::Issues issues = this->raw_(file, templateFile);
    const xstyle::Language language = file.getLanguage();

    // Selection: language of the rule, codes, severity, changed lines; then what is ignored (counted): comments (and the ones that silence
    // nothing), rules ignored by path (.xignore, [[path]] of .xconfig, --ignore-path), rules ignored (-i)
    const std::vector<xstyle::Directive> directives = this->_options.inlineIgnores ? xstyle::Checker::directives(file) : std::vector<xstyle::Directive>();
    const std::vector<std::string> pathCodes = this->_ignore ? this->_ignore->codes(file.getPath()) : std::vector<std::string>();
    if (!templateFile) this->unused_(file, directives, issues);
    std::erase_if(issues, [&](xstyle::Issue& issue) {
        const xstyle::Rule* rule = xstyle::find_rule(issue.code);
        if (!rule || !xstyle::rule_applies(*rule, language) || !this->chosen_(issue.code, fix) || issue.severity < this->_options.minSeverity
            || (!this->_options.modes.empty() && std::find(this->_options.modes.begin(), this->_options.modes.end(), issue.mode) == this->_options.modes.end())
            || !this->changed_(file, issue.line)) return true;
        if (this->suppressed_(directives, issue)) issue.ignoredBy = "comment";
        else if (xstyle::matches_any(issue.code, pathCodes)) issue.ignoredBy = "path";
        else if (xstyle::matches_any(issue.code, this->_options.ignored)) issue.ignoredBy = "rule";
        else return false;
        if (ignored) ignored->push_back(issue);
        return true;
    });
    std::stable_sort(issues.begin(), issues.end(), [](const xstyle::Issue& a, const xstyle::Issue& b) {return a.line != b.line ? a.line < b.line : a.column < b.column;});
    return issues;
}

_hot bool xstyle::Checker::changed_(const xstyle::SourceFile& file, const std::size_t line) const
{
    // --diff / --staged: only the issues on a changed line (whole file issues: the file changed)
    if (!this->_options.changedOnly) return true;
    std::error_code error;
    auto it = this->_options.changedLines.find(std::filesystem::weakly_canonical(file.getPath(), error));
    if (it == this->_options.changedLines.end()) return false;
    if (line == 0) return true;
    return std::any_of(it->second.begin(), it->second.end(), [&](const std::pair<std::size_t, std::size_t>& range) {return line >= range.first && line <= range.second;});
}

/* fix */
_hot std::vector<xstyle::AppliedFix> xstyle::Checker::fix(xstyle::SourceFile& file) const
{
    std::vector<xstyle::AppliedFix> applied;

    for (std::size_t pass = 0; pass < FIX_PASSES; ++pass) {
        // Non-overlapping fixes of this pass (the others come back on the next pass)
        std::vector<xstyle::Fix> fixes;
        std::vector<std::pair<std::size_t, std::size_t>> ranges;
        for (const xstyle::Issue& issue: this->run_(file, true)) {
            if (!issue.fix || (issue.fix->unsafe && !this->_options.force) || (issue.fix->dangerous && !this->_options.dangerous)) continue;
            const xstyle::Fix& fix = *issue.fix;
            xstyle::AppliedFix record{issue.code, issue.line, {}, fix.lines};
            if (fix.kind != xstyle::FixKind::Replace) {
                record.before = {fix.kind == xstyle::FixKind::Crlf ? "(CRLF line endings)" : "(no final newline)"};
                record.after = {fix.kind == xstyle::FixKind::Crlf ? "(LF line endings)" : "(final newline)"};
                fixes.push_back(fix);
                applied.push_back(record);
                continue;
            }
            const std::size_t first = fix.line;
            const std::size_t last = fix.line + std::max<std::size_t>(fix.count, 1);
            if (std::any_of(ranges.begin(), ranges.end(), [&](const std::pair<std::size_t, std::size_t>& r) {return first < r.second + 1 && r.first < last + 1;})) continue;
            const std::vector<std::string>& lines = file.getLines();
            record.before.assign(lines.begin() + static_cast<std::ptrdiff_t>(std::min(first, lines.size())), lines.begin() + static_cast<std::ptrdiff_t>(std::min(first + fix.count, lines.size())));
            if (record.before == record.after) continue; // no-op: would loop forever
            ranges.push_back({first, last});
            fixes.push_back(fix);
            applied.push_back(record);
        }
        if (fixes.empty()) break;
        file.apply(fixes);
    }
    return applied;
}

/* constructor */
xstyle::Checker::Checker(const xstyle::Options& options, const xstyle::ProjectInfo& project, const xstyle::Ignore* ignore)
: _options(options), _project(project), _ignore(ignore)
{
    if (this->_options.libutils == "on") this->_libutils = true;
    else if (this->_options.libutils == "off") this->_libutils = false;
    else this->_libutils = this->_project.libutilsInstalled && this->_project.libutilsUsed;
}
