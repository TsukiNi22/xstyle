/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file usage.cpp

File Description:
##  C++: usage (using, NULL, typedef, auto) and names (types, macros, members)
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/cpp/Cpp.hpp"
#include "xstyle/Tools.hpp"
#include <unordered_map>
#include <cctype>
#include <regex>

namespace xstyle::check::cxx { // namespace start

/* checks: names & usage */
_hot void usage_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex usingNamespace(R"(\busing\s+namespace\s+([\w:]+))");
    static const std::regex usingStd(R"(^\s*using\s+(std::[\w:]+)\s*;)");
    static const std::regex null(R"(\bNULL\b)");
    static const std::regex typedefSimple(R"(^(\s*)typedef\s+([^;(){}]+?)\s+(\w+)\s*;(.*)$)");
    static const std::regex typedefWord(R"(\btypedef\b)");
    static const std::regex autoWord(R"(\bauto\b)");
    static const std::regex autoBinding(R"(^\s*[&*]*\s*\[)");
    static const std::regex autoName(R"(^\s*[&*]*\s*(\w+)\s*(=|\(|\{|:))");
    static const std::regex iteratorName(R"(^(it|iter|iterator|\w*It|\w*Iter|\w*_it|\w*_iter)$)");
    static const std::regex iteratorInit(R"(\.c?r?begin\(|\.c?r?end\(|\.find\(|std::(ranges::)?find(_if)?\(|lower_bound\(|upper_bound\(|\.insert\(|\.emplace\(|std::prev\(|std::next\()");
    const bool cpp = file.getLanguage() == xstyle::Language::Cpp;
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<std::string>& code = file.getCode();
    const std::vector<xstyle::LineInfo>& info = file.getInfo();

    for (std::size_t i = 0; i < code.size(); ++i) {
        if (info[i].preprocessor) continue;
        const std::string& line = code[i];
        std::smatch match;

        const bool usingWord = line.find("using") != std::string::npos;
        if (cpp && usingWord && std::regex_search(line, match, usingNamespace) && !match[1].str().ends_with("literals"))
            issues.add(file, i, xstyle::start_of(match), "CPP-USING-NAMESPACE", "using namespace " + match[1].str(),
                "remove it and write the fully qualified names (" + match[1].str() + "::...)");
        if (cpp && usingWord && std::regex_search(line, match, usingStd))
            issues.add(file, i, xstyle::start_of(match, 1), "CPP-USING-STD", "using " + match[1].str(), "remove it and write " + match[1].str());

        // NULL -> nullptr (every occurrence of the line)
        if (cpp && line.find("NULL") != std::string::npos && std::regex_search(line, match, null)) {
            std::string fixed = lines[i];
            for (std::size_t pos = line.rfind("NULL"); pos != std::string::npos; pos = pos == 0 ? std::string::npos : line.rfind("NULL", pos - 1))
                if ((pos == 0 || !xstyle::is_word(line[pos - 1])) && (pos + 4 >= line.size() || !xstyle::is_word(line[pos + 4]))) fixed.replace(pos, 4, "nullptr");
            issues.add(file, i, xstyle::start_of(match), "CPP-NULL", "NULL instead of nullptr", "", xstyle::check::replace_line(i, fixed));
        }

        // C: nullptr -> NULL, auto / __auto_type
        if (!cpp) {
            static const std::regex nullPointer(R"(\bnullptr\b)");
            static const std::regex deduced(R"(\b(?:auto|__auto_type)\b)");
            if (line.find("nullptr") != std::string::npos && std::regex_search(line, match, nullPointer)) {
                std::string fixed = lines[i];
                std::vector<std::size_t> found;
                for (std::sregex_iterator it(line.begin(), line.end(), nullPointer); it != std::sregex_iterator(); ++it)
                    found.push_back(xstyle::start_of(*it));
                while (!found.empty()) {
                    fixed.replace(found.back(), std::string("nullptr").size(), "NULL");
                    found.pop_back();
                }
                issues.add(file, i, xstyle::start_of(match), "C-NULL", "nullptr instead of NULL", "", xstyle::check::replace_line(i, fixed));
            }
            if (line.find("auto") != std::string::npos && std::regex_search(line, match, deduced))
                issues.add(file, i, xstyle::start_of(match), "C-AUTO", match[0].str() + " instead of the explicit type", "write the type, even when it is long");
            continue;
        }

        // typedef A B; -> using B = A;
        if (line.find("typedef") != std::string::npos && std::regex_search(line, match, typedefWord)) {
            std::smatch simple;
            const std::size_t column = xstyle::start_of(match);
            if (std::regex_match(lines[i], simple, typedefSimple) && simple[2].str().find_first_of("{}") == std::string::npos)
                issues.add(file, i, column, "CPP-TYPEDEF", "typedef", "",
                    xstyle::check::replace_line(i, simple[1].str() + "using " + simple[3].str() + " = " + simple[2].str() + ";" + simple[4].str()));
            else
                issues.add(file, i, column, "CPP-TYPEDEF", "typedef", "using Name = Type;");
        }

        // auto (iterators and structured bindings excepted)
        if (line.find("auto") == std::string::npos) continue;
        for (std::sregex_iterator it(line.begin(), line.end(), autoWord); it != std::sregex_iterator(); ++it) {
            const std::size_t pos = xstyle::start_of(*it);
            const std::string after = line.substr(pos + 4);
            std::smatch name;
            if (std::regex_search(after, autoBinding)) continue;
            if (std::regex_search(after, name, autoName) && std::regex_match(name[1].str(), iteratorName)) continue;
            if (std::regex_search(after, iteratorInit)) continue;
            issues.add(file, i, pos, "CPP-AUTO", "auto instead of the explicit type", "write the type, even when it is long");
        }
    }
}

