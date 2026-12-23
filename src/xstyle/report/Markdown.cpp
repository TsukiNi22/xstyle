/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Markdown.cpp

File Description:
##  Markdown report
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/report/Reporter.hpp"
#include "xstyle/engine/Rules.hpp"
#include <algorithm>
#include <sstream>
#include <map>

/* tools */
_cold static std::string markdown_escape_(const std::string& s)
{
    std::string out;
    for (const char c: s)
        out += c == '|' ? std::string("\\|") : c == '`' ? std::string("'") : std::string(1, c);
    return out;
}

/* output */
_cold std::string xstyle::Reporter::markdown_(void) const
{
    std::ostringstream out;
    std::map<xstyle::Severity, std::size_t> severities;
    for (const xstyle::Issue& issue: this->_issues)
        ++severities[issue.severity];

    out << "# xstyle report\n\n";
    out << "Project: `" << this->_project.root.string() << "` - " << this->_files << " files checked";
    if (!this->topLanguage().empty()) out << " - top language: " << this->topLanguage();
    out << "\n\n";
    out << "| Severity | Issues |\n|---|---|\n";
    for (const xstyle::Severity severity: xstyle::SEVERITIES)
        out << "| " << xstyle::severity_name(severity) << " | " << severities[severity] << " |\n";
    out << "| **total** | **" << this->_issues.size() << "** |\n\n";
    for (const xstyle::Issue& issue: this->_mandatory)
        out << "Mandatory (not counted): `" << issue.code << "` " << markdown_escape_(issue.message) << " ([" << issue.link << "](" << issue.link << ")) - " << markdown_escape_(issue.suggestion) << "\n\n";
    if (!this->_ignored.empty()) out << "Ignored: " << this->ignoredCount_() << " issue(s) silenced\n\n";
    if (this->_options.fix) out << "Fixed: " << this->_fixes.size() << " issue(s)" << (this->_options.dryRun ? " (dry run)" : "") << "\n\n";

    std::string file;
    for (const xstyle::Issue& issue: this->_issues) {
        if (issue.file != file) {
            file = issue.file;
            out << "\n## `" << file << "`\n\n| Line | Severity | Code | Fix | Issue | Fix / hint |\n|---|---|---|---|---|---|\n";
        }
        std::string suggestion = issue.suggestion;
        std::replace(suggestion.begin(), suggestion.end(), '\n', ' ');
        std::error_code error;
        const std::filesystem::path base = std::filesystem::absolute(*this->_options.report, error).parent_path();
        const std::string link = std::filesystem::proximate(issue.path, base, error).generic_string();
        out << "| [" << issue.line << "](" << link << "#L" << issue.line << ") | " << xstyle::severity_name(issue.severity) << " | `" << issue.code << "` | " << xstyle::fix_mode_name(issue.mode) << " | "
            << markdown_escape_(issue.message) << " | " << (suggestion.empty() ? "" : "`" + markdown_escape_(suggestion) + "`") << " |\n";
    }
    return out.str();
}
