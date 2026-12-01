# Phase 2 software and Linux handoff

The current workspace has no Vivado or PetaLinux installation. Scripts and
cross-built applications are supplied; there is no tested XSA, BOOT.BIN or
board image yet. Start with BRINGUP.md and retain UART/build reports.

## Hardware, Vitis and Linux

1. In Vivado 2024.2, source `hardware/create_project.tcl`, then
   `hardware/build.tcl`. Fix validation, fit and timing failures before proceeding.
2. Use the XSA in Vitis 2024.2 for a standalone UART/GPIO diagnostic. The game
   requires Linux/POSIX and cannot be dropped into a standalone Vitis BSP.
3. Create a Zynq PetaLinux 2024.2 project on a supported Linux host and import
   that same XSA. Use `petalinux-config --get-hw-description=<XSA-directory>`.
4. From this checkout run `python3 scripts/install_petalinux.py /path/to/project`.
   It adds the DMA recipe, kernel fragment and device-tree include. Existing
   project settings remain; differing project-owned files cause an explicit error.
5. Run `petalinux-config -c rootfs`. Select the added `zybo-rix-dma` package and
   `alsa-utils-aplay` if using sound. Include systemd if using the supplied service.
   Include the C++ runtime (`libstdc++`) and GCC runtime (`libgcc`), in addition
   to the image's glibc runtime; the RasterIX application is dynamically linked.
   Select an SD/ext4 persistent root filesystem or mount a persistent SD partition
   for saves. Keep a writable save directory; RAM-only rootfs loses saves at reboot.
6. Append `uio_pdrv_genirq.of_id=generic-uio` to the project's existing kernel
   boot arguments for the controller UIO node. Preserve its console/root arguments.
   Verify `axi_dma_0` and `axi_gpio_0` labels in the generated PL device tree.
7. Build with `petalinux-build`. Inspect the final kernel configuration against
   `linux/zybo-kernel.cfg`; configuration fragments can be overridden. Package the
   FSBL, same bitstream and U-Boot using PetaLinux's Zynq boot packaging workflow.
   Follow the image's SD boot instructions; no disk formatting script is provided.

The module recipe and generated device tree must be validated against the real
2024.2 kernel. Their offline tests establish file consistency, not a bootable image.
See [AMD's rootfs recipe instructions](https://docs.amd.com/r/2024.2-English/ug1144-petalinux-tools-reference-guide/Adding-an-Existing-Recipe-into-the-Root-File-System).

## Matching application SDK

The development exports use the Ubuntu ARM hard-float sysroot. Prefer rebuilding
against the image SDK before deployment. AMD documents `petalinux-build --sdk`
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

The SDK toolchain file awaits its first real SDK build. Verify its target triple
against the SDK GCC `-dumpmachine`; override `ZYBO_SDK_TRIPLE` if necessary. Do not
switch the game to GCC to bypass configuration problems: the game uses Clang.
Vitis can import/debug the resulting Linux ELF against this SDK/sysroot.

The checked development ELF requests `/lib/ld-linux-armhf.so.3` and needs
`libc.so.6`, `libm.so.6`, `libstdc++.so.6` and `libgcc_s.so.1`. Verify the SDK-built
ELF's requirements with its `readelf -l` and `readelf -d`, and confirm those
libraries are installed in the image. Use the image's matching runtime packages;
the bundle intentionally does not copy Ubuntu shared libraries onto the board.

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
controller. Its launcher verifies the known USA ROM hash and uses strict RasterIX.

First run `modprobe zybo_rix_dma`, `zybo_diagnostics framebuffer /dev/fb0`, input
diagnostics, then `/opt/zybo-mkds/zybo_rix_smoke`. Only proceed on a real FPGA smoke
pass. Run `/opt/zybo-mkds/start-mkds` manually and inspect logs. After a successful
manual run, `systemctl daemon-reload` and `systemctl enable --now zybo-mkds` enables
startup. `systemctl stop zybo-mkds` requests a save flush. The service does not
automatically restart a failing renderer.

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
