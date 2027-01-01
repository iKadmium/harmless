// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

// probe: shows that the platform layer works on a machine: window, SDL_GPU,
// input, frame timing and suspending.
//
//   probe [--frames N] [--screenshot out.bmp] [--max-fps N] [--no-vsync]
//
// --max-fps defaults to 100, above which retail code misbehaves; 0 removes the
// cap. --frames quits after N frames. --screenshot saves the last of them, or
// the 60th if --frames is not given.
//
// Keys: Escape (Back on Android) quits, F11 fullscreen, V vsync, C frame cap, M mouse capture.

#include <harmless/core/frame_pacer.h>
#include <harmless/platform/application.h>
#include <harmless/platform/canvas.h>
#include <harmless/platform/presenter.h>

#include <SDL3/SDL_cpuinfo.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <format>
#include <map>

namespace {

using namespace harmless;
using namespace harmless::platform;

// USB HID usages, except Android's Back button, which is SDL's own number.
enum : int { key_c = 6, key_m = 16, key_v = 25, key_escape = 41, key_f11 = 68, key_back = 282 };

struct Options {
    long frames = 0;
    std::string screenshot;
    double max_fps = 100;
    bool vsync = true;
};

bool parse(int argc, char** argv, Options& o)
{
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--no-vsync") {
            o.vsync = false;
            continue;
        }
        if (i + 1 == argc) {
            return false;
        }
        const char* value = argv[++i];
        char* end = nullptr;
        if (arg == "--frames") {
            o.frames = std::strtol(value, &end, 10);
            if (*end != '\0' || o.frames <= 0) {
                return false;
            }
        } else if (arg == "--max-fps") {
            o.max_fps = std::strtod(value, &end);
            if (*end != '\0' || !(o.max_fps >= 0)) {
                return false;
            }
        } else if (arg == "--screenshot") {
            o.screenshot = value;
        } else {
            return false;
        }
    }
    if (!o.screenshot.empty() && o.frames == 0) {
        o.frames = 60;
    }
    return true;
}

// Frame times, in milliseconds.
struct FrameTimes {
    std::deque<double> recent;
    double shortest = 0;
    double longest = 0;
    double total = 0;
    long count = 0;

    void add(double ms)
    {
        shortest = count == 0 ? ms : std::min(shortest, ms);
        longest = std::max(longest, ms);
        total += ms;
        ++count;
        recent.push_back(ms);
        if (recent.size() > 120) {
            recent.pop_front();
        }
    }
    double average() const { return count ? total / static_cast<double>(count) : 0; }
};

struct State {
    Options options;
    bool running = true;
    bool suspended = false;
    bool captured = false;
    int suspensions = 0;
    std::deque<std::string> log;
    std::map<std::uint32_t, std::array<float, gamepad_axis_count>> pads;
    float mouse_x = 0;
    float mouse_y = 0;

    void note(std::string line)
    {
        SDL_Log("%s", line.c_str());
        log.push_back(std::move(line));
        if (log.size() > 10) {
            log.pop_front();
        }
    }
};

