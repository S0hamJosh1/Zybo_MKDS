# Vivado performance handoff — December 9, 2026

The next hardware step is performance instrumentation and optimization of the
existing graphics path. A new bitstream is **not** needed for the black-bar fix
or the software improvements already tested. However, the current FPGA/DMA
path takes longer than a 60 FPS frame on the saved driving workload even with
CPU geometry processing and command copying removed. Further CPU optimization
alone cannot make that unchanged command stream reach 60 FPS.

This is a measured handoff point, not a claim that a clock increase will deliver
60 FPS. Software changes that reduce GPU work could also help, and CPU geometry,
2D composition, audio, and presentation still need to fit the complete budget.

## Baseline to preserve

- Board: Zybo Z7-10, XC7Z010-1, Vivado/PetaLinux 2024.2, 100 MHz logic.
- Source hardware checkpoint: `9820f47` (texture-cache valid-bit reset).
- Bitstream SHA-256: `033003c8ecfaa3bc4a9a5c43a85d5b44c63657397c19441881cd9c327d6e045b`.
- XSA SHA-256: `7de1e55847300232fe7560e846a1ce47c5a6b88484f195e6dbad6330ec5453b0`.
- BOOT.BIN SHA-256: `defe82afec9e78f3786835623d85831bd3684d8438511f008fb17a56aaa8a76b`.
- Routed setup/hold slack: +0.423/+0.006 ns. Utilization: 13,973/17,600 LUTs,
  16,854/35,200 registers, 18/60 BRAM tiles, 12/80 DSPs.
- GPU uses a 64-bit AXI path to HP0; HDMI uses 32-bit HP1; DMA uses 64-bit HP2.
  Command/response streams are 32 bits. Texture cache is 8 KiB, page size 2 KiB.
  Preserve the existing framebuffer/DMA address map and interfaces unless an
  accompanying driver/software change is explicitly included.

## Measurements

The private `profile-frame.bin` on the SD card is frame 1453, 3,432 polygons.
Benchmarks run alone, with no game process. Every successful renderer benchmark
matches both the immediate path and the original FPGA capture exactly.

| Path | Repeats | CPU ms/frame | Wall ms/frame |
| --- | ---: | ---: | ---: |
| Original submission, default 1 MiB command buffers, Dec. 4 FPGA | 40 | 19.038 | 39.221 |
| Original submission, default buffers, current FPGA | 40 | 19.022 | 37.649 |
| Current-source baseline, 128 KiB | 100 | 18.990 | 30.359 |
| Cached texture/viewport state, 32 KiB | 60 | 18.057 | 29.060 |
| Cached state + SIMD color conversion, 64 KiB | 100 | 16.826 | 28.229 |
| Cached state + SIMD color conversion, 32 KiB | 100 | 17.158 | 28.194 |
| Raw commands, copied each replay, large buffer | 100 | 0.635 | 18.783 |
| Raw commands resident in DMA buffers, run 1 | 200 | 0.102 | 18.251 |
| Raw commands resident in DMA buffers, run 2 | 200 | 0.103 | 18.252 |

The resident test sends 372,592 command bytes using two TX operations and reads
196,608 raw color bytes with one RX operation. It performs **no CPU geometry,
texture decoding, command construction/copying, color conversion, or 2D work**
inside its timing window. It still includes kernel DMA submission/completion,
the graphics pipeline, framebuffer operations, and readback. Pixel comparison
is outside the timed window and passed every repetition.

The measured 18.25 ms path is about 54.8 replays/second, already over the
16.7 ms frame budget. It does not establish which internal stage dominates.
The capture is warm and static: changing textures and race effects can cost
more. CPU command generation still costs substantial time in the complete
renderer; faster hardware alone does not establish 60 FPS gameplay.

## First new bitstream: locate stalls

