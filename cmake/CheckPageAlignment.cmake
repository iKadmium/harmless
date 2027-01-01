# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# Fails unless every LOAD segment of each ELF file is aligned to at least
# 16 KB, as Android devices with 16 KB pages need.
#
#   cmake -DREADELF=<readelf> -DFILES=<a>,<b> -P CheckPageAlignment.cmake

string(REPLACE "," ";" files "${FILES}")
if(NOT files)
    message(FATAL_ERROR "no files to check")
endif()

foreach(file IN LISTS files)
    execute_process(COMMAND "${READELF}" -lW "${file}"
        OUTPUT_VARIABLE headers COMMAND_ERROR_IS_FATAL ANY)
    string(REGEX MATCHALL "LOAD[^
]*0x[0-9a-f]+
" loads "${headers}")
    if(NOT loads)
        message(FATAL_ERROR "${file}: no LOAD segments found")
    endif()
    foreach(load IN LISTS loads)
        string(REGEX MATCH "(0x[0-9a-f]+)
$" unused "${load}")
        math(EXPR align "${CMAKE_MATCH_1}")
        if(align LESS 16384)
            message(FATAL_ERROR "${file}: LOAD segment aligned to ${align} bytes, need 16384")
        endif()
    endforeach()
    message(STATUS "${file}: aligned for 16 KB pages")
endforeach()
