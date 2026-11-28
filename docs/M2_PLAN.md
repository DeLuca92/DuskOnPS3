# Milestone 2: graphics on the RSX

Goal: the game's frames on screen, starting with the logo and title scenes, drawn by the PS3's RSX.

## Where milestone 1 left it

The whole game runs on a real PS3 at 30 fps with a null renderer: Aurora's GX frontend writes the
FIFO, Aurora's command processor decodes it into draws, and `platform/ps3/gfx_null` drops them.
The title scene issues 150 to 470 GX draws per frame.

## The approach

Aurora's renderer contract was made for WebGPU: raw GX vertex streams and arrays go to storage
buffers and generated WGSL shaders decode them on the GPU. The RSX (2006) cannot pull vertices from
storage buffers or run shaders of that kind, so implementing Aurora's contract on the RSX would mean
writing a CPU vertex decoder, a TEV shader generator and the rest from scratch.

[melee-ps3](https://github.com/Mayo1970/melee-ps3) already has all of that for the RSX, working at
the level the GameCube hardware works at: a GP thread decodes the FIFO into CP/XF/BP register state,
and a backend draws from it (`GpBackend`: draw, EFB copy, TLUT load, texture invalidation, present).
It converts vertices (optionally on an SPU), generates RSX vertex programs from the XF state and
fragment programs from the TEV state at run time, decodes GX textures and handles EFB copies and the
virtual XFB.

So DuskOnPS3 keeps Aurora's GX **frontend** (the game's GX calls write a GameCube-format FIFO) and
replaces Aurora's **command processor and renderer** with melee-ps3's GP decoder and RSX backend:

```
game GX calls -> Aurora GX frontend -> FIFO (GameCube format + Aurora extension commands)
              -> melee-ps3 GP decoder (gp.c) + Aurora extension adapter (new)
              -> melee-ps3 RSX backend (backend.c, tevgen/fpgen, xfgen/vpgen, vtx, texdec, rsxdev)
              -> display (replaces runtime/screen.cpp's clear-and-flip)
```

### Addresses

melee-ps3 refers to memory by GameCube physical address and maps it to the port's memory. The PS3
build uses 32-bit pointers, so a native pointer fits in a u32: DuskOnPS3 uses the native address as
the "physical" address (memory base 0), and arrays, textures and display lists the game points at
are read in place.

### Aurora's extension commands (`GX_AURORA`, about twenty)

The FIFO is the GameCube's except for commands Aurora adds because a desktop port has no physical
memory to point registers at. The adapter turns each into what the GP decoder expects:

| Aurora command | Becomes |
| --- | --- |
| `LOAD_ARRAYBASE` | CP array base and stride registers (native address) |
| `LOAD_TEXOBJ`, `LOAD_TLUT`, `DESTROY_*` | BP texture image/mode/size registers, TLUT load; texture cache invalidation |
| `DRAW_SIZED`, `DRAW_INDEXED` | draws with explicit vertex data |
| `LOAD_VIEWPORT_RENDER`, `LOAD_SCISSOR_RENDER`, `LOAD_PROJECTION_FULL` | XF viewport/projection, BP scissor |
| `LOAD_COPY_SRC/DST/DEST`, `BEGIN/END_OFFSCREEN` | EFB copy registers and copies |
| `REQUEST_DEPTH_SNAPSHOT` | depth readback for `GXPeekZ` (later) |
| `DEBUG_*` | ignored |

## Steps

1. **Import** melee-ps3's `ps3/gx` and the utility headers it uses (done:
   `platform/ps3/gx_rsx/melee`); DuskOnPS3 becomes GPL-2.0.
2. **Build it** in the PS3 build with small shims for melee-ps3's `os/` services (diagnostics,
   profiling, sync, memory-write tracking).
3. **RSX bring-up**: melee-ps3's RSX device and present path replace `runtime/screen.cpp`; the
   null renderer still drops draws; the screen shows the backend's clear colour. System dialogs keep
   working.
