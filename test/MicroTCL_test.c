/*
 * MicroTCL_test.c - Tests for MicroTCL.h
 *
 * Builds with the project's CMake, or:
 *   cc -std=c99 MicroTCL_test.c -o MicroTCL_test
 *
 * Memory goes through a counting allocator, set with MICROTCL_MALLOC and friends, which checks
 * for leaks and can fail on purpose to check that running out of memory is handled.
 */
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <string.h>

/* The counting allocator. */
static long test_allocations = 0;
static long test_allocations_made = 0;
static long test_fail_after = -1;

static void* test_malloc(size_t size) {
    if (test_fail_after >= 0 && test_allocations_made >= test_fail_after) {
        return NULL;
    }
    test_allocations_made++;
    void* memory = malloc(size);
    if (memory != NULL) {
        test_allocations++;
    }
    return memory;
}

static void test_free(void* memory) {
    if (memory != NULL) {
        test_allocations--;
    }
    free(memory);
}

static void* test_realloc(void* memory, size_t size) {
    if (test_fail_after >= 0 && test_allocations_made >= test_fail_after) {
        return NULL;
    }
    test_allocations_made++;
    void* grown = realloc(memory, size);
    if (grown != NULL && memory == NULL) {
        test_allocations++;
    }
    return grown;
}

/* What rand() starts from. */
static int test_seed = 0;

#define MICROTCL_SEED test_seed
#define MICROTCL_MALLOC(size) test_malloc(size)
#define MICROTCL_FREE(memory) test_free(memory)
#define MICROTCL_REALLOC(memory, size) test_realloc((memory), (size))
#define MICROTCL_IMPLEMENTATION
#include "../MicroTCL.h"

static int tests = 0;
static int failures = 0;

#define CHECK(condition)                                                    \
    do {                                                                    \
        tests++;                                                            \
        if (!(condition)) {                                                 \
            failures++;                                                     \
            printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
        }                                                                   \
    } while (0)

/* Evaluates a script, checking its result code and value. */
static void test_eval(TCL* tcl, const char* script, TCL_Result code, const char* expected, int line) {
    tests++;
    TCL_Result result = TCL_Eval(tcl, script);
    const char* actual = TCL_GetResult(tcl);
    if (result != code || strcmp(actual, expected) != 0) {
        failures++;
        printf("%s:%d: %s\n    got %d \"%s\"\n    expected %d \"%s\"\n", __FILE__, line, script, result, actual, code, expected);
    }
}

#define EVAL(script, expected) test_eval(tcl, (script), TCL_OK, (expected), __LINE__)
#define EVAL_ERROR(script, expected) test_eval(tcl, (script), TCL_ERROR, (expected), __LINE__)

/* Collects what puts outputs. */
static char output[1024];

static void test_output(TCL* tcl, const char* text, size_t length, void* userdata) {
    (void)tcl;
    (void)userdata;
    size_t used = strlen(output);
    if (used + length < sizeof(output)) {
        memcpy(output + used, text, length);
        output[used + length] = '\0';
    }
}

/* Gives gets the lines of a string, at most size bytes of a line at a time. */
static size_t test_input(TCL* tcl, char* buffer, size_t size, void* userdata) {
    (void)tcl;
    const char** text = (const char**)userdata;
    size_t length = 0;
    while (length < size && (*text)[length] != '\0') {
        if ((*text)[length++] == '\n') {
            break;
        }
    }
    memcpy(buffer, *text, length);
    *text += length;
    return length;
}

static int deleted = 0;

static void test_delete(void* userdata) {
    deleted += *(int*)userdata;
}

static TCL_Result test_hello(TCL* tcl, int argc, const char* argv[], void* userdata) {
    if (argc != 2) {
        return TCL_Error(tcl, "wrong # args: should be \"%s name\"", argv[0]);
    }
    return TCL_SetResultFormat(tcl, "Hello, %s! (%d)", argv[1], *(int*)userdata);
}

static void test_parsing(TCL* tcl) {
    EVAL("set x 5", "5");
    EVAL("set x", "5");
    EVAL("set y \"x is $x\"", "x is 5");
    EVAL("set y {x is $x}", "x is $x");
    EVAL("set y ${x}0", "50");
    EVAL("set y $x$x", "55");
    EVAL("set y a$", "a$");
    EVAL("set y {a {b c} d}", "a {b c} d");
    EVAL("set y [set x]", "5");
    EVAL("set y [string length [set y abc]]", "3");
    EVAL("set y \"[set x][set x]\"", "55");
    EVAL("set y x\\ty", "x\ty");
    EVAL("set y \"a\\nb\"", "a\nb");
    EVAL("set y \\x41\\101\\u00e9", "AA\xc3\xa9");
    EVAL("set y \\$x\\[\\]\\{", "$x[]{");
    EVAL("set y {a\\\n    b}", "a b");
    EVAL("set y [list a \\\n b]", "a b");

    // A backslash and newline separates words, like a space, except within "quotes" or {braces}.
    EVAL("llength [list a\\\nb]", "2");
    EVAL("list {a}\\\nb", "a b");
    EVAL("list \"a\"\\\n\tb", "a b");
    EVAL("list \"a\\\n   b\"", "{a b}");
    EVAL("set x 1;\\\nset y 2", "2");
    EVAL("set y 3 \\\n", "3");
    EVAL("set y 4\\\n", "4");
    EVAL("set e \"\\[llength \\[list a\\\\\\nb]] + 1\"; expr $e", "3");
    EVAL("expr \"0 ? $e : 5\"", "5");

    // In a list, like Tcl, it's part of an element rather than between them.
    EVAL("llength \"a\\\\\\nb\"", "1");
    EVAL("lindex \"a\\\\\\n  b\" 0", "a b");
    EVAL("# A comment\nset y 1 ;# another\nset y 2", "2");
    EVAL("# A comment that continues \\\n onto the next line\nset y 3", "3");
    EVAL("set y 1; set y 2;", "2");
    EVAL("", "");
    EVAL("  \n\n  ", "");

    // Commands with many words, and words with a \0 in them, which ends them.
    EVAL("list 1 2 3 4 5 6 7 8 9 10 [list 11 12] {13 14} \"15\"", "1 2 3 4 5 6 7 8 9 10 {11 12} {13 14} 15");
    EVAL("string length a\\x00b", "1");

    // Arrays, as variables named like name(index), with the index substituted.
    EVAL("set color(red) #f00; set key red; set color($key)", "#f00");
    EVAL("set color(red)", "#f00");

    EVAL_ERROR("set nope", "can't read \"nope\": no such variable");
    EVAL_ERROR("set y $nope", "can't read \"nope\": no such variable");
    EVAL_ERROR("nope 1 2", "invalid command name \"nope\"");
    EVAL_ERROR("set y {a", "missing close-brace");
    EVAL_ERROR("set y [set x", "missing close-bracket");
    EVAL_ERROR("set y [set nope", "missing close-bracket");
    EVAL_ERROR("set y \"a", "missing \"");
    EVAL_ERROR("set y {a}b", "extra characters after close-brace");
    EVAL_ERROR("set y \"a\"b", "extra characters after close-quote");
    EVAL_ERROR("set", "wrong # args: should be \"set varName ?newValue?\"");
}

/* Evaluates its argument as another script, like a command that runs a file. */
static TCL_Result test_run(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)argc;
    (void)userdata;
    return TCL_Eval(tcl, argv[1]);
}

/* Evaluates its argument as another script, ignoring an error in it. */
static TCL_Result test_ignore(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)argc;
    (void)userdata;
    TCL_Eval(tcl, argv[1]);
    return TCL_SetResult(tcl, "");
}

static void test_error_line(TCL* tcl) {
    CHECK(TCL_Eval(tcl, "set a 1\nset b 2\nnope\nset c 3") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3);
    CHECK(TCL_Eval(tcl, "set a 1") == TCL_OK);
    CHECK(TCL_GetErrorLine(tcl) == 0);

    CHECK(TCL_Eval(tcl, "set a 1\nset b [nope]") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 2);
    CHECK(TCL_Eval(tcl, "set a [list 1 \\\n  2 \\\n  [nope]]") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3);

    // A failure within a procedure is reported where it's written in its body.
    CHECK(TCL_Eval(tcl, "proc fails {} {\n  set a 1\n  nope\n}\nset b 2\nfails") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3);
    CHECK(TCL_Eval(tcl, "proc fails {} {set a 1; nope}\nfails") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 1);
    CHECK(TCL_Eval(tcl, "\nproc fails {} {\n  error oops\n}\nfails") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3);
    CHECK(TCL_Eval(tcl, "proc fails {} {\n  set b [\n    nope]\n}\nfails") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3);

    // Procedures calling each other, and one defined by another.
    CHECK(TCL_Eval(tcl, "proc inner {} {\n  nope\n}\nproc outer {} {\n  set a 1\n  inner\n}\nouter") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 2);
    CHECK(TCL_Eval(tcl, "proc outer {} {\n  proc inner {} {\n    nope\n  }\n  inner\n}\nouter") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3);

    // The wrong arguments to a procedure are where it's called.
    CHECK(TCL_Eval(tcl, "proc one {a} {\n  return $a\n}\none") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 4);

    // Within the bodies of other commands, and within those in a procedure.
    CHECK(TCL_Eval(tcl, "if 1 {\n  set a 1\n  nope\n}") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3);
    CHECK(TCL_Eval(tcl, "if 0 {\n} else {\n  nope\n}") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3);
    CHECK(TCL_Eval(tcl, "if {\n  [nope]\n} {}") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 2);
    CHECK(TCL_Eval(tcl, "proc loops {} {\n  foreach x {1 2} {\n    while 1 {\n      if {$x == 2} {\n        nope\n      }\n      break\n    }\n  }\n}\nloops") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 5);
    CHECK(TCL_Eval(tcl, "for {set i 0} {$i < 2} {incr i} {\n  nope\n}") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 2);

    // A caught error is forgotten, so a later one has its own line.
    CHECK(TCL_Eval(tcl, "catch {\n  nope\n}") == TCL_OK);
    CHECK(TCL_GetErrorLine(tcl) == 0);
    CHECK(TCL_Eval(tcl, "catch {\n  nope\n}\nset a [nope]") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 4);
    CHECK(TCL_Eval(tcl, "catch {\n  nope\n}\nif 1 \"\n  set a 1\n  nope\n\"") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 4);

    // Where the line can't be known, it's the command that ran the script: with substitutions, eval with
    // more than one argument, which puts them together, or a backslash and newline within braces.
    CHECK(TCL_Eval(tcl, "set body {\n  nope\n}\nif 1 $body") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 4);
    CHECK(TCL_Eval(tcl, "set a 1\nif 1 {set a 2 \\\n  2\n  nope\n}") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 2);
    CHECK(TCL_Eval(tcl, "set a 1\neval {\n  nope\n} {}") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 2);
    CHECK(TCL_Eval(tcl, "set a 1\neval {\n  nope\n}") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3);

    // A procedure defined by an earlier TCL_Eval(), like a line of tclsh, is where it's called.
    CHECK(TCL_Eval(tcl, "proc later {} {\n  set a 1\n  nope\n}") == TCL_OK);
    CHECK(TCL_Eval(tcl, "set a 1\nlater") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 2);
    CHECK(TCL_DeleteCommand(tcl, "fails"));
    CHECK(TCL_DeleteCommand(tcl, "inner"));
    CHECK(TCL_DeleteCommand(tcl, "outer"));
    CHECK(TCL_DeleteCommand(tcl, "one"));
    CHECK(TCL_DeleteCommand(tcl, "loops"));
    CHECK(TCL_DeleteCommand(tcl, "later"));

    // Unless it was defined by a named script, when it's at its line there, wherever it's called from.
    CHECK(TCL_EvalNamed(tcl, "# lib\n\nproc named {} {\n  set a 1\n  nope\n}", "lib.tcl") == TCL_OK);
    CHECK(TCL_EvalNamed(tcl, "set a 1\nnamed", "main.tcl") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 5 && strcmp(TCL_GetErrorName(tcl), "lib.tcl") == 0);
    CHECK(TCL_Eval(tcl, "named") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 5 && strcmp(TCL_GetErrorName(tcl), "lib.tcl") == 0);
    CHECK(TCL_EvalNamed(tcl, "proc caller {} {\n\n  named\n}\ncaller", "other.tcl") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 5 && strcmp(TCL_GetErrorName(tcl), "lib.tcl") == 0);
    CHECK(TCL_EvalNamed(tcl, "proc built {} [list nope]", "lib.tcl") == TCL_OK);
    CHECK(TCL_EvalNamed(tcl, "\nbuilt", "main.tcl") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 2 && strcmp(TCL_GetErrorName(tcl), "main.tcl") == 0);
    CHECK(TCL_DeleteCommand(tcl, "named"));
    CHECK(TCL_DeleteCommand(tcl, "caller"));
    CHECK(TCL_DeleteCommand(tcl, "built"));

    // An error in a script that a command evaluates keeps its line from that script.
    CHECK(TCL_CreateCommand(tcl, "run", test_run, NULL, NULL) == TCL_OK);
    CHECK(TCL_Eval(tcl, "set a 1\nrun {set b 2\nset c 3\nnope}") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3);
    CHECK(TCL_Eval(tcl, "set a 1\nrun {set b 2}\nnope") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3);
    CHECK(TCL_Eval(tcl, "run {return 5}\nset after 1") == TCL_OK);

    // A procedure defined by that script, and called after it, is where it's called.
    CHECK(TCL_Eval(tcl, "run {proc defined {} {\n  nope\n}}\nset a 1\ndefined") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 5);
    CHECK(TCL_Eval(tcl, "run {proc defined {} {\n  nope\n}\ndefined}") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 2);
    CHECK(TCL_Eval(tcl, "proc defined {} {\n  nope\n}\nrun {set a 1\ndefined}") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 2);
    CHECK(TCL_DeleteCommand(tcl, "defined"));

    // A script that fails, but is caught by the command running it, is forgotten.
    CHECK(TCL_CreateCommand(tcl, "ignore", test_ignore, NULL, NULL) == TCL_OK);
    CHECK(TCL_Eval(tcl, "ignore {\n  nope}") == TCL_OK);
    CHECK(TCL_GetErrorLine(tcl) == 0);
    CHECK(TCL_Eval(tcl, "ignore {\n  nope}\nset a [nope]") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3);
    CHECK(TCL_DeleteCommand(tcl, "ignore"));
    CHECK(TCL_DeleteCommand(tcl, "run"));
}

