/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Terminal.cpp

File Description:
##  Output of the issues in a terminal (and in a text report): issues, fixes, ignored, summary
\**************************************************************/

#define _Attribute
#define _IOManip
#include <utils/utils.hpp>
#include "xstyle/report/Reporter.hpp"
#include "xstyle/engine/Rules.hpp"
#include "xstyle/Tools.hpp"
#include <functional>
#include <algorithm>
#include <sstream>
#include <array>
#include <set>

// How a fix level is shown, in the order of xstyle::FixMode
struct ModeStyle {
    const char* tag;
    utils::iomanip::Color color;
    const char* label; // of its suggestion
};

/* formatting */
_cold std::string xstyle::Reporter::paint_(const std::string& text, const utils::iomanip::Color color, const bool tty, const bool bold) const
{
    if (!tty) return text;
    return (bold ? utils::iomanip::strong() : "") + utils::iomanip::color(color) + text + utils::iomanip::reset();
}

_cold std::string xstyle::Reporter::severity_(const xstyle::Severity severity, const bool tty) const
{
    const std::string name = std::string(xstyle::severity_name(severity));
    switch (severity) {
        case xstyle::Severity::Unforgivable: return this->paint_(name, utils::iomanip::Color::BrightMagenta, tty, true);
        case xstyle::Severity::Major:        return this->paint_(name, utils::iomanip::Color::BrightRed, tty, true);
        case xstyle::Severity::Minor:        return this->paint_(name, utils::iomanip::Color::Yellow, tty);
        default:                             return this->paint_(name, utils::iomanip::Color::BrightBlack, tty);
    }
}

_cold std::string xstyle::Reporter::location_(const xstyle::Issue& issue, const bool tty) const
{
    std::string text = issue.file;
    if (issue.line > 0) text += ":" + std::to_string(issue.line) + ":" + std::to_string(issue.column);
    if (!tty || this->_options.link == xstyle::LinkMode::None) return text;

    const std::string absolute = issue.path.string();
    if (this->_options.link == xstyle::LinkMode::Vscode)
        return utils::iomanip::hyperlink(utils::iomanip::strong() + text + utils::iomanip::reset(), "vscode://file" + absolute + ":" + std::to_string(issue.line) + ":" + std::to_string(issue.column));
    return utils::iomanip::file_hyperlink(utils::iomanip::strong() + text + utils::iomanip::reset(), absolute);
}

_cold std::string xstyle::Reporter::issues_(const bool tty) const
{
    static const std::array<ModeStyle, 5> styles = {{
        {"[manual]", utils::iomanip::Color::BrightBlack, "hint"},
        {"[auto-fix]", utils::iomanip::Color::Green, "fix"},
        {"[force-fix]", utils::iomanip::Color::Yellow, "force"},
        {"[danger-fix]", utils::iomanip::Color::BrightMagenta, "danger"},
        {"[ask-fix]", utils::iomanip::Color::Cyan, "hint"},
    }};
    std::ostringstream out;
    std::string file;

    for (const xstyle::Issue& issue: this->_issues) {
        if (issue.file != file && !file.empty()) out << "\n";
        file = issue.file;
        const ModeStyle& style = styles[static_cast<std::size_t>(issue.mode)];
        out << this->location_(issue, tty) << " " << this->severity_(issue.severity, tty) << " " << this->paint_(issue.code, utils::iomanip::Color::Cyan, tty) << " " << this->paint_(style.tag, style.color, tty)
            << " " << issue.message << "\n";
        if (issue.line > 0) out << this->gutter_(std::to_string(issue.line), tty) << xstyle::truncate(issue.source, 157) << "\n";
        std::istringstream suggestion(issue.suggestion);
        const char* label = style.label;
        for (std::string line; std::getline(suggestion, line); label = "")
            out << this->gutter_(label, tty) << this->paint_(line, issue.fix ? utils::iomanip::Color::Green : utils::iomanip::Color::BrightBlue, tty) << "\n";
    }
    return out.str();
}

_cold std::string xstyle::Reporter::mandatory_(const bool tty) const
{
    // Mandatory rules (R34): always displayed, with the green link to their documentation, never counted
    std::ostringstream out;

    for (const xstyle::Issue& issue: this->_mandatory) {
        out << this->location_(issue, tty) << " " << this->paint_(std::string(xstyle::severity_name(issue.severity)), utils::iomanip::Color::BrightCyan, tty, true) << " "
            << this->paint_(issue.code, utils::iomanip::Color::Cyan, tty) << " " << this->paint_("[force-fix]", utils::iomanip::Color::Yellow, tty) << " " << issue.message << "\n";
        if (!issue.link.empty()) {
            const std::string link = tty && this->_options.link != xstyle::LinkMode::None ? utils::iomanip::color(utils::iomanip::Color::Green) + utils::iomanip::hyperlink(issue.link, issue.link) + utils::iomanip::reset() : issue.link;
            out << this->gutter_("link", tty) << link << "\n";
        }
        out << this->gutter_("hint", tty) << this->paint_(issue.suggestion, utils::iomanip::Color::BrightBlue, tty) << "\n";
    }
    return out.str();
}

