# Mario Kart DS on Zybo Z7-10

Native ARM32 Mario Kart DS software and a RasterIX-based FPGA graphics system.
Target board: **Digilent Zybo Z7-10, XC7Z010-1CLG400**.
Target tools: **Vivado, Vitis and PetaLinux 2024.2**.

## Current milestone

This repository contains the native ARM32 port, RasterIX integration, scripted
hardware design, offline regressions and Phase 2 deployment sources. It is
**not a board-validated game port yet**. Vivado timing closure and standalone
UART/GPIO bring-up passed on the Zybo Z7-10. The XSA-derived Linux image, SDK
and production ARM game are built; the next gate is SD boot and Linux graphics.

- Pinned upstream dependencies and download/check scripts.
- Tcl-created Vivado project and block design for the Z7-10.
- RasterIX external-framebuffer configuration, AXI DMA, shared DDR layout,
  RGB565 HDMI/DVI output, and controller GPIO.
- A tested frame-swap clock-domain handshake.
- Linux framebuffer/controller integration and a native game entry point.
- Offline memory-layout, pixel conversion, screen-placement, and input tests.

**Not yet verified:** Linux SD boot, USB keyboard enumeration, HDMI scanout,
FPGA DMA rendering, or gameplay on the board. The US game cross-build and a
3,600-frame native ARM run through menus into a race passed under QEMU user mode.
The optional offscreen RasterIX path preserves fractional alpha and supports
shadows, toon/highlight shading and final framebuffer fog. Strict ARM/QEMU model
tests rendered **7,801 snapshots across race quit/re-entry**, including **1,304
fog-enabled snapshots**, and **3,601 snapshots after save reload**, with zero
fallback. Toon is covered by synthetic tests; these game runs did not use it.
The completed-race regression adds **18,001 every-frame snapshots**, and the
rare-item regression adds **10,001**, both with zero fallback and real game
toon/highlight coverage. Test-only CPU steering leaves laps and finishes to the
game. Rare-item grants are explicitly logged and excluded from the board app.
Model tests, fragment RTL simulations and full-core elaboration also pass. See
[RasterIX validation and remaining limits](docs/RASTERIX.md).

A **60,000-frame full-cup test** completed all four 50cc Mushroom Cup races,
the gold-trophy screen and a return to racing. Its 4,296 sampled/capture renders
also had zero fallback. [Recorded gameplay evidence](docs/gameplay-validation.json)
distinguishes this sampled run from the every-frame regressions.

The board frontend now includes frame pacing, optional ALSA playback through
`aplay`, controller recovery and checked atomic saves. PetaLinux installation,
SDK configuration, an optional startup service and checked software bundling are
provided in [the deployment guide](docs/DEPLOYMENT.md). The SDK-built input,
pixel and save tests pass under Cortex-A9 QEMU. The current card has failed
readback verification and is reserved for an explicitly unverified boot trial.
See [status and remaining validation](docs/STATUS.md).

## Get the dependencies

Requires Git and Python 3.10 or newer:

```sh
python scripts/fetch_dependencies.py
python scripts/generate_config.py
python scripts/prepare_hardware.py
python scripts/prepare_rasterix.py
```

Dependencies live in ignored `third_party/` checkouts. Their exact revisions are
recorded in `dependencies.lock.json`. The downloader refuses to overwrite dirty
dependency checkouts. Do not edit the generated configuration files by hand.

## Open the hardware in Vivado

Start **Vivado 2024.2**, with no project open. In its **Tcl Console**, run:

```tcl
source {C:/path/to/Zybo_MKDS/hardware/create_project.tcl}
```

Replace the path with the location of this checkout. Braces preserve spaces.
The script creates `build/vivado/mario_zybo.xpr`, adds the sources and pin
constraints, creates/connects the block design, and generates its HDL wrapper.
You do **not** add every file manually through Add Sources.

This is a source-level design that still needs its first Vivado validation.
If Vivado reports an error, preserve the complete Tcl Console output. Do not
silence IP/constraint errors to continue. Once project creation works, run:

```tcl
source {C:/path/to/Zybo_MKDS/hardware/build.tcl}
```

That script runs synthesis/implementation, writes reports, and exports the
bitstream and XSA only after the checked setup/hold timing paths pass. Review
the complete timing, DRC, and CDC reports before programming the board.
The [verified hardware handoff](artifacts/hardware/) includes the timing-closed
bitstream, matching XSA, and routed reports for the Zybo Z7-10.

## Offline checks

On Linux, with GCC, CMake, Python, Tcl, and optionally Icarus Verilog:

```sh
bash scripts/check_offline.sh
```

The Tcl check verifies syntax completeness only, not Vivado IP semantics.
Hardware synthesis and board tests are separate acceptance steps.

## Game data

The prepared native port defaults to **USA (AMCE)**. It selects the US decomp
source list and regional code paths, and retains a matching-region loader check:

```sh
python scripts/check_rom.py /path/to/your/cartridge-dump.nds --region usa
```

The supplied `Mario.adding` matches the known USA hash and has now been exercised
through a race. Its extension is irrelevant; the file is not patched or renamed.
European builds can select `-DMKDS_REGION=eur`, but were not runtime tested here.
See [native ARM build and test steps](docs/NATIVE_BUILD.md).

Keep ROMs, extracted assets, save files, generated builds, and personal paths out
of Git. Decompiled source and original game assets are separate inputs.

## Next work

1. Start from the exported XSA. Standalone Vitis UART and onboard BTN0–BTN3 tests passed.
2. Build the matching PetaLinux 2024.2 image and SDK (see [deployment](docs/DEPLOYMENT.md)).
3. Run framebuffer/input diagnostics and the asset-free FPGA DMA smoke test.
4. Test the game, save reload and audio on the board; measure FPS, DMA latency,
   presentation tearing and worst-case translucent-effect costs.
5. Use those measurements to prioritize optimizations and the remaining DS
   compatibility limits documented in the renderer guide.

See [hardware/software interface](docs/ARCHITECTURE.md) and
[board bring-up](docs/BRINGUP.md).

## Upstream projects

- [RasterIX](https://github.com/ToNi3141/RasterIX), GPL-3.0-or-later.
- [mkds-android](https://github.com/RonyxDumb/mkds-android), native game/platform starting point.
- [Digilent board definitions](https://github.com/Digilent/vivado-boards) and
  [pin constraints](https://github.com/Digilent/digilent-xdc).

This repository retains upstream copyright notices in derived files. The full
third-party checkouts and their notices remain available via the pinned sources.
