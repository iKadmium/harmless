// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#pragma once

#include <harmless/platform/application.h>
#include <harmless/platform/canvas.h>

#include <expected>
#include <memory>
#include <string>

namespace harmless::platform {

// Shows a Canvas in the window through SDL_GPU, scaled to fit.
//
// This exists to try SDL_GPU on real devices before choosing the graphics API
// (docs/architecture.md, decision 3). It is not the start of the renderer.
class Presenter {
public:
    // driver: "vulkan" or "direct3d12"; empty lets SDL choose.
    // The application must outlive the presenter.
    static std::expected<std::unique_ptr<Presenter>, std::string>
    create(Application& app, const std::string& driver = {});

    ~Presenter();
    Presenter(const Presenter&) = delete;
    Presenter& operator=(const Presenter&) = delete;

    // True if a frame was shown, false if there was nothing to draw on, as
    // when the window is minimised. If screenshot is set, also saves what was
    // drawn, read back from the GPU, as a BMP.
    std::expected<bool, std::string> present(Canvas& canvas, const std::string& screenshot = {});

    // Turning vsync off fails if the driver offers no such mode.
    bool set_vsync(bool on);

    // The graphics API, GPU and driver version.
    std::string description() const;
    // Size of the last frame, in pixels.
    int width() const;
    int height() const;

private:
    struct Impl;
    explicit Presenter(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace harmless::platform
