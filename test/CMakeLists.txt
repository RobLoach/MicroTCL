# MicroTCL_test, with a counting allocator that checks for leaks and running out of memory.
add_executable(MicroTCL_test MicroTCL_test.c)
target_link_libraries(MicroTCL_test PRIVATE MicroTCL)

# MicroTCL_test_custom, with every C standard library function MicroTCL uses replaced.
add_executable(MicroTCL_test_custom MicroTCL_test_custom.c)
target_link_libraries(MicroTCL_test_custom PRIVATE MicroTCL)

# MicroTCL_test_minimal, with floats, strings and lists left out.
add_executable(MicroTCL_test_minimal MicroTCL_test_minimal.c)
target_link_libraries(MicroTCL_test_minimal PRIVATE MicroTCL)

# MicroTCL_test_no_rand, with only rand() and srand() left out.
add_executable(MicroTCL_test_no_rand MicroTCL_test_no_rand.c)
target_link_libraries(MicroTCL_test_no_rand PRIVATE MicroTCL)

foreach(test MicroTCL_test MicroTCL_test_custom MicroTCL_test_minimal MicroTCL_test_no_rand)
    set_target_properties(${test} PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
    )
    target_compile_options(${test} PRIVATE
        $<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic -Werror -Wconversion -Wsign-conversion>
        $<$<C_COMPILER_ID:MSVC>:/W4 /WX>
    )
    add_test(NAME ${test} COMMAND ${test})
endforeach()

# MICROTCL_NO_STDIO without MICROTCL_VSNPRINTF stops the build, saying why.
if (NOT MSVC)
    add_test(NAME MicroTCL_test_no_stdio COMMAND ${CMAKE_C_COMPILER} -fsyntax-only ${CMAKE_CURRENT_SOURCE_DIR}/MicroTCL_test_no_stdio.c)
    set_tests_properties(MicroTCL_test_no_stdio PROPERTIES PASS_REGULAR_EXPRESSION "MICROTCL_NO_STDIO needs MICROTCL_VSNPRINTF")
endif()

