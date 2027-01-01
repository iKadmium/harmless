# Engines and formats

Read from source at the commits in `reference-projects.md`; not checked
against retail data files.

## Two engines, not one

| | NOLF1 | NOLF2 |
|---|---|---|
| Engine | LithTech 2.2 | LithTech Jupiter |
| Game API | structs of function pointers (`ILTClient`, `ILTServer`) | C++ interfaces found through a master database |
| World (`.dat`) version | 66 | 85 |
| Models | chunked, versions 9 to 12 | `.ltb`, LTB version 9, model versions 23 to 25 |
| Textures (`.dtx`) version | -5 | -5 |
| Archives | `.rez` version 1 | `.rez` version 1 |
| Renderer | Direct3D 7, in a DLL (`d3d.ren`) | Direct3D 8, linked into the executable |
| Sound | Miles | DirectSound 8 driver DLL (`snddrv.dll`) |
| Music | DirectMusic with its own DLS banks | DirectMusic, wave tracks only (see below) |
| Movies | Bink | Bink |
| Default UDP port | 27888 | 27888 |

nolf2src's survey confirms that neither engine loads the other's worlds or
models. Running NOLF1 on Jupiter would mean converting its data and rewriting
its game code, so we need both engines. Archives, textures and the platform
layer are the realistic sharing points.

## Shape of both games

A client executable hosts everything. In single player it also runs the server
in-process, and the two sides talk through messages.

| Module | NOLF1 | NOLF2 |
|---|---|---|
| Engine | `lithtech.exe` | `Lithtech.exe` |
| Client game code | `CShell.dll` | `CShell.dll` |
| Server game code | `Object.lto` | `Object.lto` |
| Client effects | in `CShell.dll` | `ClientFx.fxd` |
| Strings, cursors | `CRes.dll` | `CRes.dll` |
| Standalone server | `server.dll` + `NolfServ.exe` | `server.dll` + `NOLF2Srv.exe` |

The engine loads the game modules by name and looks up their entry points. UI
text is in Win32 string tables: either parse the retail PE file, as the macOS
port does, or generate our own tables from the source `.rc` files.

## Retail data

- NOLF1 GOTY: `NOLF.REZ`, `NOLF2.REZ` (**a NOLF1 archive, despite the name**),
  `NOLFGOTY.REZ`, `NOLFCRES003.REZ`, `nolfu003.rez` and others. About 1.1 GB.
- NOLF2: `GAME.REZ`, `GAME2.REZ`, `SOUND.REZ`, `GAMEDLL.REZ`, `Engine.REZ`,
  `Update_v1x3.rez`. About 1.8 GB.

Later archives override earlier ones. `build/retail-files.txt` in each
`nolffan` project lists every installed file with size and SHA-256, for the
European NOLF1 GOTY and the European and USA NOLF2 discs; useful for a data
checker.

`.rez` layout (from `rezextract.py`): 127-byte text header, then version,
root-directory position and size as little-endian `uint32`. A directory is a list
of entries tagged 1 (directory) or otherwise file; a file's extension is stored as a
reversed four-byte tag. The full entry layout is in
`src/formats/include/harmless/formats/rez.h`.

Verified 2027-01-01 with `rezls` against NOLF1 GOTY's `NOLFCRES003.REZ` and
`NOLFGOTY.REZ` and NOLF2's `GAME.REZ` (from the disc images): the file lists
match `rezextract.py` exactly. In those archives every file description is
empty and no file has keys. NOLF2's `GAME.REZ` has 24 empty directories
(size 0) whose offsets coincide with other blocks, so a reader must not treat a
repeated offset as a cycle when the directory is empty.

Players may have disc images rather than an installed game, so the data layer
reads archives straight from ISO 9660 images (`src/formats/iso9660.cpp`).
Verified 2027-01-01: `isols` lists all four NOLF1 GOTY and NOLF2 disc images
identically to 7-Zip, using their Joliet names, and `rezls --iso` reads the
archives inside them identically to extracted copies.

`tools/prepare-data.sh` turns the disc images into an install-like folder,
with 7-Zip and unshield (1.5.1, MIT; it reads NOLF2's InstallShield 6
cabinets). Verified 2027-01-01 against the nolffan `retail-files.txt` lists
(size and SHA-256): from the NOLF1 GOTY images all 15 prepared files match;
from the NOLF2 USA images with the English 1.3 update applied, all 12 match.
The update (`nolf2-update_1x3.exe`, identical to the published one) is a
self-extracting InstallShield setup whose `PatchEN` group holds
`Update_v1x3.rez` and replacement `autoexec.cfg` and `Profiles/Default.prf`.

