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

static void test_free(void* memory) {
    if (memory != NULL) {
        test_allocations--;
    }
    free(memory);
}

#define MICROTCL_MALLOC(size) test_malloc(size)
#define MICROTCL_REALLOC(memory, size) test_realloc((memory), (size))
#define MICROTCL_FREE(memory) test_free(memory)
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
static void test_eval(TCL_Interp* interp, const char* script, TCL_Result code, const char* expected, int line) {
    tests++;
    TCL_Result result = TCL_Eval(interp, script);
    const char* actual = TCL_GetResult(interp);
    if (result != code || strcmp(actual, expected) != 0) {
        failures++;
        printf("%s:%d: %s\n    got %d \"%s\"\n    expected %d \"%s\"\n", __FILE__, line, script, result, actual, code, expected);
    }
}

#define EVAL(script, expected) test_eval(interp, (script), TCL_OK, (expected), __LINE__)
#define EVAL_ERROR(script, expected) test_eval(interp, (script), TCL_ERROR, (expected), __LINE__)

/* Collects what puts outputs. */
static char output[1024];

static void test_output(TCL_Interp* interp, const char* text, size_t length, void* userdata) {
    (void)interp;
    (void)userdata;
    size_t used = strlen(output);
    if (used + length < sizeof(output)) {
        memcpy(output + used, text, length);
        output[used + length] = '\0';
    }
}

static int deleted = 0;

static void test_delete(void* userdata) {
    deleted += *(int*)userdata;
}

static TCL_Result test_hello(TCL_Interp* interp, int argc, const char* argv[], void* userdata) {
    if (argc != 2) {
        return TCL_Error(interp, "wrong # args: should be \"%s name\"", argv[0]);
    }
    return TCL_SetResultf(interp, "Hello, %s! (%d)", argv[1], *(int*)userdata);
}

