// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#include "formats/rez_builder.h" // put_u32, set_u32, bytes_of
#include "test.h"

#include <harmless/formats/dtx.h>

#include <bit>
#include <cstring>

using harmless::MemoryReader;
using namespace harmless::dtx;
using namespace harmless::test;

namespace {

void put_u16(std::vector<std::byte>& out, std::uint16_t v)
{
    out.push_back(static_cast<std::byte>(v & 0xFF));
    out.push_back(static_cast<std::byte>(v >> 8));
}

struct DtxSpec {
    std::uint16_t width = 8;
    std::uint16_t height = 4;
    std::uint16_t mips = 2;
    std::uint8_t stored_format = stored_format_32;
    std::uint32_t flags = 0;
    std::int32_t version = -5;
    std::uint32_t res_type = 0;
    std::string command;
    float detail_scale = 1.0f;
    std::int64_t data_adjust = 0; // bytes added to or removed from the mip data
    std::vector<std::pair<std::string, std::vector<std::byte>>> sections;
};

void put_section(std::vector<std::byte>& out, const std::string& type,
                 const std::vector<std::byte>& data)
{
    std::byte header[section_header_size]{};
    std::memcpy(header, type.data(), std::min<std::size_t>(type.size(), 15));
    header[25] = std::byte{0xAB}; // padding is not zeroed in retail files
    const auto n = static_cast<std::uint32_t>(data.size());
    for (int i = 0; i < 4; ++i) {
        header[28 + i] = static_cast<std::byte>((n >> (8 * i)) & 0xFF);
    }
    out.insert(out.end(), std::begin(header), std::end(header));
    out.insert(out.end(), data.begin(), data.end());
}

std::vector<std::byte> build_dtx(const DtxSpec& s)
{
    std::vector<std::byte> out;
    put_u32(out, s.res_type);
    put_u32(out, static_cast<std::uint32_t>(s.version));
    put_u16(out, s.width);
    put_u16(out, s.height);
    put_u16(out, s.mips);
    put_u16(out, 0); // sections
    put_u32(out, s.flags);
    put_u32(out, 0x1234); // surface flags
    std::byte extra[12]{};
    extra[0] = std::byte{2};
    extra[1] = static_cast<std::byte>(s.mips);
    extra[2] = static_cast<std::byte>(s.stored_format);
    const auto scale = std::bit_cast<std::uint32_t>(s.detail_scale - 1.0f);
    for (int i = 0; i < 4; ++i) {
        extra[6 + i] = static_cast<std::byte>((scale >> (8 * i)) & 0xFF);
    }
    extra[10] = std::byte{0x2D}; // angle 45
    out.insert(out.end(), std::begin(extra), std::end(extra));
    std::byte command[128]{};
    std::memcpy(command, s.command.data(), std::min<std::size_t>(s.command.size(), 127));
    out.insert(out.end(), std::begin(command), std::end(command));

    Format f = Format::bgra8;
    if (s.stored_format == stored_format_dxt1) {
        f = Format::dxt1;
    } else if (s.stored_format == stored_format_dxt3) {
        f = Format::dxt3;
    } else if (s.stored_format == stored_format_dxt5) {
        f = Format::dxt5;
    } else if (s.stored_format == stored_format_32p) {
        f = Format::palette8;
    }
    std::uint64_t data = 0;
    std::uint32_t w = s.width;
    std::uint32_t h = s.height;
    for (unsigned i = 0; i < s.mips; ++i, w /= 2, h /= 2) {
        data += image_size(f, w, h);
    }
    data = static_cast<std::uint64_t>(static_cast<std::int64_t>(data) + s.data_adjust);
    for (std::uint64_t i = 0; i < data; ++i) {
        out.push_back(static_cast<std::byte>(i & 0xFF));
    }
    for (const auto& [type, bytes] : s.sections) {
        put_section(out, type, bytes);
    }
    return out;
}

// The size of one full mipmap chain for a spec.
std::size_t chain_size(Format f, std::uint32_t w, std::uint32_t h, unsigned mips)
{
    std::size_t n = 0;
    for (unsigned i = 0; i < mips; ++i, w /= 2, h /= 2) {
        n += image_size(f, w, h);
    }
    return n;
}

Error open_error(const DtxSpec& s)
{
    const auto bytes = build_dtx(s);
    MemoryReader reader(bytes);
    auto t = open(reader);
    return t ? static_cast<Error>(-1) : t.error();
}

std::vector<std::byte> bytes(std::initializer_list<unsigned> v)
{
    std::vector<std::byte> out;
    for (unsigned b : v) {
        out.push_back(static_cast<std::byte>(b));
    }
    return out;
}

bool pixel_is(const std::vector<std::uint8_t>& rgba, std::size_t i, unsigned r, unsigned g,
              unsigned b, unsigned a)
{
    return rgba[i * 4] == r && rgba[i * 4 + 1] == g && rgba[i * 4 + 2] == b &&
           rgba[i * 4 + 3] == a;
}

} // namespace

