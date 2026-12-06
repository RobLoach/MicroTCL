# Reads stdin with gets, run by tclsh with the input piped to it.
while {[gets stdin line] >= 0} {
    puts "> $line"
}
puts done
