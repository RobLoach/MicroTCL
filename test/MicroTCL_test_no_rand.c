/*
 * MicroTCL_test_no_rand.c - MicroTCL with MICROTCL_NO_RAND, which leaves out rand() and srand(), and
 * keeps the other expr functions.
 */
#include <stdio.h>
#include <string.h>

#define MICROTCL_NO_RAND
#define MICROTCL_IMPLEMENTATION
#include "../MicroTCL.h"

#if defined(MICROTCL_RAND) || defined(MICROTCL_SRAND) || defined(MICROTCL_SEED)
#error "The random number macros shouldn't be needed with MICROTCL_NO_RAND"
#endif

static int check(TCL* tcl, const char* script, TCL_Result code, const char* expected) {
    if (TCL_Eval(tcl, script) == code && strcmp(TCL_GetResult(tcl), expected) == 0) {
        return 0;
    }
    printf("%s\n    got \"%s\"\n    expected \"%s\"\n", script, TCL_GetResult(tcl), expected);
    return 1;
}

int main(void) {
    TCL* tcl = TCL_Init();
    int failures = check(tcl, "expr {rand()}", TCL_ERROR, "invalid command name \"tcl::mathfunc::rand\"");
    failures += check(tcl, "expr {srand(1)}", TCL_ERROR, "invalid command name \"tcl::mathfunc::srand\"");
    failures += check(tcl, "expr {double(abs(-2)) + sqrt(4)}", TCL_OK, "4.0");
    TCL_Quit(tcl);
    return failures;
}
