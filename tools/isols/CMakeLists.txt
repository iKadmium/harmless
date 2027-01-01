# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

add_executable(isols main.cpp)
target_link_libraries(isols PRIVATE harmless::formats harmless::platform harmless::options)
