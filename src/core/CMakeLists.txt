# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# Small types shared by every component. No platform or SDL code.
add_library(harmless_core INTERFACE)
add_library(harmless::core ALIAS harmless_core)
target_include_directories(harmless_core INTERFACE include)
