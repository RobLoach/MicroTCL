/*
 * tclsh_test.c - Tests for bin/tclsh.c, like how it knows when a command is complete.
 */
#define TCLSH_NO_MAIN
#include "../bin/tclsh.c"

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

int main(void) {
    // Completeness, for a shell.
    CHECK(IsComplete("set x 1"));
    CHECK(IsComplete(""));
    CHECK(IsComplete("proc f {} {\n  return 1\n}"));
    CHECK(!IsComplete("proc f {} {\n  return 1"));
    CHECK(!IsComplete("set x [list a"));
    CHECK(!IsComplete("set x \"abc"));
    CHECK(!IsComplete("set x \"a[list b\""));
    CHECK(!IsComplete("set x 1 \\"));
    CHECK(IsComplete("set x {a\\}b}"));
    CHECK(IsComplete("# a comment {"));
    CHECK(!IsComplete("# a comment \\"));
    CHECK(IsComplete("set x \"[list {a b}]\""));

    printf("tclsh: %d of %d checks passed\n", tests - failures, tests);
    return (failures == 0) ? 0 : 1;
}
