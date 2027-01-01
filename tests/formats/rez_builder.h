// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#pragma once

// Builds synthetic .rez archives in memory for tests. Follows the layout in
// harmless/formats/rez.h; not a full writer.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace harmless::test {

struct RezFile {
    std::string name;
    std::string ext; // up to four characters; empty for none
    std::vector<std::byte> data;
    std::optional<std::uint32_t> stored_size; // to write a wrong size
    std::string description;
};

struct RezDir {
    std::string name;
    std::vector<RezFile> files;
    std::vector<RezDir> dirs;
};

inline std::vector<std::byte> bytes_of(std::string_view s)
{
    std::vector<std::byte> out;
    for (char c : s) {
        out.push_back(static_cast<std::byte>(c));
    }
    return out;
}

inline void put_u32(std::vector<std::byte>& out, std::uint32_t v)
{
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFF));
    }
}

inline void set_u32(std::vector<std::byte>& out, std::size_t at, std::uint32_t v)
{
    for (int i = 0; i < 4; ++i) {
        out[at + i] = static_cast<std::byte>((v >> (8 * i)) & 0xFF);
    }
}

inline std::uint32_t get_u32(const std::vector<std::byte>& in, std::size_t at)
{
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
        v |= static_cast<std::uint32_t>(in[at + i]) << (8 * i);
    }
    return v;
}

inline void put_cstring(std::vector<std::byte>& out, std::string_view s)
{
    auto b = bytes_of(s);
    out.insert(out.end(), b.begin(), b.end());
    out.push_back(std::byte{0});
}

// Header offsets.
constexpr std::size_t rez_version_at = 127;
constexpr std::size_t rez_root_offset_at = 131;
constexpr std::size_t rez_root_size_at = 135;

namespace detail {

struct Extent {
    std::uint32_t offset;
    std::uint32_t size;
};

inline Extent write_dir(std::vector<std::byte>& out, const RezDir& dir)
{
    std::vector<Extent> file_extents;
    for (const RezFile& f : dir.files) {
        file_extents.push_back({static_cast<std::uint32_t>(out.size()),
                                static_cast<std::uint32_t>(f.data.size())});
        out.insert(out.end(), f.data.begin(), f.data.end());
    }
    std::vector<Extent> dir_extents;
    for (const RezDir& d : dir.dirs) {
        dir_extents.push_back(write_dir(out, d));
    }

    std::vector<std::byte> block;
    for (std::size_t i = 0; i < dir.files.size(); ++i) {
        const RezFile& f = dir.files[i];
        put_u32(block, 0);
        put_u32(block, file_extents[i].offset);
        put_u32(block, f.stored_size.value_or(file_extents[i].size));
        put_u32(block, 0); // time
        put_u32(block, static_cast<std::uint32_t>(i + 1)); // id
        for (std::size_t k = 0; k < 4; ++k) { // extension, reversed
            block.push_back(k < f.ext.size()
                                ? static_cast<std::byte>(f.ext[f.ext.size() - 1 - k])
                                : std::byte{0});
        }
        put_u32(block, 0); // key count
        put_cstring(block, f.name);
        put_cstring(block, f.description);
    }
    for (std::size_t i = 0; i < dir.dirs.size(); ++i) {
        put_u32(block, 1);
        put_u32(block, dir_extents[i].offset);
        put_u32(block, dir_extents[i].size);
        put_u32(block, 0); // time
        put_cstring(block, dir.dirs[i].name);
    }

    const Extent self{static_cast<std::uint32_t>(out.size()),
                      static_cast<std::uint32_t>(block.size())};
    out.insert(out.end(), block.begin(), block.end());
    return self;
}

} // namespace detail

inline std::vector<std::byte> build_rez(const RezDir& root, std::uint32_t version = 1)
{
    std::vector<std::byte> out = bytes_of("\r\nRezMgr synthetic test archive\r\n");
    out.resize(rez_version_at, static_cast<std::byte>(' '));
    put_u32(out, version);
    put_u32(out, 0); // root offset, patched below
    put_u32(out, 0); // root size
    out.resize(out.size() + 32); // rest of the header, unused by the reader

    const detail::Extent r = detail::write_dir(out, root);
    set_u32(out, rez_root_offset_at, r.offset);
    set_u32(out, rez_root_size_at, r.size);
    return out;
}

} // namespace harmless::test