4. **Feed the FIFO**: at `fifo::drain`, Aurora's buffer goes to the GP decoder instead of Aurora's
   command processor. Extension adapter for arrays and draws: first polygons, untextured.
5. **Textures**: `LOAD_TEXOBJ`/`LOAD_TLUT` and the texture cache; the Nintendo logo screen.
6. **TEV, blending, fog, alpha test, EFB copies**: the title scene.
7. **What Melee does not use and Twilight Princess does**: indirect texturing (water, heat haze,
   twilight effects), TEV compare stages, more texture and copy formats.

Each step is tested on a real console; the run log reports what the backend could not draw
(`GxRsxStats.unsupported`, one bit per feature).

## Design notes for steps 3 and 4 (from reading both code bases)

- **One owner for the RSX.** melee-ps3's `dev_init` (rsxInit, display buffers, vblank handler) and
  its GP thread own the RSX; `runtime/screen.cpp` also calls rsxInit and lv2 allows one. So
  `runtime/screen.cpp` moves onto melee-ps3's device: the pulsing colour, system dialogs (which need
  frames kept flipping) and the exit path all go through it. Steps 3 and 4 land together: the game's
  own display copy (`GXCopyDisp`) becomes the presented frame, as in melee-ps3.
- **Feeding the decoder.** At Aurora's `fifo::drain`, the game thread copies Aurora's FIFO bytes
  unchanged into melee-ps3's GP ring (`gx_pipe.h` producer) and calls `gp_fifo_sync`. The GP thread
  decodes standard GameCube commands as it does for Melee; one new case in `gp.c` (marked
  `DuskOnPS3:`) handles Aurora's opcode `GX_AURORA` (0x50, a u16 sub-command follows).
- **"Physical" addresses.** The GP packs texture/TLUT/copy addresses as 24-bit counts of 32-byte
  units (512 MiB). Heap objects on the PS3 live near 0x4195_0000, so native pointers do not fit:
  `gx_rsx/melee_os_shim.c` maps registered host regions (the malloc arena, the program image) into a
  compact physical space, and `OSPhysicalToCached`/`OSCachedToPhysical` in melee-ps3's code use that
  map. Display lists called by native pointer need the same translation in `gp.c`'s list call.
- **SPU vertex jobs** assume 64-bit pointers (melee-ps3 builds LP64); DuskOnPS3 is ILP32, so vertex
  conversion stays on the PPE at first.

### Aurora extension payloads (big-endian, after `0x50` and the u16 sub-command)

| Sub-command | Payload |
| --- | --- |
| `LOAD_ARRAYBASE` (+ CP array index in the low bits) | u64 pointer, u32 size, u8 little-endian flag; a CP `ARRAYSTRIDE` write follows |
| `LOAD_TEXOBJ` | u8 map id, u64 pointer, u32 width, u32 height, u32 format, u32 tlut, u8 has mips, u32 object id, u32 data version |
| `LOAD_TLUT` | u8 index, u64 pointer, u32 format, u16 entries, u32 object id, u32 data version |
| `LOAD_COPY_SRC` | u32 left, top, width, height |
| `LOAD_COPY_DST` | u32 width, height, format, u8 mipmap |
| `LOAD_COPY_DEST` | u64 pointer; the BP copy-execute write (0x52) follows |
| `DRAW_SIZED` | u8 draw command, u32 byte count, then a normal draw |
| `DRAW_INDEXED` | u8 format\|GX_TRIANGLES, u16 vertices, u32 indices, vertex data, host-endian u16 indices |
| `LOAD_VIEWPORT_RENDER` | f32 left, top, width, height, near, far |
| `LOAD_SCISSOR_RENDER` | u32 left, top, width, height |
| `LOAD_PROJECTION_FULL` | f32 values (projection matrix) |
| `DESTROY_TEXOBJ` / `DESTROY_TLUT` | u32 object id |

Texture wrap/filter/LOD come from the texture object's mode registers, which Aurora also packs.
