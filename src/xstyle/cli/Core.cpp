/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Core.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#define _Arguments
#include <utils/utils.hpp>
#include "xstyle/source/SourceFile.hpp"
#include "xstyle/report/Reporter.hpp"
#include "xstyle/engine/Checker.hpp"
#include "xstyle/project/Project.hpp"
#include "xstyle/project/Config.hpp"
#include "xstyle/project/Ignore.hpp"
#include "xstyle/check/Checks.hpp"
#include "xstyle/cli/Core.hpp"
#include "xstyle/project/Git.hpp"
#include "xstyle/Tools.hpp"
#include <functional>
#include <algorithm>
#include <iostream>
#include <fstream>
#include <regex>
#include <map>

/* tools */
_cold static bool binary_file_(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    char buffer[8192];
    file.read(buffer, sizeof(buffer));
    return std::find(buffer, buffer + file.gcount(), '\0') != buffer + file.gcount();
}

_cold static bool libutils_included_(const xstyle::Files& files)
{
    static const std::regex include(R"(#\s*include\s*[<"](utils/)?utils\.hpp[>"])");
    for (const auto &[path, language]: files) {
        if (language != xstyle::Language::Cpp) continue;
        std::ifstream file(path);
        for (std::string line; std::getline(file, line);)
            if (std::regex_search(line, include)) return true;
    }
    return false;
}

_cold static void keep_top_language_(xstyle::Files& files)
{
    std::map<xstyle::Language, std::size_t> counts;
    for (const auto &[path, language]: files)
        if (language != xstyle::Language::Markdown && language != xstyle::Language::Json && language != xstyle::Language::Yaml) ++counts[language];
    xstyle::Language top = xstyle::Language::Other;
    std::size_t best = 0;
    for (const auto &[language, count]: counts)
        if (count > best) {top = language; best = count;}
    std::erase_if(files, [&](const std::pair<std::filesystem::path, xstyle::Language>& f) {return f.second != top;});
}

/* files */
_cold xstyle::Files xstyle::Core::collect_(const xstyle::ProjectInfo& project, const xstyle::Ignore& ignore) const
{
    xstyle::Files files;
    std::error_code error;
    const std::filesystem::path cwd = std::filesystem::current_path();

    const std::function<bool(const std::filesystem::path&)> excluded = [&](const std::filesystem::path& path) -> bool {
        const std::string relative = std::filesystem::proximate(path, cwd, error).generic_string();
        for (const std::string& pattern: this->_options.excludes) {
            if (pattern.find_first_of("*?") != std::string::npos) {
                if (xstyle::glob_match(pattern, relative) || xstyle::glob_match(pattern, path.filename().string())) return true;
                continue;
            }
            if (relative.starts_with(pattern)) return true;
            for (const std::filesystem::path& part: std::filesystem::path(relative))
                if (part.string() == pattern) return true;
        }
        return false;
    };
    const std::function<void(const std::filesystem::path&, const bool)> add = [&](const std::filesystem::path& path, const bool explicitFile) {
        xstyle::Language language = xstyle::language_of(path);
        if ((language == xstyle::Language::Other && !explicitFile) || excluded(path) || ignore.excluded(path, false)) return;
        if (!explicitFile && ignore.gitIgnored(path)) return; // ignored by git (checked when given as argument)
        if (!explicitFile && path.filename().string().starts_with("generated_")) return; // generated code
        if (std::filesystem::file_size(path, error) > MAX_FILE_SIZE || binary_file_(path)) return;
        if (xstyle::lower(path.extension().string()) == ".h" && xstyle::header_language(path) == xstyle::Language::C) language = xstyle::Language::C; // also in a C++ project
        if (!this->_options.languages.empty() && std::find(this->_options.languages.begin(), this->_options.languages.end(), language) == this->_options.languages.end()) return;
        files.push_back({std::filesystem::absolute(path), language});
    };

    // --diff / --staged without path: the changed files themselves
    if (this->_options.changedOnly && this->_options.paths.empty()) {
        for (const auto &[path, ranges]: this->_options.changedLines)
            if (std::filesystem::is_regular_file(path, error) && !ranges.empty()) add(path, false);
        std::sort(files.begin(), files.end());
        return files;
    }
    std::vector<std::filesystem::path> paths = this->_options.paths;
    const bool recursive = this->_options.recursive || paths.empty();
    if (paths.empty()) paths.push_back(".");
    for (const std::filesystem::path& path: paths) {
        if (!std::filesystem::exists(path, error)) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "No such file or directory: " + path.string());
        if (!std::filesystem::is_directory(path, error)) {
            add(path, true);
            continue;
        }
        if (!recursive) {
            for (std::filesystem::directory_iterator it(path, error), end; it != end && !error; it.increment(error))
                if (it->is_regular_file()) add(it->path(), false);
            continue;
        }
        for (std::filesystem::recursive_directory_iterator it(path, std::filesystem::directory_options::skip_permission_denied, error), end; it != end && !error; it.increment(error)) {
            const std::string name = it->path().filename().string();
            if (it->is_directory() && (xstyle::skipped_directory(name) || excluded(it->path()) || ignore.excluded(it->path(), true) || ignore.gitIgnored(it->path()))) {
                it.disable_recursion_pending();
                continue;
            }
            if (it->is_regular_file()) add(it->path(), false);
        }
    }

    // A .h is C when the project has C / assembly sources and no C++ ones outside of its tests (the whole project, else the files checked)
    const bool hasC = std::any_of(files.begin(), files.end(), [](const std::pair<std::filesystem::path, xstyle::Language>& f) {return f.second == xstyle::Language::C;});
    const bool hasCpp = std::any_of(files.begin(), files.end(), [](const std::pair<std::filesystem::path, xstyle::Language>& f) {return f.second == xstyle::Language::Cpp && f.first.extension() != ".h";});
    if (project.cProject || (hasC && !hasCpp))
        for (std::pair<std::filesystem::path, xstyle::Language>& f: files)
            if (f.first.extension() == ".h" && !(project.cppTests && xstyle::header_language(f.first) == xstyle::Language::Cpp)) f.second = xstyle::Language::C;
    std::sort(files.begin(), files.end());
    files.erase(std::unique(files.begin(), files.end()), files.end());
    return files;
}

