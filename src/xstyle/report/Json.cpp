/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Json.cpp

File Description:
##  JSON report
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/report/Reporter.hpp"
#include "xstyle/engine/Rules.hpp"
#include <sstream>
#include <iomanip>
#include <map>

/* tools */
_cold static std::string json_escape_(const std::string& s)
{
    std::ostringstream out;
    for (const char c: s) {
        switch (c) {
            case '"':  out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\n': out << "\\n";  break;
            case '\t': out << "\\t";  break;
            case '\r': out << "\\r";  break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) out << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c) << std::dec;
                else out << c;
                break;
        }
    }
    return out.str();
}

_cold static std::string json_location_(const xstyle::Issue& issue) // the fields an issue starts with
{
    return "\"file\": \"" + json_escape_(issue.file) + "\", \"line\": " + std::to_string(issue.line) + ", \"column\": " + std::to_string(issue.column)
        + ", \"code\": \"" + issue.code + "\"";
}

/* output */
_cold std::string xstyle::Reporter::json_(void) const
{
    std::ostringstream out;
    std::map<xstyle::Severity, std::size_t> severities;
    for (const xstyle::Issue& issue: this->_issues)
        ++severities[issue.severity];

    out << "{\n    \"root\": \"" << json_escape_(this->_project.root.string()) << "\",\n";
    out << "    \"files\": " << this->_files << ",\n";
    out << "    \"top_language\": \"" << json_escape_(this->topLanguage()) << "\",\n";
    out << "    \"libutils\": {\"installed\": " << (this->_project.libutilsInstalled ? "true" : "false") << ", \"version\": \"" << json_escape_(this->_project.libutilsVersion)
        << "\", \"used\": " << (this->_project.libutilsUsed ? "true" : "false") << ", \"rules\": " << (this->_libutils ? "true" : "false") << "},\n";
    out << "    \"summary\": {";
    for (const xstyle::Severity severity: xstyle::SEVERITIES)
        out << "\"" << xstyle::severity_name(severity) << "\": " << severities[severity] << ", ";
    out << "\"total\": " << this->_issues.size() << ", \"fixed\": " << this->_fixes.size() << ", \"ignored\": " << this->_ignored.size() << ", \"ignore_comments_added\": " << this->_added.size() << "},\n";
    out << "    \"issues\": [";
    for (std::size_t i = 0; i < this->_issues.size(); ++i) {
        const xstyle::Issue& issue = this->_issues[i];
        out << (i == 0 ? "\n" : ",\n") << "        {" << json_location_(issue) << ", \"severity\": \"" << xstyle::severity_name(issue.severity) << "\", \"message\": \"" << json_escape_(issue.message)
            << "\", \"source\": \"" << json_escape_(issue.source) << "\", \"suggestion\": \"" << json_escape_(issue.suggestion) << "\", \"fixable\": " << (issue.mode == xstyle::FixMode::Auto ? "true" : "false")
            << ", \"fix\": \"" << (issue.mode == xstyle::FixMode::Manual ? "manual" : std::string(xstyle::fix_mode_name(issue.mode))) << "\"}";
    }
    out << (this->_issues.empty() ? "]" : "\n    ]") << ",\n    \"mandatory\": [";
    for (std::size_t i = 0; i < this->_mandatory.size(); ++i) {
        const xstyle::Issue& issue = this->_mandatory[i];
        out << (i == 0 ? "" : ", ") << "{\"code\": \"" << issue.code << "\", \"severity\": \"" << xstyle::severity_name(issue.severity) << "\", \"message\": \"" << json_escape_(issue.message)
            << "\", \"link\": \"" << json_escape_(issue.link) << "\", \"hint\": \"" << json_escape_(issue.suggestion) << "\", \"fix\": \"force\"}";
    }
    out << "],\n    \"ignored\": [";
    for (std::size_t i = 0; i < this->_ignored.size(); ++i) {
        const xstyle::Issue& issue = this->_ignored[i];
        out << (i == 0 ? "\n" : ",\n") << "        {" << json_location_(issue) << ", \"by\": \"" << issue.ignoredBy << "\"}";
    }
    out << (this->_ignored.empty() ? "]" : "\n    ]") << "\n}\n";
    return out.str();
}
