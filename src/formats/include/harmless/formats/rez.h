// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#pragma once

#include <harmless/core/reader.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Monolith .rez archives, version 1, as used by both NOLF1 and NOLF2.
//
// Layout (little-endian), as described in docs/research/engines-and-formats.md:
//   127 bytes of header text containing "RezMgr"
//   uint32 version (1), root directory offset, root directory size
// A directory is a run of entries, each starting with a uint32 type:
//   1 = directory: uint32 offset, size, time; name (NUL-terminated)
//   otherwise file: uint32 offset, size, time, id; 4-byte type tag (the
//     extension reversed, NUL-padded); uint32 key count; name and
//     description (both NUL-terminated); uint32 keys[key count]
namespace harmless::rez {

enum class Error {
    read_failed,
    not_rez,
    unsupported_version,
    corrupt_directory,
    bad_extent,
};

const char* to_string(Error error);

struct Entry {
    // Directory names, file name and extension as stored, joined with '\'.
    // For example "WORLDS\SINGLE\MISSION1.DAT".
    std::string path;
    std::uint32_t offset = 0;
    std::uint32_t size = 0;
    std::uint32_t time = 0; // as stored; meaning not verified
    std::uint32_t id = 0;
};

class Archive {
public:
    // Reads the whole directory. The reader must outlive the archive.
    static std::expected<Archive, Error> open(RandomAccessReader& reader);

    // In directory order: a directory's files, then its subdirectories.
    const std::vector<Entry>& entries() const { return entries_; }

    // Case-insensitive (ASCII); accepts '\' or '/'. Null if absent. If the
    // archive holds a path twice, returns the first.
    const Entry* find(std::string_view path) const;

    std::expected<std::vector<std::byte>, Error> read(const Entry& entry) const;

private:
    explicit Archive(RandomAccessReader& reader) : reader_(&reader) {}

    RandomAccessReader* reader_;
    std::vector<Entry> entries_;
    std::unordered_map<std::string, std::size_t> index_; // folded path -> entry
};

// The key find() uses: ASCII lower case, '/' as '\', no leading separators.
std::string fold_path(std::string_view path);

} // namespace harmless::rez
