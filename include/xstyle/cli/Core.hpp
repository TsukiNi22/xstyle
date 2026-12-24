/**************************************************************\
Edition:
##  @date 06/10/2026 by @author Tsukini

File Name:
##  @file Core.hpp

File Description:
##  Core of xstyle: arguments, file collection, check & fix loop
\**************************************************************/

#ifndef CORE_H
    #define CORE_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #define _Arguments
    #include <utils/utils.hpp>                // _cold, _nodiscard, utils::arguments::ArgParser
    #include "../source/SourceFile.hpp"       // xstyle::SourceFile
    #include "../report/Reporter.hpp"         // xstyle::Reporter
    #include "../engine/Checker.hpp"          // xstyle::Checker
    #include "../project/Config.hpp"          // xstyle::Config
    #include "../project/Ignore.hpp"          // xstyle::Ignore, xstyle::PathRule
    #include "../XStyleType.hpp"              // xstyle::Options, xstyle::Language, xstyle::AppliedFix
    #include "Option.hpp"                     // xstyle::Option, xstyle::OptionSection
    #include <filesystem>                     // std::filesystem::path
    #include <optional>                       // std::optional
    #include <utility>                        // std::pair
    #include <string>                         // std::string
    #include <vector>                         // std::vector
    #include <set>                            // std::set
    #include <map>                            // std::map

    //----------------------------------------------------------------//
    /* DEFINE */

    #define XSTYLE_VERSION "1.7.5" // Version of xstyle
    #define MAX_FILE_SIZE (2 * 1024 * 1024) // Bigger files are skipped (generated / minified)

namespace xstyle { // namespace start
//----------------------------------------------------------------//
/* TYPEDEF */

using Files = std::vector<std::pair<std::filesystem::path, xstyle::Language>>;
using FixedCodes = std::map<std::filesystem::path, std::map<std::string, std::size_t>>; // file -> code -> fixes applied

//----------------------------------------------------------------//
/* CLASS */

class Core {
    private:
        xstyle::Options _options;
        utils::arguments::ArgParser _parser{"xstyle", "Check (and fix) TsukiNi's coding style: C++ first (cpp-style, cpp-comments, libutils), "
            "then C, assembly (NASM), Python, shell, Rust and the generic rules of every language.\nPaths: files or directories given as bare arguments (default: .), "
            "directories are scanned recursively with -r (always with no path)."};
        int _exit = 0;
        bool _listRules = false;
        bool _version = false;
        bool _libutilsCheck = false;
        std::string _completion; // shell of the completion script to print
        std::optional<std::pair<std::string, std::string>> _headerAnswer; // <banner, description> kept for the next files (empty banner: skip)
        std::string _explain;
        std::set<std::string> _given; // flags given on the command line or by their environment variable (they win over .xconfig)

        // ---------- Pre-Function -------- //
        _cold _nodiscard static const std::vector<xstyle::OptionSection>& table_(void); // every option, in the order of the help
        _cold void setup_(void);
        _cold _nodiscard std::vector<std::string> extractPaths_(const int argc, char* argv[]);
        _cold void apply_(const std::string& id, const std::vector<std::string>& values);
        _cold void excludeFrom_(const std::string& path); // --exclude-from
        _cold _nodiscard std::vector<xstyle::PathRule> config_(const xstyle::Config& config); // options of .xconfig, returns its exclude / ignore-path rules
        _cold _nodiscard xstyle::Files collect_(const xstyle::ProjectInfo& project, const xstyle::Ignore& ignore) const;
        _cold void listRules_(void) const;
        _cold void explain_(void) const;
        _cold void help_(const utils::arguments::ArgParser& parser) const;
        _cold void completion_(void) const;
        _cold void ignores_(xstyle::Ignore& ignore, const std::filesystem::path& root, const std::optional<std::filesystem::path>& repository, const std::filesystem::path& cwd); // .xconfig, --ignore-path, git
        _cold void file_(const std::filesystem::path& path, const xstyle::Language language, const std::string& display, const xstyle::Checker& checker,
            xstyle::Reporter& reporter, xstyle::FixedCodes& fixedCodes, bool& r34Proof); // one file checked (and fixed)
        _cold void mandatory_(const xstyle::Checker& checker, xstyle::Reporter& reporter, const std::filesystem::path& cwd, xstyle::FixedCodes& fixedCodes) const; // R34
        _cold _nodiscard std::vector<xstyle::AppliedFix> header_(const xstyle::Checker& checker, xstyle::SourceFile& source);
        _cold _nodiscard std::vector<xstyle::AppliedFix> addIgnore_(const xstyle::Checker& checker, xstyle::SourceFile& source) const; // --add-ignore
        _cold void commit_(const std::filesystem::path& repository, const xstyle::FixedCodes& fixedCodes, const std::set<std::filesystem::path>& dirty) const;
        _cold void libutilsCheck_(void);

    public:
        // ---------- Pre-Function -------- //
        _cold void init(const int argc, char* argv[]);
        _cold void run(void);

        // ------------ Function ---------- //
        _cold _nodiscard inline int exit(void) const {return this->_exit;};

        // ------------ Operator ---------- //
        Core& operator=(const Core& other) = delete;
        Core& operator=(Core&& other) = delete;

        // ---------- Constructor --------- //
        Core() = default;
        Core(const Core& other) = delete;
        Core(Core&& other) = delete;

        // ----------- Destructor --------- //
        ~Core() = default;
};

} // namespace end
#endif /* CORE_H */
