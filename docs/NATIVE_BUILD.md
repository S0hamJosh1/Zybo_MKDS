# Native ARM software build

These instructions build a Linux ARM32 executable. QEMU user mode runs that
executable for offline checks; it does not emulate the DS or the Zybo FPGA.
The software rasterizer remains the reference backend. An optional offscreen
RasterIX backend is available; see [its scope and tests](RASTERIX.md).

## Toolchain

Tested on Ubuntu 22.04 under WSL with CMake, Python 3, GNU ARM hard-float
binutils/sysroot, Clang 14, and QEMU user 6.2. Install the normal distro packages
`build-essential cmake clang-14 gcc-arm-linux-gnueabihf g++-arm-linux-gnueabihf
qemu-user python3 rsync`. Ensure `clang` resolves to Clang 14 or select it in the
toolchain file. The optional `scripts/fetch_linux_test_tools.sh` extracts selected
compiler/QEMU packages locally; it assumes the sysroot and system LLVM 14 runtime
already exist. It is a development convenience, not a pinned SDK installer.

Production board builds should use the SDK from the chosen PetaLinux image to
match its libc. The development binary is not guaranteed to run on a different
root filesystem without rebuilding.

## Build on a Linux filesystem

After fetching dependencies:

```sh
bash scripts/build_arm.sh -DMKDS_REGION=usa -DZYBO_HEADLESS=OFF -DZYBO_GAME_TESTS=OFF
```

Output: `build/arm/mkds-upstream/mkds-zybo` and `build/arm/zybo_diagnostics`.
`-DZYBO_HEADLESS=ON` instead builds `mkds-headless` with scripted input and PNG
output. The live frontend uses `--rom PATH`; the headless frontend takes the ROM
as its first positional argument.

For a repository on a Windows/OneDrive drive, avoid building thousands of game
objects through `/mnt/c`. Run from the repository in WSL:

```sh
# Only needed if using locally extracted tools:
source scripts/local_linux_tools.sh
bash scripts/build_in_linux_tmp.sh -DMKDS_REGION=usa -DZYBO_HEADLESS=ON
# Later incremental rebuilds, reusing the recorded staging directory:
bash scripts/resume_linux_build.sh -DMKDS_REGION=usa -DZYBO_HEADLESS=ON
```

This creates a persistent, isolated `/var/tmp/zybo-mkds-build.*` directory.
`build/linux-stage-path.txt` records it. Executables are copied to ignored
`artifacts/software/<reference|rasterix-model|rasterix-dma>/<mkds-headless|mkds-zybo>/`.
Each export includes its build options and executable SHA-256 hashes.
Compiler output is in `build/arm-us-build.log`.
Do not switch toolchains in an existing CMake cache; start a fresh build instead.

## Reproduce the US smoke run

After the staged headless build:

```sh
bash scripts/test_rom_headless.sh /path/to/your/US-dump.nds 3600 usa \
  --press 330:A:4 --press 650:A:4 --press 900:A:4 --press 1150:A:4 \
  --press 1400:A:4 --press 1650:A:4 --press 1900:A:4 --press 2150:A:4 \
  --press 2400:A:4 --press 2650:A:4 --press 3000:A:600
```

Each run gets a fresh output directory and save. The last directory is recorded
in `build/last-headless-run.txt`. `MKDS_TEST_SAVE=/absolute/path/test.sav` can reuse
a save deliberately; initial menu timing will then differ. Dumps are taken every
100 frames. A 180-second timeout catches hangs; slower hosts may need a longer
limit. Inspect the images and log rather than accepting exit status alone.

Verified fresh-save run: race intro at frame 3100, driving at frame 3500, normal
exit after frame 3600. A separate existing-save run completed 3000 frames and
rendered the race course, kart, HUD, and bottom-screen map. Later tests add race
quit/re-entry, save reload, and CPU-driven lap completion; see STATUS.md for scope.

## Complete-race and rare-item regressions

Build headless with `-DZYBO_GAME_TESTS=ON`, `-DZYBO_ENABLE_RASTERIX=ON` and
`-DZYBO_RASTERIX_MODEL=ON`, then run:

```sh
bash scripts/test_rasterix_finish.sh /path/to/US.nds
bash scripts/test_rasterix_items.sh /path/to/US.nds
bash scripts/test_rasterix_cup.sh /path/to/US.nds
```

The first uses the game's CPU steering for the selected kart. Checkpoints, lap
counts, finish detection and results remain game-controlled. The second adds
explicitly logged rare-item grants; the AI still uses the normal item logic.
Opponent Blooper/Lightning grants target effects on the followed player. These
are integration fixtures, not evidence that every item was randomly obtained.
Both require strict RasterIX rendering on every frame. Their validators reject
missing lap/finish/item events, incomplete render coverage and fallback.

The third script uses the exported headless model executable and samples every
100th frame plus frames needed for display capture. It runs 60,000 simulation
frames through all four Mushroom Cup races, awards and menu return, requiring
normal goals on all four course IDs and zero fallback. Its accepted run rendered
4,296 snapshots, including 436 driving. It is broader lifecycle coverage, not
every-frame graphics coverage. Each run gets a private executable copy; exports
are replaced atomically so a concurrent build cannot truncate a running image.
After all three tests pass, `python3 scripts/report_phase1_gameplay.py` writes
the compact, asset-free evidence record in `docs/gameplay-validation.json`.

`ZYBO_GAME_TESTS` defaults OFF and is rejected in a live frontend build. Explicitly
set `-DZYBO_GAME_TESTS=OFF` when switching an existing cache to the board build.
The optional hooks require `MKDS_TEST_AI=1` at runtime; rare grants additionally
require `MKDS_TEST_ITEMS=1`. Keep the private logs/screenshots/saves out of Git.

## Compatibility changes

- Select `decomp/config/usa` and `version_USA` for both game and platform sources.
  This selects US title/logo assets and other existing regional conditionals.
- Accept AMCE only in the US build; keep AMCP for an explicitly selected EU build.
  The checker also requires the known region hash. Nothing edits the ROM header.
- Add empty statements after four end-of-block labels for Clang 14's C11 parser.
- Use 64-bit host file metadata on ARM32 and check fstat errors before allocating
  or reading. The unchecked upstream call loaded an incorrect short size here.

All patches are applied to an ignored prepared copy, with exact-match guards to
detect upstream drift. ROMs, extracted assets, saves, and screenshots stay local.
The linker still warns about 16-bit game wchar_t versus the Linux 32-bit ABI.
`python3 scripts/audit_wchar.py BUILD/mkds-upstream/libgame.a` verifies no direct
host wide-character imports from game objects; the explicit `port_*` bridges
remain in use. This call audit does not prove every structure layout. Keep the
warnings visible. Save writes now check all writes, synchronize file contents,
rename a unique temporary file, and synchronize the parent directory.
