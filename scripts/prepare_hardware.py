"""Adapt the pinned upstream display wrapper and official board constraints."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]

def main():
    src = (ROOT / "third_party/RasterIX/rtl/Display/Dvi.v").read_text()
    replacements = {
        "module Dvi #(": "module ZyboDvi #(\n    parameter VIDEO_WIDTH = 640,\n    parameter VIDEO_HEIGHT = 480,",
        "    FB_ADDR_DEFAULT =": "    parameter FB_ADDR_DEFAULT =",
        ".VIDEO_WIDTH(1024)": ".VIDEO_WIDTH(VIDEO_WIDTH)",
        ".VIDEO_HEIGHT(600)": ".VIDEO_HEIGHT(VIDEO_HEIGHT)",
    }
    for old, new in replacements.items():
        if src.count(old) != 1:
            raise SystemExit(f"Unexpected upstream Dvi.v: {old}")
        src = src.replace(old, new)
    # Upstream's unused logic-clock port is retained for interface compatibility.
    # FrameSwapCdc now handles crossing before swap/address reach this module.
    src = "// Generated from pinned RasterIX Dvi.v by scripts/prepare_hardware.py.\n// Swap/address inputs are already synchronized by FrameSwapCdc.\n" + src
    src = "\n".join(line.rstrip() for line in src.splitlines()) + "\n"
    (ROOT / "hardware/rtl/ZyboDvi.v").write_text(src, newline="\n")
    master = (ROOT / "third_party/digilent-xdc/Zybo-Z7-Master.xdc").read_text()
    mapping = {
        "hdmi_tx_clk_n": "hdmi_tx_clk_n[0]", "hdmi_tx_clk_p": "hdmi_tx_clk_p[0]",
        "eth_rst_b": "eth_rst_b",
    }
    for i, channel in enumerate("bgr"):
        for polarity in "np":
            mapping[f"hdmi_tx_{polarity}[{i}]"] = f"hdmi_tx_{channel}_{polarity}[0]"
    for i in range(4):
        mapping[f"led[{i}]"] = f"led{i}"
        mapping[f"btn[{i}]"] = f"controls[{8+i}]"
    for i in range(8):
        mapping[f"ja[{i}]"] = f"controls[{i}]"
    lines = ["# Derived from Digilent Zybo-Z7-Master.xdc; pinned revision in dependencies.lock.json.",
             "# JA inputs: active-low switches to GND. Board buttons: active-high."]
    found = set()
    for line in master.splitlines():
        match = re.match(r"#(set_property.*\[get_ports\s+\{\s*(\S+)\s*\}\])", line)
        if match and match[2] in mapping:
            command = match[1].replace(match[2], mapping[match[2]])
            if match[2].startswith("ja["):
                command = command.replace("IOSTANDARD LVCMOS33", "IOSTANDARD LVCMOS33 PULLUP true")
            lines.append(command)
            found.add(match[2])
    if found != set(mapping):
        raise SystemExit(f"Missing official board pins: {set(mapping)-found}")
    lines += [
        "# Button inputs pass through a two-flop synchronizer; debounce is in software.",
        "set_false_path -from [get_ports {controls[*]}] -to [get_cells -hier -filter {NAME =~ *inputs_sync*stage1_reg*}]",
        "# Bundled-data CDC: payload is held until ack; keep its delay below two pixel clocks.",
        "set_max_delay -datapath_only 20.0 -from [get_cells -hier -filter {NAME =~ *swap_cdc*payload_reg*}] -to [get_cells -hier -filter {NAME =~ *swap_cdc*dst_address_reg* || NAME =~ *swap_cdc*dst_vsync_reg*}]",
    ]
    (ROOT / "hardware/zybo_z7_10.xdc").write_text("\n".join(lines) + "\n", newline="\n")
    print("Prepared ZyboDvi.v and official Zybo pin constraints")

if __name__ == "__main__":
    main()