static void test_parsing(TCL_Interp* interp) {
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
    EVAL("# A comment\nset y 1 ;# another\nset y 2", "2");
    EVAL("# A comment that continues \\\n onto the next line\nset y 3", "3");
    EVAL("set y 1; set y 2;", "2");
    EVAL("", "");
    EVAL("  \n\n  ", "");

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

static void test_error_line(TCL_Interp* interp) {
    CHECK(TCL_Eval(interp, "set a 1\nset b 2\nnope\nset c 3") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(interp) == 3);
    CHECK(TCL_Eval(interp, "set a 1") == TCL_OK);
    CHECK(TCL_GetErrorLine(interp) == 0);

    // A failure within a procedure is reported at the line that called it.
    CHECK(TCL_Eval(interp, "proc fails {} {\n  set a 1\n  nope\n}\n\nfails") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(interp) == 6);
    CHECK(TCL_Eval(interp, "set a 1\nset b [nope]") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(interp) == 2);
    CHECK(TCL_Eval(interp, "if 1 {\n  set a 1\n  nope\n}") == TCL_ERROR);
    CHECK(TCL_GetErrorLine(interp) == 1);
}

static void test_expr(TCL_Interp* interp) {
    EVAL("expr {1 + 2 * 3}", "7");
    EVAL("expr {(1 + 2) * 3}", "9");
    EVAL("expr 1 + 2", "3");
    EVAL("expr {2 ** 10}", "1024");
    EVAL("expr {2 ** 3 ** 2}", "512");
    EVAL("expr {-2 ** 2}", "4");
    EVAL("expr {-7 / 2}", "-4");
    EVAL("expr {7 / -2}", "-4");
    EVAL("expr {-7 % 2}", "1");
    EVAL("expr {7 % -2}", "-1");
    EVAL("expr {1.0 / 4}", "0.25");
    EVAL("expr {3 / 2.0}", "1.5");
    EVAL("expr {1.0}", "1.0");
    EVAL("expr {0.1 + 0.2}", "0.30000000000000004");
    EVAL("expr {1e3}", "1000.0");
    EVAL("expr {1e16}", "10000000000000000.0");
    EVAL("expr {1e17}", "1e+17");
    EVAL("expr {123456789012345678.0}", "1.2345678901234568e+17");
    EVAL("expr {0.00001}", "1e-5");
    EVAL("expr {-0.00001234}", "-1.234e-5");
    EVAL("expr {1e300 * 1e300}", "Inf");
    EVAL("expr {2.0 ** -1}", "0.5");
    EVAL("expr {2 ** -1}", "0");
    EVAL("expr {1e15}", "1000000000000000.0");
    EVAL("expr {0.0001}", "0.0001");
    EVAL("expr {1.5e-7}", "1.5e-7");
    EVAL("expr {-2.5 * 2}", "-5.0");
    EVAL("expr {1.0 / 3}", "0.3333333333333333");
    EVAL("expr {0x1f + 0b101 + 0o17}", "51");
    EVAL("expr {1 << 4 | 1}", "17");
    EVAL("expr {-16 >> 2}", "-4");
    EVAL("expr {6 & 3 ^ 1}", "3");
    EVAL("expr {~0}", "-1");
    EVAL("expr {!0 + !5}", "1");
    EVAL("expr {10 < 9}", "0");
    EVAL("expr {\"abc\" < \"abd\"}", "1");
    EVAL("expr {\"10\" == \"10.0\"}", "1");
    EVAL("expr {\"10\" eq \"10.0\"}", "0");
    EVAL("expr {\"a\" ne \"b\"}", "1");
    EVAL("expr {\"b\" in {a b c}}", "1");
    EVAL("expr {\"d\" ni {a b c}}", "1");
    EVAL("expr {1 && 0 || 1}", "1");
    EVAL("expr {true && !false}", "1");
    EVAL("expr {1 ? \"yes\" : \"no\"}", "yes");
    EVAL("expr {0 ? 1 : 0 ? 2 : 3}", "3");
    EVAL("expr {abs(-5) + abs(-1.5)}", "6.5");
    EVAL("expr {int(3.9) + round(2.5) + round(-2.5)}", "3");
    EVAL("expr {double(3)}", "3.0");
    EVAL("expr {min(3, 1, 2) + max(3, 1.5)}", "4");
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
}

static void test_control(TCL_Interp* interp) {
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

    EVAL_ERROR("break", "invoked \"break\" outside of a loop");
    EVAL_ERROR("continue", "invoked \"continue\" outside of a loop");
    EVAL("return early; set never 1", "early");
    CHECK(TCL_GetVar(interp, "never") == NULL);
}

static void test_procs(TCL_Interp* interp) {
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

static void test_lists(TCL_Interp* interp) {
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
    EVAL("concat {a b} { c } {} d", "a b c d");
    EVAL("join {a b c} ,", "a,b,c");
    EVAL("split a,b,,c ,", "a b {} c");
    EVAL("split abc {}", "a b c");
    EVAL_ERROR("llength \"a {b\"", "unmatched open brace in list");
    EVAL_ERROR("llength {a {b}c}", "list element in braces followed by \"c\" instead of space");
    EVAL_ERROR("lindex {a} bogus", "bad index \"bogus\": must be integer?[+-]integer? or end?[+-]integer?");

    // TCL_SplitList() and TCL_Merge() round trip.
    const char* items[] = {"a", "b c", "", "{", "x\"y", "#hash", "trailing\\"};
    char* list = TCL_Merge(7, items);
    CHECK(list != NULL);
    int count = 0;
    char** split = TCL_SplitList(interp, list, &count);
    CHECK(split != NULL && count == 7);
    for (int i = 0; split != NULL && i < count && i < 7; i++) {
        CHECK(strcmp(split[i], items[i]) == 0);
    }
    CHECK(split != NULL && split[count] == NULL);
    TCL_Free(split);
    TCL_Free(list);
    CHECK(TCL_SplitList(interp, "{unclosed", &count) == NULL);
    CHECK(strcmp(TCL_GetResult(interp), "unmatched open brace in list") == 0);
}

static void test_strings(TCL_Interp* interp) {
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
    EVAL("string trimleft xxhixx x", "hixx");
    EVAL("string trimright xxhixx x", "xxhi");
    EVAL("string first l hello", "2");
    EVAL("string last l hello", "3");
    EVAL("string first z hello", "-1");
    EVAL("string match {h*o} hello", "1");
    EVAL("string match {h?llo} hello", "1");
    EVAL("string match {[a-h]ello} hello", "1");
    EVAL("string match {*z*} hello", "0");
    EVAL("string repeat ab 3", "ababab");
    EVAL_ERROR("string bogus x", "unknown or ambiguous subcommand \"bogus\": must be compare, equal, first, index, last, length, match, range, repeat, tolower, toupper, trim, trimleft, or trimright, with its arguments");
}

static void test_variables(TCL_Interp* interp) {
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
    CHECK(TCL_SetVar(interp, "fromC", "42") == TCL_OK);
    EVAL("expr {$fromC + 1}", "43");
    CHECK(strcmp(TCL_GetVar(interp, "fromC"), "42") == 0);
    CHECK(TCL_UnsetVar(interp, "fromC") == 1);
    CHECK(TCL_GetVar(interp, "fromC") == NULL);

    long long number = 0;
    double real = 0;
    int truth = 0;
    CHECK(TCL_GetInt(interp, " -0x10 ", &number) == TCL_OK && number == -16);
    CHECK(TCL_GetInt(interp, "9223372036854775807", &number) == TCL_OK && number == 9223372036854775807LL);
    CHECK(TCL_GetInt(interp, "9223372036854775808", &number) == TCL_ERROR);
    CHECK(TCL_GetInt(interp, "1.5", &number) == TCL_ERROR);
    CHECK(strcmp(TCL_GetResult(interp), "expected integer but got \"1.5\"") == 0);
    CHECK(TCL_GetDouble(interp, "2.5", &real) == TCL_OK && real == 2.5);
    CHECK(TCL_GetDouble(interp, "inf", &real) == TCL_ERROR);
    CHECK(TCL_GetBoolean(interp, "Yes", &truth) == TCL_OK && truth == 1);
    CHECK(TCL_GetBoolean(interp, "off", &truth) == TCL_OK && truth == 0);
    CHECK(TCL_GetBoolean(interp, "maybe", &truth) == TCL_ERROR);
}

static void test_commands(TCL_Interp* interp) {
    static int one = 1;
    static int ten = 10;
    deleted = 0;
    CHECK(TCL_CreateCommand(interp, "hello", test_hello, &one, test_delete));
    EVAL("hello Rob", "Hello, Rob! (1)");
    EVAL_ERROR("hello", "wrong # args: should be \"hello name\"");

    // Replacing a command frees its userdata.
    CHECK(TCL_CreateCommand(interp, "hello", test_hello, &ten, test_delete));
    CHECK(deleted == 1);
    EVAL("hello you", "Hello, you! (10)");
    CHECK(TCL_DeleteCommand(interp, "hello"));
    CHECK(deleted == 11);
    CHECK(!TCL_DeleteCommand(interp, "hello"));
    EVAL_ERROR("hello", "invalid command name \"hello\"");

    // puts, through the output function.
    output[0] = '\0';
    TCL_SetOutput(interp, test_output, NULL);
    EVAL("puts hello; puts -nonewline {a b}; puts stdout !", "");
    CHECK(strcmp(output, "hello\na b!\n") == 0);
    TCL_SetOutput(interp, NULL, NULL);
    EVAL("puts silent", "");

    int data = 7;
    TCL_SetUserData(interp, &data);
    CHECK(TCL_GetUserData(interp) == &data);

    CHECK(TCL_EvalExpr(interp, "6 * 7") == TCL_OK);
    CHECK(strcmp(TCL_GetResult(interp), "42") == 0);
    CHECK(TCL_SetResultInt(interp, -5) == TCL_OK && strcmp(TCL_GetResult(interp), "-5") == 0);
    CHECK(TCL_Error(interp, "bad %s", "thing") == TCL_ERROR && strcmp(TCL_GetResult(interp), "bad thing") == 0);
    CHECK(TCL_GetVersion() == MICROTCL_VERSION);
}

/* Runs everything, which is also run while memory runs out at each point. */
static void test_all(TCL_Interp* interp) {
    test_parsing(interp);
    test_error_line(interp);
    test_expr(interp);
    test_control(interp);
    test_procs(interp);
    test_lists(interp);
    test_strings(interp);
    test_variables(interp);
    test_commands(interp);
}

/* Runs a script that touches most of the interpreter, while allocation n fails. */
static void test_out_of_memory(void) {
    static const char* script =
        "proc fact {n} {if {$n <= 1} {return 1}; expr {$n * [fact [expr {$n - 1}]]}}\n"
        "set l {}; foreach x {a b {c d}} {lappend l $x}\n"
        "set s [join [split [string toupper $l] { }] ,]\n"
        "set color(red) #f00; catch {error oops} msg\n"
        "set result \"[fact 6] [llength $l] $s $color(red) $msg [expr {1.5 * 2}]\"";
    int completed = 0;
    for (long n = 0; n < 2000 && !completed; n++) {
        test_allocations_made = 0;
        test_fail_after = n;
        TCL_Interp* interp = TCL_Init();
        if (interp != NULL) {
            TCL_SetOutput(interp, NULL, NULL);
            TCL_Result result = TCL_Eval(interp, script);
            completed = result == TCL_OK;
            if (completed) {
                CHECK(strcmp(TCL_GetResult(interp), "720 3 A,B,{C,D} #f00 oops 3.0") == 0);
            }
            else {
                CHECK(result == TCL_ERROR);
            }
            TCL_Quit(interp);
        }
        test_fail_after = -1;
        CHECK(test_allocations == 0);
    }
    CHECK(completed);
}

int main(void) {
    TCL_Interp* interp = TCL_Init();
    CHECK(interp != NULL);
    TCL_SetOutput(interp, NULL, NULL);
    test_all(interp);
    TCL_Quit(interp);
    TCL_Quit(NULL);
    CHECK(test_allocations == 0);

    test_out_of_memory();

    printf("MicroTCL: %d of %d checks passed\n", tests - failures, tests);
    return (failures == 0) ? 0 : 1;
}
