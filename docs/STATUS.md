# Zybo port status

## Current milestone — December 10, 2026

Mario Kart DS has booted and reached user-controlled racing on the Zybo Z7-10.
The final tested configuration uses the December 9 diagnostic/ILA bitstream,
restored after the W-fog v2 experiment, with the newer minimap and input-recovery
software fixes. Rollback boot, two hardware smoke runs, and an exact saved-scene
comparison passed. The last recorded game launch was PID 543 after an accidental
Escape-key exit; process IDs below are historical session records, not live status.

60 FPS remains unmet. USB enumeration failures affected both tested keyboards;
controller reset and input reopening restore access, but the root cause remains
unconfirmed. Full physical-board race completion and exhaustive course/effect
coverage have not been established. Automatic startup was left masked for manual
testing. The [README hardware results](HARDWARE_RESULTS.md) identify the exact
diagnostic build pictured in the repository.

## Dated development notes

The entries below preserve earlier observations and pending work at each stage.
Later entries may supersede them; statements such as “running” refer to that
recorded test session.

**Latest: user-requested bitstream rollback.** Restored the previous working
diagnostic BOOT.BIN (SHA256 `d40504f83ed5214cbeb1c210b0b1a204af75cd69de587bddd5d7f5fd3cd3b5b8`)
to the verified SD card and safely ejected it. Only the boot container changed;
the root partition, current minimap/input fixes and saves were preserved.
The W-fog v2 boot file is retained as BOOT.WF2. Rollback boot is verified;
two hardware smoke runs and an exact saved-scene comparison pass. Mario is
running as PID 519 with the minimap/input fixes after an accidental Esc exit
and relaunch. The prior process IDs below are historical. Autostart remains masked.
Evidence and handoff: `build/sd-rollback-20261210/`.

**December 10 input/minimap investigation:** repeated USB enumeration failures
affected the original Dell 413c:2107 keyboard. Automatic input reopening is
implemented and verified after a controller reset without restarting Mario.
A first replacement-keyboard attempt retained the original device path and
was inconclusive; PID 865 now explicitly uses the replacement Dell 413c:2105.
The replacement initially worked but later developed the same USB error -71
enumeration failures. Both keyboards are now confirmed affected; the prior
short successful run did not establish stability. Power and the current
bitstream remain unconfirmed hypotheses. Controller reset plus automatic
input reopening restored the same race, as confirmed by the user. A temporary
demo recovery helper was extended at the user's request: PID 1655 runs from
board uptime 3226 through 5026 (30 minutes), independently of game exit, with
a 20-second reset cooldown and no five-reset cutoff. Mario is now PID 1664;
the previous game exited cleanly while the keyboard remained connected.
This is a mitigation, not a root-cause fix.

The missing Figure-8 minimap reproduces identically in upstream and optimized
2D rendering. A separate CPU VRAM bank remapping regression is reproduced and
fixed: moving an overlay bank to palette mode now restores the bank underneath.
Host and ARM-board regressions pass, along with 160 compositor equivalence
cases. Combined candidate `mkds-dec10-map` is installed and running; the user
confirms the Figure-8 minimap is now correct. The live process maps the full
128 KiB sub-background region to bank C as intended. Neither fix
requires a new bitstream. Details: [board tests](BOARD_TEST_20261209.md).

**December 10 timing repair:** the first nine-cycle W-fog implementation failed
setup by 0.310 ns. The exact radix-4 revision now passes full routed timing at
100 MHz: setup +0.120 ns, hold +0.006 ns, zero failing endpoints and zero routing
errors. RTL arithmetic/stall and integration regressions pass. The bitstream,
XSA, ILA probes and reports are exported to `artifacts/hardware_wfog_v2/`;
the project is `build/vivado_wfog_v2/mario_zybo.xpr`. The GUI's older v1 run
still represents the failed candidate. The updated SD card was verified by
full 4 GiB readback and has now booted on the board. Two hardware smoke runs,
four 100-repeat exact-frame benchmarks and 1,400 timed GPU replays pass.
The saved Mansion frame improves from 80.344 to 27.932 ms with identical pixels;
GPU-only time improves from 75.165 to 22.726 ms. The user confirms correct fog,
graphics and controls in Mansion, with no black bar. Mario is running as
`mkds-dec9-stencil` with 64 KiB commands. A confirmed Mansion driving sample
(40 windows / 1,012 frames) averages 24.88 FPS, range 18.94–27.97; 60 FPS is
not reached.

