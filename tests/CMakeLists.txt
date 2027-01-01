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

if(ANDROID)
    # Without Android's dynamic linker, QEMU can run the tests on the build
    # machine (CMAKE_CROSSCOMPILING_EMULATOR in the preset).
    target_link_options(harmless_tests PRIVATE -static)

    # Android devices may use 16 KB pages (porting-hazards.md, "Android").
    # Add every shipped library or program here.
    add_test(NAME android_page_alignment
        COMMAND ${CMAKE_COMMAND}
            -DREADELF=${CMAKE_READELF}
            "-DFILES=$<TARGET_FILE:harmless_tests>$<$<TARGET_EXISTS:dtxtool>:,$<TARGET_FILE:dtxtool>>"
            -P ${PROJECT_SOURCE_DIR}/cmake/CheckPageAlignment.cmake)
endif()
