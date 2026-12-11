# Software and Linux deployment

Linux SD boot, HDMI output, FPGA rendering, and keyboard-controlled gameplay
have been demonstrated on the board. The final December 10 test returned to the
December 9 diagnostic bitstream with newer software fixes. See [project status](STATUS.md)
and [hardware results](HARDWARE_RESULTS.md) for that configuration.

This guide describes building and packaging a matching hardware/Linux/software
set. Earlier bring-up notes below retain the context of their original tests;
they are not a statement that gameplay is still awaiting first validation.

## Hardware, Vitis and Linux

1. In Vivado 2024.2, source `hardware/create_project.tcl`, then
   `hardware/build.tcl`. Fix validation, fit and timing failures before proceeding.
2. Use the XSA in Vitis 2024.2 for a standalone UART/GPIO diagnostic. The game
   requires Linux/POSIX and cannot be dropped into a standalone Vitis BSP.
3. Create a Zynq PetaLinux 2024.2 project on a supported Linux host and import
   that same XSA. Use `petalinux-config --get-hw-description=<XSA-directory>`.
4. From this checkout run `python3 scripts/install_petalinux.py /path/to/project`.
   It adds the DMA recipe, kernel fragment, graphics memory map and Zybo Z7 USB
   host/PHY wiring. Existing
   project settings remain; differing project-owned files cause an explicit error.
5. Run `petalinux-config -c rootfs`. Select the added `zybo-rix-dma` package and
   `alsa-utils-aplay` if using sound. Include systemd if using the supplied service.
   Include the C++ runtime (`libstdc++`) and GCC runtime (`libgcc`), in addition
   to the image's glibc runtime; the RasterIX application is dynamically linked.
   Select an SD/ext4 persistent root filesystem or mount a persistent SD partition
   for saves. Keep a writable save directory; RAM-only rootfs loses saves at reboot.
   For the USB-keyboard SD image, `python3 scripts/configure_petalinux_sd.py /path/to/project`
   selects systemd, SD/ext4 on `/dev/mmcblk0p2`, the driver and required runtime
   packages, and four build jobs. Regenerate with `petalinux-config --silentconfig`.
6. Append `uio_pdrv_genirq.of_id=generic-uio` to the project's existing kernel
   boot arguments for the controller UIO node. Preserve its console/root arguments.
   Verify `axi_dma_0` and `axi_gpio_0` labels in the generated PL device tree.
7. Build with `petalinux-build`. Inspect the final kernel configuration against
   `linux/zybo-kernel.cfg`; configuration fragments can be overridden. Package the
   FSBL, same bitstream and U-Boot using PetaLinux's Zynq boot packaging workflow.
   Assemble the two-partition SD image using the staging helpers below.

