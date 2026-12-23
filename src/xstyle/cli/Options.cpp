/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Options.cpp

File Description:
##  Options of xstyle: their table, the command line and .xconfig applied to the Core
\**************************************************************/

#define _Exception
#define _Attribute
#define _Arguments
#include <utils/utils.hpp>
#include "xstyle/source/SourceFile.hpp"
#include "xstyle/project/Config.hpp"
#include "xstyle/project/Ignore.hpp"
#include "xstyle/engine/Rules.hpp"
#include "xstyle/cli/Core.hpp"
#include "xstyle/Tools.hpp"
#include <unordered_map>
#include <algorithm>
#include <fstream>
#include <map>

/* tools */
_cold static std::optional<std::string> codes_hook_(const std::string& value)
{
    for (const std::string& part: xstyle::split(value, ','))
        if (!xstyle::is_code_pattern(part)) return "'" + part + "' is not a rule code (CPP-NULL), a prefix (CPP, CPP-NAMESPACE) or a pattern (LU-*)";
    if (xstyle::split(value, ',').empty()) return "no code given";
    return std::nullopt;
}

_cold static std::optional<std::string> ignore_path_hook_(const std::string& value)
{
    // GLOB[:CODES];GLOB[:CODES]...
    for (const std::string& entry: xstyle::split(value, ';')) {
        const std::size_t colon = entry.rfind(':');
        if (colon == std::string::npos) continue;
        if (const std::optional<std::string> error = codes_hook_(entry.substr(colon + 1))) return "'" + entry + "': " + *error;
    }
    if (xstyle::split(value, ';').empty()) return "no path given";
    return std::nullopt;
}

_cold static xstyle::Check choices_(const std::vector<std::string>& choices)
{
    return [choices](const std::string& value) -> std::optional<std::string> {
        if (std::find(choices.begin(), choices.end(), xstyle::lower(value)) != choices.end()) return std::nullopt;
        return "'" + value + "' is not one of: " + xstyle::join(choices, " | ");
    };
}

_cold static std::optional<std::string> severity_hook_(const std::string& value)
{
    if (xstyle::parse_severity(value)) return std::nullopt;
    return "'" + value + "' is not a severity: unforgivable | major | minor | negligible";
}

_cold static std::optional<std::string> languages_hook_(const std::string& value)
{
    for (const std::string& part: xstyle::split(value, ','))
        if (!xstyle::parse_language(part)) return "'" + part + "' is not a language: cpp, c, asm, py, sh, rs, lua, js, cmake, make, yaml, json, md";
    return std::nullopt;
}

_cold static std::optional<std::string> modes_hook_(const std::string& value)
{
    for (const std::string& part: xstyle::split(value, ','))
        if (!xstyle::parse_fix_mode(part)) return "'" + part + "' is not a fix level: auto | force | dangerous | ask | manual";
    return std::nullopt;
}

_cold static void append_(std::vector<std::string>& to, const std::vector<std::string>& values)
{
    to.insert(to.end(), values.begin(), values.end());
}

