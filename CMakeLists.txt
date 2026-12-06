cmake_minimum_required(VERSION 3.16)

# Parse the version out of MicroTCL.h so the header is the single source of truth.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/MicroTCL.h" MICROTCL_VERSION_MAJOR_LINE REGEX "^#define[ \t]+MICROTCL_MAJOR_VERSION[ \t]+[0-9]+$")
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/MicroTCL.h" MICROTCL_VERSION_MINOR_LINE REGEX "^#define[ \t]+MICROTCL_MINOR_VERSION[ \t]+[0-9]+$")
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/MicroTCL.h" MICROTCL_VERSION_MICRO_LINE REGEX "^#define[ \t]+MICROTCL_MICRO_VERSION[ \t]+[0-9]+$")
string(REGEX REPLACE "^#define[ \t]+MICROTCL_MAJOR_VERSION[ \t]+([0-9]+)$" "\\1" MICROTCL_VERSION_MAJOR "${MICROTCL_VERSION_MAJOR_LINE}")
string(REGEX REPLACE "^#define[ \t]+MICROTCL_MINOR_VERSION[ \t]+([0-9]+)$" "\\1" MICROTCL_VERSION_MINOR "${MICROTCL_VERSION_MINOR_LINE}")
string(REGEX REPLACE "^#define[ \t]+MICROTCL_MICRO_VERSION[ \t]+([0-9]+)$" "\\1" MICROTCL_VERSION_MICRO "${MICROTCL_VERSION_MICRO_LINE}")
set(MICROTCL_VERSION "${MICROTCL_VERSION_MAJOR}.${MICROTCL_VERSION_MINOR}.${MICROTCL_VERSION_MICRO}")
unset(MICROTCL_VERSION_MAJOR_LINE)
unset(MICROTCL_VERSION_MINOR_LINE)
unset(MICROTCL_VERSION_MICRO_LINE)

project(MicroTCL
    VERSION ${MICROTCL_VERSION}
    LANGUAGES C
)

# MicroTCL
add_library(MicroTCL INTERFACE)
target_include_directories(MicroTCL INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})

# Options
if ("${CMAKE_SOURCE_DIR}" STREQUAL "${CMAKE_CURRENT_SOURCE_DIR}")
    set(MICROTCL_IS_MAIN TRUE)
else()
    set(MICROTCL_IS_MAIN FALSE)
endif()
option(MICROTCL_BUILD_TESTS "Build the MicroTCL test suite" ${MICROTCL_IS_MAIN})
option(MICROTCL_BUILD_TCLSH "Build tclsh, a shell for MicroTCL" ${MICROTCL_IS_MAIN})

# tclsh
if (MICROTCL_BUILD_TCLSH)
    add_executable(tclsh bin/tclsh.c)
    target_link_libraries(tclsh PRIVATE MicroTCL)
    set_target_properties(tclsh PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
    )
endif()

# Tests
if (MICROTCL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(test)
endif()
