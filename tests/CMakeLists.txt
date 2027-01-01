# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# Tests use synthetic data only. Never add retail game files (AGENTS.md).
add_executable(harmless_tests
    test_main.cpp
    core/memory_reader_test.cpp
    formats/dtx_test.cpp
    formats/iso9660_test.cpp
    formats/rez_test.cpp)
target_include_directories(harmless_tests PRIVATE .)
target_link_libraries(harmless_tests PRIVATE harmless::formats harmless::options)

add_test(NAME harmless_tests COMMAND harmless_tests)