/* table */
_cold const std::vector<xstyle::OptionSection>& xstyle::Core::table_(void)
{
    // One row per option (in the order of the help): parser, help, completion, .xconfig and effect come from it
    static const std::vector<xstyle::OptionSection> table = {
        {"SELECTION", {
            {.id = "recursive", .shortName = "r", .longName = "recursive",
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.recursive = true;},
                    .description = "Scan the directories recursively (always done when no path is given)"},
            {.id = "diff", .shortName = "d", .longName = "diff",
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.changedOnly = true;},
                    .description = "Only the lines changed since HEAD (staged + not staged changes, new files included)"},
            {.id = "diffref", .longName = "diff-ref", .value = "ref",
                    .apply = [](xstyle::Core& core, const std::string& value) {
                        core._options.changedOnly = true;
                        core._options.diffRef = value;
                    },
                    .description = "Only the lines changed since this ref (branch, tag, commit: --diff-ref main)"},
            {.id = "staged", .longName = "staged",
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.changedOnly = core._options.staged = true;},
                    .description = "Only the staged lines (git diff --cached): the pre-commit hook mode"},
            {.id = "code", .shortName = "c", .longName = "code", .env = "XSTYLE_CODES", .value = "codes", .check = codes_hook_, .complete = "codes", .config = true,
                    .apply = [](xstyle::Core& core, const std::string& value) {core._options.codes = xstyle::split(value, ',');},
                    .description = "Only these rules: codes, prefixes or patterns, comma separated (CPP-NULL,LU,G-*)"},
            {.id = "ignore", .shortName = "i", .longName = "ignore", .env = "XSTYLE_IGNORE", .value = "codes", .check = codes_hook_, .complete = "codes", .config = true,
                    .apply = [](xstyle::Core& core, const std::string& value) {append_(core._options.ignored, xstyle::split(value, ','));},
                    .description = "Never these rules (same format as --code)"},
            {.id = "severity", .shortName = "s", .longName = "severity", .env = "XSTYLE_SEVERITY", .value = "level", .check = severity_hook_, .complete = "level", .config = true,
                    .apply = [](xstyle::Core& core, const std::string& value) {core._options.minSeverity = *xstyle::parse_severity(value);},
                    .description = "Minimal severity reported: unforgivable | major | minor | negligible (default)"},
            {.id = "mode", .shortName = "m", .longName = "mode", .env = "XSTYLE_MODES", .value = "levels", .check = modes_hook_, .complete = "modes", .config = true,
                    .apply = [](xstyle::Core& core, const std::string& value) {
                        for (const std::string& part: xstyle::split(value, ','))
                            core._options.modes.push_back(*xstyle::parse_fix_mode(part));
                    },
                    .description = "Only the issues of these fix levels, comma separated: auto, force, dangerous, ask, manual (--fix included)"},
            {.id = "fail", .shortName = "F", .longName = "fail-on", .value = "level", .check = severity_hook_, .complete = "level", .config = true,
                    .apply = [](xstyle::Core& core, const std::string& value) {core._options.failOn = *xstyle::parse_severity(value);},
                    .description = "Exit 1 only if an issue of this severity or above is left (default: negligible)"},
            {.id = "exclude", .shortName = "e", .longName = "exclude", .env = "XSTYLE_EXCLUDE", .value = "patterns", .complete = "path",
                    .apply = [](xstyle::Core& core, const std::string& value) {append_(core._options.excludes, xstyle::split(value, ','));},
                    .description = "Skip the paths matching these patterns, comma separated (folder name, path prefix or glob: build,third_party,*.gen.hpp)"},
            {.id = "lang", .shortName = "l", .longName = "lang", .value = "languages", .check = languages_hook_, .complete = "lang", .config = true,
                    .apply = [](xstyle::Core& core, const std::string& value) {
                        for (const std::string& part: xstyle::split(value, ','))
                            core._options.languages.push_back(*xstyle::parse_language(part));
                    },
                    .description = "Only these languages, comma separated (cpp,c,asm,py,sh,rs,lua,js,cmake,make,yaml,json,md)"},
            {.id = "top", .shortName = "t", .longName = "top", .config = true,
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.topOnly = true;},
                    .description = "Only the most used language of the files found"},
            {.id = "libutils", .shortName = "u", .longName = "libutils", .env = "XSTYLE_LIBUTILS", .value = "mode", .check = choices_({"auto", "on", "off"}), .complete = "auto on off", .config = true,
                    .apply = [](xstyle::Core& core, const std::string& value) {core._options.libutils = xstyle::lower(value);},
                    .description = "libutils rules: auto (installed and used by the project, default) | on | off"},
            {.id = "r34", .longName = "r34", .config = true,
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.r34 = true;},
                    .description = "I have read the Terms and Conditions of Rule 34, I understand them, I accept them without reading them again, I waive my right to be reminded and I promise not to ask what it means (hides R34, env XSTYLE_R34=1)"},
        }},
        {"IGNORE", {
            {.id = "ignorepath", .longName = "ignore-path", .env = "XSTYLE_IGNORE_PATH", .value = "rules", .check = ignore_path_hook_,
                    .apply = [](xstyle::Core& core, const std::string& value) {append_(core._options.ignorePaths, xstyle::split(value, ';'));},
                    .description = "Ignore rules on some paths only, ; separated: GLOB[:CODES] (tests/**:CPP-AUTO,G-TODO;examples/*; no codes: every rule)"},
            {.id = "excludefrom", .longName = "exclude-from", .value = "file", .complete = "file",
                    .apply = [](xstyle::Core& core, const std::string& value) {core.excludeFrom_(value);},
                    .description = "Skip the paths matching the patterns of this file (one per line, # comments; same format as --exclude)"},
            {.id = "gitignore", .longName = "no-gitignore", .config = true,
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.gitignore = false;},
                    .description = "Also check the files ignored by git (skipped by default, unless given as argument)"},
            {.id = "inlineignore", .longName = "no-inline-ignore", .config = true,
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.inlineIgnores = false;},
                    .description = "Audit: no suppression comment (xstyle: ignore, off, skip-file...), no .xignore file nor [[path]] of .xconfig"},
            {.id = "addignore", .longName = "add-ignore",
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.addIgnore = true;},
                    .description = "Write a xstyle: ignore CODE comment on the line of every issue left (after -c / -s / -m; -n to preview), to adopt xstyle on old code"},
            {.id = "showignored", .longName = "show-ignored",
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.showIgnored = true;},
                    .description = "Also list the issues ignored (comment, path, rule), not only their count"},
        }},
        {"FIX", {
            {.id = "fix", .shortName = "f", .longName = "fix", .value = "codes", .optional = true, .check = codes_hook_, .complete = "fix",
                    .apply = [](xstyle::Core& core, const std::string& value) {
                        core._options.fix = true;
                        if (!value.empty()) core._options.fixCodes = xstyle::split(value, ',');
                    },
                    .description = "Fix what can be fixed automatically (only the given codes / prefixes when given)"},
            {.id = "dry", .shortName = "n", .longName = "dry-run",
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.dryRun = true;},
                    .description = "With --fix: show the changes without writing the files"},
            {.id = "force", .longName = "force",
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.force = true;},
                    .description = "With --fix: also the [force-fix] fixes, that can change the behavior (set -euo pipefail, encoding...)"},
            {.id = "dangerous", .longName = "dangerous-force",
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.dangerous = core._options.force = true;},
                    .description = "With --fix: also the [danger-fix] fixes, guessed and possibly wrong (types guessed from the usage, pointer casts...), implies --force"},
            {.id = "header", .longName = "header", .env = "XSTYLE_HEADER", .value = "banner", .complete = "none default", .config = true,
                    .apply = [](xstyle::Core& core, const std::string& value) {core._options.header = value;},
                    .description = "With --fix: banner of the missing file headers: none | default (XARTANIA) | <text> (asked per file when not given)"},
            {.id = "headerdesc", .longName = "header-desc", .value = "text", .config = true,
                    .apply = [](xstyle::Core& core, const std::string& value) {core._options.headerDescription = value;},
                    .description = "With --header: description of the new file headers (default: the default description)"},
            {.id = "commit", .longName = "commit",
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.commit = true;},
                    .description = "With --fix: commit the fixed files (a file that already had changes is left out)"},
            {.id = "commitall", .longName = "commit-all",
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.commitAll = true;},
                    .description = "With --fix: commit every tracked change with the fixes"},
            {.id = "message", .longName = "message", .value = "text",
                    .apply = [](xstyle::Core& core, const std::string& value) {core._options.commitMessage = value;},
                    .description = "Message of --commit / --commit-all (default: chore(style): apply the xstyle fixes (...))"},
        }},
        {"OUTPUT", {
            {.id = "rtk", .longName = "rtk",
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.rtk = true;},
                    .description = "Compact output for an AI (token saving): one line per issue, no color / source / table (env XSTYLE_RTK=1)"},
            {.id = "report", .shortName = "o", .longName = "report", .env = "XSTYLE_REPORT", .value = "file", .complete = "file",
                    .apply = [](xstyle::Core& core, const std::string& value) {core._options.report = std::filesystem::path(value);},
                    .description = "Write the report in this file instead of the terminal (.txt, .md or .json)"},
            {.id = "format", .longName = "format", .value = "format", .check = choices_({"text", "md", "markdown", "json"}), .complete = "text md json",
                    .apply = [](xstyle::Core& core, const std::string& value) {
                        const std::string format = xstyle::lower(value);
                        core._options.format = format == "json" ? xstyle::Format::Json : format == "text" ? xstyle::Format::Text : xstyle::Format::Markdown;
                    },
                    .description = "Format of the report file: text | md | json (default: from the extension)"},
            {.id = "summary", .shortName = "S", .longName = "summary",
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.summaryOnly = true;},
                    .description = "Only the summary (counters by severity and code) in the terminal"},
            {.id = "color", .longName = "no-color",
                    .apply = [](xstyle::Core& core, const std::string&) {core._options.color = false;},
                    .description = "No colors nor hyperlinks (also with NO_COLOR or when not in a terminal)"},
            {.id = "link", .longName = "link", .env = "XSTYLE_LINK", .value = "mode", .check = choices_({"file", "vscode", "none"}), .complete = "file vscode none", .config = true,
                    .apply = [](xstyle::Core& core, const std::string& value) {
                        const std::string link = xstyle::lower(value);
                        core._options.link = link == "vscode" ? xstyle::LinkMode::Vscode : link == "none" ? xstyle::LinkMode::None : xstyle::LinkMode::File;
                    },
                    .description = "Hyperlinks of the locations: file (file://, default) | vscode (vscode://file/...:line:column) | none"},
        }},
        {"INFORMATION", {
            {.id = "list", .shortName = "L", .longName = "list-rules",
                    .apply = [](xstyle::Core& core, const std::string&) {core._listRules = true;},
                    .description = "List every rule (code, severity, fixable, languages)"},
            {.id = "explain", .shortName = "x", .longName = "explain", .value = "code", .check = codes_hook_, .complete = "codes",
                    .apply = [](xstyle::Core& core, const std::string& value) {core._explain = value;},
                    .description = "Explain the given rule(s)"},
            {.id = "version", .shortName = "v", .longName = "version",
                    .apply = [](xstyle::Core& core, const std::string&) {core._version = true;},
                    .description = "Version of xstyle"},
            {.id = "libcheck", .longName = "libutils-check",
                    .apply = [](xstyle::Core& core, const std::string&) {core._libutilsCheck = true;},
                    .description = "Is the libutils skill reference up to date (installed version, libutils repository)? exit 0 yes, 1 no"},
            {.id = "completion", .longName = "completion", .value = "shell", .check = choices_({"bash", "zsh", "fish"}), .complete = "bash zsh fish",
                    .apply = [](xstyle::Core& core, const std::string& value) {core._completion = xstyle::lower(value);},
                    .description = "Print the completion script of the shell (bash | zsh | fish), installed with the packages of xstyle"},
        }},
    };
    return table;
}