static void test_expr(TCL* tcl) {
    EVAL("expr {1 + 2 * 3}", "7");
    EVAL("expr {(1 + 2) * 3}", "9");
    EVAL("expr 1 + 2", "3");
    EVAL("expr {-7 / 2}", "-4");
    EVAL("expr {7 / -2}", "-4");
    EVAL("expr {-7 % 2}", "1");
    EVAL("expr {7 % -2}", "-1");
    EVAL("expr {1.0 / 4}", "0.25");
    EVAL("expr {3 / 2.0}", "1.5");
    EVAL("expr {1.0}", "1.0");
    EVAL("expr {0.1 + 0.2}", "0.3");
    EVAL("expr {0.1 + 0.7}", "0.8");
    EVAL("expr {1e3}", "1000.0");
    EVAL("expr {1e16}", "10000000272564224.0");
    EVAL("expr {1e9}", "1000000000.0");
    EVAL("expr {1e17}", "1e+17");
    EVAL("expr {123456789012345678.0}", "1.2345679e+17");
    EVAL("expr {16777217.0}", "16777216.0");
    EVAL("expr {-0.0}", "-0.0");
    EVAL("expr {0.00001}", "1e-5");
    EVAL("expr {-0.00001234}", "-1.234e-5");
    EVAL("expr {1e30 * 1e30}", "Inf");
    EVAL("expr {1e39}", "Inf");
    EVAL("expr {1e15}", "999999986991104.0");
    EVAL("expr {0.0001}", "0.0001");
    EVAL("expr {1.5e-7}", "1.5e-7");
    EVAL("expr {-2.5 * 2}", "-5.0");
    EVAL("expr {1.0 / 3}", "0.33333334");

    // Whole numbers are ints, which wrap around.
    EVAL("expr {2147483647 + 1}", "-2147483648");
    EVAL("set m -2147483648; expr {$m - 1}", "2147483647");
    EVAL("expr {$m / -1}", "-2147483648");
    EVAL("expr {-$m}", "-2147483648");
    EVAL("expr {abs($m)}", "-2147483648");
    EVAL("expr {65536 * 65536}", "0");
    EVAL("expr {65536 * 32768}", "-2147483648");
    EVAL_ERROR("expr {int(2147483647.0)}", "integer value too large to represent");
    EVAL("expr {2147483648 + 0}", "2147483648.0");
    EVAL("set i 2147483647; incr i", "-2147483648");

    // INT_MIN is a literal, rather than the negation of 2147483648, which doesn't fit.
    EVAL("expr {-2147483648}", "-2147483648");
    EVAL("expr {- 2147483648 % 2}", "0");
    EVAL("expr {-2147483648 / -1}", "-2147483648");
    EVAL("expr {-2147483648 % -1}", "0");
    EVAL("expr {-2147483648 * -1}", "-2147483648");
    EVAL("expr {--2147483648}", "-2147483648");
    EVAL("expr {-(2147483648)}", "-2147483648.0");
    EVAL("expr {5 -1}", "4");
    EVAL("expr {-1.5}", "-1.5");

    // Hex, octal and binary go up to UINT_MAX, as the int with the same bits, for colours.
    EVAL("expr {0xFFFFFFFF}", "-1");
    EVAL("expr {0xFF0000FF}", "-16776961");
    EVAL("format 0x%08X [expr {0xFF0000FF}]", "0xFF0000FF");
    EVAL("expr {0xFF0000FF % 256}", "255");
    EVAL("expr {0xFF0000FF & 0xFF}", "255");
    EVAL("expr {(0xFF0000FF >> 24) & 0xFF}", "255");
    EVAL("set c 0xFF0000FF; expr {$c & 0xFF00}", "0");
    EVAL("expr {0x80000000 == -2147483648}", "1");
    EVAL("expr {-0x80000000}", "-2147483648");
    EVAL("expr {-0xFFFFFFFF}", "1");
    EVAL("expr {-0b11111111111111111111111111111111}", "1");
    EVAL("expr {0o37777777777 + 0b11111111111111111111111111111111}", "-2");
    EVAL_ERROR("expr {0x100000000}", "integer value too large to represent");
    EVAL_ERROR("expr {0x1FFFFFFFF}", "integer value too large to represent");
    EVAL_ERROR("expr {0b12}", "invalid number in expression \"0b12\"");
    EVAL("set x 1; incr x 0xFFFFFFFF", "0");
    EVAL_ERROR("set x 1; incr x 0x100000000", "expected integer but got \"0x100000000\"");
    EVAL("format {%x %u %d} 0xFFFFFFFF 0xFFFFFFFF 0xFFFFFFFF", "ffffffff 4294967295 -1");
    EVAL("string is integer 0xFFFFFFFF", "1");
    EVAL("string is integer 0x100000000", "0");

    // Decimal numbers outside an int are floats, which have about 7 digits.
    EVAL("expr {99999999999}", "99999997952.0");
    EVAL("expr {-2147483649}", "-2147483648.0");
    EVAL_ERROR("expr {-2147483649 % 2}", "cannot use floating-point value \"-2147483648.0\" as left operand of \"%\"");
    EVAL_ERROR("set x 1; incr x 2147483648", "expected integer but got \"2147483648\"");
    EVAL("expr {0x1f + 0b101 + 0o17}", "51");

    // &, |, << and >>, for bits like a colour's channels, at Tcl's precedence, apart from && and ||.
    EVAL("list [expr {1 << 4 | 1}] [expr {-16 >> 2}] [expr {6 & 3 | 8}] [expr {6|3&1}] [expr {1 << 2 + 1}]", "17 -4 10 7 8");
    EVAL("list [expr {1 && 2 & 3}] [expr {0 || 4 | 0}] [expr {1&&0||1}] [expr {3 & 1 == 1}] [expr {8 >> 1 > 3}]", "1 1 1 1 1");
    EVAL("list [expr {1 << 31}] [expr {1 << 32}] [expr {-1 >> 40}] [expr {-2147483648 >> 31}]", "-2147483648 0 -1 -1");
    EVAL_ERROR("expr {1 << -1}", "negative shift argument");
    EVAL_ERROR("expr {1.5 & 1}", "cannot use floating-point value \"1.5\" as left operand of \"&\"");

    // Otherwise only the common operators: no **, ^, ~, in or ni.
    EVAL_ERROR("expr {2 ** 3}", "syntax error in expression \"2 ** 3\"");
    EVAL_ERROR("expr {6 ^ 3}", "syntax error in expression \"6 ^ 3\"");
    EVAL_ERROR("expr {~0}", "syntax error in expression \"~0\"");
    EVAL_ERROR("expr {\"b\" in {a b}}", "syntax error in expression \"\"b\" in {a b}\"");
    EVAL("expr {!0 + !5}", "1");
    EVAL("expr {10 < 9}", "0");
    EVAL("expr {\"abc\" < \"abd\"}", "1");
    EVAL("expr {\"10\" == \"10.0\"}", "1");
    EVAL("expr {\"10\" eq \"10.0\"}", "0");
    EVAL("expr {\"a\" ne \"b\"}", "1");
    EVAL("list [expr {2 eq 2 == 1}] [expr {1 == 1 ne 0}]", "1 1");
    EVAL("expr {1 && 0 || 1}", "1");
    EVAL("expr {true && !false}", "1");
    EVAL("expr {1 ? \"yes\" : \"no\"}", "yes");
    EVAL("expr {0 ? 1 : 0 ? 2 : 3}", "3");
    EVAL("expr {abs(-5) + abs(-1.5)}", "6.5");
    EVAL("expr {int(3.9) + round(2.5) + round(-2.5)}", "3");
    EVAL("expr {double(3)}", "3.0");
    EVAL("expr {min(3, 1, 2) + max(3, 1.5)}", "4");
    EVAL("list [expr {min(16777217, 16777216)}] [expr {max(16777216, 16777217)}]", "16777216 16777217");
    EVAL("expr {bool(\"yes\")}", "1");
    EVAL("set n 4; expr {$n * [string length abc]}", "12");
    EVAL("expr {\"$n$n\" + 1}", "45");
    EVAL("expr {{a b} eq \"a b\"}", "1");

    // The side that isn't taken isn't evaluated.
    EVAL("expr {0 && [error boom]}", "0");
    EVAL("expr {1 || [error boom]}", "1");
    EVAL("expr {1 ? 2 : [error boom]}", "2");
    EVAL("expr {0 && $missing}", "0");
    EVAL("expr {0 && 1 / 0}", "0");

    EVAL_ERROR("expr {1 / 0}", "divide by zero");
    EVAL_ERROR("expr {1 % 0}", "divide by zero");
    EVAL_ERROR("expr {\"a\" + 1}", "cannot use non-numeric string \"a\" as left operand of \"+\"");
    EVAL_ERROR("expr {1 + \"a\"}", "cannot use non-numeric string \"a\" as right operand of \"+\"");
    EVAL_ERROR("expr {-\"a\"}", "cannot use non-numeric string \"a\" as operand of \"-\"");
    EVAL_ERROR("expr {!\"x\"}", "cannot use non-numeric string \"x\" as operand of \"!\"");
    EVAL_ERROR("expr {abs(\"a\")}", "expected number but got \"a\"");
    EVAL_ERROR("expr {abs(1, 2)}", "too many arguments for math function \"abs\"");
    EVAL_ERROR("expr {0.0 / 0}", "domain error: argument not in valid range");
    EVAL("expr {1 / 0.0}", "Inf");
    EVAL("expr {1 / -0.0}", "-Inf");
    EVAL("expr {-1 / 0.0}", "-Inf");
    EVAL_ERROR("expr {1.5 % 1}", "cannot use floating-point value \"1.5\" as left operand of \"%\"");
    EVAL_ERROR("expr {1 +}", "syntax error in expression \"1 +\"");
    EVAL_ERROR("expr {(1}", "unbalanced open paren\nin expression \"(1\"");
    EVAL_ERROR("expr {foo}", "invalid bareword \"foo\"\nin expression \"foo\";\nshould be \"$foo\" or \"{foo}\" or \"foo(...)\" or ...");
    EVAL_ERROR("expr {nope(1)}", "invalid command name \"tcl::mathfunc::nope\"");
    EVAL_ERROR("expr {\"x\" && 1}", "expected boolean value but got \"x\"");
    EVAL_ERROR("expr {}", "empty expression\nin expression \"\"");
    EVAL_ERROR("expr {[error boom]}", "boom");

    // Math functions, of floats.
    EVAL("expr {sqrt(16)}", "4.0");
    EVAL("expr {pow(2, 10)}", "1024.0");
    EVAL("expr {floor(2.7)} + {ceil(-2.3)}", "0.0");
    EVAL("expr {fmod(7, 3)}", "1.0");
    EVAL("expr {hypot(3, 4)}", "5.0");
    EVAL("expr {sin(0) + cos(0) + tan(0) + exp(0) + log(1) + log10(1000)}", "5.0");
    EVAL("expr {round(atan2(1, 1) * 4 * 1000)}", "3142");
    EVAL("expr {round(asin(1) * 1000) + round(acos(1) * 1000) + round(atan(1) * 1000)}", "2356");
    EVAL("expr {int(sqrt(17))}", "4");
    EVAL_ERROR("expr {sqrt(-1)}", "domain error: argument not in valid range");
    EVAL_ERROR("expr {log(-1)}", "domain error: argument not in valid range");
    EVAL_ERROR("expr {sqrt()}", "not enough arguments for math function \"sqrt\"");
    EVAL_ERROR("expr {atan2(1)}", "not enough arguments for math function \"atan2\"");
    EVAL_ERROR("expr {sqrt(1, 2)}", "too many arguments for math function \"sqrt\"");
    EVAL_ERROR("expr {sqrt(\"a\")}", "expected floating-point number but got \"a\"");
}

static void test_random(void) {
    // Every interpreter starts with the same numbers, which are the same as after srand(0).
    TCL* tcl = TCL_Init();
    EVAL("set a [expr {rand()}]; set b [expr {rand()}]; expr {$a != $b && $a == srand(0) && $b == rand()}", "1");

    // MICROTCL_SEED is what they start from, and can be any number.
    test_seed = 0x7FFFFFFF;
    TCL* seeded = TCL_Init();
    CHECK(TCL_Eval(seeded, "set a [expr {rand()}]; expr {$a == srand(2147483647) && $a != srand(0)}") == TCL_OK && strcmp(TCL_GetResult(seeded), "1") == 0);
    TCL_Quit(seeded);
    test_seed = 0;

    // The same as Tcl's: 16807 / 2147483647, and the generator's published 10000th number from a seed of 1.
    EVAL("expr {round(srand(1) * 10000000)}", "78");
    CHECK(TCL_Eval(tcl, "expr {srand(1)}; for {set i 1} {$i < 10000} {incr i} {expr {rand()}}") == TCL_OK && tcl->seed == 1043618065);

    // From 0 to 1, without either, and evenly spread.
    EVAL("set low 1; set high 0; set sum 0.0; for {set i 0} {$i < 20000} {incr i} {\n"
        "  set r [expr {rand()}]; set low [expr {min($low, $r)}]; set high [expr {max($high, $r)}]; set sum [expr {$sum + $r}]\n"
        "}; expr {$low > 0 && $low < 0.001 && $high < 1 && $high > 0.999 && abs($sum / 20000 - 0.5) < 0.01}", "1");
    tcl->seed = 739806647; // Followed by 2147483646, the largest.
    EVAL("set r [expr {rand()}]; expr {$r < 1 && int($r * 10) == 9 && int($r * 1000000) == 999999}", "1");
    tcl->seed = 1407677000; // Followed by 1, the smallest.
    EVAL("expr {rand() > 0}", "1");

    // Any seed works, and what isn't evaluated doesn't use up a number.
    EVAL("foreach seed {0 -1 2147483647 -2147483648} {expr {srand($seed)}; if {rand() == rand()} {error $seed}}", "");
    EVAL("expr {srand(7)}; set a [expr {rand()}]; expr {srand(7)}; expr {0 && rand()}; expr {$a == rand()}", "1");

    EVAL_ERROR("expr {rand(1)}", "too many arguments for math function \"rand\"");
    EVAL_ERROR("expr {srand()}", "not enough arguments for math function \"srand\"");
    EVAL_ERROR("expr {srand(1.5)}", "expected integer but got \"1.5\"");
    EVAL_ERROR("expr {srand(\"a\")}", "expected integer but got \"a\"");
    TCL_Quit(tcl);
}

