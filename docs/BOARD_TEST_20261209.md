# December 9 board tests

The December 8 SD card boots on the Zybo Z7-10. Linux 6.6.40,
the Dell USB keyboard, `/dev/fb0`, and both DMA devices are present.
The on-card BOOT.BIN and game SHA-256 values match the December 8 preparation.
Automatic game startup remains masked. The user confirmed correct HDMI
graphics and keyboard control while driving in Grand Prix, including in the
final combined software candidate described below.

## FPGA and compositor benchmarks

The retained frame-1453 fixture contains 3,432 polygons. Each baseline test
used 40 repetitions, with the game stopped. The retained renderer benchmark
reported `exact_batch_pixels=PASS` and `original_capture_pixels=PASS`.

| Renderer | December 4 wall ms | December 9 wall ms | December 9 CPU ms |
| --- | ---: | ---: | ---: |
| Immediate | 44.137 | 42.553 | 23.916 |
| Batch | 39.221 | 37.649 | 19.022 |

The new texture-cache bitstream reduced batched wall time by 4.0% in this
sample. This is a fixed-frame comparison, not a full-game FPS measurement.

The retained compositor benchmark passed exact output/capture comparison:
upstream 50.756 ms, optimized serial 28.927 ms, optimized parallel 18.597 ms.

## DMA reopen diagnosis

On a separate boot, the installed unmodified smoke test failed at
`tests/test_rasterix.cpp:323`, the first render after context destruction and
recreation. Exit status was 134. Earlier rendering assertions passed.

The existing source fix in `rix_release` was built against the matching
PetaLinux kernel source, configuration, and Module.symvers with the SDK GCC.
It terminates DMA on close only when a transfer remains pending.
The candidate module has matching vermagic:
`6.6.40-xilinx-g2b7f6f70a62a SMP preempt mod_unload modversions ARMv7 p2v8`.

After a checksum-verified UART transfer and temporary module loading, the
unmodified smoke executable passed twice consecutively, including its full
alpha/texture/shadow/ID/toon/fog/depth/mirror/lifecycle checks. No preload or
inherited channel descriptors were used. Mario then started on the same boot.

Candidate module SHA-256:
`37c143c8ef03c25daac41ad496c5861d9ae08f6f39aba3bbaa5e4705aa725c37`.
It is saved on the board at `/opt/zybo-mkds/debug-20261209/zybo_rix_dma.ko`;
the installed boot module has not been replaced. Closing with a pending
transfer and recovering afterward still require separate hardware tests.

Private raw logs, build products, and transfer payloads are in local
`build/board-20261209/`. Board game profiling is saved under
`/opt/zybo-mkds/debug-20261209/`.

## Command-buffer experiment

The current-source renderer benchmark was built with assertions enabled and
transferred with SHA-256 verification. It is installed separately under
`debug-20261209/zybo_rix_bench`, with SHA-256
`75a1323f88cee457eb481c01ced847196b4ffeb447a1a92683bfd0d0fa953fd6`.
The temporary fixed DMA module allowed independent runs on the same boot.

| Command buffer KiB | Batched wall ms | Batched CPU ms |
| ---: | ---: | ---: |
| 1024 | 37.388 | 18.747 |
| 256 | 32.554 | 18.841 |
| 128 | 30.317 | 18.934 |
| 64 | 30.686 | 19.124 |
| 32 | 30.746 | 19.433 |
| 16 | 30.699 | 19.668 |
| 8 | 31.932 | 21.483 |

All rows used 40 repeats and passed immediate/batched and original-capture
pixel equality. A 100-repeat 128/1024/128 confirmation measured 30.359,
37.384, and 30.399 ms respectively, again with exact pixels. This is about
19% less 3D wall time at 128 KiB. CPU time is largely unchanged, consistent
with improved overlap of command construction and FPGA consumption.
Two consecutive full smoke tests also passed with `MKDS_COMMAND_KB=128`.

