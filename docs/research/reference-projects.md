# Reference projects

Surveyed 2026-12-31 by reading the source and documentation at these commits.
Nothing was built or played: that needs the retail discs.

| Project | Commit | What it is |
|---|---|---|
| [nolffan/nolfsrc](https://github.com/nolffan/nolfsrc) | `da0312d` | NOLF1, all binaries, from source. Win32 x86 |
| [nolffan/nolf2src](https://github.com/nolffan/nolf2src) | `5dc0028` | NOLF2, all binaries, from source. Win32 x86 |
| [MatzeLoCal/NOLF2](https://github.com/MatzeLoCal/NOLF2) | `102af36` | NOLF2 native port. macOS ARM64 |
| [nolffan/tools](https://github.com/nolffan/tools) | `c54ac82` | Byte-matching and format tools the `nolffan` projects share |

## Which to use for what

| Need | Use |
|---|---|
| NOLF2 starting point | **MatzeLoCal/NOLF2**: already 64-bit and portable |
| What NOLF2 retail really did | **nolf2src**: 98.2% of compared code bytes identical to retail |
| NOLF1 engine and game | **nolfsrc**: the only source there is |
| NOLF1 renderer | **nolfsrc `src/modern/render/`**, not its `src/engine/d3d/` |
| Known retail bugs, high-fps and widescreen fixes | `docs/RETAIL_BUGS.md` and `docs/MODERN.md` in both `nolffan` projects |
| Reading `.rez` archives | `rezextract.py` in **tools** |
| Installing retail data from disc images | `build/discs.py`, `build/retail.sh` in both `nolffan` projects, then `retailextract.py resources` in **tools**. We have our own `tools/prepare-data.sh`; see "Overlap with our tools" |

## nolffan/nolfsrc (NOLF1)

Targets the Game of the Year Edition, 1.003. A **legacy** build recompiles to
the retail bytes with the original compilers; a **modern** build
(`NOLFSRC_MODERN`) adds fixes. Both are 32-bit Windows programs, run on Linux
through Wine.

- `src/game/` is Monolith's released game source (about 296k lines), with
  Game of the Year changes marked `GOTY:`.
- `src/engine/` is a **reconstruction from the retail machine code** (about 355k
  lines). Identical bytes: `lithtech.exe` 77%, `server.dll` 85%, `d3d.ren` 30%.
  Unidentified fields appear as `m_pad_XX` arrays sized by retail 32-bit offsets.
- `src/engine/d3d/` is the least usable part: Direct3D 7, about 860
  address-named functions, inline x86 assembly. **Do not port it.**
- `src/modern/render/` is new, readable C++: a renderer core over a small
  fixed-function device interface, `rdev.h`, with OpenGL 1.x and Direct3D 9
  backends. Its README says all 60 single-player worlds match `d3d.ren` and that
  a native Linux build only needs new window and context code. Its `docs/`
  (about 6,300 lines) describe the world, model and renderer contracts and are
  the best NOLF1 engine documentation we found.
- `ext/openmiles` replaces Miles (GPL-2.0-or-later); `src/modern/binkw32/` plays
  Bink through FFmpeg.

## nolffan/nolf2src (NOLF2)

Targets 1.3, also as legacy and modern builds, also 32-bit Windows only.
Monolith's game source plus the Jupiter engine source, back-ported to its 2002
state. It is the authority on retail behaviour, with differences from
the source release marked `RETAIL:`. Useful documents: `docs/engine/PLAN.md`,
`anatomy.md` and `fear_mapping.md`.

It renders with Direct3D 8 and plays music through DirectMusic, so it needs far more
platform work than the macOS port.

## MatzeLoCal/NOLF2 (macOS)

The later Jupiter engine tree with the NOLF2 game code, ported to ARM64 macOS.
Its README calls the retail campaign playable but beta quality, and "played
through several chapters", so expect untested parts.

Reusable for us:

- LP64 fixes across engine and game, and a Win32 shim in `macbuild/compat/`.
- `runtime/render_a/src/sys/shared/` (about 7,900 lines): API-neutral world and
  model loading, lightmaps and draw logic, separate from the Metal backend.
- `macos_music.cpp` (interactive music without DirectMusic) and `macos_cres.cpp`
  (UI strings and cursor read out of the retail `cres.dll`).
- Long comments explaining each portability bug. `porting-hazards.md` is
  largely distilled from them.

To replace: Metal, CoreAudio, AppKit window and input, the Swift launcher and the Xcode
project. `CMakeLists.txt` is still in the root, but `macbuild/BUILD_NOTES.md`
says Xcode replaced it.

Two statements in its README do not match the tree: it says the renderer is
OpenGL (the backend is Metal), and it calls the engine "Jupiter EX".
nolf2src's analysis shows this engine line is plain **Jupiter**, not F.E.A.R.'s
Jupiter EX.

### Portability probe

Clang 18, `-fsyntax-only`, x86-64 Linux, using the macOS port's own file lists
and shim. Three systemic problems were neutralised on the command line:

- missing standard headers (`<stdint.h>` and similar);
- `-Waddress-of-temporary`, which Clang makes an error;
- `TransformVectorToLocal` used in a template before its declaration (hidden
  with `-fdelayed-template-parsing`).

**511 of 518 files passed** (every second file, FreeType excluded). The seven
failures were Apple-only headers, two bison/flex files whose includes did not
resolve, and one file missing a standard include. Header case was ignored, as
macOS does, so a real Linux build also needs case fixes.

This shows the tree parses, not that it links or runs. ARM64 Linux, Android
and Windows were not tried. The same test on a scratch copy of **nolfsrc** went
much worse:

- game code: 0 of 90 sampled files. Every one stops on shared headers written
  for pre-standard C++ (`fstream.h`, `ios::nocreate`, invalid `##` pasting in
  `Factory.h`), so the count says nothing about the files themselves;
- engine: 17 of 28 `server` and 13 of 24 `lithtech` files passed, with 40
  places that cast between pointers and 32-bit integers in that sample alone.

## nolffan/tools

Python and shell tools for proving that source recompiles to retail bytes. Most
of it is irrelevant to a port. Worth knowing: `rezextract.py` / `rezpack.py`
(archives), `rsrc2rc.py` (PE resources) and `exedump.py` / `fndiff.py` (settling
what retail did). `LICENSES/` covers what it bundles: only guides 24 to 26,
adapted from blood2_recon under MIT. The tools themselves declare no licence.

### Overlap with our tools

Checked 2027-01-01 at the commits above. Before writing a tool, check here
and in both `nolffan` projects' `build/` for one that already exists.

| Ours | Theirs | Difference |
|---|---|---|
| `tools/prepare-data.sh` | `build/retail.sh` and `build/discs.py` (nolfsrc, nolf2src) install from disc images; `retailextract.py resources` (tools) then takes the game data | Theirs reads each file from byte ranges recorded in `build/retail-files.txt`, unpacks InstallShield 6 and Microsoft cabinets itself, covers the EU and USA discs and the 1.3 update, and recognises discs by their redump volume label and size. Ours finds files by name with 7-Zip and unshield, so it also takes images that differ from redump's. Both give the same files: ours passes the size and SHA-256 check against their lists for NOLF1 GOTY and NOLF2 (USA, with the 1.3 update) |
| `prepare-data.sh check` | the same check inside `discs.py` | Ours reads their `retail-files.txt` at run time and does not copy it |
| `src/formats/rez.cpp`, `rezls` | `rezextract.py` | Same file lists on three retail archives. Ours is C++ for the engine |
| `src/formats/iso9660.cpp`, `isols` | none found in tools; `discs.py` reads images by byte offset | |
| `src/formats/dtx.cpp`, `dtxtool` | none found in tools; both games' engine loaders, and nolfsrc's `src/modern/render/mr_texture.cpp` (DXT decoding) | |

Adopting their pipeline would need the maintainers' reply (AGENTS.md, rule 2)
and a licence for their own code, which none is declared for.

## Whose code is it?

Not legal advice. This is what the repositories say about themselves.

| Code | Stated origin and terms |
|---|---|
| NOLF1 game source, LT2 SDK | Monolith's v1.003 release, with an EULA (`nolfsrc/src/MONOLITH-README.txt`). It says source is "NOT public domain" and may not be freely distributed; variations must be free of charge, work only with the full game, "not contain modifications to any executable file", and carry a not-made-or-supported-by-Monolith notice |
| NOLF1 engine (`nolfsrc/src/engine/`) | Reconstructed from retail binaries; "no licence is declared" |
| NOLF2 game source, SDK | Monolith's 1.3 release; only a legal notice (`sdk/Legal.txt`) is present |
| Jupiter engine runtime | nolf2src: Monolith/LithTech's, "as a 2006 distribution of the engine carries it". MatzeLoCal: from "the public release" of the Enterprise Edition, Build 69. **We have not established any grant of rights** |
| The projects' own additions | nolffan: "no licence is declared". MatzeLoCal: "same terms as the upstream release, whatever those are determined to be" |
| OpenMiles / FFmpeg | GPL-2.0-or-later / LGPL-2.1-or-later as nolfsrc configures it |

nolfsrc itself warns that GPL OpenMiles may not sit well with binaries built
from Monolith's source.