static void test_control(TCL* tcl) {
    EVAL("if {1} {set r yes} else {set r no}", "yes");
    EVAL("if 0 then {set r a} elseif 1 then {set r b} else {set r c}", "b");
    EVAL("if 0 {set r a} {set r implicit}", "implicit");
    EVAL("if 0 {set r a}", "");
    EVAL_ERROR("if", "wrong # args: no expression after \"if\" argument");
    EVAL_ERROR("if 1", "wrong # args: no script following \"1\" argument");

    EVAL("set i 0; set sum 0; while {$i < 10} {incr i; if {$i % 2} continue; if {$i > 8} break; incr sum $i}; set sum", "20");
    EVAL("set s {}; for {set i 0} {$i < 3} {incr i} {append s $i}; set s", "012");
    EVAL("set s {}; foreach x {a b c} {append s $x}; set s", "abc");
    EVAL("set s {}; foreach {k v} {a 1 b 2 c} {append s $k=$v,}; set s", "a=1,b=2,c=,");
    EVAL("set s {}; foreach x {1 2 3 4} {if {$x == 3} break; append s $x}; set s", "12");

    EVAL("catch {error oops} msg", "1");
    EVAL("set msg", "oops");
    EVAL("catch {set ok 1}", "0");
    EVAL("catch {break}", "3");
    EVAL("catch {return 5} msg; set msg", "5");
    EVAL("eval set y {{a b}}", "a b");
    EVAL("eval {set y 1; set y 2}", "2");

    EVAL("set s {}; foreach x {1 2} {for {set i 0} {$i < 3} {break} {}; append s $x}; set s", "12");
    EVAL("catch {for {set i 0} {$i < 3} {continue} {}}", "4");
    EVAL("eval [list set y \"#\\{ \"]; string length $y", "3");
    EVAL("concat \"a\\\\ \" b", "a\\  b");

    EVAL_ERROR("break", "invoked \"break\" outside of a loop");
    EVAL_ERROR("continue", "invoked \"continue\" outside of a loop");
    EVAL("return early; set never 1", "early");
    CHECK(TCL_GetVar(tcl, "never") == NULL);
}

static void test_procs(TCL* tcl) {
    EVAL("proc add {a b} {expr {$a + $b}}; add 2 3", "5");
    EVAL("proc greet {{name World}} {return \"Hello, $name!\"}; greet", "Hello, World!");
    EVAL("greet Rob", "Hello, Rob!");
    EVAL("proc count {first args} {llength $args}; count 1 2 3 4", "3");
    EVAL("proc fact {n} {if {$n <= 1} {return 1}; expr {$n * [fact [expr {$n - 1}]]}}; fact 10", "3628800");
    EVAL("set counter 0; proc bump {} {global counter; incr counter}; bump; bump", "2");
    EVAL("set counter", "2");
    EVAL("proc local {} {set counter 99}; local; set counter", "2");

    // Procedures can be redefined, even by themselves while they run.
    EVAL("proc again {} {proc again {} {return second}; return first}; again", "first");
    EVAL("again", "second");

    EVAL_ERROR("add 1", "wrong # args: should be \"add a b\"");
    EVAL_ERROR("add 1 2 3", "wrong # args: should be \"add a b\"");
    EVAL_ERROR("count", "wrong # args: should be \"count first ?arg ...?\"");
    EVAL_ERROR("greet a b", "wrong # args: should be \"greet ?name?\"");
    EVAL_ERROR("proc broken {{}} {}", "procedure \"broken\" has argument with no name");
    EVAL_ERROR("proc forever {} {forever}; forever", "too many nested evaluations (infinite loop?)");
    EVAL_ERROR("proc leaky {} {break}; foreach x {1} {leaky}", "invoked \"break\" outside of a loop");
}

static void test_expand(TCL* tcl) {
    // {*} gives each element of a list as its own word.
    EVAL("list {*}{a {b c} {}} d", "a {b c} {} d");
    EVAL("set l {1 2}; list 0 {*}$l 3 {*}$l", "0 1 2 3 1 2");
    EVAL("list {*}[list a \"b c\"] {*}\"d e\" {*}f", "a {b c} d e f");
    EVAL("set l {a \"b c\" d\\ e}; list {*}$l", "a {b c} {d e}");
    EVAL("set c {set v}; {*}$c 5; set v", "5");
    EVAL("list [list {*}{a b}]", "{a b}");
    EVAL("proc count {args} {llength $args}; set l {}; for {set i 0} {$i < 1000} {incr i} {lappend l $i}; count {*}$l {*}$l", "2000");

    // The elements are used as they are, without being evaluated like with eval.
    EVAL("set l [list {$x} {[nope]} \"a\\nb\" {;}]; count {*}$l", "4");
    EVAL("set l [list {$x} {[nope]}]; lindex [list {*}$l] 1", "[nope]");

    // Empty lists give no words, and nothing at all does nothing.
    EVAL("set l {}; list a {*}$l b {*}{} {*}\"  \"", "a b");
    EVAL("set x 5; {*}{}", "");
    EVAL("set x [{*}{}]a", "a");

    // Only right before a word.
    EVAL("list {*} a", "* a");
    EVAL("list {*}", "*");
    EVAL("list [list {*}]", "*");
    EVAL("list {*}\\\na", "* a");
    EVAL("set y a{*}b", "a{*}b");
    EVAL("set y \"{*}c\"", "{*}c");

    EVAL_ERROR("list {*}\"{a\"", "unmatched open brace in list");
    EVAL_ERROR("list {*}{{a}b}", "list element in braces followed by \"b\" instead of space");
    EVAL_ERROR("list {*}$nope", "can't read \"nope\": no such variable");
    EVAL_ERROR("list {*}{a", "missing close-brace");
    CHECK(TCL_IsComplete("list {*}{a b}"));
    CHECK(!TCL_IsComplete("list {*}{a b"));
    CHECK(!TCL_IsComplete("list {*}[list a"));

    // An error in an expanded word is at the line of its command.
    CHECK(TCL_Eval(tcl, "set a 1\nif 1 {*}{{\n  nope\n}}") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 2);
    CHECK(TCL_DeleteCommand(tcl, "count"));
}

static void test_lists(TCL* tcl) {
    EVAL("list a {b c} {} \\{x d\\\"", "a {b c} {} \\{x d\\\"");
    EVAL("list #a #b", "{#a} #b");
    EVAL("llength {a {b c} {} \"d e\"}", "4");
    EVAL("lindex {a b c} 1", "b");
    EVAL("lindex {a b c} end", "c");
    EVAL("lindex {a b c} end-1", "b");
    EVAL("lindex {a b c} 5", "");
    EVAL("lindex {a {b c}} 1", "b c");
    EVAL("lrange {a b c d} 1 end", "b c d");
    EVAL("lrange {a b c d} 2 1", "");
    EVAL("set l {}; lappend l a {b c}; lappend l d", "a {b c} d");
    EVAL("proc la {} {lappend l a b}; list [la] [lappend gl c] [append gs d] [set gl]", "{a b} c d c");
    EVAL("set l {}; for {set i 0} {$i < 20000} {incr i} {lappend l $i}; llength $l", "20000");
    EVAL("set r [lappend l2 x]; catch {lappend l2 y} m; list $r $m [set l2 z]", "x {x y} z");
    EVAL("lassign {10 20 30} x y; list $x $y", "10 20");
    EVAL("lassign {a b c d} x y", "c d");
    EVAL("lassign {a} x y z; list $x $y $z", "a {} {}");
    EVAL("lassign {a {b c}}", "a {b c}");
    EVAL_ERROR("lassign", "wrong # args: should be \"lassign list ?varName ...?\"");
    EVAL("concat {a b} { c } {} d", "a b c d");
    EVAL("join {a b c} ,", "a,b,c");
    EVAL("split a,b,,c ,", "a b {} c");
    EVAL("split abc {}", "a b c");
    EVAL_ERROR("llength \"a {b\"", "unmatched open brace in list");
    EVAL_ERROR("llength {a {b}c}", "list element in braces followed by \"c\" instead of space");
    EVAL_ERROR("lindex {a} bogus", "bad index \"bogus\": must be integer?[+-]integer? or end?[+-]integer?");

    // Indexes with an offset, like integer+integer, integer-integer and end-integer.
    EVAL("list [lindex {a b c} 0+1] [lindex {a b c} 1-1] [lindex {a b c} end-0] [lindex {a b c} end+1] [lindex {a b c} -1+1]", "b a c {} a");
    EVAL("set i 2; list [lindex {a b c} $i-1] [lindex {a b c} end-$i] [lindex {a b c} 0x1+1] [lindex {a b c} { 1 }]", "b a c b");
    EVAL("list [string index abc 1+1] [string range abcdef 0+1 end-1] [string first a abca 0+1] [string index abca 4-2]", "c bcde 3 c");
    EVAL("lrange {a b c d} 1+0 end-1", "b c");
    EVAL("list [lindex {a b c} 2147483647+1] [lindex {a b c} -2147483648-1] [lindex {a b c} end+2147483647] [lindex {a b c} end-2147483647]", "{} {} {} {}");
    EVAL("lrange {a b c} -2147483648-2147483647 2147483647+2147483647", "a b c");
    EVAL("list [lindex {a b c} end--1] [lindex {a b c} end+-1] [lindex {a b c} 1++1] [lindex {a b c} 1+-1] [lindex {a b c} 1--1] [lindex {a b c} -1--2]", "{} b c a c b");
    EVAL("list [lindex {a b c} -2147483648--2147483648] [lindex {a b c} end--2147483648] [lindex {a b c} 0--2147483648]", "a {} {}");
    EVAL_ERROR("lindex {a} 1+-", "bad index \"1+-\": must be integer?[+-]integer? or end?[+-]integer?");
    EVAL_ERROR("lindex {a} {end+- 1}", "bad index \"end+- 1\": must be integer?[+-]integer? or end?[+-]integer?");
    EVAL_ERROR("lindex {a} 1+++1", "bad index \"1+++1\": must be integer?[+-]integer? or end?[+-]integer?");
    EVAL_ERROR("lindex {a} 1+", "bad index \"1+\": must be integer?[+-]integer? or end?[+-]integer?");
    EVAL_ERROR("lindex {a} +", "bad index \"+\": must be integer?[+-]integer? or end?[+-]integer?");
    EVAL_ERROR("lindex {a} end-", "bad index \"end-\": must be integer?[+-]integer? or end?[+-]integer?");
    EVAL_ERROR("lindex {a} {1 + 1}", "bad index \"1 + 1\": must be integer?[+-]integer? or end?[+-]integer?");
    EVAL_ERROR("lindex {a} {end- 1}", "bad index \"end- 1\": must be integer?[+-]integer? or end?[+-]integer?");
    EVAL_ERROR("lindex {a} 1+1+1", "bad index \"1+1+1\": must be integer?[+-]integer? or end?[+-]integer?");
    EVAL_ERROR("lindex {a} end-1-1", "bad index \"end-1-1\": must be integer?[+-]integer? or end?[+-]integer?");
    EVAL_ERROR("lindex {a} 2147483648+0", "bad index \"2147483648+0\": must be integer?[+-]integer? or end?[+-]integer?");
    EVAL_ERROR("lindex {a} endx", "bad index \"endx\": must be integer?[+-]integer? or end?[+-]integer?");
    EVAL_ERROR("string index abc 1*1", "bad index \"1*1\": must be integer?[+-]integer? or end?[+-]integer?");

    EVAL("lsearch {apple banana cherry} b*", "1");
    EVAL("lsearch -exact {a* b} a*", "0");
    EVAL("lsearch {a b c} z", "-1");
    EVAL("lsearch -glob -exact {a* a} a", "1");
    EVAL("lsearch -e {a* b} b", "1");
    EVAL_ERROR("lsearch -all {a} a", "bad option \"-all\": must be -exact or -glob");
    EVAL_ERROR("lsearch {a}", "wrong # args: should be \"lsearch ?-exact|-glob? list pattern\"");
    EVAL("lsort {c a b}", "a b c");
    EVAL("lsort {10 9 100}", "10 100 9");
    EVAL("lsort -integer {10 9 100}", "9 10 100");
    EVAL("lsort -decreasing -integer {5 -3 0x10 2}", "0x10 5 2 -3");
    EVAL("lsort -decreasing {b a c}", "c b a");
    EVAL("lsort -integer {2 02 1 2}", "1 2 02 2");
    EVAL("lsort -integer -decreasing {2 02 1 2}", "2 02 2 1");
    EVAL("lsort {}", "");
    EVAL("lsort -int -dec {9 10 8}", "10 9 8");
    EVAL_ERROR("lsort -in {b a}", "ambiguous option \"-in\": must be -ascii, -decreasing, -increasing, or -integer");
    EVAL_ERROR("lsort -unique {b a}", "bad option \"-unique\": must be -ascii, -decreasing, -increasing, or -integer");
    EVAL("lsort {{b c} a}", "a {b c}");
    EVAL_ERROR("lsort -integer {1 x}", "expected integer but got \"x\"");
    EVAL("lreverse {a {b c} d}", "d {b c} a");
    EVAL("lrepeat 2 a {b c}", "a {b c} a {b c}");
    EVAL("lrepeat 0 a", "");
    EVAL_ERROR("lrepeat -1 a", "bad count \"-1\": must be integer >= 0");
    // TCL_SplitList() and TCL_MergeList() round trip.
    const char* items[] = {"a", "b c", "", "{", "x\"y", "#hash", "trailing\\"};
    char* list = TCL_MergeList(7, items);
    CHECK(list != NULL);
    int count = 0;
    char** split = TCL_SplitList(tcl, list, &count);
    CHECK(split != NULL && count == 7);
    for (int i = 0; split != NULL && i < count && i < 7; i++) {
        CHECK(strcmp(split[i], items[i]) == 0);
    }
    CHECK(split != NULL && split[count] == NULL);
    TCL_Free(split);
    TCL_Free(list);
    CHECK(TCL_SplitList(tcl, "{unclosed", &count) == NULL);
    CHECK(strcmp(TCL_GetResult(tcl), "unmatched open brace in list") == 0);

    // No items is an empty list.
    list = TCL_MergeList(3, NULL);
    CHECK(list != NULL && strcmp(list, "") == 0);
    TCL_Free(list);
}

