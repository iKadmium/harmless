// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

// isols: list the files in an ISO 9660 disc image.
//
//   isols <image.iso> [filter]
//
// Prints size and path for each file whose path contains filter (ASCII,
// case-insensitive), then a count and which name set was used.

#include <harmless/formats/iso9660.h>
#include <harmless/platform/file_reader.h>

#include <cinttypes>
#include <cstdio>
#include <string>

int main(int argc, char** argv)
{
    if (argc < 2 || argc > 3) {
        std::fprintf(stderr, "usage: isols <image.iso> [filter]\n");
        return 2;
    }

    std::string error;
    auto file = harmless::platform::FileReader::open(argv[1], &error);
    if (!file) {
        std::fprintf(stderr, "isols: %s: %s\n", argv[1], error.c_str());
        return 1;
    }
    auto image = harmless::iso9660::Image::open(*file);
    if (!image) {
        std::fprintf(stderr, "isols: %s: %s\n", argv[1],
                     harmless::iso9660::to_string(image.error()));
        return 1;
    }

    const std::string filter = argc == 3 ? harmless::fold_path(argv[2]) : std::string();
    std::size_t count = 0;
    std::uint64_t bytes = 0;
    for (const auto& e : image->entries()) {
        if (!filter.empty() && harmless::fold_path(e.path).find(filter) == std::string::npos) {
            continue;
        }
        std::printf("%12" PRIu32 "  %s\n", e.size, e.path.c_str());
        ++count;
        bytes += e.size;
    }
    std::printf("%zu files, %" PRIu64 " bytes (%s names)\n", count, bytes,
                image->joliet() ? "Joliet" : "ISO 9660");
    return 0;
}
