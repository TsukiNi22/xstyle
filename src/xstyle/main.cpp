/**************************************************************\
Edition:
##  @date 06/10/2026 by @author Tsukini

File Name:
##  @file main.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#ifdef _WIN32
    #include <windows.h> // SetConsoleOutputCP (before libutils: its _unused macro clashes)
#endif
#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/cli/Core.hpp"
#include "xstyle/Tools.hpp"
#include <algorithm>
#include <exception>
#include <iostream>
#include <string>

_cold static bool rtk_mode(const int argc, char* argv[])
{
    // --rtk / XSTYLE_RTK=1: errors on one plain line too (the parser may fail before the options exist)
    return std::any_of(argv, argv + argc, [](const char* arg) {return std::string(arg) == "--rtk";}) || xstyle::env_flag("XSTYLE_RTK");
}

_cold int main(int argc, char* argv[])
{
    #ifdef _WIN32
        SetConsoleOutputCP(CP_UTF8); // the reports hold non-ASCII marks
    #endif

    // Init core class ...
    xstyle::Core core;

    try {
        // Call to the main endpoint
        core.init(argc, argv);
        core.run();
    } catch (const utils::exception::IException& e) { // Custom error
        if (e.isNone() && e.getCode() == utils::exception::InternalCode::Exit) return OK; // Exit - no error
        if (rtk_mode(argc, argv)) std::cerr << "xstyle: error: " << e.what() << ": " << e.info() << std::endl; // one plain line
        else std::cerr << e.formated() << std::endl;
        return KO;
    } catch (const std::exception& e) { // Standard error
        std::cerr << e.what() << std::endl;
        return KO;
    }

    return core.exit();
}