The 4 KiB run terminated without benchmark results; a separate reproduction
reported a segmentation fault and exit 139. A subsequent 128 KiB smoke test
passed. The source now rejects values below 8 KiB before opening DMA, with
an expanded transport regression. This mitigates the observed crash; its
underlying RasterIX cause remains unisolated. The guard is included in the
final combined candidate. No permanent command-buffer default has been changed.
The updated DMA mock-kernel ownership/staging regression passes. A matching
SDK ARM smoke build under Cortex-A9 QEMU rejects `MKDS_COMMAND_KB=4` with
`MKDS_COMMAND_KB must be 8..1024` and exit 1, before opening DMA.

## Gameplay baseline and profiling

The default-size production game exited cleanly after 4,055 rendered frames,
including 1,108 driving frames, with zero fallback. The user confirmed correct
HDMI graphics and keyboard navigation. The final 20 driving samples varied
from 16.94 to 28.76 FPS; these cover different scene geometry and effects,
not repeated identical frames. No complete race finish was recorded.

Representative late driving samples spent approximately 42–46 ms in 3D,
5.2 ms in the remaining 2D composition, 3.0 ms presenting, and 1.8–1.9 ms
on audio processing. Guest wait was negligible. Renderer samples included
8.5–11.2 ms uploading changed textures, 10.9–12.2 ms generating commands,
and 17.1–18.6 ms finishing/readback. These substage windows do not align
exactly with the frontend windows and must not be added across samples.

The same production executable was relaunched with `MKDS_COMMAND_KB=128`
and `MKDS_PROFILE=1`; its log is `debug-20261209/game-128.log` on the board.
This experiment is separate from the unchanged installed launcher defaults.

The user confirmed correct graphics/controls in the relaunched game and then
entered Grand Prix. Twenty consecutive active-driving windows at rendered
frames 6,840–7,334 measured 23.28–28.10 FPS. Typical 3D time was 24–31.5 ms,
the remaining 2D tail 5.4–8.1 ms, and presentation about 3 ms. These samples
are different scenes from the default run; only the captured-frame benchmark
establishes the isolated 19% gain. This 128 KiB run subsequently exited cleanly
after 14,525 rendered frames, including 6,430 driving, with zero fallback.
A full race finish and 60 FPS remain unverified.

The downloaded log snapshot contains 45 windows ending in active driving:
21.56–28.10 FPS, aggregating to 25.53 FPS across those windows. The default
log has 45 such windows at 16.94–33.07 FPS, aggregating to 24.13 FPS. Neither
set is a matched-scene gameplay comparison. A window can straddle a scene
transition, so its frame count is not an exact count of driving frames.
Both text logs and the extraction summary are saved locally under
`build/board-20261209/`.

Next optimization targets are CPU command construction (roughly 9–19 ms
in these windows), texture-upload churn in more expensive scenes, and FPGA
completion/readback. The 2D tail and framebuffer presentation also consume
part of the approximately 16.7 ms total budget for 60 FPS.

To reproduce the current temporary configuration after a fresh boot, from a
root shell with no graphics process running:

```sh
cd /opt/zybo-mkds
rmmod zybo_rix_dma
insmod debug-20261209/zybo_rix_dma.ko
MKDS_COMMAND_KB=64 ./debug-20261209/simd/zybo_rix_smoke
MKDS_COMMAND_KB=64 ./debug-20261209/simd/zybo_rix_smoke
APP=/opt/zybo-mkds/mkds-dec9-fast MKDS_COMMAND_KB=64 MKDS_PROFILE=1 ./start-mkds
```

Stop on any failed command. This uses the separately retained candidate;
ordinary reboots continue to load the original installed module.

## Presentation and renderer continuation

