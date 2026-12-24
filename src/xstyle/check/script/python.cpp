/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file python.cpp

File Description:
##  Python checks: imports, exceptions, error output, type hints, encoding
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/Checks.hpp"
#include "xstyle/Tools.hpp"
#include <algorithm>
#include <regex>

/* tools */
_hot static std::string stderr_write_(const std::string& code, const std::string& line, const std::size_t start) // print(x, file=stderr) -> stderr.write(x + newline)
{
    static const std::regex literal(R"(^[rRfFuU]{0,2}("|')(.*)("|')$)");
    const std::size_t open = code.find('(', start);
    const std::vector<std::pair<std::size_t, std::size_t>> arguments = xstyle::split_top(code, open + 1); // <start, end> on the line
    const std::size_t end = arguments.back().second + 1; // after the closing parenthesis
    if (end > code.size() || arguments.size() != 2) return ""; // several values (joined by spaces) or multi-line: by hand

    // One value and file=<stream>, in any order
    std::string value;
    std::string stream;
    for (const auto &[a, b]: arguments) {
        const std::string argument = xstyle::trim(line.substr(a, b - a));
        if (argument.starts_with("file") && argument.find('=') != std::string::npos) stream = xstyle::trim(argument.substr(argument.find('=') + 1));
        else value = argument;
    }
    if (value.empty() || stream.empty() || value.find('=') != std::string::npos) return "";
    std::smatch match;
    const bool simpleLiteral = std::regex_match(value, match, literal) && match[1].str() == match[3].str() && value.find(match[1].str() + match[1].str() + match[1].str()) == std::string::npos;
    const std::string text = simpleLiteral ? value.substr(0, value.size() - 1) + "\\n" + value.back() : "str(" + value + ") + \"\\n\"";
    return line.substr(0, start) + stream + ".write(" + text + ")" + line.substr(end);
}

// The type hints missing on a def line and the line with them
struct TypeHints {
    std::vector<std::string> missing;
    std::vector<std::string> guessed;
    std::vector<std::string> unknown;
    std::string certainLine; // only the certain hints
    std::string guessedLine; // certain + guessed hints
};

_hot static void return_hint_(const std::vector<std::string>& code, const std::size_t i, const std::smatch& match, const std::size_t close, const bool future, TypeHints& hints)
{
    const std::string inlineBody = code[i].substr(xstyle::end_of(match));
    const xstyle::check::TypeGuess type = xstyle::check::python_return_type(code, i, inlineBody, future);

    hints.missing.push_back("return");
    if (type.type.empty()) hints.unknown.push_back("return");
    else if (!type.certain) hints.guessed.push_back("return (" + type.type + ")");
    if (type.certain) hints.certainLine.insert(close + 1, " -> " + type.type);
    if (!type.type.empty()) hints.guessedLine.insert(close + 1, " -> " + type.type);
}

// The hint of the parameter <a, b> of the line (from the last parameter to the first one: the columns before stay valid)
_hot static void parameter_hint_(const xstyle::SourceFile& file, const std::size_t i, const std::size_t a, const std::size_t b, TypeHints& hints)
{
    const std::vector<std::string>& code = file.getCode();
    const std::string& line = file.getLines()[i];
    const std::string masked = code[i].substr(a, b - a);
    const std::string parameter = xstyle::trim(masked);
    const std::size_t equal = masked.find('=');
    const std::string declaration = xstyle::trim(masked.substr(0, equal));

    if (parameter == "self" || parameter == "cls" || parameter == "*" || parameter == "/" || declaration.find(':') != std::string::npos) return;
    hints.missing.insert(hints.missing.begin(), declaration);
    const xstyle::check::TypeGuess type = declaration.starts_with("*") ? xstyle::check::TypeGuess{}
        : xstyle::check::python_parameter_type(code, i, declaration, equal == std::string::npos ? "" : masked.substr(equal + 1));
    if (type.type.empty()) {
        hints.unknown.insert(hints.unknown.begin(), declaration);
        return;
    }
    if (!type.certain) hints.guessed.insert(hints.guessed.begin(), declaration + " (" + type.type + ")");
    const std::string spacing = line.substr(a, masked.find_first_not_of(" \t"));
    const std::string value = equal == std::string::npos ? "" : " = " + xstyle::trim(line.substr(a + equal + 1, b - a - equal - 1));
    const std::string annotated = spacing + declaration + ": " + type.type + value;
    if (type.certain) hints.certainLine.replace(a, b - a, annotated);
    hints.guessedLine.replace(a, b - a, annotated);
}

_hot static void report_hints_(const xstyle::SourceFile& file, const std::size_t i, const std::smatch& match, const TypeHints& hints, xstyle::check::Issues& issues)
{
    const std::vector<std::string>& lines = file.getLines();
    const std::string name = match[1].str();

    if (hints.missing.empty()) return;
    std::string message = "No type hint for: " + xstyle::join(hints.missing, ", ") + " (" + name + ")";
    if (!hints.guessed.empty()) message += ", guessed: " + xstyle::join(hints.guessed, ", ");
    if (!hints.unknown.empty() && hints.unknown.size() < hints.missing.size()) message += ", by hand: " + xstyle::join(hints.unknown, ", ");
    const std::size_t column = xstyle::start_of(match, 1);
    if (hints.certainLine != lines[i]) {
        issues.add(file, i, column, "PY-TYPE-HINTS", message, "", xstyle::check::replace_line(i, hints.certainLine));
    } else if (hints.guessedLine != lines[i]) {
        xstyle::Fix fix = xstyle::check::replace_line(i, hints.guessedLine);
        fix.dangerous = true;
        issues.add(file, i, column, "PY-TYPE-HINTS", message, "", fix);
    } else {
        issues.add(file, i, column, "PY-TYPE-HINTS", message, "def " + name + "(param: type) -> type:");
    }
}

