// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace harmless {

// Read-only bytes with random access: a host file, part of one, or memory.
// Not thread-safe.
class RandomAccessReader {
public:
    virtual ~RandomAccessReader() = default;

    virtual std::uint64_t size() const = 0;

    // Fills all of dest from offset. Returns false if that range is not
    // entirely inside the source or the read fails.
    virtual bool read_at(std::uint64_t offset, std::span<std::byte> dest) = 0;
};

// Reads from a buffer the caller keeps alive.
class MemoryReader final : public RandomAccessReader {
public:
    explicit MemoryReader(std::span<const std::byte> data) : data_(data) {}

    std::uint64_t size() const override { return data_.size(); }

    bool read_at(std::uint64_t offset, std::span<std::byte> dest) override
    {
        if (offset > data_.size() || dest.size() > data_.size() - offset) {
            return false;
        }
        if (!dest.empty()) {
            std::memcpy(dest.data(), data_.data() + offset, dest.size());
        }
        return true;
    }

private:
    std::span<const std::byte> data_;
};

// A window onto part of another reader, such as one file inside a disc image.
// The base reader must outlive it. A window that runs past the end of the
// base is clamped to it.
class RangeReader final : public RandomAccessReader {
public:
    RangeReader(RandomAccessReader& base, std::uint64_t offset, std::uint64_t size)
        : base_(&base), offset_(offset)
    {
        const std::uint64_t total = base.size();
        offset_ = offset < total ? offset : total;
        size_ = size < total - offset_ ? size : total - offset_;
    }

    std::uint64_t size() const override { return size_; }

    bool read_at(std::uint64_t offset, std::span<std::byte> dest) override
    {
        if (offset > size_ || dest.size() > size_ - offset) {
            return false;
        }
        return base_->read_at(offset_ + offset, dest);
    }

private:
    RandomAccessReader* base_;
    std::uint64_t offset_;
    std::uint64_t size_;
};

} // namespace harmless
