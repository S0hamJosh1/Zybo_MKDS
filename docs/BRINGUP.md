# Phase 2 entry checklist

This guide describes the intended test sequence. It does not claim the current
milestone is ready for a complete game demo.

1. Use Vivado 2024.2 with Zynq-7000 device support. Fetch dependencies and run
   `hardware/create_project.tcl` from the Tcl Console. Save any failure output.
2. Inspect the generated block design and validate it. Check the selected part
   is XC7Z010, and the board is Zybo Z7-10 rather than Arty/Z7-20.
3. Run `hardware/build.tcl`. Review utilization, timing, DRC and CDC reports.
   Do not use a timing-failed or unconstrained design as a working checkpoint.
4. Import the exported XSA into matching Vitis 2024.2. Create a standalone
   Cortex-A9 Hello World application and confirm UART at 115200 baud. A small
   GPIO application can read AXI GPIO at 0x41200000.
5. Build the Linux image from the same XSA with PetaLinux 2024.2 on its supported
   Linux host. Merge the project device-tree settings, add the DMA-proxy module,
   and configure simple-framebuffer and UIO. Exact recipes are pending.
6. Program/boot using serial logging. Run `zybo_diagnostics framebuffer /dev/fb0`
   before trying the game. Expected: a red/green top-screen gradient and a
   blue-tinted bottom-screen gradient, centered inside black borders.
7. Test controls using `zybo_diagnostics input /dev/input/eventN`. Add the GPIO
   UIO path only after checking its identity. Record the DS bitmask for each key.
8. Validate the ROM region with `scripts/check_rom.py`. The current executable
   will not load the supplied USA dump. Do not rename/edit its header to bypass
   this requirement.
9. After the ARM game build and ROM compatibility are resolved, run the software
   backend and collect frame-time logs. FPGA game rendering is a later checkpoint.

Keep the full error log, the source revision, tool version, and hardware reports
with each test. Never describe successful compilation as a successful board run.