// Type hints: the certain ones are [auto-fix], the guessed ones [danger-fix], the others by hand
_hot static void type_hints_(const xstyle::SourceFile& file, const std::size_t i, const bool future, xstyle::check::Issues& issues)
{
    static const std::regex definition(R"(^\s*(?:async\s+)?def\s+(\w+)\s*\((.*)\)\s*(->\s*[^:]+)?:)");
    const std::vector<std::string>& code = file.getCode();
    std::smatch match;

    if (!std::regex_search(code[i], match, definition)) return;
    const std::size_t open = xstyle::start_of(match, 2);
    const std::size_t close = open + xstyle::length_of(match, 2); // index of ')'
    std::vector<std::pair<std::size_t, std::size_t>> spans = xstyle::split_top(std::string_view(code[i]).substr(0, close), open); // parameters <start, end>
    std::erase_if(spans, [&](const std::pair<std::size_t, std::size_t>& span) {return xstyle::is_blank(code[i].substr(span.first, span.second - span.first));});
    TypeHints hints{{}, {}, {}, file.getLines()[i], file.getLines()[i]};
    if (!match[3].matched && match[1].str() != "__init__") return_hint_(code, i, match, close, future, hints);
    for (std::size_t p = spans.size(); p > 0; --p)
        parameter_hint_(file, i, spans[p - 1].first, spans[p - 1].second, hints);
    report_hints_(file, i, match, hints, issues);
}

// open() of a text file without encoding (the mode is read on the real line, the code is masked)
_hot static void open_encoding_(const xstyle::SourceFile& file, const std::size_t i, xstyle::check::Issues& issues)
{
    static const std::regex openCall(R"((?:^|[^\w.])open\s*\()");
    static const std::regex binaryMode(R"(['"][rwax+]*b[rwax+]*['"])");
    const std::string& line = file.getLines()[i];
    const std::string& code = file.getCode()[i];

    for (std::sregex_iterator it(code.begin(), code.end(), openCall); it != std::sregex_iterator(); ++it) {
        // Arguments up to the matching parenthesis (open(os.path.join(a, b), "w", encoding="utf-8"))
        const std::size_t start = xstyle::end_of(*it);
        std::size_t end = start;
        for (int depth = 1; end < code.size() && depth > 0; ++end)
            depth += code[end] == '(' ? 1 : code[end] == ')' ? -1 : 0;
        const std::string arguments = line.substr(start, end - start);
        if (arguments.find("encoding") != std::string::npos || std::regex_search(arguments, binaryMode)) continue;
        // Behavior change for the files that are not UTF-8 (the locale encoding was used): --force
        if (end == start + 1 || code[end - 1] != ')') {
            issues.add(file, i, start, "PY-OPEN-ENCODING", "Text file opened without encoding", "open(..., encoding=\"utf-8\")");
            continue;
        }
        xstyle::Fix fix = xstyle::check::replace_line(i, line.substr(0, end - 1) + ", encoding=\"utf-8\"" + line.substr(end - 1));
        fix.unsafe = true;
        issues.add(file, i, start, "PY-OPEN-ENCODING", "Text file opened without encoding", "", fix);
    }
}

/* checks */
_hot void xstyle::check::python(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex wildcard(R"(^\s*from\s+\S+\s+import\s+\*)");
    static const std::regex bareExcept(R"(^\s*except\s*:)");
    static const std::regex printError(R"(\bprint\s*\(.*\bfile\s*=\s*(?:sys\.)?stderr)");
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<std::string>& code = file.getCode();
    const bool future = std::any_of(code.begin(), code.end(), [](const std::string& line) {return line.find("from __future__ import annotations") != std::string::npos;});

    for (std::size_t i = 0; i < code.size(); ++i) {
        std::smatch match;
        if (std::regex_search(code[i], match, wildcard))
            issues.add(file, i, 0, "PY-WILDCARD-IMPORT", "Wildcard import", "from module import name # Used for ...");
        if (std::regex_search(code[i], match, bareExcept))
            issues.add(file, i, 0, "PY-BARE-EXCEPT", "Bare except: catches everything (KeyboardInterrupt, SystemExit...)",
                "except <ExpectedError> as e: (with an explicit message on stderr)");
        if (std::regex_search(code[i], match, printError)) {
            const std::size_t column = xstyle::start_of(match);
            const std::string fixed = stderr_write_(code[i], lines[i], column);
            if (fixed.empty())
                issues.add(file, i, column, "PY-PRINT-ERROR", "Error printed with print(file=stderr)", "stderr.write(f\"...\\n\") then exit(<code>)");
            else
                issues.add(file, i, column, "PY-PRINT-ERROR", "Error printed with print(file=stderr)", "", xstyle::check::replace_line(i, fixed));
        }
        type_hints_(file, i, future, issues);
        open_encoding_(file, i, issues);
    }
}
