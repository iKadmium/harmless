// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#include <harmless/platform/application.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <map>
#include <optional>

namespace harmless::platform {

// event.h promises these values; SDL's are part of its stable ABI.
static_assert(int(GamepadButton::south) == SDL_GAMEPAD_BUTTON_SOUTH);
static_assert(int(GamepadButton::left_stick) == SDL_GAMEPAD_BUTTON_LEFT_STICK);
static_assert(int(GamepadButton::dpad_right) == SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
static_assert(int(GamepadAxis::left_x) == SDL_GAMEPAD_AXIS_LEFTX);
static_assert(int(GamepadAxis::right_trigger) == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
static_assert(gamepad_axis_count == SDL_GAMEPAD_AXIS_COUNT);

struct Application::Impl {
    SDL_Window* window = nullptr;
    std::map<SDL_JoystickID, SDL_Gamepad*> gamepads;
    Uint32 lifecycle_event = 0; // our own event type; user.code is an EventType

    Impl() = default;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    ~Impl()
    {
        SDL_RemoveEventWatch(watch, this);
        for (const auto& [id, pad] : gamepads) {
            SDL_CloseGamepad(pad);
        }
        if (window) {
            SDL_DestroyWindow(window);
        }
        SDL_Quit();
    }

    std::optional<Event> translate(const SDL_Event& e);

    // SDL announces going to and from the background only to event watches, not
    // in the queue, so queue events of our own. They keep their place in order.
    static bool SDLCALL watch(void* self, SDL_Event* e)
    {
        EventType type;
        if (e->type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
            type = EventType::suspend;
        } else if (e->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
            type = EventType::resume;
        } else {
            return true;
        }
        SDL_Event queued{};
        queued.type = static_cast<Impl*>(self)->lifecycle_event;
        queued.user.code = static_cast<Sint32>(type);
        SDL_PushEvent(&queued);
        return true;
    }
};

// Empty for events we do not report.
std::optional<Event> Application::Impl::translate(const SDL_Event& e)
{
    Event out;
    if (e.type == lifecycle_event) {
        out.type = static_cast<EventType>(e.user.code);
        return out;
    }
    switch (e.type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_TERMINATING:
        out.type = EventType::quit;
        return out;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        out.type = EventType::resize;
        out.x = static_cast<float>(e.window.data1);
        out.y = static_cast<float>(e.window.data2);
        return out;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        out.type = EventType::key;
        out.code = e.key.scancode; // SDL scancodes are USB HID usages
        out.down = e.key.down;
        out.repeat = e.key.repeat;
        return out;
    case SDL_EVENT_MOUSE_MOTION:
        out.type = EventType::mouse_move;
        out.x = e.motion.x;
        out.y = e.motion.y;
        out.dx = e.motion.xrel;
        out.dy = e.motion.yrel;
        return out;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        out.type = EventType::mouse_button;
        out.code = e.button.button;
        out.down = e.button.down;
        out.x = e.button.x;
        out.y = e.button.y;
        return out;
    case SDL_EVENT_MOUSE_WHEEL:
        out.type = EventType::mouse_wheel;
        out.dx = e.wheel.x;
        out.dy = e.wheel.y;
        return out;
    case SDL_EVENT_GAMEPAD_ADDED: {
        if (gamepads.contains(e.gdevice.which)) {
            return std::nullopt;
        }
        SDL_Gamepad* pad = SDL_OpenGamepad(e.gdevice.which);
        if (!pad) {
            SDL_Log("Could not open gamepad: %s", SDL_GetError());
            return std::nullopt;
        }
        gamepads.emplace(e.gdevice.which, pad);
        out.type = EventType::gamepad_added;
        out.device = e.gdevice.which;
        return out;
    }
    case SDL_EVENT_GAMEPAD_REMOVED: {
        const auto it = gamepads.find(e.gdevice.which);
        if (it == gamepads.end()) {
            return std::nullopt;
        }
        SDL_CloseGamepad(it->second);
        gamepads.erase(it);
        out.type = EventType::gamepad_removed;
        out.device = e.gdevice.which;
        return out;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        out.type = EventType::gamepad_button;
        out.device = e.gbutton.which;
        out.code = e.gbutton.button;
        out.down = e.gbutton.down;
        return out;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        out.type = EventType::gamepad_axis;
        out.device = e.gaxis.which;
        out.code = e.gaxis.axis;
        // -32768 to 32767, so clamp to keep both ends at exactly 1.
        out.x = std::max(-1.0f, static_cast<float>(e.gaxis.value) / 32767.0f);
        return out;
    default:
        return std::nullopt;
    }
}

Application::Application(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Application::~Application() = default;

std::expected<std::unique_ptr<Application>, std::string>
Application::create(const ApplicationConfig& config)
{
    SDL_SetAppMetadata("HARMless", nullptr, nullptr);
    if (config.headless) {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    }
    auto impl = std::make_unique<Impl>(); // from here, its destructor cleans up
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return std::unexpected(std::string("SDL: ") + SDL_GetError());
    }
    impl->lifecycle_event = SDL_RegisterEvents(1);
    if (impl->lifecycle_event == 0 || !SDL_AddEventWatch(Impl::watch, impl.get())) {
        return std::unexpected(std::string("events: ") + SDL_GetError());
    }
    // Worth running without, so not fatal.
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        SDL_Log("No gamepad support: %s", SDL_GetError());
    }
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#ifdef SDL_PLATFORM_ANDROID
    flags |= SDL_WINDOW_FULLSCREEN; // or the system bars cover the edges
#endif
    impl->window = SDL_CreateWindow(config.title.c_str(), config.width, config.height, flags);
    if (!impl->window) {
        return std::unexpected(std::string("window: ") + SDL_GetError());
    }
    return std::unique_ptr<Application>(new Application(std::move(impl)));
}

bool Application::poll(Event& event)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (const auto translated = impl_->translate(e)) {
            event = *translated;
            return true;
        }
    }
    return false;
}

bool Application::wait(Event& event)
{
    SDL_Event e;
    while (SDL_WaitEvent(&e)) {
        if (const auto translated = impl_->translate(e)) {
            event = *translated;
            return true;
        }
    }
    return false;
}

void Application::toggle_fullscreen()
{
    const bool fullscreen = (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_FULLSCREEN) != 0;
    if (!SDL_SetWindowFullscreen(impl_->window, !fullscreen)) {
        SDL_Log("Could not change fullscreen: %s", SDL_GetError());
    }
}

bool Application::set_mouse_captured(bool captured)
{
    return SDL_SetWindowRelativeMouseMode(impl_->window, captured);
}

std::string Application::gamepad_name(std::uint32_t device) const
{
    const auto it = impl_->gamepads.find(device);
    const char* name = it == impl_->gamepads.end() ? nullptr : SDL_GetGamepadName(it->second);
    return name ? name : "";
}

std::string Application::key_name(int code)
{
    return SDL_GetScancodeName(static_cast<SDL_Scancode>(code));
}

std::uint64_t Application::now_ns() { return SDL_GetTicksNS(); }

void Application::sleep_ns(std::uint64_t ns)
{
    if (ns > 0) {
        SDL_DelayPrecise(ns);
    }
}

SDL_Window* Application::window() const { return impl_->window; }

} // namespace harmless::platform
