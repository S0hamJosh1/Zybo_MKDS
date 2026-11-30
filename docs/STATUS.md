# Phase 1 status

## Verified offline

- Shared configuration generates identical Tcl, CMake, and device-tree outputs.
- Memory-layout tests reject overlapping regions and out-of-range buffers.
- Platform code compiles on Linux with `-Wall -Wextra -Werror`.
- RGB565 conversion, both-screen placement, stride/padding bounds, and GPIO
  mapping tests pass.
- FrameSwapCdc passes simulation with different source/destination clock rates,
  delayed acknowledgements, and repeated swaps.
- Hardware Tcl files are syntactically complete. This is not Vivado validation.

## Implemented, awaiting build or hardware validation

- Vivado 2024.2 project and block-design scripts for Z7-10.
- Pinned RasterIX EF integration and official Zybo PS preset/pins.
- Game entry point using the software reference rasterizer and upstream 2D
  composition, including the upstream display-capture path.
- Linux RGB565 framebuffer output and polled evdev/UIO controls.
- Reserved-memory and DMA-proxy device-tree configuration.

## Remaining Phase 1 work

- Clang ARM32 cross-build and runtime checks. GCC is not a supported substitute
  for the upstream `#pragma clang section` overlay handling.
- Full Vivado validation, synthesis, implementation, utilization and timing.
- Safe DMA-proxy integration and build recipes for the selected Linux version.
- A game-to-RasterIX backend. Upstream's external color buffer is RGB565 and
  does not directly supply the DS 3D layer's 5-bit alpha. This must be solved
  before claiming correct 2D/3D composition. Several GL operations are also
  unimplemented upstream; do not assume generic OpenGL compatibility.
- Display presentation synchronization: the software baseline writes one
  scanout buffer and may tear. The CDC test alone does not prove tear-free
  rendering or absence of stale DDR transactions.
- Physical controller menu/touch mapping, audio, automated startup, saves.
- Reproducible PetaLinux/Vitis packaging and a complete Phase 2 handoff.
- US ROM support or access to the supported European data for gameplay tests.

## Supplied dump check

Read-only check of the supplied file:

- Size: 33,554,432 bytes (32 MiB).
- Header game code: AMCE (USA).
- SHA-1: `691e00d9a5dd80b04f80cc7559503e8b06848785`.
- Matches the USA hash recorded by the decompilation project.
- Pinned native port explicitly checks for AMCP and compiles `version_EUR`.
- No gameplay test, patching, header editing, or asset upload has been performed.

## Commit practice

Commit coherent milestones with their validation results. Push to
`https://github.com/S0hamJosh1/Zybo_MKDS.git` as requested. Do not include ROMs,
assets, saves, build trees, tool downloads, credentials, or local environment
paths. Preserve the distinction between source implemented, offline tested,
Vivado verified, and board verified.