static void test_strings(TCL* tcl) {
    EVAL("string length hello", "5");
    EVAL("string equal a a", "1");
    EVAL("string compare a b", "-1");
    EVAL("string index hello 1", "e");
    EVAL("string index hello end", "o");
    EVAL("string range hello 1 3", "ell");
    EVAL("string range hello 3 end", "lo");
    EVAL("string toupper Hello", "HELLO");
    EVAL("string tolower Hello", "hello");
    EVAL("string trim {  hi  }", "hi");
    EVAL("string first l hello", "2");
    EVAL("string first z hello", "-1");
    EVAL("string match {h*o} hello", "1");
    EVAL("string match {h?llo} hello", "1");
    EVAL("string match {[a-h]ello} hello", "1");
    EVAL("string match {*z*} hello", "0");

    // Options, and the start of a subcommand, option or class when it's the only one it could be.
    EVAL("list [string compare -nocase ABC abd] [string compare b a] [string compare -length 2 abc abd]", "-1 1 0");
    EVAL("list [string equal -nocase -length 2 ABc abd] [string equal -length 0 a b] [string equal -length -1 a b]", "1 1 0");
    EVAL("list [string match -nocase {A*[B-C]} abc] [string match -nocase {[a-c]} B] [string match {[a-c]} B]", "1 1 0");
    EVAL("list [string first a abca 1] [string first a abca end-1] [string first a abca -5] [string first z abc 0]", "3 3 0 -1");
    EVAL("list [string len abc] [string comp -noc A a] [string is int 5] [string is int -s {}]", "3 0 1 0");
    EVAL_ERROR("string t abc", "unknown or ambiguous subcommand \"t\": must be compare, equal, first, index, is, length, match, range, repeat, tolower, toupper, or trim");
    EVAL_ERROR("string compare -x a b", "bad option \"-x\": must be -nocase or -length");
    EVAL_ERROR("string compare -length a b", "wrong # args: should be \"string compare ?-nocase? ?-length int? string1 string2\"");
    EVAL_ERROR("string match -x a b", "bad option \"-x\": must be -nocase");
    EVAL_ERROR("string first a", "wrong # args: should be \"string first needleString haystackString ?startIndex?\"");
    EVAL_ERROR("string length", "wrong # args: should be \"string length string\"");
    EVAL_ERROR("string is w 5", "ambiguous class \"w\": must be alnum, alpha, ascii, control, boolean, digit, double, entier, false, graph, integer, list, lower, print, punct, space, true, upper, wideinteger, wordchar, or xdigit");
    EVAL_ERROR("string", "wrong # args: should be \"string subcommand ?arg ...?\"");
    EVAL("string match {a\\*b[c-e]?*} a*bdxyz", "1");
    EVAL("string match *a*a*a*a*a*a*a*a*a*b [string repeat a 60]", "0");
    EVAL("string match [string repeat *a 20000] [string repeat a 20000]", "1");
    EVAL("list [string length \"{\"] [string length a{b] [list \"a {b\"] [expr {0 && [string length \"]\"]}]", "1 3 {a\\ \\{b} 0");
    EVAL("string repeat ab 3", "ababab");
    EVAL("string repeat ab 0", "");
    EVAL_ERROR("string trimleft xxhixx x", "unknown or ambiguous subcommand \"trimleft\": must be compare, equal, first, index, is, length, match, range, repeat, tolower, toupper, or trim");
    EVAL_ERROR("string bogus x", "unknown or ambiguous subcommand \"bogus\": must be compare, equal, first, index, is, length, match, range, repeat, tolower, toupper, or trim");


    // string is, for values and classes of characters.
    EVAL("list [string is integer 42] [string is integer 4x] [string is integer 0x10] [string is integer {}] [string is integer -strict {}]", "1 0 1 1 0");
    EVAL("list [string is double 1.5] [string is double 3] [string is double 1.2.3]", "1 1 0");
    EVAL("list [string is boolean yes] [string is boolean maybe] [string is true yes] [string is false 0]", "1 0 1 1");
    EVAL("list [string is list {a b {c}}] [string is list \"a \\{b\"]", "1 0");
    EVAL("list [string is alpha abc] [string is alpha ab1] [string is digit 123] [string is alnum a1]", "1 0 1 1");
    EVAL("list [string is upper ABC] [string is lower abc] [string is xdigit 0fA] [string is space \" \\t\\n\"]", "1 1 1 1");
    EVAL("list [string is punct !?] [string is punct a!] [string is print {a b}] [string is graph {a b}]", "1 0 1 0");
    EVAL("list [string is control \\x01] [string is wordchar a_1] [string is ascii abc]", "1 1 1");
    EVAL_ERROR("string is foo x", "bad class \"foo\": must be alnum, alpha, ascii, control, boolean, digit, double, entier, false, graph, integer, list, lower, print, punct, space, true, upper, wideinteger, wordchar, or xdigit");
    EVAL_ERROR("string is integer", "wrong # args: should be \"string is class ?-strict? str\"");
}

static void test_format(TCL* tcl) {
    EVAL("format {%s is %d} x 5", "x is 5");
    EVAL("format frame_%03d.png 7", "frame_007.png");
    EVAL("format #%02x%02X%02x 255 128 0", "#ff8000");
    EVAL("format {%5s|%-5s|%05s} ab ab ab", "   ab|ab   |   ab");
    EVAL("format {%.2s|%5.1s|} abc abc", "ab|    a|");
    EVAL("format {%05d %.3d %-4d|%-05d|} -42 -5 3 7", "-0042 -005 3   |00007|");
    EVAL("format {%x %X %02x} 255 255 10", "ff FF 0a");
    EVAL("format {%d %u %x %i} -2147483648 -1 -1 7", "-2147483648 4294967295 ffffffff 7");
    EVAL("format {%c%c%3c|} 65 66 67", "AB  C|");
    EVAL("format 100%%", "100%");
    EVAL("format {%.2f %5.1f %06.2f %-6.1f| %e %g %G} 3.14159 2 -1.5 2 12345.678 0.0001 1e-10", "3.14   2.0 -01.50 2.0   | 1.234568e+04 0.0001 1E-10");
    EVAL("format %s {a b} extra", "a b");
    EVAL_ERROR("format", "wrong # args: should be \"format formatString ?arg ...?\"");
    EVAL_ERROR("format %d", "not enough arguments for all format specifiers");
    EVAL_ERROR("format %5 1", "format string ended in middle of field specifier");
    EVAL_ERROR("format %y 1", "bad field specifier \"y\"");
    EVAL_ERROR("format %d abc", "expected integer but got \"abc\"");
    EVAL_ERROR("format %d 1.5", "expected integer but got \"1.5\"");
    EVAL_ERROR("format %f abc", "expected floating-point number but got \"abc\"");
    EVAL_ERROR("format {%2$s} a b", "bad field specifier \"$\"");
    EVAL_ERROR("format %*d 4 3", "bad field specifier \"*\"");
    EVAL_ERROR("format %ld 1", "bad field specifier \"l\"");
    EVAL_ERROR("format %o 8", "bad field specifier \"o\"");
    EVAL_ERROR("format %+d 5", "bad field specifier \"+\"");
    EVAL_ERROR("format {% d} 5", "bad field specifier \" \"");
    EVAL_ERROR("format %#x 5", "bad field specifier \"#\"");
    EVAL_ERROR("format %99999999999d 1", "field width or precision too large");

    // scan, which reads them back, like a character's code with %c.
    EVAL("list [scan a %c] [scan abc %c%c] [scan { a} %c] [format %c [scan A %c]]", "97 {97 98} 32 A");
    EVAL("list [scan { 12 34} {%d %d}] [scan 12 {%d %d}] [scan x %d] [scan {} %d] [scan - %d]", "{12 34} {12 {}} {{}} {} {}");
    EVAL("list [scan ff %x] [scan 0xff %x] [scan FFFFFFFF %x] [scan -12abc %d%s] [scan {hello world} %s]", "255 255 -1 {-12 abc} hello");
    EVAL("list [scan 99999999999 %d] [scan -99999999999 %d] [scan +5 %d] [scan 077 %d] [scan 0x10 %d]", "2147483647 -2147483648 5 77 0");
    EVAL("list [scan key=7 key=%d] [scan key=7 kex=%d] [scan %5 %%%d] [scan 7,8 %d,%d] [scan {7 ,8} {%d ,%d}]", "7 {{}} 5 {7 8} {7 8}");
    EVAL("list [scan {x=3 y=4} {x=%d y=%d} sx sy] $sx $sy", "2 3 4");
    EVAL("list [scan {12 x} {%d %d} sa sb] $sa [info exists sb] [scan {} %d sa] [scan x %d sa]", "1 12 0 -1 0");
    EVAL("list [scan 5 %f] [scan 2.5e1x %f%c] [scan .5 %f] [scan abc %f]", "5.0 {25.0 120} 0.5 {{}}");
    EVAL("list [scan - x%d] [scan - x%d sa] [scan -5 x%d]", "{{}} 0 {{}}");
    EVAL_ERROR("scan 5 %d%d a", "different numbers of variable names and field specifiers");
    EVAL_ERROR("scan 5 %z", "bad scan conversion character \"z\"");
    EVAL_ERROR("scan 5 %", "bad scan conversion character \"\"");
    EVAL_ERROR("scan 5", "wrong # args: should be \"scan string format ?varName ...?\"");
}

static void test_variables(TCL* tcl) {
    // Many variables and commands, which grow their hash tables, and are found again after.
    EVAL("for {set i 0} {$i < 5000} {incr i} {set v$i $i}; set sum 0; for {set i 0} {$i < 5000} {incr i} {incr sum [set v$i]}; set sum", "12497500");
    EVAL("proc locals {} {for {set i 0} {$i < 3000} {incr i} {set l$i $i}; set l2999}; locals", "2999");
    EVAL("for {set i 0} {$i < 300} {incr i} {proc p$i {} \"return $i\"}; list [p0] [p299] [llength [info commands {p[0-9]*}]]", "0 299 300");
    for (int i = 0; i < 300; i++) {
        char name[16];
        snprintf(name, sizeof(name), "p%d", i);
        CHECK(TCL_DeleteCommand(tcl, name) && !TCL_DeleteCommand(tcl, name));
    }
    EVAL("llength [info commands {p[0-9]*}]", "0");
    EVAL("unset v4999; list [info exists v4999] [info exists v4998] [set v4999 again]", "0 1 again");

    // Tables shrink as their entries go, rather than keeping the memory of the most they held.
    CHECK(tcl->global.vars.size >= 2048);
    EVAL("for {set i 0} {$i < 5000} {incr i} {unset v$i}; info exists v10", "0");
    CHECK(tcl->global.vars.size <= 256);
    EVAL("for {set i 0} {$i < 3000} {incr i} {proc q$i {} {}}; llength [info commands {q[0-9]*}]", "3000");
    CHECK(tcl->commands.size >= 1024);
    for (int i = 0; i < 3000; i++) {
        char name[16];
        snprintf(name, sizeof(name), "q%d", i);
        CHECK(TCL_DeleteCommand(tcl, name));
    }
    CHECK(tcl->commands.size <= 256);
    EVAL("llength [info commands {q[0-9]*}]", "0");
    EVAL("info exists newvar", "0");
    EVAL("set newvar 1; info exists newvar", "1");
    EVAL("unset newvar; info exists newvar", "0");
    EVAL_ERROR("unset newvar", "can't unset \"newvar\": no such variable");
    EVAL("unset -nocomplain newvar", "");
    EVAL("incr fresh", "1");
    EVAL("incr fresh 10", "11");
    EVAL_ERROR("set word abc; incr word", "expected integer but got \"abc\"");
    EVAL("append text a b c", "abc");
    EVAL("set greeting hi; proc show {} {global greeting; unset greeting}; show; info exists greeting", "0");

    // The C API.
    CHECK(TCL_SetVar(tcl, "fromC", "42") == TCL_OK);

    // A value can be set from part of itself, and a short value reuses the memory of a longer one.
    CHECK(TCL_SetVar(tcl, "self", "abcdef") == TCL_OK && TCL_SetVar(tcl, "self", TCL_GetVar(tcl, "self") + 2) == TCL_OK);
    CHECK(strcmp(TCL_GetVar(tcl, "self"), "cdef") == 0);
    CHECK(TCL_SetVar(tcl, "self", TCL_GetVar(tcl, "self")) == TCL_OK && strcmp(TCL_GetVar(tcl, "self"), "cdef") == 0);
    CHECK(TCL_SetVar(tcl, "self", "x") == TCL_OK && strcmp(TCL_GetVar(tcl, "self"), "x") == 0);
    CHECK(TCL_UnsetVar(tcl, "self"));
    EVAL("expr {$fromC + 1}", "43");
    CHECK(strcmp(TCL_GetVar(tcl, "fromC"), "42") == 0);
    CHECK(TCL_UnsetVar(tcl, "fromC") == 1);
    CHECK(TCL_GetVar(tcl, "fromC") == NULL);

    int number = 0;
    int truth = 0;
    CHECK(TCL_ParseInt(tcl, " -0x10 ", &number) == TCL_OK && number == -16);
    CHECK(TCL_ParseInt(tcl, "2147483647", &number) == TCL_OK && number == INT_MAX);
    CHECK(TCL_ParseInt(tcl, "-2147483648", &number) == TCL_OK && number == INT_MIN);
    CHECK(TCL_ParseInt(tcl, "2147483648", &number) == TCL_ERROR);
    CHECK(TCL_ParseInt(tcl, "-2147483649", &number) == TCL_ERROR);
    CHECK(TCL_ParseInt(tcl, "0xffffffff", &number) == TCL_OK && number == -1);
    CHECK(TCL_ParseInt(tcl, "0xFF0000FF", &number) == TCL_OK && (unsigned int)number == 0xFF0000FFU);
    CHECK(TCL_ParseInt(tcl, "0x80000000", &number) == TCL_OK && number == INT_MIN);
    CHECK(TCL_ParseInt(tcl, "-0x80000000", &number) == TCL_OK && number == INT_MIN);
    CHECK(TCL_ParseInt(tcl, "-0xffffffff", &number) == TCL_OK && number == 1);
    CHECK(TCL_ParseInt(tcl, "0b11111111111111111111111111111111", &number) == TCL_OK && number == -1);
    CHECK(TCL_ParseInt(tcl, "0x100000000", &number) == TCL_ERROR);
    CHECK(TCL_ParseInt(tcl, "4294967295", &number) == TCL_ERROR);
    CHECK(TCL_ParseInt(tcl, "99999999999999999999", &number) == TCL_ERROR);
    CHECK(TCL_ParseInt(tcl, "1.5", &number) == TCL_ERROR);
    CHECK(strcmp(TCL_GetResult(tcl), "expected integer but got \"1.5\"") == 0);
    float real = 0.0f;
    CHECK(TCL_ParseFloat(tcl, "2.5", &real) == TCL_OK && real == 2.5f);
    CHECK(TCL_ParseFloat(tcl, "inf", &real) == TCL_ERROR);
    CHECK(TCL_ParseBoolean(tcl, "Yes", &truth) == TCL_OK && truth == 1);
    CHECK(TCL_ParseBoolean(tcl, "off", &truth) == TCL_OK && truth == 0);
    CHECK(TCL_ParseBoolean(tcl, "maybe", &truth) == TCL_ERROR);

    // TCL_ParseIntRange(), which leaves the number alone on error.
    CHECK(TCL_ParseIntRange(tcl, "1", 1, 10, NULL, &number) == TCL_OK && number == 1);
    CHECK(TCL_ParseIntRange(tcl, "0xA", 1, 10, NULL, &number) == TCL_OK && number == 10);
    CHECK(TCL_ParseIntRange(tcl, "0", 1, 10, NULL, &number) == TCL_ERROR && number == 10);
    CHECK(strcmp(TCL_GetResult(tcl), "expected integer from 1 to 10 but got \"0\"") == 0);
    CHECK(TCL_ParseIntRange(tcl, "0", 1, 10, "speed", &number) == TCL_ERROR && number == 10);
    CHECK(strcmp(TCL_GetResult(tcl), "speed must be from 1 to 10 but got \"0\"") == 0);
    CHECK(TCL_ParseIntRange(tcl, "11", 1, 10, NULL, &number) == TCL_ERROR && number == 10);
    CHECK(TCL_ParseIntRange(tcl, "ten", 1, 10, NULL, &number) == TCL_ERROR && number == 10);
    CHECK(strcmp(TCL_GetResult(tcl), "expected integer but got \"ten\"") == 0);
    CHECK(TCL_ParseIntRange(tcl, "-2147483648", INT_MIN, INT_MAX, NULL, &number) == TCL_OK && number == INT_MIN);
    CHECK(TCL_ParseIntRange(tcl, "5", 1, 10, NULL, NULL) == TCL_ERROR && TCL_ParseIntRange(tcl, NULL, 1, 10, NULL, &number) == TCL_ERROR);

    // TCL_GetIndex(), which leaves the index alone on error.
    static const char* const choices[] = {"left", "center", "right", "ride"};
    int choice = -1;
    CHECK(TCL_GetIndex(tcl, "center", choices, 4, "alignment", &choice) == TCL_OK && choice == 1);
    CHECK(TCL_GetIndex(tcl, "l", choices, 4, "alignment", &choice) == TCL_OK && choice == 0);
    CHECK(TCL_GetIndex(tcl, "up", choices, 4, "alignment", &choice) == TCL_ERROR && choice == 0);
    CHECK(strcmp(TCL_GetResult(tcl), "bad alignment \"up\": must be left, center, right, or ride") == 0);
    CHECK(TCL_GetIndex(tcl, "ri", choices, 4, "alignment", &choice) == TCL_ERROR && choice == 0);
    CHECK(strcmp(TCL_GetResult(tcl), "ambiguous alignment \"ri\": must be left, center, right, or ride") == 0);
    CHECK(TCL_GetIndex(tcl, "", choices, 2, "alignment", &choice) == TCL_ERROR);
    CHECK(strcmp(TCL_GetResult(tcl), "bad alignment \"\": must be left or center") == 0);
    CHECK(TCL_GetIndex(tcl, "x", choices, 1, "alignment", &choice) == TCL_ERROR);
    CHECK(strcmp(TCL_GetResult(tcl), "bad alignment \"x\": must be left") == 0);
    CHECK(TCL_GetIndex(tcl, NULL, choices, 4, "alignment", &choice) == TCL_ERROR && TCL_GetIndex(tcl, "left", choices, 4, "alignment", NULL) == TCL_ERROR);
    CHECK(TCL_GetIndex(NULL, "right", choices, 4, "alignment", &choice) == TCL_OK && choice == 2);
    CHECK(TCL_GetIndex(NULL, "up", choices, 4, "alignment", &choice) == TCL_ERROR && TCL_ParseIntRange(NULL, "5", 1, 2, NULL, &number) == TCL_ERROR);
}