/* setup */
_cold void xstyle::Core::setup_(void)
{
    const xstyle::Check any = utils::arguments::defaultTrueParsingHook;

    for (const xstyle::OptionSection& section: xstyle::Core::table_()) {
        for (const xstyle::Option& option: section.options) {
            std::vector<std::tuple<std::string, bool, xstyle::Check>> values;
            if (!option.value.empty()) values.push_back({option.value, !option.optional, option.check ? option.check : any});
            this->_parser.setFlag(option.id, {option.shortName, "", option.longName, option.env}, values, option.description);
        }
    }
    this->_parser.setDefaultUsage();
    this->_parser.setHelpHook([this](const utils::arguments::ArgParser& parser) {this->help_(parser);});
}

_cold std::vector<std::string> xstyle::Core::extractPaths_(const int argc, char* argv[])
{
    // ArgParser options are positional (one each): the paths are taken out before the parsing
    std::unordered_map<std::string, bool> values; // name of a flag taking a value -> the value is optional
    for (const xstyle::OptionSection& section: xstyle::Core::table_())
        for (const xstyle::Option& option: section.options) {
            if (option.value.empty()) continue;
            values[option.longName] = option.optional;
            if (!option.shortName.empty()) values[option.shortName] = option.optional;
        }
    std::vector<std::string> arguments = {argc > 0 ? argv[0] : "xstyle"};

    for (int i = 1; i < argc; ++i) {
        const std::string token = argv[i];
        if (token.size() < 2 || token[0] != '-') {
            this->_options.paths.push_back(token);
            continue;
        }
        arguments.push_back(token);
        if (token.find('=') != std::string::npos) continue;

        // --name / -name / -abc (the last short flag takes the value)
        std::string name = token.substr(token.starts_with("--") ? 2 : 1);
        if (!token.starts_with("--") && !values.contains(name)) name = name.substr(name.size() - 1);
        auto it = values.find(name);
        if (it == values.end() || i + 1 >= argc) continue;
        const std::string next = argv[i + 1];
        const bool optionalValue = it->second && !codes_hook_(next) && !std::filesystem::exists(next);
        if (!it->second || optionalValue) arguments.push_back(argv[++i]);
    }
    return arguments;
}