**December 9:** the refreshed SD card boots, both benchmark pixel comparisons
pass, and Mario reaches a user-confirmed race. A temporary matching-kernel DMA
module fixes the reproduced context-reopen failure in consecutive smoke tests.
A combined software candidate fixes the user-confirmed flickering black bar
and reduces fixed-frame 3D wall time from 37.39 to 28.23 ms, including command
buffer tuning, cached state and NEON conversion. The final 104 driving windows
aggregate to 28.37 FPS (23.36–34.20 FPS across varying scenes), with presentation
averaging 1.41 ms. Model, ARM pixel and repeated board smoke checks pass; the
user confirms correct graphics and controls. Mario remains running as the
separate `mkds-dec9-fast` candidate with 64 KiB buffers and the temporary DMA
module. Installed boot defaults are unchanged. See
[current board tests](BOARD_TEST_20261209.md).

**Vivado performance handoff reached:** resident GPU-command replay takes
18.251–18.252 ms with exact pixels and approximately 0.1 ms CPU time. That
unchanged graphics workload alone misses the 16.7 ms budget. The
[hardware handoff](VIVADO_PERFORMANCE_HANDOFF.md) specifies instrumentation,
reproduction and acceptance checks for the next bitstream. **60 FPS has not
been reached.** The black-bar fix itself requires no hardware change.

The subsequent diagnostic ILA bitstream now boots on the board. Two smoke
tests, the 100-repeat renderer benchmark, and 4,400 resident-command replays
passed exact pixels. JTAG captures are saved and show drawing backpressure;
they do not yet attribute the whole-frame bottleneck. The renderer remains
at 28.34 ms on the retained frame and GPU replay at 18.25 ms. The user confirms
correct Grand Prix graphics/controls with the black bar gone. Mario remains
running; the latest short driving sample is 25.52 FPS in unmatched scenes.

A subsequent stencil-state cache passes five model tests and two board smoke
runs. Off/on/on/off trials reduce retained-frame rendering from 28.30 to
27.77 ms with exact pixels; GPU-only replay improves only 18.253 to 18.203 ms.
The remaining GPU workload still misses the 16.7 ms budget. The user reports
Mario Circuit 1 faster and Luigi's Mansion slower among tested tracks; named
track captures are the next diagnostic step. This cache requires no new bitstream.
The named Luigi's Mansion time-trial capture isolates a major W-fog hardware
bottleneck: 80.34 ms renderer time / 75.17 ms resident GPU replay, versus
14.92 ms with deliberately altered Z fog. An exact nine-cycle reciprocal
replaces the 40-cycle divider in source and passes RTL arithmetic/stall and
integration checks. A new bitstream is now required; timing closure and board
validation are pending. The game has been restored with correct effects on the
current bitstream. See the latest hardware handoff section for the separate
`vivado_wfog_v1` project. No 60 FPS claim is made.
The December 4 shutdown and installation details below are historical.

