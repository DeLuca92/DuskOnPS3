# DuskOnPS3 — progress log and handoff notes

Last updated: 2026-11-28 (night). Current build: **v0.2 #42**. Read this first when picking the
work up again; `docs/M2_PLAN.md` has the graphics design in detail.

## Where things stand

| Milestone | State |
| --- | --- |
| M0: game + JSystem compile for the PPU | ✅ |
| M1: the game loop runs on a real PS3 (null graphics) | ✅ tag `v0.1.0-m1` |
| M2: graphics on the RSX through melee-ps3's GP decoder and backend | 🚧 title scene full screen (#35) |
| M3: DualShock 3, sound output (cellAudio) | 🧪 #37 first try: `compat/pad_ps3.cpp`, cellAudio pump in `compat/sdl_ps3.cpp` |
| M4: performance (30 fps with graphics), 720p, real-hardware polish | ⏳ |

**Latest (#35):** the title scene (Link on Epona, castle tower, sky) fills the screen with its
textures and colours, ~40 fps by eye, no sound yet. Wrong still: blown-out bright areas (the glow /
bloom passes), parts of Epona and of the background missing, a 32-pixel black strip on the right and
bottom of the 640x480 frame (content ends at 608x448). Fixed on the way: #34 offscreen frame buffers
(a second EFB target; before it every frame was opaque black), #35 the GX 342-pixel scissor box
offset (BP 0x59) that Aurora's GXInit leaves out (the picture sat in the bottom-right corner).
Dumps are now two `duskonps3_xfb_150|300_640x480.raw`.

**Earlier (#30/#31):** the Nintendo logo appeared, drawn by the RSX, but off centre; then
the logo scene, opening scene, title scene (Link, Midna, Epona) and the attract demo (PLAY_SCENE +
MOVIE_PLAYER) ran for minutes with no picture after the logo. 17-30 fps logic, sound engine at the
right pace, no stall.

**Build #32** dumps raw frames to `/dev_hdd0/tmp/melee_xfb_<n>_640x480.raw` and
`melee_display_<n>_1920x1080.raw` at presents 50..300 (ARGB8888). Next step: get those files and look at
them (convert with Python/PIL: `Image.frombytes('RGBA', (w,h), data)` after reordering ARGB → RGBA) to
see where the picture goes wrong (position, colour, missing draws). The log of #31/#32 also prints the
backend's stats every 300 presents (`gx stats at present ...`) and melee-ps3's "not drawn as on the
GameCube" reports.

## The people and the setup

- Owner: the user (GitHub `DeLuca92`), repo **github.com/DeLuca92/DuskOnPS3** (public, GPL-2.0).
- Console: PS3 on **HEN** with **webMAN MOD**; tests on real hardware only (no emulator on this PC).
  The external USB HDD is NTFS, so the game reads the disc image from the internal HDD:
  `/dev_hdd0/game/DUSK00001/USRDIR/` (the user's image is `The Legend of Zelda - Twilight Princess (PT-BR).gcm`,
  game ID GZ2E01 — any .iso/.gcm/.ciso/.gcz there is found).
- Transfer: FileZilla to webMAN's FTP (user `root`/anonymous, no password, plain FTP); PKGs go to
  `/dev_hdd0/packages/` and are installed from Package Manager → Install Package Files → Standard.
- The run log: `/dev_hdd0/tmp/duskonps3.log` (also copied to a USB stick at exit when present).
- The PKG is built on this PC and copied to `/home/daniel/windows/zelda-ps3/DuskOnPS3.pkg`.
  The XMB title shows the build (`DuskOnPS3 v0.2 #<commit count>`, `+` when uncommitted); the log's
  first line repeats it.
- GitHub Actions builds the PKG only on demand (Run workflow) or on a `v*` tag; the user asked to keep
  it off until a ~90% version. Local incremental builds take 1-2 minutes.
- The user writes in Portuguese; replies go in Portuguese.

## Folder layout on this PC (`/home/daniel/windows/zelda-ps3`)

| Folder | What |
| --- | --- |
| `tp-ps3/` | **this repository** (DuskOnPS3) |
| `dusklight/` | TwilitRealm/dusklight at 77705f8 with aurora 3227d76 and borealis 4ac5e70 |
| `work/src/dusklight` | mirror of the above with `patches/` applied (`tools/sync_src.sh`); `tp-ps3/external/dusklight` links here |
| `work/deps` | pinned third-party sources (`tools/fetch_deps.sh`, `deps.lock`) |
| `toolchain/ps3dev` | PS3DK v0.29.0: prebuilt PPU/SPU GCC 16.1 + host tools; PSL1GHT and the SDK built from `PS3DK/` |
| `PS3DK/` | PS3DK source checkout (its CMake toolchain file and scripts) |
| `DuskOnVita/`, `refs-melee-ps3/` | reference clones |
| `DuskOnPS3.pkg`, `DuskOnPS3_hello.pkg` | latest PKGs for the console |

## How to build

```bash
cd /home/daniel/windows/zelda-ps3/tp-ps3
./tools/sync_src.sh                          # after changing patches/
./tools/ps3_build.sh build-ps3 duskonps3_pkg  # build/ PKG in build-ps3/duskonps3.pkg
cp build-ps3/duskonps3.pkg ../DuskOnPS3.pkg
```
Commit before building a test PKG so the XMB title has a clean build number. A fresh machine:
`tools/setup_ps3dk.sh` (toolchain + SDK) and the CI workflow show every step.

## What was done, in order

1. **Research** of the references (README "References"): melee-ps3 is the PS3-side foundation (its
   author pointed us there); DuskOnVita is the model for the Dusklight side; PS3DK gives GCC 16 with C++20.
2. **M0**: PS3DK's PPU compiler; 3 Dusklight patches (big-endian host, mod meta pointer width, BE<Vec>
   wrapper copies + an upstream slip in d_a_tag_guard); abseil patched for newlib/LV2.
3. **M1** (six console runs):
   - platform layer `platform/ps3`: main (log, display, disc search, game_main), Aurora glue/window
     without WebGPU/SDL, SDL3 shim (`compat/sdl_ps3*.cpp`), no symbol manifest, networking unavailable;
   - memory: 160 MiB malloc arena (`PS3TC_HEAP_SIZE`; default 64 MiB too small for the 64 MiB MEM1, 180 MiB
     left no room for thread stacks), pthread_create wrapped for 256 KiB default stacks (64 KiB default);
   - audio stream callback paced at 48 kHz by a PS3 thread (surplus carried; first version ran 2.4x fast);
   - **Aurora on big-endian** (`patches/aurora/0002`): `bswap` swapped unconditionally, so every FIFO
     command was byte-reversed; FIFO processed on the game thread (`patches/aurora/0001`);
   - watchdog + run log with wall-clock times; auto-quit to the XMB after 15 s without a frame.
4. **M2** so far:
   - melee-ps3's `ps3/gx` imported to `platform/ps3/gx_rsx/melee` (GPL-2.0 → the repo is GPL-2.0 now);
   - `gx_rsx/melee_os_shim.c` (its os services), `melee_sdk/` (C types), on-demand 16 MiB chunk map
     host pointer ↔ "physical" address (the GP packs texture/copy addresses in 24 bits of 32-byte units);
   - `gx_rsx/aurora_ext.inc` (included by gp.c): Aurora's extension commands (opcode 0x50) → GP state
     (array bases, texture/TLUT/copy addresses, TLUT size field, copy format bits, indexed/sized draws);
   - `gx_rsx/gx_glue.c`: Aurora's FIFO bytes into the GP ring at drain; each frame ends with an injected
     display copy (Aurora's GXCopyDisp writes nothing) and a present; Aurora's command processor replaced
     (`TP3_GX_RSX` option);
   - fixes from console runs: flip status polled with a 100 ms cap (the flip handler stopped after two
     flips); **command buffer segment callback** set with PS3DK's compact 8-byte descriptors (melee-ps3
     assumed LP64 24-byte ELFv1 descriptors → the GP thread stopped at frame 4).

## Things to remember

- melee-ps3 assumes **64-bit pointers** (PSL1GHT LP64) in places: the SPU vertex jobs (`vxjob*.c`) are
  the remaining risk; DuskOnPS3 is ILP32 (PS3DK default, like Sony's SDK and the GameCube).
- Unsupported so far in the adapter: Aurora's offscreen frame buffer (BEGIN/END_OFFSCREEN), full
  projection matrices, depth snapshots for GXPeekZ, little-endian vertex arrays (logged once).
- melee-ps3's backend lacks indirect texturing and TEV compare (TP uses them: water, heat haze, twilight).
- The local XMB icon comes from the user's box art: `platform/ps3/pkg/ICON0.local.png` (gitignored,
  never committed). Public PKGs will need an original logo.
- Don't post console IDs (IDPS/PSID) anywhere.

## Build #42 (while the console was away, untested; XMB shows #42)
- Two-compare alpha test (foliage, grass, hair) in the fragment program: tevgen.c gen_alpha_test, a
  KIL (fpgen.c fp_kil_zero: MOV with condition write, then KIL EQ.x, fp_control 0x80), chosen by
  backend.c alpha_eval() == 2 and in the program key.
- Indirect dynamic matrices (5-7 s, 9-11 t), as Dolphin.
- Fix: gp.c tev_bp() did not count the indirect registers (0x06-0x0E, 0x25-0x27), BP 0xF3 and the
  texture size registers as TEV state, so a change to them kept the previous program (indirect in #38
  could use stale matrices or texture sizes).
- The #40 trace (SELECT+START) is still the next thing to read for the cream ground / characters.

## Where to pick up (end of 2026-11-28)
Build #40 is on the console side, untested. #39's shots (`dumps/png/duskonps3_shot_*.png`) and switches
showed: the HUD is right; in game the ground and characters are flat cream (the sunset light colour)
even with fog, offscreen draws and TEV compare off, and bloom / depth of field changes did not fix it.
So those draws' textures come out white or wrong (a missing texture samples black, so it is not a
failed lookup). Menu text shows wrong symbols (probably the same texture problem: fonts are I4/IA4).
#40: SELECT+START logs the next 200 draws with XF channel/texgen registers, TEV stages and each bound
texture (address, format, size, levels, EFB copy or not, the middle texel). Next: read that trace for
the ground draws and fix the texture path (candidates: texture formats or mip levels as Aurora packs
them, texcoord generation / texture matrices, TLUT naming).
Note: "GX draws" > "RSX draws" in the stats is batching, not lost draws (dropped is 0).