The initial narrow ILA build is now scripted in `hardware/build_perf_ila.tcl`.
In the Vivado 2024.2 Tcl Console, close any current project and source that
file. It prepares the reviewed RTL, creates `build/vivado_perf_ila_v2`, observes
22 signal bits at the existing 100 MHz clock, validates the block design,
then runs synthesis, routing, timing checks and artifact export. Outputs are
kept separately under `artifacts/hardware_perf_ila`: `.bit`, `.xsa`, `.ltx`,
`probes.txt`, and the usual timing/utilization/DRC/CDC reports. It does not
program the board. An existing diagnostic project directory causes an error
instead of being overwritten. The corrected v2 block design passed validation
and output generation in Vivado 2024.2. Its generated Verilog preserves all 53
existing GPU port connections exactly compared with the known-good design in
`C:/FPGA/Zybo_MKDS`; all five native probes are connected. Corrected synthesis,
routing and exports subsequently completed; see the build results below.

Four scalar probes cover existing rasterizer stall/triangle/busy/idle outputs.
An 18-bit `perfHandshake` output observes command/response and memory handshakes
inside the GPU module without overriding its AXI interfaces. The ILA is explicitly
configured in Native mode. The probe map lists each bit's meaning.
Together the probes cover existing rasterizer stall/triangle/busy/idle outputs, command
and response valid/ready/last signals, and GPU AXI memory-channel handshakes.
They use one input pipeline stage and 2,048 samples (20.48 microseconds at
100 MHz), so captures show short stall windows, not whole-frame counters.
Texture-cache miss counts and phase totals below still need further RTL
instrumentation if the initial captures do not resolve the bottleneck.
Hardware Manager access through JTAG is required to read the ILA; UART alone
cannot retrieve it. Keep the matching `.ltx` file with each `.bit`.
See AMD's [ILA/debug-core configuration guidance](https://docs.amd.com/r/en-US/ug908-vivado-programming-debugging/Modifying-Properties-on-the-Debug-Cores).

