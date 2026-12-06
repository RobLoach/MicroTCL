# Reads stdin with gets, run by tclsh with the input piped to it.
puts "interactive: $tcl_interactive"
while {[gets stdin line] >= 0} {
    puts "> $line"
}
puts done
