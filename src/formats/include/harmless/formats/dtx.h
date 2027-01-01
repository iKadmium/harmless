// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#pragma once

#include <harmless/core/reader.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

// LithTech .dtx textures, version -5 (both NOLF1 and NOLF2).
//
// Layout (little-endian), from the engines' loaders as surveyed in
// docs/research/engines-and-formats.md:
//   uint32 resource type (0), int32 version (-5)
//   uint16 width, height, mipmap count, section count
//   int32 flags, int32 surface flags
//   uint8 extra[12]: [0] texture group, [1] mipmaps to use, [2] pixel format,
//     [3] mipmap offset without S3TC, [4] UI mipmap offset, [5] priority,
//     [6..9] detail texture scale - 1 (float), [10..11] detail angle (int16)
//   char command string[128]
// then each mipmap, largest first, each half the size of the one before,
// then sections: char type[15], char name[10], 3 bytes padding, uint32 data
// length, data. Seen in retail data (dtxtool scan, 2027-01-01):
//   PALLETE32 (sic): 256 four-byte colours, for the palettised format.
//   CUBEMAPDATA: a cube map's other five faces, each a full mipmap chain.
namespace harmless::dtx {

enum class Error {
    read_failed,
    not_dtx,
    unsupported_version,
    unsupported_format,
    bad_header,
    truncated,
};

const char* to_string(Error error);

enum class Format {
    bgra8, // 32-bit, bytes B, G, R, A
    dxt1,
    dxt3,
    dxt5,
    palette8, // one index per pixel into a PALLETE32 section
};

const char* to_string(Format format);

// Pixel format identifiers as stored in extra[2]. Both engines read 0 as
// 32-bit; 1, 2, 7 and 8 (8-bit, 16-bit, 32-bit palettised, 24-bit) are
// defined but not supported here.
enum : std::uint8_t {
    stored_format_default = 0,
    stored_format_32 = 3,
    stored_format_dxt1 = 4,
    stored_format_dxt3 = 5,
    stored_format_dxt5 = 6,
    stored_format_32p = 7,
};

// Flag bits seen in the engines' headers.
enum : std::uint32_t {
    flag_fullbrite = 1u << 0,
    flag_prefer16bit = 1u << 1,
    flag_cubemap = 1u << 10,
};

constexpr std::size_t header_size = 164;
constexpr std::size_t section_header_size = 32;
constexpr std::size_t max_mipmaps = 8;
constexpr std::size_t palette_size = 256 * 4;

struct Mipmap {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint64_t offset = 0; // in the file
    std::uint32_t size = 0;
};

struct Section {
    std::string type;
    std::string name;
    std::uint64_t offset = 0; // of the data, in the file
    std::uint32_t size = 0;
};

struct Texture {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    Format format = Format::bgra8;
    std::uint8_t stored_format = 0;
    std::uint32_t flags = 0;
    std::uint32_t surface_flags = 0;
    std::uint16_t section_count = 0;
    std::uint8_t texture_group = 0;
    std::uint8_t mipmaps_to_use = 0;
    std::uint8_t non_s3tc_mip_offset = 0;
    std::uint8_t ui_mip_offset = 0;
    std::uint8_t priority = 0;
    float detail_scale = 1.0f;
    std::int16_t detail_angle = 0;
    std::string command; // up to the first NUL
    std::vector<Mipmap> mipmaps; // for a cube map, the +X face
    // A cube map's other faces, in stored order. The engine header names +X
    // as the first face; the order of these five is not yet verified.
    std::vector<std::vector<Mipmap>> cube_faces;
    std::vector<Section> sections;
    std::optional<std::size_t> palette; // index into sections, for palette8
    std::uint64_t trailing_bytes = 0;   // after the last section
};

// Bytes of one image, by the engines' own rule (which, for DXT, does not
// round up to whole 4x4 blocks).
std::uint64_t image_size(Format format, std::uint32_t width, std::uint32_t height);

// Reads the header and sections and lays out the mipmaps.
std::expected<Texture, Error> open(RandomAccessReader& reader);

std::expected<std::vector<std::byte>, Error> read_bytes(RandomAccessReader& reader,
                                                        std::uint64_t offset, std::uint32_t size);

inline std::expected<std::vector<std::byte>, Error> read_mipmap(RandomAccessReader& reader,
                                                                const Mipmap& mip)
{
    return read_bytes(reader, mip.offset, mip.size);
}

// Decodes one mipmap's data to RGBA, 4 bytes per pixel, rows top to bottom.
// For DXT images smaller than a block, decodes the blocks the data holds.
// palette8 needs the 1024-byte palette (B, G, R, A per colour).
std::vector<std::uint8_t> decode_rgba(Format format, std::uint32_t width, std::uint32_t height,
                                      std::span<const std::byte> data,
                                      std::span<const std::byte> palette = {});

} // namespace harmless::dtx