The image and DMA module have built successfully against PetaLinux 2024.2's
Linux 6.6.40 kernel. The compiled USB host, framebuffer, SD/ext4 and DMA settings
were checked, and the FIT image embeds the exact exported device tree. Physical
SD boot, USB enumeration and HDMI diagnostics now pass on the board. Textured
GPU rendering subsequently passed board smoke tests and reached gameplay; see
the [December 9–10 board tests](BOARD_TEST_20261209.md).
See [AMD's rootfs recipe instructions](https://docs.amd.com/r/2024.2-English/ug1144-petalinux-tools-reference-guide/Adding-an-Existing-Recipe-into-the-Root-File-System).

## Matching application SDK

Development cross-builds use the Ubuntu ARM hard-float sysroot. SD deployment
uses the matching image SDK. AMD documents `petalinux-build --sdk`
and installation with `petalinux-package sysroot`; see
[building the SDK](https://docs.amd.com/r/2024.2-English/ug1144-petalinux-tools-reference-guide/Building-SDK)
and [installing it](https://docs.amd.com/r/2024.2-English/ug1144-petalinux-tools-reference-guide/Installing-SDK).

Source its `environment-setup-*` file, select host Clang 14, then use a **new**
build directory:

```sh
python3 scripts/prepare_port.py
python3 scripts/prepare_rasterix.py
cmake -S software -B build/sdk-arm \
  -DCMAKE_TOOLCHAIN_FILE=cmake/petalinux-clang.cmake \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DMKDS_REGION=usa -DZYBO_HEADLESS=OFF -DZYBO_GAME_TESTS=OFF \
  -DZYBO_ENABLE_RASTERIX=ON -DZYBO_RASTERIX_MODEL=OFF
cmake --build build/sdk-arm -j4
bash scripts/export_arm.sh build/sdk-arm artifacts/software
```

The toolchain was validated with the XSA-derived 2024.2 SDK, its GCC 13.3 runtime,
and host Clang 14. It queries SDK GCC for the target runtime directory and uses
the SDK's C++ headers explicitly. The SDK-built input, pixel and save tests passed
under Cortex-A9 QEMU, and all three deployed binaries resolved their libraries
against the final root filesystem. Use a fresh build directory when changing SDKs.
Verify the target triple against SDK GCC `-dumpmachine`; override
`ZYBO_SDK_TRIPLE` if necessary. The game continues to use Clang.
Vitis can import/debug the resulting Linux ELF against this SDK/sysroot.

The checked SDK ELF requests `/lib/ld-linux-armhf.so.3` and needs
`libc.so.6`, `libm.so.6`, `libstdc++.so.6` and `libgcc_s.so.1`. Verify the SDK-built
ELF's requirements with its `readelf -l` and `readelf -d`, and confirm those
libraries are installed in the image. Use the image's matching runtime packages;
the bundle intentionally does not copy Ubuntu shared libraries onto the board.
The port's existing mixed-width `wchar_t` linker warnings remain; the SDK ELF
audit found no libc wide-character imports. This does not replace board gameplay
validation.

## Install and launch

After a clean source commit and fresh DMA export:

```sh
python3 scripts/package_phase2.py
```

This produces `artifacts/phase2/zybo-board-software.zip`, checks ARM32 ELF headers,
binary hashes, build-input identity and production options, and records the Git
revision. It excludes test hooks, ROMs, saves and generated hardware. The archive
contains a filesystem layout; extract to a staging directory on the board,
review it, then copy `opt/` and `etc/` to their matching locations. Keep executables
mode 0755. Configure `/etc/default/zybo-mkds` with your private ROM, save path and
controller. `INPUT=auto` selects the first udev keyboard link and waits up to 30
seconds for enumeration; an explicit device path still overrides auto-selection.
Its launcher verifies the known USA ROM hash and uses strict RasterIX.

First run `modprobe zybo_rix_dma`, `zybo_diagnostics framebuffer /dev/fb0`, input
diagnostics, then `/opt/zybo-mkds/zybo_rix_smoke`. Only proceed on a real FPGA smoke
pass. Run `/opt/zybo-mkds/start-mkds` manually and inspect logs. After a successful
manual run, `systemctl daemon-reload` and `systemctl enable --now zybo-mkds` enables
startup. The service loads the DMA driver and requires an FPGA smoke-test pass
before each game launch. `systemctl stop zybo-mkds` requests a save flush. The service does not
automatically restart a failing renderer.

## SD image with automatic startup

After the image and matching SDK-built application pass validation, package
`BOOT.BIN` from the imported FSBL, FPGA bitstream and U-Boot. Keep it with
`image.ub` and `boot.scr` in the PetaLinux `images/linux` directory. Then run:

```sh
sudo bash scripts/stage_sd_rootfs.sh /path/to/project/images/linux/rootfs.tar.gz \
  artifacts/software/rasterix-dma/mkds-zybo /private/path/mario-us.nds \
  /path/to/new-rootfs-stage
sudo bash scripts/create_sd_image.sh /path/to/project/images/linux \
  /path/to/new-rootfs-stage /path/to/new-zybo.img
```

The staging helper requires current production binaries and the verified USA
dump. It enables the smoke-test/game service, persistent saves and bounded
persistent journal logs, while preserving serial login. The image helper creates
a new 4 GiB file with a 512 MiB FAT32 boot partition and an ext4 root partition;
it checks both filesystems and writes a SHA256 sidecar. It never opens a physical
card. The image contains private game data and must stay outside Git.

On Windows, `scripts/write_sd_image.ps1` validates the image hash and the exact
SD reader disk identity/size. Its default is validation only. Explicit `-Write`
requires an Administrator shell, locks and dismounts Windows volumes on that
card, replaces its partition table and filesystems, and verifies
the complete written region by SHA256 readback. Inspect its log and JSON result
before removing the card. Any space beyond the image is left unallocated.

For an explicitly unverified boot trial, add `-SkipReadback` together with `-Write`.
The input image checksum and target identity checks still run, and the writer flushes
the complete image, but it does not read the card back. Its JSON result reports
`written: true`, `verified: false`, and `readback_skipped: true`; this does not clear
any earlier verification failure. The current card's known failure is recorded in
[status](STATUS.md). Keep private dumps, saves and SD images out of GitHub.

Boot the Zybo in SD mode with HDMI connected and the keyboard in USB-A J11
(USB host: JP2 shorted, JP1 open; see the
[Zybo Z7 reference manual](https://digilent.com/reference/_media/reference/programmable-logic/zybo-z7/zybo-z7_rm.pdf)).
UART remains 115200 baud. Use arrow keys for
the D-pad, Z/X for A/B, A/S for L/R, C/V for X/Y, Enter for Start, Right Shift
for Select, I/J/K/L plus Space for the stylus, and Escape to exit.
If startup fails, inspect `journalctl -u zybo-mkds -b` over the serial console.
After fixing a missing keyboard or other cause, run `systemctl restart zybo-mkds`.
Shut down with `poweroff` before removing power to preserve saves and the ext4
filesystem. Physical boot, HDMI output and gameplay still require board testing.

## Audio and presentation

The frontend advances stereo audio even when muted and caps simulation at 59.826
Hz. `--audio DEVICE` sends 48 kHz S16_LE PCM to `aplay` without a shell. A full
pipe drops complete audio frames rather than blocking gameplay; logs count drops.
Playback failure stops the app through its save-flush path. Start with an ALSA USB
audio device shown by `aplay -L`; its hardware playback still needs testing.
The [ALSA aplay source](https://github.com/alsa-project/alsa-utils/blob/master/aplay/aplay.c)
defines the raw PCM options used. No onboard codec or HDMI audio RTL is claimed.

Video remains a single RGB565 scanout buffer and can tear. Frame pacing does not
make presentation atomic. Board measurements should determine whether the next
iteration needs a double-buffered display driver and vblank presentation.

## Record each board test

Save source revision, Vivado/Vitis/PetaLinux versions, XSA/bitstream checksums,
utilization/timing/CDC reports, kernel config, `dmesg`, app logs and measured FPS.
Check both screens, buttons, stylus mapping, item effects, complete races, save
reload after reboot, and audio. Build success alone does not pass these checks.
