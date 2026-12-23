/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Directives.cpp

File Description:
##  Suppression comments of the files (ignore, skip-file...): parsed, applied, and the ones that silence nothing
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/engine/Checker.hpp"
#include "xstyle/check/Checks.hpp"
#include "xstyle/engine/Rules.hpp"
#include "xstyle/Tools.hpp"
#include <unordered_map>
#include <algorithm>
#include <optional>
#include <cctype>
#include <regex>

/* tools */
_hot static std::optional<xstyle::Fix> remove_directive_(const xstyle::SourceFile& file, const std::size_t line)
{
    // Only a comment that is the directive alone, up to the end of the line: the whole line, or the comment after the code
    static const std::regex alone(R"(^(//+|#+|;+|--|/\*+|<!--)\s*xstyle:.*?(\*/|-->)?\s*$)");
    const std::string& text = file.getLines()[line];
    const std::string& comment = file.getLanguage() == xstyle::Language::Markdown || file.getLanguage() == xstyle::Language::Json ? text : file.getComments()[line];
    const std::size_t start = comment.find_first_not_of(" \t");
    if (start == std::string::npos) return std::nullopt;
    std::smatch match;
    const std::string rest = text.substr(start);
    if (!std::regex_match(rest, match, alone)) return std::nullopt;
    const bool block = match[1].str().starts_with("/*") || match[1].str() == "<!--";
    if (block != match[2].matched) return std::nullopt;
    const std::string code = text.substr(0, start);
    if (xstyle::is_blank(code)) return xstyle::Fix{xstyle::FixKind::Replace, line, 1, {}};
    return xstyle::Fix{xstyle::FixKind::Replace, line, 1, {code.substr(0, code.find_last_not_of(" \t") + 1)}};
}

/* directives */
_hot std::vector<xstyle::Directive> xstyle::Checker::directives(const xstyle::SourceFile& file)
{
    // xstyle: <kind> [N] [CODE, ...] [reason] in a comment (Markdown: in a <!-- --> comment, JSON: anywhere)
    static const std::regex directive(R"(xstyle:\s*(ignore-file|ignore-next|ignore|skip-file|off|on)(?![\w-])([A-Z0-9*,\s-]*))");
    static const std::regex spaces(R"(\s+)");
    static const std::unordered_map<std::string, xstyle::DirectiveKind> kinds = {
        {"ignore", xstyle::DirectiveKind::Ignore}, {"ignore-next", xstyle::DirectiveKind::IgnoreNext}, {"ignore-file", xstyle::DirectiveKind::IgnoreFile},
        {"skip-file", xstyle::DirectiveKind::SkipFile}, {"off", xstyle::DirectiveKind::Off}, {"on", xstyle::DirectiveKind::On},
    };
    const xstyle::Language language = file.getLanguage();
    const bool masked = language != xstyle::Language::Json && language != xstyle::Language::Markdown && language != xstyle::Language::Other;
    const std::vector<std::string>& text = masked ? file.getComments() : file.getLines();
    const std::size_t end = file.getLines().size();
    std::vector<xstyle::Directive> directives;

    for (std::size_t i = 0; i < text.size(); ++i) {
        const std::size_t at = text[i].find("xstyle:");
        if (at == std::string::npos) continue;
        if (language == xstyle::Language::Markdown && text[i].rfind("<!--", at) == std::string::npos) continue;
        std::smatch match;
        std::string tail = text[i].substr(at);
        tail = tail.substr(0, std::min(tail.find("*/"), tail.find("-->"))); // the end of a block comment is not a * pattern
        if (!std::regex_search(tail, match, directive) || match.position(0) != 0) continue;
        xstyle::Directive found{kinds.at(match[1].str()), i + 1, {}, i + 1, i + 1};
        std::size_t count = 1;
        for (const std::string& part: xstyle::split(std::regex_replace(match[2].str(), spaces, ","), ',')) {
            if (found.kind == xstyle::DirectiveKind::IgnoreNext && found.codes.empty() && part.size() <= 6
                && std::all_of(part.begin(), part.end(), [](const char c) {return std::isdigit(static_cast<unsigned char>(c));})) {
                count = std::max<std::size_t>(static_cast<std::size_t>(std::stoul(part)), 1);
                continue;
            }
            if (xstyle::is_code_pattern(part)) found.codes.push_back(part);
        }
        if (found.kind == xstyle::DirectiveKind::IgnoreNext) {
            found.first = i + 2;
            found.last = i + 1 + count;
        }
        if (found.kind == xstyle::DirectiveKind::IgnoreFile || found.kind == xstyle::DirectiveKind::SkipFile) found.first = found.last = 0;
        if (found.kind == xstyle::DirectiveKind::Off) found.last = end;
        if (found.kind == xstyle::DirectiveKind::On) // closes the open regions (of its codes): they end on this line
            for (xstyle::Directive& open: directives)
                if (open.kind == xstyle::DirectiveKind::Off && open.last == end && (found.codes.empty() || open.codes == found.codes)) open.last = i + 1;
        directives.push_back(found);
    }
    return directives;
}

