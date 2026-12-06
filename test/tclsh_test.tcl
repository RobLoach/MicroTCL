# Run by tclsh in the tests, with the arguments "a b c".
proc greet {name} {
    return "Hello, $name!"
}
puts [greet $argv0]
puts "$argc: [join $argv ,]"
foreach n {1 2 3} {
    puts -nonewline $n
}
puts ""
exit 3
puts "not reached"
