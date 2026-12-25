cmake_minimum_required(VERSION 3.20)
set(TARGET xstyle)
if(NOT CMAKE_TOOLCHAIN_FILE AND NOT DEFINED CMAKE_CXX_COMPILER)
    set(CMAKE_CXX_COMPILER clang++) # A toolchain (ex: cmake/toolchain/mingw-w64.cmake) or -DCMAKE_CXX_COMPILER wins
endif()
project(${TARGET} VERSION 1.7.5 LANGUAGES CXX)

# =========================
# Options
# =========================
# Project kind: defaults of the package content options below (each one can still be forced with -D...=ON/OFF)
#   binary      -> XSTYLE_PACKAGE_BIN=ON  XSTYLE_PACKAGE_LIB=OFF XSTYLE_PACKAGE_DEV=OFF (executable only)
#   library     -> XSTYLE_PACKAGE_BIN=OFF XSTYLE_PACKAGE_LIB=ON  XSTYLE_PACKAGE_DEV=ON  (.a / .so + headers + CMake config)
#   header-only -> XSTYLE_PACKAGE_BIN=OFF XSTYLE_PACKAGE_LIB=OFF XSTYLE_PACKAGE_DEV=ON  (headers + CMake config only)
# A binary can also ship its library and its headers: -DXSTYLE_PACKAGE_LIB=ON -DXSTYLE_PACKAGE_DEV=ON
set(XSTYLE_KIND "binary" CACHE STRING "Project kind: binary, library, header-only")
set_property(CACHE XSTYLE_KIND PROPERTY STRINGS binary library header-only)
if(XSTYLE_KIND STREQUAL "binary")
    set(KIND_BIN ON)
    set(KIND_LIB OFF)
    set(KIND_DEV OFF)
elseif(XSTYLE_KIND STREQUAL "library")
    set(KIND_BIN OFF)
    set(KIND_LIB ON)
    set(KIND_DEV ON)
elseif(XSTYLE_KIND STREQUAL "header-only")
    set(KIND_BIN OFF)
    set(KIND_LIB OFF)
    set(KIND_DEV ON)
else()
    message(FATAL_ERROR "Unknown XSTYLE_KIND '${XSTYLE_KIND}' (binary, library, header-only)")
endif()

# Package content (what is built, installed and packaged)
option(XSTYLE_PACKAGE_BIN "Build and package the executable (xstyle-op / -db / -as)" ${KIND_BIN})
option(XSTYLE_PACKAGE_LIB "Build and package the library (lib<name>-op / -db / -as)" ${KIND_LIB})
option(XSTYLE_PACKAGE_DEV "Package the public headers and the CMake config (lib<name>-dev)" ${KIND_DEV})
option(XSTYLE_SHARED_LIB "Shared library (.so / .dll) instead of a static one (.a)" OFF)

# Package building (set by the package_release target)
option(XSTYLE_DEV_PACKAGE "Build development package only" OFF)
option(XSTYLE_PACKAGE "Build global package" OFF)
option(XSTYLE_STABLE_RELEASE "Channel as stable release" OFF)
option(BUILD_TESTS "Build unit tests" OFF)

if(NOT XSTYLE_PACKAGE_BIN AND NOT XSTYLE_PACKAGE_LIB AND NOT XSTYLE_PACKAGE_DEV)
    message(FATAL_ERROR "Nothing to build: enable XSTYLE_PACKAGE_BIN, XSTYLE_PACKAGE_LIB or XSTYLE_PACKAGE_DEV")
endif()

# Target names: the executable keeps the project name, the library gets '_lib' only when both exist
if(XSTYLE_PACKAGE_BIN)
    set(TARGET_LIB ${TARGET}_lib)
else()
    set(TARGET_LIB ${TARGET})
endif()
string(REGEX REPLACE "^lib" "" LIB_NAME ${TARGET}) # lib<name>.a, never liblib<name>.a

# =========================
# Compilateur & Standard
# =========================
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}) # TARGET destination
set(CMAKE_POSITION_INDEPENDENT_CODE ON) # Moderne compilation -fPIE

# =========================
# Requirement
# =========================
set(LIBUTILS_VERSION 5.0.0) # Minimal libutils (its own major only: 5.x, Windows packages mingw64-libutils*)
find_package(utils ${LIBUTILS_VERSION} CONFIG REQUIRED) # Check utils dependencies existance
set(LIBX_VERSION 0.8) # Minimal libx (its app section: run_command)
find_package(libx ${LIBX_VERSION} CONFIG REQUIRED COMPONENTS app)
find_program(CCACHE_PROGRAM ccache) # Used for cache during compilation
if (CCACHE_PROGRAM)
    set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
endif()

# =========================
# Warnings
# =========================
add_compile_options(
    -W
    -Wall
    -Wextra
    -Wpedantic
    -Wunused-parameter
    -Wshadow
    -Wuninitialized
)

