<h1 align="center">Mario Kart DS on FPGA</h1>

<p align="center">
  Native ARM32 game code · RasterIX graphics · Digilent Zybo Z7-10
</p>

<p align="center">
  <img src="docs/images/badges/zynq.svg" alt="Zynq-7000" height="28" /> &nbsp;
  <img src="docs/images/badges/languages.svg" alt="C / C++ / Verilog" height="28" /> &nbsp;
  <img src="docs/images/badges/linux.svg" alt="Linux" height="28" /> &nbsp;
  <img src="docs/images/badges/vivado.svg" alt="Vivado 2024.2" height="28" />
</p>

<p align="center">
  <a href="#hardware">Hardware</a> ·
  <a href="#vivado-reports">Vivado reports</a> ·
  <a href="#gameplay">Gameplay</a> ·
  <a href="#build-and-run">Build & run</a> ·
  <a href="docs/README.md">Documentation</a>
</p>

Mario Kart DS running on a **Zybo Z7-10**, with the game executing natively on the Zynq ARM processor and its 3D graphics rendered by a RasterIX-based FPGA pipeline. Linux handles the platform services; the CPU composes the two DS screens for output through the board's HDMI connector.

**Board milestone reached.** SD boot, FPGA rendering, keyboard input, and driving in a race have been demonstrated on hardware. This remains a work in progress: 60 FPS is not reached, and intermittent USB disconnects and rendering compatibility still need work. [Board-test notes →](docs/BOARD_TEST_20261209.md)

## Hardware

<p align="center">
  <a href="docs/images/diagnostic-build/placement.svg">
    <img src="docs/images/diagnostic-build/placement.png" alt="Implemented XC7Z010 design, colored by hierarchy: RasterIX GPU, AXI DMA, performance ILA, display, and control logic" width="900" />
  </a>
</p>

<p align="center">
  <sub>The working diagnostic build, placed and routed. Rendered with <a href="https://github.com/rardino/fpga-design-implview">fpga-design-implview</a>. Click for the vector image.</sub>
</p>

The design splits the work across the Zynq processing system and programmable logic:

- **ARM + Linux:** native game execution, input, texture preparation, 2D composition, and presentation.
- **FPGA:** RasterIX 3D rendering, AXI command transport, display scanout, and synchronized controller inputs.
- **Shared DDR:** command buffers, textures, color/depth/stencil buffers, and the final RGB565 display buffer.

The target is **XC7Z010-1CLG400**, with a **100 MHz** logic clock and **640 × 480** video output. The two **256 × 192** DS screens are stacked in the output frame. Display refresh and rendered game FPS are separate measurements.

[![Vivado system block diagram showing the ARM processing system, RasterIX, AXI DMA, shared-memory interfaces, display, and ILA](docs/images/diagnostic-build/block-design.png)](docs/images/diagnostic-build/block-design.png)

<sub>Actual Vivado block design for the diagnostic build. Open the image to inspect the connections.</sub>

## Vivado reports

These captures are from the **December 9 diagnostic/ILA build**, restored to the SD card on December 10. They include the performance ILA and debug hub. The later W-fog v2 experiment is documented separately; its results are not substituted here.

### Resource utilization

[![Vivado post-route resource utilization bar chart](docs/images/diagnostic-build/vivado-utilization-chart.png)](docs/images/diagnostic-build/vivado-utilization-chart.png)

- **LUTs:** 15,217 / 17,600 — 86.46%
- **Registers:** 18,917 / 35,200 — 53.74%
- **Block RAM:** 19.5 / 60 tiles — 32.50%
- **DSPs:** 12 / 80 — 15.00%

**Timing:** +0.109 ns setup slack and +0.021 ns hold slack, with zero failing setup or hold endpoints. Full counts and remaining methodology warnings are in the [hardware results](docs/HARDWARE_RESULTS.md).

### Power estimate

[![Vivado on-chip power summary showing 2.006 W total, component breakdown, and Low confidence](docs/images/diagnostic-build/vivado-power-summary.png)](docs/images/diagnostic-build/vivado-power-summary.png)

**2.006 W estimated on-chip power**, including the ARM processing system. Vivado reports **Low confidence**, with no simulation activity file. This is an implementation estimate, not a measured board-power result.

<details>
<summary><strong>Build identity and measurement scope</strong></summary>

- Saved project: `build/vivado_perf_ila_v2/mario_zybo.xpr`.
- Saved implementation: `mario_zybo.runs/impl_1/system_wrapper_routed.dcp` inside that project directory.
- The restored boot image retains the newer minimap and input-recovery software fixes.
- The implementation image shows resource placement on Vivado's tile grid, not a physical die photograph or a to-scale floorplan.
- The snapshot date shown by the viewer is the export date; the underlying diagnostic build completed December 9.
- Source hashes, exact resource counts, and figure provenance are in [Hardware results](docs/HARDWARE_RESULTS.md).