static void test_commands(TCL* tcl) {
    static int one = 1;
    static int ten = 10;
    deleted = 0;
    CHECK(TCL_CreateCommand(tcl, "hello", test_hello, &one, test_delete) == TCL_OK);
    EVAL("hello Rob", "Hello, Rob! (1)");
    EVAL_ERROR("hello", "wrong # args: should be \"hello name\"");

    // Replacing a command frees its userdata.
    CHECK(TCL_CreateCommand(tcl, "hello", test_hello, &ten, test_delete) == TCL_OK);
    CHECK(deleted == 1);
    EVAL("hello you", "Hello, you! (10)");
    CHECK(TCL_DeleteCommand(tcl, "hello"));
    CHECK(deleted == 11);
    CHECK(!TCL_DeleteCommand(tcl, "hello"));
    EVAL_ERROR("hello", "invalid command name \"hello\"");

    // puts, through the output function.
    output[0] = '\0';
    TCL_SetOutput(tcl, test_output, NULL);
    EVAL("puts hello; puts -nonewline {a b}; puts stdout !", "");
    CHECK(strcmp(output, "hello\na b!\n") == 0);
    TCL_SetOutput(tcl, NULL, NULL);
    EVAL("puts silent", "");

    // puts stderr, through the error output function.
    output[0] = '\0';
    TCL_SetErrorOutput(tcl, test_output, NULL);
    EVAL("puts stderr oops; puts -nonewline stderr !; puts not-error", "");
    CHECK(strcmp(output, "oops\n!") == 0);
    TCL_SetErrorOutput(tcl, NULL, NULL);
    EVAL("puts stderr silent", "");
    EVAL_ERROR("puts nowhere hello", "can not find channel named \"nowhere\"");

    // gets, through the input function, with a line longer than one read.
    char input[700] = "hello\nwindows\r\n\n";
    size_t start = strlen(input);
    memset(input + start, 'x', 600);
    memcpy(input + start + 600, "\nlast", 6);
    const char* cursor = input;
    TCL_SetInput(tcl, test_input, &cursor);
    EVAL("gets stdin", "hello");
    EVAL("list [gets stdin line] $line", "7 windows");
    EVAL("list [gets stdin line] $line", "0 {}");
    EVAL("string length [gets stdin]", "600");
    EVAL("list [gets stdin line] $line", "4 last");
    EVAL("list [gets stdin line] $line", "-1 {}");
    EVAL("gets stdin", "");
    TCL_SetInput(tcl, NULL, NULL);
    EVAL("gets stdin", "");
    EVAL_ERROR("gets", "wrong # args: should be \"gets channel ?varName?\"");
    EVAL_ERROR("gets nope", "can not find channel named \"nope\"");
    EVAL_ERROR("gets stdout", "channel \"stdout\" wasn't opened for reading");

    int data = 7;
    TCL_SetUserData(tcl, &data);
    CHECK(TCL_GetUserData(tcl) == &data);

    CHECK(TCL_EvalExpr(tcl, "6 * 7") == TCL_OK);
    CHECK(strcmp(TCL_GetResult(tcl), "42") == 0);
    CHECK(TCL_SetResultInt(tcl, -5) == TCL_OK && strcmp(TCL_GetResult(tcl), "-5") == 0);
    CHECK(TCL_Error(tcl, "bad %s", "thing") == TCL_ERROR && strcmp(TCL_GetResult(tcl), "bad thing") == 0);
    CHECK(TCL_GetVersion() == MICROTCL_VERSION);

    // Typed results.
    CHECK(TCL_SetResultFloat(tcl, 2.0f) == TCL_OK && strcmp(TCL_GetResult(tcl), "2.0") == 0);
    CHECK(TCL_SetResultFloat(tcl, 1e20f) == TCL_OK && strcmp(TCL_GetResult(tcl), "1e+20") == 0);
    CHECK(TCL_SetResultFloat(tcl, 1e16f) == TCL_OK && strcmp(TCL_GetResult(tcl), "10000000272564224.0") == 0);
    CHECK(TCL_SetResultFloat(tcl, 1234.5f) == TCL_OK && strcmp(TCL_GetResult(tcl), "1234.5") == 0);
    CHECK(TCL_SetResultFloat(tcl, -0.00025f) == TCL_OK && strcmp(TCL_GetResult(tcl), "-0.00025") == 0);
    CHECK(TCL_SetResultFloat(tcl, 0.1f) == TCL_OK && strcmp(TCL_GetResult(tcl), "0.1") == 0);
    CHECK(TCL_SetResultFloat(tcl, 1.0f / 3.0f) == TCL_OK && strcmp(TCL_GetResult(tcl), "0.33333334") == 0);
    CHECK(TCL_SetResultFloat(tcl, 3.4028235e38f) == TCL_OK && strcmp(TCL_GetResult(tcl), "3.4028235e+38") == 0);
    CHECK(TCL_SetResultBoolean(tcl, 5) == TCL_OK && strcmp(TCL_GetResult(tcl), "1") == 0);
    CHECK(TCL_SetResultBoolean(tcl, 0) == TCL_OK && strcmp(TCL_GetResult(tcl), "0") == 0);

    // Typed variables.
    CHECK(TCL_SetVarInt(tcl, "typed", -5) == TCL_OK && strcmp(TCL_GetVar(tcl, "typed"), "-5") == 0);
    CHECK(TCL_SetVarFloat(tcl, "typed", 2.0f) == TCL_OK && strcmp(TCL_GetVar(tcl, "typed"), "2.0") == 0);
    CHECK(TCL_SetVarFloat(tcl, "typed", 0.1f) == TCL_OK && strcmp(TCL_GetVar(tcl, "typed"), "0.1") == 0);
    EVAL("expr {$typed * 2}", "0.2");
    CHECK(TCL_SetVarInt(tcl, NULL, 1) == TCL_ERROR);
    int typedInt = 0;
    float typedFloat = 0.0f;
    CHECK(TCL_SetVarInt(tcl, "typed", -5) == TCL_OK && TCL_GetVarInt(tcl, "typed", &typedInt) == TCL_OK && typedInt == -5);
    CHECK(TCL_GetVarFloat(tcl, "typed", &typedFloat) == TCL_OK && typedFloat == -5.0f);
    CHECK(TCL_SetVarFloat(tcl, "typed", 1.5f) == TCL_OK && TCL_GetVarFloat(tcl, "typed", &typedFloat) == TCL_OK && typedFloat == 1.5f);
    CHECK(TCL_GetVarInt(tcl, "typed", &typedInt) == TCL_ERROR && strcmp(TCL_GetResult(tcl), "expected integer but got \"1.5\"") == 0);
    CHECK(TCL_GetVarInt(tcl, "missing", &typedInt) == TCL_ERROR && strcmp(TCL_GetResult(tcl), "can't read \"missing\": no such variable") == 0);
    CHECK(TCL_GetVarFloat(tcl, "missing", &typedFloat) == TCL_ERROR && strcmp(TCL_GetResult(tcl), "can't read \"missing\": no such variable") == 0);
    CHECK(TCL_GetVarInt(tcl, NULL, &typedInt) == TCL_ERROR);
    int typedBoolean = 0;
    CHECK(TCL_SetVarBoolean(tcl, "typed", 5) == TCL_OK && strcmp(TCL_GetVar(tcl, "typed"), "1") == 0);
    CHECK(TCL_GetVarBoolean(tcl, "typed", &typedBoolean) == TCL_OK && typedBoolean == 1);
    CHECK(TCL_SetVarBoolean(tcl, "typed", 0) == TCL_OK && TCL_GetVarBoolean(tcl, "typed", &typedBoolean) == TCL_OK && typedBoolean == 0);
    CHECK(TCL_SetVar(tcl, "typed", "yes") == TCL_OK && TCL_GetVarBoolean(tcl, "typed", &typedBoolean) == TCL_OK && typedBoolean == 1);
    CHECK(TCL_SetVar(tcl, "typed", "maybe") == TCL_OK && TCL_GetVarBoolean(tcl, "typed", &typedBoolean) == TCL_ERROR);
    CHECK(strcmp(TCL_GetResult(tcl), "expected boolean value but got \"maybe\"") == 0);
    CHECK(TCL_GetVarBoolean(tcl, "missing", &typedBoolean) == TCL_ERROR && strcmp(TCL_GetResult(tcl), "can't read \"missing\": no such variable") == 0);
    // Typed results, read back.
    int whole = 0;
    float single = 0.0f;
    CHECK(TCL_EvalExpr(tcl, "6 * 7") == TCL_OK && TCL_GetResultInt(tcl, &whole) == TCL_OK && whole == 42);
    CHECK(TCL_EvalExpr(tcl, "1.5 * 2") == TCL_OK && TCL_GetResultFloat(tcl, &single) == TCL_OK && single == 3.0f);
    CHECK(TCL_SetResult(tcl, "yes") == TCL_OK && TCL_GetResultBoolean(tcl, &whole) == TCL_OK && whole == 1);
    TCL_SetResult(tcl, "abc");
    CHECK(TCL_GetResultInt(tcl, &whole) == TCL_ERROR && strcmp(TCL_GetResult(tcl), "expected integer but got \"abc\"") == 0);
    TCL_SetResult(tcl, "abc");
    CHECK(TCL_GetResultFloat(tcl, &single) == TCL_ERROR && strcmp(TCL_GetResult(tcl), "expected floating-point number but got \"abc\"") == 0);
    TCL_SetResult(tcl, "abc");
    CHECK(TCL_GetResultBoolean(tcl, &whole) == TCL_ERROR && strcmp(TCL_GetResult(tcl), "expected boolean value but got \"abc\"") == 0);

    // A result made from the result itself, both short and longer than a small buffer.
    TCL_SetResult(tcl, "abc");
    CHECK(TCL_SetResult(tcl, TCL_GetResult(tcl)) == TCL_OK && strcmp(TCL_GetResult(tcl), "abc") == 0);
    CHECK(TCL_SetResultFormat(tcl, "<%s>", TCL_GetResult(tcl)) == TCL_OK && strcmp(TCL_GetResult(tcl), "<abc>") == 0);
    CHECK(TCL_Error(tcl, "failed: %s", TCL_GetResult(tcl)) == TCL_ERROR && strcmp(TCL_GetResult(tcl), "failed: <abc>") == 0);
    CHECK(TCL_Eval(tcl, "string repeat x 300") == TCL_OK);
    CHECK(TCL_SetResultFormat(tcl, "<%s>", TCL_GetResult(tcl)) == TCL_OK && strlen(TCL_GetResult(tcl)) == 302);
    CHECK(strncmp(TCL_GetResult(tcl), "<x", 2) == 0 && strcmp(strchr(TCL_GetResult(tcl), '>'), ">") == 0);

    // A result made from part of the result, which overlaps it. strchr() finds the part, as GCC
    // warns about an offset past "", which it thinks the result could be.
    TCL_SetResult(tcl, "abcdef");
    CHECK(TCL_SetResult(tcl, strchr(TCL_GetResult(tcl), 'b')) == TCL_OK && strcmp(TCL_GetResult(tcl), "bcdef") == 0);
    CHECK(TCL_SetResult(tcl, strchr(TCL_GetResult(tcl), '\0')) == TCL_OK && strcmp(TCL_GetResult(tcl), "") == 0);
    TCL_SetResult(tcl, "abcdef");
    CHECK(TCL_SetResultFormat(tcl, "<%s>", strchr(TCL_GetResult(tcl), 'c')) == TCL_OK && strcmp(TCL_GetResult(tcl), "<cdef>") == 0);
    CHECK(TCL_Error(tcl, "failed: %s", strchr(TCL_GetResult(tcl), 'c')) == TCL_ERROR && strcmp(TCL_GetResult(tcl), "failed: cdef>") == 0);
    CHECK(TCL_Eval(tcl, "set overlap [string repeat x 100][string repeat y 200]") == TCL_OK);
    CHECK(TCL_SetResultFormat(tcl, "<%s>", strchr(TCL_GetResult(tcl), 'y')) == TCL_OK && strlen(TCL_GetResult(tcl)) == 202);

    // Without an interpreter, they fail rather than crash.
    CHECK(TCL_SetResult(NULL, "x") == TCL_ERROR && TCL_SetResultFormat(NULL, "%d", 1) == TCL_ERROR && TCL_SetResultInt(NULL, 1) == TCL_ERROR);
    CHECK(TCL_SetResultFloat(NULL, 1.0f) == TCL_ERROR && TCL_SetResultBoolean(NULL, 1) == TCL_ERROR);
    CHECK(TCL_Error(NULL, "x") == TCL_ERROR && TCL_WrongArgs(NULL, "x") == TCL_ERROR);
    CHECK(TCL_ParseInt(NULL, "abc", &whole) == TCL_ERROR && TCL_ParseInt(NULL, "12", &whole) == TCL_OK && whole == 12);
    CHECK(TCL_ParseFloat(NULL, "abc", &single) == TCL_ERROR && TCL_ParseBoolean(NULL, "abc", &whole) == TCL_ERROR);
    CHECK(TCL_GetResultInt(NULL, &whole) == TCL_ERROR && TCL_GetResultFloat(NULL, &single) == TCL_ERROR && TCL_GetResultBoolean(NULL, &whole) == TCL_ERROR);
    CHECK(TCL_GetVarInt(NULL, "x", &whole) == TCL_ERROR && TCL_GetVarFloat(NULL, "x", &single) == TCL_ERROR && TCL_GetVarBoolean(NULL, "x", &whole) == TCL_ERROR);
    CHECK(TCL_SetVarInt(NULL, "x", 1) == TCL_ERROR && TCL_SetVarFloat(NULL, "x", 1.0f) == TCL_ERROR && TCL_SetVarBoolean(NULL, "x", 1) == TCL_ERROR);
    CHECK(TCL_CreateCommand(NULL, "x", test_hello, NULL, NULL) == TCL_ERROR);
    TCL_SetCommandLimit(NULL, 1);
    int splitCount = 0;
    CHECK(TCL_SplitList(NULL, "a b", &splitCount) == NULL);

    CHECK(TCL_WrongArgs(tcl, "hello name") == TCL_ERROR && strcmp(TCL_GetResult(tcl), "wrong # args: should be \"hello name\"") == 0);
    CHECK(TCL_WrongArgs(tcl, NULL) == TCL_ERROR && strcmp(TCL_GetResult(tcl), "wrong # args: should be \"\"") == 0);

    // The command limit stops a script that runs for too long, even when it's caught.
    TCL_SetCommandLimit(tcl, 1000);
    EVAL_ERROR("while {1} {}", "command count limit exceeded");
    EVAL_ERROR("for {} {1} {} {}", "command count limit exceeded");
    EVAL_ERROR("set i 0\nwhile {1} {incr i}", "command count limit exceeded");
    CHECK(TCL_GetErrorLine(tcl) == 2);
    EVAL_ERROR("catch {while {1} {}}", "command count limit exceeded");
    EVAL_ERROR("while {1} {catch {while {1} {}}}", "command count limit exceeded");
    EVAL_ERROR("proc spin {} {while {1} {}}; catch {spin} msg; set msg", "command count limit exceeded");
    CHECK(TCL_EvalExpr(tcl, "[while {1} {}]") == TCL_ERROR && strcmp(TCL_GetResult(tcl), "command count limit exceeded") == 0);
    // Each evaluation starts counting again, and a script within the limit runs.
    EVAL("set i 0; while {$i < 100} {incr i}; set i", "100");
    EVAL("catch {error oops} msg; set msg", "oops");
    TCL_SetCommandLimit(tcl, 3);
    EVAL("set a 1; set b 2", "2");
    EVAL_ERROR("set a 1; set b 2; set c 3", "command count limit exceeded");
    TCL_SetCommandLimit(tcl, 0);
    EVAL("set i 0; while {$i < 5000} {incr i}; set i", "5000");

    // The string limit stops a string from growing, wherever it's made.
    TCL_SetStringLimit(tcl, 64);
    EVAL("set s {}; for {set i 0} {$i < 64} {incr i} {append s x}; string length $s", "64");
    EVAL_ERROR("append s x", "string too long");
    EVAL_ERROR("lappend s x", "string too long");
    EVAL_ERROR("append new [string repeat x 40] [string repeat x 40]", "string too long");
    EVAL("string length $s; info exists new", "0");
    EVAL("string length $s", "64");
    EVAL("string equal $s $s", "1");
    EVAL_ERROR("string equal $s ${s}x", "string too long");
    EVAL_ERROR("set t {}; while {1} {append t abcdefgh}", "string too long");
    EVAL_ERROR("string repeat x 65", "string too long");
    EVAL("string length [string repeat x 64]", "64");
    EVAL_ERROR("set big \"$s$s\"", "string too long");
    EVAL_ERROR("list $s $s", "string too long");
    EVAL_ERROR("concat $s $s", "string too long");
    EVAL_ERROR("format %100d 1", "string too long");
    EVAL_ERROR("expr {\"$s$s\" eq {}}", "string too long");
    EVAL_ERROR("proc all {args} {return $args}; all $s $s", "string too long");
    TCL_SetStringLimit(tcl, 0);
    EVAL("string length [string repeat x 5000]", "5000");

    // A big result is freed by the next command, rather than kept.
    EVAL("string length [string repeat x 5000]", "5000");
    CHECK(tcl->result.capacity <= 1024);
    EVAL("set big [string repeat x 5000]; set y 1", "1");
    CHECK(tcl->result.capacity <= 1024);
    EVAL("unset big", "");
    EVAL("string length \"$s$s\"", "128");

    // The depth limit stops scripts from nesting too deeply.
    TCL_SetDepthLimit(tcl, 20);
    EVAL("proc down {n} {if {$n > 0} {down [expr {$n - 1}]}; return done}; down 3", "done");
    EVAL_ERROR("down 100", "too many nested evaluations (infinite loop?)");
    EVAL_ERROR("proc forever {} {forever}; forever", "too many nested evaluations (infinite loop?)");

    // So do expressions and variable indexes, which would otherwise run out of C stack.
    EVAL("expr {((((1 + 2))))}", "3");
    EVAL_ERROR("expr {((((((((((((((((((((((((1))))))))))))))))))))))))}", "too many nested evaluations (infinite loop?)");
    EVAL_ERROR("expr {!!!!!!!!!!!!!!!!!!!!!!!!!1}", "too many nested evaluations (infinite loop?)");
    EVAL_ERROR("expr {-------------------------1}", "too many nested evaluations (infinite loop?)");
    EVAL_ERROR("expr {1?1?1?1?1?1?1?1?1?1?1?1?1?1?1?1?1?1?1?1?1?1?1?1?1:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0:0}", "too many nested evaluations (infinite loop?)");
    EVAL("set a(x) x; set a($a($a($a(x))))", "x");
    EVAL_ERROR("set y $a($a($a($a($a($a($a($a($a($a($a($a($a($a($a($a($a($a($a($a($a($a($a($a($a(x)))))))))))))))))))))))))", "too many nested evaluations (infinite loop?)");
    EVAL("expr {1 - 2 - 3 + 4 * 5 / 2 % 7 << 1 | 1 & 3}", "-1");
    TCL_SetDepthLimit(tcl, 1);
    EVAL("expr {1 + 2}", "3");
    EVAL_ERROR("expr {(1 + 2)}", "too many nested evaluations (infinite loop?)");
    TCL_SetDepthLimit(tcl, 0);
    EVAL("down 100", "done");
    TCL_SetDepthLimit(NULL, 1);
    TCL_SetStringLimit(NULL, 1);

    CHECK(TCL_ParseFloat(tcl, "1.5", &single) == TCL_OK && single == 1.5f);
    CHECK(TCL_ParseFloat(tcl, "-2", &single) == TCL_OK && single == -2.0f);
    CHECK(TCL_ParseFloat(tcl, "1e39", &single) == TCL_ERROR);
    CHECK(strcmp(TCL_GetResult(tcl), "floating-point value \"1e39\" too large for a float") == 0);
    CHECK(TCL_ParseFloat(tcl, "abc", &single) == TCL_ERROR);
}

