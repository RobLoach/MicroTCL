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

include(GNUInstallDirs)

# MicroTCL, as MicroTCL::MicroTCL, the same whether it's from find_package() or FetchContent.
add_library(MicroTCL INTERFACE)
add_library(MicroTCL::MicroTCL ALIAS MicroTCL)
# The expr math functions, like sqrt(), are in a library of their own on some systems.
if (UNIX)
    target_link_libraries(MicroTCL INTERFACE m)
endif()
target_include_directories(MicroTCL INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

# Options
if ("${CMAKE_SOURCE_DIR}" STREQUAL "${CMAKE_CURRENT_SOURCE_DIR}")
    set(MICROTCL_IS_MAIN TRUE)
else()
    set(MICROTCL_IS_MAIN FALSE)
endif()
option(MICROTCL_BUILD_TESTS "Build the MicroTCL test suite" ${MICROTCL_IS_MAIN})
option(MICROTCL_BUILD_TCLSH "Build tclsh, a shell for MicroTCL" ${MICROTCL_IS_MAIN})
option(MICROTCL_BUILD_EXAMPLES "Build the examples" ${MICROTCL_IS_MAIN})
option(MICROTCL_INSTALL "Install MicroTCL.h and its CMake package" ${MICROTCL_IS_MAIN})

# tclsh
if (MICROTCL_BUILD_TCLSH)
    add_executable(tclsh bin/tclsh.c)
    target_link_libraries(tclsh PRIVATE MicroTCL)
    set_target_properties(tclsh PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
    )
endif()

# Examples
if (MICROTCL_BUILD_EXAMPLES)
    add_executable(embed examples/embed.c)
    target_link_libraries(embed PRIVATE MicroTCL::MicroTCL)
    set_target_properties(embed PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
    )
endif()

# Tests
if (MICROTCL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(test)
endif()

# Install, for find_package(MicroTCL) and MicroTCL::MicroTCL.
if (MICROTCL_INSTALL)
    include(CMakePackageConfigHelpers)
    set(MICROTCL_INSTALL_CMAKEDIR "${CMAKE_INSTALL_DATADIR}/MicroTCL/cmake")
    install(TARGETS MicroTCL EXPORT MicroTCLTargets)
    install(FILES MicroTCL.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(EXPORT MicroTCLTargets
        FILE MicroTCLTargets.cmake
        NAMESPACE MicroTCL::
        DESTINATION ${MICROTCL_INSTALL_CMAKEDIR}
    )
    configure_package_config_file(cmake/MicroTCLConfig.cmake.in
        "${CMAKE_CURRENT_BINARY_DIR}/MicroTCLConfig.cmake"
        INSTALL_DESTINATION ${MICROTCL_INSTALL_CMAKEDIR}
    )
    # A header-only library works with any compiler, so it isn't tied to this one's architecture.
    write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/MicroTCLConfigVersion.cmake"
        COMPATIBILITY SameMinorVersion
        ARCH_INDEPENDENT
    )
    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/MicroTCLConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/MicroTCLConfigVersion.cmake"
        DESTINATION ${MICROTCL_INSTALL_CMAKEDIR}
    )
endif()
