# Run after create_project.tcl, or in batch with -source hardware/build.tcl.
set root [file normalize [file join [file dirname [info script]] ..]]
if {![llength [get_projects -quiet]]} {
    open_project [file join $root build vivado mario_zybo.xpr]
}
if {[get_property top [get_filesets sources_1]] ne "system_wrapper" ||
    ![llength [get_files -quiet */system_wrapper.v]]} {
    error "Incomplete Mario project: system_wrapper must exist and be the synthesis top. Recreate the project before building."
}
launch_runs synth_1 -jobs 4
wait_on_run synth_1
if {[get_property PROGRESS [get_runs synth_1]] ne "100%"} {error "Synthesis failed; inspect run log."}
launch_runs impl_1 -to_step route_design -jobs 4
wait_on_run impl_1
if {[get_property PROGRESS [get_runs impl_1]] ne "100%"} {error "Implementation failed; inspect run log."}
open_run impl_1
set out [file join $root artifacts hardware]
file mkdir $out
report_utilization -file [file join $out utilization.rpt]
report_timing_summary -max_paths 20 -file [file join $out timing.rpt]
report_drc -file [file join $out drc.rpt]
report_cdc -file [file join $out cdc.rpt]
set setup [get_timing_paths -delay_type max -max_paths 1]
set hold [get_timing_paths -delay_type min -max_paths 1]
foreach paths [list $setup $hold] {
    if {![llength $paths]} {error "Missing timing paths; cannot declare timing closure."}
    if {[get_property SLACK [lindex $paths 0]] < 0} {error "Timing failed. Reports saved; no bootable artifact exported."}
}
set run_bit [file join [get_property DIRECTORY [get_runs impl_1]] [get_property top [get_filesets sources_1]].bit]
write_bitstream -force $run_bit
file copy -force $run_bit [file join $out mario_zybo.bit]
write_hw_platform -fixed -include_bit -force -file [file join $out mario_zybo.xsa]
puts "Bitstream and XSA saved to $out. Physical board verification is still required."