The board is shut down for Nikhil's bitstream handoff. The
[final December 4 source checkpoint](BOARD_CLOCK_FIX.md#final-source-handoff-december-4)
includes later compositor, frame-overlap, texture-cache and vertex-submission
work plus profiling/benchmark tools. All 19 Python tests and five RasterIX-model
CTest checks passed at handoff. The earlier installed executable hashes below
do not identify this final source checkpoint; rebuild before comparing it.

The [December 4 board update](BOARD_CLOCK_FIX.md) records a replacement card
passing complete 4 GiB image readback and a lockstep clock fix that lets the
FPGA game reach an interactive menu, including after installation and reboot.
The follow-up added stage timings, texture reuse and faster CPU layer ordering.
The updated default executable reaches a visually confirmed race; sampled
driving is around 13 FPS, and matching title samples improved from 11.7 to
15.0 FPS. Later experimental builds, installed alongside that default, have
visually confirmed races and sampled 19–23 FPS in different scenes. The
fixed-frame tests in the board update isolate the measured gains; **60 FPS
has not been reached**. A smaller-command-batch experiment is built but still
awaits hardware testing. The board was cleanly powered off after the replay
tests; automatic startup remains masked. A full on-board race finish remains
unverified. The stock
DMA driver's restart timeout and candidate fix from the
[December 2 handoff](BOARD_DMA_MENU_HANDOFF.md) remain separate pending work.

## Verified offline

- Complete 50cc Mushroom Cup regression: **60,000 simulation frames**, normal
  three-lap finishes on Figure-8 Circuit, Yoshi Falls, Cheep Cheep Beach and
  Luigi's Mansion, gold trophy/results, menu return and another race. The
  **4,296 sampled/capture renders** include 436 driving, 6 toon/highlight and
  515 fog-enabled snapshots, with zero fallback. Trophy and post-cup gameplay
  images were inspected. This is sampled coverage, separate from the every-frame
  regressions below. CPU steering leaves award/demo/replay controllers untouched.
  The complete run uses a private executable copy and no forced-finish settings.
  Counts and executable/log hashes are in [gameplay-validation.json](gameplay-validation.json).

- Strict finish/re-entry regression: **18,001 snapshots**, 15,504 geometry,
  2,497 clears, 11,924 driving, 93 toon/highlight and 90 fog-enabled, zero fallback.
  Normal checkpoint progression finishes three Figure-8 laps at 169267 ms,
  reaches results, and advances into Yoshi Falls driving.
- Strict item regression: **10,001 snapshots**, 7,509 geometry, 2,492 clears,
  5,963 driving, 451 toon/highlight and 180 fog-enabled, zero fallback. Explicit
  grants exercise Bullet Bill, Blooper, Boo, triple red shells, Star and Lightning;
  player Star/Bullet/shrink states are asserted. Opponent Blooper ink on the
  followed view was visually inspected. Across these two tests, all 17 standard
  item kinds were logged as used by some kart; that does not prove every item's
  collision result or visible appearance. No forced finish/lap overrides were set.

- A sampled 15,000-frame CPU-driver run completed three Figure-8 laps through
  the actual checkpoint and goal logic (169267 ms) and reached results. It
  rendered 836 snapshots with zero fallback and logged 13 naturally used item
  kinds across all karts. This sampled run is not every-frame coverage.
- A sampled 12,000-frame fixture run used Bullet Bill, Blooper, Boo, triple red
  shells, Star and Lightning through normal AI item use. Its 806 renders had
  zero fallback; Bullet Bill, Boo invisibility and Star imagery were inspected.
  Opponent effects on the player and full-frame coverage are separate regressions.
- Audio transport tests cover sample counts, stereo byte ordering, spawning the
  playback process, bounded backpressure and broken pipes. A private headless WAV
  contains 9,628,707 stereo 48 kHz frames with nonzero audio; physical sound output
  is untested. Save-transaction and synthetic evdev/drop/disconnect tests pass.
- PetaLinux installation helper preserves existing project files, is idempotent,
  and rejects conflicts in offline tests. The XSA-derived image and SDK build
  successfully; see the Linux handoff below.
- Game-object symbol audit finds only explicit 16-bit wide-string bridges, with
  no direct Linux wide-character imports; mixed-ABI warnings remain visible.
- ARM32/QEMU pixel, input/drop/disconnect and atomic-save regressions pass via
  `scripts/test_platform_arm.sh`. Production DMA exports have no `zybo_test_*`
  symbols. Packaging tests reject model builds, test hooks, stale inputs and
  corrupted executable hashes.

- Shared configuration generates identical Tcl, CMake, and device-tree outputs.
- Memory-layout tests reject overlapping regions and out-of-range buffers.
- Platform code compiles on Linux with `-Wall -Wextra -Werror`.
- RGB565 conversion, both-screen placement, stride/padding bounds, and GPIO
  mapping tests pass.
- FrameSwapCdc passes simulation with different source/destination clock rates,
  delayed acknowledgements, and repeated swaps.
- Hardware Tcl passed offline syntax checks. See board results below.
- Native ARM32 headless US build links with Clang 14, Cortex-A9/NEON hard-float.
- Live framebuffer frontend and diagnostics also cross-compile successfully;
  framebuffer diagnostics now pass on the board. Physical input and audio still
  need testing.
- Supplied USA dump runs for 3,600 frames from a fresh save under QEMU ARM user
  mode: nickname confirmation, title/menu, class/character/kart/cup selection,
  race intro, then driving. Both screens render with the software reference
  rasterizer. This is not a Zybo performance or RasterIX rendering test.
- RasterIX model tests pass for depth, orientation, binary coverage, cutout
  textures, mirrors, mixed-axis wrapping, viewports, fallback, and repeated
  context creation on native Linux and the ARM32 build under QEMU.
- The strict US ARM/QEMU regression rendered every snapshot through the RasterIX
  model: 4,501 total, 2,009 geometry, 2,492 clears, 1,032 driving, **zero fallback**.
  Driving and translucent smoke imagery was inspected. This is one race segment,
  not a completed race or coverage of every course/item.
- Expanded strict run: 7,801 snapshots across Figure-8 Circuit, pause/quit,
  selection and Desert Hills; 3,815 geometry, 3,986 clears, 1,645 driving,
  1,304 fog-enabled, zero fallback. The fog-enabled driving image was inspected.
- Save reload: 3,601 snapshots, 2,209 geometry, 1,392 clears, 1,116 driving,
  zero fallback; the source save's hash stayed unchanged. These runs do not
  exercise toon polygons, completed races, every course or every item.
- Fractional clear/polygon alpha, every A5I3 alpha value, mirrored 1024-wide
  texture upload, six-bit polygon IDs, and shadows pass model tests.
- Blender and fragment-stencil RTL simulations pass, including backpressure.
- Toon/highlight model tests pass for all 32 table entries, alpha preservation,
  interpolated bands, textured highlights, saturation, table reloads and mode transitions. Toon RTL tests all 256 primary
  red values and stream bubbles; the complete patched EF core elaborates.
- Fog model tests cover Z/W distance, alpha-only mode, depth writes with zero
  output alpha, enable transitions and rear-plane clears. RTL covers every shift,
  table boundaries, reciprocal conversion and backpressure. The final framebuffer
  pass is tested for translucent fog-flag AND behavior, retained depth, depth
  updates, alpha-zero destinations and fullscreen coverage. Model tests pass on
  native Linux and ARM/QEMU; AddressSanitizer passes the synthetic suite.
  Full EF core elaborates with Verilator 5.026; upstream lint warnings remain.
- AddressSanitizer passes the synthetic renderer suite and replay of the race
  frame that exposed the large-texture uploader array overrun.
- The DMA kernel module compiles against Linux 5.15 x86-64 headers (not loaded).
  Board DMA game frontend and asset-free smoke test cross-compile for ARM32.
- ARM Debug smoke startup was fixed: heap snapshots are cleared in place instead
  of allocating 28 MB of stack temporaries. The DMA binary reaches the expected
  missing-device error under QEMU; DMA rendering itself is not tested there.

## Implemented, awaiting Linux hardware validation

- Vivado 2024.2 project and block-design scripts for Z7-10.
- Pinned RasterIX EF integration and official Zybo PS preset/pins.
- Game entry point using the software reference rasterizer and upstream 2D
  composition, including the upstream display-capture path.
- Linux RGB565 framebuffer output and polled evdev/UIO controls.
- Reserved-memory and DMA-proxy device-tree configuration.

## Zybo Z7-10 hardware handoff (2026-12-01)

Vivado 2024.2 routed `system_wrapper` on XC7Z010-1 at 100 MHz. Worst setup
slack was +0.190 ns and worst hold slack was +0.018 ns, with zero failing
endpoints. The [hardware artifacts](../artifacts/hardware/) include the same
bitstream inside and outside the XSA, plus timing, utilization, DRC and CDC reports.

Vitis standalone Hello World passed on Cortex-A9 core 0 over UART1 at 115200.
The [GPIO test](../hardware/tests/gpio_input.c) read AXI GPIO at 0x41200000.
Pressing BTN0 through BTN3 individually set bits 8 through 11, and releasing
each restored the idle reading 0x0FF. To repeat, use the test as the main
source in the standalone Hello World application for this XSA.

## Linux board diagnosis and next gate (2026-12-02)

Linux SD boot and USB keyboard enumeration pass. The initial static HDMI image
was traced to the simple-framebuffer node's missing parent address translation.
The corrected device tree registers `/dev/fb0`; the user confirmed two stacked
color gradients with black borders from the framebuffer diagnostic.

The FPGA smoke test passes its earlier untextured/depth/blending checks, then
fails on the first opaque textured triangle with zero covered pixels. Texture
DDR contents are correct. The prepared RTL now removes the erroneous dependency
of texture-cache fetching on bilinear filtering. The rebuilt bitstream and XSA from `133707f` passed routed timing.
See the [hardware handoff](TEXTURE_FETCH_REBUILD.md) for hashes, boot-image packaging
and the required on-board smoke test.
Gameplay remains blocked on that test; the startup assertion is retained.

The Verilator 5.026 texture-fetch regression reproduces zero DDR reads and a
zero texel with the original gate. The corrected core passes with filtering
disabled and enabled, fetching the expected opaque red texel through AXI.

The PetaLinux 2024.2 image, Linux 6.6.40 DMA module, matching SDK and production
ARM game have built successfully from the board-tested hardware export.
The SDK-built input, pixel and save tests pass under Cortex-A9 QEMU. All deployed
executables resolve their libraries against the staged root filesystem. USB host
support, keyboard auto-selection, persistent saves/logs and automatic startup are
included. The startup service requires a real FPGA smoke-test pass before the game.

The current 32 GB card completed full writes but failed checksum readback, even
after reseating and restarting the built-in reader. Independent reads found
differences beginning at byte 4,026,531,840 in the root partition. The card versus
reader/driver cause is unresolved. At the owner's request, further card verification
is deferred for an unverified Zybo boot trial. A successful boot alone would not
establish storage integrity; a different card/reader and full readback remain pending.
The private game dump, SD images and diagnostic logs stay outside Git.

To reproduce the build, follow [deployment](DEPLOYMENT.md). After replacing the
bitstream, run the complete DMA RasterIX smoke test before launching the game,
then check USB keyboard events and gameplay. Diagnostic HDMI scanout is confirmed;
textured on-board GPU rendering and gameplay are still unverified.

- Exercise DMA interrupts, readback, timeout recovery and DDR visibility on the board.
- Validate USB input events and successful game startup on the physical board.
- Test physical controls/stylus mapping, ALSA playback, saves across reboot,
  and measured game performance. Audio/frame pacing/save code is implemented;
  its physical operation cannot be established by QEMU or pipe tests.

## Known implementation and coverage limits

- Edge marking, clear-image mode, wireframe and equal-depth still trigger the
  explicit unsupported-frame guard. DS W-buffer and anti-aliasing precision
  remain approximations. Passing these regressions does not establish universal
  game compatibility; see RASTERIX.md. No fallback is hidden in a strict run.
- Display presentation synchronization: the software baseline writes one
  scanout buffer and may tear. The CDC test alone does not prove tear-free
  rendering or absence of stale DDR transactions.
- Alpha-slice rendering and per-frame texture uploads may be expensive. FPGA
  fit is established; measured board latency is needed before choosing optimizations.
- Clang is the selected game compiler; GCC is only tested for the platform and
  model helpers. The pinned portify implementation does not emit the overlay
  section pragmas mentioned in its comments. Lifecycle evidence comes from the
  actual finish/unload/re-entry tests, not those comments.
- The game's 16-bit wchar ABI uses audited port_* bridges. Mixed-ABI linker
  warnings remain visible; the symbol audit does not prove every data layout.
- No exhaustive all-course, multiplayer, mission or time-trial coverage is claimed.

## Supplied dump check

Read-only check of the supplied file:

- Size: 33,554,432 bytes (32 MiB).
- Header game code: AMCE (USA).
- SHA-1: `691e00d9a5dd80b04f80cc7559503e8b06848785`.
- Matches the USA hash recorded by the decompilation project.
- Pinned upstream defaults to Europe; `scripts/prepare_port.py` creates an ignored
  build copy with selectable US/EU source lists, defines, and matching code checks.
- Fixed ARM32 host metadata handling (`_FILE_OFFSET_BITS=64` and checked fstat).
  The original unchecked call caused a short ROM load and startup crash here.
- Completed the runtime test above. No ROM editing or asset upload performed.

## Commit practice

Commit coherent milestones with their validation results. Push to
`https://github.com/S0hamJosh1/Zybo_MKDS.git` as requested. Do not include ROMs,
assets, saves, build trees, tool downloads, credentials, or local environment
paths. Preserve the distinction between source implemented, offline tested,
Vivado verified, and board verified.
