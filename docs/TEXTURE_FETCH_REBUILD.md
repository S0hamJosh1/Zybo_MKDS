# Texture-fetch fix: Vivado handoff

## Board findings (2026-12-02)

The existing SD card boots Linux 6.6.40, enumerates the USB Dell keyboard, and
loads the DMA driver. The original framebuffer node failed with `No memory
resource`. Adding address/size cells and an identity `ranges` mapping to its
`chosen` parent fixes that failure. The user confirmed two stacked color
gradients with black borders on HDMI after the corrected DTB was booted.

The FPGA smoke test passes its earlier untextured/depth/blending checks, then
fails on the first opaque textured triangle: pixel `00000000`, zero covered
pixels. UART reads confirmed the expected RGB5551 texture data in reserved DDR.
The exported hardware has texture caching enabled and texture filtering disabled.
RasterIX incorrectly gates cache fetching on `ENABLE_TEXTURE_FILTERING`, so
nearest-neighbor requests skip DDR reads and sample uninitialized cache memory.

`scripts/rasterix_effects.py` removes that filtering dependency for both TMUs,
retaining the TMU-enable and texture-source conditions. This patches the prepared
RTL used by Vivado; pinned upstream files remain unchanged. Bilinear hardware
remains disabled in the board configuration.

**The checked-in bitstream and XSA predate this fix. A new Vivado build and board
smoke-test pass are required before starting the game.** This workstation has no
Vivado installation. Simulation does not establish fit, timing, or gameplay.

## Nikhil: rebuild with Vivado 2024.2

From the repository root in a terminal:

```sh
git checkout foundation
git pull --ff-only origin foundation
python scripts/fetch_dependencies.py
python scripts/generate_config.py
python scripts/prepare_rasterix.py
```

For an existing project, open `build/vivado/mario_zybo.xpr`. In Vivado's Tcl
console, change directory to this checkout and run:

```tcl
reset_run synth_1
source hardware/build.tcl
```

Reset synthesis so the changed prepared RTL is rebuilt; implementation must
also be regenerated. For a fresh checkout without that project, close any open
project, change directory to the checkout, and instead run:

```tcl
source hardware/create_project.tcl
source hardware/build.tcl
```

The creation script refuses to overwrite an existing project. The build script
checks routed setup/hold timing before exporting. Review timing, utilization,
DRC and CDC reports. Commit/push the newly generated tracked files:

- `artifacts/hardware/mario_zybo.bit`
- `artifacts/hardware/mario_zybo.xsa`
- `artifacts/hardware/{timing,utilization,drc,cdc}.rpt`

Do not reuse the old bitstream just because the project opens successfully.

## Linux/SD follow-up after the new hardware export

Import the updated XSA into the matching PetaLinux 2024.2 project and package a
new `BOOT.BIN` with the matching FSBL, new `.bit`, and U-Boot. Copy that boot image
to the SD boot partition after backing up the old one. A standalone Vitis
application is not required for SD boot.

For a complete Linux rebuild, apply the regenerated `linux/system-user.dtsi`
through the existing PetaLinux installation workflow, review any file-conflict
reported by the installer, then rebuild `image.ub`. See [deployment](DEPLOYMENT.md).

The currently tested card uses `system-fbfix.dtb` and a `uEnv.txt` override to
boot the existing FIT kernel with the corrected external DTB. Preserve those
files while updating `BOOT.BIN`; the existing FIT still contains the old DTB.
During diagnosis, `systemd.mask=zybo-mkds.service` in `uEnv.txt` deliberately
prevents game startup. Remove that argument after installing the new hardware,
or boot with it retained and run the tests manually as root first:

```sh
modprobe zybo_rix_dma
/opt/zybo-mkds/zybo_diagnostics framebuffer /dev/fb0
/opt/zybo-mkds/zybo_rix_smoke
```

Only after the complete smoke test passes, remove the diagnostic mask and reboot
to exercise the normal startup service and USB keyboard controls. Do not bypass
the service's smoke-test prerequisite. Keyboard enumeration is confirmed;
physical input events, gameplay and performance still need testing.

Full-card integrity verification remains deferred at the owner's request after
earlier readback mismatches. A successful Linux boot does not resolve that issue.

## Source regression

On Linux with Verilator 5.026+ and a C++ toolchain:

```sh
python3 scripts/prepare_rasterix.py
python3 scripts/test_texture_fetch.py
python3 -m unittest discover -s tests -p 'test_*.py'
python3 scripts/generate_config.py --check
```

Set `VERILATOR` to an executable path if it is not on `PATH`. The texture test
uses the actual prepared RenderCore/cache/MMU/AXI path, injecting a texel request
after the rasterizer. It first restores the original gate and requires the
missing nearest-neighbor DDR-read failure, then checks the corrected core with
filtering disabled and enabled. This is a targeted fetch regression, not a
complete rendered-triangle simulation. Logs are in `build/texture-fetch-regression`.
