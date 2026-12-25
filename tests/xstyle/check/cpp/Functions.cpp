/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Functions.cpp

File Description:
##  Unit tests of the C++ checks on functions
\**************************************************************/

#include "xstyle/source/SourceFile.hpp"
#include "xstyle/project/Project.hpp"
#include "xstyle/check/Checks.hpp"
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <string>

/* temporary files */
static std::filesystem::path temp_file_(const std::string& name) // one per test: ctest runs them in parallel
{
    return std::filesystem::path(testing::TempDir()) / (std::string(testing::UnitTest::GetInstance()->current_test_info()->name()) + "_" + name);
}

/* tools */
static std::vector<std::size_t> this_lines_(const std::string& content) // 1-based lines reported by CPP-THIS
{
    const std::filesystem::path path = temp_file_("xstyle_this.cpp");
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

TEST(CppFunctions, OutOfLineStaticMemberHasNoThis)
{
    const std::string declared = "class Foo {\n    static void stat_(void);\n    static int twice(int value);\n    static inline int _count = 0;\n};\n";

    EXPECT_TRUE(this_lines_(declared + "void Foo::stat_(void)\n{\n    _count = 1;\n    help_();\n}\n").empty());
    EXPECT_TRUE(this_lines_(declared + "int a::Foo::twice(int value)\n{\n    return _count + value;\n}\n").empty());
}

TEST(CppFunctions, StaticMemberDeclaredInAHeaderHasNoThis)
{
    const std::filesystem::path path = temp_file_("xstyle_static.cpp");
    std::ofstream(path) << "void Foo::stat(void)\n{\n    step_();\n}\n";
    const xstyle::SourceFile file(path, "xstyle_static.cpp", xstyle::Language::Cpp);
    xstyle::ProjectInfo project;
    project.staticMethods = {"Foo::stat"};
    xstyle::check::Issues issues;

    xstyle::check::cpp(file, project, issues);
    for (const xstyle::Issue& issue: issues)
        EXPECT_NE(issue.code, "CPP-THIS");
    std::filesystem::remove(path);
}

TEST(CppFunctions, StaticMemberOfAHardDeclarationHasNoThis)
{
    const std::string body = "void Foo::stat(void)\n{\n    _count = 1;\n}\n";

    // A parenthesis in the template list, alignas or the base list: still a class
    for (const std::string head: {"template <typename T, int N = sizeof(T)>\nclass Foo", "class alignas(64) Foo", "class Foo : public Base<sizeof(int)>"})
        EXPECT_TRUE(this_lines_(head + " {\n    static void stat(void);\n};\n" + body).empty()) << head;
    // A declaration cut in lines, or with parentheses between static and the name
    for (const std::string declaration: {"static constexpr auto\n    stat(void);", "static _deprecated(\"old\") void stat(void);", "static std::function<void(int)> stat(void);"}) {
        const std::filesystem::path path = temp_file_("xstyle_hard.hpp");
        std::ofstream(path) << "class Foo {\n    " << declaration << "\n};\n";
        const xstyle::SourceFile file(path, "xstyle_hard.hpp", xstyle::Language::Cpp);
        xstyle::ProjectInfo project;
        xstyle::scan_scopes(file, project);
        EXPECT_TRUE(project.staticMethods.contains("Foo::stat")) << declaration;
        std::filesystem::remove(path);
    }
}

TEST(CppFunctions, FriendAndFreeFunctionsHaveNoThis)
{
    EXPECT_TRUE(this_lines_("class Foo {\n    friend void peek(Foo& f)\n    {\n        f._value = _global;\n    }\n};\n").empty());
    EXPECT_TRUE(this_lines_("int once(int _value)\n{\n    return _value;\n}\n").empty());
    EXPECT_TRUE(this_lines_("namespace app {\n    int twice(int value);\n}\nint app::twice(int _value)\n{\n    return _value;\n}\n").empty());
}

TEST(CppFunctions, ConversionOperatorNeedsThis)
{
    EXPECT_EQ(this_lines_("Foo::operator bool(void) const\n{\n    return _ok;\n}\n"), std::vector<std::size_t>{3});
}

TEST(CppFunctions, ConstructorAfterABraceInitNeedsThis)
{
    EXPECT_EQ(this_lines_("Foo::Foo(void)\n: _a{1}\n{\n    _b = 2;\n}\n"), std::vector<std::size_t>{4});
}

/* single statement */
static std::size_t single_statements_(const std::string& content) // count of CPP-SINGLE-STATEMENT
{
    const std::filesystem::path path = temp_file_("xstyle_single.cpp");
    std::ofstream(path) << content;
    const xstyle::SourceFile file(path, "xstyle_single.cpp", xstyle::Language::Cpp);
    xstyle::check::Issues issues;
    std::size_t count = 0;

    xstyle::check::cpp(file, xstyle::ProjectInfo{}, issues);
    for (const xstyle::Issue& issue: issues)
        if (issue.code == "CPP-SINGLE-STATEMENT") ++count;
    std::filesystem::remove(path);
    return count;
}

TEST(CppFunctions, HelperOfAHeaderIsNotAMember)
{
    const std::filesystem::path path = temp_file_("xstyle_helper.cpp");
    std::ofstream(path) << "void Foo::run(void)\n{\n    helper_();\n}\n";
    const xstyle::SourceFile file(path, "xstyle_helper.cpp", xstyle::Language::Cpp);
    xstyle::ProjectInfo project;
    project.helpers = {"helper_"};
    xstyle::check::Issues issues;

    xstyle::check::cpp(file, project, issues);
    for (const xstyle::Issue& issue: issues)
        EXPECT_NE(issue.code, "CPP-THIS");
    std::filesystem::remove(path);
}

TEST(CppFunctions, FreeFunctionWithQualifiedTypesStaysInTheCpp)
{
    EXPECT_EQ(single_statements_("namespace {\n\nstd::string outer(const std::string& text)\n{\n    return inner(text);\n}\n\n}\n"), 0u);
    EXPECT_EQ(single_statements_("std::function<void(void)> make(void)\n{\n    return {};\n}\n"), 0u);
    EXPECT_EQ(single_statements_("std::string a::Foo::get(void) const\n{\n    return this->_text;\n}\n"), 1u);
    EXPECT_EQ(single_statements_("bool Foo::operator==(const Foo& other) const\n{\n    return this->_id == other._id;\n}\n"), 1u);
}

TEST(CppFunctions, QtSlotNamesAreNotMembers)
{
    EXPECT_TRUE(this_lines_("void Foo::run(void)\n{\n    connect(this, SIGNAL(done_()), this, SLOT(onDone_(int)));\n}\n").empty());
}