# =========================
# Sources
# =========================
# Executable only (never in the library)
set(SRC
    # Entry
    src/xstyle/main.cpp
)
# Shared by the executable and the library (the <name>_lib target when both exist)
set(SRC_SHARED
    # Command line
    src/xstyle/cli/Core.cpp
    src/xstyle/cli/Options.cpp
    src/xstyle/cli/Actions.cpp
    src/xstyle/cli/Information.cpp
    src/xstyle/cli/Completion.cpp

    # Project (detection, config, ignored paths, git)
    src/xstyle/project/Project.cpp
    src/xstyle/project/Config.cpp
    src/xstyle/project/Ignore.cpp
    src/xstyle/project/Git.cpp

    # Source file & tools
    src/xstyle/source/SourceFile.cpp
    src/xstyle/source/Mask.cpp
    src/xstyle/source/Scopes.cpp
    src/xstyle/Tools.cpp

    # Engine (selection, rules)
    src/xstyle/engine/Checker.cpp
    src/xstyle/engine/Directives.cpp
    src/xstyle/engine/Rules.cpp

    # Output
    src/xstyle/report/Reporter.cpp
    src/xstyle/report/Terminal.cpp
    src/xstyle/report/Markdown.cpp
    src/xstyle/report/Json.cpp
    src/xstyle/report/Rtk.cpp
    src/xstyle/generate/Header.cpp
    src/xstyle/generate/R34.cpp

    # Checks
    src/xstyle/check/generic.cpp
    src/xstyle/check/cpp/cpp.cpp
    src/xstyle/check/cpp/usage.cpp
    src/xstyle/check/cpp/layout.cpp
    src/xstyle/check/cpp/preprocessor.cpp
    src/xstyle/check/cpp/functions.cpp
    src/xstyle/check/cpp/classes.cpp
    src/xstyle/check/c.cpp
    src/xstyle/check/asm/asm.cpp
    src/xstyle/check/asm/parse.cpp
    src/xstyle/check/asm/values.cpp
    src/xstyle/check/asm/names.cpp
    src/xstyle/check/asm/layout.cpp
    src/xstyle/check/asm/data.cpp
    src/xstyle/check/asm/stack.cpp
    src/xstyle/check/asm/functions.cpp
    src/xstyle/check/libutils.cpp
    src/xstyle/check/script/python.cpp
    src/xstyle/check/script/shell.cpp
    src/xstyle/check/script/typing.cpp
    src/xstyle/check/cmake.cpp
    src/xstyle/check/comments.cpp
    src/xstyle/check/rust.cpp
    src/xstyle/check/r34.cpp
)

# Library: compiled (.a / .so), or INTERFACE when only the headers are shipped (header-only)
if(XSTYLE_PACKAGE_LIB)
    if(XSTYLE_SHARED_LIB)
        add_library(${TARGET_LIB} SHARED ${SRC_SHARED})
    else()
        add_library(${TARGET_LIB} STATIC ${SRC_SHARED})
    endif()
elseif(NOT XSTYLE_PACKAGE_BIN)
    add_library(${TARGET_LIB} INTERFACE)
endif()

# Executable: linked on the library when it exists, else built from the same sources
if(XSTYLE_PACKAGE_BIN)
    if(XSTYLE_PACKAGE_LIB)
        add_executable(${TARGET} ${SRC})
    else()
        add_executable(${TARGET} ${SRC} ${SRC_SHARED})
    endif()
endif()

# Compiled targets (modes, includes, generated font)
set(COMPILED_TARGETS "")
if(XSTYLE_PACKAGE_BIN)
    list(APPEND COMPILED_TARGETS ${TARGET})
endif()
if(XSTYLE_PACKAGE_LIB)
    list(APPEND COMPILED_TARGETS ${TARGET_LIB})
endif()

# =========================
# Special Targets
# =========================
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# Banner font of the file headers (--header), embedded in the binary
set(FONT_FILE "${CMAKE_SOURCE_DIR}/assets/fonts/ansi_shadow.flf")
file(READ ${FONT_FILE} XSTYLE_FONT)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${FONT_FILE})
file(WRITE ${CMAKE_BINARY_DIR}/generated/xstyle/Font.hpp
    "// Generated by the CMakeLists.txt of xstyle from assets/fonts/ansi_shadow.flf, do not edit\n"
    "#pragma once\n#include <string_view>\n"
    "namespace xstyle::font {inline constexpr std::string_view ANSI_SHADOW = R\"XFONT(${XSTYLE_FONT})XFONT\";}\n"
)

# =========================
# Release (build Debug, Asan & Optimized)
# =========================
# Asan: not with MinGW (Windows packages mingw64-*, built with the MinGW toolchain)
set(RELEASE_ASAN_COMMANDS "")
set(INSTALL_ASAN_COMMANDS "")
set(PACKAGE_ASAN_COMMANDS "")
if(NOT WIN32)
    list(APPEND RELEASE_ASAN_COMMANDS
        COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Asan
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --parallel
    )
    list(APPEND INSTALL_ASAN_COMMANDS
        COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Asan
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target install --parallel
    )
    list(APPEND PACKAGE_ASAN_COMMANDS
        COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Asan -DXSTYLE_DEV_PACKAGE=OFF -DXSTYLE_PACKAGE=OFF
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target package --parallel
    )
endif()

add_custom_target(release
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Debug
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --parallel
    ${RELEASE_ASAN_COMMANDS}
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Optimized
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --parallel
    COMMENT "Building the debug versions Debug & Asan (lib${LIB_NAME}_debug.a, lib${LIB_NAME}_asan.a) and the Optimized one (lib${LIB_NAME}.a; the executable at the root is the last one built), no Asan with MinGW"
    VERBATIM
)
add_custom_target(install_release
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Debug
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target install --parallel
    ${INSTALL_ASAN_COMMANDS}
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Optimized
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target install --parallel
    COMMENT "Installing the debug versions Debug & Asan and the Optimized one (the executable: Optimized only, same path), no Asan with MinGW"
    VERBATIM
)

# Packages: one build per variant (-db, -as, -op: executable and/or library), then the headers (-dev*) and the global one
set(PACKAGE_VARIANT_COMMANDS "")
set(PACKAGE_DEV_COMMANDS "")
if(COMPILED_TARGETS)
    list(APPEND PACKAGE_VARIANT_COMMANDS
        COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Debug -DXSTYLE_DEV_PACKAGE=OFF -DXSTYLE_PACKAGE=OFF
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target package --parallel
        ${PACKAGE_ASAN_COMMANDS}
        COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Optimized -DXSTYLE_DEV_PACKAGE=OFF -DXSTYLE_PACKAGE=OFF
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target package --parallel
    )
