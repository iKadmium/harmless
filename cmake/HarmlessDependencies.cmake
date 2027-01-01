# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# Third-party code, each pinned to one release and checksum.

include(FetchContent)

# SDL3 (zlib licence). Built static for now; whether releases ship it shared
# is still to decide.
set(HARMLESS_SDL3_VERSION 3.4.22)
FetchContent_Declare(SDL3
    URL "https://github.com/libsdl-org/SDL/releases/download/release-${HARMLESS_SDL3_VERSION}/SDL3-${HARMLESS_SDL3_VERSION}.tar.gz"
    URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    PATCH_COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_LIST_DIR}/PatchSDL.cmake"
    SYSTEM)

set(SDL_SHARED OFF)
set(SDL_STATIC ON)
set(SDL_TEST_LIBRARY OFF)
set(SDL_EXAMPLES OFF)
set(SDL_INSTALL OFF)
FetchContent_MakeAvailable(SDL3)
