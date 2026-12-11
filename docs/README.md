# Project documentation

[Back to the project](../README.md)

The project has reached on-board gameplay. The current demonstration uses the
December 9 diagnostic bitstream, restored on December 10, with the later
minimap and input-recovery software fixes. The dated logs below record the
experiments that led to this milestone; their earlier pending items are not
all current blockers.

## Start here

| Document | What it covers |
| --- | --- |
| [Hardware results](HARDWARE_RESULTS.md) | The exact build shown in the README, resource usage, timing, power, and image provenance |
| [Project status](STATUS.md) | Latest milestone, unresolved issues, and earlier validation history |
| [Architecture](ARCHITECTURE.md) | ARM/FPGA responsibilities, memory map, AXI interfaces, display, and input |
| [Native ARM build](NATIVE_BUILD.md) | Cross-compilation, QEMU checks, and software exports |
| [Linux deployment](DEPLOYMENT.md) | PetaLinux image, matching SDK, DMA driver, SD preparation, and startup |
| [RasterIX integration](RASTERIX.md) | Supported rendering effects, fallback behavior, and validation scope |
| [DMA interface](../linux/RASTERIX_DMA.md) | Kernel/userspace command submission and the shared-memory contract |

## Board work and experiments

| Record | What it covers |
| --- | --- |
| [December 9–10 board tests](BOARD_TEST_20261209.md) | Gameplay, exact-scene benchmarks, input/minimap fixes, and final rollback |
| [Vivado performance handoff](VIVADO_PERFORMANCE_HANDOFF.md) | ILA probes, resident GPU replay, diagnostic build, and later W-fog hardware |
| [December 4 startup fix](BOARD_CLOCK_FIX.md) | Game scheduling, early race bring-up, compositor work, and texture-cache changes |
| [Texture fetch rebuild](TEXTURE_FETCH_REBUILD.md) | The textured-rendering RTL bug and its rebuild/retest sequence |
| [DMA/menu handoff](BOARD_DMA_MENU_HANDOFF.md) | Earlier DMA and menu bring-up |
| [Initial bring-up checklist](BRINGUP.md) | The original hardware/Linux validation sequence |

## Reading the results

Board gameplay, fixed-frame renderer benchmarks, GPU-only command replay, and
ARM/QEMU tests answer different questions. A renderer speedup is not a measured
whole-game FPS improvement. HDMI refresh is also separate from game FPS.

The [gameplay validation record](gameplay-validation.json) and
[renderer documentation](RASTERIX.md) retain the longer offline tests. Those
runs do not establish equivalent full-race coverage on the physical board.
60 FPS remains unmet.

The screenshots and implementation image are under
[`images/diagnostic-build/`](images/diagnostic-build/). Raw build trees, ROMs,
saves, boot containers, and local experiment captures are intentionally ignored
by Git. Local paths mentioned in the lab notes describe retained development
evidence, not downloadable release assets.