## Build #39: pad debug switches (runtime/debug_keys.cpp)
#38 on the console: sound right (0 short blocks), DualShock works, game playable, the 608x448
strip fixed. Still wrong: Link / Epona drawn as flat cream silhouettes on the title; in game Link and
the ground invisible; menu text shows wrong symbols. Hold SELECT and press: L1 bloom mode, R1 depth of
field mode, L2 fog, R2 indirect, △ offscreen draws (shadows, blur), □ TEV compare, START save the
frame (/dev_hdd0/tmp/duskonps3_shot_*.raw). The run log records each switch.

## Build #38
- #37 died at once: `SDL_GetTicks` (used by the pad code) was not in the SDL shim, so it was a stub
  trap. Added; `tools/ps3_build.sh` now fails when the link has stub symbols not listed in
  `tools/stubs_baseline.txt`.
- Copy textures named by number (Dusklight's blur / depth of field: GXCopyTex((void*)0..3, 100)) get
  their own 1 MiB each in physical slot 30 (`aurora_ext.inc` aurora_tex_phys); before, they overwrote
  each other (suspected cause of the cream haze over the title scene).
- melee-ps3's tevgen now draws TEV compare stages and indirect texturing (static matrices, wrap,
  add-previous; dynamic s/t matrices and bump alpha still missing), checked on the PC with a test
  program (`fp` output, 16 registers).

## Build #37 (died at start)
- M3: DualShock 3 as SDL gamepads of type PS3 (Aurora's PS3 default mapping: X=A, O=B, □=X, △=Y,
  R1=Z, L2/R2 analog = L/R, Start); pads polled in `aurora/window_ps3.cpp` poll_events, which reports
  AURORA_CONTROLLER_ADDED/REMOVED. Sound: a cellAudio port (16 blocks, 6 queued) is the clock for the
  game's audio callback; falls back to clock pacing without output.
- M2: `patches/aurora/0003` sends GXSetDispCopySrc to `gx_glue.c`, which uses it for the display
  copy (expected 608x448: the 32-pixel black strip).

## Next steps

1. Get the #32 frame dumps and log; fix the off-centre logo and the missing title picture.
2. Textures and TEV (step 5-6 of `docs/M2_PLAN.md`): logo and title screen correct.
3. M3: DualShock 3 through cellPad (melee-ps3's pad code), sound through cellAudio from the pump
   thread in `compat/sdl_ps3.cpp`.
4. M4: speed (GP thread overlap instead of syncing every drain, SPU vertex jobs once ILP32-safe, fewer
   RSX finishes), 16:9, 60 fps via Dusklight's frame interpolation later.
