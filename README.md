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
  <a href="#build-and-run">Build &amp; run</a> ·
  <a href="#keyboard-controls">Controls</a>
</p>

Mario Kart DS runs natively on the **Zybo Z7-10**. The Zynq ARM processor runs the game under Linux and combines the two DS screens for HDMI output. The FPGA renders the 3D graphics using RasterIX.

The board boots from SD and supports keyboard-controlled racing. Frame rates are below 60 FPS, USB keyboards occasionally disconnect, and some graphics effects still render incorrectly.

## Hardware

<p align="center">
  <a href="docs/images/diagnostic-build/placement.svg">
    <img src="docs/images/diagnostic-build/placement.png" alt="Implemented XC7Z010 design, colored by hierarchy: RasterIX GPU, AXI DMA, performance ILA, display, and control logic" width="900" />
  </a>
</p>

<p align="center">
  <sub>The working diagnostic build, placed and routed. Rendered with <a href="https://github.com/rardino/fpga-design-implview">fpga-design-implview</a>. Click for the vector image.</sub>
</p>

| Component | Role |
| --- | --- |
| ARM + Linux | Game logic, input, texture preparation and 2D composition |
| FPGA | RasterIX 3D rendering, AXI command transport, display scanout and controller synchronization |
| Shared DDR | Command buffers, textures, color, depth, stencil and the RGB565 display buffer |

The target is **XC7Z010-1CLG400**, with a **100 MHz** logic clock and **640 × 480** video output. The two **256 × 192** DS screens are stacked in the output frame. Display refresh and rendered game FPS are separate measurements.

[![Vivado system block diagram showing the ARM processing system, RasterIX, AXI DMA, shared-memory interfaces, display, and ILA](docs/images/diagnostic-build/block-design.png)](docs/images/diagnostic-build/block-design.png)

<sub>Actual Vivado block design for the diagnostic build. Open the image to inspect the connections.</sub>

## Vivado reports

These reports cover the **December 9, 2026 diagnostic build** with the performance ILA and debug hub enabled. The RTL has changed since then, so a fresh build may produce different results.

### Resource utilization

[![Vivado post-route resource utilization bar chart](docs/images/diagnostic-build/vivado-utilization-chart.png)](docs/images/diagnostic-build/vivado-utilization-chart.png)

| Resource | Used | Available | Utilization |
| --- | ---: | ---: | ---: |
| LUTs | 15,217 | 17,600 | 86.46% |
| Registers | 18,917 | 35,200 | 53.74% |
| Block RAM tiles | 19.5 | 60 | 32.50% |
| DSPs | 12 | 80 | 15.00% |

Worst setup slack was **+0.109 ns** and worst hold slack was **+0.021 ns**. All setup and hold endpoints passed. Vivado reported two clock-definition warnings (`TIMING-4` and `TIMING-27`).

### Power estimate

[![Vivado on-chip power summary showing 2.006 W total, component breakdown, and Low confidence](docs/images/diagnostic-build/vivado-power-summary.png)](docs/images/diagnostic-build/vivado-power-summary.png)

Vivado estimated **2.006 W** of on-chip power, including the ARM processing system. It rated the estimate **low confidence** because the build lacked simulation activity data.

## Gameplay

<p align="center">
  <a href="docs/images/gameplay/figure8-board.png">
    <img src="docs/images/gameplay/figure8-board.png" alt="Mario driving on Figure-8 Circuit on the Zybo Z7-10, with both DS screens and the corrected minimap visible" width="640" />
  </a>
</p>

<p align="center">
  <sub>Figure-8 Circuit, captured directly from the Zybo framebuffer.</sub>
</p>

## Build and run

Use **Vivado and PetaLinux 2024.2**, Git, Python 3.10+, CMake and Clang 14. Vitis 2024.2 is optional for standalone diagnostics. The game runs on Linux and requires your own **USA / AMCE** cartridge dump.

```sh
git clone https://github.com/S0hamJosh1/Zybo_MKDS.git
cd Zybo_MKDS
python3 scripts/fetch_dependencies.py
python3 scripts/generate_config.py
python3 scripts/prepare_hardware.py
python3 scripts/prepare_rasterix.py
python3 scripts/check_rom.py /path/to/your/cartridge-dump.nds --region usa
```

[`dependencies.lock.json`](dependencies.lock.json) pins the upstream revisions. Build the bitstream, driver and application from the same revision to keep their graphics formats compatible.

<details>
<summary><strong>Create a fresh Vivado project</strong></summary>

With no project open, run these commands in the Vivado Tcl console using your checkout path.

```tcl
source {C:/path/to/Zybo_MKDS/hardware/create_project.tcl}
source {C:/path/to/Zybo_MKDS/hardware/build.tcl}
```

