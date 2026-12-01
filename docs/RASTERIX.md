# Offscreen RasterIX integration

The first backend renders the DS 256x192 3D layer through RasterIX, reads it back,
and hands it to the existing 2D compositor/capture code. It never swaps HDMI to
a DS-sized framebuffer. The CPU still composes and presents both screens.

## Current scope

Implemented: clip-space triangles/quads, per-polygon viewport, vertex color,
perspective texture coordinates, depth testing, fractional polygon/texture alpha,
modulate/decal, nearest sampling, repeat/clamp, and mirrored texture expansion.
Textures are decoded from each snapshot's VRAM and palette using the upstream
decoder, then uploaded as RGB5_A1. Mirrors double the corresponding dimension;
the expanded texture must fit the configured 1024x1024 limit. The texture cache
remains 8 KiB. A pinned-upstream upload bug was fixed: large base textures visited
mip slots beyond the original nine-entry array even with mipmapping disabled.

The prepared EF core now stores RGBA8888 offscreen, with one readback. HDMI
scanout remains RGB565. The matching DS blender preserves source RGB over an
empty destination, blends RGB using five-bit alpha weights, and keeps max alpha.
Rebuild **both hardware and software**; the upstream RGB565 bitstream is incompatible.

Fractional textures use one binary RGB5_A1 mask per occupied alpha level, with
polygon alpha applied to each draw. This retains all 32 original alpha levels
without reducing RGB precision or rasterizing pixels on the CPU. Extra texture
uploads and draws are a performance tradeoff requiring board measurement.

The low stencil byte retains six-bit polygon IDs, a translucent marker, and a
shadow mask. Repeated translucent IDs do not blend twice. Shadow masks record depth
failures; shadow draws exclude their own surface ID. Clear depth is respected.
The compact stencil register has a project-specific 32-bit layout and supports
only the four test masks and four write masks used by this renderer.
The framebuffer plane is now **32 bits per pixel**: bits 7:0 are stencil, bit 8
is the retained fog flag, bits 15:9 are zero, and bits 31:16 hold fog distance.
The memory map reserves four bytes per pixel for this plane. Old eight-bit
stencil bitstreams are incompatible with the new software.

Toon lookup runs on interpolated primary red before texture modulation. Highlight
uses primary red as gray intensity and adds the selected toon color afterwards,
with saturation. Alpha is preserved. Both model and RTL implement this using
feature bits 9/10 and a 64-word table upload on the existing fog command stream.
The even words hold RGB555 in bits 22:8 and fog density in bits 6:0. Word 1 holds
fog offset in bits 14:0 and shift in bits 19:16. This is a one-TMU project
extension, not a generic OpenGL shader API.

Fog supports the 32-entry density table, offset/shift, Z or W distance, per-polygon
enable, alpha-only mode and uniform rear-plane fog. First boundary is offset plus
step; shifts 11..15 select only the endpoints. Density 127 maps to 128. Texture
holes leave the rear-plane metadata intact. W distance uses an integer reciprocal of RasterIX's
interpolated inverse-W, with backpressure for 40 cycles. Z fog accepts one pixel
per clock. These are pipeline capabilities, not measured board performance.

Fog is applied **once to the completed framebuffer**, after translucent blending
and shadow draws. Opaque fragments replace the fog flag; translucent fragments
AND their flag with the destination. Fog distance changes only on depth writes.
The final fullscreen GPU pass fetches color and metadata, changes color only,
then proceeds to normal readback. Even an alpha-zero destination participates.
Feature bits 11/12 select alpha-only/W distance; bit 13 selects the final pass;
bit 14 supplies the rear-plane fog flag during clears. The final-pass wrapper
disables blend/test operations while keeping framebuffer fetches enabled.

