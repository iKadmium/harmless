// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#include <harmless/formats/rez.h>

#include <algorithm>
#include <array>
#include <unordered_set>

namespace harmless::rez {
namespace {

constexpr std::size_t header_text_size = 127;
constexpr std::size_t header_size = header_text_size + 3 * sizeof(std::uint32_t);
constexpr std::uint32_t entry_type_directory = 1;

// Limits against corrupt or hostile archives. Retail directories are far
// smaller (not yet measured; raise these if a real archive needs it).
constexpr std::uint32_t max_directory_bytes = 64u << 20;
constexpr std::size_t max_depth = 64;

std::uint32_t load_u32(const std::byte* p)
{
    return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 |
           static_cast<std::uint32_t>(p[2]) << 16 | static_cast<std::uint32_t>(p[3]) << 24;
}

bool extent_fits(std::uint64_t offset, std::uint64_t size, std::uint64_t total)
{
    return offset <= total && size <= total - offset;
}

// Cursor over one directory block. Every read is bounds-checked.
class Cursor {
public:
    explicit Cursor(std::span<const std::byte> data) : data_(data) {}

    bool at_end() const { return pos_ == data_.size(); }

    bool u32(std::uint32_t& out)
    {
        if (data_.size() - pos_ < 4) {
            return false;
        }
        out = load_u32(data_.data() + pos_);
        pos_ += 4;
        return true;
    }

    bool bytes(std::size_t n, const std::byte*& out)
    {
        if (data_.size() - pos_ < n) {
            return false;
        }
        out = data_.data() + pos_;
        pos_ += n;
        return true;
    }

