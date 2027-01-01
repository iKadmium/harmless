// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

// dtxtool: check and inspect .dtx textures inside .rez archives.
//
//   dtxtool scan <archive.rez>...
//       Opens every .dtx and prints counts by format, flags, mipmap count
//       and failure. Prints no texture data.
//   dtxtool bmp <archive.rez> <texture path> <out.bmp>
//       Decodes the largest mipmap to a 32-bit BMP. Do not commit the output:
//       it is game data.

#include <harmless/formats/dtx.h>
#include <harmless/formats/rez.h>
#include <harmless/platform/file_reader.h>

#include <SDL3/SDL_surface.h>

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>

namespace {

struct Opened {
    std::unique_ptr<harmless::platform::FileReader> file;
    harmless::rez::Archive archive;
};

std::optional<Opened> open_archive(const char* path)
{
    std::string error;
    auto file = harmless::platform::FileReader::open(path, &error);
    if (!file) {
        std::fprintf(stderr, "dtxtool: %s: %s\n", path, error.c_str());
        return std::nullopt;
    }
    auto archive = harmless::rez::Archive::open(*file);
    if (!archive) {
        std::fprintf(stderr, "dtxtool: %s: %s\n", path, harmless::rez::to_string(archive.error()));
        return std::nullopt;
    }
    return Opened{std::move(file), std::move(*archive)};
}

bool is_dtx(const std::string& path)
{
    return path.size() > 4 && harmless::fold_path(path.substr(path.size() - 4)) == ".dtx";
}

int scan(int count, char** paths)
{
    std::map<std::string, std::size_t> counts;
    std::size_t total = 0;
    std::size_t failed = 0;
    for (int i = 0; i < count; ++i) {
        auto opened = open_archive(paths[i]);
        if (!opened) {
            return 1;
        }
        for (const auto& e : opened->archive.entries()) {
            if (!is_dtx(e.path)) {
                continue;
            }
            ++total;
            harmless::RangeReader reader(*opened->file, e.offset, e.size);
            auto t = harmless::dtx::open(reader);
            if (!t) {
                ++failed;
                ++counts[std::string("failed: ") + harmless::dtx::to_string(t.error())];
                if (failed <= 10) {
                    std::fprintf(stderr, "  %s: %s\n", e.path.c_str(),
                                 harmless::dtx::to_string(t.error()));
                }
                continue;
            }
            ++counts[std::string("format ") + harmless::dtx::to_string(t->format) +
                     " (stored " + std::to_string(t->stored_format) + ")"];
            ++counts["mipmaps " + std::to_string(t->mipmaps.size())];
            if (t->trailing_bytes != 0) {
                ++counts["trailing bytes after sections"];
            }
            for (const auto& s : t->sections) {
                ++counts["section " + (s.type.empty() ? std::string("(unnamed)") : s.type)];
            }
            if (!t->cube_faces.empty()) {
                ++counts["cube map"];
            }
            for (unsigned bit = 0; bit < 32; ++bit) {
                if (t->flags & (1u << bit)) {
                    ++counts["flag bit " + std::to_string(bit)];
                }
            }
            if (t->section_count != 0) {
                ++counts["section count " + std::to_string(t->section_count)];
            }
            if (t->width > 1024 || t->height > 1024) {
                ++counts["larger than 1024"];
            }
        }
    }
    for (const auto& [what, n] : counts) {
        std::printf("%8zu  %s\n", n, what.c_str());
    }
    std::printf("%zu textures, %zu failed\n", total, failed);
    return failed == 0 ? 0 : 1;
}

int bmp(const char* archive_path, const char* texture, const char* out)
{
    auto opened = open_archive(archive_path);
    if (!opened) {
        return 1;
    }
    const auto* e = opened->archive.find(texture);
    if (!e) {
        std::fprintf(stderr, "dtxtool: no %s in %s\n", texture, archive_path);
        return 1;
    }
    harmless::RangeReader reader(*opened->file, e->offset, e->size);
    auto t = harmless::dtx::open(reader);
    if (!t) {
        std::fprintf(stderr, "dtxtool: %s: %s\n", texture, harmless::dtx::to_string(t.error()));
        return 1;
    }
    const auto& mip = t->mipmaps[0];
    auto data = harmless::dtx::read_mipmap(reader, mip);
    if (!data) {
        std::fprintf(stderr, "dtxtool: %s: %s\n", texture, harmless::dtx::to_string(data.error()));
        return 1;
    }
    std::vector<std::byte> palette;
    if (t->palette) {
        const auto& s = t->sections[*t->palette];
        auto p = harmless::dtx::read_bytes(reader, s.offset, s.size);
        if (!p) {
            std::fprintf(stderr, "dtxtool: %s: %s\n", texture, harmless::dtx::to_string(p.error()));
            return 1;
        }
        palette = std::move(*p);
    }
    auto rgba = harmless::dtx::decode_rgba(t->format, mip.width, mip.height, *data, palette);
    SDL_Surface* surface =
        SDL_CreateSurfaceFrom(static_cast<int>(mip.width), static_cast<int>(mip.height),
                              SDL_PIXELFORMAT_ABGR8888, rgba.data(), static_cast<int>(mip.width * 4));
    if (!surface || !SDL_SaveBMP(surface, out)) {
        std::fprintf(stderr, "dtxtool: %s: %s\n", out, SDL_GetError());
        SDL_DestroySurface(surface);
        return 1;
    }
    SDL_DestroySurface(surface);
    std::printf("%s: %ux%u %s, %zu mipmaps -> %s\n", texture, mip.width, mip.height,
                harmless::dtx::to_string(t->format), t->mipmaps.size(), out);
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc >= 3 && std::strcmp(argv[1], "scan") == 0) {
        return scan(argc - 2, argv + 2);
    }
    if (argc == 5 && std::strcmp(argv[1], "bmp") == 0) {
        return bmp(argv[2], argv[3], argv[4]);
    }
    std::fprintf(stderr, "usage: dtxtool scan <archive.rez>...\n"
                         "       dtxtool bmp <archive.rez> <texture path> <out.bmp>\n");
    return 2;
}
