/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Comments.cpp

File Description:
##  Unit tests of the class blocks check
\**************************************************************/

#include "xstyle/source/SourceFile.hpp"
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
static std::vector<std::size_t> block_lines_(const std::string& members) // 1-based lines reported by CPP-CLASS-BLOCK
{
    const std::filesystem::path path = temp_file_("xstyle_blocks.hpp");
    std::ofstream(path) << "class Foo {\n    public:\n        // ----------- Destructor --------- //\n        ~Foo() = default;\n\n" << members << "};\n";
    const xstyle::SourceFile file(path, "xstyle_blocks.hpp", xstyle::Language::Cpp);
    xstyle::check::Issues issues;
    std::vector<std::size_t> lines;

    xstyle::check::comments(file, issues);
    for (const xstyle::Issue& issue: issues)
        if (issue.code == "CPP-CLASS-BLOCK") lines.push_back(issue.line);
    std::filesystem::remove(path);
    return lines;
}

/* Qt sections */
TEST(CppClassBlocks, SignalsAreFree)
{
    EXPECT_TRUE(block_lines_("    signals:\n        void dropped(int value);\n").empty());
    EXPECT_TRUE(block_lines_("    Q_SIGNALS:\n        void dropped(int value);\n").empty());
}

TEST(CppClassBlocks, QtMacroDoesNotSwallowTheMarker)
{
    EXPECT_TRUE(block_lines_("    Q_OBJECT\n    public:\n        // ---------- Pre-Function -------- //\n        void apply(void);\n        void stop(void);\n").empty());
}

TEST(CppClassBlocks, EmptyBraceDefaultArgumentKeepsTheBody)
{
    EXPECT_TRUE(block_lines_("    public:\n        // ------------ Function ---------- //\n        void warn(const Data& data = {}) {(void)data;};\n").empty());
}

TEST(CppClassBlocks, SlotsStartTheirOwnBlocks)
{
    EXPECT_EQ(block_lines_("    public slots:\n        void apply(void);\n"), std::vector<std::size_t>{7});
}
