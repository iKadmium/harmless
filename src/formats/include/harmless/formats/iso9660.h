// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#pragma once

#include <harmless/core/path.h>
#include <harmless/core/reader.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// ISO 9660 disc images (ECMA-119), with Joliet names when present, so game
// data can be read from a disc image without extracting it.
//
// Supported: 2048-byte logical blocks, the primary volume descriptor and a
// Joliet supplementary one. Not supported: raw 2352-byte sector images
// (.bin), multi-extent and interleaved files, Rock Ridge and UDF-only discs.
// Those fail with Error::unsupported rather than reading wrong data.
namespace harmless::iso9660 {

enum class Error {
    read_failed,
    not_iso,
    unsupported,
    corrupt_directory,
    bad_extent,
};

const char* to_string(Error error);

struct Entry {
    // Directory and file names joined with '\', version suffix (";1") and a
    // bare trailing '.' removed. UTF-8; Joliet names keep their case.
    std::string path;
    std::uint64_t offset = 0; // byte offset in the image
    std::uint32_t size = 0;
};

class Image {
public:
    // Reads the whole directory tree. The reader must outlive the image.
    static std::expected<Image, Error> open(RandomAccessReader& reader);

    // Files only, in directory order: a directory's files, then its
    // subdirectories'.
    const std::vector<Entry>& entries() const { return entries_; }

    // Case-insensitive (ASCII); accepts '\' or '/'. Null if absent.
    const Entry* find(std::string_view path) const;

    // True if names came from a Joliet volume descriptor.
    bool joliet() const { return joliet_; }

    // A reader over one file's bytes.
    RangeReader open_file(const Entry& entry) const
    {
        return RangeReader(*reader_, entry.offset, entry.size);
    }

private:
    explicit Image(RandomAccessReader& reader) : reader_(&reader) {}

    RandomAccessReader* reader_;
    bool joliet_ = false;
    std::vector<Entry> entries_;
    std::unordered_map<std::string, std::size_t> index_;
};

} // namespace harmless::iso9660
