# MicroTCL_test, with a counting allocator that checks for leaks and running out of memory.
add_executable(MicroTCL_test MicroTCL_test.c)
target_link_libraries(MicroTCL_test PRIVATE MicroTCL)

# MicroTCL_test_custom, with every C standard library function MicroTCL uses replaced.
add_executable(MicroTCL_test_custom MicroTCL_test_custom.c)
target_link_libraries(MicroTCL_test_custom PRIVATE MicroTCL)

foreach(test MicroTCL_test MicroTCL_test_custom)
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
