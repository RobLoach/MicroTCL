# MicroTCL_test, with a counting allocator that checks for leaks and running out of memory.
add_executable(MicroTCL_test MicroTCL_test.c)
target_link_libraries(MicroTCL_test PRIVATE MicroTCL)

# MicroTCL_test_custom, with every C standard library function MicroTCL uses replaced.
add_executable(MicroTCL_test_custom MicroTCL_test_custom.c)
target_link_libraries(MicroTCL_test_custom PRIVATE MicroTCL)

# MicroTCL_test_minimal, with floats, strings and lists left out.
add_executable(MicroTCL_test_minimal MicroTCL_test_minimal.c)
target_link_libraries(MicroTCL_test_minimal PRIVATE MicroTCL)

# tclsh_test, for how tclsh knows when a command is complete.
add_executable(tclsh_test tclsh_test.c)
target_link_libraries(tclsh_test PRIVATE MicroTCL)

foreach(test MicroTCL_test MicroTCL_test_custom MicroTCL_test_minimal tclsh_test)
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
endif()