void handle(const Event& e, State& s, Application& app, Presenter& presenter, FramePacer& pacer)
{
    switch (e.type) {
    case EventType::quit: s.running = false; break;
    case EventType::suspend:
        s.suspended = true;
        ++s.suspensions;
        s.note("suspended");
        break;
    case EventType::resume:
        s.suspended = false;
        pacer.reset();
        s.note("resumed");
        break;
    case EventType::resize: s.note(std::format("resized to {} x {}", e.x, e.y)); break;
    case EventType::key:
        if (e.repeat) {
            break;
        }
        s.note(std::format("key {} ({}) {}", Application::key_name(e.code), e.code,
                           e.down ? "down" : "up"));
        if (!e.down) {
            break;
        }
        if (e.code == key_escape || e.code == key_back) {
            s.running = false;
        } else if (e.code == key_f11) {
            app.toggle_fullscreen();
        } else if (e.code == key_v) {
            if (presenter.set_vsync(!s.options.vsync)) {
                s.options.vsync = !s.options.vsync;
            } else {
                s.note("this driver cannot turn vsync off");
            }
        } else if (e.code == key_c) {
            s.options.max_fps = s.options.max_fps > 0 ? 0 : 100;
            pacer.set_max_fps(s.options.max_fps);
        } else if (e.code == key_m) {
            if (app.set_mouse_captured(!s.captured)) {
                s.captured = !s.captured;
            }
        }
        break;
    case EventType::mouse_move:
        s.mouse_x = s.captured ? e.dx : e.x;
        s.mouse_y = s.captured ? e.dy : e.y;
        break;
    case EventType::mouse_button:
        s.note(std::format("mouse button {} {}", e.code, e.down ? "down" : "up"));
        break;
    case EventType::mouse_wheel: s.note(std::format("wheel {:+} {:+}", e.dx, e.dy)); break;
    case EventType::gamepad_added:
        s.pads[e.device] = {};
        s.note(std::format("gamepad {} added: {}", e.device, app.gamepad_name(e.device)));
        break;
    case EventType::gamepad_removed:
        s.pads.erase(e.device);
        s.note(std::format("gamepad {} removed", e.device));
        break;
    case EventType::gamepad_button:
        s.note(std::format("gamepad {} button {} {}", e.device, e.code, e.down ? "down" : "up"));
        break;
    case EventType::gamepad_axis:
        if (const auto it = s.pads.find(e.device);
            it != s.pads.end() && e.code >= 0 && e.code < gamepad_axis_count) {
            it->second[static_cast<std::size_t>(e.code)] = e.x;
        }
        break;
    }
}

void draw(Canvas& c, const State& s, const FrameTimes& times, const Presenter& presenter)
{
    constexpr Color white{235, 235, 235};
    constexpr Color grey{150, 150, 160};
    constexpr Color orange{255, 150, 40};
    constexpr Color green{90, 210, 120};
    constexpr Color red{240, 80, 80};
    constexpr Color dark{45, 45, 55};

    c.clear({20, 20, 28});
    float y = 8;
    auto line = [&](const std::string& text, Color color) {
        c.text(8, y, text, color);
        y += 12;
    };
    line("HARMless platform probe", orange);
    line(presenter.description(), white);
    line(std::format("{} x {} pixels, page size {}, suspensions {}", presenter.width(),
                     presenter.height(), SDL_GetSystemPageSize(), s.suspensions),
         grey);

    double sum = 0;
    double worst = 0;
    for (const double ms : times.recent) {
        sum += ms;
        worst = std::max(worst, ms);
    }
    const double fps = sum > 0 ? 1000.0 * static_cast<double>(times.recent.size()) / sum : 0;
    line(std::format("{:.1f} fps, longest recent {:.2f} ms, cap {}, vsync {}", fps, worst,
                     s.options.max_fps > 0 ? std::format("{}", s.options.max_fps) : "off",
                     s.options.vsync ? "on" : "off"),
         white);

    // One bar a frame, 1 ms a pixel, red under the 10 ms retail code expects.
    const float base = y + 42;
    for (std::size_t i = 0; i < times.recent.size(); ++i) {
        const double ms = times.recent[i];
        const auto h = static_cast<float>(std::min(ms, 40.0));
        c.fill(8 + static_cast<float>(i) * 3, base - h, 2, h, ms < 10.0 ? red : green);
    }
    y = base + 8;

    line(std::format("mouse {:.0f} {:.0f}{}", s.mouse_x, s.mouse_y,
                     s.captured ? " (captured, movement)" : ""),
         grey);
    if (s.pads.empty()) {
        line("no gamepad", grey);
    }
    for (const auto& [id, axes] : s.pads) {
        c.text(8, y, std::format("pad {}", id), grey);
        for (std::size_t a = 0; a < axes.size(); ++a) {
            const float left = 72 + static_cast<float>(a) * 64;
            c.fill(left, y, 56, 8, dark);
            c.fill(left + 27 + std::min(axes[a], 0.0f) * 27, y, std::abs(axes[a]) * 27 + 2, 8,
                   orange);
        }
        y += 12;
    }
    y += 4;
    for (const auto& entry : s.log) {
        line(entry, white);
    }
    c.text(8, static_cast<float>(c.height()) - 14,
           "Esc quit  F11 fullscreen  V vsync  C cap  M mouse", grey);
}

