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

1. Settle the licensing decision below. It blocks importing any code.
2. CMake skeleton, CI for all five targets, platform layer, `.rez` and `.dtx`
   readers with synthetic tests. This is new code, so it can start before 1.
3. NOLF2: libraries and server build on Linux AMD64; load a level headless.
4. NOLF2: renderer, input and sound on Linux AMD64; menu, then first level.
5. NOLF2: Windows AMD64, then both ARM64 desktops, then Android.
6. NOLF1: make the source standard C++ and 64-bit clean; same path as 3 to 5.
7. NOLF1 music (DirectMusic with DLS). Can be developed separately, early.

## Biggest risks

1. **Licensing** may limit what a public repository can contain.
2. **NOLF1 is much more work than NOLF2**: reconstructed 32-bit layouts,
   pre-standard C++, no earlier 64-bit port.
3. **NOLF1 music** has no reusable open implementation in the references.
4. **Behaviour differences** (NaN, precision, frame rate) show up as odd AI
   rather than crashes, and need retail to compare against.

## Open decisions

These belong to the project owner. Record the outcome here.

| # | Decision | Options | Recommendation |
|---|---|---|---|
| 1 | How may Monolith-derived code be used in this public, currently unlicensed repository? | (a) commit it, as the reference projects do, accepting the risk; (b) keep only our own code and patches here and fetch the rest at build time; (c) seek permission or advice first | (b) or (c) until the terms are understood. (b) reduces what we redistribute but does not settle the terms of the binaries |
| 2 | Licence for our own code | permissive, LGPL, GPL | permissive; it is the easiest to combine with code under other terms |
| 3 | GPU API | SDL_GPU; OpenGL ES 3 / OpenGL 3.3; Vulkan | SDL_GPU, after a test on the weakest Android handheld we intend to support |
| 4 | Retail compatibility of saves and multiplayer | required, best effort, none | best effort, not blocking |
| 5 | Supported editions | NOLF1 GOTY 1.003 and NOLF2 1.3 only, or more | those two first; the references cover exactly these |
