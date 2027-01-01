# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# Readers for LithTech file formats. Pure C++: no platform or SDL code, so the
# tests can feed them synthetic data from memory.
add_library(harmless_formats STATIC
    dtx.cpp
    iso9660.cpp
    rez.cpp)
add_library(harmless::formats ALIAS harmless_formats)
target_include_directories(harmless_formats PUBLIC include)
target_link_libraries(harmless_formats
    PUBLIC harmless::core
    PRIVATE harmless::options)
