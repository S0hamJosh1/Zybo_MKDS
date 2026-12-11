# Zybo startup clock fix, December 4, 2026

The replacement SD card boots Linux, and the FPGA game now reaches a visible
menu with working USB keyboard input. The owner confirmed the menu and input
both before and after installing the clock fix and rebooting the board.
Rendering performance and the stock DMA driver's restart issue remain open.

## Replacement-card validation

The 64 GB Raspberry Pi card was reimaged with the existing root filesystem,
the corrected texture-fetch BOOT.BIN, and the framebuffer DTB/uEnv diagnostic
configuration described in [the hardware handoff](TEXTURE_FETCH_REBUILD.md).
All 4,294,967,296 image bytes passed SHA-256 readback before safe ejection.
This verifies the written image, not the card's entire 64 GB capacity.

- Initial image SHA-256: `3a1b12e5dc03e78a509236bea4518edf2628068c798378aeb08824d132a957d4`.
- BOOT.BIN SHA-256: `96b8d43a0481abaf7fb389f40f81a2a20c3b8c2b3d15bd0da52a0caa5b89f9f3`.
- Framebuffer DTB SHA-256: `136277083d00530dad6188d9ec5357f24795d7475b679bc6abf8b34c71b18265`.

On the board, the game bundle and boot-file hashes matched. Linux registered
the 640x480 RGB565 framebuffer and Dell USB keyboard, mounted ext4 read/write,
and reported no SD or filesystem I/O errors in the inspected kernel log.
The original card/reader fault has not been conclusively isolated.

## Startup diagnosis

The original application used both `guest_set_lockstep(ready, done)` and
`guest_set_vblank_rate(59826)`. Each VBlank blocked the guest while the host
rendered a frame. With rendering slower than one DS frame, wall-clock VBlanks
kept becoming due, allowing the higher-priority foreground thread to keep the
lower-priority save worker from running.

The original process first showed a white rectangle, then the logo/black-screen
behavior. At guest frame 2617, the scene and scheduler probes reported:

```text
Scenes previous=-1 current=9 requested=-1
Logo state=1 state_frames=62 backup_frames=121 text_frames=0
Save busy=1 read_status=0 failed_blocks=0000
g_vblank_rate_mhz=59826
Backup status=0 error=0 enabled=1 running=0 read_address=0 size=0
Worker request=1 newest=0 state=1 id=2 priority=17
```

The save callback was still queued. The priority-16 foreground thread was
current and runnable; the priority-17 save worker was also runnable, with no
pending card callback or active backup command. The wait therefore did not
identify a physical SD read failure.

A guarded diagnostic changed only the paused process's clock mode to virtual
time, seeding that clock from its existing monotonic timeline. On resumption,
the queued save job completed and the process transitioned from scene 9 to
scene 0. The owner confirmed a visible menu and working Enter/Z/arrow input.
The initially blank save was initialized, and a 262,144-byte save was written.

## Permanent application change and retest

`software/src/main.c` now selects `guest_set_vblank_rate(0)`. The existing guest
virtual clock advances when guest threads wait, preserving the nominal 59.826 Hz
simulation timing. The existing host deadline loop still limits presentation
speed. The audio sample calculation is unchanged.

The application was rebuilt with the existing PetaLinux 2024.2 SDK Release
configuration. Existing mixed-width wchar_t linker warnings remain. An ARM/QEMU
test verified that a small binary delta reconstructs the exact rebuilt ELF;
the board verified its full SHA-256 before atomic replacement. The original
executable and checksum manifest were retained with `.pre-clock-fix` suffixes.

- Original executable: `1aa51fd8353a91ebd1e6e1f3fe4e807714aeb8e93b304d6bb86647f3f7035c34`.
- Fixed executable: `f47143360faf66ff591e877e1c340bcc04bbf56feb7d9821f37bac3ee6080555`.

After reboot, the fixed executable passed its on-card bundle checksum,
loaded the saved 262,144 bytes, and reached an interactive menu without a
runtime clock modification. The owner confirmed the menu and input again.
The board log is `/var/log/mkds-clock-fixed.log`. The normal automatic startup
service remains masked for manual diagnostics.

The initial raw SD image and older software export predate this application
update. Rebuild/package the fixed sources before reflashing. On the current
card, `clock-fix-provenance.txt` records the added change; the old source hash
and commit files describe the base build.

## Remaining board checks

- Menu samples remain roughly 10–15 FPS. Rendering dominates presentation;
  presentation stayed near 2.9 ms. Geometry also rendered during navigation,
  but these observations do not establish a completed playable race.