The user reported a flickering black band during animation. Presentation was
clearing the entire live framebuffer before redrawing the screens, exposing
black pixels to concurrent scanout. The software now clears only the borders
and directly replaces active pixels. NEON accelerates the unscaled RGB565
conversion. The user confirmed that the black bar disappeared, and confirmed
correct graphics and controls again while driving the combined build. This
fix requires no bitstream change; it does not establish synchronized page flips.

The renderer now avoids redundant viewport, texture-binding and texture-mode
updates within each pass, resetting its cache between passes. A separate NEON
conversion exactly preserves all 256 input alpha values during GPU readback.
The retained frame-1453 benchmark produced these exact-pixel results:

| Software/configuration | Batched CPU ms | Batched wall ms |
| --- | ---: | ---: |
| Current-source baseline, 1024 KiB | 18.747 | 37.388 |
| Uncached state, 128 KiB | 19.092 | 30.408 |
| Cached state, 128 KiB | 17.635 | 29.473 |
| Cached state + NEON, 128 KiB | 16.749 | 28.633 |
| Cached state + NEON, 64 KiB | 16.826 | 28.229 |
| Cached state + NEON, 32 KiB | 17.158 | 28.194 |
| Cached state + NEON, 16 KiB | 17.625 | 28.645 |

The combined 64 KiB result is about 25% less 3D wall time than the 1024 KiB
baseline, including the earlier buffer-size improvement. The 64 KiB setting
retains essentially the same wall time as 32 KiB with less CPU time. Staged DMA
did not help (31.276 ms at 128 KiB) and remains disabled.

All five model CTest checks passed. Expanded pixel tests cover random RGB
data, borders, scaled layouts, stride padding and output guards. ARM/QEMU ran
the actual NEON paths, including every alpha value and partial-vector lengths.
The combined board smoke test passed twice consecutively, including rendering
context recreation; immediate/batched and original-capture comparisons passed
for all successful benchmark configurations.

The combined executable is installed alongside the original as
`/opt/zybo-mkds/mkds-dec9-fast`, SHA-256
`51fbd5d90976e9caebfec471bf3af5ce83d2902f62522e60143452e2bafee807`.
It is running with 64 KiB command buffers and profiling enabled; the log is
`/opt/zybo-mkds/debug-20261209/game-fast.log`. The original executable,
launcher defaults and installed boot module remain unchanged.

The final downloaded snapshot contains 104 windows ending in active driving,
covering 3,005 sampled frames: **28.37 FPS aggregate**, range **23.36–34.20 FPS**.
Frame-weighted means are 24.89 ms for 3D, 6.12 ms for the remaining 2D work,
1.41 ms for presentation, and 1.89 ms for audio. This is about 106 seconds of
sampled gameplay. These are unmatched scenes, so this run does not establish
a gameplay percentage gain over the earlier runs. Process 908 was still
running after capture; its final shutdown counters have not been collected.
The user confirmed driving, correct graphics/controls, and no black bar.
Raw logs and the extraction summary remain in `build/board-20261209/`.

## Vivado handoff

Two 200-repetition tests replayed the captured frame directly from resident
DMA buffers, eliminating CPU geometry work and command copying. They passed
exact-pixel comparison at **18.251 and 18.252 ms/frame**, with only 0.102–0.103 ms
of CPU time. The unchanged GPU/DMA workload alone exceeds the 16.7 ms budget.
This establishes a hardware performance handoff, but does not identify the
dominant internal stage or promise 60 FPS from a faster bitstream alone.
Software reductions in GPU work remain another possible approach.

The [Vivado performance handoff](VIVADO_PERFORMANCE_HANDOFF.md) records the
current artifact hashes, timing/utilization, reproducible replay, proposed
stall counters and acceptance checks. At that handoff, no new bitstream had
been built; the subsequent diagnostic run is recorded below.

## Diagnostic bitstream follow-up

The corrected ILA build was synthesized/routed, packaged onto the SD card,
verified by full 4 GiB readback and booted. JTAG confirms the matching ILA UUID
and all five probes. The temporary DMA candidate was reloaded; both full smoke
tests passed. The retained frame benchmark still passes exact pixels at
28.340 ms wall / 16.949 ms CPU for the 64 KiB batch path.

