// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#include <harmless/platform/canvas.h>

#include <SDL3/SDL.h>

#include <vector>

namespace harmless::platform {

struct Canvas::Impl {
    int width = 0;
    int height = 0;
    std::vector<std::byte> pixels;
    SDL_Surface* surface = nullptr;
    SDL_Renderer* renderer = nullptr;

    Impl() = default;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    ~Impl()
    {
        if (renderer) {
            SDL_DestroyRenderer(renderer);
        }
        SDL_DestroySurface(surface);
    }

    void set_color(Color c) { SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a); }
};

Canvas::Canvas(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Canvas::~Canvas() = default;

std::expected<std::unique_ptr<Canvas>, std::string> Canvas::create(int width, int height)
{
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096) {
        return std::unexpected("canvas: bad size");
    }
    auto impl = std::make_unique<Impl>();
    impl->width = width;
    impl->height = height;
    impl->pixels.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    impl->surface = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGBA32,
                                          impl->pixels.data(), width * 4);
    if (impl->surface) {
        impl->renderer = SDL_CreateSoftwareRenderer(impl->surface);
    }
    if (!impl->renderer) {
        return std::unexpected(std::string("canvas: ") + SDL_GetError());
    }
    return std::unique_ptr<Canvas>(new Canvas(std::move(impl)));
}

void Canvas::clear(Color color)
{
    impl_->set_color(color);
    SDL_RenderClear(impl_->renderer);
}

void Canvas::fill(float x, float y, float w, float h, Color color)
{
    impl_->set_color(color);
    const SDL_FRect rect{x, y, w, h};
    SDL_RenderFillRect(impl_->renderer, &rect);
}

void Canvas::text(float x, float y, const std::string& text, Color color)
{
    impl_->set_color(color);
    SDL_RenderDebugText(impl_->renderer, x, y, text.c_str());
}

int Canvas::width() const { return impl_->width; }
int Canvas::height() const { return impl_->height; }

std::span<const std::byte> Canvas::pixels()
{
    SDL_FlushRenderer(impl_->renderer); // drawing is queued until now
    return impl_->pixels;
}

} // namespace harmless::platform