_cold std::string xstyle::Reporter::fixes_(const bool tty, const std::vector<std::pair<std::string, xstyle::AppliedFix>>& fixes) const
{
    std::ostringstream out;

    for (const auto &[file, fix]: fixes) {
        out << this->paint_(file + ":" + std::to_string(fix.line), utils::iomanip::Color::Default, tty, true) << " " << this->paint_(fix.code, utils::iomanip::Color::Cyan, tty) << "\n";
        if (!this->_options.dryRun) continue;
        std::vector<std::string> before = fix.before;
        std::vector<std::string> after = fix.after;
        while (!before.empty() && !after.empty() && before.front() == after.front()) {
            before.erase(before.begin());
            after.erase(after.begin());
        }
        while (!before.empty() && !after.empty() && before.back() == after.back()) {
            before.pop_back();
            after.pop_back();
        }
        for (std::size_t i = 0; i < before.size() && i < 8; ++i)
            out << this->paint_("    - " + before[i], utils::iomanip::Color::Red, tty) << "\n";
        for (std::size_t i = 0; i < after.size() && i < 8; ++i)
            out << this->paint_("    + " + after[i], utils::iomanip::Color::Green, tty) << "\n";
        if (before.size() > 8 || after.size() > 8) out << "    ...\n";
    }
    return out.str();
}

_cold std::string xstyle::Reporter::ignored_(const bool tty) const
{
    std::ostringstream out;

    for (const xstyle::Issue& issue: this->_ignored)
        out << this->location_(issue, tty) << " " << this->paint_(issue.code, utils::iomanip::Color::Cyan, tty) << " " << this->paint_("[ignored by " + issue.ignoredBy + "]", utils::iomanip::Color::BrightBlack, tty)
            << " " << issue.message << "\n";
    return out.str();
}