endif()
if(XSTYLE_PACKAGE_DEV)
    list(APPEND PACKAGE_DEV_COMMANDS
        COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Optimized -DXSTYLE_DEV_PACKAGE=ON -DXSTYLE_PACKAGE=OFF
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target package --parallel
    )
endif()

add_custom_target(package_release
    ${PACKAGE_VARIANT_COMMANDS}
    ${PACKAGE_DEV_COMMANDS}
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Optimized -DXSTYLE_DEV_PACKAGE=OFF -DXSTYLE_PACKAGE=ON
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target package --parallel
    COMMENT "Building the packages: the variants -db, -as, -op (executable and/or library), the headers -dev* and the global one, mingw64-* without Asan with the MinGW toolchain"
    VERBATIM
)

# =========================
# Dependencies
# =========================
# Icon, manifest (UTF-8 code page, long paths, no elevation) and version of xstyle.exe
if(WIN32 AND XSTYLE_PACKAGE_BIN)
    include(${libx_CMAKE_DIR}/XWindows.cmake)
    x_windows_resources(${TARGET} ICON packaging/windows/xstyle.ico DESCRIPTION "xstyle - coding style checker" COPYRIGHT "MIT")
endif()
foreach(target ${COMPILED_TARGETS})
    target_include_directories(${target} PRIVATE ${CMAKE_BINARY_DIR}/generated) # xstyle/Font.hpp
endforeach()
if(XSTYLE_PACKAGE_LIB)
    target_link_libraries(${TARGET_LIB} PUBLIC utils::utils PRIVATE x::app) # The users of the library need libutils too
endif()
if(XSTYLE_PACKAGE_BIN)
    if(XSTYLE_PACKAGE_LIB)
        target_link_libraries(${TARGET} PRIVATE ${TARGET_LIB})
    else()
        target_link_libraries(${TARGET} PRIVATE utils::utils x::app)
    endif()
    if(WIN32 AND NOT XSTYLE_SHARED_LIB)
        target_link_options(${TARGET} PRIVATE -static-libgcc -static-libstdc++ -static) # standalone .exe (no MinGW runtime dll)
    endif()
endif()
if(TARGET ${TARGET_LIB} AND NOT XSTYLE_PACKAGE_LIB)
    target_link_libraries(${TARGET_LIB} INTERFACE utils::utils) # header-only
endif()

# =========================
# Includes
# =========================
if(XSTYLE_PACKAGE_BIN)
    target_include_directories(${TARGET} PRIVATE include)
