# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# The only component that calls SDL or the OS directly.
add_library(harmless_platform STATIC
    application.cpp
    canvas.cpp
    file_reader.cpp
    presenter.cpp)
add_library(harmless::platform ALIAS harmless_platform)
target_include_directories(harmless_platform PUBLIC include)
target_link_libraries(harmless_platform
    PUBLIC harmless::core
    PRIVATE harmless::options SDL3::SDL3)