Fresh resident-command replays passed at 18.252 and 18.253 ms over 200 repeats
each; four additional 1,000-repeat runs also passed exact pixels. Eight short
ILA captures show drawing backpressure and a functioning readback phase.
The [updated hardware handoff](VIVADO_PERFORMANCE_HANDOFF.md#first-diagnostic-boot-and-live-captures)
records their measured limits and interpretation.

Mario is running as `mkds-dec9-fast` with 64 KiB command buffers, PID 523,
logging to `debug-20261209/game-diag.log`. The user confirmed driving with
correct graphics/controls and no black bar. The first downloaded snapshot
contains 25 active-driving windows (650 sampled frames), aggregating to
25.52 FPS with a 24.33–26.57 range. These are different scenes from the earlier
28.37 FPS sample, not a controlled gameplay comparison; the fixed-frame test
shows essentially unchanged performance. Presentation averages 1.54 ms across
this short snapshot. Full race completion and 60 FPS remain unverified.

## Stencil-state caching on the diagnostic bitstream

The user identifies Mario Circuit 1 as faster and Luigi's Mansion as slower
among tracks actually tested; other tracks have not been compared. This is an
observation, not proof that the entire difference is in FPGA execution.

`software/src/rasterix.cpp` now suppresses repeated ordinary-polygon stencil
setters within a render pass. RasterIX's StencilSetter emits a register command
whenever these setters are called, even if values are unchanged. Shadow draws
invalidate the cache; every new pass starts invalid. `MKDS_UNCACHED_STENCIL=1`
provides an isolated baseline, and `MKDS_UNCACHED_STATE=1` disables all caches.
A new regression draws matching translucent IDs across a shadow-mask draw and
checks exact cached/uncached pixels, preventing accidental double blending.

All five local model tests and two consecutive board smoke tests pass. The
retained frame 1453 (3,432 polygons), 64 KiB command buffers, four 100-repeat
runs in off/on/on/off order produced:

| Cache | Batch wall ms | Batch CPU ms | Pixel checks |
|---|---:|---:|---|
| Off | 28.277 | 16.893 | Exact batch and original PASS |
| On | 27.729 | 16.057 | Exact batch and original PASS |
| On | 27.820 | 16.144 | Exact batch and original PASS |
| Off | 28.332 | 16.958 | Exact batch and original PASS |

The averages improve 28.3045 to 27.7745 ms (1.87%) and CPU time 16.9255 to
16.1005 ms (4.87%). These are renderer-only measurements, not gameplay FPS.

Fresh captures for each variant, with 1 MiB buffers and two 200-repeat resident
replays each, also preserve exact pixels. Baseline GPU/DMA replay is
18.253/18.253 ms; cached replay is 18.202/18.203 ms. Transmitted command bytes
fall from 372,592 to 363,168. Most of this optimization's benefit is therefore
on the CPU; the remaining GPU workload still exceeds the 16.7 ms frame budget.
No new bitstream is required for this software change.

Artifacts are under `build/board-20261209/stencil-cache/`; board logs are
`/opt/zybo-mkds/debug-20261209/stencil-cache-results.log` and
`stencil-replay-results.log`. Game candidate SHA-256:
`5704f5a93b42875ac3a34e76b9e71b481c21e458a9930efdd4455489027eaa9d`.

The candidate was installed as /opt/zybo-mkds/mkds-dec9-stencil (PID 651),
leaving mkds-dec9-fast available. The user confirms Luigi's Mansion time trial
looks correct. The next driving frame is armed for capture; the track label
comes from the user, not automatic track identification.

Named Luigi's Mansion capture and controlled fog diagnostics now identify the
serial W-fog reciprocal as the dominant bottleneck (80.34 ms correct frame,
14.92 ms altered Z-fog diagnostic). See VIVADO_PERFORMANCE_HANDOFF.md for
measurements and the simulation-tested exact nine-cycle hardware candidate.
The candidate needs a new bitstream; it has not been board-tested.

## December 10: W-fog v2 boot and fixed-frame checks

Boot verified on COM4 with Linux 6.6.40-xilinx-g2b7f6f70a62a. The mounted SD
BOOT.BIN hash matches 18e416a15049b41a464b472e32f9c6ddead3d211b5e4ea1ba1a9ca2dab20436a.
The stencil-cache executable and tested DMA module hashes match the retained
card manifest. No game was running during tests; the tested DMA candidate was
loaded after unloading the stock module.

Two consecutive board smoke tests pass, covering alpha, textures, shadows,
IDs, toon/highlight, Z/W fog, depth, mirrors, fallback and context lifecycle.
Four alternating 100-repeat benchmark runs, using 64 KiB commands, all pass
both original-capture and immediate/batched exact-pixel checks:

| Saved scene | Batch wall ms | Batch CPU ms |
|---|---:|---:|
| Luigi's Mansion frame 2114, first | 27.903 | 8.497 |
| Unnamed reference frame 1453, first | 27.800 | 16.126 |
| Luigi's Mansion frame 2114, second | 27.961 | 8.543 |
| Unnamed reference frame 1453, second | 27.740 | 16.077 |

Mansion averages 27.932 ms versus the old-bitstream controlled 80.344 ms:
65.23% less renderer wall time, or about 2.88x throughput for that exact scene,
with full W fog and unchanged pixels. These are renderer timings, not live
whole-game FPS. Reference average 27.770 ms is consistent with the preceding
stencil-cache measurements. Raw board evidence is in
`build/board-20261210/board-tests.log` and the UART log. Live confirmation and
fresh GPU replay follow below when completed.

Fresh GPU-only replay after separate texture-initializing captures also passes:
Mansion two 500-repeat runs are both 22.726 ms (145,896 command bytes), versus
75.165 ms on the previous bitstream. Reference two 200-repeat runs are both
18.203 ms (363,168 bytes). CPU time is approximately 0.106 ms and copying is
zero in resident replay. All 1,400 timed replays preserve exact output pixels.
This isolates the hardware improvement; the remaining Mansion GPU workload
still exceeds the 16.7 ms budget for 60 FPS.

Mario is running as PID 527 with mkds-dec9-stencil, 64 KiB command buffers,
full effects and profiling. The user confirms Luigi's Mansion time trial
looks correct, including fog/controls and no black bar. Live log:
/opt/zybo-mkds/debug-20261210/game-wfog-v2.log. The startup service remains
masked; this launch and candidate DMA module load are manual for validation.

The confirmed Mansion driving sample covers 40 windows / 1,012 frames:
24.8826 aggregate FPS, range 18.94–27.97. Frame-weighted stage means are
31.540 ms 3D, 5.001 ms 2D composition, 1.374 ms presentation and 2.145 ms audio.
This is a moving gameplay sample, not a deterministic old/new FPS comparison.
The raw sample and summary are mansion-live.log and mansion-live-summary.json
under build/board-20261210.

### December 10 keyboard disconnect and recovery

During continued gameplay Linux lost the Dell USB Entry Keyboard (413c:2107).
The kernel logged repeated USB descriptor/address failures with error -71 and
then `unable to enumerate USB device`; `/proc/bus/input/devices` was empty.
Mario continued rendering. This establishes a USB enumeration failure, but
does not establish its physical cause. Unplugging/reconnecting the keyboard
alone did not restore enumeration.

Stopped PID 527 with SIGINT to flush saves. Its final summary reported 7,998
rendered frames, 5,633 driving frames and zero renderer fallbacks. Rebinding
the `ci_hdrc.0` platform driver restored the keyboard as `/dev/input/event0`
without rebooting. Relaunched the same executable with 64 KiB commands as
PID 607; its fd 4 points to the recovered input device and frame profiling
continues. The new log is
`/opt/zybo-mkds/debug-20261210/game-input-recovery.log`.
The user confirmed controls worked again. That executable's input code
closes a disconnected evdev descriptor but does not reopen it automatically,
so recovery required relaunching Mario after USB enumeration was restored.

The failure recurred in PID 607. A framebuffer capture shows Figure-8 Circuit
with a mostly missing minimap background but intact racer icons and timer.
Saved all three frame buffers while briefly stopping/resuming the process;
offline optimized and upstream 2D renderers produce identical minimap pixels
from the retained reader snapshot. Evidence is under `build/board-20261210/`
(`minimap-failure.png`, `minimap-prefix.bin`, `minimap-{ref,fast}.rgba`).

Added automatic input reopening every 500 ms using the configured stable
device path, clearing stale buttons/touch on disconnect and refreshing key
state after reconnect. A synthetic FIFO/symlink test covers removal, missing
device, replacement event node, retry delay and resumed key events. Installed
`mkds-dec10-input` (SHA256
`d746b9dd3911ecf4ce7364a931cc3c26cd96377d9905bb2bc790032db7034516`)
and verified PID 731 reacquires event0 after a controller reset without a game
restart. This repairs input recovery, not the underlying USB failures.

USB autosuspend disabled on the root hub and keyboard did not prevent another
2107 enumeration failure. The user reports laptop USB power and no suitable
external supply; power remains an unverified hypothesis. A replacement Dell
413c:2105 enumerated cleanly, but the running game was waiting on the original
2107 by-id path. The user's unsuccessful first swap therefore does not prove
the replacement keyboard has the same USB failure. A correctly selected
replacement-keyboard test is pending. Do not report power as the cause.

Found a reproducible upstream CPU VRAM mapping defect: after H overlays the
first 32 KiB of C, moving H to extended-palette mode leaves anonymous CPU
pages instead of restoring C. A synthetic write reads back 0x53 from the CPU
address while physical bank C still contains 0x31. The prepared-source fix
recomputes effective page ownership from all bank registers, matches the 2D
renderer's bank precedence, and remaps only changed pages. Tests cover H/I
overlays, no-op remaps, restoring C, and preserving all involved bank data.
Both host and actual ARM-board tests pass, as do 160 compositor equivalence
cases. Figure-8 visual confirmation is still pending.

Combined candidate `/opt/zybo-mkds/mkds-dec10-map` has SHA256
`a918761bd1ba03b809587d7890aaeb568b9a6b05ba57d73b1923e9624c857c76`.
An incomplete first UART transfer was rejected; retransmission with the game
stopped and full archive/reconstructed executable checksums succeeded.
No new bitstream or boot-default change was made for these fixes.

Relaunched as PID 865 after explicitly selecting the replacement 413c:2105
keyboard (`usb-Dell_Dell_USB_Keyboard-event-kbd`). The user confirms both
working controls and a correct Figure-8 minimap. Live `/proc/865/maps` shows
`06200000-06220000` shared with the VRAM memfd at offset `00040000`: the full
128 KiB bank C is CPU-visible. Captured the corrected display and retained
the first driving snapshot as `debug-20261210/figure8-mapfix.bin` on the board
for future exact-scene tests. The combined build retains full fog, the black-bar
presentation fix, stencil cache and 64 KiB commands.

The final monitored Figure-8 sample covers 30 driving windows / 868 frames,
28.4418 aggregate FPS (19.27–32.86), with 25.024 ms 3D, 6.123 ms composition,
1.431 ms presentation and 1.837 ms audio. The replacement 2105 remains on the
same USB device number/input instance with event0 open and no new kernel USB
errors through this test. The original 2107 failure's root cause remains
unconfirmed; neither power nor a shared failure of both keyboards is proven.
Corrected framebuffer `minimap-fixed.png` and the live log/JSON summary are
retained under `build/board-20261210/`. This is a moving race sample, not a
controlled performance comparison; 60 FPS remains unmet.

### Subsequent recurrence before demo recording

The replacement 413c:2105 later developed repeated descriptor/address error
-71 followed by failed enumeration too. Both keyboards are therefore affected;
the preceding short successful sample was insufficient to establish stability.
PID 865 continued driving/rendering. Rebinding ci_hdrc.0 restored enumeration
and the new input logic reopened the keyboard without restarting the race.
The user confirms steering and Z work again.

For the immediate recording, a temporary helper at
`/tmp/zybo-demo-usb-recovery.sh` watches for new USB errors or a missing keyboard
and repeats the verified controller recovery. PID 951 started at board uptime
2822 and exits at uptime 3422, after five resets, or if game PID 865 exits.
It has a 20-second recovery cooldown and logs to
`debug-20261210/usb-demo-recovery.log`. It is not a boot service and does not
prevent interruptions; it only restores access after failures. Source and
checksum-verified deployment are retained under `build/board-20261210/`.
Power and the latest bitstream remain hypotheses, not diagnoses. A controlled
old/new bitstream comparison under identical software/input conditions has
not yet been performed; preserve the fast current bitstream for this demo.

The user requested a 30-minute recovery window after another apparent loss
of control. Inspection showed PID 865 had exited cleanly (30,934 rendered
frames, 21,772 driving, zero fallback) while the keyboard remained enumerated;
the first helper stopped on game exit at uptime 3096 after one recovery.
Relaunched the same executable as PID 1664 with event0 open and normal frame
progress in `debug-20261210/game-demo-30m.log`. New helper PID 1655 starts at
uptime 3226, ends at 5026, retains a 20-second cooldown, and runs independently
of game exit without the five-reset cap. Its checksum and shell syntax were
verified before launch; log is `debug-20261210/usb-demo-recovery-30m.log`.
Reminded the user that Esc quits the app and X is the DS B/back button; the
specific cause of the clean exit was not established.

### User-requested rollback to previous bitstream

After further demo trouble the user inserted the SD card in the PC and
explicitly requested the old bitstream. Verified Disk 1 identity, size,
non-system status, D: ZYBOBOOT and the installed v2 BOOT hash. Backed up all
boot files; read-only FAT scan reported no filesystem problems. Restored the
previous diagnostic BOOT.BIN from the verified pre-v2 backup, SHA256
`d40504f83ed5214cbeb1c210b0b1a204af75cd69de587bddd5d7f5fd3cd3b5b8`.
The v2 file remains on-card as BOOT.WF2. Verified the replacement after writing
and again before eject; all other boot files retained their hashes. No root
partition write occurred, preserving current software, captures and saves.
Safe ejection confirmed both D: and Disk 1 absent. Evidence is in
`build/sd-rollback-20261210/rollback-result.json` and `ejection.json`.
This rollback has not yet been boot-tested and does not establish the USB
failure's cause. Autostart remains masked for controlled boot and game launch.

Rollback subsequently booted on COM4 (bridge session 72138). The mounted boot
hash matches d40504f83..., and the current map/input executable and candidate
DMA module hashes match their retained versions. Loaded the tested DMA module;
two consecutive smoke runs pass all graphics groups. Mansion frame 2114,
two repeats, passes original-capture and immediate/batch pixel comparisons:
batch 80.466 ms wall / 8.659 ms CPU, consistent with the older W-fog hardware.
Launched PID 496; the user then reported accidentally pressing Esc, matching
its clean exit. Relaunched as PID 519, log
`/opt/zybo-mkds/debug-rollback-20261210/game-relaunch.log`. The Dell 2105 remains
enumerated. Space is the virtual touchscreen press, X is DS B/back, and Esc
quits the app; bindings were inspected and not changed. The temporary USB
recovery helper was not started on this rollback boot.