endif()
if(TARGET ${TARGET_LIB})
    if(XSTYLE_PACKAGE_LIB)
        set(INCLUDE_SCOPE PUBLIC)
    else()
        set(INCLUDE_SCOPE INTERFACE)
    endif()
    target_include_directories(${TARGET_LIB} ${INCLUDE_SCOPE}
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
endif()

# =========================
# Modes
# =========================
if(XSTYLE_PACKAGE_LIB)
    set_target_properties(${TARGET_LIB} PROPERTIES
        OUTPUT_NAME "${LIB_NAME}$<$<CONFIG:Debug>:_debug>$<$<CONFIG:Asan>:_asan>"
        EXPORT_NAME ${TARGET} # find_package(xstyle): xstyle::xstyle
    )
endif()

foreach(target ${COMPILED_TARGETS})
    if(WIN32)
        # MinGW: no AddressSanitizer (Asan = Debug), no PLT (not ELF)
        target_compile_options(${target} PRIVATE
            $<$<CONFIG:Debug,Asan>:-g -ggdb3>
            $<$<CONFIG:Optimized>:-O3 -ffast-math -funroll-loops -pipe -DNDEBUG>
        )
    else()
        # No -march=native: the executable and the library are distributed (packages)
        target_compile_options(${target} PRIVATE
            $<$<CONFIG:Debug>:-g -ggdb3>
            $<$<CONFIG:Asan>:-fsanitize=address -fno-omit-frame-pointer -g -ggdb3>
            $<$<CONFIG:Optimized>:-O3 -ffast-math -funroll-loops -fno-plt -pipe -DNDEBUG>
        )
        target_link_options(${target} PRIVATE
            $<$<CONFIG:Asan>:-fsanitize=address>
        )
    endif()
endforeach()

# =========================
# Installation
# =========================
if(NOT XSTYLE_PACKAGE)
include(GNUInstallDirs) # load variable used for installation
include(CMakePackageConfigHelpers)

# Executable (component bin): Optimized only, same path for every variant (packages in conflict)
if(XSTYLE_PACKAGE_BIN)
    install(TARGETS ${TARGET}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT bin
    )
endif()

# Completion of the shells (component bin), generated by "xstyle --completion <shell>" after each build
if(XSTYLE_PACKAGE_BIN AND NOT CMAKE_CROSSCOMPILING)
    set(COMPLETION_DIR ${CMAKE_BINARY_DIR}/completion)
    add_custom_command(TARGET ${TARGET} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory ${COMPLETION_DIR}
        COMMAND ${CMAKE_COMMAND} -E env ASAN_OPTIONS=detect_leaks=0 sh -c "$0 --completion bash > $1/xstyle && $0 --completion zsh > $1/_xstyle && $0 --completion fish > $1/xstyle.fish" $<TARGET_FILE:${TARGET}> ${COMPLETION_DIR}
        COMMENT "Generating the bash / zsh / fish completion of xstyle"
        VERBATIM
    )
    install(FILES ${COMPLETION_DIR}/xstyle DESTINATION ${CMAKE_INSTALL_DATADIR}/bash-completion/completions COMPONENT bin)
    install(FILES ${COMPLETION_DIR}/_xstyle DESTINATION ${CMAKE_INSTALL_DATADIR}/zsh/site-functions COMPONENT bin)
    install(FILES ${COMPLETION_DIR}/xstyle.fish DESTINATION ${CMAKE_INSTALL_DATADIR}/fish/vendor_completions.d COMPONENT bin)
endif()

# Library (component lib) and its export (component headers: find_package(xstyle CONFIG REQUIRED))
if(TARGET ${TARGET_LIB})
    install(TARGETS ${TARGET_LIB}
        EXPORT ${TARGET}Targets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT lib
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT lib
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT lib
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
endif()

if(XSTYLE_PACKAGE_DEV)
    # license
    install(
        FILES ${CMAKE_SOURCE_DIR}/LICENSE
        DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/${TARGET}
        COMPONENT headers
    )

    # header
    install(DIRECTORY include/
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        COMPONENT headers
        PATTERN "*.in" EXCLUDE
    )

    # CMake setup for find_package(xstyle CONFIG REQUIRED): only with a library target to export
    if(TARGET ${TARGET_LIB})
        set(CONFIG_INSTALL_DIR
            ${CMAKE_INSTALL_LIBDIR}/cmake/${TARGET}
        )

        install(EXPORT ${TARGET}Targets
            FILE ${TARGET}Targets.cmake
            NAMESPACE ${TARGET}::
            DESTINATION ${CONFIG_INSTALL_DIR}
        )

        # Not SECURE!!!!!!!!!! Depends on the 'CMakeFiles/Export' path (one config file per variant: -dev-db, -dev-as, -dev-op)
        # Fuck EXPORT, Fuck Export/<hash>/, Fuck!!!!!!
        set(EXPORT_PATH "CMakeFiles/Export")
        if(XSTYLE_DEV_PACKAGE)
            # main-headers
            file(GLOB_RECURSE XSTYLE_EXPORT_FILES "${CMAKE_BINARY_DIR}/${EXPORT_PATH}/*/${TARGET}Targets.cmake")
            install(
                FILES ${XSTYLE_EXPORT_FILES}
                DESTINATION ${CONFIG_INSTALL_DIR}
                COMPONENT headers
            )

            # sub-headers (compiled library only: an INTERFACE library has no per-config file)
            if(XSTYLE_PACKAGE_LIB)
                file(GLOB_RECURSE XSTYLE_EXPORT_FILES "${CMAKE_BINARY_DIR}/${EXPORT_PATH}/*/${TARGET}Targets-debug.cmake")
                install(
                    FILES ${XSTYLE_EXPORT_FILES}
                    DESTINATION ${CONFIG_INSTALL_DIR}
                    COMPONENT headers-db
                )
                file(GLOB_RECURSE XSTYLE_EXPORT_FILES "${CMAKE_BINARY_DIR}/${EXPORT_PATH}/*/${TARGET}Targets-asan.cmake")
                install(
                    FILES ${XSTYLE_EXPORT_FILES}
                    DESTINATION ${CONFIG_INSTALL_DIR}
                    COMPONENT headers-as
                )
                file(GLOB_RECURSE XSTYLE_EXPORT_FILES
                    "${CMAKE_BINARY_DIR}/${EXPORT_PATH}/*/${TARGET}Targets-optimized.cmake"
                    "${CMAKE_BINARY_DIR}/${EXPORT_PATH}/*/${TARGET}Targets-noconfig.cmake" # No config select optimized by default
                )
                install(
                    FILES ${XSTYLE_EXPORT_FILES}
                    DESTINATION ${CONFIG_INSTALL_DIR}
                    COMPONENT headers-op
                )
            endif()
        endif()

        set(XSTYLE_CONFIG_LIBX "")
        if(XSTYLE_PACKAGE_LIB)
            set(XSTYLE_CONFIG_LIBX "find_dependency(libx ${LIBX_VERSION} CONFIG COMPONENTS app) # Linked by the compiled library")
        endif()
        configure_package_config_file(
            ${CMAKE_SOURCE_DIR}/cmake/package/Config.cmake.in
            ${CMAKE_CURRENT_BINARY_DIR}/${TARGET}Config.cmake
            INSTALL_DESTINATION ${CONFIG_INSTALL_DIR}
        )

        write_basic_package_version_file(
            ${CMAKE_CURRENT_BINARY_DIR}/${TARGET}ConfigVersion.cmake
            VERSION ${PROJECT_VERSION}
            COMPATIBILITY SameMajorVersion
        )

        install(
            FILES
                ${CMAKE_CURRENT_BINARY_DIR}/${TARGET}Config.cmake
                ${CMAKE_CURRENT_BINARY_DIR}/${TARGET}ConfigVersion.cmake
            DESTINATION ${CONFIG_INSTALL_DIR}
            COMPONENT headers
        )
    endif()
endif()

endif()
# =========================
# Utils
# =========================
add_custom_target(get_unregistered_files
    COMMAND bash ${CMAKE_SOURCE_DIR}/cmake/scripts/check_files.sh unregistered ${SRC} ${SRC_SHARED}
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

# =========================
# Package Building
# =========================
set(CPACK_PACKAGE_VENDOR "TsukiNi22")
set(CPACK_PACKAGE_CONTACT "contact@tsukini.studio")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")

set(CPACK_PROJECT_CONFIG_FILE "${CMAKE_SOURCE_DIR}/cmake/package/CPackProjectConfig.cmake") # install prefix per generator

# The shared libraries of a package are those of the system that builds it: the CI builds each format in its own
# distribution, with X_PACKAGE_FORMATS set to this format
set(X_PACKAGE_FORMATS "" CACHE STRING "Formats of the packages: RPM, DEB, ARCH (empty: all of them)")
set(FORMATS ${X_PACKAGE_FORMATS})
find_program(BSDTAR_PROGRAM bsdtar)
if(NOT FORMATS)
    set(FORMATS RPM DEB)
    if(NOT WIN32 AND BSDTAR_PROGRAM)
        list(APPEND FORMATS ARCH)
    elseif(NOT WIN32)
        message(STATUS "Arch packages skipped: bsdtar (libarchive) not found")
    endif()
elseif("ARCH" IN_LIST FORMATS AND (WIN32 OR NOT BSDTAR_PROGRAM))
    message(FATAL_ERROR "Arch packages need bsdtar (libarchive) and a Linux build")
endif()

# Arch Linux (pacman): CPack External generator, one .pkg.tar.zst per component written by cmake/package/CPackArch.cmake
set(CPACK_GENERATOR ${FORMATS})
if("ARCH" IN_LIST FORMATS)
    list(TRANSFORM CPACK_GENERATOR REPLACE "^ARCH$" "External")
    set(CPACK_EXTERNAL_ENABLE_STAGING ON)
    set(CPACK_EXTERNAL_PACKAGE_SCRIPT "${CMAKE_SOURCE_DIR}/cmake/package/CPackArch.cmake")
endif()

# DEB built on Debian: the dependencies of the program are read from its shared libraries
find_program(SHLIBDEPS_PROGRAM dpkg-shlibdeps)
if(NOT WIN32 AND SHLIBDEPS_PROGRAM AND EXISTS "/etc/debian_version")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
endif()

# Windows (cross compiled): mingw64-*, installed in the MinGW sysroot (found by the MinGW toolchain)
if(WIN32)
    set(PACKAGE_PREFIX "mingw64-")
    set(CPACK_XSTYLE_RPM_PREFIX "/usr/x86_64-w64-mingw32/sys-root/mingw") # Fedora (mingw64-filesystem)
    set(CPACK_XSTYLE_DEB_PREFIX "/usr/x86_64-w64-mingw32") # Debian / Ubuntu (mingw-w64)
    set(CPACK_RPM_PACKAGE_ARCHITECTURE "noarch") # Windows binaries: no host architecture
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "all")
    set(CPACK_RPM_PACKAGE_AUTOREQPROV OFF)
    set(CPACK_RPM_SPEC_MORE_DEFINE "%define __os_install_post %{nil}\n%define debug_package %{nil}") # no host strip / debuginfo
    set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
        /usr/x86_64-w64-mingw32
        /usr/x86_64-w64-mingw32/sys-root
        /usr/x86_64-w64-mingw32/sys-root/mingw
        /usr/x86_64-w64-mingw32/sys-root/mingw/bin
        /usr/x86_64-w64-mingw32/sys-root/mingw/include
        /usr/x86_64-w64-mingw32/sys-root/mingw/lib
        /usr/x86_64-w64-mingw32/sys-root/mingw/lib/cmake
        /usr/x86_64-w64-mingw32/sys-root/mingw/share
        /usr/x86_64-w64-mingw32/sys-root/mingw/share/licenses
    )
    set(LIBUTILS_PACKAGE "mingw64-libutils")
    set(LIBX_PACKAGE "mingw64-libx")
    set(SYSTEM_DEPENDS "") # no Debian package of the MinGW OpenSSL
    set(RPM_SYSTEM_REQUIRES ", mingw64-openssl") # dll of the sysroot needed by libutils
else()
    set(PACKAGE_PREFIX "")
    set(LIBUTILS_PACKAGE "libutils")
    set(LIBX_PACKAGE "libx")
    set(SYSTEM_DEPENDS "")
    set(RPM_SYSTEM_REQUIRES "") # found by the RPM auto requires (openssl-libs)
    set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION # completion folders owned by the shells
        /usr/share/bash-completion
        /usr/share/bash-completion/completions
        /usr/share/zsh
        /usr/share/zsh/site-functions
        /usr/share/fish
        /usr/share/fish/vendor_completions.d
    )
