// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#pragma once

#include <string>
#include <string_view>

namespace harmless {

// The lookup key for a path inside game data (archives, disc images): ASCII
// lower case, '/' as '\', no leading separators. Game paths use either
// separator and any case (porting-hazards.md, "Files").
inline std::string fold_path(std::string_view path)
{
    std::string out;
    out.reserve(path.size());
    for (char c : path) {
        if (c == '/') {
            c = '\\';
        } else if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
        if (c == '\\' && out.empty()) {
            continue;
        }
        out.push_back(c);
    }
    return out;
}

} // namespace harmless
