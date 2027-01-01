// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#include <harmless/platform/presenter.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>

namespace harmless::platform {
namespace {

// Byte order R, G, B, A, as Canvas uses.
constexpr SDL_GPUTextureFormat texture_format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

std::string sdl_error(const char* what) { return std::string(what) + ": " + SDL_GetError(); }

// A source image centred in an area: whole multiples when it fits, so that
// pixels stay sharp, and shrunk to fit otherwise.
struct Placement {
    Uint32 x, y, w, h;
};
Placement place(Uint32 sw, Uint32 sh, Uint32 dw, Uint32 dh)
{
    float scale = std::min(static_cast<float>(dw) / static_cast<float>(sw),
                           static_cast<float>(dh) / static_cast<float>(sh));
    if (scale >= 1.0f) {
        scale = SDL_floorf(scale);
    }
    const Uint32 w = std::clamp<Uint32>(static_cast<Uint32>(static_cast<float>(sw) * scale), 1, dw);
    const Uint32 h = std::clamp<Uint32>(static_cast<Uint32>(static_cast<float>(sh) * scale), 1, dh);
    return {(dw - w) / 2, (dh - h) / 2, w, h};
}

} // namespace

struct Presenter::Impl {
    SDL_Window* window = nullptr;
    SDL_GPUDevice* device = nullptr;
    bool claimed = false;
    SDL_GPUTexture* source = nullptr; // the canvas
    SDL_GPUTransferBuffer* upload = nullptr;
    Uint32 source_w = 0;
    Uint32 source_h = 0;
    SDL_GPUTexture* target = nullptr; // the frame, before it goes to the window
    Uint32 target_w = 0;
    Uint32 target_h = 0;

    Impl() = default;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    ~Impl()
    {
        if (!device) {
            return;
        }
        SDL_WaitForGPUIdle(device);
        release(source);
        release(target);
        release(upload);
        if (claimed) {
            SDL_ReleaseWindowFromGPUDevice(device, window);
        }
        SDL_DestroyGPUDevice(device);
    }

    // SDL keeps a released resource alive until the GPU has finished with it.
    void release(SDL_GPUTexture*& texture)
    {
        if (texture) {
            SDL_ReleaseGPUTexture(device, texture);
            texture = nullptr;
        }
    }
    void release(SDL_GPUTransferBuffer*& buffer)
    {
        if (buffer) {
            SDL_ReleaseGPUTransferBuffer(device, buffer);
            buffer = nullptr;
        }
    }

    SDL_GPUTexture* create_texture(Uint32 w, Uint32 h)
    {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = texture_format;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        info.width = w;
        info.height = h;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        return SDL_CreateGPUTexture(device, &info);
    }

    bool prepare_source(Uint32 w, Uint32 h)
    {
        if (source && upload && source_w == w && source_h == h) {
            return true;
        }
        release(source);
        release(upload);
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        info.size = w * h * 4;
        source = create_texture(w, h);
        upload = SDL_CreateGPUTransferBuffer(device, &info);
        source_w = w;
        source_h = h;
        return source && upload;
    }

    bool prepare_target(Uint32 w, Uint32 h)
    {
        if (target && target_w == w && target_h == h) {
            return true;
        }
        release(target);
        target = create_texture(w, h);
        target_w = w;
        target_h = h;
        return target != nullptr;
    }

    std::expected<void, std::string> save_target(SDL_GPUCommandBuffer* commands,
                                                 const std::string& path);
};

// Submits the command buffer, then reads the target back.
std::expected<void, std::string> Presenter::Impl::save_target(SDL_GPUCommandBuffer* commands,
                                                              const std::string& path)
{
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = target_w * target_h * 4;
    SDL_GPUTransferBuffer* download = SDL_CreateGPUTransferBuffer(device, &info);
    if (!download) {
        auto error = sdl_error("screenshot buffer");
        SDL_SubmitGPUCommandBuffer(commands);
        return std::unexpected(std::move(error));
    }

    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);
    SDL_GPUTextureRegion region{};
    region.texture = target;
    region.w = target_w;
    region.h = target_h;
    region.d = 1;
    SDL_GPUTextureTransferInfo destination{};
    destination.transfer_buffer = download;
    SDL_DownloadFromGPUTexture(pass, &region, &destination);
    SDL_EndGPUCopyPass(pass);

    std::expected<void, std::string> result;
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
    void* data = nullptr;
    if (fence && SDL_WaitForGPUFences(device, true, &fence, 1)) {
        data = SDL_MapGPUTransferBuffer(device, download, false);
    }
    if (data) {
        SDL_Surface* surface =
            SDL_CreateSurfaceFrom(static_cast<int>(target_w), static_cast<int>(target_h),
                                  SDL_PIXELFORMAT_RGBA32, data, static_cast<int>(target_w * 4));
        if (!surface || !SDL_SaveBMP(surface, path.c_str())) {
            result = std::unexpected(sdl_error("screenshot"));
        }
        SDL_DestroySurface(surface);
        SDL_UnmapGPUTransferBuffer(device, download);
    } else {
        result = std::unexpected(sdl_error("screenshot"));
    }
    if (fence) {
        SDL_ReleaseGPUFence(device, fence);
    }
    release(download);
    return result;
}