- A process paused during graphics work later reported a DMA completion
  timeout on resume. That interrupted run is not a clean DMA reliability test.
  Prefer background logging over SIGTSTP while testing hardware rendering.
- The DMA driver remains the stock module. The candidate release fix and its
  required consecutive smoke tests from [the prior handoff](BOARD_DMA_MENU_HANDOFF.md)
  are still pending. Do not remove the service's smoke prerequisite.
- Repeated launches, pending-transfer close, gameplay performance, full-race
  rendering, and physical audio still require validation.

## Profiling and renderer optimization, December 4 follow-up

The owner subsequently confirmed that a race starts on the optimized build.
The first texture-cache run rendered 2,864 frames, including 1,194 driving
frames, with zero fallback before a clean shutdown. This establishes race
entry and some actual gameplay, not a completed race or full hardware coverage.

Set `MKDS_PROFILE=1` when launching the game to enable one-second timing
windows. Unset it for normal operation. The `profile` line separates guest
wait, audio, 3D rendering, 2D composition and display presentation. The
`rix_profile` line subdivides 3D into preparation/decode, texture upload,
command generation, finish/readback and pixel conversion. It also counts DMA
bytes/transfers and reused textures/uploaded alpha-slice images.
`dma_ioctl_ms` is a subset of the stage times, not an additional stage.
Timings are elapsed wall time; scene/polygon fields describe the last frame
of each window, so mixed transition windows are not exact scene benchmarks.

Initial FPGA-board measurements exposed two expensive paths:

- A stable title-screen sample spent 73.8 ms in the CPU 2D compositor,
  4.8 ms in 3D and 2.9 ms presenting, at 11.7 FPS.
- Demo samples spent 85–94 ms in 3D and 51–52 ms in 2D, at 6.2–6.5 FPS.
  Texture upload alone took 30–36 ms. These demo observations must not be
  presented as a controlled before/after comparison with a different race.

The renderer previously deleted every texture at the start of every frame.
It now retains only the previous frame's textures and reuses GPU images when
the key, palette, dimensions and decoded pixels match exactly. Decoding the
current snapshot before comparison ensures VRAM writes, palette changes and
bank remapping cannot leave stale images. Changed/unused images are released
before new allocation, preserving the existing capacity bound. Preparation
still includes texture decoding; removing that cost requires further work.

On a stable race-entry scene, all 56 textures were reused and upload time fell
to 0.023 ms, with three DMA transfers per frame. Later actual-driving samples
ran around 8.7 FPS with 43 ms 3D, 52 ms 2D, 15 ms guest wait and 2.9 ms display.

`prepare_port.py` also adapts the pinned 2D compositor to compute layer order
once per scanline for each possible sprite priority. It preserves OBJ/BG tie
ordering, window masks, transparency and blending, while eliminating the
four-priority-by-four-background search at every pixel. The upstream checkout
is unchanged; source drift causes preparation to fail.

Matching stable title-screen windows show 2D composition falling from
73.8–74.0 ms to 55.0–55.1 ms and frame rate rising from 11.7 to 15.0 FPS
(about 28%). The texture-cache-only build is the comparison for this isolated
2D improvement; the title samples have zero polygons and no texture uploads.
Other menu screens vary, so this is not a claim of 15 FPS in every scene.

The owner confirmed that the combined build reaches the same track and looks
correct. Similar race-entry scenes measured 55.7 ms 2D / 53.2 ms 3D / 7.37 FPS
with texture reuse alone, versus 30.2 ms 2D / 52.4 ms 3D / 9.15 FPS with both
changes. Polygon counts were 3,451 versus 3,417, so this is an approximate
scene comparison, not an identical-frame replay. Subsequent actual-driving
windows reached 13.23–13.36 FPS (1,444–1,562 polygons), with approximately
26 ms 3D, 34 ms 2D, 11 ms guest wait, 1.8 ms audio and 2.9 ms display.
Those driving samples differ from the earlier 8.7 FPS workload; frame rate
remains scene-dependent. No renderer failure or strict fallback was logged.

The combined executable is now the default `/opt/zybo-mkds/mkds-zybo` and
passes the updated `SHA256SUMS`. Its SHA-256 is
`a4be3e9b5c27e65fe9e8dba6a43eeea0e015b622541bddaa6ec2b514c5684d9f`.
The clock-fixed executable and its manifest were retained as
`mkds-zybo.pre-performance` and `SHA256SUMS.pre-performance`. At that checkpoint,
the running process used the identical `mkds-optimized` copy. Later experiments
are described below; this hash is not a claim about the final source checkout.
Automatic service startup remained masked.

