/**************************************************************\
Edition:
##  @date 06/10/2026 by @author Tsukini

File Name:
##  @file Project.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/source/SourceFile.hpp"
#include "xstyle/project/Project.hpp"
#include "xstyle/Tools.hpp"
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <fstream>
#include <cstdlib>
#include <regex>
#include <set>

/* tools */
_cold static std::string read_file_(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) return "";
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

_cold static void parse_migrations_(xstyle::ProjectInfo& project)
{
    // using old _migration(...) = new; | _migration(...) inline T old(...) {return new(...);} | _migration(...) inline constexpr T OLD = NEW;
    static const std::regex namespaceOpen(R"(^\s*namespace\s+([\w:]+)\s*\{)");
    static const std::regex alias(R"(using\s+(\w+)\s+_migration\([^)]*\)\s*=\s*([\w:]+))");
    static const std::regex variable(R"(_migration\([^)]*\)\s+inline\s+constexpr\s+[\w:<>]+\s+(\w+)\s*=\s*([\w:]+)\s*;)");
    static const std::regex function(R"(_migration\([^)]*\)[^{=]*?\b(\w+)\s*\([^{]*\{\s*(?:return\s+)?(this->)?([\w:]+))");
    std::set<std::pair<std::string, std::string>> seen;
    const std::filesystem::path root = project.libutilsInclude / "utils";
    std::error_code error;

    for (std::filesystem::recursive_directory_iterator it(root, error), end; it != end && !error; it.increment(error)) {
        if (!it->is_regular_file() || it->path().extension() != ".hpp") continue;
        std::ifstream file(it->path());
        std::string line;
        std::string space;
        while (std::getline(file, line)) {
            std::smatch match;
            if (line.find("namespace") != std::string::npos && std::regex_search(line, match, namespaceOpen)) space = match[1].str();
            if (line.find("_migration(") == std::string::npos || line.find("#define") != std::string::npos) continue;
            xstyle::Migration migration;
            if (std::regex_search(line, match, alias) || std::regex_search(line, match, variable)) {
                migration = {space + "::" + match[1].str(), match[2].str(), false};
            } else if (std::regex_search(line, match, function)) {
                const bool member = match[2].matched;
                const std::string target = match[3].str();
                migration = {member ? match[1].str() : space + "::" + match[1].str(), member ? target.substr(target.rfind(':') == std::string::npos ? 0 : target.rfind(':') + 1) : target, member};
            } else {
                continue;
            }
            if (migration.from == migration.to || !seen.insert({migration.from, migration.to}).second) continue;
            project.migrations.push_back(migration);
        }
    }

    // libutils v4.0.0 removed every migration kept until it: known here, a v3 code still told what to write
    static const std::vector<xstyle::Migration> removed = {
        {"auto_cast", "autoCast", true}, {"isloaded", "isLoaded", true}, {"utils::cli::Flags", "utils::cli::flags", false},
        {"utils::iomanip::setStyle", "utils::iomanip::set_style", false}, {"utils::iomanip::resetStyle", "utils::iomanip::reset_style", false},
        {"utils::iomanip::readCursorPosition", "utils::iomanip::read_cursor_position", false},
        {"utils::iomanip::readMouseEvent", "utils::iomanip::read_mouse_event", false},
        {"utils::iomanip::readAdvancedMouseEvent", "utils::iomanip::read_advanced_mouse_event", false},
        {"utils::security::encryption::keyToString", "utils::security::encryption::key_to_string", false},
        {"utils::security::encryption::stringToKey", "utils::security::encryption::string_to_key", false},
        {"utils::smanip::fixed_string", "utils::smanip::FixedString", false}, {"utils/manip/smanip/fixed_string.hpp", "utils/manip/smanip/FixedString.hpp", false},
        {"utils::network::socket::ISocket", "utils::network::ISocket", false}, {"utils::network::socket::ASocket", "utils::network::ASocket", false},
        {"utils::network::socket::TCPSocket", "utils::network::TCPSocket", false}, {"utils::network::socket::is_ip", "utils::network::is_ip", false},
        {"utils::network::socket::resolve_hostname", "utils::network::resolve_hostname", false},
        {"utils::network::socket::resolve_address", "utils::network::resolve_address", false},
        {"utils::concepts::convertible_to", "utils::concepts::ConvertibleTo", false},
    };
    for (const xstyle::Migration& migration: removed)
        if (std::none_of(project.migrations.begin(), project.migrations.end(), [&migration](const xstyle::Migration& m) {return m.from == migration.from;}))
            project.migrations.push_back(migration);
}