endif()

# Package bases: the executable <name>, the library lib<name>, the headers with the library (else with the executable)
set(PACKAGE_BIN "${PACKAGE_PREFIX}${TARGET}")
set(PACKAGE_LIB "${PACKAGE_PREFIX}lib${LIB_NAME}")
if(XSTYLE_PACKAGE_BIN)
    set(PACKAGE_BASE "${PACKAGE_BIN}")
else()
    set(PACKAGE_BASE "${PACKAGE_LIB}")
endif()
if(XSTYLE_PACKAGE_LIB)
    set(PACKAGE_DEV "${PACKAGE_LIB}-dev")
else()
    set(PACKAGE_DEV "${PACKAGE_BASE}-dev")
endif()

# Setup the channel name
if(XSTYLE_STABLE_RELEASE)
    set(CHANNEL "")
    set(MIRROR_CHANNEL "-pre")
else()
    set(CHANNEL "-pre")
    set(MIRROR_CHANNEL "")
endif()

# Edit release value (run count)
if(XSTYLE_STABLE_RELEASE)
    # A stable version should never have to be rebuild and should always be removed or marked as depreacted
    set(CPACK_RPM_PACKAGE_RELEASE "1")
    set(CPACK_DEBIAN_PACKAGE_RELEASE "1")
    set(CPACK_ARCH_PACKAGE_RELEASE "1")
elseif(DEFINED PACKAGE_RELEASE)
    set(CPACK_RPM_PACKAGE_RELEASE "${PACKAGE_RELEASE}")
    set(CPACK_DEBIAN_PACKAGE_RELEASE "${PACKAGE_RELEASE}")
    set(CPACK_ARCH_PACKAGE_RELEASE "${PACKAGE_RELEASE}")
else() # 0 is impossible for github.run_number
    set(CPACK_RPM_PACKAGE_RELEASE "0")
    set(CPACK_DEBIAN_PACKAGE_RELEASE "0")
    set(CPACK_ARCH_PACKAGE_RELEASE "0")
