# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

cmake_minimum_required(VERSION 3.28)

project(HARMless
    VERSION 0.0.0
    DESCRIPTION "Native port of No One Lives Forever 1 and 2"
    LANGUAGES C CXX)

if(PROJECT_SOURCE_DIR STREQUAL PROJECT_BINARY_DIR)
    message(FATAL_ERROR "Build out of tree, for example: cmake --preset linux-clang")
endif()

option(HARMLESS_BUILD_TESTS "Build the test suite" ON)
option(HARMLESS_BUILD_TOOLS "Build the developer tools" ON)
option(HARMLESS_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Export only what is marked for export (porting-hazards.md, "Module loading").
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(HarmlessCompileOptions)
include(HarmlessDependencies)

if(HARMLESS_BUILD_TESTS)
    enable_testing()
endif()

add_subdirectory(src)

if(HARMLESS_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

if(HARMLESS_BUILD_TESTS)
    add_subdirectory(tests)
endif()
