# Zybo board handoff, December 2, 2026

**Update:** the [December 4 investigation](BOARD_CLOCK_FIX.md) identified a
starved save worker and fixed startup with a virtual guest clock. The replacement
SD image passed readback, and the menu/input worked after reboot. The observations
below are the earlier baseline; the DMA restart fix remains pending.

**Next experiment:** capture the startup scene from the paused FPGA game using the UART scene probe below. The board showed the Nintendo logo and kept presenting frames, but never reached a visible menu or race during testing. Slow rendering and the startup display problem both need investigation.

## Tested setup

- Hardware export `e3e9e78` includes the nearest-texture fetch change from `133707f`. The locally prepared `BOOT.BIN` has SHA-256 `96b8d43a0481abaf7fb389f40f81a2a20c3b8c2b3d15bd0da52a0caa5b89f9f3`. This identifies the prepared file. Whole-card readback is still outstanding.
- The diagnostic SD configuration loads `system-fbfix.dtb` and masks `zybo-mkds.service` through `uEnv.txt`. Keep this setup for manual reproduction. See [boot configuration](TEXTURE_FETCH_REBUILD.md).
- Linux booted with a Dell USB keyboard and a 640×480 RGB565 framebuffer at 1280 bytes per row. The gradient diagnostic visibly worked on HDMI. The UART login user used `sudo` to access the DMA nodes.
- The copied smoke executable has SHA-256 `c26ff23cd8c7496c71f52d7f165b8d755d9ce900c151feab40d46f7434aece1e`. Its source matches the **older smoke-test line numbering**. Line 275 is the first render after context recreation, equivalent to line 282 in the hardware export's test source.

## DMA restart

| Board experiment | Observed result |
| --- | --- |
| Stock driver, first traced smoke run after power cycle | Earlier image checks passed. The first render after destroying and recreating the context failed at line 275. The receive WAIT returned `errno=110` after 3036 ms. |
| Subsequent smoke attempt after failure | The test could fail earlier, at line 54. Use a clean power cycle for independent comparisons. |
| Same smoke test with TX/RX file descriptions held open through recreation | Both channels were reused twice. The full test printed `PASS RasterIX: alpha, textures, shadows, IDs, toon/highlight, Z/W fog, depth, mirrors, fallback, lifecycle`. |

The candidate change in `linux/recipes-modules/zybo-rix-dma/files/zybo_rix_dma.c` calls `dmaengine_terminate_sync` on release only when a transfer is pending. The stock release path called it even after a successful WAIT. The two packaging tests passed. The card still uses the stock module. Build the candidate against the exact board kernel, then test the **unmodified** smoke executable twice consecutively on one boot, without a preload. A clean pass on both runs would exercise context recreation and reopening after process exit. Also retest a close with a transfer pending.

## Game observations

| Run | Rate and timings on zero-polygon samples | HDMI |
| --- | --- | --- |
| FPGA game launched first on a fresh boot | About 14.5 FPS, 63.4 ms render, 2.87 ms present, including frames 3093–3408 | Nintendo logo, then persistent black. Enter and Z produced no visible change. A paused framebuffer sample contained 16 nonblack pixels out of 307,200. A diagnostic gradient was visible immediately afterward. |
| Software reference, same executable, 900-frame limit, temporary save copied if present | About 59.8 FPS, 0.87 ms render, 2.88 ms present; zero polygons in the displayed samples | Predominantly white with a moving black rectangle. No visible menu reported. The run ended at the requested limit. |

`render_ms` includes 3D rendering, any framebuffer readback, and CPU 2D composition. `present_ms` times the final RGB565 display write. The runs used different sampling windows. These numbers locate the large timing difference before presentation. Neither trace identifies the scene or establishes the cause of the incorrect picture. `card: backup type 1202` is emitted by the port's backup identification routine on success.

## Pick up on the board

The existing bitstream and SD image are sufficient for the scene probe. Run the
game as the first graphics app after boot. An earlier failed stock smoke run
made a later run fail at a different assertion, which complicates comparisons.

1. On a fresh boot, use the serial terminal at 115200 and run:

   ```sh
   sudo modprobe zybo_rix_dma
   sudo /opt/zybo-mkds/start-mkds
   ```