_cold std::string xstyle::Reporter::summary_(const bool tty) const
{
    std::ostringstream out;
    using Counts = std::array<std::size_t, 5>; // <issues, auto, force, danger, ask>
    std::map<xstyle::Severity, Counts> severities;
    std::map<std::string, Counts> codes;
    Counts total = {};

    for (const xstyle::Issue& issue: this->_issues) {
        const std::size_t mode = static_cast<std::size_t>(issue.mode); // 0: manual
        for (Counts* counts: {&severities[issue.severity], &codes[issue.code], &total}) {
            ++(*counts)[0];
            if (mode != 0) ++(*counts)[mode];
        }
    }
    const std::function<std::string(const Counts&)> columns = [](const Counts& c) {
        std::string text = xstyle::pad(std::to_string(c[0]), 8, true);
        for (std::size_t i = 1; i < c.size(); ++i)
            text += xstyle::pad(c[i] ? std::to_string(c[i]) : "-", 7, true);
        return text;
    };
    const std::string titles = xstyle::pad("Issues", 8, true) + xstyle::pad("Auto", 7, true) + xstyle::pad("Force", 7, true) + xstyle::pad("Danger", 7, true) + xstyle::pad("Ask", 7, true);

    // Files & context
    std::vector<std::string> counted;
    for (const auto &[language, count]: this->_languages)
        counted.push_back(std::string(xstyle::language_name(language)) + " " + std::to_string(count));
    const std::string languages = xstyle::join(counted, ", ");
    out << this->paint_("──────────────────────────── xstyle ────────────────────────────", utils::iomanip::Color::BrightBlack, tty) << "\n";
    out << this->paint_("Files     ", utils::iomanip::Color::Default, tty, true) << this->_files << " checked" << (languages.empty() ? "" : " (" + languages + ")")
        << (this->topLanguage().empty() ? "" : " - top language: " + this->topLanguage()) << "\n";
    out << this->paint_("libutils  ", utils::iomanip::Color::Default, tty, true);
    if (!this->_project.libutilsInstalled) out << "not installed";
    else if (this->_project.isLibutils) out << this->_project.libutilsVersion << " installed, the project is libutils itself";
    else out << this->_project.libutilsVersion << " installed, " << (this->_project.libutilsUsed ? "used" : "not used") << " by the project";
    out << " - libutils rules " << (this->_libutils ? "on" : "off") << "\n";
    if (this->_options.addIgnore) {
        std::set<std::string> files;
        for (const auto &[file, comment]: this->_added)
            files.insert(file);
        out << this->paint_("Added     ", utils::iomanip::Color::Default, tty, true) << this->_added.size() << " ignore comment(s) in " << files.size() << " file(s)"
            << (this->_options.dryRun ? " (dry run: nothing written)" : "") << "\n";
    }
    if (!this->_ignored.empty())
        out << this->paint_("Ignored   ", utils::iomanip::Color::Default, tty, true) << this->ignoredCount_() << " issue(s) silenced"
            << (this->_options.showIgnored ? "" : " (--show-ignored lists them, --no-inline-ignore shows them)") << "\n";
    if (this->_options.fix) {
        std::map<std::string, std::size_t> files;
        for (const auto &[file, fix]: this->_fixes)
            ++files[file];
        out << this->paint_("Fixed     ", utils::iomanip::Color::Default, tty, true) << this->_fixes.size() << " issue(s) in " << files.size() << " file(s)"
            << (this->_options.dryRun ? " (dry run: nothing written, the counters below are the issues left after the fixes)" : "") << "\n";
    }
    out << "\n";

    // Counters by severity
    out << this->paint_(xstyle::pad("Severity", 14) + titles, utils::iomanip::Color::Default, tty, true) << "\n";
    for (const xstyle::Severity severity: xstyle::SEVERITIES) {
        const std::string name = std::string(xstyle::severity_name(severity));
        out << this->severity_(severity, tty) << std::string(14 - name.size(), ' ') << columns(severities[severity]) << "\n";
    }
    out << this->paint_(xstyle::pad("total", 14) + columns(total), utils::iomanip::Color::Default, tty, true) << "\n";
    for (const xstyle::Issue& issue: this->_mandatory)
        out << this->paint_(xstyle::pad(std::string(xstyle::severity_name(issue.severity)), 14), utils::iomanip::Color::BrightCyan, tty) << xstyle::pad(std::to_string(1), 8, true)
            << "  " << this->paint_(issue.code, utils::iomanip::Color::Cyan, tty) << " (not counted in the total, the exit status nor the hook)\n";

    // Counters by code
    if (!codes.empty()) {
        out << "\n" << this->paint_(xstyle::pad("Code", 24) + xstyle::pad("Severity", 14) + titles, utils::iomanip::Color::Default, tty, true) << "\n";
        std::vector<std::pair<std::string, Counts>> sorted(codes.begin(), codes.end());
        std::stable_sort(sorted.begin(), sorted.end(), [](const std::pair<std::string, Counts>& a, const std::pair<std::string, Counts>& b) {
            const xstyle::Rule* ra = xstyle::find_rule(a.first);
            const xstyle::Rule* rb = xstyle::find_rule(b.first);
            return ra->severity != rb->severity ? ra->severity > rb->severity : a.second[0] > b.second[0];
        });
        for (const auto &[code, counts]: sorted) {
            const xstyle::Severity severity = xstyle::find_rule(code)->severity;
            const std::string name = std::string(xstyle::severity_name(severity));
            out << this->paint_(xstyle::pad(code, 24), utils::iomanip::Color::Cyan, tty) << this->severity_(severity, tty) << std::string(14 - name.size(), ' ')
                << columns(counts) << "\n";
        }
    }
    if (total[1] + total[2] + total[3] + total[4] > 0) out << "\n";
    if (total[1] > 0 && !this->_options.fix)
        out << this->paint_("Auto   xstyle --fix [CODE,...] [paths] (-n to preview)", utils::iomanip::Color::Green, tty) << "\n";
    if (total[2] > 0 && !(this->_options.fix && this->_options.force))
        out << this->paint_("Force  xstyle --fix --force: also the fixes that can change the behavior (check them with -n)", utils::iomanip::Color::Yellow, tty) << "\n";
    if (total[3] > 0 && !(this->_options.fix && this->_options.dangerous))
        out << this->paint_("Danger xstyle --fix --dangerous-force: also the guessed fixes, possibly wrong (check them with -n)", utils::iomanip::Color::BrightMagenta, tty) << "\n";
    if (total[4] > 0)
        out << this->paint_("Ask    xstyle --fix asks the choice per file (or --header none|default|<text>)", utils::iomanip::Color::Cyan, tty) << "\n";
    if (this->_issues.empty()) out << "\n" << this->paint_("Clean: no issue found", utils::iomanip::Color::Green, tty, true) << "\n";
    return out.str();
}
