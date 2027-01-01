// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#include <harmless/formats/dtx.h>

#include <array>
#include <bit>
#include <cstring>

namespace harmless::dtx {
namespace {

constexpr std::int32_t supported_version = -5;
constexpr std::uint32_t max_dimension = 4096; // engines cap at 1024; allow more

std::uint16_t load_u16(const std::byte* p)
{
    return static_cast<std::uint16_t>(static_cast<unsigned>(p[0]) |
                                      static_cast<unsigned>(p[1]) << 8);
}

std::uint32_t load_u32(const std::byte* p)
{
    return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 |
           static_cast<std::uint32_t>(p[2]) << 16 | static_cast<std::uint32_t>(p[3]) << 24;
}

// RGB565 to 8-bit channels, replicating high bits into the low ones.
std::array<std::uint8_t, 3> unpack565(std::uint16_t c)
{
    const unsigned r = (c >> 11) & 0x1F;
    const unsigned g = (c >> 5) & 0x3F;
    const unsigned b = c & 0x1F;
    return {static_cast<std::uint8_t>((r << 3) | (r >> 2)),
            static_cast<std::uint8_t>((g << 2) | (g >> 4)),
            static_cast<std::uint8_t>((b << 3) | (b >> 2))};
}

// One 4x4 colour block (8 bytes) into px[16][4]. DXT1 blocks with c0 <= c1
// use three colours and transparent black; DXT3/5 colour blocks always use
// four.
void decode_color_block(const std::byte* p, std::uint8_t px[16][4], bool dxt1)
{
    const std::uint16_t c0 = load_u16(p);
    const std::uint16_t c1 = load_u16(p + 2);
    const auto a = unpack565(c0);
    const auto b = unpack565(c1);
    std::uint8_t colors[4][4];
    for (int i = 0; i < 3; ++i) {
        colors[0][i] = a[i];
        colors[1][i] = b[i];
    }
    colors[0][3] = colors[1][3] = 255;
    if (c0 > c1 || !dxt1) {
        for (int i = 0; i < 3; ++i) {
            colors[2][i] = static_cast<std::uint8_t>((2 * a[i] + b[i]) / 3);
            colors[3][i] = static_cast<std::uint8_t>((a[i] + 2 * b[i]) / 3);
        }
        colors[2][3] = colors[3][3] = 255;
    } else {
        for (int i = 0; i < 3; ++i) {
            colors[2][i] = static_cast<std::uint8_t>((a[i] + b[i]) / 2);
            colors[3][i] = 0;
        }
        colors[2][3] = 255;
        colors[3][3] = 0;
    }
    const std::uint32_t bits = load_u32(p + 4);
    for (int i = 0; i < 16; ++i) {
        std::memcpy(px[i], colors[(bits >> (2 * i)) & 3], 4);
    }
}

void decode_dxt3_alpha(const std::byte* p, std::uint8_t px[16][4])
{
    for (int i = 0; i < 16; ++i) {
        const unsigned nibble = (static_cast<unsigned>(p[i / 2]) >> (4 * (i % 2))) & 0xF;
        px[i][3] = static_cast<std::uint8_t>(nibble * 17);
    }
}

void decode_dxt5_alpha(const std::byte* p, std::uint8_t px[16][4])
{
    const unsigned a0 = static_cast<unsigned>(p[0]);
    const unsigned a1 = static_cast<unsigned>(p[1]);
    unsigned alpha[8] = {a0, a1};
    if (a0 > a1) {
        for (unsigned i = 1; i < 7; ++i) {
            alpha[i + 1] = ((7 - i) * a0 + i * a1) / 7;
        }
    } else {
        for (unsigned i = 1; i < 5; ++i) {
            alpha[i + 1] = ((5 - i) * a0 + i * a1) / 5;
        }
        alpha[6] = 0;
        alpha[7] = 255;
    }
    std::uint64_t bits = 0;
    for (int i = 0; i < 6; ++i) {
        bits |= static_cast<std::uint64_t>(p[2 + i]) << (8 * i);
    }
    for (int i = 0; i < 16; ++i) {
        px[i][3] = static_cast<std::uint8_t>(alpha[(bits >> (3 * i)) & 7]);
    }
}

} // namespace

const char* to_string(Error error)
{
    switch (error) {
    case Error::read_failed: return "read failed";
    case Error::not_dtx: return "not a .dtx texture";
    case Error::unsupported_version: return "unsupported .dtx version";
    case Error::unsupported_format: return "unsupported .dtx pixel format or layout";
    case Error::bad_header: return "bad .dtx header";
    case Error::truncated: return ".dtx mipmaps run past the end of the file";
    }
    return "unknown .dtx error";
}

const char* to_string(Format format)
{
    switch (format) {
    case Format::bgra8: return "BGRA8";
    case Format::dxt1: return "DXT1";
    case Format::dxt3: return "DXT3";
    case Format::dxt5: return "DXT5";
    case Format::palette8: return "palette8";
    }
    return "?";
}

std::uint64_t image_size(Format format, std::uint32_t width, std::uint32_t height)
{
    const std::uint64_t pixels = static_cast<std::uint64_t>(width) * height;
    switch (format) {
    case Format::bgra8: return pixels * 4;
    case Format::dxt1: return pixels / 2;
    case Format::dxt3:
    case Format::dxt5:
    case Format::palette8: return pixels;
    }
    return 0;
}

std::expected<Texture, Error> open(RandomAccessReader& reader)
{
    std::array<std::byte, header_size> h{};
    if (reader.size() < h.size()) {
        return std::unexpected(Error::not_dtx);
    }
    if (!reader.read_at(0, h)) {
        return std::unexpected(Error::read_failed);
    }
    if (load_u32(h.data()) != 0) {
        return std::unexpected(Error::not_dtx);
    }
    if (static_cast<std::int32_t>(load_u32(h.data() + 4)) != supported_version) {
        return std::unexpected(Error::unsupported_version);
    }

    Texture t;
    t.width = load_u16(h.data() + 8);
    t.height = load_u16(h.data() + 10);
    const unsigned mip_count = load_u16(h.data() + 12);
    t.section_count = load_u16(h.data() + 14);
    t.flags = load_u32(h.data() + 16);
    t.surface_flags = load_u32(h.data() + 20);
    const std::byte* extra = h.data() + 24;
    t.texture_group = static_cast<std::uint8_t>(extra[0]);
    t.mipmaps_to_use = static_cast<std::uint8_t>(extra[1]);
    t.stored_format = static_cast<std::uint8_t>(extra[2]);
    t.non_s3tc_mip_offset = static_cast<std::uint8_t>(extra[3]);
    t.ui_mip_offset = static_cast<std::uint8_t>(extra[4]);
    t.priority = static_cast<std::uint8_t>(extra[5]);
    t.detail_scale = std::bit_cast<float>(load_u32(extra + 6)) + 1.0f;
    t.detail_angle = static_cast<std::int16_t>(load_u16(extra + 10));
    const char* command = reinterpret_cast<const char*>(h.data() + 36);
    t.command.assign(command, strnlen(command, 128));

    if (t.width == 0 || t.height == 0 || t.width > max_dimension || t.height > max_dimension ||
        mip_count == 0 || mip_count > max_mipmaps) {
        return std::unexpected(Error::bad_header);
    }
    switch (t.stored_format) {
    case stored_format_default:
    case stored_format_32: t.format = Format::bgra8; break;
    case stored_format_dxt1: t.format = Format::dxt1; break;
    case stored_format_dxt3: t.format = Format::dxt3; break;
    case stored_format_dxt5: t.format = Format::dxt5; break;
    case stored_format_32p: t.format = Format::palette8; break;
    default: return std::unexpected(Error::unsupported_format);
    }

    const std::uint64_t total = reader.size();

    // One mipmap chain from offset; returns its end.
    auto lay_out = [&](std::uint64_t offset,
                       std::vector<Mipmap>& out) -> std::expected<std::uint64_t, Error> {
        std::uint32_t w = t.width;
        std::uint32_t hgt = t.height;
        for (unsigned i = 0; i < mip_count; ++i) {
            if (w == 0 || hgt == 0) {
                return std::unexpected(Error::bad_header);
            }
            const std::uint64_t size = image_size(t.format, w, hgt);
            if (size > total || offset > total - size) {
                return std::unexpected(Error::truncated);
            }
            out.push_back({w, hgt, offset, static_cast<std::uint32_t>(size)});
            offset += size;
            w /= 2;
            hgt /= 2;
        }
        return offset;
    };

    auto end = lay_out(header_size, t.mipmaps);
    if (!end) {
        return std::unexpected(end.error());
    }
    std::uint64_t offset = *end;

    // Sections, as far as whole section headers fit.
    while (total - offset >= section_header_size) {
        std::array<std::byte, section_header_size> sh{};
        if (!reader.read_at(offset, sh)) {
            return std::unexpected(Error::read_failed);
        }
        const char* type = reinterpret_cast<const char*>(sh.data());
        const char* name = reinterpret_cast<const char*>(sh.data() + 15);
        Section s;
        s.type.assign(type, strnlen(type, 15));
        s.name.assign(name, strnlen(name, 10));
        s.offset = offset + section_header_size;
        s.size = load_u32(sh.data() + 28);
        if (s.size > total - s.offset) {
            return std::unexpected(Error::truncated);
        }
        offset = s.offset + s.size;
        t.sections.push_back(std::move(s));
    }
    t.trailing_bytes = total - offset;

    for (std::size_t i = 0; i < t.sections.size(); ++i) {
        const Section& s = t.sections[i];
        if (s.type == "PALLETE32" && s.size == palette_size && !t.palette) {
            t.palette = i;
        }
        if (s.type == "CUBEMAPDATA" && (t.flags & flag_cubemap) != 0 && t.cube_faces.empty()) {
            std::uint64_t at = s.offset;
            for (int face = 0; face < 5; ++face) {
                t.cube_faces.emplace_back();
                auto face_end = lay_out(at, t.cube_faces.back());
                if (!face_end) {
                    return std::unexpected(face_end.error());
                }
                at = *face_end;
            }
            if (at != s.offset + s.size) {
                return std::unexpected(Error::unsupported_format);
            }
        }
    }
    if ((t.flags & flag_cubemap) != 0 && t.cube_faces.empty()) {
        return std::unexpected(Error::unsupported_format);
    }
    if (t.format == Format::palette8 && !t.palette) {
        return std::unexpected(Error::unsupported_format);
    }
    return t;
}

std::expected<std::vector<std::byte>, Error> read_bytes(RandomAccessReader& reader,
                                                        std::uint64_t offset, std::uint32_t size)
{
    std::vector<std::byte> data(size);
    if (!reader.read_at(offset, data)) {
        return std::unexpected(Error::read_failed);
    }
    return data;
}

std::vector<std::uint8_t> decode_rgba(Format format, std::uint32_t width, std::uint32_t height,
                                      std::span<const std::byte> data,
                                      std::span<const std::byte> palette)
{
    std::vector<std::uint8_t> out(static_cast<std::size_t>(width) * height * 4);
    if (format == Format::palette8) {
        if (palette.size() < palette_size) {
            return out;
        }
        const std::size_t n = std::min(out.size() / 4, data.size());
        for (std::size_t i = 0; i < n; ++i) {
            const std::byte* c = palette.data() + static_cast<std::size_t>(data[i]) * 4;
            out[i * 4 + 0] = static_cast<std::uint8_t>(c[2]);
            out[i * 4 + 1] = static_cast<std::uint8_t>(c[1]);
            out[i * 4 + 2] = static_cast<std::uint8_t>(c[0]);
            out[i * 4 + 3] = static_cast<std::uint8_t>(c[3]);
        }
        return out;
    }
    if (format == Format::bgra8) {
        const std::size_t n = std::min(out.size(), data.size()) / 4;
        for (std::size_t i = 0; i < n; ++i) {
            out[i * 4 + 0] = static_cast<std::uint8_t>(data[i * 4 + 2]);
            out[i * 4 + 1] = static_cast<std::uint8_t>(data[i * 4 + 1]);
            out[i * 4 + 2] = static_cast<std::uint8_t>(data[i * 4 + 0]);
            out[i * 4 + 3] = static_cast<std::uint8_t>(data[i * 4 + 3]);
        }
        return out;
    }

    const std::size_t block_bytes = format == Format::dxt1 ? 8 : 16;
    const std::uint32_t bw = (width + 3) / 4;
    const std::uint32_t bh = (height + 3) / 4;
    std::size_t at = 0;
    for (std::uint32_t by = 0; by < bh; ++by) {
        for (std::uint32_t bx = 0; bx < bw; ++bx, at += block_bytes) {
            if (at + block_bytes > data.size()) {
                return out; // the engines' size rule can leave partial data
            }
            std::uint8_t px[16][4];
            const std::byte* p = data.data() + at;
            if (format == Format::dxt1) {
                decode_color_block(p, px, true);
            } else {
                decode_color_block(p + 8, px, false);
                if (format == Format::dxt3) {
                    decode_dxt3_alpha(p, px);
                } else {
                    decode_dxt5_alpha(p, px);
                }
            }
            for (std::uint32_t y = 0; y < 4 && by * 4 + y < height; ++y) {
                for (std::uint32_t x = 0; x < 4 && bx * 4 + x < width; ++x) {
                    std::memcpy(&out[((by * 4 + y) * width + bx * 4 + x) * 4], px[y * 4 + x], 4);
                }
            }
        }
    }
    return out;
}

} // namespace harmless::dtx
