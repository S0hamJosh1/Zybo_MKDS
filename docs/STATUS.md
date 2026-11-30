# Phase 1 status

## Verified offline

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
  and rejects conflicts in offline tests. Actual image/SDK builds await the XSA.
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
- Hardware Tcl files are syntactically complete. This is not Vivado validation.
- Native ARM32 headless US build links with Clang 14, Cortex-A9/NEON hard-float.
- Live framebuffer frontend and diagnostics also cross-compile successfully;
  actual framebuffer, input, and audio operation still need board testing.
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

## Implemented, awaiting build or hardware validation

- Vivado 2024.2 project and block-design scripts for Z7-10.
- Pinned RasterIX EF integration and official Zybo PS preset/pins.
- Game entry point using the software reference rasterizer and upstream 2D
  composition, including the upstream display-capture path.
- Linux RGB565 framebuffer output and polled evdev/UIO controls.
- Reserved-memory and DMA-proxy device-tree configuration.

## Remaining Phase 1 work

- Broader runtime coverage, particularly completed races and item use.
  Clang is the selected upstream compiler; GCC is not a validated game build.
  Inspection found the pinned portify implementation does not emit the overlay
  section pragmas mentioned in its comments. The race-unload/re-entry check
  passed, but a natural race finish still needs testing;
  do not infer correct resets from those comments alone.
- Full Vivado validation, synthesis, implementation, utilization and timing.
- Validate the project DMA driver and recipe against the PetaLinux board kernel,
  then exercise interrupts, readback, timeout recovery, and DDR visibility.
- Broader graphics compatibility: edge marking, clear-image mode,
  wireframe, equal-depth and DS W-buffer/anti-aliasing precision. Fractional alpha
  and race shadows are implemented; see RASTERIX.md for tested scope.
- Display presentation synchronization: the software baseline writes one
  scanout buffer and may tear. The CDC test alone does not prove tear-free
  rendering or absence of stale DDR transactions.
- Physical controller menu/touch mapping, audio, automated startup, saves.
- Reproducible PetaLinux/Vitis packaging and a complete Phase 2 handoff.
- Audit remaining ARM linker warnings: the game's 16-bit wchar ABI is bridged
  by upstream port_* functions, but the mixed-ABI linker warnings remain visible.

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