2. When the display goes black and the frame count keeps advancing, press **Ctrl+Z in the serial terminal**. Leave the game stopped at the shell prompt. If desired, sample the framebuffer before displaying a test pattern:

   ```sh
   sudo dd if=/dev/fb0 of=/tmp/mkds-frame.raw bs=1280 count=480
   sudo od -d -v /tmp/mkds-frame.raw | awk '{for(i=2;i<=NF;i++){n++; if($i+0) lit++}} END{print "pixels:",n+0,"nonblack:",lit+0}'
   ```

3. From the checkout root in **Windows PowerShell**, copy the prepared scene probe:

   ```powershell
   Get-Content -Raw .\tools\board-bringup\uart-scene.txt | Set-Clipboard
   ```

   Paste it at the board shell and capture the output beginning with `scene_probe: OK`. It reads the paused game's scene numbers, logo state, save status, and both emulated display engines' registers. Scene and save details depend on symbols in the game executable. The probe has been cross-compiled and its payload verified. Execution on the board is pending. Use `fg` to resume, then Esc on the board keyboard to exit cleanly.

4. To repeat the software comparison, leave the FPGA game paused and run:

   ```sh
   sudo sh -c '
   set -e
   . /etc/default/zybo-mkds
   dir=$(mktemp -d /tmp/mkds-ref.XXXXXX)
   if [ -f "$SAVE" ]; then cp "$SAVE" "$dir/test.sav"; fi
   set -- /dev/input/by-id/*-event-kbd
   unset MKDS_RASTERIX MKDS_RIX_STRICT
   exec /opt/zybo-mkds/mkds-zybo --rom "$ROM" --fb "$FRAMEBUFFER" --input "$1" --save "$dir/test.sav" --frames 900
   '
   ```

## How to use the scene result

- Save the UART lines beginning with `Scenes`, `Logo`, `Save` and `Engine`
  alongside the last `frames=` line. If the logo is still active, resume with
  `fg`, allow the frame counter to advance, then pause and probe again.
  Two samples show whether the logo state advances or stays in a save wait.
  The game's wait conditions are in `decomp/src/Main/Menu/logo_backup_read_and_reset.c`
  in the mkds-android dependency.
- If the logo scene has exited, use the reported current scene and both engines'
  display and brightness registers to investigate the blank menu. The initial
  framebuffer sample was taken while the process was paused at an arbitrary
  point. It establishes the contents of that sample only.
- For the frame-rate issue, time the 3D pass, its color readback, and
  `gpu2d_render` individually. In `software/src/rasterix.cpp` even a supported
  zero-polygon frame takes the render pass and color readback path. The existing
  `render_ms` counter combines all three costs. Check clear color, alpha, and
  fog output before trying to skip that work on empty frames.

## Reproduce the UART diagnostics

[tools/board-bringup](../tools/board-bringup) contains the C sources and the three self-contained UART pastes. The board transfer uses shell `printf`, tar/gzip and an embedded SHA-256 check. The tested image lacks `base64`, `strace` and `gdb`.

- `uart-trace.txt` runs the stock smoke executable with a diagnostic preload that reports failed DMA requests and elapsed time.
- `uart-reopen.txt` runs the same smoke executable with inherited DMA file descriptions. This is the diagnostic that passed on hardware.
- `uart-scene.txt` inspects an already-paused game.

To repeat either smoke experiment, start on a fresh boot, enter a root shell with `sudo -i`, then transfer the selected paste as in step 3. To rebuild the helpers with the 2024.2 ARM hard-float Linux compiler, run from the repository root:

```sh
d=tools/board-bringup
inc=linux/recipes-modules/zybo-rix-dma/files
mkdir -p build/board-bringup
arm-linux-gnueabihf-gcc -Os -fPIC -shared -s -I"$inc" "$d/dma_trace.c" -o build/board-bringup/dma_trace.so
arm-linux-gnueabihf-gcc -Os -fPIC -shared -s -I"$inc" "$d/hold_channels.c" "$d/dma_trace.c" -o build/board-bringup/hold_channels.so
arm-linux-gnueabihf-gcc -std=c11 -Os -Wall -Wextra -Werror -s "$d/scene_probe.c" -o build/board-bringup/scene_probe
```
