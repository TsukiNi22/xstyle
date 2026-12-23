/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Reporter.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#define _IOManip
#include <utils/utils.hpp>
#include "xstyle/report/Reporter.hpp"
#include "xstyle/engine/Rules.hpp"
#include "xstyle/Tools.hpp"
#include <unistd.h>
#include <fstream>
#include <cstdlib>
#include <cstdio>

/* setup */
_cold void xstyle::Reporter::addFile(const xstyle::SourceFile& file)
{
    ++this->_files;
    ++this->_languages[file.getLanguage()];
}

_cold void xstyle::Reporter::addFixes(const std::string& file, const std::vector<xstyle::AppliedFix>& fixes)
{
    for (const xstyle::AppliedFix& fix: fixes)
        this->_fixes.push_back({file, fix});
}

_cold void xstyle::Reporter::addIgnores(const std::string& file, const std::vector<xstyle::AppliedFix>& added)
{
    for (const xstyle::AppliedFix& comment: added)
        this->_added.push_back({file, comment});
}

/* formatting */
_cold std::string xstyle::Reporter::ignoredCount_(void) const
{
    std::map<std::string, std::size_t> reasons;
    for (const xstyle::Issue& issue: this->_ignored)
        ++reasons[issue.ignoredBy];
    std::vector<std::string> counted;
    for (const char* reason: {"comment", "path", "rule"})
        if (reasons[reason] > 0) counted.push_back(std::string(reason) + " " + std::to_string(reasons[reason]));
    return std::to_string(this->_ignored.size()) + (counted.empty() ? "" : " (" + xstyle::join(counted, ", ") + ")");
}

/* output */
_cold void xstyle::Reporter::print(std::ostream& out) const
{
    if (this->_options.rtk) {
        out << this->rtk_();
        return;
    }
    const bool tty = this->_options.color && ::isatty(::fileno(stdout)) && !std::getenv("NO_COLOR");

    if (!this->_fixes.empty()) out << this->paint_(this->_options.dryRun ? "Would fix:" : "Fixed:", utils::iomanip::Color::Green, tty, true) << "\n" << this->fixes_(tty, this->_fixes) << "\n";
    if (!this->_added.empty())
        out << this->paint_(this->_options.dryRun ? "Would add the ignore comments:" : "Ignore comments added:", utils::iomanip::Color::Green, tty, true) << "\n" << this->fixes_(tty, this->_added) << "\n";
    if (!this->_options.summaryOnly && !this->_issues.empty()) out << this->issues_(tty) << "\n";
    if (!this->_options.summaryOnly && !this->_mandatory.empty()) out << this->mandatory_(tty) << "\n";
    if (!this->_options.summaryOnly && this->_options.showIgnored && !this->_ignored.empty())
        out << this->paint_("Ignored:", utils::iomanip::Color::BrightBlack, tty, true) << "\n" << this->ignored_(tty) << "\n";
    out << this->summary_(tty);
}

_cold void xstyle::Reporter::write(void) const
{
    if (!this->_options.report) return;
    const std::filesystem::path& path = *this->_options.report;
    xstyle::Format format = xstyle::Format::Text;
    if (this->_options.format) format = *this->_options.format;
    else if (path.extension() == ".md") format = xstyle::Format::Markdown;
    else if (path.extension() == ".json") format = xstyle::Format::Json;

    std::ofstream file(path, std::ios::trunc);
    if (!file.is_open()) throw utils::exception::ErrorException(utils::exception::InternalCode::Write, "Can't write the report " + path.string());
    switch (format) {
        case xstyle::Format::Markdown: file << this->markdown_(); break;
        case xstyle::Format::Json:     file << this->json_();     break;
        default:
            if (!this->_fixes.empty()) file << (this->_options.dryRun ? "Would fix:\n" : "Fixed:\n") << this->fixes_(false, this->_fixes) << "\n";
            if (!this->_added.empty()) file << (this->_options.dryRun ? "Would add the ignore comments:\n" : "Ignore comments added:\n") << this->fixes_(false, this->_added) << "\n";
            file << this->issues_(false) << "\n";
            if (!this->_mandatory.empty()) file << this->mandatory_(false) << "\n";
            if (this->_options.showIgnored && !this->_ignored.empty()) file << "Ignored:\n" << this->ignored_(false) << "\n";
            file << this->summary_(false);
            break;
    }
}

_cold int xstyle::Reporter::exitCode(void) const
{
    for (const xstyle::Issue& issue: this->_issues)
        if (issue.severity >= this->_options.failOn) return 1;
    return OK;
}

_cold std::string xstyle::Reporter::topLanguage(void) const
{
    // Code languages only (documentation / configuration files never lead)
    xstyle::Language top = xstyle::Language::Other;
    std::size_t best = 0;
    for (const auto &[language, count]: this->_languages) {
        if (language == xstyle::Language::Markdown || language == xstyle::Language::Json || language == xstyle::Language::Yaml
            || language == xstyle::Language::CMake || language == xstyle::Language::Makefile || count <= best) continue;
        top = language;
        best = count;
    }
    return best == 0 ? "" : std::string(xstyle::language_name(top));
}

/* constructor */
xstyle::Reporter::Reporter(const xstyle::Options& options, const xstyle::ProjectInfo& project, const bool libutils)
: _options(options), _project(project), _libutils(libutils)
{
    /* Nothing */
}
