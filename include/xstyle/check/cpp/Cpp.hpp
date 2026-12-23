/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Cpp.hpp

File Description:
##  Internal types and functions of the C++ checks
\**************************************************************/

#ifndef CPP_H
    #define CPP_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>   // _hot
    #include "../Checks.hpp"     // xstyle::check::Issues, xstyle::SourceFile, xstyle::ProjectInfo
    #include <string>            // std::string

namespace xstyle::check::cxx { // namespace start

//----------------------------------------------------------------//
/* PROTOTYPE */

/* usage */
_hot void usage_(const xstyle::SourceFile& file, xstyle::check::Issues& issues);
_hot void names_(const xstyle::SourceFile& file, xstyle::check::Issues& issues);

/* layout */
_hot void braces_(const xstyle::SourceFile& file, xstyle::check::Issues& issues);
_hot void spacing_(const xstyle::SourceFile& file, xstyle::check::Issues& issues);
_hot void namespaces_(const xstyle::SourceFile& file, xstyle::check::Issues& issues);

/* preprocessor */
_hot void header_(const xstyle::SourceFile& file, xstyle::check::Issues& issues);
_hot void guard_(const xstyle::SourceFile& file, xstyle::check::Issues& issues);
_hot void preprocessor_(const xstyle::SourceFile& file, xstyle::check::Issues& issues);
_hot void includes_(const xstyle::SourceFile& file, const xstyle::ProjectInfo& project, xstyle::check::Issues& issues);

/* functions */
_hot void functions_(const xstyle::SourceFile& file, const xstyle::ProjectInfo& project, xstyle::check::Issues& issues);
_hot void casts_(const xstyle::SourceFile& file, xstyle::check::Issues& issues);
_hot void returns_(const xstyle::SourceFile& file, const xstyle::ProjectInfo& project, xstyle::check::Issues& issues);

/* classes */
_hot void classes_(const xstyle::SourceFile& file, xstyle::check::Issues& issues);
_hot void doxygen_(const xstyle::SourceFile& file, xstyle::check::Issues& issues);
_hot void oneliners_(const xstyle::SourceFile& file, xstyle::check::Issues& issues);

/* cpp */
_hot std::string rstrip_(const std::string& s);
_hot std::size_t matching_(const std::string& code, const std::size_t open); // index of the matching ')' / ']' (npos if not on the line)
_hot std::string previous_word_(const std::string& code, std::size_t pos); // identifier ending right before pos (spaces skipped)
_hot std::size_t previous_code_(const xstyle::SourceFile& file, std::size_t line); // previous line with code (NO_INDEX if none)
_hot std::string guard_name_(const xstyle::SourceFile& file);

} // namespace end
#endif /* CPP_H */
