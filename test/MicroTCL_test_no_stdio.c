/*
 * MicroTCL_test_no_stdio.c - Fails to build, as MICROTCL_NO_STDIO needs MICROTCL_VSNPRINTF.
 */
#define MICROTCL_NO_STDIO
#define MICROTCL_IMPLEMENTATION
#include "../MicroTCL.h"
