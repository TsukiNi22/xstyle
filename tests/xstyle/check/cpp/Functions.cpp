/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Functions.cpp

File Description:
##  Unit tests of the C++ checks on functions
\**************************************************************/

#include "xstyle/source/SourceFile.hpp"
#include "xstyle/check/Checks.hpp"
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <string>

/* tools */
static std::vector<std::size_t> this_lines_(const std::string& content) // 1-based lines reported by CPP-THIS
{
    const std::filesystem::path path = std::filesystem::path(testing::TempDir()) / "xstyle_this.cpp";
    std::ofstream(path) << content;
    const xstyle::SourceFile file(path, "xstyle_this.cpp", xstyle::Language::Cpp);
    xstyle::check::Issues issues;
    std::vector<std::size_t> lines;

    xstyle::check::cpp(file, xstyle::ProjectInfo{}, issues);
    for (const xstyle::Issue& issue: issues)
        if (issue.code == "CPP-THIS") lines.push_back(issue.line);
    std::filesystem::remove(path);
    return lines;
}

/* this-> */
TEST(CppFunctions, QualifiedReturnTypeIsNotAMember)
{
    EXPECT_TRUE(this_lines_("std::string outer_(void)\n{\n    return inner_();\n}\n").empty());
}

TEST(CppFunctions, OutOfLineMemberNeedsThis)
{
    EXPECT_EQ(this_lines_("void Foo::run(void)\n{\n    step_();\n}\n"), std::vector<std::size_t>{3});
    EXPECT_EQ(this_lines_("std::string a::Foo::operator()(void)\n{\n    return step_();\n}\n"), std::vector<std::size_t>{3});
}

TEST(CppFunctions, QtSlotNamesAreNotMembers)
{
    EXPECT_TRUE(this_lines_("void Foo::run(void)\n{\n    connect(this, SIGNAL(done_()), this, SLOT(onDone_(int)));\n}\n").empty());
}
