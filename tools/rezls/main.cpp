// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

// rezls: list the files in a .rez archive.
//
//   rezls <archive.rez> [filter]
//
// Prints size and path for each file whose path contains filter (ASCII,
// case-insensitive), then a count.

#include <harmless/formats/rez.h>
#include <harmless/platform/file_reader.h>

#include <cinttypes>
#include <cstdio>
#include <string>

int main(int argc, char** argv)
{
    if (argc < 2 || argc > 3) {
        std::fprintf(stderr, "usage: rezls <archive.rez> [filter]\n");
        return 2;
    }

    std::string error;
    auto file = harmless::platform::FileReader::open(argv[1], &error);
    if (!file) {
        std::fprintf(stderr, "rezls: %s: %s\n", argv[1], error.c_str());
        return 1;
    }
    auto archive = harmless::rez::Archive::open(*file);
    if (!archive) {
        std::fprintf(stderr, "rezls: %s: %s\n", argv[1], harmless::rez::to_string(archive.error()));
        return 1;
    }

    const std::string filter = argc == 3 ? harmless::rez::fold_path(argv[2]) : std::string();
    std::size_t count = 0;
    std::uint64_t bytes = 0;
    for (const auto& e : archive->entries()) {
        if (!filter.empty() && harmless::rez::fold_path(e.path).find(filter) == std::string::npos) {
            continue;
        }
        std::printf("%12" PRIu32 "  %s\n", e.size, e.path.c_str());
        ++count;
        bytes += e.size;
    }
    std::printf("%zu files, %" PRIu64 " bytes\n", count, bytes);
    return 0;
}
