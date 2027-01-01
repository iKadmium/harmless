// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

// rezls: list the files in a .rez archive.
//
//   rezls <archive.rez> [filter]
//   rezls --iso <image.iso> <path/in/image.rez> [filter]
//
// Prints size and path for each file whose path contains filter (ASCII,
// case-insensitive), then a count. The second form reads the archive from
// inside a disc image without extracting it.

#include <harmless/formats/iso9660.h>
#include <harmless/formats/rez.h>
#include <harmless/platform/file_reader.h>

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>

namespace {

int usage()
{
    std::fprintf(stderr,
                 "usage: rezls <archive.rez> [filter]\n"
                 "       rezls --iso <image.iso> <path/in/image.rez> [filter]\n");
    return 2;
}

int list(harmless::RandomAccessReader& reader, const char* name, const char* filter_arg)
{
    auto archive = harmless::rez::Archive::open(reader);
    if (!archive) {
        std::fprintf(stderr, "rezls: %s: %s\n", name, harmless::rez::to_string(archive.error()));
        return 1;
    }
    const std::string filter = filter_arg ? harmless::fold_path(filter_arg) : std::string();
    std::size_t count = 0;
    std::uint64_t bytes = 0;
    for (const auto& e : archive->entries()) {
        if (!filter.empty() && harmless::fold_path(e.path).find(filter) == std::string::npos) {
            continue;
        }
        std::printf("%12" PRIu32 "  %s\n", e.size, e.path.c_str());
        ++count;
        bytes += e.size;
    }
    std::printf("%zu files, %" PRIu64 " bytes\n", count, bytes);
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    const bool from_iso = argc > 1 && std::strcmp(argv[1], "--iso") == 0;
    // Arguments before the optional filter: program, [--iso image], archive.
    const int fixed = from_iso ? 4 : 2;
    if (argc != fixed && argc != fixed + 1) {
        return usage();
    }
    const char* filter = argc == fixed + 1 ? argv[fixed] : nullptr;
    const char* host_path = from_iso ? argv[2] : argv[1];
    std::string error;
    auto file = harmless::platform::FileReader::open(host_path, &error);
    if (!file) {
        std::fprintf(stderr, "rezls: %s: %s\n", host_path, error.c_str());
        return 1;
    }
    if (!from_iso) {
        return list(*file, host_path, filter);
    }

    auto image = harmless::iso9660::Image::open(*file);
    if (!image) {
        std::fprintf(stderr, "rezls: %s: %s\n", host_path,
                     harmless::iso9660::to_string(image.error()));
        return 1;
    }
    const auto* entry = image->find(argv[3]);
    if (!entry) {
        std::fprintf(stderr, "rezls: %s: no %s in image\n", host_path, argv[3]);
        return 1;
    }
    auto inner = image->open_file(*entry);
    return list(inner, argv[3], filter);
}
