# Hardware/software architecture

This document describes the platform interfaces. For the tested build and
current board milestone, see [hardware results](HARDWARE_RESULTS.md) and
[project status](STATUS.md).

The design uses the Zybo processing system's existing 1 GiB DDR memory. It does
not instantiate a separate external SDRAM controller in FPGA logic.

| Function | Interface |
|---|---|
| ARM to DMA/control | PS M_AXI_GP0 through AXI interconnect |
| Command transport | AXI DMA MM2S -> RasterIX command stream |
| Command/readback response | RasterIX response stream -> AXI DMA S2MM |
| Renderer memory | 64-bit AXI via protocol converter -> PS S_AXI_HP0 |
| Display memory | 32-bit AXI via protocol converter -> PS S_AXI_HP1 |
| DMA memory | 64-bit AXI via protocol converter -> PS S_AXI_HP2 |
| DMA registers | 0x40400000, 64 KiB |
| GPIO registers | 0x41200000, 64 KiB |

Graphics reserve: `0x0e000000..0x0fffffff` (32 MiB), excluded from normal Linux
allocation with a `no-map` reserved-memory node. Offsets within that region are
defined only in `config/zybo_z7_10.json`. The reference scanout image begins at
`0x0fe00000` and is 640x480 RGB565, 1280 bytes per row.

The first display mode is 640x480 at 60 Hz with a 25.2 MHz pixel clock and
126 MHz serializer clock. Both 256x192 game screens are stacked, centered, at
integer scale 1. Higher resolution and scaling come after the first working
display path. Output is DVI-compatible video over the HDMI connector; HDMI
audio is not implemented.

Renderer configuration: external framebuffer, one TMU, 8 KiB texture cache,
18-bit fixed-point interpolation, no mipmapping/filtering initially. Depth,
stencil and fog remain enabled. The December 9 diagnostic build fits the XC7Z010
at a constrained 100 MHz logic clock, with positive reported setup/hold slack.
Resource usage and remaining methodology warnings are in the hardware results.

The derived display wrapper keeps the upstream framebuffer reader. A separate
bundled-data handshake holds the renderer's address stable while synchronizing
request/acknowledgement across clocks. CDC constraints and reset behavior still
require Vivado and board review.

## Inputs

GPIO is input-only. JA[0..7] are pulled up and intended for switches to ground;
onboard buttons are active high. Confirm actual Pmod circuitry before connecting.

| GPIO bits | Action |
|---|---|
| 0,1,2,3 | Up, down, left, right |
| 4,5,6,7 | A, B, L, R |
| 8,9,10,11 (board buttons) | Start, Select, X, Y |

Inputs have a two-flop synchronizer and a 5 ms software debounce. The Linux UIO
binding for GPIO must be installed before `--gpio /dev/uioN` is usable; do not
assume that uio0 is this controller. Inspect `/sys/class/uio/uio*/name` first.
USB keyboard evdev input can be used independently: arrows, Z/X, A/S shoulders,
C/V for X/Y, Enter/Right Shift for Start/Select, Escape to quit. I/J/K/L position
a virtual stylus and Space touches. The current baseline does not draw a stylus
cursor; controller-only menu coverage remains to be tested. USB keyboard control
has been exercised in races. The frontend reopens a disconnected input device,
but recurring USB enumeration failures remain an unresolved board issue.

## Execution

The game and platform layer run in an ARM32 Linux process. The software
reference backend uses the upstream snapshot API at its frame barrier, renders
3D, calls the original 2D compositor, writes the framebuffer, and releases the
next game frame. Rendered FPS is measured separately from HDMI refresh.

The current game frontend uses lockstep guest-time scheduling so a slow rendered
frame does not drive the guest into an unbounded VBlank catch-up loop. Frame
pacing and optional ALSA playback through `aplay` are implemented; rendered game
FPS remains below the 60 FPS target. The [startup clock investigation](BOARD_CLOCK_FIX.md)
records the scheduling change and its board validation.

The optional RasterIX path substitutes offscreen RGBA8888/stencil rendering for
the 3D stage on supported frames, then reuses that same compositor and capture
path. It uses a fenced readback, never a display-buffer swap. Unsupported frames
fall back as a whole. The project DMA module and userspace library share a
versioned ABI; model mode uses the same renderer with RasterIX's software device.
See RASTERIX.md and ../linux/RASTERIX_DMA.md for supported effects and validation.