This creates `build/vivado/mario_zybo.xpr`, runs synthesis and implementation, checks setup/hold slack, and exports the bitstream and XSA to `artifacts/hardware/`. Inspect the timing, DRC, and CDC reports before deployment.

</details>

<details>
<summary><strong>Build PetaLinux and the ARM application</strong></summary>

Create a Zynq PetaLinux project on Linux and import the exported XSA with `petalinux-config --get-hw-description=/path/to/artifacts/hardware`. From the repository root, install the DMA driver recipe and configure systemd, USB keyboard support and an ext4 root filesystem on the second SD partition.

```sh
python3 scripts/install_petalinux.py /path/to/project
python3 scripts/configure_petalinux_sd.py /path/to/project
```

In the PetaLinux project, run `petalinux-config --silentconfig`, `petalinux-build` and `petalinux-build --sdk`. Install the SDK with `petalinux-package sysroot` and source its `environment-setup-*` file. Back in the repository, build the application with the matching SDK.

```sh
python3 scripts/prepare_port.py
cmake -S software -B build/sdk-arm \
  -DCMAKE_TOOLCHAIN_FILE=cmake/petalinux-clang.cmake \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DMKDS_REGION=usa -DZYBO_HEADLESS=OFF -DZYBO_GAME_TESTS=OFF \
  -DZYBO_ENABLE_RASTERIX=ON -DZYBO_RASTERIX_MODEL=OFF
cmake --build build/sdk-arm -j4
bash scripts/export_arm.sh build/sdk-arm artifacts/software
```

</details>

<details>
<summary><strong>Boot and run on the Zybo</strong></summary>

Package the FSBL, matching bitstream and U-Boot into `BOOT.BIN` alongside `image.ub` and `boot.scr` in the PetaLinux `images/linux` directory. From the repository root, create the SD image using new output paths.

```sh
sudo bash scripts/stage_sd_rootfs.sh /path/to/project/images/linux/rootfs.tar.gz \
  artifacts/software/rasterix-dma/mkds-zybo /path/to/your/cartridge-dump.nds \
  /path/to/new-rootfs-stage
sudo bash scripts/create_sd_image.sh /path/to/project/images/linux \
  /path/to/new-rootfs-stage /path/to/new-zybo.img
```

The image contains your game data. Keep it private. Writing it erases the target card, so verify the selected drive first. Connect a display to HDMI OUT and a USB keyboard to J11, then boot in SD mode. The `zybo-mkds` service loads the DMA driver and tests the FPGA before launching the game.

For an existing Linux installation with the matching driver, `python3 scripts/package_phase2.py` creates a software-only ZIP from a clean checkout and a fresh ARM export. Copy its `opt/` and `etc/` trees to the board, check executable permissions, and set the ROM, save and input paths in `/etc/default/zybo-mkds`. Run `systemctl daemon-reload` and `systemctl enable --now zybo-mkds`.

For startup errors, check `journalctl -u zybo-mkds -b` over UART at 115200 baud. Stop the service before reprogramming the FPGA.

</details>

<details>
<summary><strong>Run offline checks</strong></summary>

On Linux, install GCC, CMake, Python and Tcl. Icarus Verilog enables the frame-swap RTL simulation.

```sh
bash scripts/check_offline.sh
```

The script checks configuration, runs the Python and host tests, and validates Tcl syntax. [Gameplay test results](docs/gameplay-validation.json) cover the offline renderer.

</details>

## Keyboard controls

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

## Repository map

| Directory | Contents |
| --- | --- |
| [`hardware/`](hardware/) | Vivado project scripts, block design, RTL, and constraints |
| [`software/`](software/) | ARM platform layer, rendering backend, and diagnostics |
| [`linux/`](linux/) | DMA driver, device-tree integration, and PetaLinux recipes |
| [`scripts/`](scripts/) | Dependency preparation, builds, validation, and deployment |
| [`tests/`](tests/) | Host, renderer, and RTL regressions |
| [`tools/`](tools/) | Board bring-up and graphics capture/replay tools |
| [`docs/`](docs/) | Hardware diagrams, screenshots and gameplay test results |

## Credits

Built on [RasterIX](https://github.com/ToNi3141/RasterIX), [mkds-android](https://github.com/RonyxDumb/mkds-android), and Digilent's [board definitions](https://github.com/Digilent/vivado-boards) and [constraints](https://github.com/Digilent/digilent-xdc). Implementation visualization by [fpga-design-implview](https://github.com/rardino/fpga-design-implview).

Derived files retain upstream copyright notices. RasterIX is GPL-3.0-or-later. Other dependencies retain their respective licenses. Nintendo game data is supplied separately by the user.
