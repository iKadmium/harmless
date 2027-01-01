// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#pragma once

#include <harmless/platform/event.h>

#include <cstdint>
#include <expected>
#include <memory>
#include <string>

struct SDL_Window;

namespace harmless::platform {

struct ApplicationConfig {
    std::string title = "HARMless";
    // Size of the window. Android always uses the whole screen.
    int width = 1280;
    int height = 720;
    bool headless = false; // no real window or display, for tests
};

// The window, its events and the clock. Create one, on the main thread.
class Application {
public:
    static std::expected<std::unique_ptr<Application>, std::string>
    create(const ApplicationConfig& config);

    ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    // Takes the next event. Returns false when there are none left.
    bool poll(Event& event);
    // The same, but sleeps until there is one. For use while suspended.
    bool wait(Event& event);

    void toggle_fullscreen();
    // Hides the pointer and reports only movement, for looking around.
    bool set_mouse_captured(bool captured);

    // Empty if the pad is unknown.
    std::string gamepad_name(std::uint32_t device) const;
    static std::string key_name(int code);

    static std::uint64_t now_ns();
    static void sleep_ns(std::uint64_t ns);

    // For the platform layer's own use.
    SDL_Window* window() const;

private:
    struct Impl;
    explicit Application(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace harmless::platform