TEST(dtx_reads_header_and_lays_out_mipmaps)
{
    DtxSpec s;
    s.width = 16;
    s.height = 8;
    s.mips = 3;
    s.command = "-detail";
    s.detail_scale = 2.5f;
    s.data_adjust = 10; // a section after the mipmaps
    const auto data = build_dtx(s);
    MemoryReader reader(data);
    auto t = open(reader);
    REQUIRE(t.has_value());
    CHECK(t->width == 16);
    CHECK(t->height == 8);
    CHECK(t->format == Format::bgra8);
    CHECK(t->surface_flags == 0x1234);
    CHECK(t->texture_group == 2);
    CHECK(t->command == "-detail");
    CHECK(t->detail_scale == 2.5f);
    CHECK(t->detail_angle == 45);
    REQUIRE(t->mipmaps.size() == 3);
    CHECK(t->mipmaps[0].offset == header_size);
    CHECK(t->mipmaps[0].size == 16 * 8 * 4);
    CHECK(t->mipmaps[1].width == 8);
    CHECK(t->mipmaps[1].offset == header_size + 16 * 8 * 4);
    CHECK(t->mipmaps[2].width == 4);
    CHECK(t->mipmaps[2].height == 2);
    CHECK(t->trailing_bytes == 10);
}

TEST(dtx_format_zero_means_32_bit)
{
    DtxSpec s;
    s.stored_format = stored_format_default;
    const auto data = build_dtx(s);
    MemoryReader reader(data);
    auto t = open(reader);
    REQUIRE(t.has_value());
    CHECK(t->format == Format::bgra8);
}

TEST(dtx_dxt_sizes_follow_the_engine_rule)
{
    CHECK(image_size(Format::dxt1, 256, 128) == 256 * 128 / 2);
    CHECK(image_size(Format::dxt5, 256, 128) == 256 * 128);
    CHECK(image_size(Format::dxt1, 2, 2) == 2); // not a whole 8-byte block
    DtxSpec s;
    s.stored_format = stored_format_dxt1;
    s.width = 64;
    s.height = 64;
    s.mips = 4;
    const auto data = build_dtx(s);
    MemoryReader reader(data);
    auto t = open(reader);
    REQUIRE(t.has_value());
    CHECK(t->format == Format::dxt1);
    CHECK(t->mipmaps[3].size == 8 * 8 / 2);
    CHECK(t->trailing_bytes == 0);
}

TEST(dtx_rejects_bad_files)
{
    DtxSpec s;
    s.res_type = 1;
    CHECK(open_error(s) == Error::not_dtx);
    s = {};
    s.version = -2;
    CHECK(open_error(s) == Error::unsupported_version);
    s = {};
    s.stored_format = 2; // 16-bit
    CHECK(open_error(s) == Error::unsupported_format);
    s = {};
    s.flags = flag_cubemap;
    CHECK(open_error(s) == Error::unsupported_format);
    s = {};
    s.mips = 0;
    CHECK(open_error(s) == Error::bad_header);
    s = {};
    s.mips = 4; // 8x4 halves to 0 height at the fourth
    CHECK(open_error(s) == Error::bad_header);
    s = {};
    s.data_adjust = -1;
    CHECK(open_error(s) == Error::truncated);
    MemoryReader tiny(bytes_of("short"));
    CHECK(!open(tiny).has_value());
}

