# Offscreen RasterIX integration

The first backend renders the DS 256x192 3D layer through RasterIX, reads it back,
and hands it to the existing 2D compositor/capture code. It never swaps HDMI to
a DS-sized framebuffer. The CPU still composes and presents both screens.

## Current scope

Implemented: clip-space triangles/quads, per-polygon viewport, vertex color,
perspective texture coordinates, opaque depth testing, binary-alpha textures,
modulate/decal, nearest sampling, repeat/clamp, and mirrored texture expansion.
Textures are decoded from each snapshot's VRAM and palette using the upstream
decoder, then uploaded as RGB5_A1. Mirrors double the corresponding dimension;
the expanded texture must fit the configured 256x256 TMU limit.

The prepared EF core now stores RGBA8888 offscreen, with one readback. HDMI
scanout remains RGB565. The matching DS blender preserves source RGB over an
empty destination, blends RGB using five-bit alpha weights, and keeps max alpha.
Rebuild **both hardware and software**; the upstream RGB565 bitstream is incompatible.

Fractional textures use one binary RGB5_A1 mask per occupied alpha level, with
polygon alpha applied to each draw. This retains all 32 original alpha levels
without reducing RGB precision or rasterizing pixels on the CPU. Extra texture
uploads and draws are a performance tradeoff requiring board measurement.

Wireframe, equal-depth, toon/shadow polygons,
and over-limit textures cause whole-frame software fallback *before* submission.
No partially rendered frame is presented. This follows the existing software
reference's approximate Z-buffer behavior, not exact DS rasterization: W-buffer,
fog, edge marking, clear-image/depth semantics, and polygon-ID behavior still
need work. The original software fallback also has these limitations. Do not
describe this as complete DS graphics compatibility or a speedup yet.

## Build and enable

```sh
python scripts/prepare_rasterix.py
bash scripts/resume_linux_build.sh -DZYBO_HEADLESS=ON -DMKDS_REGION=usa \
  -DZYBO_ENABLE_RASTERIX=ON -DZYBO_RASTERIX_MODEL=ON
MKDS_RASTERIX=1 bash scripts/test_rom_headless.sh /path/to/US.nds 3600 usa \
  --press 330:A:4 --press 650:A:4 --press 900:A:4 --press 1150:A:4 \
  --press 1400:A:4 --press 1650:A:4 --press 1900:A:4 --press 2150:A:4 \
  --press 2400:A:4 --press 2650:A:4 --press 3000:A:600
```

`ZYBO_RASTERIX_MODEL=ON` executes RasterIX's own command-consuming software model,
not FPGA logic. `OFF` selects DMA transport for the board. Leave `MKDS_RASTERIX`
unset for the original software reference. Logs identify the selected backend,
fallback reasons, and rendered/fallback counts. Initialization/transport errors
stop execution rather than quietly pretending to have accelerated the game.
The headless runner only renders dumps and display-capture frames, so these
counts are render calls, not every simulated game frame.

`MKDS_RIX_TRACE=1` logs effects per rendered snapshot. `MKDS_RIX_STRICT=1`
rejects any fallback; `MKDS_RIX_STRICT=driving` rejects it while the player drives.
These checks do not turn the model into FPGA hardware.

Run `bash scripts/test_rasterix_model.sh` after creating a Linux staging build.
It tests clear transparency, triangle orientation, depth occlusion, RGB/coverage
agreement, texture holes, mirroring, viewport placement, untouched fallback
output, and context reuse. It does not validate RTL or hardware DMA.
It also checks fractional clear/polygon alpha and every A5I3 alpha value.
`bash scripts/test_rasterix_rtl.sh` independently simulates the matching blender
over every source/destination alpha pair, randomized RGB, and CE stalls.

## Pinned upstream adaptations

`scripts/prepare_rasterix.py` keeps exact-match changes in an ignored build copy:

- Initial framebuffer address matches the buffer selected by back-buffer readback.
- Destruction stays offscreen instead of redirecting HDMI scanout.
- The one-TMU software model stops indexing a nonexistent second interpolator.
- Model texture-page addresses subtract the configured GRAM base before indexing
  host memory. Hardware commands retain their physical addresses.
- Model texture sampling treats S and T wrapping independently and initializes
  disabled texture attributes instead of reading indeterminate values.

Readback uses `pipeline().readBackColorBuffer`, which emits commit/fence commands.
`glFinish` and `glFlush` are stubs in this revision and are not used as fences.
The hardware's actual completion/DDR visibility must still be verified on board.

## Hardware handoff still in progress

The project now has a bounded DMA kernel driver, versioned userspace transport,
PetaLinux recipe, and asset-free `zybo_rix_smoke` executable. See
[DMA bring-up](../linux/RASTERIX_DMA.md). The module compiles against Linux 5.15
host headers; the board frontend and smoke test compile for ARM32. Runtime DMA,
the target PetaLinux kernel build, Vivado fit/timing, and board rendering remain
unverified. Do not substitute the upstream example DMA-proxy driver.

## US game evidence

An ARM/QEMU run completed 3,600 simulated frames with RasterIX model mode enabled:
93 calls rendered visible geometry, 27 cleared empty scenes, and 39 used software
fallback. The course intro (including road, grandstand, sky, and track textures)
was visually inspected. Fractional-alpha textures in character selection and
translucent/large-mirrored textures during racing still trigger fallback.
These are model results, not FPGA performance numbers or a complete accelerated
race. Headless capture/dump behavior means render-call counts differ from frames.