/* ignored */
_cold void xstyle::Core::ignores_(xstyle::Ignore& ignore, const std::filesystem::path& root, const std::optional<std::filesystem::path>& repository, const std::filesystem::path& cwd)
{
    // .xconfig (the closest one from the working directory up to the root), then what is ignored by path
    std::error_code pathError;
    const std::filesystem::path canonical = std::filesystem::weakly_canonical(root, pathError);
    const bool inside = !std::filesystem::weakly_canonical(cwd, pathError).lexically_relative(canonical).generic_string().starts_with("..");
    const std::optional<std::filesystem::path> configFile = xstyle::find_config(inside ? cwd : canonical, canonical);
    const std::optional<xstyle::Config> config = configFile ? std::optional<xstyle::Config>(xstyle::read_config(*configFile)) : std::nullopt;
    const std::vector<xstyle::PathRule> configRules = config ? this->config_(*config) : std::vector<xstyle::PathRule>();
    for (const xstyle::PathRule& rule: configRules)
        ignore.addRule(rule, false);
    if (config && this->_options.inlineIgnores)
        for (const xstyle::PathRule& rule: config->paths)
            ignore.addRule(rule, false);
    for (const std::string& entry: this->_options.ignorePaths) {
        std::optional<xstyle::PathRule> rule = xstyle::Ignore::parse(entry, cwd, "--ignore-path " + entry);
        if (!rule) continue;
        if (rule->codes.empty()) rule->codes = {"*"};
        ignore.addRule(*rule, true);
    }
    ignore.setGit(this->_options.gitignore && repository.has_value());
    if (this->_options.gitignore && repository) ignore.loadGit(*repository);
}

/* check */
_cold void xstyle::Core::file_(const std::filesystem::path& path, const xstyle::Language language, const std::string& display, const xstyle::Checker& checker,
    xstyle::Reporter& reporter, xstyle::FixedCodes& fixedCodes, bool& r34Proof)
{
    xstyle::SourceFile source(path, display, language);
    if (checker.skipped(source)) return; // xstyle: skip-file
    reporter.addFile(source);
    r34Proof = r34Proof || xstyle::check::r34_proof(source);
    if (this->_options.fix) {
        std::vector<xstyle::AppliedFix> applied = this->header_(checker, source);
        const std::vector<xstyle::AppliedFix> loop = checker.fix(source);
        applied.insert(applied.end(), loop.begin(), loop.end());
        if (!applied.empty() && !this->_options.dryRun) {
            source.save();
            for (const xstyle::AppliedFix& fix: applied)
                ++fixedCodes[path][fix.code];
        }
        reporter.addFixes(display, applied);
    }
    if (this->_options.addIgnore) {
        const std::vector<xstyle::AppliedFix> added = this->addIgnore_(checker, source);
        if (!added.empty() && !this->_options.dryRun) source.save();
        reporter.addIgnores(display, added);
    }
    std::vector<xstyle::Issue> ignored;
    reporter.addIssues(checker.check(source, ignored));
    reporter.addIgnored(ignored);
}