</details>

## Gameplay

<p align="center">
  <a href="docs/images/gameplay/figure8-board.png">
    <img src="docs/images/gameplay/figure8-board.png" alt="Mario driving on Figure-8 Circuit on the Zybo Z7-10, with both DS screens and the corrected minimap visible" width="640" />
  </a>
</p>

<p align="center">
  <sub>Figure-8 Circuit, captured directly from the Zybo framebuffer on December 10, 2026. W-fog v2 hardware with the minimap fix, before the diagnostic-bitstream rollback.</sub>
</p>

## Build and run

The project uses **Vivado, Vitis, and PetaLinux 2024.2**. Source preparation needs Git and Python 3.10+. ARM software builds use a Linux toolchain; board deployment uses the SDK matching the PetaLinux image.

```sh
git clone https://github.com/S0hamJosh1/Zybo_MKDS.git
cd Zybo_MKDS
python scripts/fetch_dependencies.py
python scripts/generate_config.py
python scripts/prepare_hardware.py
python scripts/prepare_rasterix.py
```

Upstream revisions are pinned in [`dependencies.lock.json`](dependencies.lock.json). Dependencies, generated projects, and binary outputs stay outside version control.

<details>
<summary><strong>Create a fresh Vivado project</strong></summary>

With no project open in Vivado 2024.2, replace the path below with your checkout and run:

```tcl
source {C:/path/to/Zybo_MKDS/hardware/create_project.tcl}
source {C:/path/to/Zybo_MKDS/hardware/build.tcl}
```

This creates `build/vivado/mario_zybo.xpr`, runs synthesis and implementation, checks setup/hold slack, and exports the bitstream and XSA to `artifacts/hardware/`. Inspect the timing, DRC, and CDC reports before deployment.

The README images describe a saved diagnostic build. Current sources include subsequent hardware work, so a fresh build is not a byte-identical reproduction of that snapshot. For the ILA build and experiment history, see the [Vivado handoff](docs/VIVADO_PERFORMANCE_HANDOFF.md).

</details>

<details>
<summary><strong>Build the software and prepare Linux</strong></summary>

Follow [Native ARM build](docs/NATIVE_BUILD.md) for the software toolchain and [Linux deployment](docs/DEPLOYMENT.md) for the matching image, SDK, DMA driver, and application bundle. The native game requires Linux/POSIX; it is not a standalone Vitis application.

Supply your own game data. The tested build uses **USA / AMCE**:

```sh
python scripts/check_rom.py /path/to/your/cartridge-dump.nds --region usa
```

ROMs, extracted game assets, saves, and boot images are not included in this repository.

</details>

<details>
<summary><strong>Run offline checks</strong></summary>

On Linux with GCC, CMake, Python, Tcl, and Icarus Verilog:

```sh
bash scripts/check_offline.sh
```

The script covers configuration, Python checks, Tcl syntax, host tests, and the frame-swap RTL simulation when Icarus is available. Hardware implementation and board tests are separate. More renderer and game-validation evidence is in [RasterIX integration](docs/RASTERIX.md) and the [documentation index](docs/README.md).

</details>

<details>
<summary><strong>Keyboard controls</strong></summary>

| Key | Action |
| --- | --- |
| Arrow keys | Navigate / steer |
| Z / X | DS A / B — confirm or accelerate / back or brake |
| Enter / Right Shift | Start / Select |
| A / S | L / R shoulder buttons |
| C / V | DS X / Y |
| I / J / K / L | Move the virtual stylus |
| Space | Touch the bottom screen |
| Esc | Quit the application |

</details>

## Repository map

| Directory | Contents |
| --- | --- |
| [`hardware/`](hardware/) | Vivado project scripts, block design, RTL, and constraints |
| [`software/`](software/) | ARM platform layer, rendering backend, and diagnostics |
| [`linux/`](linux/) | DMA driver, device-tree integration, and PetaLinux recipes |
| [`scripts/`](scripts/) | Dependency preparation, builds, validation, and deployment |
| [`tests/`](tests/) | Host, renderer, and RTL regressions |
| [`tools/`](tools/) | Board bring-up and graphics capture/replay tools |
| [`docs/`](docs/README.md) | Architecture, build guides, measurements, and board history |

## Credits

Built on [RasterIX](https://github.com/ToNi3141/RasterIX), [mkds-android](https://github.com/RonyxDumb/mkds-android), and Digilent's [board definitions](https://github.com/Digilent/vivado-boards) and [constraints](https://github.com/Digilent/digilent-xdc). Implementation visualization by [fpga-design-implview](https://github.com/rardino/fpga-design-implview).

Upstream copyright notices are retained in derived files. RasterIX is GPL-3.0-or-later; the pinned upstream projects retain their respective licenses. Nintendo game data is supplied separately by the user.
