/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file shell.cpp

File Description:
##  Shell checks: shebang, strict mode, [[ ]] tests
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/Checks.hpp"
#include "xstyle/Tools.hpp"
#include <regex>

/* tools */
_hot static std::string bracket_tests_(const std::string& code, const std::string& line, bool& unsafe) // [ ] -> [[ ]] (empty: nothing converted)
{
    static const std::regex comparison(R"((?:^|\s)(?:==?|!=)\s+(\S+))");
    static const std::string before = " \t;&|(!";
    static const std::string after = " \t;&|)";
    std::vector<std::pair<std::size_t, std::size_t>> tests; // <[, ]>

    for (std::size_t j = 0; j + 1 < code.size(); ++j) {
        if (code[j] != '[' || !xstyle::is_space(code[j + 1]) || (j > 0 && before.find(code[j - 1]) == std::string::npos)) continue;
        std::size_t k = j + 2;
        while (k < code.size() && !(code[k] == ']' && xstyle::is_space(code[k - 1]) && (k + 1 == code.size() || after.find(code[k + 1]) != std::string::npos))) ++k;
        if (k >= code.size()) return ""; // continued on the next line: by hand
        const std::string inner = code.substr(j + 1, k - j - 1);
        // -a / -o and unquoted glob patterns don't mean the same thing in [[ ]]
        if (inner.find(" -a ") != std::string::npos || inner.find(" -o ") != std::string::npos) unsafe = true;
        for (std::sregex_iterator it(inner.begin(), inner.end(), comparison); it != std::sregex_iterator(); ++it) {
            const std::size_t pos = j + 1 + static_cast<std::size_t>(it->position(1));
            const std::string right = line.substr(pos, static_cast<std::size_t>(it->length(1)));
            if (right[0] != '"' && right[0] != '\'' && right.find_first_of("*?[") != std::string::npos) unsafe = true;
        }
        tests.push_back({j, k});
        j = k;
    }
    if (tests.empty()) return "";
    std::string fixed = line;
    for (std::size_t t = tests.size(); t > 0; --t) {
        const auto &[open, close] = tests[t - 1];
        std::string inner = fixed.substr(open + 1, close - open - 1);
        for (std::size_t pos = inner.find("\\<"); pos != std::string::npos; pos = inner.find("\\<", pos)) inner.erase(pos, 1);
        for (std::size_t pos = inner.find("\\>"); pos != std::string::npos; pos = inner.find("\\>", pos)) inner.erase(pos, 1);
        fixed.replace(open, close - open + 1, "[[" + inner + "]]");
    }
    return fixed;
}

/* checks */
_hot void xstyle::check::shell(const xstyle::SourceFile& file, xstyle::check::Issues& issues)
{
    static const std::regex strict(R"(\bset\s+-[a-z]*e[a-z]*u?[a-z]*o\s+pipefail|\bset\s+-euo\s+pipefail|\bset\s+-o\s+pipefail)");
    static const std::regex singleTest(R"((?:^|[\s;&|(!])\[\s|(?:^|[;&|!]\s*|\b(?:if|while|until|then|do)\s+)test\s+-?\w)");
    const std::vector<std::string>& lines = file.getLines();
    const std::vector<std::string>& code = file.getCode();
    if (lines.empty()) return;

    // Shebang and strict mode
    const bool shebang = lines[0].starts_with("#!");
    const bool bash = shebang && lines[0].find("bash") != std::string::npos;
    if (!shebang)
        issues.add(file, 0, 0, "SH-SHEBANG", "Script without shebang", "#!/bin/bash");
    bool isStrict = false;
    for (const std::string& line: code)
        if (std::regex_search(line, strict)) isStrict = true;
    if (bash && !isStrict) {
        // After the shebang and the comments right under it (can make the script stop where it went on: --force)
        std::size_t at = 1;
        while (at < lines.size() && lines[at].starts_with("#")) ++at;
        std::vector<std::string> inserted = {"set -euo pipefail"};
        if (at > 1) inserted.insert(inserted.begin(), "");
        if (at < lines.size() && !xstyle::is_blank(lines[at])) inserted.push_back("");
        xstyle::Fix fix = xstyle::check::replace_lines(at, 0, inserted);
        fix.unsafe = true;
        issues.add(file, 0, 0, "SH-STRICT", "Bash script without strict mode",
            "set -euo pipefail after the shebang (--force: a failing command / unset variable will then stop the script)", fix);
    }

    // [ ] tests in bash
    if (!bash) return;
    for (std::size_t i = 1; i < code.size(); ++i) {
        std::smatch match;
        if (!std::regex_search(code[i], match, singleTest)) continue;
        const std::size_t column = static_cast<std::size_t>(match.position(0)) + (code[i][static_cast<std::size_t>(match.position(0))] == '[' || code[i][static_cast<std::size_t>(match.position(0))] == 't' ? 0 : 1);
        bool unsafe = false;
        const std::string fixed = bracket_tests_(code[i], lines[i], unsafe);
        if (fixed.empty()) {
            issues.add(file, i, column, "SH-TEST", "[ ] / test in a bash script", "[[ ... ]] (and (( a > b )) for the numbers)");
            continue;
        }
        xstyle::Fix fix = xstyle::check::replace_line(i, fixed);
        fix.unsafe = unsafe; // -a / -o or an unquoted pattern: the meaning can change
        issues.add(file, i, column, "SH-TEST", "[ ] / test in a bash script", "", fix);
    }
}
