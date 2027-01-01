# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# Includes SDL_main.h, which supplies each system's entry point.
if(ANDROID)
    # An Android app is a library that SDL's Java activity loads, by default
    # as libmain.so, and enters through SDL_main.
    add_library(probe SHARED main.cpp)
    set_target_properties(probe PROPERTIES OUTPUT_NAME main)
else()
    add_executable(probe main.cpp)
endif()
target_link_libraries(probe PRIVATE harmless::platform harmless::options SDL3::SDL3)
