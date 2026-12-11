# Sources the file given as the argument, which returns early, then calls a procedure from it that fails.
puts [source [lindex $argv 0]]
fails
