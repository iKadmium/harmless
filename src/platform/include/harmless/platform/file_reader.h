// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#pragma once

#include <harmless/core/reader.h>

#include <memory>
#include <string>

namespace harmless::platform {

// A host file opened for reading. The path is a host path in UTF-8, not a
// game path: game paths go through the engine's file layer.
class FileReader final : public RandomAccessReader {
public:
    // Null on failure; error() then says why.
    static std::unique_ptr<FileReader> open(const char* path, std::string* error = nullptr);

    ~FileReader() override;
    FileReader(const FileReader&) = delete;
    FileReader& operator=(const FileReader&) = delete;

    std::uint64_t size() const override { return size_; }
    bool read_at(std::uint64_t offset, std::span<std::byte> dest) override;

private:
    struct Impl;
    FileReader(Impl* impl, std::uint64_t size) : impl_(impl), size_(size) {}

    Impl* impl_;
    std::uint64_t size_;
};

} // namespace harmless::platform
