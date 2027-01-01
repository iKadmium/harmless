// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#pragma once

#include <cstdint>

// Input and window events, without SDL types, so that code outside the
// platform layer does not depend on SDL.
namespace harmless::platform {

enum class EventType {
    quit,
    suspend, // the app is going to the background: stop drawing and sound
    resume,
    resize,       // x, y: new size in pixels
    key,          // code: USB HID usage of the physical key; down; repeat
    mouse_move,   // x, y: position; dx, dy: movement
    mouse_button, // code: 1 left, 2 middle, 3 right, then extra buttons; down
    mouse_wheel,  // dx, dy: notches; positive is right and away from the user
    gamepad_added,
    gamepad_removed,
    gamepad_button, // code: GamepadButton; down
    gamepad_axis,   // code: GamepadAxis; x: value
};

// Named by position, not label: south is A on Xbox pads and Cross on
// PlayStation ones. Pads may also report higher codes for extra buttons.
enum class GamepadButton : int {
    south,
    east,
    west,
    north,
    back,
    guide,
    start,
    left_stick,
    right_stick,
    left_shoulder,
    right_shoulder,
    dpad_up,
    dpad_down,
    dpad_left,
    dpad_right,
};

// Sticks run from -1 to 1, with positive right and down. Triggers run from
// 0 to 1. No dead zone is applied.
enum class GamepadAxis : int {
    left_x,
    left_y,
    right_x,
    right_y,
    left_trigger,
    right_trigger,
};
constexpr int gamepad_axis_count = 6;

struct Event {
    EventType type = EventType::quit;
    std::uint32_t device = 0; // which gamepad; unique until it is removed
    int code = 0;
    bool down = false;
    bool repeat = false;
    float x = 0;
    float y = 0;
    float dx = 0;
    float dy = 0;
};

} // namespace harmless::platform