The near-boundary DS fog-alpha glitch and exact DS six-bit color rounding are
not reproduced. W-buffer depth tests still use the existing Z approximation.
Table semantics reference: [GBATEK](https://mgba-emu.github.io/gbatek/#400035ch---fog_offset---fog-depth-offset-w).

Wireframe, equal-depth, enabled edge marking/clear-image modes,
and over-limit textures cause whole-frame software fallback *before* submission.
No partially rendered frame is presented. This follows the existing software
reference's approximate Z-buffer behavior, not exact DS rasterization: W-buffer
precision, DS anti-aliasing, and those unsupported modes still need work.
The original software fallback also has limitations. Do not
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
By default the headless runner renders dumps and display-capture frames.
The strict regressions set `MKDS_EVERY=1` to render every snapshot.

`MKDS_RIX_TRACE=1` logs effects per rendered snapshot. `MKDS_RIX_STRICT=1`
rejects any fallback; `MKDS_RIX_STRICT=driving` rejects it while the player drives.
These checks do not turn the model into FPGA hardware.
`bash scripts/test_rasterix_driving.sh /path/to/US.nds` enables `MKDS_EVERY=1`
and verifies 4,501 rendered snapshots, at least 1,000 driving snapshots, and zero
fallback. PNGs remain sampled every 100 frames. Allow several minutes under QEMU.
`bash scripts/test_rasterix_reentry.sh /path/to/US.nds` tests race quit/re-entry
and fog-enabled driving. `bash scripts/test_rasterix_save_reload.sh /path/to/US.nds
/path/to/test.sav` reopens a private copy of an existing save. Both test every
snapshot and verify zero fallback; allow up to 30 minutes on slower hosts.
`MKDS_RIX_CAPTURE=/private/path/frame.snapshot` saves the latest raw snapshot for
`zybo_rix_smoke frame.snapshot` replay. Snapshots contain game assets; keep them
private and out of Git. The format is a debugging ABI, not a portable save format.

Run `bash scripts/test_rasterix_model.sh` after creating a Linux staging build.
It tests clear transparency, triangle orientation, depth occlusion, RGB/coverage
agreement, texture holes, mirroring, viewport placement, untouched fallback
output, and context reuse. It does not validate RTL or hardware DMA.
It also checks fractional clear/polygon alpha, every A5I3 alpha value, interpolated
toon bands, textured highlights, and final fog ordering with translucent overlap.
`bash scripts/test_rasterix_rtl.sh` independently simulates the matching blender
over every source/destination alpha pair, randomized RGB, and CE stalls.
It also simulates the modified fragment pipeline's IDs, shadow writes, alpha
rejection and backpressure, plus fog lookup/reciprocal math, retained metadata,
and consecutive final-pass fragments. `python scripts/check_rasterix_elaboration.py` uses
Verilator 5.026 or newer (optional `VERILATOR=/path/to/verilator`) to elaborate the
complete EF wrapper at the board's parameters. Upstream warnings remain in
`build/rasterix-elaboration.log`; this is not a clean lint or Vivado timing pass.

## Pinned upstream adaptations

`scripts/prepare_rasterix.py` keeps exact-match changes in an ignored build copy:

- Initial framebuffer address matches the buffer selected by back-buffer readback.
- Destruction stays offscreen instead of redirecting HDMI scanout.
- The one-TMU software model stops indexing a nonexistent second interpolator.
- Model texture-page addresses subtract the configured GRAM base before indexing
  host memory. Hardware commands retain their physical addresses.
- Model texture sampling treats S and T wrapping independently and initializes
  disabled texture attributes instead of reading indeterminate values.
- RGBA framebuffer, DS blend, masked stencil, and larger texture upload
  support are paired in `scripts/rasterix_effects.py` and `hardware/rtl/ZyboDsBlend.v`.
- `scripts/rasterix_shading.py` adds toon/table commands; `rasterix_postfog.py`
  adds retained fog metadata and generates the final-pass wrapper from the
  upstream fragment interface. Matching model logic lives in `ZyboDsEffects.hpp`.
  `ZyboDsToon.v` and `ZyboDsFog.v` implement the lookup and fog arithmetic.
- The command parser drains fragments and outstanding AXI writes between
  triangles. The EF memory path has no read-after-write hazard protection;
  retaining the upstream overlapping-triangle fast path would corrupt blending.

Readback uses `pipeline().readBackColorBuffer`, which emits commit/fence commands.
`glFinish` and `glFlush` are stubs in this revision and are not used as fences.
The hardware's actual completion/DDR visibility must still be verified on board.

## Hardware handoff

The project now has a bounded DMA kernel driver, versioned userspace transport,
PetaLinux recipe, and asset-free `zybo_rix_smoke` executable. See
[DMA bring-up](../linux/RASTERIX_DMA.md). The module compiles against Linux 5.15
host headers; the board frontend and smoke test compile for ARM32. Runtime DMA,
the target PetaLinux kernel build, Vivado fit/timing, and board rendering remain
unverified. Do not substitute the upstream example DMA-proxy driver.

## US game evidence

The baseline strict ARM/QEMU regression rendered **every snapshot**, not just dumps:
4,501 total, 2,009 geometry, 2,492 clears, and **1,032 driving snapshots with zero
fallback**. Driving screenshots show the race, translucent smoke, track textures,
and the 2D HUD. AddressSanitizer also passes the synthetic suite and the captured
race frame that previously crashed the large-texture uploader.

The expanded final-fog regression (`scripts/test_rasterix_reentry.sh`) rendered
**7,801 snapshots**: 3,815 geometry, 3,986 clears, 1,645 driving and **1,304 with
fog enabled**, zero fallback. It enters Figure-8 Circuit, pauses/quits, returns
to selection and enters Desert Hills. A second run (`test_rasterix_save_reload.sh`)
loads a copy of a previous save and renders **3,601 snapshots**, including 1,116
driving, zero fallback. Both preserve private ROM/save/image artifacts outside Git.

Those two early game runs had zero toon frames. Later strict regressions cover
completed racing and actual game toon/highlight effects:

| Run | Rendered snapshots | Driving | Toon/highlight | Fog enabled | Fallback |
| --- | ---: | ---: | ---: | ---: | ---: |
| Three-lap finish, results, Yoshi Falls entry | 18,001 | 11,924 | 93 | 90 | 0 |
| Rare-item fixtures | 10,001 | 5,963 | 451 | 180 | 0 |

`test_rasterix_finish.sh` uses normal game CPU steering and checkpoint/finish
logic; no forced lap or goal overrides. `test_rasterix_items.sh` injects possession
of six rare items, then lets the AI and normal item machinery use them. Opponent
Blooper/Lightning target the player's view/state. Star, Bullet Bill and shrink
state are asserted; Bullet Bill, Boo invisibility, Star and Blooper ink imagery
were inspected. All 17 standard item kinds were logged across the two runs,
including opponents; use events alone do not establish every collision or pixel.

The separate 60,000-frame Mushroom Cup regression completed Figure-8 Circuit,
Yoshi Falls, Cheep Cheep Beach and Luigi's Mansion, displayed the gold trophy,
returned to menus and started another race. Its 4,296 sampled/capture renders
(436 driving, 6 toon/highlight, 515 fog-enabled) had zero fallback. The trophy
and post-cup gameplay images were inspected. See [the evidence record](gameplay-validation.json)
for exact counts and executable/log hashes.

These are ARM/QEMU software-model results, not FPGA timing/performance evidence.
W-buffer and anti-aliasing remain approximations; the unsupported modes above
remain explicit compatibility limits. Thirty-two alpha-slice draws and texture
reuploads can be expensive; profile on the actual FPGA before claiming playable
frame rates or selecting the next optimization.
