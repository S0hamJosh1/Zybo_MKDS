# Syntax completeness only. This is NOT a Vivado block-design validation.
set root [file normalize [file join [file dirname [info script]] ..]]
foreach path [glob [file join $root hardware *.tcl]] {
    set f [open $path r]
    set data [read $f]
    close $f
    if {![info complete $data]} {error "Incomplete Tcl: $path"}
    puts "Tcl syntax complete: [file tail $path]"
}
puts "Vivado command semantics and IP connectivity remain unverified."
