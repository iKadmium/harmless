# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# A developer tool, so it may call SDL directly (for BMP output).
add_executable(dtxtool main.cpp)
target_link_libraries(dtxtool PRIVATE harmless::formats harmless::platform harmless::options SDL3::SDL3)
