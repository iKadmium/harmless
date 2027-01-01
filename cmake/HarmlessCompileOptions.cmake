# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# harmless::options carries the flags every HARMless target needs. Link it
# PRIVATE; it is not applied to third-party code such as SDL.
#
# See docs/research/porting-hazards.md for why each flag is here. -ffast-math
# must never be added.

add_library(harmless_options INTERFACE)
add_library(harmless::options ALIAS harmless_options)

if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    # cl.exe and clang-cl. MSVC's char is already signed and it does not
    # optimise on strict aliasing.
    target_compile_options(harmless_options INTERFACE
        /W4
        /permissive-
        /utf-8
        /Zc:__cplusplus
        /Zc:preprocessor
        /fp:precise)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        target_compile_options(harmless_options INTERFACE /clang:-ffp-contract=off)
    endif()
    if(HARMLESS_WARNINGS_AS_ERRORS)
        target_compile_options(harmless_options INTERFACE /WX)
    endif()
else()
    target_compile_options(harmless_options INTERFACE
        -Wall
        -Wextra
        -Wshadow
        -fsigned-char
        -fno-strict-aliasing
        -ffp-contract=off)
    if(HARMLESS_WARNINGS_AS_ERRORS)
        target_compile_options(harmless_options INTERFACE -Werror)
    endif()
endif()