/* Evaluates a script with a name, passing on its error, like a command that runs a file. */
static TCL_Result test_source(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)userdata;
    if (TCL_CheckArgs(tcl, argc, 2, 2, "source name script") != TCL_OK) {
        return TCL_ERROR;
    }
    return TCL_EvalNamed(tcl, argv[2], argv[1]);
}

/* Evaluates a script, failing with an error of its own when it fails. */
static TCL_Result test_wrap(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)argc;
    (void)userdata;
    if (TCL_Eval(tcl, argv[1]) != TCL_OK) {
        return TCL_Error(tcl, "wrapped: %s", TCL_GetResult(tcl));
    }
    return TCL_OK;
}

static TCL_Result test_stop(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)argc;
    (void)argv;
    (void)userdata;
    return TCL_Stop(tcl);
}

static TCL_Result test_pair(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)argc;
    (void)userdata;
    return TCL_SetResultList(tcl, 2, argv + 1);
}

/* What the trace saw, like "steps.tcl:2:puts|". */
static char traced[256];

static TCL_Result test_trace(TCL* tcl, const char* name, int line, int argc, const char* argv[], void* userdata) {
    (void)tcl;
    (void)argc;
    size_t used = strlen(traced);
    snprintf(traced + used, sizeof(traced) - used, "%s:%d:%s|", (name != NULL) ? name : "-", line, argv[0]);
    // Stops at a command called halt, like a debugger's breakpoint.
    if (userdata != NULL && strcmp(argv[0], "halt") == 0) {
        return TCL_Stop(tcl);
    }
    return TCL_OK;
}

