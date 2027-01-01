// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>

namespace harmless::platform {

struct Color {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;
};

// A small image drawn on the CPU, for diagnostics that must work before, or
// without, a renderer. Show it with Presenter. Not for game graphics.
class Canvas {
public:
    static std::expected<std::unique_ptr<Canvas>, std::string> create(int width, int height);

    ~Canvas();
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    void clear(Color color);
    void fill(float x, float y, float w, float h, Color color);
    // ASCII, 8x8 pixels a character.
    void text(float x, float y, const std::string& text, Color color);

    int width() const;
    int height() const;
    // RGBA, 4 bytes per pixel, rows top to bottom with no gaps.
    std::span<const std::byte> pixels();

private:
    struct Impl;
    explicit Canvas(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace harmless::platform