On-card `performance-provenance.txt` records the executable and changed-source
hashes; the base source manifest/commit metadata describe the older build.
Persistent measurement logs are `/opt/zybo-mkds/texture-cache-profile.log` and
`/opt/zybo-mkds/optimized-profile.log`. The initial unoptimized samples were
captured in the local UART log; `/var/log` is volatile across board reboots.
The old SD image/export still predates these application changes.

Validation: the RasterIX model regression passed with added texture reuse,
palette mutation, bank-remapping and fallback/recovery cases. All 17 Python
checks passed, including 128 deterministic compositor cases comparing exact
pixels and capture writes against the unmodified upstream renderer. Cases
cover windows, priorities, 3D alpha, bitmap/text modes, split/partial rendering,
screen swapping, brightness, blanking and widescreen output. SDK Release
builds succeeded with the existing mixed-width wchar_t linker warnings.

The board still uses the stock DMA driver, so tests used clean shutdowns and
reboots between graphics launches. No FPGA clock change was needed. A 100 MHz
fabric clock supplies about 1.67 million cycles per 60 Hz frame; it does not
make CPU composition, texture processing or DMA waiting free.

## Final source handoff, December 4

The board was shut down through its root UART shell with `sync; poweroff`.
Linux confirmed all filesystems detached and `reboot: System halted`.
Nikhil is taking over the bitstream work; no further board runs were performed
for the commit handoff.

The source checkpoint also includes the later performance experiments:

- Parallel engine-B composition with engine A and display capture on the main
  thread, plus native-width tile-row, window and layer-combination fast paths.
- One-frame guest/render overlap while retaining ownership of the immutable
  triple-buffer snapshot. Capture-enabled frames keep the serial barrier.
- Exact mapped VRAM/palette comparisons for texture decode reuse, resident GPU
  texture reuse, and predecoded vertex submission through the prepared RasterIX
  library. These library changes do not themselves alter the RTL interface.
- DMA and per-stage timings, optional cached command staging, configurable
  command-buffer size, and captured-frame compositor/renderer benchmarks.

For comparisons, set `MKDS_SERIAL_2D=1`, `MKDS_SERIAL_FRAMES=1`, or
`MKDS_IMMEDIATE_MODE=1` to disable the respective optimizations.
`MKDS_STAGED_DMA=1` is an opt-in experiment; it is off by default.
`MKDS_COMMAND_KB` now accepts 8 through 1024; unset it for the default buffer size.
The [December 9 board tests](BOARD_TEST_20261209.md) found a crash at 4 KiB
and measured a repeatable fixed-frame improvement at 128 KiB.
Use `MKDS_PROFILE=1` for stage/DMA timings and `MKDS_PROFILE_2D=1` for compositor
timings. With profiling enabled, `MKDS_PROFILE_CAPTURE=/path/frame.bin` writes
one driving snapshot to a new file; captures contain game data and stay out of Git.

Build `zybo_rix_bench` with RasterIX enabled, or enable
`ZYBO_BUILD_GPU2D_BENCH=ON` and build `zybo_gpu2d_bench` after preparing the port.
Both accept `PROFILE_FRAME [REPEATS]`. Run the renderer benchmark alone, with
the game stopped, because the DMA channels must have a single owner.

The saved board log reports exact immediate/batch pixel equality and equality
with the original capture for frame 1453 (3,432 polygons), over 40 repeats.
Its measured wall times were 44.137 ms immediate and 39.221 ms batch. The same
captured frame passed compositor pixel/capture equality; later parallel samples
were 18.677 and 18.723 ms. These are captured-frame measurements, not a full-race
frame-rate guarantee or proof that every experiment is installed on the SD card.

The handoff reran all 19 Python regression tests successfully, including 160
exact compositor cases, mock-kernel DMA staging/ownership, and 128 exchanges
through the actual triple-buffer implementation. The RasterIX model build and
all five CTest checks also passed, including immediate/batch pixel comparisons
and texture-cache invalidation. Full on-board race completion,
the stock driver's restart timeout, physical audio, and performance with the
new bitstream remain open. Rebuild from this source checkpoint rather than
assuming the earlier SD executable hash represents it.

## Further performance experiments, December 4

The following experiments are installed alongside the default, not promoted
over it. The default still has SHA-256 `a4be3e9b5c27e65fe9e8dba6a43eeea0e015b622541bddaa6ec2b514c5684d9f`.
The old statement above that `mkds-optimized` is running describes the earlier
installation: the board was subsequently rebooted for each experiment and
finally cleanly powered off. The service remains masked. **60 FPS is unproven
and has not been observed.** No FPGA clock or bitstream change was made.