    bool cstring(std::string& out)
    {
        auto rest = data_.subspan(pos_);
        auto nul = std::find(rest.begin(), rest.end(), std::byte{0});
        if (nul == rest.end()) {
            return false;
        }
        out.assign(reinterpret_cast<const char*>(rest.data()),
                   static_cast<std::size_t>(nul - rest.begin()));
        pos_ += out.size() + 1;
        return true;
    }

private:
    std::span<const std::byte> data_;
    std::size_t pos_ = 0;
};

struct PendingDirectory {
    std::uint32_t offset;
    std::uint32_t size;
    std::string prefix; // path of this directory, ending in '\' unless root
    std::size_t depth;
};

std::string extension_from_tag(const std::byte* tag)
{
    std::string ext;
    for (std::size_t i = 0; i < 4 && tag[i] != std::byte{0}; ++i) {
        ext.push_back(static_cast<char>(tag[i]));
    }
    std::reverse(ext.begin(), ext.end());
    return ext;
}

} // namespace

const char* to_string(Error error)
{
    switch (error) {
    case Error::read_failed: return "read failed";
    case Error::not_rez: return "not a .rez archive";
    case Error::unsupported_version: return "unsupported .rez version";
    case Error::corrupt_directory: return "corrupt .rez directory";
    case Error::bad_extent: return ".rez entry lies outside the archive";
    }
    return "unknown .rez error";
}

std::string fold_path(std::string_view path)
{
    std::string out;
    out.reserve(path.size());
    for (char c : path) {
        if (c == '/') {
            c = '\\';
        } else if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
        if (c == '\\' && out.empty()) {
            continue;
        }
        out.push_back(c);
    }
    return out;
}

std::expected<Archive, Error> Archive::open(RandomAccessReader& reader)
{
    const std::uint64_t total = reader.size();

    std::array<std::byte, header_size> header{};
    if (total < header.size()) {
        return std::unexpected(Error::not_rez);
    }
    if (!reader.read_at(0, header)) {
        return std::unexpected(Error::read_failed);
    }
    const std::string_view text(reinterpret_cast<const char*>(header.data()), header_text_size);
    if (text.find("RezMgr") == std::string_view::npos) {
        return std::unexpected(Error::not_rez);
    }
    const std::uint32_t version = load_u32(header.data() + header_text_size);
    if (version != 1) {
        return std::unexpected(Error::unsupported_version);
    }

    Archive archive(reader);
    std::vector<PendingDirectory> pending;
    pending.push_back({load_u32(header.data() + header_text_size + 4),
                       load_u32(header.data() + header_text_size + 8), {}, 0});
    std::unordered_set<std::uint32_t> visited;
    std::vector<std::byte> block;

    while (!pending.empty()) {
        PendingDirectory dir = std::move(pending.back());
        pending.pop_back();

        // Empty directories can share an offset with other blocks (24 in
        // NOLF2's GAME.REZ), so they are not subject to the cycle check.
        if (dir.size == 0) {
            if (dir.offset > total) {
                return std::unexpected(Error::bad_extent);
            }
            continue;
        }
        if (dir.depth > max_depth || !visited.insert(dir.offset).second ||
            dir.size > max_directory_bytes) {
            return std::unexpected(Error::corrupt_directory);
        }
        if (!extent_fits(dir.offset, dir.size, total)) {
            return std::unexpected(Error::bad_extent);
        }
        block.resize(dir.size);
        if (!reader.read_at(dir.offset, block)) {
            return std::unexpected(Error::read_failed);
        }

        // Subdirectories are listed after the directory's own files.
        std::vector<PendingDirectory> subdirs;
        Cursor cur(block);
        std::string name;
        std::string description;
        while (!cur.at_end()) {
            std::uint32_t type = 0;
            std::uint32_t offset = 0;
            std::uint32_t size = 0;
            std::uint32_t time = 0;
            if (!cur.u32(type) || !cur.u32(offset) || !cur.u32(size) || !cur.u32(time)) {
                return std::unexpected(Error::corrupt_directory);
            }
            if (type == entry_type_directory) {
                if (!cur.cstring(name)) {
                    return std::unexpected(Error::corrupt_directory);
                }
                subdirs.push_back({offset, size, dir.prefix + name + '\\', dir.depth + 1});
                continue;
            }

            std::uint32_t id = 0;
            const std::byte* tag = nullptr;
            std::uint32_t key_count = 0;
            const std::byte* keys = nullptr;
            if (!cur.u32(id) || !cur.bytes(4, tag) || !cur.u32(key_count) ||
                !cur.cstring(name) || !cur.cstring(description) ||
                key_count > max_directory_bytes / 4 || !cur.bytes(key_count * 4u, keys)) {
                return std::unexpected(Error::corrupt_directory);
            }
            if (!extent_fits(offset, size, total)) {
                return std::unexpected(Error::bad_extent);
            }

            Entry entry;
            entry.path = dir.prefix + name;
            if (std::string ext = extension_from_tag(tag); !ext.empty()) {
                entry.path += '.';
                entry.path += ext;
            }
            entry.offset = offset;
            entry.size = size;
            entry.time = time;
            entry.id = id;
            archive.index_.try_emplace(fold_path(entry.path), archive.entries_.size());
            archive.entries_.push_back(std::move(entry));
        }

        // Push in reverse so subdirectories are walked in stored order.
        for (auto it = subdirs.rbegin(); it != subdirs.rend(); ++it) {
            pending.push_back(std::move(*it));
        }
    }

    return archive;
}

const Entry* Archive::find(std::string_view path) const
{
    auto it = index_.find(fold_path(path));
    return it == index_.end() ? nullptr : &entries_[it->second];
}

std::expected<std::vector<std::byte>, Error> Archive::read(const Entry& entry) const
{
    if (!extent_fits(entry.offset, entry.size, reader_->size())) {
        return std::unexpected(Error::bad_extent);
    }
    std::vector<std::byte> data(entry.size);
    if (!reader_->read_at(entry.offset, data)) {
        return std::unexpected(Error::read_failed);
    }
    return data;
}

} // namespace harmless::rez