endif()

# Arch: libutils is packaged for Arch since v4.2.0
if(LIBUTILS_VERSION VERSION_LESS 4.2.0)
    set(ARCH_LIBUTILS_VERSION 4.2.0)
else()
    set(ARCH_LIBUTILS_VERSION ${LIBUTILS_VERSION})
endif()

# Version constraint of the packages of the same build: exact for a pre-release, minimal for a stable one
if(XSTYLE_STABLE_RELEASE)
    set(RPM_SAME_VERSION ">= ${PROJECT_VERSION}")
    set(DEB_SAME_VERSION "(>= ${PROJECT_VERSION})")
    set(ARCH_SAME_VERSION ">=${PROJECT_VERSION}")
else()
    set(RPM_SAME_VERSION "= ${PROJECT_VERSION}-${CPACK_RPM_PACKAGE_RELEASE}")
    set(DEB_SAME_VERSION "(= ${PROJECT_VERSION}-${CPACK_DEBIAN_PACKAGE_RELEASE})")
    set(ARCH_SAME_VERSION "=${PROJECT_VERSION}-${CPACK_ARCH_PACKAGE_RELEASE}")
endif()

# Conflict between the stable & unstable channels of a package (the stable one obsoletes the -pre one)
macro(package_channel_conflict COMPONENT NAME)
    # COMPONENT: "" for the main package, else the component in upper case (LIB, HEADERS-DB...)
    if("${COMPONENT}" STREQUAL "")
        set(RPM_KEY "CPACK_RPM_PACKAGE")
        set(DEB_KEY "CPACK_DEBIAN_PACKAGE")
        set(ARCH_KEY "CPACK_ARCH_PACKAGE")
    else()
        set(RPM_KEY "CPACK_RPM_${COMPONENT}_PACKAGE")
        set(DEB_KEY "CPACK_DEBIAN_${COMPONENT}_PACKAGE")
        set(ARCH_KEY "CPACK_ARCH_${COMPONENT}_PACKAGE")
    endif()
    if(XSTYLE_STABLE_RELEASE)
        # If a recent stable version exist the <package>-pre installation will result in the stable version
        set(${RPM_KEY}_OBSOLETES "${NAME}${MIRROR_CHANNEL} <= ${PROJECT_VERSION}")
        set(${DEB_KEY}_REPLACES "${NAME}${MIRROR_CHANNEL} (<= ${PROJECT_VERSION})")
        set(${ARCH_KEY}_REPLACES "${NAME}${MIRROR_CHANNEL}<=${PROJECT_VERSION}")
    endif()
    set(${RPM_KEY}_CONFLICTS "${NAME}${MIRROR_CHANNEL}")
    set(${DEB_KEY}_BREAKS "${NAME}${MIRROR_CHANNEL}")
    set(${DEB_KEY}_CONFLICTS "${NAME}${MIRROR_CHANNEL}")
    set(${ARCH_KEY}_CONFLICTS "${NAME}${MIRROR_CHANNEL}")
endmacro()

# Separate the executable, the library & the headers
set(CPACK_RPM_COMPONENT_INSTALL ON)
set(CPACK_DEB_COMPONENT_INSTALL ON)
if(XSTYLE_PACKAGE)
    # Global package: installs the default packages (Optimized variants and headers)
    set(CPACK_PACKAGE_NAME "${PACKAGE_BASE}${CHANNEL}")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Coding style checker / fixer (global)")
    set(CPACK_COMPONENTS_ALL "")
    set(CPACK_COMPONENT_INCLUDE_TOPLEVEL_DIRECTORY OFF) # In case~
    package_channel_conflict("" "${PACKAGE_BASE}")

    set(RPM_REQUIRES "")
    set(DEB_DEPENDS "")
    set(CPACK_ARCH_PACKAGE_DEPENDS "")
    if(XSTYLE_PACKAGE_BIN)
        list(APPEND RPM_REQUIRES "${PACKAGE_BIN}-op${CHANNEL} ${RPM_SAME_VERSION}")
        list(APPEND DEB_DEPENDS "${PACKAGE_BIN}-op${CHANNEL} ${DEB_SAME_VERSION}")
        list(APPEND CPACK_ARCH_PACKAGE_DEPENDS "${PACKAGE_BIN}-op${CHANNEL}${ARCH_SAME_VERSION}")
    endif()
    if(XSTYLE_PACKAGE_LIB)
        list(APPEND RPM_REQUIRES "${PACKAGE_LIB}-op${CHANNEL} ${RPM_SAME_VERSION}")
        list(APPEND DEB_DEPENDS "${PACKAGE_LIB}-op${CHANNEL} ${DEB_SAME_VERSION}")
        list(APPEND CPACK_ARCH_PACKAGE_DEPENDS "${PACKAGE_LIB}-op${CHANNEL}${ARCH_SAME_VERSION}")
    elseif(XSTYLE_PACKAGE_DEV)
        list(APPEND RPM_REQUIRES "${PACKAGE_DEV}${CHANNEL} ${RPM_SAME_VERSION}")
        list(APPEND DEB_DEPENDS "${PACKAGE_DEV}${CHANNEL} ${DEB_SAME_VERSION}")
        list(APPEND CPACK_ARCH_PACKAGE_DEPENDS "${PACKAGE_DEV}${CHANNEL}${ARCH_SAME_VERSION}")
    endif()
    list(JOIN RPM_REQUIRES ", " CPACK_RPM_PACKAGE_REQUIRES)
    list(JOIN DEB_DEPENDS ", " CPACK_DEBIAN_PACKAGE_DEPENDS)
