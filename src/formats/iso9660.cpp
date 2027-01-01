// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#include <harmless/formats/iso9660.h>

#include <array>
#include <cstring>
#include <unordered_set>

namespace harmless::iso9660 {
namespace {

constexpr std::uint64_t sector_size = 2048;
constexpr std::uint64_t first_descriptor_sector = 16;
constexpr int max_descriptors = 64;

// Limits against corrupt or hostile images.
constexpr std::uint32_t max_directory_bytes = 16u << 20;
constexpr std::size_t max_depth = 64;

constexpr std::size_t record_min_size = 33;
constexpr std::uint8_t flag_directory = 0x02;
constexpr std::uint8_t flag_multi_extent = 0x80;

std::uint32_t load_u32_le(const std::byte* p)
{
    return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 |
           static_cast<std::uint32_t>(p[2]) << 16 | static_cast<std::uint32_t>(p[3]) << 24;
}

std::uint16_t load_u16_le(const std::byte* p)
{
    return static_cast<std::uint16_t>(static_cast<unsigned>(p[0]) |
                                      static_cast<unsigned>(p[1]) << 8);
}

bool extent_fits(std::uint64_t offset, std::uint64_t size, std::uint64_t total)
{
    return offset <= total && size <= total - offset;
}

// One directory record's fields that matter here.
struct Record {
    std::uint32_t lba;
    std::uint32_t size;
    std::uint8_t flags;
    std::uint8_t unit_size; // interleaving
    std::span<const std::byte> name;
};

Record parse_record(std::span<const std::byte> r)
{
    const auto name_len = static_cast<std::size_t>(r[32]);
    return {load_u32_le(r.data() + 2), load_u32_le(r.data() + 10),
            static_cast<std::uint8_t>(r[25]), static_cast<std::uint8_t>(r[26]),
            r.subspan(33, name_len)};
}

void append_utf8(std::string& out, std::uint32_t cp)
{
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

// Joliet names are UCS-2 (in practice UTF-16), big-endian.
std::string decode_joliet(std::span<const std::byte> name)
{
    std::string out;
    for (std::size_t i = 0; i + 1 < name.size(); i += 2) {
        std::uint32_t u = static_cast<std::uint32_t>(name[i]) << 8 |
                          static_cast<std::uint32_t>(name[i + 1]);
        if (u >= 0xD800 && u < 0xDC00 && i + 3 < name.size()) {
            const std::uint32_t lo = static_cast<std::uint32_t>(name[i + 2]) << 8 |
                                     static_cast<std::uint32_t>(name[i + 3]);
            if (lo >= 0xDC00 && lo < 0xE000) {
                u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                i += 2;
            }
        }
        append_utf8(out, u);
    }
    return out;
}

// "NAME.EXT;1" -> "NAME.EXT", "README.;1" -> "README".
std::string clean_name(std::string name)
{
    if (auto semi = name.rfind(';'); semi != std::string::npos) {
        bool digits = semi + 1 < name.size();
        for (std::size_t i = semi + 1; i < name.size(); ++i) {
            digits = digits && name[i] >= '0' && name[i] <= '9';
        }
        if (digits) {
            name.resize(semi);
        }
    }
    if (!name.empty() && name.back() == '.') {
        name.pop_back();
    }
    return name;
}

struct PendingDirectory {
    std::uint32_t lba;
    std::uint32_t size;
    std::string prefix;
    std::size_t depth;
};

} // namespace

const char* to_string(Error error)
{
    switch (error) {
    case Error::read_failed: return "read failed";
    case Error::not_iso: return "not an ISO 9660 image";
    case Error::unsupported: return "unsupported ISO 9660 feature";
    case Error::corrupt_directory: return "corrupt ISO 9660 directory";
    case Error::bad_extent: return "ISO 9660 entry lies outside the image";
    }
    return "unknown ISO 9660 error";
}

std::expected<Image, Error> Image::open(RandomAccessReader& reader)
{
    const std::uint64_t total = reader.size();

    std::array<std::byte, record_min_size + 1> root_record{};
    bool have_primary = false;
    bool have_joliet = false;
    std::array<std::byte, sector_size> sector{};

    for (int i = 0; i < max_descriptors; ++i) {
        const std::uint64_t at = (first_descriptor_sector + i) * sector_size;
        if (!extent_fits(at, sector_size, total)) {
            return std::unexpected(Error::not_iso);
        }
        if (!reader.read_at(at, sector)) {
            return std::unexpected(Error::read_failed);
        }
        if (std::memcmp(sector.data() + 1, "CD001", 5) != 0) {
            return std::unexpected(Error::not_iso);
        }
        const auto type = static_cast<std::uint8_t>(sector[0]);
        if (type == 255) {
            break;
        }
        const bool is_joliet =
            type == 2 && sector[88] == std::byte{'%'} && sector[89] == std::byte{'/'} &&
            (sector[90] == std::byte{'@'} || sector[90] == std::byte{'C'} ||
             sector[90] == std::byte{'E'});
        if ((type == 1 && !have_primary) || (is_joliet && !have_joliet)) {
            if (load_u16_le(sector.data() + 128) != sector_size) {
                return std::unexpected(Error::unsupported);
            }
            // Joliet, when present, replaces the primary tree's 8.3 names.
            if (is_joliet || !have_joliet) {
                std::memcpy(root_record.data(), sector.data() + 156, root_record.size());
            }
            have_primary = have_primary || type == 1;
            have_joliet = have_joliet || is_joliet;
        }
    }
    if (!have_primary) {
        return std::unexpected(Error::not_iso);
    }

    Image image(reader);
    image.joliet_ = have_joliet;
    const Record root = parse_record(root_record);
    std::vector<PendingDirectory> pending{{root.lba, root.size, {}, 0}};
    std::unordered_set<std::uint32_t> visited;
    std::vector<std::byte> block;

    while (!pending.empty()) {
        PendingDirectory dir = std::move(pending.back());
        pending.pop_back();

        if (dir.depth > max_depth || !visited.insert(dir.lba).second ||
            dir.size > max_directory_bytes) {
            return std::unexpected(Error::corrupt_directory);
        }
        const std::uint64_t dir_offset = dir.lba * sector_size;
        if (!extent_fits(dir_offset, dir.size, total)) {
            return std::unexpected(Error::bad_extent);
        }
        block.resize(dir.size);
        if (!reader.read_at(dir_offset, block)) {
            return std::unexpected(Error::read_failed);
        }

        std::vector<PendingDirectory> subdirs;
        std::size_t pos = 0;
        while (pos < block.size()) {
            const auto len = static_cast<std::size_t>(block[pos]);
            if (len == 0) {
                // Records never cross a sector; the rest of this one is padding.
                pos = (pos / sector_size + 1) * sector_size;
                continue;
            }
            if (len < record_min_size || len > block.size() - pos) {
                return std::unexpected(Error::corrupt_directory);
            }
            const auto raw = std::span<const std::byte>(block).subspan(pos, len);
            pos += len;
            if (static_cast<std::size_t>(raw[32]) > len - record_min_size) {
                return std::unexpected(Error::corrupt_directory);
            }
            const Record rec = parse_record(raw);

            // "." and "..".
            if (rec.name.size() == 1 &&
                (rec.name[0] == std::byte{0} || rec.name[0] == std::byte{1})) {
                continue;
            }
            if ((rec.flags & flag_multi_extent) != 0 || rec.unit_size != 0) {
                return std::unexpected(Error::unsupported);
            }

            std::string name =
                have_joliet ? decode_joliet(rec.name)
                            : std::string(reinterpret_cast<const char*>(rec.name.data()),
                                          rec.name.size());
            if ((rec.flags & flag_directory) != 0) {
                subdirs.push_back({rec.lba, rec.size, dir.prefix + name + '\\', dir.depth + 1});
                continue;
            }

            Entry entry;
            entry.path = dir.prefix + clean_name(std::move(name));
            entry.offset = rec.size == 0 ? 0 : rec.lba * sector_size;
            entry.size = rec.size;
            if (!extent_fits(entry.offset, entry.size, total)) {
                return std::unexpected(Error::bad_extent);
            }
            image.index_.try_emplace(fold_path(entry.path), image.entries_.size());
            image.entries_.push_back(std::move(entry));
        }

        for (auto it = subdirs.rbegin(); it != subdirs.rend(); ++it) {
            pending.push_back(std::move(*it));
        }
    }

    return image;
}

const Entry* Image::find(std::string_view path) const
{
    auto it = index_.find(fold_path(path));
    return it == index_.end() ? nullptr : &entries_[it->second];
}

} // namespace harmless::iso9660
