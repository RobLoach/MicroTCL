/*
 * MicroTCL_test_minimal.c - MicroTCL with MICROTCL_NO_FLOAT, MICROTCL_NO_STRING, MICROTCL_NO_LISTS,
 * MICROTCL_NO_FORMAT, MICROTCL_NO_SCAN, MICROTCL_NO_EXPR_FUNCTIONS and MICROTCL_NO_SOURCE, and
 * strings of at most 64 bytes.
 *
 * Checks that the core still works, and that what's left out is gone. Without floats, strtof()
 * isn't needed, so MICROTCL_STRTOF isn't defined, and stdlib.h comes only from malloc() and free().
 */
#include <stdio.h>
#include <string.h>

#define MICROTCL_NO_FLOAT
#define MICROTCL_NO_STRING
#define MICROTCL_NO_LISTS
#define MICROTCL_NO_FORMAT
#define MICROTCL_NO_SCAN
#define MICROTCL_NO_EXPR_FUNCTIONS
#define MICROTCL_NO_SOURCE
#define MICROTCL_MAX_STRING 64
#define MICROTCL_IMPLEMENTATION
#include "../MicroTCL.h"

#ifdef MICROTCL_STRTOF
#error "MICROTCL_STRTOF shouldn't be needed with MICROTCL_NO_FLOAT"
#endif

/* TCL_SetReadFile() is left out with source, so this would conflict with it if it weren't. */
static int TCL_SetReadFile;

static int tests = 0;
static int failures = 0;

static void check(TCL* tcl, const char* script, TCL_Result code, const char* expected, int line) {
    tests++;
    TCL_Result result = TCL_Eval(tcl, script);
    if (result != code || strcmp(TCL_GetResult(tcl), expected) != 0) {
        failures++;
        printf("%s:%d: %s\n    got %d \"%s\"\n    expected %d \"%s\"\n", __FILE__, line, script, result, TCL_GetResult(tcl), code, expected);
    }
}

#define EVAL(script, expected) check(tcl, (script), TCL_OK, (expected), __LINE__)
#define EVAL_ERROR(script, expected) check(tcl, (script), TCL_ERROR, (expected), __LINE__)

int main(void) {
    TCL* tcl = TCL_Init();
    TCL_SetOutput(tcl, NULL, NULL);

    // The core still works.
    EVAL("proc fact {n} {if {$n <= 1} {return 1}; expr {$n * [fact [expr {$n - 1}]]}}; fact 10", "3628800");
    EVAL("set s 0; foreach x {1 2 3} {incr s $x}; set s", "6");
    EVAL("expr {7 / 2 + -7 % 3 + 2 * 8 + (1 + 7)}", "29");
    EVAL("expr {\"abc\" < \"abd\" && 3 == 3}", "1");
    EVAL("catch {error oops} message; set message", "oops");

    // Whole numbers only.
    EVAL_ERROR("set f 1.5; expr {$f + 1}", "cannot use non-numeric string \"1.5\" as left operand of \"+\"");
    EVAL_ERROR("expr {1.5 + 1}", "invalid number in expression \"1.5 + 1\"");
    EVAL_ERROR("expr {double(1)}", "invalid command name \"tcl::mathfunc::double\"");

    // Whole numbers at the edges of an int, with none outside it.
    EVAL("expr {-2147483648 % 2}", "0");
    EVAL("expr {-2147483648 / -1}", "-2147483648");
    EVAL("expr {0xFF0000FF & 0xFF}", "255");
    EVAL("expr {0xFFFFFFFF}", "-1");
    EVAL_ERROR("expr {2147483648}", "integer value too large to represent");
    EVAL_ERROR("expr {-2147483649}", "integer value too large to represent");
    EVAL_ERROR("expr {99999999999}", "integer value too large to represent");
    EVAL_ERROR("expr {0x100000000}", "integer value too large to represent");
    EVAL_ERROR("set big 3000000000; expr {-$big}", "cannot use non-numeric string \"3000000000\" as operand of \"-\"");
    EVAL("set i 0xFFFFFFFF; incr i", "0");

    // switch and upvar work without strings or lists.
    EVAL("switch -glob abc {a* {set r 1} default {set r 2}}", "1");
    EVAL("proc inc {name} {upvar $name v; incr v}; set n 5; inc n; set n", "6");
    EVAL_ERROR("expr {sqrt(4)}", "invalid command name \"tcl::mathfunc::sqrt\"");
    EVAL("info commands se?", "set");
    EVAL("set l {m 7}; set {*}$l; set m", "7");
    EVAL("info complete {set x [}", "0");

    // No expr functions.
    EVAL_ERROR("expr {abs(-1)}", "invalid command name \"tcl::mathfunc::abs\"");
    EVAL_ERROR("expr {rand()}", "invalid command name \"tcl::mathfunc::rand\"");
    EVAL_ERROR("expr {max(1, 2)}", "invalid command name \"tcl::mathfunc::max\"");
    EVAL("expr {0 && abs(1)}", "0");

    // Strings stop growing at MICROTCL_MAX_STRING.
    EVAL("set s {}; for {set i 0} {$i < 64} {incr i} {append s x}; incr i", "65");
    EVAL_ERROR("append s x", "string too long");
    EVAL_ERROR("set t {}; while 1 {append t abcdefgh}", "string too long");
    EVAL("expr {\"1.5\" eq \"1.5\"}", "1");
    int number = 0;
    int truth = 0;
    tests++;
    failures += (TCL_ParseInt(tcl, "42", &number) == TCL_OK && number == 42) ? 0 : 1;
    tests++;
    failures += (TCL_ParseBoolean(tcl, "yes", &truth) == TCL_OK && truth == 1) ? 0 : 1;
    tests++;
    failures += (TCL_ParseBoolean(tcl, "0.5", &truth) == TCL_ERROR) ? 0 : 1;

    // No string, list or format commands.
    EVAL_ERROR("string length abc", "invalid command name \"string\"");
    EVAL_ERROR("llength {a b}", "invalid command name \"llength\"");
    EVAL_ERROR("list a b", "invalid command name \"list\"");
    EVAL_ERROR("lassign {a b} x", "invalid command name \"lassign\"");
    EVAL_ERROR("lsort {b a}", "invalid command name \"lsort\"");
    EVAL_ERROR("format %d 1", "invalid command name \"format\"");
    EVAL_ERROR("scan a %c", "invalid command name \"scan\"");
    EVAL_ERROR("source minimal.tcl", "invalid command name \"source\"");
    tests++;
    failures += TCL_SetReadFile == 0 ? 0 : 1;

    // TCL_Call() and TCL_FormatError() stay.
    const char* call[] = {"set", "called", "yes"};
    tests++;
    failures += (TCL_Call(tcl, 3, call) == TCL_OK && strcmp(TCL_GetVar(tcl, "called"), "yes") == 0) ? 0 : 1;
    char message[64];
    tests++;
    failures += (TCL_Eval(tcl, "set a 1\nnope") == TCL_ERROR && TCL_FormatError(tcl, message, sizeof(message)) > 0 && strcmp(message, "line 2: invalid command name \"nope\"") == 0) ? 0 : 1;

    // The list functions in the API stay.
    const char* items[] = {"a", "b c"};
    char* list = TCL_MergeList(2, items);
    tests++;
    failures += (list != NULL && strcmp(list, "a {b c}") == 0) ? 0 : 1;
    TCL_Free(list);

    TCL_Quit(tcl);
    printf("MicroTCL minimal: %d of %d checks passed\n", tests - failures, tests);
    return (failures == 0) ? 0 : 1;
}