Implemented software changes:

- Compare mapped texture VRAM and bank mappings exactly against the prior
  frame. Unchanged memory allows decoded textures to be retained as well as
  GPU images. Changed memory still takes the decode-and-compare path. A race
  entry sample reduced preparation from about 20 ms to 2.1 ms.
- Resolve native-width text backgrounds in tile-row batches, fill rectangular
  windows as spans, clear active-width line buffers, and skip occluded sprite
  work. General layer search stops once no second layer is needed.
- Allow one next guest frame to run while rendering the immutable current
  snapshot when display capture is disabled. Capture-enabled frames retain
  the original dependency. The lockstep semaphore still bounds the producer
  to one frame ahead. `MKDS_SERIAL_FRAMES=1` disables this experiment.
- Render engine B on a persistent worker while engine A's 3D work runs.
  Only engine A can write capture VRAM. `MKDS_SERIAL_2D=1` restores serial
  composition. `compose2d_ms` is now the remaining critical-path 2D tail,
  not the sum of both engines' CPU work.
- Block termination signals on the rendering thread around active DMA.
  The stock driver's interrupted WAIT terminates a transfer; retrying that
  ioctl would not recover it. The later builds shut down cleanly.
- Submit decoded vertices directly to RasterIX, retaining the existing
  transform/clipping/rasterization pipeline. `MKDS_IMMEDIATE_MODE=1` selects
  the original per-vertex API path. Batch submission propagates failures.
- Specialize native-width BG0-3D plus OBJ composition when there are no
  additional backgrounds, blend targets or color effects. Window masks,
  priority ties, transparent 3D and master brightness remain honored; all
  other cases use the generic compositor.

Detailed 2D counters now require `MKDS_PROFILE_2D=1`, independently of the
top-level `MKDS_PROFILE`. Their per-scanline timing overhead is excluded from
ordinary FPS measurements. Cached DMA staging was tested and did not show
a convincing improvement; it adds roughly 1.3 ms copying on the measured
workload and is opt-in only via `MKDS_STAGED_DMA=1`.

### Controlled captured-frame results

`MKDS_PROFILE_CAPTURE=/opt/zybo-mkds/profile-frame.bin` with profiling enabled
saves the first driving snapshot and its rendered 3D layer, without replacing
an existing file. Exclude that window's file I/O from FPS comparisons.
The binary format is `ZYB2DS1\0`, a native-endian 32-bit snapshot size, the
`FrameSnapshot`, and 256×192 32-bit 3D pixels. It is a private, build-specific
test fixture containing game data, not a portable or checked-in asset.

The captured frame is number 1453, with 3,432 polygons. Standalone on-board
tests with no running game produced:

| Test | CPU ms | Wall ms |
| --- | ---: | ---: |
| Original upstream 2D compositor | 50.757 | 50.790 |
| Optimized generic 2D, serial | 28.964 | 28.992 |
| Optimized generic 2D, parallel | 29.314 | 18.677 |
| Specialized race 2D, serial | 23.547 | 23.571 |
| Specialized race 2D, parallel | 23.856 | 18.723 |
| Original immediate 3D submission | 23.952 | 44.137 |
| Batched 3D submission | 19.038 | 39.221 |

Each run used 40 repetitions. Both 2D variants match upstream pixels and
capture writes exactly. Immediate and batched 3D match each other and the
original FPGA capture exactly. The 2D specialization saves about 5.4 ms of
CPU work on engine A; engine B still limits standalone parallel completion,
so the parallel wall time does not improve in this isolated benchmark.
The 3D rows include rendering and readback, not the complete game frame.
FPGA completion remains expensive, and the table does not establish 60 FPS.

Tools: `zybo_gpu2d_bench PROFILE_FRAME [REPEATS]` and
`zybo_rix_bench PROFILE_FRAME [REPEATS]`. The 3D tool must run alone on the
FPGA; never run it concurrently with the game. Reboot between DMA owners
with the current stock driver. Benchmark tools assert pixel equivalence
and should remain compiled with assertions enabled.

### Board candidates and remaining work

- `mkds-fast5` (`c9fd2ea7f6afbe40dc7d02e57459d1b0713f7629d7454361fb0775b47a47204e`):
  parallel engine B. A sampled 2,226-polygon driving scene measured about
  18.9 FPS, 37.3 ms 3D, 10.7 ms 2D tail, 2.9 ms presentation, and negligible
  guest wait. Clean exit after 7,351 rendered / 5,899 driving frames, zero
  fallback. Earlier scenes and later overdraw-heavy scenes differ materially.