static void test_integration(TCL* tcl) {
    // TCL_CheckArgs()
    CHECK(TCL_CheckArgs(tcl, 2, 1, 2, "greet name ?greeting?") == TCL_OK);
    CHECK(TCL_CheckArgs(tcl, 3, 1, 2, "greet name ?greeting?") == TCL_OK);
    CHECK(TCL_CheckArgs(tcl, 1, 1, 2, "greet name ?greeting?") == TCL_ERROR);
    CHECK(strcmp(TCL_GetResult(tcl), "wrong # args: should be \"greet name ?greeting?\"") == 0);
    CHECK(TCL_CheckArgs(tcl, 4, 1, 2, "greet name ?greeting?") == TCL_ERROR);
    CHECK(TCL_CheckArgs(tcl, 100, 0, -1, "any ?arg ...?") == TCL_OK);

    // TCL_CreateCommands(), and TCL_SetResultList() quoting what needs it.
    static const TCL_CommandDef commands[] = {
        {"source", test_source, NULL},
        {"wrap", test_wrap, NULL},
        {"stop", test_stop, NULL},
        {"pair", test_pair, NULL},
    };
    CHECK(TCL_CreateCommands(tcl, commands, 4) == TCL_OK);
    EVAL("pair a {b c}", "a {b c}");
    EVAL("lindex [pair a {b c}] 1", "b c");

    // Names: an error passed on keeps the name and line of the script it's in, and an error of a
    // command's own is on the command's line.
    CHECK(TCL_EvalNamed(tcl, "set a 1\nnope", "main.tcl") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 2 && strcmp(TCL_GetErrorName(tcl), "main.tcl") == 0);
    CHECK(TCL_EvalNamed(tcl, "set a 1\nsource inner.tcl {set b 2\n\nnope}", "main.tcl") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3 && strcmp(TCL_GetErrorName(tcl), "inner.tcl") == 0);
    CHECK(TCL_EvalNamed(tcl, "set a 1\n\nwrap {set b 2\nnope}", "main.tcl") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3 && strcmp(TCL_GetErrorName(tcl), "main.tcl") == 0);
    CHECK(strcmp(TCL_GetResult(tcl), "wrapped: invalid command name \"nope\"") == 0);
    CHECK(TCL_EvalNamed(tcl, "proc fails {} {\n  set a 1\n  nope\n}\nfails", "procs.tcl") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3 && strcmp(TCL_GetErrorName(tcl), "procs.tcl") == 0);
    CHECK(TCL_Eval(tcl, "nope") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 1 && strcmp(TCL_GetErrorName(tcl), "") == 0);
    CHECK(TCL_EvalNamed(tcl, "set a 1", "main.tcl") == TCL_OK);
    CHECK(TCL_GetErrorLine(tcl) == 0 && strcmp(TCL_GetErrorName(tcl), "") == 0);
    CHECK(strcmp(TCL_GetErrorName(NULL), "") == 0);

    // TCL_Stop() can't be caught, by catch, a loop or a procedure, and evaluating again works.
    CHECK(TCL_Eval(tcl, "set stopped 0\ncatch {stop}\nset stopped 1") == TCL_STOP);
    CHECK(strcmp(TCL_GetVar(tcl, "stopped"), "0") == 0);
    CHECK(TCL_Eval(tcl, "proc p {} {while 1 {foreach x {1 2} {catch {stop}}}}; p; set stopped 2") == TCL_STOP);
    CHECK(strcmp(TCL_GetVar(tcl, "stopped"), "0") == 0);
    CHECK(TCL_Eval(tcl, "source inner.tcl {stop}; set stopped 3") == TCL_STOP);
    CHECK(TCL_EvalExpr(tcl, "[stop] + 1") == TCL_STOP);
    EVAL("set stopped 4", "4");

    // The trace, with the name and line of each command, even within a loop's body.
    traced[0] = '\0';
    TCL_SetTrace(tcl, test_trace, NULL);
    CHECK(TCL_EvalNamed(tcl, "set a 1\nforeach x {1 2} {\n  set y $x\n}\nsource inner.tcl {\nset z 3}", "steps.tcl") == TCL_OK);
    CHECK(strcmp(traced, "steps.tcl:1:set|steps.tcl:2:foreach|steps.tcl:3:set|steps.tcl:3:set|steps.tcl:5:source|inner.tcl:2:set|") == 0);

    // Within a procedure too, and where the line can't be known, like in eval, the line it's within.
    traced[0] = '\0';
    CHECK(TCL_EvalNamed(tcl, "proc traced {} {\n  set q 1\n  eval {set r 2}\n}\ntraced", "procs.tcl") == TCL_OK);
    CHECK(strcmp(traced, "procs.tcl:1:proc|procs.tcl:5:traced|procs.tcl:2:set|procs.tcl:3:eval|procs.tcl:3:set|") == 0);
    traced[0] = '\0';
    TCL_SetTrace(tcl, test_trace, &traced);
    CHECK(TCL_Eval(tcl, "set a 1\nhalt\nset a 2") == TCL_STOP);
    CHECK(strcmp(traced, "-:1:set|-:2:halt|") == 0);
    TCL_SetTrace(tcl, NULL, NULL);
    EVAL("set a", "1");

    CHECK(TCL_DeleteCommand(tcl, "source") && TCL_DeleteCommand(tcl, "wrap") && TCL_DeleteCommand(tcl, "stop") && TCL_DeleteCommand(tcl, "pair"));

    // Completeness, for a shell.
    CHECK(TCL_IsComplete("set x 1"));
    CHECK(TCL_IsComplete(""));
    CHECK(TCL_IsComplete("proc f {} {\n  return 1\n}"));
    CHECK(!TCL_IsComplete("proc f {} {\n  return 1"));
    CHECK(!TCL_IsComplete("set x [list a"));
    CHECK(!TCL_IsComplete("set x \"abc"));
    CHECK(!TCL_IsComplete("set x \"a[list b\""));
    CHECK(!TCL_IsComplete("set x 1 \\"));
    CHECK(!TCL_IsComplete("set x \\\n"));
    CHECK(!TCL_IsComplete("set x a\\\n"));
    CHECK(!TCL_IsComplete("# a comment \\\n"));
    CHECK(TCL_IsComplete("set x \\\n1\n"));
    CHECK(TCL_IsComplete("set x a\\\\\n"));
    CHECK(TCL_IsComplete("set x {a\\}b}"));
    CHECK(TCL_IsComplete("# a comment {"));
    CHECK(!TCL_IsComplete("# a comment \\"));
    CHECK(TCL_IsComplete("set x \"[list {a b}]\""));
    CHECK(!TCL_IsComplete(NULL));

    // Brackets nested too deeply are left for the evaluation to report, rather than using up the C stack.
    static char deep[20001];
    for (int i = 0; i < 10000; i++) {
        deep[i] = '[';
        deep[10000 + i] = ']';
    }
    CHECK(TCL_IsComplete(deep));
}

static void test_switch(TCL* tcl) {
    EVAL("switch b {a {set r A} b {set r B} default {set r D}}", "B");
    EVAL("switch z {a {set r A} default {set r D}}", "D");
    EVAL("switch z {a {set r A}}", "");
    EVAL("switch b a {set r A} b {set r B}", "B");
    EVAL("switch -glob abc {a* {set r 1} default {set r 2}}", "1");
    EVAL("switch -exact a* {a* {set r 1} default {set r 2}}", "1");
    EVAL("switch -- -x -x {set r X} default {set r D}", "X");
    EVAL("switch b {a - b - c {set r ABC} d {set r D}}", "ABC");
    EVAL("switch a {default {set r 1} a {set r 2}}", "2");
    EVAL("switch default {default {set r 1}}", "1");
    EVAL_ERROR("switch c {a - b - c -}", "no body specified for pattern \"c\"");
    EVAL_ERROR("switch b {a {} b}", "extra switch pattern with no body");
    EVAL_ERROR("switch -regexp a {a {set r 1}}", "bad option \"-regexp\": must be -exact, -glob, or --");
    EVAL_ERROR("switch x", "wrong # args: should be \"switch ?-option ...? string ?pattern body ...? ?default body?\"");
}

static void test_info(TCL* tcl) {
    EVAL("info commands se?", "set");
    EVAL("info commands nonexist*", "");
    EVAL("expr {[llength [info commands]] > 30}", "1");
    EVAL("list [info complete {set x [}] [info complete {set x 1}]", "0 1");
    EVAL("set known 1; list [info exists known] [info exists unknown]", "1 0");
    EVAL("list [info ex known] [info comm se?] [info compl {set x [}]", "1 set 0");
    EVAL_ERROR("info c", "unknown or ambiguous subcommand \"c\": must be commands, complete, or exists");
    EVAL_ERROR("info complete", "wrong # args: should be \"info complete command\"");
    EVAL_ERROR("info exists a b", "wrong # args: should be \"info exists varName\"");
    EVAL_ERROR("info bogus", "unknown or ambiguous subcommand \"bogus\": must be commands, complete, or exists");
}

static void test_scopes(TCL* tcl) {
    EVAL("proc inc {name} {upvar $name v; incr v}; set n 5; inc n; set n", "6");
    EVAL("proc setit {} {upvar 1 made m; set m 7}; setit; set made", "7");
    EVAL("proc g {} {upvar #0 gv x; set x 9}; g; set gv", "9");
    EVAL("proc a {} {b}; proc b {} {upvar 2 top t; set t 3}; a; set top", "3");
    EVAL("proc outer {} {set loc 1; inner; set loc}; proc inner {} {upvar loc l; incr l 10}; outer", "11");
    EVAL("proc arr {} {upvar ar(k) e; set e v}; arr; set ar(k)", "v");
    EVAL("proc noexist {} {upvar zzz q; info exists q}; noexist", "0");
    EVAL("proc relink {} {upvar a1 x; upvar b1 x; set x 1}; relink; set b1", "1");
    EVAL_ERROR("upvar 0 xx xx", "can't upvar from variable to itself");
    EVAL_ERROR("proc u {} {upvar 5 x y}; u", "bad level \"5\"");
    EVAL_ERROR("proc u3 {} {set y 1; upvar 1 x y}; u3", "variable \"y\" already exists");

    // Unsetting frees a variable, unless something links to it, so its memory doesn't grow.
    EVAL("set churn 0; for {set i 0} {$i < 100} {incr i} {set u($i) $i; unset u($i)}", "");
    long before = test_allocations;
    EVAL("for {set i 0} {$i < 1000} {incr i} {set u($i) $i; unset u($i)}", "");
    CHECK(test_allocations == before);
    EVAL("proc keep {} {global kept; set kept 1}; keep; unset kept; info exists kept", "0");
    EVAL("keep; set kept", "1");
    EVAL("proc lk {} {upvar 1 lv l; unset l; set l 2}; proc lo {} {set lv 1; lk; set lv}; lo", "2");
    EVAL("proc la {} {set a 1; upvar 0 a b; unset a; set b 3; set a}; la", "3");

    // global and upvar link arrays too, so their elements are the linked array's.
    EVAL("set gd(hall) H; proc ga {} {global gd; set gd(new) N; incr gd(count); list $gd(hall) [info exists gd(none)]}; list [ga] $gd(new) $gd(count)", "{H 0} N 1");
    EVAL("proc gu {} {global gd; unset gd(new); lappend gd(hall) x}; gu; list [info exists gd(new)] $gd(hall)", "0 {H x}");
    EVAL("proc ui {name} {upvar 1 $name arr; incr arr(n)}; proc uo {} {set counts(n) 5; ui counts; set counts(n)}; uo", "6");
    EVAL("proc u1 {} {global ga1; u2}; proc u2 {} {upvar 1 ga1 q; set q(w) deep}; u1; set ga1(w)", "deep");
    EVAL("proc u0 {} {upvar 0 ur us; set us(1) a; set ur(1)}; u0", "a");
    EVAL("set {gk(a b)} sp; proc gs {} {global gk; set k \"a b\"; set gk($k)}; gs", "sp");

    // ::names are global, either side of upvar, and global ::name links the local name.
    EVAL("proc gz {} {upvar 1 y ::z; set ::z 7}; gz; list $y $z", "7 7");
    EVAL("set gx 0; proc gl {} {global ::gx; set gx 5}; gl; set gx", "5");
    EVAL_ERROR("proc gs {} {upvar #0 x ::x}; gs", "can't upvar from variable to itself");

    // Links that would go around in a circle fail, rather than looking up forever.
    EVAL_ERROR("proc circle {} {upvar 0 a b; upvar 0 b a}; circle", "can't upvar from variable to itself");
    EVAL_ERROR("proc circle3 {} {upvar 0 a b; upvar 0 b c; upvar 0 c a}; circle3", "can't upvar from variable to itself");

    EVAL("proc lv {} {uplevel {set fromup 42}}; lv; set fromup", "42");
    EVAL("proc lv2 {} {uplevel 1 set fromup2 43}; lv2; set fromup2", "43");
    EVAL("proc lv3 {} {lv4}; proc lv4 {} {uplevel #0 {set g0 1}; uplevel 2 {set g1 2}}; lv3; list $g0 $g1", "1 2");
    EVAL("proc repeat {n body} {for {set i 0} {$i < $n} {incr i} {uplevel 1 $body}}; set c 0; repeat 3 {incr c}; set c", "3");
    EVAL("uplevel #0 {set gg 5}; set gg", "5");
    EVAL("proc e {} {uplevel 1 {error boom}}; catch e m; set m", "boom");
    EVAL_ERROR("uplevel 1 {set x 1}", "bad level \"1\"");

    // A variable unset while something links to it keeps its place, so the link still works.
    EVAL("proc un {} {set x 1; upvar 0 x y; unset x; set y 2; set x}; un", "2");
    EVAL("proc un2 {} {upvar 1 x y; uplevel 1 {unset x}; set y 3}; proc un1 {} {set x 1; un2; set x}; un1", "3");
    EVAL("proc un3 {} {set x 1; unset x; upvar 1 gv x; set x 4}; un3; set gv", "4");
    EVAL("proc un4 {} {set gw 1; unset gw; global gw; set gw 5}; un4; set gw", "5");
    EVAL("set ::colons 6; proc co {} {incr ::colons}; co; list $colons [info exists ::colons] [info exists ::nope]", "7 1 0");
    EVAL_ERROR("uplevel", "wrong # args: should be \"uplevel ?level? command ?arg ...?\"");
}

/* Calls the command named by its first argument with the rest, like an application calling a procedure. */
static TCL_Result test_call(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)userdata;
    return TCL_Call(tcl, argc - 1, argv + 1);
}

/* Calls itself with TCL_Call(), forever. */
static TCL_Result test_recurse(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)argc;
    (void)userdata;
    return TCL_Call(tcl, 1, argv);
}

/* Files for source, in memory, as a list of names and contents ending with NULL. */
static const char* const test_files[] = {
    "a.tcl", "set x 1\nset y 2",
    "return.tcl", "set r 1\nreturn done\nset r 2",
    "outer.tcl", "set o 1\nsource inner.tcl",
    "inner.tcl", "set i 1\n\nnope",
    "lib.tcl", "proc fails {} {\n  error oops\n}",
    NULL,
};

static TCL_Result test_read_file(TCL* tcl, const char* path, void* userdata) {
    (void)userdata;
    for (int i = 0; test_files[i] != NULL; i += 2) {
        if (strcmp(test_files[i], path) == 0) {
            return TCL_SetResult(tcl, test_files[i + 1]);
        }
    }
    return TCL_Error(tcl, "couldn't read file \"%s\": no such file or directory", path);
}

/* A source that replaces the built-in one, like one that finds files relative to the script. */
static TCL_Result test_own_source(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)argc;
    (void)userdata;
    return TCL_SetResultFormat(tcl, "own %s", argv[1]);
}

/* Formats the error into a buffer, for checking. */
static const char* test_format_error(TCL* tcl) {
    static char message[256];
    int length = TCL_FormatError(tcl, message, sizeof(message));
    return (length >= 0 && (size_t)length < sizeof(message)) ? message : "(too long)";
}