/* main endpoint */
_cold void xstyle::Core::init(const int argc, char* argv[])
{
    this->setup_();
    const std::vector<std::string> arguments = this->extractPaths_(argc, argv);
    const utils::arguments::ParsedUsages usages = this->_parser.parse(arguments);
    if (usages.empty()) return;
    for (const auto &[id, option, values]: usages[0].arguments) {
        this->apply_(id, values);
        this->_given.insert(id);
    }
    if (xstyle::env_flag("XSTYLE_RTK")) this->_options.rtk = true;
    if (this->_options.rtk) this->_options.color = false;
    if (xstyle::env_flag("XSTYLE_R34")) this->_options.r34 = true;
}

_cold void xstyle::Core::run(void)
{
    if (!this->_completion.empty()) return this->completion_();
    if (this->_version) {
        std::cout << "xstyle " << XSTYLE_VERSION << std::endl;
        return;
    }
    if (this->_listRules) return this->listRules_();
    if (!this->_explain.empty()) return this->explain_();

    // The report must be writable before anything is fixed
    if (this->_options.report) {
        std::ofstream report(*this->_options.report, std::ios::app);
        if (!report.is_open()) throw utils::exception::ErrorException(utils::exception::InternalCode::Write, "Can't write the report " + this->_options.report->string());
    }

    // Project, git (changed lines, files already changed before the fixes) & files
    if (this->_libutilsCheck) return this->libutilsCheck_();
    xstyle::ProjectInfo project = xstyle::detect_project(this->_options.paths.empty() ? std::filesystem::current_path() : this->_options.paths[0]);
    const std::optional<std::filesystem::path> repository = xstyle::git::root(project.root);
    const bool commit = this->_options.fix && !this->_options.dryRun && (this->_options.commit || this->_options.commitAll);
    if ((this->_options.changedOnly || commit) && !repository)
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "--diff / --staged / --commit need a git repository");
    if (this->_options.changedOnly) {
        std::error_code error;
        for (const auto &[path, ranges]: xstyle::git::changed_lines(*repository, this->_options.staged, this->_options.staged ? "" : this->_options.diffRef))
            this->_options.changedLines[std::filesystem::weakly_canonical(path, error)] = ranges;
    }
    const std::set<std::filesystem::path> dirty = commit && !this->_options.commitAll ? xstyle::git::dirty_files(*repository) : std::set<std::filesystem::path>();

    const std::filesystem::path cwd = std::filesystem::current_path();
    xstyle::Ignore ignore(project.root, this->_options.inlineIgnores);
    this->ignores_(ignore, project.root, repository, cwd);
    xstyle::scan_sources(project);
    xstyle::Files files = this->collect_(project, ignore);
    project.libutilsUsed = project.libutilsUsed || libutils_included_(files);
    if (this->_options.topOnly) keep_top_language_(files); // only the most used language

    // Check (and fix) every file
    const xstyle::Checker checker(this->_options, project, &ignore);
    xstyle::Reporter reporter(this->_options, project, checker.libutils());
    xstyle::FixedCodes fixedCodes; // of the files written by the fixes
    bool r34Proof = false; // a checked file acknowledges the rule R34 (the integer 34, r34 in a name, a string or a comment)
    for (const auto &[path, language]: files) {
        std::error_code error;
        std::string display = std::filesystem::proximate(path, cwd, error).generic_string();
        if (error || display.starts_with("../../")) display = path.generic_string();
        try {
            this->file_(path, language, display, checker, reporter, fixedCodes, r34Proof);
        } catch (const utils::exception::IException& e) {
            std::cerr << "xstyle: " << display << ": " << e.info() << std::endl;
        }
    }
    if (!r34Proof) this->mandatory_(checker, reporter, cwd, fixedCodes);

    // With a report file nothing goes to the terminal (only the errors on stderr and the exit status)
    if (!this->_options.report) reporter.print(std::cout);
    reporter.write();
    this->_exit = reporter.exitCode();
    if (commit) this->commit_(*repository, fixedCodes, dirty);
}
