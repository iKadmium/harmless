// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#include "test.h"

#include <harmless/platform/application.h>
#include <harmless/platform/canvas.h>

#include <SDL3/SDL.h>

#include <vector>

// These use SDL's dummy video driver, so they need no display. SDL_GPU is not
// covered: run tools/probe for that.

using namespace harmless::platform;

namespace {

std::unique_ptr<Application> headless()
{
    auto app = Application::create({.headless = true});
    if (!app) {
        SDL_Log("%s", app.error().c_str());
        return nullptr;
    }
    Event ignored; // what opening a window sends
    while ((*app)->poll(ignored)) {
    }
    return std::move(*app);
}

std::vector<Event> drain(Application& app, EventType type)
{
    std::vector<Event> out;
    Event e;
    while (app.poll(e)) {
        if (e.type == type) {
            out.push_back(e);
        }
    }
    return out;
}

} // namespace

TEST(application_reports_keys_as_hid_usages)
{
    auto app = headless();
    REQUIRE(app);
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.scancode = SDL_SCANCODE_W;
    e.key.down = true;
    SDL_PushEvent(&e);
    e.type = SDL_EVENT_KEY_UP;
    e.key.down = false;
    SDL_PushEvent(&e);
    const auto keys = drain(*app, EventType::key);
    REQUIRE(keys.size() == 2);
    CHECK(keys[0].code == 0x1A); // "W" in the USB HID usage tables
    CHECK(keys[0].down);
    CHECK(!keys[1].down);
    CHECK(Application::key_name(0x1A) == "W");
}

TEST(application_reports_mouse_and_lifecycle)
{
    auto app = headless();
    REQUIRE(app);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = 10;
    e.motion.y = 20;
    e.motion.xrel = -3;
    e.motion.yrel = 4;
    SDL_PushEvent(&e);
    const auto moves = drain(*app, EventType::mouse_move);
    REQUIRE(moves.size() == 1);
    CHECK(moves[0].x == 10 && moves[0].y == 20);
    CHECK(moves[0].dx == -3 && moves[0].dy == 4);

    for (const auto type : {SDL_EVENT_WILL_ENTER_BACKGROUND, SDL_EVENT_DID_ENTER_FOREGROUND,
                            SDL_EVENT_QUIT}) {
        // Real ones reach only event watches. Pushing one calls those too, but
        // also queues it, which must not make it count twice.
        e = {};
        e.type = type;
        SDL_PushEvent(&e);
    }
    Event out;
    REQUIRE(app->poll(out));
    CHECK(out.type == EventType::suspend);
    REQUIRE(app->wait(out));
    CHECK(out.type == EventType::resume);
    REQUIRE(app->poll(out));
    CHECK(out.type == EventType::quit);
}

TEST(application_reports_gamepads)
{
    auto app = headless();
    REQUIRE(app);
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name = "Test pad";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    REQUIRE(id != 0);
    bool added = false;
    for (const auto& e : drain(*app, EventType::gamepad_added)) {
        added = added || e.device == id; // the machine may have real pads too
    }
    REQUIRE(added);
    CHECK(app->gamepad_name(id) == "Test pad");

    SDL_Joystick* pad = SDL_GetJoystickFromID(id);
    REQUIRE(pad);
    SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_START, true);
    SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTY, -32768);
    bool button = false;
    bool axis = false;
    Event e;
    while (app->poll(e)) {
        if (e.device != id) {
            continue;
        }
        button = button || (e.type == EventType::gamepad_button && e.down &&
                            e.code == static_cast<int>(GamepadButton::start));
        axis = axis || (e.type == EventType::gamepad_axis && e.x == -1.0f &&
                        e.code == static_cast<int>(GamepadAxis::left_y));
    }
    CHECK(button);
    CHECK(axis);

    SDL_DetachVirtualJoystick(id);
    bool removed = false;
    for (const auto& gone : drain(*app, EventType::gamepad_removed)) {
        removed = removed || gone.device == id;
    }
    CHECK(removed);
    CHECK(app->gamepad_name(id).empty());
}

TEST(application_sleep_is_not_short)
{
    const auto before = Application::now_ns();
    Application::sleep_ns(3'000'000);
    CHECK(Application::now_ns() - before >= 3'000'000);
}

TEST(canvas_draws_rgba)
{
    auto canvas = Canvas::create(16, 8);
    REQUIRE(canvas.has_value());
    (*canvas)->clear({10, 20, 30});
    (*canvas)->fill(2, 1, 1, 1, {200, 100, 50});
    const auto px = (*canvas)->pixels();
    REQUIRE(px.size() == 16 * 8 * 4);
    auto is = [&](std::size_t at, int r, int g, int b) {
        return px[at] == std::byte(r) && px[at + 1] == std::byte(g) && px[at + 2] == std::byte(b) &&
               px[at + 3] == std::byte{255};
    };
    CHECK(is(0, 10, 20, 30));
    CHECK(is((1 * 16 + 2) * 4, 200, 100, 50));
    CHECK(!Canvas::create(0, 8).has_value());
}