static void test_embedding(void) {
    TCL* tcl = TCL_Init();
    TCL_SetOutput(tcl, NULL, NULL);
    static const TCL_CommandDef commands[] = {
        {"call", test_call, NULL},
        {"recurse", test_recurse, NULL},
        {"pair", test_pair, NULL},
    };
    CHECK(TCL_CreateCommands(tcl, commands, 3) == TCL_OK);

    // TCL_Call() with a procedure, a command and a built-in, whose words aren't parsed again.
    EVAL("proc add {a b} {expr {$a + $b}}; proc echo {x} {set x}", "");
    const char* add[] = {"add", "2", "3"};
    CHECK(TCL_Call(tcl, 3, add) == TCL_OK && strcmp(TCL_GetResult(tcl), "5") == 0);
    const char* echo[] = {"echo", "a {b [nope] $d \\"};
    CHECK(TCL_Call(tcl, 2, echo) == TCL_OK && strcmp(TCL_GetResult(tcl), "a {b [nope] $d \\") == 0);
    const char* pair[] = {"pair", "a", "b c"};
    CHECK(TCL_Call(tcl, 3, pair) == TCL_OK && strcmp(TCL_GetResult(tcl), "a {b c}") == 0);
    const char* set[] = {"set", "called", "1 2"};
    CHECK(TCL_Call(tcl, 3, set) == TCL_OK && strcmp(TCL_GetVar(tcl, "called"), "1 2") == 0);

    // Its words can be the result, which is emptied before the command runs.
    TCL_SetResult(tcl, "from the result");
    const char* fromResult[] = {"echo", TCL_GetResult(tcl)};
    CHECK(TCL_Call(tcl, 2, fromResult) == TCL_OK && strcmp(TCL_GetResult(tcl), "from the result") == 0);

    // Nothing to call, and no interpreter.
    CHECK(TCL_Call(tcl, 0, NULL) == TCL_OK && strcmp(TCL_GetResult(tcl), "") == 0);
    CHECK(TCL_Call(NULL, 3, add) == TCL_ERROR);
    CHECK(TCL_Call(tcl, 1, NULL) == TCL_ERROR);

    // Errors, which have no line outside of a script, unless they're within a procedure from one.
    const char* unknown[] = {"nope", "1"};
    CHECK(TCL_Call(tcl, 2, unknown) == TCL_ERROR);
    CHECK(strcmp(TCL_GetResult(tcl), "invalid command name \"nope\"") == 0);
    CHECK(TCL_GetErrorLine(tcl) == 0 && strcmp(TCL_GetErrorName(tcl), "") == 0);
    CHECK(TCL_Call(tcl, 2, add) == TCL_ERROR);
    CHECK(strcmp(TCL_GetResult(tcl), "wrong # args: should be \"add a b\"") == 0);
    CHECK(TCL_EvalNamed(tcl, "set a 1\nproc boom {} {\n  error bad\n}", "boom.tcl") == TCL_OK);
    const char* boom[] = {"boom"};
    CHECK(TCL_Call(tcl, 1, boom) == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3 && strcmp(TCL_GetErrorName(tcl), "boom.tcl") == 0);
    CHECK(strcmp(test_format_error(tcl), "boom.tcl:3: bad") == 0);
    EVAL("proc unnamed {} {\n  error bad\n}", "");
    const char* unnamed[] = {"unnamed"};
    CHECK(TCL_Call(tcl, 1, unnamed) == TCL_ERROR && TCL_GetErrorLine(tcl) == 0);
    CHECK(strcmp(test_format_error(tcl), "bad") == 0);

    // Within a script, an error is on the line of the command that called it.
    CHECK(TCL_EvalNamed(tcl, "set a 1\ncall nope", "main.tcl") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 2 && strcmp(TCL_GetErrorName(tcl), "main.tcl") == 0);
    EVAL("call add 4 5", "9");

    // return, break and continue, like TCL_Eval(), and within a script they're passed on.
    const char* ret[] = {"return", "early"};
    CHECK(TCL_Call(tcl, 2, ret) == TCL_OK && strcmp(TCL_GetResult(tcl), "early") == 0);
    const char* brk[] = {"break"};
    CHECK(TCL_Call(tcl, 1, brk) == TCL_ERROR && strcmp(TCL_GetResult(tcl), "invoked \"break\" outside of a loop") == 0);
    EVAL("set n 0; foreach x {1 2 3} {incr n; call break}; set n", "1");

    // The limits.
    TCL_SetCommandLimit(tcl, 50);
    EVAL("proc forever {} {while 1 {}}", "");
    const char* forever[] = {"forever"};
    CHECK(TCL_Call(tcl, 1, forever) == TCL_ERROR && strcmp(TCL_GetResult(tcl), "command count limit exceeded") == 0);
    CHECK(TCL_Call(tcl, 3, add) == TCL_OK && strcmp(TCL_GetResult(tcl), "5") == 0);
    TCL_SetCommandLimit(tcl, 0);
    TCL_SetDepthLimit(tcl, 20);
    const char* recurse[] = {"recurse"};
    CHECK(TCL_Call(tcl, 1, recurse) == TCL_ERROR && strcmp(TCL_GetResult(tcl), "too many nested evaluations (infinite loop?)") == 0);
    EVAL("proc deeper {} {deeper}", "");
    const char* deeper[] = {"deeper"};
    CHECK(TCL_Call(tcl, 1, deeper) == TCL_ERROR && strcmp(TCL_GetResult(tcl), "too many nested evaluations (infinite loop?)") == 0);
    TCL_SetDepthLimit(tcl, 0);

    // The trace sees it, without a script's name or line.
    traced[0] = '\0';
    TCL_SetTrace(tcl, test_trace, NULL);
    CHECK(TCL_Call(tcl, 3, add) == TCL_OK);
    CHECK(strcmp(traced, "-:0:add|-:0:expr|") == 0);
    TCL_SetTrace(tcl, NULL, NULL);

    // TCL_FormatError(), with a name, with a line in a script of more than one line, or neither.
    CHECK(TCL_EvalNamed(tcl, "set a 1\nnope", "main.tcl") == TCL_ERROR);
    CHECK(strcmp(test_format_error(tcl), "main.tcl:2: invalid command name \"nope\"") == 0);
    CHECK(TCL_Eval(tcl, "set a 1\nnope") == TCL_ERROR);
    CHECK(strcmp(test_format_error(tcl), "line 2: invalid command name \"nope\"") == 0);
    CHECK(TCL_Eval(tcl, "nope\nset a 1") == TCL_ERROR);
    CHECK(strcmp(test_format_error(tcl), "line 1: invalid command name \"nope\"") == 0);
    CHECK(TCL_Eval(tcl, "proc inside {} {\n  nope\n}\ninside") == TCL_ERROR);
    CHECK(strcmp(test_format_error(tcl), "line 2: invalid command name \"nope\"") == 0);
    CHECK(TCL_Eval(tcl, "nope") == TCL_ERROR);
    CHECK(strcmp(test_format_error(tcl), "invalid command name \"nope\"") == 0);
    CHECK(TCL_Eval(tcl, "break") == TCL_ERROR);
    CHECK(strcmp(test_format_error(tcl), "invoked \"break\" outside of a loop") == 0);

    // A one line script within one of more lines, like eval, is on that one's line.
    CHECK(TCL_Eval(tcl, "set a 1\neval nope") == TCL_ERROR);
    CHECK(strcmp(test_format_error(tcl), "line 2: invalid command name \"nope\"") == 0);

    // It measures, cuts short to fit, and changes nothing, so it can be called again.
    CHECK(TCL_EvalNamed(tcl, "set a 1\nnope", "main.tcl") == TCL_ERROR);
    CHECK(TCL_FormatError(tcl, NULL, 0) == (int)strlen("main.tcl:2: invalid command name \"nope\""));
    char small[10];
    CHECK(TCL_FormatError(tcl, small, sizeof(small)) == (int)strlen("main.tcl:2: invalid command name \"nope\""));
    CHECK(strcmp(small, "main.tcl:") == 0);
    CHECK(strcmp(test_format_error(tcl), "main.tcl:2: invalid command name \"nope\"") == 0);
    CHECK(strcmp(TCL_GetResult(tcl), "invalid command name \"nope\"") == 0 && TCL_GetErrorLine(tcl) == 2);
    CHECK(TCL_FormatError(NULL, small, sizeof(small)) == 0 && small[0] == '\0');
    EVAL("set a 5", "5");
    CHECK(strcmp(test_format_error(tcl), "5") == 0);

    // source, through a function that reads the files, which evaluates them by their names.
    TCL_SetReadFile(tcl, test_read_file, NULL);
    EVAL("source a.tcl", "2");
    EVAL("list $x $y", "1 2");
    EVAL_ERROR("source", "wrong # args: should be \"source fileName\"");
    EVAL_ERROR("source a.tcl b.tcl", "wrong # args: should be \"source fileName\"");

    // return ends the file, not the procedure that sourced it.
    EVAL("source return.tcl", "done");
    EVAL("set r", "1");
    EVAL("proc sourcer {} {source return.tcl; return after}; sourcer", "after");

    // Errors are where they are, in the file, in a file it sourced, or in a procedure it defined.
    CHECK(TCL_EvalNamed(tcl, "set m 1\nsource outer.tcl", "main.tcl") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(tcl) == 3 && strcmp(TCL_GetErrorName(tcl), "inner.tcl") == 0);
    CHECK(strcmp(test_format_error(tcl), "inner.tcl:3: invalid command name \"nope\"") == 0);
    EVAL("source lib.tcl", "");
    CHECK(TCL_Eval(tcl, "set a 1\nfails") == TCL_ERROR);
    CHECK(strcmp(test_format_error(tcl), "lib.tcl:2: oops") == 0);

    // A file that can't be read is an error of source's own, on its line.
    CHECK(TCL_EvalNamed(tcl, "set m 1\nsource missing.tcl", "main.tcl") == TCL_ERROR);
    CHECK(strcmp(test_format_error(tcl), "main.tcl:2: couldn't read file \"missing.tcl\": no such file or directory") == 0);
    EVAL("list [catch {source missing.tcl} m] $m", "1 {couldn't read file \"missing.tcl\": no such file or directory}");

    // TCL_Call() runs it too, like tclsh does.
    const char* sourceInner[] = {"source", "inner.tcl"};
    CHECK(TCL_Call(tcl, 2, sourceInner) == TCL_ERROR);
    CHECK(strcmp(test_format_error(tcl), "inner.tcl:3: invalid command name \"nope\"") == 0);

    // Without a way to read files, or replaced by the application's own source.
    TCL_SetReadFile(tcl, NULL, NULL);
    EVAL_ERROR("source a.tcl", "couldn't read file \"a.tcl\": operation not supported");
    CHECK(TCL_CreateCommand(tcl, "source", test_own_source, NULL, NULL) == TCL_OK);
    EVAL("source a.tcl", "own a.tcl");
    CHECK(TCL_DeleteCommand(tcl, "source"));
    EVAL("info commands source", "");
    TCL_Quit(tcl);

    // By default, files are read with stdio.h, relative to the current directory, like Tcl.
    tcl = TCL_Init();
    const char* fileName = "MicroTCL_test_source.tcl";
    FILE* file = fopen(fileName, "wb");
    CHECK(file != NULL);
    if (file != NULL) {
        fputs("set fromFile 42\nreturn [expr {$fromFile + 1}]\nset fromFile 0\n", file);
        fclose(file);
        EVAL("source MicroTCL_test_source.tcl", "43");
        EVAL("set fromFile", "42");
        TCL_SetStringLimit(tcl, 16);
        EVAL_ERROR("source MicroTCL_test_source.tcl", "string too long");
        TCL_SetStringLimit(tcl, 0);
        remove(fileName);
    }
    EVAL_ERROR("source MicroTCL_test_missing.tcl", "couldn't read file \"MicroTCL_test_missing.tcl\": no such file or directory");
    EVAL_ERROR("source .", "couldn't read file \".\": illegal operation on a directory");
    TCL_Quit(tcl);
}

/* Runs everything, which is also run while memory runs out at each point. */
static void test_all(TCL* tcl) {
    test_parsing(tcl);
    test_error_line(tcl);
    test_expr(tcl);
    test_control(tcl);
    test_switch(tcl);
    test_scopes(tcl);
    test_info(tcl);
    test_procs(tcl);
    test_expand(tcl);
    test_lists(tcl);
    test_strings(tcl);
    test_format(tcl);
    test_variables(tcl);
    test_commands(tcl);
    test_integration(tcl);
}

/* Runs a script that touches most of the interpreter, while allocation n fails. */
static void test_out_of_memory(void) {
    static const char* script =
        "proc fact {n} {if {$n <= 1} {return 1}; expr {$n * [fact [expr {$n - 1}]]}}\n"
        "set l {}; foreach x {a b {c d}} {lappend l $x}; set l [list {*}$l]\n"
        "set s [join [split [string toupper $l] { }] ,]\n"
        "set color(red) #f00; catch {error oops} msg\n"
        "set result \"[fact 6] [llength $l] $s $color(red) $msg [expr {1.5 * 2}]\"";
    int completed = 0;
    for (long n = 0; n < 2000 && !completed; n++) {
        test_allocations_made = 0;
        test_fail_after = n;
        TCL* tcl = TCL_Init();
        if (tcl != NULL) {
            TCL_SetOutput(tcl, NULL, NULL);
            TCL_Result result = TCL_Eval(tcl, script);
            completed = result == TCL_OK;
            if (completed) {
                CHECK(strcmp(TCL_GetResult(tcl), "720 3 A,B,{C,D} #f00 oops 3.0") == 0);
            }
            else {
                CHECK(result == TCL_ERROR);
            }
            TCL_Quit(tcl);
        }
        test_fail_after = -1;
        CHECK(test_allocations == 0);
    }
    CHECK(completed);

    // TCL_Call() and source too.
    completed = 0;
    for (long n = 0; n < 200 && !completed; n++) {
        test_allocations_made = 0;
        test_fail_after = n;
        TCL* tcl = TCL_Init();
        if (tcl != NULL) {
            TCL_SetReadFile(tcl, test_read_file, NULL);
            const char* call[] = {"source", "a.tcl"};
            TCL_Result result = TCL_Call(tcl, 2, call);
            completed = result == TCL_OK;
            CHECK(completed ? strcmp(TCL_GetResult(tcl), "2") == 0 : result == TCL_ERROR);
            TCL_Quit(tcl);
        }
        test_fail_after = -1;
        CHECK(test_allocations == 0);
    }
    CHECK(completed);
}

/* For test_quit(): the interpreter closing, and how many commands it has deleted. */
static TCL* test_closing = NULL;
static int test_closed = 0;

static TCL_Result test_nothing(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)tcl;
    (void)argc;
    (void)argv;
    (void)userdata;
    return TCL_OK;
}

/* A TCL_DeleteFunc that, for the first command, deletes others and adds one, as the interpreter closes. */
static void test_close(void* userdata) {
    test_closed++;
    if (userdata != NULL) {
        char name[16];
        for (int i = 0; i < 500; i++) {
            snprintf(name, sizeof(name), "c%d", i);
            TCL_DeleteCommand(test_closing, name);
        }
        TCL_CreateCommand(test_closing, "late", test_nothing, NULL, test_close);
    }
}

/* TCL_Quit() deletes every command once, even when their TCL_DeleteFuncs delete or add others. */
static void test_quit(void) {
    test_closing = TCL_Init();
    CHECK(test_closing != NULL);
    for (int i = 0; i < 3000; i++) {
        char name[16];
        snprintf(name, sizeof(name), "c%d", i);
        CHECK(TCL_CreateCommand(test_closing, name, test_nothing, (i == 2999) ? &test_closed : NULL, test_close) == TCL_OK);
    }
    TCL_Quit(test_closing);
    CHECK(test_closed == 3001);
    CHECK(test_allocations == 0);
}

int main(void) {
    TCL* tcl = TCL_Init();
    CHECK(tcl != NULL);
    TCL_SetOutput(tcl, NULL, NULL);
    test_all(tcl);
    TCL_Quit(tcl);
    TCL_Quit(NULL);
    CHECK(test_allocations == 0);

    test_embedding();
    CHECK(test_allocations == 0);

    test_quit();
    test_random();
    test_out_of_memory();

    printf("MicroTCL: %d of %d checks passed\n", tests - failures, tests);
    return (failures == 0) ? 0 : 1;
}