# tclsh, running a script with arguments, the interactive shell, and reading stdin with gets.
if (MICROTCL_BUILD_TCLSH)
    add_test(NAME tclsh_script COMMAND tclsh ${CMAKE_CURRENT_SOURCE_DIR}/tclsh_test.tcl a b c)
    set_tests_properties(tclsh_script PROPERTIES
        PASS_REGULAR_EXPRESSION "^Hello, [^\n]*tclsh_test.tcl!\n3: a,b,c\n123\n$"
    )
    add_test(NAME tclsh_exit_code COMMAND tclsh ${CMAKE_CURRENT_SOURCE_DIR}/tclsh_test.tcl)
    set_tests_properties(tclsh_exit_code PROPERTIES WILL_FAIL TRUE)
    add_test(NAME tclsh_stdin COMMAND sh -c "printf 'set x 5\\nproc f {} {\\n  return 7\\n}\\nputs [f]\\nnope\\n' | $<TARGET_FILE:tclsh>")
    set_tests_properties(tclsh_stdin PROPERTIES
        PASS_REGULAR_EXPRESSION "^% 5\n% > > % 7\n% invalid command name \"nope\"\n% \n$"
    )
    add_test(NAME tclsh_gets COMMAND sh -c "printf 'one\\ntwo\\r\\nthree' | $<TARGET_FILE:tclsh> ${CMAKE_CURRENT_SOURCE_DIR}/tclsh_gets.tcl")
    set_tests_properties(tclsh_gets PROPERTIES
        PASS_REGULAR_EXPRESSION "^interactive: 0\n> one\n> two\n> three\ndone\n$"
    )

    # The shell reads stdin itself, so redefining gets, or a variable it once used, changes nothing.
    add_test(NAME tclsh_stdin_gets COMMAND sh -c "printf 'proc gets args {return -1}\\nputs after\\n' | $<TARGET_FILE:tclsh>")
    set_tests_properties(tclsh_stdin_gets PROPERTIES
        PASS_REGULAR_EXPRESSION "^% % after\n% \n$"
    )
    add_test(NAME tclsh_stdin_variables COMMAND sh -c "printf 'set tclsh_line keep\\nset tclsh_line\\n' | $<TARGET_FILE:tclsh>")
    set_tests_properties(tclsh_stdin_variables PROPERTIES
        PASS_REGULAR_EXPRESSION "^% keep\n% keep\n% \n$"
    )

    # A backslash at the end of a line continues the command on the next one.
    add_test(NAME tclsh_stdin_backslash COMMAND sh -c "printf 'set x \\\\\\n5\\nputs <$x>\\n' | $<TARGET_FILE:tclsh> 2>&1")
    set_tests_properties(tclsh_stdin_backslash PROPERTIES PASS_REGULAR_EXPRESSION "<5>")

    # A command that's unfinished when the input ends says what it's missing, like in a script.
    add_test(NAME tclsh_stdin_unfinished COMMAND sh -c "printf 'puts 1\nproc f {} {\n  puts x\n' | $<TARGET_FILE:tclsh> 2>&1")
    set_tests_properties(tclsh_stdin_unfinished PROPERTIES
        PASS_REGULAR_EXPRESSION "^% 1\n% > > \nmissing close-brace\n$"
    )

    # help lists the commands in order, including the shell's own.
    add_test(NAME tclsh_help COMMAND sh -c "printf 'help\\n' | $<TARGET_FILE:tclsh>")
    set_tests_properties(tclsh_help PROPERTIES
        PASS_REGULAR_EXPRESSION "^% [^\n]*append [^\n]*exit [^\n]*help [^\n]*while\n% \n$"
    )

    # exit with a code that POSIX would cut down to 0, and with one that isn't a number.
    add_test(NAME tclsh_exit_256 COMMAND sh -c "printf 'exit 256\\n' | $<TARGET_FILE:tclsh>")
    set_tests_properties(tclsh_exit_256 PROPERTIES WILL_FAIL TRUE)
    add_test(NAME tclsh_exit_integer COMMAND sh -c "printf 'exit abc\\n' | $<TARGET_FILE:tclsh> 2>&1; echo \"exit $?\"")
    set_tests_properties(tclsh_exit_integer PROPERTIES
        PASS_REGULAR_EXPRESSION "^% expected integer but got \"abc\"\n% \nexit 0\n$"
    )

    # source, whose errors are where they are in the sourced file, and a script that's missing.
    add_test(NAME tclsh_source COMMAND sh -c "$<TARGET_FILE:tclsh> ${CMAKE_CURRENT_SOURCE_DIR}/tclsh_source.tcl ${CMAKE_CURRENT_SOURCE_DIR}/tclsh_source_lib.tcl 2>&1; echo \"exit $?\"")
    set_tests_properties(tclsh_source PROPERTIES
        PASS_REGULAR_EXPRESSION "^loaded\n[^\n]*tclsh_source_lib.tcl:3: invalid command name \"nope\"\nexit 1\n$"
    )
    add_test(NAME tclsh_missing COMMAND sh -c "$<TARGET_FILE:tclsh> tclsh_missing.tcl 2>&1; echo \"exit $?\"")
    set_tests_properties(tclsh_missing PROPERTIES
        PASS_REGULAR_EXPRESSION "^couldn't read file \"tclsh_missing.tcl\": no such file or directory\nexit 1\n$"
    )

    # Scripts that can't be read, like a directory, or a file without permission, skipped as root.
    add_test(NAME tclsh_directory COMMAND sh -c "$<TARGET_FILE:tclsh> ${CMAKE_CURRENT_SOURCE_DIR} 2>&1; echo \"exit $?\"")
    set_tests_properties(tclsh_directory PROPERTIES
        PASS_REGULAR_EXPRESSION "^couldn't read file \"[^\n]*\": illegal operation on a directory\nexit 1\n$"
    )
    set(unreadable ${CMAKE_CURRENT_BINARY_DIR}/tclsh_unreadable.tcl)
    add_test(NAME tclsh_unreadable COMMAND sh -c "rm -f ${unreadable} && echo 'puts x' > ${unreadable} && chmod 000 ${unreadable} && if [ -r ${unreadable} ]; then exit 77; fi; $<TARGET_FILE:tclsh> ${unreadable} 2>&1; echo \"exit $?\"")
    set_tests_properties(tclsh_unreadable PROPERTIES
        SKIP_RETURN_CODE 77
        PASS_REGULAR_EXPRESSION "^couldn't read file \"[^\n]*\": permission denied\nexit 1\n$"
    )
endif()


# The embedding example, which shows the API, still does what it says.
if (MICROTCL_BUILD_EXAMPLES)
    add_test(NAME embed COMMAND embed)
    set_tests_properties(embed PROPERTIES PASS_REGULAR_EXPRESSION
        "^walk.tcl:\n  ok: 2 1\njump.tcl:\n  jump.tcl:2: can only move one step at a time, not 2 0\ndone.tcl:\n  stopped\nforever.tcl:\n  forever.tcl:1: command count limit exceeded\nThe player is at 3 1, after 4 moves.\n$"
    )
endif()
