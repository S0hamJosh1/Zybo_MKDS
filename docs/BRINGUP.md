# Phase 2 entry checklist

This is the first hardware/toolchain validation sequence. Offline tests do not
establish FPGA resource fit, DDR correctness or playable board performance.
See DEPLOYMENT.md for the Linux installer, SDK build, software bundle and startup.

1. Use Vivado 2024.2 with Zynq-7000 device support. Fetch dependencies, run
   `python scripts/prepare_rasterix.py` for the matching RGBA/stencil RTL, and run
   `hardware/create_project.tcl` from the Tcl Console. Save any failure output.
2. Inspect the generated block design and validate it. Check the selected part
   is XC7Z010, and the board is Zybo Z7-10 rather than Arty/Z7-20.
3. Run `hardware/build.tcl`. Review utilization, timing, DRC and CDC reports.
   Do not use a timing-failed or unconstrained design as a working checkpoint.
4. Import the exported XSA into matching Vitis 2024.2. Create a standalone
   Cortex-A9 Hello World application and confirm UART at 115200 baud. A small
   GPIO application can read AXI GPIO at 0x41200000.
5. Build the Linux image from the same XSA with PetaLinux 2024.2 on its supported
   Linux host. Run `scripts/install_petalinux.py` on that project and follow
   DEPLOYMENT.md for rootfs packages, controller UIO and the matching SDK. The
   complete image build remains unverified until executed with the actual XSA.
6. Program/boot using serial logging. Run `zybo_diagnostics framebuffer /dev/fb0`
   before trying the game. Expected: a red/green top-screen gradient and a
   blue-tinted bottom-screen gradient, centered inside black borders.
7. Test controls using `zybo_diagnostics input /dev/input/eventN`. Add the GPIO
   UIO path only after checking its identity. Record the DS bitmask for each key.
8. Validate the ROM region with `python scripts/check_rom.py /path/to/US.nds --region usa`. The prepared
   build defaults to the supplied USA dump; use the same region for both commands.
9. Run the DMA build of `zybo_rix_smoke` before loading the game. It checks
   fractional alpha, shadows, polygon IDs, depth, large mirrored textures,
   interpolated toon bands, textured highlights, and final framebuffer fog.
   Follow `linux/RASTERIX_DMA.md`, then run the game with `MKDS_RASTERIX=1` and
   `MKDS_RIX_STRICT=driving`. Capture logs and timings; an offline model pass
   does not establish FPGA correctness or playable speed.

Keep the full error log, the source revision, tool version, and hardware reports
with each test. Never describe successful compilation as a successful board run.
