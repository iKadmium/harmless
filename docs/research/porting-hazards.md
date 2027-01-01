# Porting hazards

What breaks when this code moves from 32-bit Visual C++ 6 to 64-bit Clang, GCC
or MSVC. "Seen" means a reference project hit it; "expected" follows from the
platform rules and has not been seen by us yet.

## Data model

| | Win32 x86 | Windows 64-bit | Linux/Android 64-bit |
|---|---|---|---|
| pointer | 4 | 8 | 8 |
| `long` | 4 | **4** | **8** |
| `wchar_t` | 2 | 2 | **4** |
| plain `char` | signed | signed | signed on AMD64, **unsigned on ARM64** |

The macOS port is LP64 only, so code there may keep a pointer in a `long`
(its `compat/io.h` does). That truncates on 64-bit Windows.

- **Integer typedefs (seen).** NOLF1's `ltbasetypes.h` defines `int32`,
  `uint32` and several handles as `long`; `DWORD` is `unsigned long` in
  several libraries. Fix these first. NOLF2's `ltinteger.h` already uses `int`.
- **Pointers in 32-bit message fields (seen).** Trigger messages carry a
  `char*`. NOLF1: `ObjectDLL/ServerUtilities.cpp:283`
  (`WriteToMessageDWord(hMessage, (uint32)szMessage)`), `ClientLightFX.cpp:686`
  and `GameClientShell.cpp:4206`. The macOS port writes 64 bits and changes
  *every* reader; missing one reader corrupts the rest of the message.
- **Pointers in UI and user-data parameters (seen).** GUI command parameters, sound
  user data and free lists stored pointers in `uint32`.
- **`scanf`/`printf` formats (seen).** `%lu` into a 32-bit variable writes 8
  bytes on LP64.
- **Wrapped subtraction (seen).** `abs((long)(a - b))` on `uint32` values relied
  on 32-bit `long`. On LP64 it kicked every macOS client from multiplayer after
  about 30 seconds as a speedhacker.
- **Reconstructed layouts (expected, NOLF1).** `m_pad_XX` sizes and
  `static_assert`s encode 32-bit offsets. Before widening pointers, find each
  place that uses a raw offset or a struct shared with file data.
- **`wchar_t` (expected).** The macOS port uses `-fshort-wchar`, which makes the
  C library's wide functions unusable. Prefer `char16_t` or UTF-8 where wide
  text crosses into the platform.

## Floating point

- **NaN comparisons (seen).** VC6's x87 code tests a flag that is also set for
  unordered results, so for many comparisons retail takes `NaN < x` as **true**;
  SSE and ARM64 give false. The macOS port traced doubled landing damage (`PlayerObj.cpp`), wrong
  AI aiming and cover behaviour, and a line-intersection error to this, and wrote
  `!(x >= limit)` instead. The usual source is normalising a zero vector, for example an AI
  whose target is at its own position. This affects AMD64 as well as ARM.
  Not every retail comparison behaves so; check the disassembly
  before changing one.
- **Fused multiply-add (expected).** Compilers may contract `a*b+c` on ARM64.
  Use `-ffp-contract=off` so platforms agree.
- **Float to integer (expected).** Out-of-range conversions are undefined: x86
  gives `0x80000000`, ARM64 saturates. Clamp first.
- **Precision (expected).** x87 keeps extra precision. Exact equality and tight
  epsilon tests can change. Never use `-ffast-math`.

## Language and compiler

- **Uninitialised vectors (seen).** `LTVector()` does not initialise its members;
  retail got away with stack contents that differ here.
- **`1 << (uint64)i` (seen).** VC6 shifted in 64 bits; a conforming compiler
  shifts an `int`. NOLF2 has 37 damage types, so types from 31 up get wrong flags.
  Write `(uint64)1 << i`.
- **Strict aliasing (seen).** The code type-puns freely. Use
  `-fno-strict-aliasing`.
- **Pre-standard C++ (seen, NOLF1).** `fstream.h`, `ios::nocreate`, `for`-scope
  leaks, default arguments on function-pointer members (`GetSoundOffset`,
  `KickClient`), and `##` pasting that makes no valid token.
- **`hash_map`, STLport (seen).** Map to `std::unordered_map`; do not depend on
  iteration order.
- **Inline x86 assembly.** Mostly in the renderers we will not port. The rest is
  small: float-to-int, asserts, timers.

A sensible starting set for Clang and GCC:

```
-fsigned-char -fno-strict-aliasing -ffp-contract=off -fvisibility=hidden
```

## Module loading

**Symbol collisions (seen).** `CShell` and `Object` compile much of the same
source, each with its own globals. Windows DLLs keep them apart. On macOS the
loader merged identical weak symbols across libraries: the server built an
object with the client's vtable and every new game failed to load. ELF has the
same risk. Export only the entry points (hidden visibility plus a version
script), load with `RTLD_LOCAL`, and check exports in CI. Linking the modules
statically, or both games into one binary, makes this worse, not better.

**Do not load retail modules.** Retail game folders contain Win32 files with the
names the engine asks for (`ClientFx.fxd`). Give ours distinct names.

## Files

- Paths use `\` and any case. Loose files and saves need case-insensitive lookup on
  Linux and Android.
- Source includes have the same two problems: about 16 backslash includes in
  NOLF1's game code and 76 in NOLF2's.
- Never write into the player's game folder. Use a per-user directory
  (`SDL_GetPrefPath`).

## Timing

Retail code misbehaves at high frame rates (documented in both
`RETAIL_BUGS.md`). In NOLF1 single player the server ticks once per frame with a
10 ms minimum step, so the world runs fast above 100 fps. NOLF2's AI slows down,
and the player's walking speed changes. Fix the cause or cap the rate; do not ship an uncapped
loop without checking these.

`harmless::FramePacer` enforces a minimum frame time, so no single frame is
shorter than the cap allows. A 100 fps cap does not divide evenly into common
refresh rates: on a 120 Hz screen with vsync, frames are shown for uneven times
(expected, not measured). Fixing the simulation step and drawing in between is
the better cure once we have a simulation.

## Android (expected)

- Libraries must support 16 KB pages; never assume 4096. NDK r30 aligns for
  this by default, and the `android_page_alignment` test checks it (verified
  2027-01-01). Code that assumes a 4096-byte page is not caught by that test.
- Game data will not be at a POSIX path the app can freely read. Decide early how the
  player imports it.
- The app can lose its graphics surface or be suspended at any time; audio and
  the simulation must pause cleanly. **Seen**, on Android 17: this can happen
  before the window or GPU device exists, for example if the screen is locked,
  so creating them can fail and must be retried after resuming. SDL announces
  suspending only to event watches, never in its queue; `Application` queues it.
- **Seen**: the screen's refresh rate changes while running. One tablet drops
  from 165 Hz to 60 Hz by itself. Never assume the rate found at start-up.
- The project README targets handhelds, so gamepad and small-screen UI matter more than touch.