_cold void xstyle::Core::apply_(const std::string& id, const std::vector<std::string>& values)
{
    for (const xstyle::OptionSection& section: xstyle::Core::table_())
        for (const xstyle::Option& option: section.options)
            if (option.id == id) return option.apply(*this, values.empty() ? "" : values[0]);
}

_cold void xstyle::Core::excludeFrom_(const std::string& path)
{
    std::ifstream file(path);
    if (!file.is_open()) throw utils::exception::ErrorException(utils::exception::InternalCode::Read, "Can't read the exclude file " + path);
    for (std::string line; std::getline(file, line);)
        if (!xstyle::trim(line).empty() && !xstyle::trim(line).starts_with("#")) this->_options.excludes.push_back(xstyle::trim(line));
}

/* config */
_cold std::vector<xstyle::PathRule> xstyle::Core::config_(const xstyle::Config& config)
{
    // Keys of .xconfig: the option they give a default to (the command line and the environment win, the lists are added);
    // exclude / ignore-path: gitignore-like patterns relative to the directory of the .xconfig (returned)
    std::map<std::string, const xstyle::Option*> keys = {{"exclude", nullptr}, {"ignore-path", nullptr}};
    for (const xstyle::OptionSection& section: xstyle::Core::table_())
        for (const xstyle::Option& option: section.options)
            if (option.config) keys[option.longName.substr(option.longName.starts_with("no-") ? 3 : 0)] = &option;
    std::vector<xstyle::PathRule> rules;

    for (const xstyle::ConfigOption& entry: config.options) {
        const std::string at = entry.source + ": ";
        auto it = keys.find(entry.key);
        if (it == keys.end()) {
            std::vector<std::string> names;
            for (const auto &[key, option]: keys)
                names.push_back(key);
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, at + "unknown key '" + entry.key + "' (" + xstyle::join(names, ", ") + ", [[path]])");
        }
        const xstyle::Option* option = it->second;
        if (!option) {
            for (const std::string& value: entry.values) {
                std::optional<xstyle::PathRule> rule = xstyle::Ignore::parse(value, config.file.parent_path(), entry.source);
                if (!rule) continue;
                if (entry.key == "exclude" && !rule->codes.empty())
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, at + "exclude takes paths only (rules by path: ignore-path)");
                if (entry.key == "ignore-path" && rule->codes.empty()) rule->codes = {"*"};
                rules.push_back(*rule);
            }
            continue;
        }
        if (this->_given.contains(option->id) && option->id != "ignore") continue;
        if (option->value.empty()) {
            // A switch: true / false (gitignore and inline-ignore are on by default, their flag turns them off)
            if (entry.values.size() != 1 || (entry.values[0] != "true" && entry.values[0] != "false"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, at + entry.key + " takes true or false");
            if ((entry.values[0] == "true") != option->longName.starts_with("no-")) option->apply(*this, "");
            continue;
        }
        const std::string value = xstyle::join(entry.values, ",");
        if (option->check)
            if (const std::optional<std::string> error = option->check(value))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, at + entry.key + ": " + *error);
        option->apply(*this, value);
    }
    return rules;
}