_cold static void parse_attributes_(xstyle::ProjectInfo& project)
{
    static const std::regex define(R"(^\s*#\s*define\s+(_[a-z]\w*))");
    static const std::vector<std::string> fallback = {"_hot", "_cold", "_nodiscard", "_unused", "_likely", "_unlikely", "_fallthrough", "_noinline", "_deprecated",
        "_noaddress", "_packed", "_assume", "_alignas", "_hidden", "_ctor", "_dtor", "_likely_c", "_unlikely_c", "_expect", "_alloc_size", "_alloc_size_mul",
        "_read_only", "_write_only", "_nonnull", "_legacy", "_migration"};
    std::error_code error;

    if (project.libutilsInstalled) {
        for (std::filesystem::directory_iterator it(project.libutilsInclude / "utils" / "attribute", error), end; it != end && !error; it.increment(error)) {
            std::ifstream file(it->path());
            std::string line;
            while (std::getline(file, line)) {
                std::smatch match;
                if (std::regex_search(line, match, define)) project.attributeMacros.insert(match[1].str());
            }
        }
    }
    if (project.attributeMacros.empty()) project.attributeMacros.insert(fallback.begin(), fallback.end());
}

/* project */
_cold xstyle::ProjectInfo xstyle::detect_project(const std::filesystem::path& start)
{
    static const std::regex version(R"(__LIBUTILS_VERSION__\s+"([^"]+)\")");
    static const std::regex usesUtils(R"(find_package\s*\(\s*utils\b|utils::utils\b)");
    static const std::regex isUtils(R"(set\s*\(\s*TARGET\s+utils\s*\)|project\s*\(\s*utils\b)");
    xstyle::ProjectInfo project;
    std::error_code error;

    // Root: the closest git repository, else the working directory (the starting one when it is outside)
    std::filesystem::path dir = std::filesystem::absolute(start, error);
    if (!std::filesystem::is_directory(dir, error)) dir = dir.parent_path();
    const std::filesystem::path cwd = std::filesystem::current_path(error);
    const std::filesystem::path inside = std::filesystem::proximate(dir, cwd, error);
    project.root = !inside.empty() && !inside.string().starts_with("..") ? cwd : dir;
    for (std::filesystem::path p = dir; !p.empty(); p = p.parent_path()) {
        if (std::filesystem::exists(p / ".git", error)) {
            project.root = p;
            break;
        }
        if (p == p.parent_path()) break;
    }

    // libutils installed (system or CPATH; else its Windows build: the MinGW sysroot of mingw64-libutils, a source build)
    std::vector<std::filesystem::path> candidates = {"/usr/include", "/usr/local/include"};
    const std::filesystem::path home = xstyle::home_path();
    if (!home.empty()) candidates.push_back(home / ".local" / "include");
    candidates.insert(candidates.end(), {"/usr/x86_64-w64-mingw32/sys-root/mingw/include", "/usr/x86_64-w64-mingw32/include"});
    if (!home.empty()) candidates.push_back(home / ".local" / "share" / "libutils" / "windows" / "include");
    if (const char* cpath = std::getenv("CPATH"))
        for (const std::string& p: xstyle::split(cpath, ':'))
            candidates.insert(candidates.begin(), p);
    for (const std::filesystem::path& candidate: candidates) {
        if (!std::filesystem::exists(candidate / "utils" / "utils.hpp", error)) continue;
        project.libutilsInstalled = true;
        project.libutilsInclude = candidate;
        std::smatch match;
        const std::string content = read_file_(candidate / "utils" / "version.hpp");
        if (std::regex_search(content, match, version)) project.libutilsVersion = match[1].str();
        break;
    }

    // libutils used by the project (CMake), or the project is libutils itself
    const std::string cmake = read_file_(project.root / "CMakeLists.txt");
    project.libutilsUsed = std::regex_search(cmake, usesUtils);
    project.isLibutils = std::regex_search(cmake, isUtils);

    parse_attributes_(project);
    if (project.libutilsInstalled) parse_migrations_(project);
    return project;
}

_cold bool xstyle::skipped_directory(const std::string& name)
{
    static const std::unordered_set<std::string> skipped = {"build", "builds", "node_modules", "__pycache__", "third_party", "thirdparty", "3rdparty", "extern",
        "external", "vendor", "_deps", "dist", "out", "venv", "CMakeFiles"};
    return name.starts_with(".") || skipped.contains(name) || name.starts_with("build") || name.starts_with("cmake-build");
}

// The namespace / class a brace names
_hot static void named_scope_(const xstyle::Brace& brace, xstyle::ProjectInfo& project)
{
    if (brace.kind == xstyle::Scope::Class || brace.kind == xstyle::Scope::Struct) project.classes.insert(brace.name);
    if (brace.kind != xstyle::Scope::Namespace) return;
    for (const std::string& part: xstyle::split(brace.name, ':'))
        if (!part.empty()) project.namespaces.insert(part);
}

// The declaration started on a line, up to its parameters, without what may hold parentheses before the name
_hot static std::string declaration_(const std::vector<std::string>& code, const std::size_t line)
{
    static const std::regex noise(R"(\[\[[^\]]*\]\]|\b(?:_[a-z]\w*|alignas|decltype)\s*\((?:[^()]|\([^()]*\))*\)|<[^<>]*>)");
    static constexpr std::size_t MAX_LINES = 5;
    std::string text = code[line];

    for (std::size_t i = line + 1; i < code.size() && i < line + MAX_LINES && text.find_first_of("(;{") == std::string::npos; ++i)
        text += ' ' + code[i];
    std::string previous;
    while (text != previous) {
        previous = text;
        text = std::regex_replace(text, noise, " ");
    }
    return text;
}

_hot void xstyle::scan_scopes(const xstyle::SourceFile& source, xstyle::ProjectInfo& project)
{
    static const std::regex staticMethod(R"(^[^;{=]*?\bstatic\b[^;{(=]*?\b(\w+)\s*\()");
    const std::vector<std::string>& code = source.getCode();
    const std::vector<xstyle::Brace>& braces = source.getBraces();

    for (const xstyle::Brace& brace: braces)
        named_scope_(brace, project);
    for (std::size_t i = 0; i < code.size(); ++i) {
        const std::size_t b = source.getInfo()[i].brace;
        std::smatch match;
        if (b == NO_INDEX || (braces[b].kind != xstyle::Scope::Class && braces[b].kind != xstyle::Scope::Struct)) continue;
        if (code[i].find("static") == std::string::npos) continue;
        const std::string declaration = declaration_(code, i);
        if (std::regex_search(declaration, match, staticMethod)) project.staticMethods.insert(braces[b].name + "::" + match[1].str());
    }
}

_cold static void declarations_(const std::filesystem::path& path, const xstyle::Language language, xstyle::ProjectInfo& project)
{
    // Free functions declared / defined at the file / namespace level: <type> name(...) -> returning, void name(...) -> voidFunctions
    static const std::regex head(R"(^\s*(.*?)((?:\w+::)*)(~?\w+)\s*\()");
    static const std::regex noise(R"(\[\[[^\]]*\]\]|\b_[a-z]\w*(?:\([^()]*\))?|\b(?:static|inline|extern|constexpr|consteval|virtual|explicit|friend|const)\b|template\s*<[^>]*>)");
    static const std::regex type(R"(^[\w:<>,\s*&]*[\w>*&]$)");
    const xstyle::SourceFile source(path, path.string(), language);
    const std::vector<std::string>& code = source.getCode();
    const std::vector<xstyle::LineInfo>& info = source.getInfo();

    xstyle::scan_scopes(source, project);
    for (std::size_t i = 0; i < code.size(); ++i) {
        std::smatch match;
        if (info[i].preprocessor || info[i].inFunction || info[i].parenDepth > 0 || code[i].find('(') == std::string::npos) continue;
        const xstyle::Scope scope = source.scopeAt(i);
        if (scope != xstyle::Scope::Global && scope != xstyle::Scope::Namespace && scope != xstyle::Scope::Extern) continue;
        if (!std::regex_search(code[i], match, head) || code[i].find("typedef") != std::string::npos) continue;
        const std::string prefix = xstyle::trim(std::regex_replace(match[1].str(), noise, " "));
        const std::string name = match[3].str();
        if (prefix.empty() || name.starts_with("~") || name == "operator" || prefix.find_first_of("=(.") != std::string::npos || prefix.find("return") != std::string::npos) continue;
        if (match[2].str().empty() && name.ends_with('_')) project.helpers.insert(name); // not an out of line member
        if (prefix == "void") project.voidFunctions.insert(name);
        else if (std::regex_match(prefix, type)) project.returning.insert(name);
    }
}

_cold _nodiscard static bool in_tests_(const std::filesystem::path& path, const std::filesystem::path& root)
{
    for (const std::filesystem::path& part: path.lexically_relative(root).parent_path())
        if (part == "tests" || part == "test") return true;
    return false;
}

_cold void xstyle::scan_sources(xstyle::ProjectInfo& project)
{
    std::vector<std::pair<std::filesystem::path, xstyle::Language>> sources;
    std::size_t c = 0;
    std::size_t cpp = 0;
    std::size_t cppTests = 0;
    std::size_t walked = 0;
    std::error_code error;

    for (std::filesystem::recursive_directory_iterator it(project.root, std::filesystem::directory_options::skip_permission_denied, error), end;
        it != end && !error && walked < MAX_PROJECT_FILES; it.increment(error), ++walked) {
        if (it->is_directory(error)) {
            if (xstyle::skipped_directory(it->path().filename().string())) it.disable_recursion_pending();
            continue;
        }
        const xstyle::Language language = xstyle::language_of(it->path());
        if (language == xstyle::Language::Asm) ++c; // called through C headers
        if (language != xstyle::Language::C && language != xstyle::Language::Cpp) continue;
        if (sources.size() < MAX_SCANNED_SOURCES && it->file_size(error) <= MAX_SCANNED_SIZE) sources.push_back({it->path(), language});
        if (xstyle::lower(it->path().extension().string()) == ".h") continue; // C or C++: what is decided here
        if (language == xstyle::Language::C) ++c;
        if (language == xstyle::Language::Cpp) ++(in_tests_(it->path(), project.root) ? cppTests : cpp);
    }
    project.cProject = c > 0 && cpp == 0;
    project.cppTests = cppTests > 0;

    // Their function declarations (a .h read as C or C++, its declarations are the same)
    for (const auto &[path, language]: sources) {
        try {
            declarations_(path, language, project);
        } catch (const std::exception&) {
            continue; // unreadable: its declarations are only missing
        }
    }
}

// Is a preprocessor line opening a condition on __cplusplus: 1 its lines are C++, -1 its lines are C (#ifndef), 0 another condition
_cold _nodiscard static int cplusplus_condition_(const std::string& line)
{
    static const std::regex tested(R"(\b__cplusplus\b)");
    static const std::regex negated(R"(^\s*#\s*(?:ifndef\b|if\s*!))");

    if (!std::regex_search(line, tested)) return 0;
    return std::regex_search(line, negated) ? -1 : 1;
}

_cold xstyle::Language xstyle::header_language(const std::filesystem::path& path)
{
    static const std::regex open(R"(^\s*#\s*if)");
    static const std::regex other(R"(^\s*#\s*el)");
    static const std::regex close(R"(^\s*#\s*endif\b)");
    static const std::regex include(R"(^\s*#\s*include\s*(?:<[\w/]+>|[<"][^>"]+\.(?:hpp|hh|hxx|ipp|tpp)[>"]))"); // <vector>, "Name.hpp"
    static const std::regex typedefType(R"(\btypedef\s+(?:struct|enum|union)\b)");
    static const std::regex cpp(R"(::|\bconst\s+\w+\s*&|\[\[|\b(?:namespace|class|template|typename|using|constexpr|consteval|nullptr|operator|virtual|noexcept|friend|(?:static|const|reinterpret|dynamic)_cast)\b|\b(?:public|private|protected)\s*:|\benum\s+struct\b|\bextern\s*")");
    const xstyle::SourceFile source(path, path.string(), xstyle::Language::Cpp);
    const std::vector<std::string>& lines = source.getLines();
    const std::vector<std::string>& code = source.getCode();
    std::vector<int> conditions; // the ones open, see cplusplus_condition_
    bool written = false; // for C

    for (std::size_t i = 0; i < code.size(); ++i) {
        if (source.getInfo()[i].preprocessor) {
            if (std::regex_search(code[i], open)) {
                conditions.push_back(cplusplus_condition_(code[i]));
                written = written || conditions.back() != 0;
            } else if (std::regex_search(code[i], other) && !conditions.empty()) conditions.back() = -conditions.back();
            else if (std::regex_search(code[i], close) && !conditions.empty()) conditions.pop_back();
        }
        if (std::find(conditions.begin(), conditions.end(), 1) != conditions.end()) continue; // C++ only part
        if (source.getInfo()[i].preprocessor) {
            if (!code[i].empty() && std::regex_search(lines[i], include)) return xstyle::Language::Cpp;
            continue;
        }
        if (std::regex_search(code[i], cpp)) return xstyle::Language::Cpp;
        written = written || std::regex_search(code[i], typedefType);
    }
    return written ? xstyle::Language::C : xstyle::Language::Other;
}