int run(State& state)
{
    auto app = Application::create({.title = "HARMless probe"});
    if (!app) {
        SDL_Log("probe: %s", app.error().c_str());
        return 1;
    }
    // On Android there is nothing to draw on while the app is in the background
    // or the screen is locked, which can be from the start. Then wait until it
    // is back and try again.
    auto presenter = Presenter::create(**app);
    while (!presenter) {
        SDL_Log("probe: %s", presenter.error().c_str());
        bool suspended = false;
        bool was_suspended = false;
        Event event;
        while (suspended ? (*app)->wait(event) : (*app)->poll(event)) {
            if (event.type == EventType::quit) {
                return 0;
            }
            if (event.type == EventType::suspend) {
                suspended = was_suspended = true;
            } else if (event.type == EventType::resume) {
                suspended = false;
            }
        }
        if (!was_suspended) {
            return 1;
        }
        ++state.suspensions;
        presenter = Presenter::create(**app);
    }
    auto canvas = Canvas::create(480, 320);
    if (!canvas) {
        SDL_Log("probe: %s", canvas.error().c_str());
        return 1;
    }
    SDL_Log("GPU: %s", (*presenter)->description().c_str());
    if (!state.options.vsync && !(*presenter)->set_vsync(false)) {
        state.options.vsync = true;
        state.note("this driver cannot turn vsync off");
    }

    FramePacer pacer(state.options.max_fps);
    FrameTimes times;
    for (long frame = 1; state.running; ++frame) {
        Application::sleep_ns(pacer.wait_ns(Application::now_ns()));
        if (const auto elapsed = pacer.begin_frame(Application::now_ns()); elapsed > 0) {
            const double ms = static_cast<double>(elapsed) / 1e6;
            times.add(ms);
            if (ms > 250) {
                state.note(std::format("frame {} stalled for {:.0f} ms", frame - 1, ms));
            }
        }

        Event event;
        while ((*app)->poll(event)) {
            handle(event, state, **app, **presenter, pacer);
        }
        while (state.suspended && state.running) {
            if (!(*app)->wait(event)) {
                state.running = false;
                break;
            }
            handle(event, state, **app, **presenter, pacer);
        }
        if (!state.running) {
            break;
        }

        draw(**canvas, state, times, **presenter);
        const bool last = state.options.frames > 0 && frame >= state.options.frames;
        const auto shown =
            (*presenter)->present(**canvas, last ? state.options.screenshot : std::string());
        if (!shown) {
            SDL_Log("probe: %s", shown.error().c_str());
            return 1;
        }
        if (!*shown) {
            Application::sleep_ns(10'000'000); // nothing paces us while minimised
        }
        if (last) {
            if (!*shown && !state.options.screenshot.empty()) {
                SDL_Log("probe: no screenshot: the window had nothing to draw on");
                return 1;
            }
            break;
        }
    }
    SDL_Log("%ld frame times, average %.3f ms, shortest %.3f ms, longest %.3f ms", times.count,
            times.average(), times.shortest, times.longest);
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    State state;
    if (!parse(argc, argv, state.options)) {
        SDL_Log("usage: probe [--frames N] [--screenshot out.bmp] [--max-fps N] [--no-vsync]");
        return 2;
    }
    return run(state);
}