- `mkds-fast6` (`6ee4545ab20f030856537a2cb9e31dce17337c94c2ece66159e45ae1388a0295`):
  batched vertices. Owner confirmed correct race graphics. A 1,871-polygon
  driving sample measured 22.83 FPS: 27.9 ms 3D, 10.7 ms 2D tail, 2.9 ms
  presentation. Clean exit after 3,941 rendered / 2,771 driving frames, zero
  fallback. Its scene differs from fast5, so use the replay table to isolate
  batching's gain.
- Local `fast7` adds the race compositor and failure propagation. Its 2D
  replay tool passed on the FPGA board, but the complete game candidate was
  not installed or launched.
- Local `fast8` (`df2d772a2b28d86e8b02beee00e3ff11207d2e0dd123a4b32bf3a31cc7ffa5ba`)
  additionally accepts `MKDS_COMMAND_KB=4..1024`. Only the two command buffers
  are shortened; the texture-store and receive buffers retain full capacity.
  This uses RasterIX's existing intermediate-upload mechanism to overlap
  earlier FPGA drawing with later CPU command construction. Default remains
  1024 KiB. **The proposed 32 KiB setting has not run on the board.** First
  compare its replay pixels and timing, then verify actual race graphics.

The latest UART session ended with a clean `sync; poweroff` and `System
halted`. The queued experimental binary-transfer request was removed, and
the bridge's stop marker remains in place. No untested candidate was made
the default. Resume by powering the board on, obtaining a root UART shell,
installing the checksum-verified chunking replay tool, and running the replay
at 32 KiB before considering promotion. The board has no `base64` command;
the attempted snapshot download therefore did not produce a local fixture.

Regression coverage includes 160 deterministic compositor comparisons,
parallel worker/capture ownership and shutdown, the real triple-buffer
handoff with bounded producer overlap, and DMA mock tests for pending-buffer
ownership, buffer sizes, invalid chunk settings, RX and teardown. RasterIX
model frames compare batched and immediate submission pixel-for-pixel.
The final local run passed all five CTest targets and all 19 Python tests.
SDK builds completed with the existing mixed-width wchar_t linker warnings.

### FPGA texture-cache candidate, December 4

Built with Vivado 2024.2 on top of `e2d5fb3` for the same 100 MHz fabric
clock. The old controller walked 256 cache lines after a texture page-table
write. The candidate clears a separate vector of valid bits in one clock.
Tags stay in distributed memory. A fixed-backpressure test measured 262
cycles from remap to completed read on the old controller and 13 on this
build. Both passed the same reset, hit, miss and conflict checks. The full
RenderCore simulation also remapped the same virtual texel between two DDR
pages and returned both expected colors in both filtering configurations.

Routed setup slack was +0.423 ns and hold slack +0.006 ns, with zero failing
endpoints. The design used 13,973 LUTs, 16,854 flip-flops, 18 BRAM tiles and
12 DSPs. The XSA embeds the exact exported bitstream.

| File | SHA-256 |
| --- | --- |
| `artifacts/hardware/mario_zybo.bit` | `033003c8ecfaa3bc4a9a5c43a85d5b44c63657397c19441881cd9c327d6e045b` |
| `artifacts/hardware/mario_zybo.xsa` | `7de1e55847300232fe7560e846a1ce47c5a6b88484f195e6dbad6330ec5453b0` |
| Local `build/sd-retest/BOOT.BIN` | `defe82afec9e78f3786835623d85831bd3684d8438511f008fb17a56aaa8a76b` |

The staged boot image derives from the working card image identified above.
Bootgen generated the PL payload. Readback matched the reference at every
byte outside that partition. Board replay and race measurements are pending.

For a comparison that isolates the hardware change, cold boot with the game
service masked and use the same benchmark executable, frame 1453 and default
command-buffer size as the baseline. As root, load `zybo_rix_dma`, then run
`zybo_rix_bench /opt/zybo-mkds/profile-frame.bin 40` from the installed tool
directory (prefix the executable with `./` when running from that directory).
Check both `exact_batch_pixels=PASS` and `original_capture_pixels=PASS`.
Compare the batched wall time with 39.221 ms and immediate with 44.137 ms.
Reboot before handing DMA to the game and sample the same race scene with
the same game build. The saved fast6 driving sample was 22.83 FPS.