_hot bool xstyle::Checker::skipped(const xstyle::SourceFile& file) const
{
    if (!this->_options.inlineIgnores) return false;
    const std::vector<xstyle::Directive> found = xstyle::Checker::directives(file);
    return std::any_of(found.begin(), found.end(), [](const xstyle::Directive& d) {return d.kind == xstyle::DirectiveKind::SkipFile;});
}

_hot bool xstyle::Checker::suppressed_(const std::vector<xstyle::Directive>& directives, const xstyle::Issue& issue) const
{
    // G-UNUSED-IGNORE only by a comment that names it (a comment silencing every rule would silence its own issue)
    const bool unused = issue.code == "G-UNUSED-IGNORE";
    for (const xstyle::Directive& directive: directives) {
        if (directive.kind == xstyle::DirectiveKind::On) continue;
        if (directive.first != 0 && (issue.line < directive.first || issue.line > directive.last)) continue;
        if ((directive.codes.empty() && !unused) || std::any_of(directive.codes.begin(), directive.codes.end(), [&](const std::string& p) {
            return unused ? p.starts_with("G-UNUSED") : xstyle::match_code(issue.code, p);
        })) return true;
    }
    return false;
}

_hot void xstyle::Checker::unused_(const xstyle::SourceFile& file, const std::vector<xstyle::Directive>& directives, xstyle::check::Issues& issues) const
{
    // A suppression comment that matches none of the issues found (before the selection: -c / -s / --diff never make it unused)
    const xstyle::Language language = file.getLanguage();
    const xstyle::check::Issues found = issues;
    for (const xstyle::Directive& directive: directives) {
        if (directive.kind == xstyle::DirectiveKind::On || directive.kind == xstyle::DirectiveKind::SkipFile) continue;
        // Never: the comments that silence this rule itself, R34 (not per file), the LU- rules when they are off
        const bool exempt = std::any_of(directive.codes.begin(), directive.codes.end(), [&](const std::string& p) {
            return p.starts_with("G-UNUSED") || p == "R34" || (!this->_libutils && p.starts_with("LU"));
        });
        if (exempt) continue;
        const bool used = std::any_of(found.begin(), found.end(), [&](const xstyle::Issue& issue) {
            const xstyle::Rule* rule = xstyle::find_rule(issue.code);
            if (!rule || !xstyle::rule_applies(*rule, language)) return false;
            if (directive.first != 0 && (issue.line < directive.first || issue.line > directive.last)) return false;
            return directive.codes.empty() || xstyle::matches_any(issue.code, directive.codes);
        });
        if (used) continue;
        const std::string what = directive.codes.empty() ? "every rule" : xstyle::join(directive.codes, ",");
        // The fix removes the comment (an off region: its closing on too, the lines between kept)
        const std::size_t line = directive.line - 1;
        std::optional<xstyle::Fix> fix = remove_directive_(file, line);
        const bool closed = directive.kind == xstyle::DirectiveKind::Off && directive.last != line + 1 && directive.last <= file.getLines().size()
            && std::any_of(directives.begin(), directives.end(), [&](const xstyle::Directive& d) {return d.kind == xstyle::DirectiveKind::On && d.line == directive.last;});
        if (fix && closed) {
            const std::optional<xstyle::Fix> end = remove_directive_(file, directive.last - 1);
            if (end) {
                std::vector<std::string> lines = fix->lines;
                lines.insert(lines.end(), file.getLines().begin() + static_cast<std::ptrdiff_t>(line + 1), file.getLines().begin() + static_cast<std::ptrdiff_t>(directive.last - 1));
                lines.insert(lines.end(), end->lines.begin(), end->lines.end());
                fix = xstyle::Fix{xstyle::FixKind::Replace, line, directive.last - line, lines};
            } else {
                fix = std::nullopt;
            }
        }
        const std::string& comments = file.getLanguage() == xstyle::Language::Markdown || file.getLanguage() == xstyle::Language::Json ? file.getLines()[line] : file.getComments()[line];
        const std::size_t column = comments.find_first_not_of(" \t");
        issues.add(file, line, column == std::string::npos ? 0 : column, "G-UNUSED-IGNORE", "Suppression comment of " + what + " that silences nothing",
            "remove it (the issue it silenced is gone)", fix);
    }
}