TEST(dtx_reads_mipmap_bytes)
{
    const auto data = build_dtx({});
    MemoryReader reader(data);
    auto t = open(reader);
    REQUIRE(t.has_value());
    auto mip = read_mipmap(reader, t->mipmaps[1]);
    REQUIRE(mip.has_value());
    CHECK(mip->size() == 4 * 2 * 4);
    CHECK((*mip)[0] == static_cast<std::byte>((8 * 4 * 4) & 0xFF));
}

TEST(dtx_reads_sections)
{
    DtxSpec s;
    s.sections.push_back({"OTHER", bytes({1, 2, 3})});
    s.sections.push_back({"MORE", {}});
    const auto data = build_dtx(s);
    MemoryReader reader(data);
    auto t = open(reader);
    REQUIRE(t.has_value());
    REQUIRE(t->sections.size() == 2);
    CHECK(t->sections[0].type == "OTHER");
    CHECK(t->sections[0].size == 3);
    CHECK(t->sections[0].offset == header_size + 8 * 4 * 4 + 4 * 2 * 4 + section_header_size);
    CHECK(t->sections[1].type == "MORE");
    CHECK(t->trailing_bytes == 0);
}

TEST(dtx_rejects_section_past_end)
{
    DtxSpec s;
    s.sections.push_back({"OTHER", bytes({1, 2, 3})});
    auto data = build_dtx(s);
    data.pop_back();
    MemoryReader reader(data);
    auto t = open(reader);
    REQUIRE(!t.has_value());
    CHECK(t.error() == Error::truncated);
}

TEST(dtx_palettised_texture)
{
    DtxSpec s;
    s.stored_format = stored_format_32p;
    std::vector<std::byte> palette(palette_size);
    palette[1 * 4 + 0] = std::byte{30}; // colour 1: B, G, R, A
    palette[1 * 4 + 1] = std::byte{20};
    palette[1 * 4 + 2] = std::byte{10};
    palette[1 * 4 + 3] = std::byte{255};
    s.sections.push_back({"PALLETE32", palette});
    const auto data = build_dtx(s);
    MemoryReader reader(data);
    auto t = open(reader);
    REQUIRE(t.has_value());
    CHECK(t->format == Format::palette8);
    CHECK(t->mipmaps[0].size == 8 * 4);
    REQUIRE(t->palette.has_value());
    const Section& pal = t->sections[*t->palette];
    auto pal_bytes = read_bytes(reader, pal.offset, pal.size);
    REQUIRE(pal_bytes.has_value());
    // The builder's mip data is 0, 1, 2, ...: pixel 1 uses colour 1.
    auto mip = read_mipmap(reader, t->mipmaps[0]);
    REQUIRE(mip.has_value());
    const auto px = decode_rgba(t->format, 8, 4, *mip, *pal_bytes);
    CHECK(pixel_is(px, 1, 10, 20, 30, 255));
}

TEST(dtx_palettised_texture_needs_palette)
{
    DtxSpec s;
    s.stored_format = stored_format_32p;
    CHECK(open_error(s) == Error::unsupported_format);
}

TEST(dtx_cube_map_faces)
{
    DtxSpec s;
    s.width = 8;
    s.height = 8;
    s.mips = 2;
    s.flags = flag_cubemap;
    const std::size_t chain = chain_size(Format::bgra8, 8, 8, 2);
    s.sections.push_back({"CUBEMAPDATA", std::vector<std::byte>(5 * chain)});
    const auto data = build_dtx(s);
    MemoryReader reader(data);
    auto t = open(reader);
    REQUIRE(t.has_value());
    REQUIRE(t->cube_faces.size() == 5);
    const std::uint64_t faces_at = header_size + chain + section_header_size;
    CHECK(t->cube_faces[0][0].offset == faces_at);
    CHECK(t->cube_faces[4][1].offset == faces_at + 4 * chain + 8 * 8 * 4);
    CHECK(t->cube_faces[4][1].width == 4);
}

