# Hardware results

[Project overview](../README.md) · [Documentation](README.md)

These figures describe the **December 9, 2026 diagnostic/ILA build** for the
**Digilent Zybo Z7-10, XC7Z010-1CLG400**, implemented with **Vivado 2024.2**.
This is the earlier bitstream restored to the SD card on December 10.
It is not the later W-fog v2 implementation.

## Build identity

| Item | Value |
| --- | --- |
| Local project | `build/vivado_perf_ila_v2/mario_zybo.xpr` |
| Implementation checkpoint | `build/vivado_perf_ila_v2/mario_zybo.runs/impl_1/system_wrapper_routed.dcp` |
| Exported bitstream | `artifacts/hardware_perf_ila/mario_zybo.bit` |
| Logic clock | 100 MHz |
| Instrumentation | Performance ILA and debug hub included |
| Final board software | Minimap/VRAM-remapping and automatic input-recovery fixes retained after rollback |

SHA-256 identifiers:

```text
Bitstream
0778447b44c3d1fa21a5c0be00ae7ce0d5f32946c97c17001c75a963778ca8e9

Routed checkpoint
6cf99f664c913e47330a85bfa7d4378d7979150e32dda64341ad5b10c9ec9ac3

Restored BOOT.BIN
d40504f83ed5214cbeb1c210b0b1a204af75cd69de587bddd5d7f5fd3cd3b5b8
```

The generated implementation bitstream and the exported bitstream were checked
byte-for-byte. The boot-container hash was verified after rollback and again
from the mounted boot partition on the board. Two subsequent hardware smoke
runs and the retained Mansion scene comparison passed. See the
[rollback record](BOARD_TEST_20261209.md#user-requested-rollback-to-previous-bitstream).

These generated build files are local artifacts and are not distributed by this
repository. Current sources include later experiments; rebuilding them does not
claim to reproduce the above hashes.

## Post-route utilization

| Resource | Used | Available | Utilization |
| --- | ---: | ---: | ---: |
| LUT | 15,217 | 17,600 | 86.46% |
| LUT memory | 1,067 | 6,000 | 17.78% |
| Registers | 18,917 | 35,200 | 53.74% |
| BRAM tiles | 19.5 | 60 | 32.50% |
| DSP | 12 | 80 | 15.00% |
| Bonded I/O | 25 | 100 | 25.00% |
| MMCM | 1 | 2 | 50.00% |

LUT memory is a subset of total LUT usage, not an additional 1,067 LUTs.
All 4,400 slices contain some logic; that does not mean all LUT/register capacity
inside every slice is occupied. The viewer combines MMCM and PLL availability;
Vivado's screenshot lists MMCM separately.

Source: `artifacts/hardware_perf_ila/utilization.rpt` (routed). The earlier
placement report has a slightly different LUT count and is not used here.

## Timing and checks

| Check | Saved result |
| --- | ---: |
| Worst setup slack | +0.109 ns |
| Worst hold slack | +0.021 ns |
| Setup total negative slack | 0.000 ns |
| Hold total negative slack | 0.000 ns |
| Failing setup/hold endpoints | 0 / 0 |
| Worst pulse-width slack | +3.000 ns |

Routed bus-skew checks passed. The exported DRC report records zero errors,
and the CDC report records zero unsafe/unknown endpoints. Methodology warnings,
including TIMING-4 and TIMING-27 concerning the clock wizard's internal primary
clock definition, remain. Positive reported timing slack does not resolve those
warnings. The [diagnostic build handoff](VIVADO_PERFORMANCE_HANDOFF.md#completed-diagnostic-build)
records their scope.

## Power estimate

| Item | Saved estimate |
| --- | ---: |
| Total on-chip power | 2.006 W |
| Dynamic | 1.874 W |
| Device static | 0.132 W |
| PS7 dynamic contribution | 1.409 W |
| Estimated junction temperature | 48.1 °C |
| Assumed ambient temperature | 25.0 °C |
| Confidence | Low |

No simulation activity file was supplied. These are Vivado estimates under the
saved report's activity and environmental assumptions, not measured board power
or measured temperatures. The screenshot is retained with the confidence label.

Source: `build/vivado_perf_ila_v2/mario_zybo.runs/impl_1/system_wrapper_power_routed.rpt`.

## Figures

The block diagram, power UI, and utilization screenshots were captured directly
by the project owner in Vivado and copied unchanged into the repository.

| Figure | Source |
| --- | --- |
| [Block diagram](images/diagnostic-build/block-design.png) | Vivado IP Integrator, `system` block design |
| [Power summary](images/diagnostic-build/vivado-power-summary.png) | Saved routed power report, including confidence and assumptions |
| [Utilization summary](images/diagnostic-build/vivado-utilization-summary.png) | Vivado post-route resource table and bar chart |
| [Implementation](images/diagnostic-build/placement.png) · [SVG](images/diagnostic-build/placement.svg) | `fpga-design-implview` export of the routed checkpoint |
| [Routing usage](images/diagnostic-build/placement_routing.png) | Optional viewer export showing interconnect tile usage |

The implementation renderer is
[`rardino/fpga-design-implview`](https://github.com/rardino/fpga-design-implview),
version **0.3.1**, revision `c7243241557ae930ca26944d67ca2255fa38ec49`, MIT licensed.
Its exporter read the saved checkpoint in Vivado batch mode; no synthesis,
placement, or routing was rerun. Display labels were shortened for readability.
The image follows Vivado's tile grid, not physical die dimensions. A site's color
represents the dominant cell group placed there. The optional routing view shows
tile usage, not individual net wires.

The viewer timestamp is the **December 10 export time**, not the December 9 build
completion time. The custom replotted power/utilization charts are not used in
the README; its report figures are the original Vivado screenshots.