Presenter::Presenter(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Presenter::~Presenter() = default;

std::expected<std::unique_ptr<Presenter>, std::string>
Presenter::create(Application& app, const std::string& driver)
{
    auto impl = std::make_unique<Impl>();
    impl->window = app.window();
#ifdef NDEBUG
    const bool debug = false;
#else
    const bool debug = true; // uses validation layers if they are installed
#endif
    impl->device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL,
                                       debug, driver.empty() ? nullptr : driver.c_str());
    if (!impl->device) {
        return std::unexpected(sdl_error("GPU device"));
    }
    impl->claimed = SDL_ClaimWindowForGPUDevice(impl->device, impl->window);
    if (!impl->claimed) {
        return std::unexpected(sdl_error("GPU window"));
    }
    return std::unique_ptr<Presenter>(new Presenter(std::move(impl)));
}

std::expected<bool, std::string> Presenter::present(Canvas& canvas, const std::string& screenshot)
{
    Impl& p = *impl_;
    const auto cw = static_cast<Uint32>(canvas.width());
    const auto ch = static_cast<Uint32>(canvas.height());
    if (!p.prepare_source(cw, ch)) {
        return std::unexpected(sdl_error("canvas texture"));
    }
    const auto pixels = canvas.pixels();
    void* mapped = SDL_MapGPUTransferBuffer(p.device, p.upload, true);
    if (!mapped) {
        return std::unexpected(sdl_error("canvas upload"));
    }
    std::memcpy(mapped, pixels.data(), pixels.size());
    SDL_UnmapGPUTransferBuffer(p.device, p.upload);

    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(p.device);
    if (!commands) {
        return std::unexpected(sdl_error("command buffer"));
    }
    SDL_GPUTexture* swapchain = nullptr;
    Uint32 w = 0;
    Uint32 h = 0;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(commands, p.window, &swapchain, &w, &h)) {
        auto error = sdl_error("swapchain");
        SDL_CancelGPUCommandBuffer(commands);
        return std::unexpected(std::move(error));
    }
    if (!swapchain) {
        SDL_SubmitGPUCommandBuffer(commands);
        return false;
    }
    if (!p.prepare_target(w, h)) {
        auto error = sdl_error("frame texture");
        SDL_SubmitGPUCommandBuffer(commands); // cannot cancel once acquired
        return std::unexpected(std::move(error));
    }

    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);
    SDL_GPUTextureTransferInfo from{};
    from.transfer_buffer = p.upload;
    SDL_GPUTextureRegion to{};
    to.texture = p.source;
    to.w = cw;
    to.h = ch;
    to.d = 1;
    SDL_UploadToGPUTexture(pass, &from, &to, true);
    SDL_EndGPUCopyPass(pass);

    const Placement at = place(cw, ch, w, h);
    SDL_GPUBlitInfo blit{};
    blit.source.texture = p.source;
    blit.source.w = cw;
    blit.source.h = ch;
    blit.destination.texture = p.target;
    blit.destination.x = at.x;
    blit.destination.y = at.y;
    blit.destination.w = at.w;
    blit.destination.h = at.h;
    blit.load_op = SDL_GPU_LOADOP_CLEAR;
    blit.clear_color = {0.05f, 0.05f, 0.08f, 1.0f};
    blit.filter = at.w < cw ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
    blit.cycle = true;
    SDL_BlitGPUTexture(commands, &blit);

    SDL_GPUBlitInfo show{};
    show.source.texture = p.target;
    show.source.w = w;
    show.source.h = h;
    show.destination.texture = swapchain;
    show.destination.w = w;
    show.destination.h = h;
    show.load_op = SDL_GPU_LOADOP_DONT_CARE;
    show.filter = SDL_GPU_FILTER_NEAREST;
    SDL_BlitGPUTexture(commands, &show);

    if (!screenshot.empty()) {
        if (auto saved = p.save_target(commands, screenshot); !saved) {
            return std::unexpected(saved.error());
        }
        return true;
    }
    if (!SDL_SubmitGPUCommandBuffer(commands)) {
        return std::unexpected(sdl_error("submit"));
    }
    return true;
}

bool Presenter::set_vsync(bool on)
{
    SDL_GPUPresentMode mode = SDL_GPU_PRESENTMODE_VSYNC; // always supported
    if (!on) {
        if (SDL_WindowSupportsGPUPresentMode(impl_->device, impl_->window,
                                             SDL_GPU_PRESENTMODE_IMMEDIATE)) {
            mode = SDL_GPU_PRESENTMODE_IMMEDIATE;
        } else if (SDL_WindowSupportsGPUPresentMode(impl_->device, impl_->window,
                                                    SDL_GPU_PRESENTMODE_MAILBOX)) {
            mode = SDL_GPU_PRESENTMODE_MAILBOX;
        } else {
            return false;
        }
    }
    return SDL_SetGPUSwapchainParameters(impl_->device, impl_->window,
                                         SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode);
}

std::string Presenter::description() const
{
    const SDL_PropertiesID props = SDL_GetGPUDeviceProperties(impl_->device);
    std::string out = SDL_GetGPUDeviceDriver(impl_->device);
    out += std::string(", ") +
           SDL_GetStringProperty(props, SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown GPU");
    if (const char* version =
            SDL_GetStringProperty(props, SDL_PROP_GPU_DEVICE_DRIVER_VERSION_STRING, nullptr)) {
        out += std::string(", driver ") + version;
    }
    return out;
}

int Presenter::width() const { return static_cast<int>(impl_->target_w); }
int Presenter::height() const { return static_cast<int>(impl_->target_h); }

} // namespace harmless::platform