The first diagnostic build failed in `opt_design` with Chipscope 16-213:
unconnected `system_i/perf_ila/probe4`. It did not reach placement, routing or
timing closure. The original script individually connected bundled AXI pins,
overriding their functional interface wiring; the ILA also retained AXI mode
and expanded/retyped probes. The corrected v2 project uses the separate
observation bus above. AMD documents the interface override behavior in
[Using the ILA IP to Debug a Block Design](https://docs.amd.com/r/2021.1-English/ug994-vivado-ip-subsystems/Using-the-ILA-IP-to-Debug-a-Block-Design).
The earlier `SRE module mismatch` preparation failure was separately fixed by
running Python with `-E`, ignoring Vivado's bundled Python environment variables;
that preparation command passed inside a Vivado 2024.2 batch session.

For an already prepared v2 project, open its `mario_zybo.xpr` and source
`hardware/run_perf_ila.tcl` to launch synthesis/implementation and export.

### Completed diagnostic build

On December 9, the v2 run completed bitstream generation and exported its XSA
and matching five-probe LTX. The XSA's embedded bitstream is byte-identical to
the exported `.bit`. Files remain under `artifacts/hardware_perf_ila/`:

- `.bit` SHA-256: `0778447b44c3d1fa21a5c0be00ae7ce0d5f32946c97c17001c75a963778ca8e9`.
- `.xsa` SHA-256: `32da8b72180ffaa438c3cf397a9cf94804210ee825e9db61b2a1ce54960304bd`.
- `.ltx` SHA-256: `79a018cbbc055029f0e10e378ccc05a4de31ad05f5a953424204ba1c77cb65e7`.
- Routed setup/hold slack: **+0.109/+0.021 ns**, zero failing endpoints;
  pulse-width slack +3.000 ns. Routed bus-skew checks pass.
- Utilization: 15,217/17,600 LUTs, 18,917/35,200 registers, 19.5/60 BRAM tiles,
  12/80 DSPs. ILA input frequency in the LTX is 100 MHz.
- Bitstream DRC reports zero errors. CDC report lists zero unsafe/unknown
  endpoints. Warnings remain, including TIMING-4 and TIMING-27 about the clock
  wizard's internal primary-clock definition; positive timing slack does not
  resolve these methodology warnings.

The reports, probe map and SHA-256 manifest are retained together. This records
successful artifact generation, not board validation. The new diagnostic
bitstream has not yet been loaded onto the Zybo or tested with GPU replay.

### SD card ready for first diagnostic boot

The inserted 63,864,569,856-byte Zybo SD card was backed up in full across its
two allocated partitions (4 GiB). The new BOOT.BIN was packaged with the
existing FSBL, U-Boot and boot device tree. Repackaging those same components
with the old bitstream reproduced the old BOOT.BIN byte-for-byte; all six PS7
initialization files in the old/new XSA also match.

The staged image recovered the ext4 journal and cleared a FAT dirty flag;
both filesystems then passed their checks. Only BOOT.BIN was replaced. Linux
boot files, `mkds-dec9-fast`, the candidate DMA module and the three saved-game
files were verified and preserved. The entire 4 GiB write was read back and
matched SHA-256 `555e919675882c93d4540e8478f6fe8d41d924d2eb5557f75bdd9811b83e1db0`.
Mounted boot-file checks also passed, and Windows confirmed safe ejection.

New BOOT.BIN SHA-256:
`d40504f83ed5214cbeb1c210b0b1a204af75cd69de587bddd5d7f5fd3cd3b5b8`.
Local rollback image, verification logs and first-boot notes are retained in
`build/sd-ready-20261209/`. Automatic Mario startup remains masked for manual
diagnostic testing; the temporary DMA candidate must be loaded again after
boot. First board boot and rendering tests of this bitstream are still pending.

### First diagnostic boot and live captures

The new SD card subsequently booted Linux 6.6.40 successfully. Its mounted
BOOT.BIN matches the diagnostic hash above. JTAG reports exactly one ILA with
UUID `1DA77406E77554A5A047E4C134BCB15E`, matching the exported LTX, with four
1-bit probes and one 18-bit probe. The tested DMA candidate was reloaded.

- Two consecutive full board smoke tests passed, including context recreation.
- The 100-repeat frame-1453 benchmark at 64 KiB passed immediate/batched and
  original-capture pixel equality: batch **28.340 ms wall / 16.949 ms CPU**;
  immediate 32.269 ms wall / 22.056 ms CPU.
- A fresh raw command capture was generated on this boot. Two 200-repeat
  resident replays passed exact pixels at **18.252 / 18.253 ms**, using
  0.105 / 0.106 ms CPU. Four further 1,000-repeat runs all passed exact pixels
  at 18.252, 18.254, 18.252 and 18.255 ms; live ILA capture occurred during
  this repeat loop. There is no material measured speedup from instrumentation.
- Eight 2,048-cycle ILA captures were downloaded: four immediate snapshots,
  two triggered on rasterizer stall, and two on response-stream valid.
  The first capture attempt stopped on a Tcl option error before acquiring
  samples; the successful retry uses `reset_hw_ila -reset_compare_values true`.
- After the replay loop finished, `mkds-dec9-fast` launched at 64 KiB with
  profiling. The user entered Grand Prix and confirmed correct graphics and
  controls, with the black bar still gone. The game remains running.

Each capture spans only 20.48 microseconds. The four immediate drawing windows
show rasterizer backpressure for 2.3–45.3% of cycles, with incoming command
data waiting for acceptance rather than missing when ready. Their AXI read
responses are also held by GPU-side backpressure for 183–779 cycles per window.
No AXI read/write address backpressure was observed in these windows. This
prioritizes investigation of consumer throughput, buffering and framebuffer/
texture traffic; it does not establish whole-frame percentages or prove which
internal consumer dominates. The probes are on the GPU side of the AXI protocol
converter, so they do not by themselves measure DDR utilization.

Both response-triggered windows transferred 768 32-bit response words in
2,048 cycles with zero response-stream backpressure (150 MB/s during those
windows), while accepting 381 64-bit memory beats and 48 read addresses.
That is a short readback sample, not an end-to-end bandwidth or phase-duration
measurement. No claim that readback accounts for all 18.25 ms is supported.

Private raw CSVs, capture Tcl, parser and JSON summaries are retained in
`build/board-20261209/ila/`; UART evidence is in `build/board-20261209/uart.log`.
The on-board game log is `debug-20261209/game-diag.log`. Full race completion
and 60 FPS remain unverified on this build.

Add small readable counters or a narrowly scoped ILA before changing the
architecture. Measure, per captured frame:

1. Command input valid/ready stalls and graphics pipeline active/idle cycles.
2. Rasterizer fragment emission and downstream backpressure; accepted/rejected
   depth/stencil samples, texture-cache hits/misses, and texture-fetch stalls.
3. HP0 AXI AR/R and AW/W/B backpressure, completed read/write bytes and bursts,
   and outstanding-request occupancy. Separate texture and framebuffer traffic
   where the existing arbitration permits it.
4. Clear/fill, geometry, final fog pass, and color readback completion cycles.
   The raw replay timing includes all of these; identify their contribution.

Use the counters to choose the next change: buffering/burst efficiency,
framebuffer/depth/stencil traffic, texture misses, or pipeline throughput.
Retain exact-pixel comparisons. The existing near-zero hold margin requires
fresh routed timing/CDC/DRC checks for every candidate. Do not infer a safe
clock target from nominal frequency or remaining DSP/BRAM capacity.

## Reproduce the hardware-only test

The temporary DMA candidate must be loaded and no graphics process may be
running. The stock module has a known idle-close/reopen failure; see
[board tests](BOARD_TEST_20261209.md). Diagnostic source is in
`tools/board-bringup/capture_commands.cpp` and `replay_commands.cpp`.
The capture helper deliberately exports the renderer's 32-bit `open`/`mmap`
ABI rather than the SDK's default `open64`/`mmap64` aliases.

On the board, from a root shell:

```sh
cd /opt/zybo-mkds
(
  set -e
  test -z "$(pidof mkds-zybo mkds-dec9-present mkds-dec9-fast || true)"
  rm -f /tmp/rix-commands.bin
  MKDS_DMA_CAPTURE=/tmp/rix-commands.bin \
    LD_PRELOAD=/opt/zybo-mkds/debug-20261209/replay/capture_commands.so \
    MKDS_COMMAND_KB=1024 \
    ./debug-20261209/simd/zybo_rix_bench profile-frame.bin 2
  ./debug-20261209/replay/replay_commands /tmp/rix-commands.bin 200 --resident
  ./debug-20261209/replay/replay_commands /tmp/rix-commands.bin 200 --resident
)
```

The capture run's timings include instrumentation and file I/O; do not compare
them with normal benchmark times. Regenerate the capture after every reboot,
bitstream change, or intervening graphics program. The replay depends on the
texture data and graphics state initialized by that capture run. Never replay
a stale saved stream against unrelated GPU state. Captures contain private
game data and stay outside Git.

## Candidate acceptance

- Export matching `.bit`/`.xsa` and all routed reports; record their hashes.
- Package BOOT.BIN and verify its on-card checksum after installation.
- Run the full smoke test twice consecutively with the fixed DMA module.
- Rerun the same 100-repeat renderer and 200-repeat resident-command tests.
  Require exact pixels against the prior capture, not only successful exit.
- Repeat gameplay, including texture changes, shadows, toon/highlight, fog,
  save/reload and full race completion. Keep the user-confirmed black-bar fix.
- Record total game FPS and CPU/3D/2D/presentation costs separately. No 60 FPS
  claim is supported until the complete on-board game reaches it.

## Luigi's Mansion W-fog bottleneck and next bitstream

The user confirmed a visually correct Luigi's Mansion time trial on
`mkds-dec9-stencil`. The first driving frame was saved on the board as
`debug-20261209/luigi-mansion-time-trial.bin` (frame 2114). Do not commit this
private game capture. Live driving samples were approximately 11 FPS.

The scene contains 586 visible polygons, 579 fog-enabled polygons, 16 shadow
polygons, and only four polygons with multiple texture-alpha passes. Object
submissions total 603 fans / 822 triangles before clipping, excluding the final
fullscreen fog pass. W mode is enabled. The earlier unnamed reference submits
1,436 fans / 2,070 triangles and has no fog-enabled polygons; it must not be
relabeled Mario Circuit 1 without a user-identified capture.

On the current diagnostic bitstream, the captured Mansion frame passes exact
original and immediate/batched pixel comparisons. Stencil off/on batch wall
measurements are 80.535/80.358 ms (40 repeats each). Resident GPU/DMA replay is
75.165 ms (100 repeats), with 0.103 ms CPU and 145,896 command bytes.

Controlled 30-repeat diagnostics isolate the cost:

| Scene variant | Batch wall ms | CPU ms | Original pixels |
|---|---:|---:|---|
| Correct W fog | 80.344 | 8.517 | PASS |
| Fog disabled | 14.068 | 8.497 | DIFFERENT, expected |
| Z mode substituted | 14.921 | 8.494 | DIFFERENT, expected |

The altered scenes are benchmark-only diagnostics, never game optimizations.
Mario was restored with all effects and no diagnostic environment switches.
The data identifies W-fog depth calculation as the dominant cost in this frame.

`hardware/rtl/ZyboDsFog.v` replaces the 40-step reciprocal with exact division
in nine arithmetic cycles. A normalized 24-bit divisor is at least 2^23, so
its first 23 quotient bits are known zero. The implementation seeds that
remainder directly and computes the remaining 17 bits two at a time, retaining
the extra bit needed to saturate 65536 to 65535. No approximation or fog effect
is removed. All RTL regression groups pass, including 10,240 random/boundary
W samples checked against independent 64-bit division, existing exponent
extremes, Z fog, alpha-only fog, backpressure, stencil and final fog integration.
The test bounds reciprocal latency and compares retained depth as well as color.

**Vivado handoff required:** this RTL is not on the board yet. The separate
project is `build/vivado_wfog_v1/mario_zybo.xpr`; exports belong under
`artifacts/hardware_wfog_v1/`. `hardware/prepare_wfog.tcl` prepares only;
`hardware/run_wfog.tcl` runs synthesis, routing, timing checks and exports while
keeping the GUI open. Positive timing and board pixel equality remain required.
Keep the known working diagnostic bitstream and SD backup available. Do not
claim a whole-frame speedup or 60 FPS from the divider's cycle reduction.

After implementation: verify setup/hold, DRC, utilization and connectivity;
package the new bitstream with matching PS initialization; boot the board;
repeat both smoke runs, the saved Mansion benchmark and fresh GPU replay;
then confirm full-effect Mansion and Mario Circuit 1 gameplay visually.

Preparation completed successfully on December 9. All 53 original GPU port
connections match the known-good design, with the same five native ILA probes.
Candidate ZyboDsFog.v SHA-256:
30a53b15fd4478cb013030d2dcb47fbde973e18dea458a7932af5fceee7490f9.
The project has not been synthesized or implemented yet.

## December 10: W-fog timing repair

The first nine-cycle candidate completed routing but failed 100 MHz setup
with WNS -0.310 ns, TNS -1.801 ns and 12 failing endpoints. Hold passed
(+0.019 ns). The reported failing setup paths are inside the W-fog divider,
from denominator registers to remainder registers. The worst path has
22 logic levels, including 17 CARRY4 elements, and 10.161 ns data delay.
The failed run used 15,258 LUTs, 18,912 registers, 19.5 BRAM and 12 DSPs.
No bitstream from this failing run was exported.

The revision calculates radix-4 subtraction candidates R-D, R-2D and R-3D
in parallel and selects the quotient digit and remainder using borrow bits.
It precomputes 3D when accepting the pixel. Eight radix-4 iterations plus
one final radix-2 iteration still produce all 17 quotient bits in nine
arithmetic cycles, preserving exact rounding and 65536-to-65535 saturation.
This removes the serial compare/subtract dependency without changing clocks,
effects, or the ready/valid contract. The RTL regressions pass, including
the 10,240 random/boundary W-depth samples, backpressure and final fog/stencil
integration. Candidate SHA-256:
`f20a4bfba67d0b6450323761f128d22dfafdb17bb0fbfa642393ecd0fb8c2006`.

A separate full run completed at `build/vivado_wfog_v2`, with verified
exports under `artifacts/hardware_wfog_v2`. Its driver script and log are
`build/board-20261210/build-wfog-v2.tcl` and `wfog-v2.log`. Physical-board
validation remains pending. The v1 timing report and RTL
are retained under `build/board-20261210/wfog-v1-failure`.

The final v2 reports give setup WNS +0.120 ns, hold WHS +0.006 ns, pulse width
slack +3.000 ns, zero failing endpoints and zero routing errors. The worst
setup path is now in the existing final fog lookup stage, not the serial
two-step divider. Routed utilization is 15,311/17,600 LUTs (86.99%),
18,943/35,200 registers, 19.5/60 BRAM and 12/80 DSPs. Bitstream DRC reports zero
errors; CDC lists zero unsafe/unknown crossings; all four bus-skew checks pass.
Existing clock methodology warnings (TIMING-4/27) remain as documented for
the previous working diagnostic design; this is not a warning-free build.

Bitstream SHA-256:
`2c6666d021204a9ef673e7af74f77a3e1e8949ebf962b9dcfa7d9f71e0e06fa0`.
XSA SHA-256:
`cc0333876796543d5b83b2f137e9eeeaf28d2187ec16982ea9e03122891992a7`.
The LTX hash matches the prior diagnostic design. The XSA archive is intact,
its embedded bitstream matches the standalone export, and all six PS7 init
files match the working diagnostic XSA. `sha256.json` records artifact and RTL
hashes. The convenience prepare/run W-fog scripts now target v2.

The board has not been programmed with v2. Next: package the SD boot image,
then repeat exact-pixel smoke and saved Mansion benchmarks before making any
gameplay-speed claim. The nine-cycle arithmetic improvement is verified in
simulation; whole-frame timing/FPS on this bitstream is not yet measured.

## December 10 SD card ready for W-fog v2

The inserted Disk 1 / D: ZYBOBOOT card matched the known 63,864,569,856-byte
reader identity and two-partition layout. Both partitions fit within 4 GiB.
The current card was backed up before any write; its image SHA-256 is
`d0acfb5dfb3ef8666799a109175af48769b775f15e1b1dbde6b07e5ef931e9d7`.
A staged copy recovered the ext4 journal and cleared the FAT dirty flag, then
passed final FAT/ext4 checks. Only BOOT.BIN was replaced; existing Linux files,
mkds-dec9-stencil, mkds-dec9-fast, the tested DMA module, benchmark tools, three
save files and the named Mansion capture were preserved and verified.

New BOOT.BIN SHA-256:
`18e416a15049b41a464b472e32f9c6ddead3d211b5e4ea1ba1a9ca2dab20436a`.
The full 4 GiB SD write and readback match image SHA-256
`e3c2a410f3ba8c352575d58a8e39fe912e49a2eceaffb19406724948f9678d8e`.
On-card boot-file hashes passed and safe eject was confirmed (disk and D:
absent). Evidence and first-boot commands: `build/sd-ready-20261210/HANDOFF.txt`,
`sd-write.log.result.json` and `ejection.json`. The backup, staged image and
extracted private Mansion capture are retained locally in that ignored folder.

Automatic Mario startup is still masked for controlled validation. On boot,
load the tested DMA candidate, run smoke twice, and require original pixel
equality for both retained frames before launching Mario. A blank game display
before the manual launch is expected. Physical-board performance remains pending.

## December 10 v2 physical-board validation

The v2 SD boot hash is confirmed from the board on COM4. The tested DMA module
was loaded, and two consecutive hardware smoke runs pass. Four alternating
100-repeat benchmark runs preserve the original capture and immediate/batched
pixels. Mansion frame 2114 batch averages 27.932 ms (8.520 ms CPU), versus
80.344 ms on the preceding bitstream; unnamed reference frame 1453 averages
27.770 ms (16.1015 ms CPU), consistent with its baseline.

Fresh resident replay verifies 1,000 Mansion frames at 22.726 ms and 400
reference frames at 18.203 ms, all exact pixels, approximately 0.106 ms CPU
and no per-frame copying. Mansion previously required 75.165 ms GPU-only.
These figures verify the hardware speedup while also showing that 60 FPS
is not yet reached: Mansion's GPU workload alone still exceeds 16.7 ms.

Mario is relaunched using the unchanged, tested stencil-cache executable.
The user confirms Luigi's Mansion time trial graphics, fog and controls look
correct and the black bar is gone. The DMA module is temporarily loaded and
startup remains masked for controlled testing. Evidence is under
`build/board-20261210/`; live board log is
`/opt/zybo-mkds/debug-20261210/game-wfog-v2.log`.
