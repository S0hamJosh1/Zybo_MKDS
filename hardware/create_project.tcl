# Recreate the entire project from sources. Run with Vivado 2024.2.
# GUI: source {C:/path/to/MarioDS_FPGA/hardware/create_project.tcl}
# Batch: vivado -mode batch -source hardware/create_project.tcl
set root [file normalize [file join [file dirname [info script]] ..]]
source [file join $root hardware config.tcl]
if {[version -short] ne $cfg(vivado)} {
    error "This project targets Vivado $cfg(vivado); found [version -short]. Use that release first."
}
if {[llength [get_projects -quiet]]} {
    error "Close the current Vivado project before running create_project.tcl."
}
set out [file join $root build vivado]
if {[file exists [file join $out mario_zybo.xpr]]} {
    error "Project already exists: $out/mario_zybo.xpr. Open it, or choose a fresh output directory."
}
set board_repo [file join $root third_party vivado-boards new board_files]
if {![file exists $board_repo]} {error "Run python scripts/fetch_dependencies.py first."}
set_param board.repoPaths [list $board_repo]
create_project mario_zybo $out -part $cfg(part)
set boards [get_board_parts -quiet digilentinc.com:zybo-z7-10:part0:*]
if {![llength $boards]} {error "Digilent Zybo Z7-10 board definition was not loaded."}
set_property board_part [lindex [lsort -dictionary $boards] end] [current_project]
set_property target_language Verilog [current_project]
set_property simulator_language Mixed [current_project]
set rix [file join $root third_party RasterIX rtl]
if {![file exists [file join $root build prepared RasterIX rtl RasterIX RasterIXCoreEF.v]]} {
    error "Run python scripts/prepare_rasterix.py first; the DS RGBA hardware patches are required."
}
# Preserve the reviewed upstream source list; resolve each path relative to its original synth directory.
set fh [open [file join $rix top Xilinx ArtyZ7-20 build.tcl] r]
set upstream [read $fh]
close $fh
foreach line [split $upstream \n] {
    if {[regexp {^read_verilog\s+(\S+)} $line -> path]} {
        set src [file normalize [file join $rix top Xilinx ArtyZ7-20 synth $path]]
        if {![file exists $src]} {error "Missing RTL source: $src"}
        if {[file tail $src] eq "Dvi.v"} {continue}
        if {[file dirname $src] eq [file join $rix RasterIX]} {
            set src [file join $root build prepared RasterIX rtl RasterIX [file tail $src]]
            if {![file exists $src]} {error "Missing prepared source: $src. Run scripts/prepare_rasterix.py again."}
        }
        add_files -norecurse $src
    }
}
add_files -norecurse [glob [file join $root hardware rtl *.v]]
set_property include_dirs [list [file join $root build prepared RasterIX rtl RasterIX] [file join $rix RasterIX] [file join $rix 3rdParty core_dvi_framebuffer src_v]] [current_fileset]
add_files -fileset constrs_1 -norecurse [file join $root hardware zybo_z7_10.xdc]
update_compile_order -fileset sources_1
source [file join $root hardware block_design.tcl]
validate_bd_design
save_bd_design
set bd [get_files */system.bd]
generate_target all $bd
set wrapper [make_wrapper -files $bd -top]
add_files -norecurse $wrapper
set_property top system_wrapper [current_fileset]
update_compile_order -fileset sources_1
puts "Created $out/mario_zybo.xpr. Inspect the block design, then run hardware/build.tcl."
