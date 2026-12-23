/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Information.cpp

File Description:
##  Help, list and explanation of the rules
\**************************************************************/

#define _Exception
#define _Attribute
#define _Arguments
#define _IOManip
#include <utils/utils.hpp>
#include "xstyle/engine/Rules.hpp"
#include "xstyle/cli/Core.hpp"
#include "xstyle/Tools.hpp"
#include <algorithm>
#include <iostream>
#include <unistd.h>
#include <iomanip>
#include <cstdlib>

/* information */
_cold void xstyle::Core::help_(const utils::arguments::ArgParser& parser) const
{
    const bool tty = ::isatty(::fileno(stdout)) && !std::getenv("NO_COLOR");
    const std::string bold = tty ? utils::iomanip::strong() : "";
    const std::string green = tty ? utils::iomanip::color(utils::iomanip::Color::Green) : "";
    const std::string grey = tty ? utils::iomanip::color(utils::iomanip::Color::BrightBlack) : "";
    const std::string reset = tty ? utils::iomanip::reset() : "";

    std::cout << bold << "xstyle " << XSTYLE_VERSION << reset << " - " << parser.getDescription() << "\n\n";
    std::cout << bold << "USAGE" << reset << "\n    xstyle [paths...] [flags]\n";
    for (const xstyle::OptionSection& section: xstyle::Core::table_()) {
        std::cout << "\n" << bold << section.title << reset << "\n";
        for (const xstyle::Option& option: section.options) {
            std::string usage = option.shortName.empty() ? "    " : "-" + option.shortName + ", ";
            usage += "--" + option.longName;
            if (!option.value.empty()) usage += option.optional ? " [" + option.value + "]" : " <" + option.value + ">";
            std::cout << "    " << green << usage << reset << std::string(usage.size() < 28 ? 28 - usage.size() : 1, ' ') << option.description
                << (option.env.empty() ? "" : grey + " (env " + option.env + ")" + reset) << "\n";
        }
    }
    std::cout << "\n" << bold << "EXAMPLES" << reset << "\n"
        << "    xstyle                                 check the current directory (recursive)\n"
        << "    xstyle -r src include -S               only the counters by severity / code\n"
        << "    xstyle --fix                           fix everything that can be fixed\n"
        << "    xstyle --fix CPP-NULL,G-TRAILING src   fix only these codes, in src\n"
        << "    xstyle -f -n -c CPP -r src/core        preview the C++ fixes of one directory\n"
        << "    xstyle -s major -o report.md           major issues and above, Markdown report (terminal silent)\n"
        << "    xstyle -x CPP-THIS                     explain a rule (-L: every rule)\n";
    std::cout << "\n" << bold << "SUPPRESSION" << reset << " (in a comment)\n"
        << "    xstyle: ignore [CODE,...]              this line\n"
        << "    xstyle: ignore-next [N] [CODE,...]     the next line (the next N lines)\n"
        << "    xstyle: off [CODE,...]                 up to the next xstyle: on [CODE,...] (or the end of the file)\n"
        << "    xstyle: ignore-file [CODE,...]         the whole file\n"
        << "    xstyle: skip-file                      the file is not checked nor counted\n";
    std::cout << "\n" << bold << "SEVERITY" << reset << "  unforgivable > major > minor > negligible (mandatory: R34, displayed and never counted)\n";
    std::cout << bold << "EXIT" << reset << "      0 clean, 1 issues left (>= --fail-on, a mandatory rule never counts), 255 error\n";
}

_cold void xstyle::Core::listRules_(void) const
{
    // Columns as wide as their longest value + 2 (a long language list never touches its description)
    std::size_t code = 4;
    std::size_t languages = 9;
    for (const xstyle::Rule& rule: xstyle::rules()) {
        code = std::max(code, rule.code.size());
        languages = std::max(languages, rule.languages.size());
    }
    const int codeWidth = static_cast<int>(code + 2);
    const int languagesWidth = static_cast<int>(languages + 2);

    std::cout << std::left << std::setw(codeWidth) << "Code" << std::setw(14) << "Severity" << std::setw(7) << "Fix" << std::setw(languagesWidth) << "Languages" << "Description" << "\n";
    for (const xstyle::Rule& rule: xstyle::rules())
        std::cout << std::left << std::setw(codeWidth) << rule.code << std::setw(14) << xstyle::severity_name(rule.severity) << std::setw(7) << xstyle::fix_mode_name(rule.fix)
            << std::setw(languagesWidth) << rule.languages << rule.description << "\n";
}

_cold void xstyle::Core::explain_(void) const
{
    bool found = false;
    const std::vector<std::string> patterns = xstyle::split(this->_explain, ',');
    for (const xstyle::Rule& rule: xstyle::rules()) {
        if (!xstyle::matches_any(rule.code, patterns)) continue;
        found = true;
        std::cout << rule.code << " (" << xstyle::severity_name(rule.severity) << (rule.fix == xstyle::FixMode::Auto ? ", fixed by --fix" : rule.fix == xstyle::FixMode::Force ? ", fixed by --fix --force (can change the behavior)"
            : rule.fix == xstyle::FixMode::Ask ? ", fixed by --fix after a question (or --header)" : ", not fixable") << ", languages: " << rule.languages << ")\n"
            << "    " << rule.description << "\n";
        if (const xstyle::RuleDoc* doc = xstyle::find_doc(rule.code)) std::cout << "    " << doc->details << "\n    " << doc->link << "\n";
    }
    if (!found) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "Unknown rule: " + this->_explain + " (see --list-rules)");
}
