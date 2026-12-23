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

/* checks */
_hot void xstyle::check::python(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex wildcard(R"(^\s*from\s+\S+\s+import\s+\*)");
    static const std::regex bareExcept(R"(^\s*except\s*:)");
    static const std::regex definition(R"(^\s*(?:async\s+)?def\s+(\w+)\s*\((.*)\)\s*(->\s*[^:]+)?:)");
    static const std::regex printError(R"(\bprint\s*\(.*\bfile\s*=\s*(?:sys\.)?stderr)");
    static const std::regex openCall(R"((?:^|[^\w.])open\s*\()");
    static const std::regex binaryMode(R"(['"][rwax+]*b[rwax+]*['"])");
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
            const std::size_t column = static_cast<std::size_t>(match.position(0));
            const std::string fixed = stderr_write_(code[i], lines[i], column);
            if (fixed.empty())
                issues.add(file, i, column, "PY-PRINT-ERROR", "Error printed with print(file=stderr)", "stderr.write(f\"...\\n\") then exit(<code>)");
            else
                issues.add(file, i, column, "PY-PRINT-ERROR", "Error printed with print(file=stderr)", "", xstyle::check::replace_line(i, fixed));
        }

        // Type hints: the certain ones are [auto-fix], the guessed ones [danger-fix], the others by hand
        if (std::regex_search(code[i], match, definition)) {
            const std::string name = match[1].str();
            const std::size_t open = static_cast<std::size_t>(match.position(2));
            const std::size_t close = open + static_cast<std::size_t>(match.length(2)); // index of ')'
            std::vector<std::pair<std::size_t, std::size_t>> spans = xstyle::split_top(std::string_view(code[i]).substr(0, close), open); // parameters <start, end>
            std::erase_if(spans, [&](const std::pair<std::size_t, std::size_t>& span) {return xstyle::is_blank(code[i].substr(span.first, span.second - span.first));});
            std::vector<std::string> missing;
            std::vector<std::string> guessed;
            std::vector<std::string> unknown;
            std::string certainLine = lines[i]; // only the certain hints
            std::string guessedLine = lines[i]; // certain + guessed hints
            if (!match[3].matched && name != "__init__") {
                const std::string inlineBody = code[i].substr(static_cast<std::size_t>(match.position(0) + match.length(0)));
                const xstyle::check::TypeGuess type = xstyle::check::python_return_type(code, i, inlineBody, future);
                missing.push_back("return");
                if (type.type.empty()) unknown.push_back("return");
                else if (!type.certain) guessed.push_back("return (" + type.type + ")");
                if (type.certain) certainLine.insert(close + 1, " -> " + type.type);
                if (!type.type.empty()) guessedLine.insert(close + 1, " -> " + type.type);
            }
            for (std::size_t p = spans.size(); p > 0; --p) {
                const auto &[a, b] = spans[p - 1];
                const std::string masked = code[i].substr(a, b - a);
                const std::string parameter = xstyle::trim(masked);
                const std::size_t equal = masked.find('=');
                const std::string declaration = xstyle::trim(masked.substr(0, equal));
                if (parameter == "self" || parameter == "cls" || parameter == "*" || parameter == "/" || declaration.find(':') != std::string::npos) continue;
                missing.insert(missing.begin(), declaration);
                const xstyle::check::TypeGuess type = declaration.starts_with("*") ? xstyle::check::TypeGuess{}
                    : xstyle::check::python_parameter_type(code, i, declaration, equal == std::string::npos ? "" : masked.substr(equal + 1));
                if (type.type.empty()) {
                    unknown.insert(unknown.begin(), declaration);
                    continue;
                }
                if (!type.certain) guessed.insert(guessed.begin(), declaration + " (" + type.type + ")");
                const std::string spacing = lines[i].substr(a, masked.find_first_not_of(" \t"));
                const std::string value = equal == std::string::npos ? "" : " = " + xstyle::trim(lines[i].substr(a + equal + 1, b - a - equal - 1));
                const std::string annotated = spacing + declaration + ": " + type.type + value;
                if (type.certain) certainLine.replace(a, b - a, annotated);
                guessedLine.replace(a, b - a, annotated);
            }
            if (!missing.empty()) {
                std::string message = "No type hint for: " + xstyle::join(missing, ", ") + " (" + name + ")";
                if (!guessed.empty()) message += ", guessed: " + xstyle::join(guessed, ", ");
                if (!unknown.empty() && unknown.size() < missing.size()) message += ", by hand: " + xstyle::join(unknown, ", ");
                const std::size_t column = static_cast<std::size_t>(match.position(1));
                if (certainLine != lines[i]) {
                    issues.add(file, i, column, "PY-TYPE-HINTS", message, "", xstyle::check::replace_line(i, certainLine));
                } else if (guessedLine != lines[i]) {
                    xstyle::Fix fix = xstyle::check::replace_line(i, guessedLine);
                    fix.dangerous = true;
                    issues.add(file, i, column, "PY-TYPE-HINTS", message, "", fix);
                } else {
                    issues.add(file, i, column, "PY-TYPE-HINTS", message, "def " + name + "(param: type) -> type:");
                }
            }
        }

        // open() of a text file without encoding (the mode is read on the real line, the code is masked)
        for (std::sregex_iterator it(code[i].begin(), code[i].end(), openCall); it != std::sregex_iterator(); ++it) {
            // Arguments up to the matching parenthesis (open(os.path.join(a, b), "w", encoding="utf-8"))
            const std::size_t start = static_cast<std::size_t>(it->position(0) + it->length(0));
            std::size_t end = start;
            for (int depth = 1; end < code[i].size() && depth > 0; ++end)
                depth += code[i][end] == '(' ? 1 : code[i][end] == ')' ? -1 : 0;
            const std::string arguments = lines[i].substr(start, end - start);
            if (arguments.find("encoding") != std::string::npos || std::regex_search(arguments, binaryMode)) continue;
            // Behavior change for the files that are not UTF-8 (the locale encoding was used): --force
            if (end == start + 1 || code[i][end - 1] != ')') {
                issues.add(file, i, start, "PY-OPEN-ENCODING", "Text file opened without encoding", "open(..., encoding=\"utf-8\")");
                continue;
            }
            xstyle::Fix fix = xstyle::check::replace_line(i, lines[i].substr(0, end - 1) + ", encoding=\"utf-8\"" + lines[i].substr(end - 1));
            fix.unsafe = true;
            issues.add(file, i, start, "PY-OPEN-ENCODING", "Text file opened without encoding", "", fix);
        }
    }
}