elseif(XSTYLE_DEV_PACKAGE)
    # Headers + CMake config (-dev), and the CMake config of each variant (-dev-db, -dev-as, -dev-op)
    set(CPACK_PACKAGE_NAME "${PACKAGE_DEV}${CHANNEL}")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Coding style checker / fixer (headers/cmake)")
    set(CPACK_COMPONENTS_ALL headers)
    set(CPACK_RPM_HEADERS_PACKAGE_NAME "${CPACK_PACKAGE_NAME}")
    set(CPACK_DEBIAN_HEADERS_PACKAGE_NAME "${CPACK_PACKAGE_NAME}")
    package_channel_conflict("" "${PACKAGE_DEV}")
    set(CPACK_RPM_PACKAGE_REQUIRES "${LIBUTILS_PACKAGE}-dev >= ${LIBUTILS_VERSION}") # public headers include <utils/utils.hpp>
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "${LIBUTILS_PACKAGE}-dev (>= ${LIBUTILS_VERSION})")
    set(CPACK_ARCH_PACKAGE_DEPENDS "${LIBUTILS_PACKAGE}-dev>=${ARCH_LIBUTILS_VERSION}")

    if(XSTYLE_PACKAGE_LIB)
        if(WIN32)
            set(DEV_VARIANTS db op) # no Asan with MinGW
        else()
            set(DEV_VARIANTS db as op)
        endif()
        foreach(variant ${DEV_VARIANTS})
            string(TOUPPER "${variant}" VARIANT_UPPER)
            list(APPEND CPACK_COMPONENTS_ALL headers-${variant})
            set(CPACK_RPM_HEADERS-${VARIANT_UPPER}_PACKAGE_NAME "${PACKAGE_DEV}-${variant}${CHANNEL}")
            set(CPACK_DEBIAN_HEADERS-${VARIANT_UPPER}_PACKAGE_NAME "${PACKAGE_DEV}-${variant}${CHANNEL}")
            set(CPACK_RPM_HEADERS-${VARIANT_UPPER}_PACKAGE_REQUIRES "${LIBUTILS_PACKAGE}-${variant} >= ${LIBUTILS_VERSION}") # the variant links libutils of the same variant
            set(CPACK_DEBIAN_HEADERS-${VARIANT_UPPER}_PACKAGE_DEPENDS "${LIBUTILS_PACKAGE}-${variant} (>= ${LIBUTILS_VERSION})")
            set(CPACK_ARCH_HEADERS-${VARIANT_UPPER}_PACKAGE_NAME "${PACKAGE_DEV}-${variant}${CHANNEL}")
            set(CPACK_ARCH_HEADERS-${VARIANT_UPPER}_PACKAGE_DEPENDS "${LIBUTILS_PACKAGE}-${variant}>=${ARCH_LIBUTILS_VERSION}")
            package_channel_conflict("HEADERS-${VARIANT_UPPER}" "${PACKAGE_DEV}-${variant}")
        endforeach()
    endif()