_hot void names_(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex typeHead(R"(\b(class|struct|union|enum(?:\s+class|\s+struct)?)\s+(?:\[\[[^\]]*\]\]\s*|_\w+(?:\([^)]*\))?\s+)*([A-Za-z_]\w*)\s*(?:final\b\s*)?(?::(?!:)|\{|$))");
    static const std::regex pascal(R"(^[A-Z][A-Za-z0-9]*$)");
    static const std::regex define(R"(^\s*#\s*define\s+(\w+)(?!\w|\())");
    static const std::regex macro(R"(^([A-Z][A-Z0-9_]*|_\w+)$)");
    static const std::regex memberStart(R"(^\s*(using|typedef|friend|enum|class|struct|union|template|static_assert|public|private|protected|return)\b)");
    static const std::regex member(R"(^_[a-z][A-Za-z0-9]*$)");
    static const std::regex access(R"(^(public|private|protected)\s*:)");
    std::unordered_map<std::size_t, std::string> visibility; // class brace -> current access (private by default)
    const bool cpp = file.getLanguage() == xstyle::Language::Cpp;
    const std::vector<std::string>& code = file.getCode();
    const std::vector<xstyle::LineInfo>& info = file.getInfo();
    const std::vector<xstyle::Brace>& braces = file.getBraces();
    const std::string guard = guard_name_(file);

    for (std::size_t i = 0; i < code.size(); ++i) {
        const std::string& line = code[i];
        std::smatch match;

        // Macros: UPPER_SNAKE or _lower / _Section
        if (info[i].preprocessor) {
            if (std::regex_search(line, match, define) && !std::regex_match(match[1].str(), macro) && match[1].str() != guard)
                issues.add(file, i, xstyle::start_of(match, 1), "CPP-MACRO-NAME", "Macro " + match[1].str() + " not in UPPER_SNAKE",
                    "#define " + xstyle::lower(match[1].str()) + " -> UPPER_SNAKE (or _lower for an attribute macro)");
            continue;
        }
        if (!cpp) continue;

        // Types in PascalCase (definitions only, template parameters excepted)
        const bool typeWord = line.find("class") != std::string::npos || line.find("struct") != std::string::npos || line.find("enum") != std::string::npos
            || line.find("union") != std::string::npos;
        for (std::sregex_iterator it(line.begin(), typeWord ? line.end() : line.begin(), typeHead); it != std::sregex_iterator(); ++it) {
            const std::size_t pos = xstyle::start_of(*it);
            const std::string before = xstyle::trim(line.substr(0, pos));
            if (!before.empty() && (before.back() == '<' || before.back() == ',')) continue;
            const std::string name = (*it)[2].str();
            if (!std::regex_match(name, pascal))
                issues.add(file, i, xstyle::start_of(*it, 2), "CPP-CLASS-NAME", "Type " + name + " not in PascalCase", "rename it in PascalCase");
        }

        // Data members of a class (private / protected): _camelCase (static constants in UPPER_SNAKE)
        if (info[i].brace == NO_INDEX || braces[info[i].brace].kind != xstyle::Scope::Class) continue;
        const std::string trimmed = xstyle::trim(line);
        if (std::regex_search(trimmed, match, access)) {
            visibility[info[i].brace] = match[1].str();
            continue;
        }
        if (visibility.contains(info[i].brace) && visibility[info[i].brace] == "public") continue;
        if (!trimmed.ends_with(";") || trimmed.find('(') != std::string::npos || trimmed.find("operator") != std::string::npos || std::regex_search(trimmed, memberStart)) continue;
        std::string declaration = trimmed.substr(0, trimmed.size() - 1);
        int depth = 0;
        std::size_t cut = std::string::npos;
        for (std::size_t j = 0; j < declaration.size() && cut == std::string::npos; ++j) {
            if (declaration[j] == '<') ++depth;
            if (declaration[j] == '>') --depth;
            if (depth == 0 && (declaration[j] == '=' || declaration[j] == '{' || declaration[j] == ',')) cut = j;
        }
        if (cut != std::string::npos && declaration[cut] == ',') continue;
        declaration = rstrip_(declaration.substr(0, cut));
        if (!declaration.empty() && declaration.back() == ']') declaration = rstrip_(declaration.substr(0, declaration.rfind('[')));
        std::size_t start = declaration.size();
        while (start > 0 && xstyle::is_word(declaration[start - 1])) --start;
        const std::string name = declaration.substr(start);
        if (name.empty() || start == 0 || xstyle::is_blank(declaration.substr(0, start))) continue;
        const bool isConstant = trimmed.find("const") != std::string::npos && xstyle::is_constant_name(name);
        if (!std::regex_match(name, member) && !isConstant)
            issues.add(file, i, line.find(name, line.find_first_not_of(' ')), "CPP-MEMBER-NAME", "Member " + name + " not named _camelCase",
                "_" + name.substr(name.find_first_not_of('_') == std::string::npos ? 0 : name.find_first_not_of('_')));
    }
}

} // namespace end
