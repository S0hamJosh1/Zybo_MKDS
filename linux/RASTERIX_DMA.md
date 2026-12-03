# RasterIX DMA board handoff

Use the project driver under `recipes-modules/zybo-rix-dma`, not the upstream
example dma-proxy module. The generated device tree now matches this driver.
No raw `/dev/mem` mapping is required by the renderer.

The driver exposes `/dev/zybo_rix_tx` and `/dev/zybo_rix_rx` with mode 0600.
Each channel has three 1 MiB coherent DMA buffers, an exclusive open, and one
outstanding transfer. Its fixed-width ioctl ABI verifies version, count, and
size before mapping. Bounds, alignment, mmap length, and unknown ioctl numbers
are checked. Waits have a three-second timeout. A timed-out or interrupted wait
terminates and synchronizes the pending transfer. Closing a channel does the
same when a transfer is outstanding. Closing an idle channel leaves it ready
for the next renderer. Errors stop the renderer.
This board driver is intended for a static boot device tree; dynamic overlay
removal/hot-unplug while mappings exist is not supported. Sysfs bind/unbind is
disabled. Do not unload the module or reprogram the FPGA while the app runs.

## Build into the board image

1. Run `python scripts/prepare_rasterix.py`, recreate/validate the Vivado design
   and export its XSA first. Rebuild from the same revision as the application:
   DS RGBA8888 and 32-bit stencil/fog metadata are incompatible with older
   RGB565 or eight-bit-stencil bitstreams. The ioctl transport version does not
   detect this; use hardware and software from the same revision.
2. In the matching PetaLinux project, copy `recipes-modules/zybo-rix-dma` into
   `project-spec/meta-user/recipes-modules/`. Merge `system-user.dtsi` into the
   project's device tree. Confirm the generated DMA label is `axi_dma_0`.
3. Enable DMA engine, Xilinx DMA, CMA/DMA CMA, and modules in the kernel config.
   Reserve enough contiguous memory for both 3 MiB allocations (e.g. 32 MiB CMA),
   in addition to the separate reserved graphics region. Do not mark Zynq HP
   DMA as hardware coherent; the driver uses the coherent allocation API.
4. Build the `zybo-rix-dma` recipe and include the resulting kernel module package
   in the root filesystem. These recipe/image steps still need execution against
   the actual PetaLinux 2024.2 project and kernel, which are unavailable here.
5. On the booted board, `modprobe zybo_rix_dma`, inspect `dmesg`, and confirm both
   device nodes exist. Check the app and module come from the same source revision.

The module has been compile-checked against Ubuntu Linux 5.15 headers on x86-64.
That `.ko` is a compile-only artifact and MUST NOT be copied to the Zybo. Build
the ARM module against the exact board kernel through PetaLinux. DMA runtime,
timeouts, coherency, interrupts, and the Linux 6.6 branch still need board tests.

## Before loading game assets

Build the game and standalone synthetic renderer test with:

```sh
bash scripts/resume_linux_build.sh -DZYBO_HEADLESS=OFF -DZYBO_GAME_TESTS=OFF -DMKDS_REGION=usa \
  -DZYBO_ENABLE_RASTERIX=ON -DZYBO_RASTERIX_MODEL=OFF
```

The binary `zybo_rix_smoke` submits synthetic triangles and a generated texture,
reads back RGBA, and checks all 32 texture-alpha values, fractional blending,
shadow masks, polygon IDs, depth, texture holes, large mirrored textures,
interpolated toon bands, textured highlights, Z/W fog, retained fog depth and
translucent fog flags. Run it on the board as root before the game.
The first line MUST say `RasterIX FPGA via DMA proxy`; a model test passing does
not prove any FPGA activity. Expected final line starts `PASS RasterIX`.
Staged board exports are in `artifacts/software/rasterix-dma/mkds-zybo/` with
`build-options.txt` and `SHA256SUMS`. Model exports have their own directory.

Then run the live framebuffer frontend:

```sh
MKDS_RASTERIX=1 MKDS_RIX_STRICT=driving ./mkds-zybo --rom /mnt/sd/your-US-dump.nds \
  --fb /dev/fb0 --input /dev/input/eventN --save /mnt/sd/mkds.sav
```

Keep UART logs and `dmesg` with the bitstream, XSA, source revision, and kernel
version. This command stops on an unsupported driving frame instead of silently
falling back; unsupported menu frames can still fall back. Passing the smoke test
does not establish full-race acceleration or timing.
