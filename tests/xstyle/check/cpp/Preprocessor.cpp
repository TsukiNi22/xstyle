/**************************************************************\
Edition:
##  @date 24/12/2026 by @author Tsukini

File Name:
##  @file Preprocessor.cpp

File Description:
##  Unit tests of the C++ checks on the preprocessor (order of the includes)
\**************************************************************/

#include "xstyle/source/SourceFile.hpp"
#include "xstyle/check/Checks.hpp"
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

/* tools */
static std::vector<std::string> ordered_(const std::string& content) // the lines CPP-INCLUDE-ORDER writes, empty = in order
{
    const std::filesystem::path path = std::filesystem::path(testing::TempDir())
        / (std::string(testing::UnitTest::GetInstance()->current_test_info()->name()) + "_include.cpp"); // one per test: ctest runs them in parallel
    std::ofstream(path) << content;
    const xstyle::SourceFile file(path, "include.cpp", xstyle::Language::Cpp);
    xstyle::check::Issues issues;
    std::vector<std::string> lines;

    xstyle::check::cpp(file, xstyle::ProjectInfo{}, issues);
    for (const xstyle::Issue& issue: issues)
        if (issue.code == "CPP-INCLUDE-ORDER" && issue.fix) lines = issue.fix->lines;
    std::filesystem::remove(path);
    return lines;
}

/* Windows headers */
TEST(CppIncludes, WindowsHeaderBeforeThePersonalLibsStays)
{
    EXPECT_TRUE(ordered_("#include <windows.h>\n#define _Attribute\n#include <utils/utils.hpp>\n#include <shellapi.h>\n#include <string>\n").empty());
}

TEST(CppIncludes, WindowsHeadersKeepTheirOrder)
{
    EXPECT_TRUE(ordered_("#include <winsock2.h>\n#include <windows.h>\n#include <shellapi.h>\n").empty());
}

TEST(CppIncludes, WindowsHeaderStaysAheadOfTheOthers)
{
    const std::vector<std::string> expected = {"#include <windows.h>", "#include <tlhelp32.h>", "#include <string>"};

    EXPECT_EQ(ordered_("#include <windows.h>\n#include <string>\n#include <tlhelp32.h>\n"), expected);
}
