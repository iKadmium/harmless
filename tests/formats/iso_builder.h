// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#pragma once

// Builds synthetic ISO 9660 images in memory for tests: a primary volume
// descriptor, optionally a Joliet one, and 2048-byte sectors. Only what the
// reader needs is filled in; ".." records point nowhere.

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace harmless::test {

struct IsoFile {
    std::string name; // Joliet name; upper-cased for the primary tree
    std::vector<std::byte> data;
    std::string short_name; // primary-tree name if not just upper case
    std::optional<std::uint32_t> stored_size;
};

struct IsoDir {
    std::string name;
    std::vector<IsoFile> files;
    std::vector<IsoDir> dirs;
};

constexpr std::size_t iso_sector = 2048;
constexpr std::size_t iso_pvd_at = 16 * iso_sector;
constexpr std::size_t iso_root_record_at = iso_pvd_at + 156;
// In any directory block built here, the first child record follows the
// 34-byte "." and ".." records.
constexpr std::size_t iso_first_child_record = 68;

inline void iso_set_u32_both(std::vector<std::byte>& b, std::size_t at, std::uint32_t v)
{
    for (int i = 0; i < 4; ++i) {
        b[at + i] = static_cast<std::byte>((v >> (8 * i)) & 0xFF);
        b[at + 7 - i] = static_cast<std::byte>((v >> (8 * i)) & 0xFF);
    }
}

inline std::uint32_t iso_get_u32(const std::vector<std::byte>& b, std::size_t at)
{
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
        v |= static_cast<std::uint32_t>(b[at + i]) << (8 * i);
    }
    return v;
}

class IsoBuilder {
public:
    std::vector<std::byte> build(const IsoDir& root, bool joliet)
    {
        img_.assign((joliet ? 19 : 18) * iso_sector, std::byte{0});
        const Extent primary = emit(root, false);
        write_descriptor(16, 1, primary, false);
        if (joliet) {
            const Extent j = emit(root, true);
            write_descriptor(17, 2, j, true);
        }
        write_descriptor(joliet ? 18 : 17, 255, {}, false);
        return img_;
    }

private:
    struct Extent {
        std::uint32_t lba = 0;
        std::uint32_t size = 0;
    };

    std::uint32_t append(const std::vector<std::byte>& data)
    {
        const auto lba = static_cast<std::uint32_t>(img_.size() / iso_sector);
        img_.insert(img_.end(), data.begin(), data.end());
        img_.resize((img_.size() + iso_sector - 1) / iso_sector * iso_sector);
        return lba;
    }

    static std::vector<std::byte> name_bytes(const std::string& name, bool joliet)
    {
        std::vector<std::byte> out;
        for (char c : name) {
            if (joliet) {
                out.push_back(std::byte{0});
                out.push_back(static_cast<std::byte>(c));
            } else {
                const char u = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
                out.push_back(static_cast<std::byte>(u));
            }
        }
        return out;
    }

    static void add_record(std::vector<std::byte>& block, Extent e, std::uint8_t flags,
                           const std::vector<std::byte>& name)
    {
        const std::size_t len = 33 + name.size() + (name.size() % 2 == 0 ? 1 : 0);
        if (block.size() % iso_sector + len > iso_sector) {
            block.resize((block.size() / iso_sector + 1) * iso_sector);
        }
        std::vector<std::byte> r(len);
        r[0] = static_cast<std::byte>(len);
        iso_set_u32_both(r, 2, e.lba);
        iso_set_u32_both(r, 10, e.size);
        r[25] = static_cast<std::byte>(flags);
        r[28] = std::byte{1}; // volume sequence number, both-endian 16-bit
        r[31] = std::byte{1};
        r[32] = static_cast<std::byte>(name.size());
        std::copy(name.begin(), name.end(), r.begin() + 33);
        block.insert(block.end(), r.begin(), r.end());
    }

    Extent emit(const IsoDir& dir, bool joliet)
    {
        std::vector<Extent> files;
        for (const IsoFile& f : dir.files) {
            Extent e;
            if (joliet) {
                e = file_extents_.at(&f);
            } else {
                e.lba = f.data.empty() ? 0 : append(f.data);
                e.size = f.stored_size.value_or(static_cast<std::uint32_t>(f.data.size()));
                file_extents_[&f] = e;
            }
            files.push_back(e);
        }
        std::vector<Extent> dirs;
        for (const IsoDir& d : dir.dirs) {
            dirs.push_back(emit(d, joliet));
        }

        std::vector<std::byte> block;
        add_record(block, {}, 0x02, {std::byte{0}});
        add_record(block, {}, 0x02, {std::byte{1}});
        for (std::size_t i = 0; i < dir.files.size(); ++i) {
            const IsoFile& f = dir.files[i];
            const std::string n =
                (joliet || f.short_name.empty() ? f.name : f.short_name) + ";1";
            add_record(block, files[i], 0, name_bytes(n, joliet));
        }
        for (std::size_t i = 0; i < dir.dirs.size(); ++i) {
            add_record(block, dirs[i], 0x02, name_bytes(dir.dirs[i].name, joliet));
        }
        block.resize((block.size() + iso_sector - 1) / iso_sector * iso_sector);
        return {append(block), static_cast<std::uint32_t>(block.size())};
    }

    void write_descriptor(std::size_t sector, std::uint8_t type, Extent root, bool joliet)
    {
        std::byte* d = img_.data() + sector * iso_sector;
        d[0] = static_cast<std::byte>(type);
        const char* magic = "CD001";
        for (int i = 0; i < 5; ++i) {
            d[1 + i] = static_cast<std::byte>(magic[i]);
        }
        d[6] = std::byte{1};
        if (type == 255) {
            return;
        }
        if (joliet) {
            d[88] = std::byte{'%'};
            d[89] = std::byte{'/'};
            d[90] = std::byte{'E'};
        }
        d[128] = std::byte{0x00}; // logical block size 2048, both-endian
        d[129] = std::byte{0x08};
        d[130] = std::byte{0x08};
        d[131] = std::byte{0x00};
        std::vector<std::byte> rec;
        add_record(rec, root, 0x02, {std::byte{0}});
        std::copy(rec.begin(), rec.end(), d + 156);
    }

    std::vector<std::byte> img_;
    std::map<const IsoFile*, Extent> file_extents_;
};

inline std::vector<std::byte> build_iso(const IsoDir& root, bool joliet = false)
{
    return IsoBuilder().build(root, joliet);
}

} // namespace harmless::test
