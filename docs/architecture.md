# Architecture

**Proposed.** Nothing here is built. It is a recommendation from the research
in `docs/research/`; change it as code proves it right or wrong.

## Outline

```
        launcher / data finder (one app, picks the game)
              |                              |
   NOLF1: LithTech 2.2 engine     NOLF2: Jupiter engine
   CShell, Object                 CShell, Object, ClientFx
              |                              |
              +--------------+---------------+
                             |
    shared: platform (SDL3), audio mixer, GPU device,
            video decode, .rez and .dtx readers
```

- **Two engine cores, one platform layer.** The engines' formats and game APIs
  are too different to merge (`engines-and-formats.md`). Each game is its own
  binary, or library on Android, which also avoids symbol clashes.
- **NOLF2 base: the macOS port's tree**, because the 64-bit work is done, with
  nolf2src as the authority on retail behaviour and a source of fixes.
- **NOLF1 base: nolfsrc's modern build**, with `src/modern/render/` as the
  renderer and `src/engine/d3d/` left out.
- **Game modules stay separate shared libraries**, exporting only their entry points.
- **SDL3** for window, input, gamepad, audio output, threads, timing and paths.
  The newest stable release when surveyed was 3.4.22. Pin one version.
- **CMake**, with Clang as the reference compiler on every platform.

## Suggested order

NOLF2 first: it is much closer to running natively, and it proves the shared
layer that NOLF1 then reuses.

1. Contact the reference projects' maintainers. Importing code waits for this.
2. CMake skeleton, CI for all five targets, platform layer, `.rez` and `.dtx`
   readers with synthetic tests. This is new code, so it can start before 1.
3. NOLF2: libraries and server build on Linux AMD64; load a level headless.
4. NOLF2: renderer, input and sound on Linux AMD64; menu, then first level.
5. NOLF2: Windows AMD64, then both ARM64 desktops, then Android.
6. NOLF1: make the source standard C++ and 64-bit clean; same path as 3 to 5.
7. NOLF1 music (DirectMusic with DLS). Can be developed separately, early.

## Biggest risks

1. **Legal**: a rights holder may object to the distribution we have chosen.
2. **NOLF1 is much more work than NOLF2**: reconstructed 32-bit layouts,
   pre-standard C++, no earlier 64-bit port.
3. **NOLF1 music** has no reusable open implementation in the references.
4. **Behaviour differences** (NaN, precision, frame rate) show up as odd AI
   rather than crashes, and need retail to compare against.

## Open decisions

These belong to the project owner. Record the outcome here.

**Decided 2026-12-31**

- **1. Monolith-derived code** may be committed here and distributed as source and
  binaries. This is an ethical judgement by the owner (preservation, no game
  data, no commercial use, no real market harm), not a finding that it is
  licensed. Before importing from a reference project, we ask its maintainers
  and wait for a reply.
- **2. Our own code** is GPL-3.0-or-later, with a section 7 exception that allows
  combining it with LithTech and NOLF code. See `LICENSING.md`.

**Decided 2027-01-01**

- **3a. Oldest Android version** is Android 10 (API 29), set by
  `ANDROID_PLATFORM` in `CMakePresets.json`. Nothing depends on it yet, and
  SDL3 itself needs only Android 5.0, so it can be lowered if a player's
  handheld needs it. This is the minimum only: the APK, when there is one,
  should target a current version, because recent Android refuses to install
  apps with a very old target.

The owner's test devices are Snapdragon 8 Gen 2, 3 and 4 and 7 Gen 4. None is
a low-end handheld, so decision 3's test on the weakest one still needs a
device.

**Decided 2027-01-01: Vulkan only**

- Every system uses Vulkan, so there is one set of shaders (SPIR-V) and one
  path to test. No Direct3D or OpenGL.
- Seen with `tools/probe` on Windows 11, AMD Radeon 860M, SDL 3.4.22: SDL_GPU
  works on Vulkan, through resizing and minimising. AMD's Windows driver froze
  for about 4 s after each; `cmake/PatchSDL.cmake` works around it.
- On a Lenovo Legion Tab (TB321FU: Snapdragon 8 Gen 3, Adreno 750, Android 17)
  it reaches the 100 fps cap at 2560 x 1600, resumes without a stall, and uses
  no CPU in the background. Starting with the screen locked works. After a few
  seconds the tablet drops its screen to 60 Hz and vsync holds us to that; we do
  not yet ask Android for a higher rate. Not tried: turning the device over,
  16 KB pages, or a weaker device.
- Only copies and scaling have been tried anywhere, not shaders or depth.

**Still open**

| # | Decision | Options | Recommendation |
|---|---|---|---|
| 2a | Where the engine source comes from. "Write our own" covers the platform layer, renderers, audio and tools, but not the engines: NOLF1's exists only as nolfsrc's reconstruction | import the engines, write the rest ourselves; or rewrite the engines | import |
| 3 | How we call Vulkan | SDL_GPU; Vulkan directly | SDL_GPU, after a test on the weakest Android handheld we intend to support |
| 4 | Retail compatibility of saves and multiplayer | required, best effort, none | best effort, not blocking |
| 5 | Supported editions | NOLF1 GOTY 1.003 and NOLF2 1.3 only, or more | those two first; the references cover exactly these |