else()
    # One variant of the executable and/or the library: -db (Debug), -as (Asan), -op (Optimized, default)
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(VARIANT "db")
        set(VARIANT_SUMMARY "debug")
    elseif(CMAKE_BUILD_TYPE STREQUAL "Asan")
        set(VARIANT "as")
        set(VARIANT_SUMMARY "asan")
    else()
        set(VARIANT "op")
        set(VARIANT_SUMMARY "optimized")
    endif()
    set(CPACK_PACKAGE_NAME "${PACKAGE_BASE}-${VARIANT}${CHANNEL}") # file name base: <base>-<variant>-<version>-<system>-<component>
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Coding style checker / fixer (${VARIANT_SUMMARY})")
    set(CPACK_COMPONENTS_ALL "")

    # Executable: a single /usr/bin/xstyle -> the variants conflict with each other (one installed at a time)
    if(XSTYLE_PACKAGE_BIN)
        list(APPEND CPACK_COMPONENTS_ALL bin)
        set(CPACK_RPM_BIN_PACKAGE_NAME "${PACKAGE_BIN}-${VARIANT}${CHANNEL}")
        set(CPACK_DEBIAN_BIN_PACKAGE_NAME "${PACKAGE_BIN}-${VARIANT}${CHANNEL}")
        set(CPACK_ARCH_BIN_PACKAGE_NAME "${PACKAGE_BIN}-${VARIANT}${CHANNEL}")
        set(BIN_CONFLICTS "")
        foreach(other db as op)
            foreach(other_channel "" "-pre")
                if(NOT "${other}${other_channel}" STREQUAL "${VARIANT}${CHANNEL}")
                    list(APPEND BIN_CONFLICTS "${PACKAGE_BIN}-${other}${other_channel}")
                endif()
            endforeach()
        endforeach()
        set(CPACK_ARCH_BIN_PACKAGE_CONFLICTS ${BIN_CONFLICTS}) # list
        set(CPACK_ARCH_BIN_PACKAGE_DEPENDS "openssl") # shared libraries of OpenSSL used by libutils
        list(JOIN BIN_CONFLICTS ", " BIN_CONFLICTS)
        if(XSTYLE_STABLE_RELEASE)
            set(CPACK_RPM_BIN_PACKAGE_OBSOLETES "${PACKAGE_BIN}-${VARIANT}${MIRROR_CHANNEL} <= ${PROJECT_VERSION}")
            set(CPACK_DEBIAN_BIN_PACKAGE_REPLACES "${PACKAGE_BIN}-${VARIANT}${MIRROR_CHANNEL} (<= ${PROJECT_VERSION})")
            set(CPACK_ARCH_BIN_PACKAGE_REPLACES "${PACKAGE_BIN}-${VARIANT}${MIRROR_CHANNEL}<=${PROJECT_VERSION}")
        endif()
        set(CPACK_RPM_BIN_PACKAGE_CONFLICTS "${BIN_CONFLICTS}")
        set(CPACK_DEBIAN_BIN_PACKAGE_BREAKS "${BIN_CONFLICTS}")
        set(CPACK_DEBIAN_BIN_PACKAGE_CONFLICTS "${BIN_CONFLICTS}")
        if(WIN32)
            set(CPACK_RPM_BIN_PACKAGE_REQUIRES "mingw64-openssl") # dll of the sysroot needed by libutils
        endif()
        if(VARIANT STREQUAL "db" AND NOT WIN32)
            set(CPACK_RPM_BIN_PACKAGE_SUGGESTS "gdb") # Suggests the installation of gdb along side the debug version
            set(CPACK_DEBIAN_BIN_PACKAGE_SUGGESTS "gdb")
            set(CPACK_ARCH_BIN_PACKAGE_OPTDEPENDS "gdb: debugging")
        endif()
    endif()

    # Library: lib<name>.a, lib<name>_debug.a, lib<name>_asan.a (installed side by side)
    if(XSTYLE_PACKAGE_LIB)
        list(APPEND CPACK_COMPONENTS_ALL lib)
        set(CPACK_RPM_LIB_PACKAGE_NAME "${PACKAGE_LIB}-${VARIANT}${CHANNEL}")
        set(CPACK_DEBIAN_LIB_PACKAGE_NAME "${PACKAGE_LIB}-${VARIANT}${CHANNEL}")
        set(CPACK_ARCH_LIB_PACKAGE_NAME "${PACKAGE_LIB}-${VARIANT}${CHANNEL}")
        package_channel_conflict("LIB" "${PACKAGE_LIB}-${VARIANT}")
        if(XSTYLE_PACKAGE_DEV)
            set(CPACK_RPM_LIB_PACKAGE_REQUIRES "${PACKAGE_DEV}${CHANNEL} ${RPM_SAME_VERSION}, ${PACKAGE_DEV}-${VARIANT}${CHANNEL} ${RPM_SAME_VERSION}, ${LIBUTILS_PACKAGE}-${VARIANT} >= ${LIBUTILS_VERSION}${RPM_SYSTEM_REQUIRES}")
            set(CPACK_DEBIAN_LIB_PACKAGE_DEPENDS "${PACKAGE_DEV}${CHANNEL} ${DEB_SAME_VERSION}, ${PACKAGE_DEV}-${VARIANT}${CHANNEL} ${DEB_SAME_VERSION}, ${LIBUTILS_PACKAGE}-${VARIANT} (>= ${LIBUTILS_VERSION})${SYSTEM_DEPENDS}")
            set(CPACK_ARCH_LIB_PACKAGE_DEPENDS "${PACKAGE_DEV}${CHANNEL}${ARCH_SAME_VERSION}" "${PACKAGE_DEV}-${VARIANT}${CHANNEL}${ARCH_SAME_VERSION}" "${LIBUTILS_PACKAGE}-${VARIANT}>=${ARCH_LIBUTILS_VERSION}")
        else()
            set(CPACK_RPM_LIB_PACKAGE_REQUIRES "${LIBUTILS_PACKAGE}-${VARIANT} >= ${LIBUTILS_VERSION}${RPM_SYSTEM_REQUIRES}")
            set(CPACK_DEBIAN_LIB_PACKAGE_DEPENDS "${LIBUTILS_PACKAGE}-${VARIANT} (>= ${LIBUTILS_VERSION})${SYSTEM_DEPENDS}")
            set(CPACK_ARCH_LIB_PACKAGE_DEPENDS "${LIBUTILS_PACKAGE}-${VARIANT}>=${ARCH_LIBUTILS_VERSION}")
        endif()
        # The compiled library links libx (the static libraries of its -op package)
        string(APPEND CPACK_RPM_LIB_PACKAGE_REQUIRES ", ${LIBX_PACKAGE}-op >= ${LIBX_VERSION}")
        string(APPEND CPACK_DEBIAN_LIB_PACKAGE_DEPENDS ", ${LIBX_PACKAGE}-op (>= ${LIBX_VERSION})")
        list(APPEND CPACK_ARCH_LIB_PACKAGE_DEPENDS "${LIBX_PACKAGE}-op>=${LIBX_VERSION}")
        if(VARIANT STREQUAL "db" AND NOT WIN32)
            set(CPACK_RPM_LIB_PACKAGE_SUGGESTS "gdb")
            set(CPACK_DEBIAN_LIB_PACKAGE_SUGGESTS "gdb")
            set(CPACK_ARCH_LIB_PACKAGE_OPTDEPENDS "gdb: debugging")
        endif()
    endif()
endif()

# Arch (same names, channels and dependencies as the RPM / DEB, read by cmake/package/CPackArch.cmake)
set(CPACK_ARCH_PACKAGE_NAME ${CPACK_PACKAGE_NAME})
set(CPACK_ARCH_PACKAGE_DESCRIPTION "${CPACK_PACKAGE_DESCRIPTION_SUMMARY}")
set(CPACK_ARCH_PACKAGE_URL "https://github.com/TsukiNi22/xstyle")
set(CPACK_ARCH_PACKAGE_PACKAGER "${CPACK_PACKAGE_VENDOR} <${CPACK_PACKAGE_CONTACT}>")
set(CPACK_ARCH_PACKAGE_LICENSE "MIT")
set(CPACK_ARCH_PACKAGE_ARCHITECTURE "any") # global package & headers
set(CPACK_ARCH_BIN_PACKAGE_ARCHITECTURE "${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_ARCH_LIB_PACKAGE_ARCHITECTURE "${CMAKE_SYSTEM_PROCESSOR}")

# RPM
set(CPACK_RPM_PACKAGE_LICENSE "MIT")

# Debian
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "TsukiNi22")
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/TsukiNi22/xstyle")

include(CPack)
