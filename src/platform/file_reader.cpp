// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#include <harmless/platform/file_reader.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_iostream.h>

namespace harmless::platform {

struct FileReader::Impl {
    SDL_IOStream* io;
};

std::unique_ptr<FileReader> FileReader::open(const char* path, std::string* error)
{
    SDL_IOStream* io = SDL_IOFromFile(path, "rb");
    if (!io) {
        if (error) {
            *error = SDL_GetError();
        }
        return nullptr;
    }
    const Sint64 size = SDL_GetIOSize(io);
    if (size < 0) {
        if (error) {
            *error = SDL_GetError();
        }
        SDL_CloseIO(io);
        return nullptr;
    }
    return std::unique_ptr<FileReader>(
        new FileReader(new Impl{io}, static_cast<std::uint64_t>(size)));
}

FileReader::~FileReader()
{
    SDL_CloseIO(impl_->io);
    delete impl_;
}

bool FileReader::read_at(std::uint64_t offset, std::span<std::byte> dest)
{
    if (offset > size_ || dest.size() > size_ - offset) {
        return false;
    }
    if (dest.empty()) {
        return true;
    }
    if (SDL_SeekIO(impl_->io, static_cast<Sint64>(offset), SDL_IO_SEEK_SET) < 0) {
        return false;
    }
    return SDL_ReadIO(impl_->io, dest.data(), dest.size()) == dest.size();
}

} // namespace harmless::platform