TEST(dtx_cube_map_needs_five_whole_faces)
{
    DtxSpec s;
    s.width = 8;
    s.height = 8;
    s.mips = 2;
    s.flags = flag_cubemap;
    s.sections.push_back(
        {"CUBEMAPDATA", std::vector<std::byte>(5 * chain_size(Format::bgra8, 8, 8, 2) + 4)});
    CHECK(open_error(s) == Error::unsupported_format);
}

TEST(dtx_decodes_bgra)
{
    const auto px = decode_rgba(Format::bgra8, 1, 1, bytes({10, 20, 30, 40}));
    CHECK(pixel_is(px, 0, 30, 20, 10, 40));
}

TEST(dtx_decodes_dxt1_four_colour_block)
{
    // c0 = pure red (0xF800) > c1 = pure blue (0x001F): four colours.
    // Indices per pixel 0, 1, 2, 3, then 0 for the rest.
    const auto px = decode_rgba(Format::dxt1, 4, 4,
                                bytes({0x00, 0xF8, 0x1F, 0x00, 0xE4, 0x00, 0x00, 0x00}));
    CHECK(pixel_is(px, 0, 255, 0, 0, 255));
    CHECK(pixel_is(px, 1, 0, 0, 255, 255));
    CHECK(pixel_is(px, 2, 170, 0, 85, 255));
    CHECK(pixel_is(px, 3, 85, 0, 170, 255));
    CHECK(pixel_is(px, 15, 255, 0, 0, 255));
}

TEST(dtx_decodes_dxt1_transparent_block)
{
    // c0 <= c1: three colours and transparent black at index 3.
    const auto px = decode_rgba(Format::dxt1, 4, 4,
                                bytes({0x1F, 0x00, 0x00, 0xF8, 0xE4, 0x00, 0x00, 0x00}));
    CHECK(pixel_is(px, 0, 0, 0, 255, 255));
    CHECK(pixel_is(px, 2, 127, 0, 127, 255));
    CHECK(pixel_is(px, 3, 0, 0, 0, 0));
}

TEST(dtx_decodes_dxt3_alpha)
{
    // Alpha nibbles 0x0, 0xF, 0x8, ... ; white colour block.
    const auto px = decode_rgba(Format::dxt3, 4, 4,
                                bytes({0xF0, 0x08, 0, 0, 0, 0, 0, 0,
                                       0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0}));
    CHECK(pixel_is(px, 0, 255, 255, 255, 0));
    CHECK(pixel_is(px, 1, 255, 255, 255, 255));
    CHECK(pixel_is(px, 2, 255, 255, 255, 136));
}

TEST(dtx_decodes_dxt5_alpha)
{
    // a0 = 255 > a1 = 0: eight-step ramp. Pixel 0 index 0, pixel 1 index 1,
    // pixel 2 index 2 (6/7 * 255 = 218).
    const auto px = decode_rgba(Format::dxt5, 4, 4,
                                bytes({0xFF, 0x00, 0x88, 0x00, 0, 0, 0, 0,
                                       0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0}));
    CHECK(pixel_is(px, 0, 255, 255, 255, 255));
    CHECK(pixel_is(px, 1, 255, 255, 255, 0));
    CHECK(pixel_is(px, 2, 255, 255, 255, 218));
}

TEST(dtx_decode_tolerates_partial_blocks)
{
    // A 2x2 DXT1 mip holds 2 bytes by the engine rule: nothing decodable.
    const auto px = decode_rgba(Format::dxt1, 2, 2, bytes({1, 2}));
    CHECK(px.size() == 2 * 2 * 4);
    CHECK(pixel_is(px, 0, 0, 0, 0, 0));
}
