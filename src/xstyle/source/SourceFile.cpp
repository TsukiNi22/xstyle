/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file SourceFile.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/source/SourceFile.hpp"
#include <algorithm>
#include <fstream>
#include <sstream>

/* fix */
_hot void xstyle::SourceFile::apply(std::vector<xstyle::Fix> fixes)
{
    // Bottom-up: the line numbers of the fixes above stay valid
    std::sort(fixes.begin(), fixes.end(), [](const xstyle::Fix& a, const xstyle::Fix& b) {return a.line > b.line;});
    for (const xstyle::Fix& fix: fixes) {
        switch (fix.kind) {
            case xstyle::FixKind::FinalNewline: this->_finalNewline = true; break;
            case xstyle::FixKind::Crlf:         this->_crlf = false;        break;
            default: {
                std::size_t first = std::min(fix.line, this->_lines.size());
                std::size_t last = std::min(first + fix.count, this->_lines.size());
                this->_lines.erase(this->_lines.begin() + static_cast<std::ptrdiff_t>(first), this->_lines.begin() + static_cast<std::ptrdiff_t>(last));
                this->_lines.insert(this->_lines.begin() + static_cast<std::ptrdiff_t>(first), fix.lines.begin(), fix.lines.end());
                break;
            }
        }
    }
    this->analyze_();
}

_cold void xstyle::SourceFile::save(void) const
{
    std::ofstream file(this->_path, std::ios::binary | std::ios::trunc);
    if (!file.is_open()) throw utils::exception::ErrorException(utils::exception::InternalCode::Write, "Can't write " + this->_path.string());

    const std::string eol = this->_crlf ? "\r\n" : "\n";
    for (std::size_t i = 0; i < this->_lines.size(); ++i) {
        file << this->_lines[i];
        if (i + 1 < this->_lines.size() || this->_finalNewline) file << eol;
    }
    if (!file.good()) throw utils::exception::ErrorException(utils::exception::InternalCode::Write, "Can't write " + this->_path.string());
}

/* tools */
_hot xstyle::Scope xstyle::SourceFile::scopeAt(const std::size_t line) const
{
    if (line >= this->_info.size() || this->_info[line].brace == NO_INDEX) return xstyle::Scope::Global;
    return this->_braces[this->_info[line].brace].kind;
}

_hot bool xstyle::SourceFile::isHeader(void) const
{
    static const std::vector<std::string> extensions = {".hpp", ".h", ".hh", ".hxx", ".ipp", ".tpp", ".inl"};
    return std::find(extensions.begin(), extensions.end(), this->_path.extension().string()) != extensions.end();
}

/* analysis */
_hot void xstyle::SourceFile::analyze_(void)
{
    this->_code = this->_lines;
    this->_comments.assign(this->_lines.size(), "");
    for (std::size_t i = 0; i < this->_lines.size(); ++i)
        this->_comments[i] = std::string(this->_lines[i].size(), ' ');
    this->_info.assign(this->_lines.size(), xstyle::LineInfo{});
    this->_braces.clear();

    switch (this->_language) {
        case xstyle::Language::Cpp:
        case xstyle::Language::C:
        case xstyle::Language::Rust:
        case xstyle::Language::JavaScript: this->maskCLike_(); break;
        case xstyle::Language::Python:
        case xstyle::Language::Shell:
        case xstyle::Language::CMake:
        case xstyle::Language::Makefile:
        case xstyle::Language::Yaml:       this->maskHash_();  break;
        case xstyle::Language::Lua:        this->maskLua_();   break;
        case xstyle::Language::Asm:        this->maskAsm_();   break;
        default:                                               break;
    }
    if (this->isCLike()) this->scopes_();
}

/* constructor */
xstyle::SourceFile::SourceFile(const std::filesystem::path& path, const std::string& display, const xstyle::Language language)
: _path(path), _display(display), _language(language)
{
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) throw utils::exception::ErrorException(utils::exception::InternalCode::Read, "Can't read " + path.string());

    std::stringstream buffer;
    buffer << file.rdbuf();
    const std::string content = buffer.str();
    this->_crlf = content.find("\r\n") != std::string::npos;
    this->_finalNewline = content.empty() || content.back() == '\n';

    std::string line;
    std::istringstream stream(content);
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        this->_lines.push_back(line);
    }
    this->analyze_();
}