_cold xstyle::Language xstyle::language_of(const std::filesystem::path& path)
{
    static const std::unordered_map<std::string, xstyle::Language> extensions = {
        {".cpp", xstyle::Language::Cpp}, {".cc", xstyle::Language::Cpp}, {".cxx", xstyle::Language::Cpp}, {".hpp", xstyle::Language::Cpp},
        {".hh", xstyle::Language::Cpp}, {".hxx", xstyle::Language::Cpp}, {".ipp", xstyle::Language::Cpp}, {".tpp", xstyle::Language::Cpp},
        {".inl", xstyle::Language::Cpp}, {".h", xstyle::Language::Cpp}, {".c", xstyle::Language::C}, {".py", xstyle::Language::Python},
        {".sh", xstyle::Language::Shell}, {".bash", xstyle::Language::Shell}, {".lua", xstyle::Language::Lua}, {".js", xstyle::Language::JavaScript},
        {".rs", xstyle::Language::Rust}, {".mjs", xstyle::Language::JavaScript}, {".ts", xstyle::Language::JavaScript}, {".tsx", xstyle::Language::JavaScript}, {".jsx", xstyle::Language::JavaScript},
        {".cmake", xstyle::Language::CMake}, {".mk", xstyle::Language::Makefile}, {".yml", xstyle::Language::Yaml}, {".yaml", xstyle::Language::Yaml},
        {".json", xstyle::Language::Json}, {".md", xstyle::Language::Markdown},
        {".asm", xstyle::Language::Asm}, {".nasm", xstyle::Language::Asm}, {".s", xstyle::Language::Asm},
    };
    const std::string name = path.filename().string();

    if (name == "CMakeLists.txt") return xstyle::Language::CMake;
    if (name == "Makefile" || name == "makefile" || name == "GNUmakefile") return xstyle::Language::Makefile;
    auto it = extensions.find(xstyle::lower(path.extension().string()));
    return it == extensions.end() ? xstyle::Language::Other : it->second;
}