NOLF2's discs are CD mode 2 form 1 (seen in an Alcohol 120% `.mdf` dump of
the USA discs), so the user data in each 2352-byte raw sector starts at byte
24, not 16. A converter that assumes mode 1 produces an image shifted by 8
bytes per sector that no ISO reader can open.

On the discs, NOLF1's archives are plain files (`Data/` on both CDs). Of
NOLF2's, only `GAME.REZ` is; the rest are inside InstallShield cabinets
(`DATA2.CAB`, `data3.cab`), and `Update_v1x3.rez` comes from the 1.3 patch, not
the discs.

## Rendering

**NOLF1.** The engine calls the renderer through one struct, `RenderStruct`: 15
engine callbacks and 37 renderer functions. `src/modern/render/` implements it
over `rdev.h`, an OpenGL 1.x-shaped device (texture combiners, matrix stacks,
immediate mode, alpha test, linear fog). A backend that emulates that small
state machine with shaders gives us a modern NOLF1 renderer with the core
almost unchanged, except for its 32-bit layouts. Notes for that backend:

- Rendering is called from more than one thread (loading screens); the core
  uses a recursive lock.
- View weapons rely on depth clamping, for which mobile support must be
  checked.
- Movies are drawn through DirectDraw stand-ins that we should remove.

**NOLF2.** Start from the macOS port's `sys/shared/` and write a new backend for the
Metal one's interface (world, model, draw-primitive, texture, device).

**Textures** include DXT1/3/5. Desktop GPUs support these; many mobile GPUs do
not, so plan for decoding on load.

`.dtx` as read by `src/formats/dtx.cpp`, verified 2027-01-01 with
`dtxtool scan` over every texture in both prepared games: all 4,166 NOLF1 and
4,037 NOLF2 textures open, and every byte of each file is accounted for by
its header, mipmaps and sections.

| | NOLF1 | NOLF2 |
|---|---|---|
| 32-bit (stored format 0 or 3) | 1,508 | 710 |
| DXT1 / DXT3 / DXT5 | 2,440 / 57 / 160 | 2,192 / 75 / 1,060 |
| 32-bit palettised (format 7) | 1 (`PALLETE32` section) | 0 |
| Cube maps (`CUBEMAPDATA` section) | 0 | 26 |

All are version -5. Sections have a 32-byte header: type[15], name[10],
3 bytes of padding (not zeroed), uint32 length. A cube map's `CUBEMAPDATA`
holds exactly five more full mipmap chains after the first face. Decoding was
checked by eye on one palettised, one DXT1 and one DXT5 texture, and the
DXT5 alpha channel numerically. One DXT1 interface texture has upside-down
text; whether that is how the art is stored or the engine flips it is not
yet checked.

## Sound

- NOLF1's engine calls Miles directly, from eight files in `engine/lithtech`;
  its sound filters are 19 separate Miles plugins. NOLF2 has a proper seam,
  `ILTSoundSys` (`runtime/sound/src/iltsound.h`), with a null driver.
- Formats met: PCM, IMA ADPCM, MP3 in WAV.
- nolfsrc's `docs/BUILDING.md` lists Miles behaviours the game depends on:
  volume curve, pan law, loop points in ADPCM blocks, clipping, and playing a sound
  from inside an archive.

## Music

This is where the games differ most.

- **NOLF2** needs no synthesiser. The macOS port found that its `.sgt` files are
  playlists of external MP3-in-WAV files with musical timing, with no DLS banks,
  chord maps or bands. A control-file parser, a RIFF reader and overlapping
  streams are enough; `macos_music.cpp` does it in about 1,200 lines.
- **NOLF1** uses real DirectMusic with DLS instrument banks
  (`Music/*/*.dls`), according to nolfsrc. That project ships Microsoft's DLLs, which is no
  use on Linux or Android. We need a DLS synthesiser plus segment, style and
  transition playback. **This is the largest piece with no reusable
  implementation in the references.**

## Movies

Bink in both games. Both `nolffan` projects decode it with FFmpeg.
