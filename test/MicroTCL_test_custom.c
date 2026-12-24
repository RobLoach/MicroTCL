/*
 * MicroTCL_test_custom.c - MicroTCL with every C standard library function it uses replaced.
 *
 * Memory comes from a fixed pool, there's no stdio.h, and with MICROTCL_NO_STDIO, puts is
 * discarded and there's no gets. Its vsnprintf has no float support, like newlib-nano's, so floats
 * are written with MICROTCL_FTOA, and MICROTCL_NO_FORMAT leaves out format's %f, %e and %g. Checks
 * that none of the standard headers are needed. MICROTCL_NO_LIST_EXTRAS, MICROTCL_NO_STRING_IS and
 * MICROTCL_NO_UPLEVEL leave out their commands, while the rest of the list and string commands stay.
 * Without stdio.h, `source` reads files only with TCL_SetReadFile().
 */
#include <stdarg.h>
#include <stddef.h>

static char pool[1 << 16];
static size_t used = 0;

/* A bump allocator, which can't grow a block in place. */
static void* custom_malloc(size_t size) {
    size = (size + 15) & ~(size_t)15;
    if (used + size > sizeof(pool)) {
        return NULL;
    }
    void* memory = pool + used;
    used += size;
    return memory;
}

static void custom_free(void* memory) {
    (void)memory;
}

static size_t custom_strlen(const char* text) {
    size_t length = 0;
    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static void* custom_memcpy(void* destination, const void* source, size_t size) {
    for (size_t i = 0; i < size; i++) {
        ((char*)destination)[i] = ((const char*)source)[i];
    }
    return destination;
}

static int custom_memcmp(const void* a, const void* b, size_t size) {
    for (size_t i = 0; i < size; i++) {
        int difference = ((const unsigned char*)a)[i] - ((const unsigned char*)b)[i];
        if (difference != 0) {
            return difference;
        }
    }
    return 0;
}

/* Plain decimals, like -1.25, which is all this test needs. */
static float custom_strtof(const char* text, char** end) {
    float sign = 1.0f;
    if (*text == '-' || *text == '+') {
        sign = (*text++ == '-') ? -1.0f : 1.0f;
    }
    float value = 0;
    while (*text >= '0' && *text <= '9') {
        value = value * 10 + (float)(*text++ - '0');
    }
    if (*text == '.') {
        float scale = 0.1f;
        for (text++; *text >= '0' && *text <= '9'; text++) {
            value += (float)(*text - '0') * scale;
            scale /= 10;
        }
    }
    if (end != 0) {
        *end = (char*)(size_t)text;
    }
    return value * sign;
}

/* Writes a float with up to 4 decimals, without printf's float support, for MICROTCL_FTOA. */
static void custom_ftoa(float value, char* buffer, size_t size) {
    char out[32];
    size_t length = 0;
    if (value < 0) {
        out[length++] = '-';
        value = -value;
    }
    unsigned long scaled = (unsigned long)(value * 10000.0f + 0.5f);
    unsigned long whole = scaled / 10000;
    unsigned long fraction = scaled % 10000;
    char digits[16];
    int count = 0;
    do {
        digits[count++] = (char)('0' + (int)(whole % 10));
        whole /= 10;
    } while (whole > 0);
    while (count > 0) {
        out[length++] = digits[--count];
    }
    if (fraction > 0) {
        out[length++] = '.';
        for (unsigned long place = 1000; place > 0 && fraction > 0; place /= 10) {
            out[length++] = (char)('0' + (int)(fraction / place));
            fraction %= place;
        }
    }
    for (size_t i = 0; i < size; i++) {
        buffer[i] = (i < length) ? out[i] : '\0';
    }
    buffer[size - 1] = '\0';
}

/* Supports the %s, %d and %lld that the test reaches. */
static int custom_vsnprintf(char* buffer, size_t size, const char* format, va_list args) {
    char out[256];
    size_t length = 0;
    for (const char* c = format; *c != '\0' && length < sizeof(out) - 32; c++) {
        if (*c != '%') {
            out[length++] = *c;
            continue;
        }
        c++;
        if (*c == 's') {
            for (const char* s = va_arg(args, const char*); *s != '\0' && length < sizeof(out) - 32; s++) {
                out[length++] = *s;
            }
            continue;
        }
        long long number = (*c == 'l') ? va_arg(args, long long) : va_arg(args, int);
        while (*c == 'l') {
            c++;
        }
        char digits[24];
        int count = 0;
        unsigned long long magnitude = (number < 0) ? 0ULL - (unsigned long long)number : (unsigned long long)number;
        do {
            digits[count++] = (char)('0' + (int)(magnitude % 10));
            magnitude /= 10;
        } while (magnitude > 0);
        if (number < 0) {
            out[length++] = '-';
        }
        while (count > 0) {
            out[length++] = digits[--count];
        }
    }
    for (size_t i = 0; buffer != 0 && size > 0 && i < size; i++) {
        buffer[i] = (i < length && i < size - 1) ? out[i] : '\0';
    }
    return (int)length;
}

/* A rand() that counts up in quarters, from a seed kept in the interpreter's user data. */
static float custom_rand(int* state) {
    *state = (*state + 1) & 3;
    return (float)*state / 4.0f;
}

#define MICROTCL_NO_STDIO
#define MICROTCL_NO_FORMAT
#define MICROTCL_NO_MATH
#define MICROTCL_NO_LIST_EXTRAS
#define MICROTCL_NO_STRING_IS
#define MICROTCL_NO_UPLEVEL
#define MICROTCL_MALLOC(size) custom_malloc(size)
#define MICROTCL_FREE(memory) custom_free(memory)
#define MICROTCL_STRLEN(text) custom_strlen(text)
#define MICROTCL_MEMCPY(destination, source, size) custom_memcpy((destination), (source), (size))
#define MICROTCL_MEMCMP(a, b, size) custom_memcmp((a), (b), (size))
#define MICROTCL_STRTOF(text, end) custom_strtof((text), (end))
#define MICROTCL_FTOA(value, buffer, size) custom_ftoa((value), (buffer), (size))
#define MICROTCL_VSNPRINTF(buffer, size, format, args) custom_vsnprintf((buffer), (size), (format), (args))
#define MICROTCL_RAND(tcl) custom_rand((int*)TCL_GetUserData(tcl))
#define MICROTCL_SRAND(tcl, seed) (*(int*)TCL_GetUserData(tcl) = (seed))
#define MICROTCL_IMPLEMENTATION
#include "../MicroTCL.h"

/* The standard headers weren't included, so this would fail to build if MicroTCL needed them. */
#ifdef EOF
#error "MicroTCL included stdio.h"
#endif

static int expect_code(TCL* tcl, const char* script, TCL_Result code, const char* expected) {
    if (TCL_Eval(tcl, script) != code) {
        return 0;
    }
    const char* result = TCL_GetResult(tcl);
    return custom_memcmp(result, expected, custom_strlen(expected) + 1) == 0;
}

static int expect(TCL* tcl, const char* script, const char* expected) {
    return expect_code(tcl, script, TCL_OK, expected);
}

/* The one file there is, like from an archive. */
static TCL_Result read_file(TCL* tcl, const char* path, void* userdata) {
    (void)userdata;
    if (custom_memcmp(path, "main.tcl", 9) != 0) {
        return TCL_Error(tcl, "couldn't read file \"%s\": no such file or directory", path);
    }
    return TCL_SetResult(tcl, "set sourced 1\nnope");
}

int main(void) {
    TCL* tcl = TCL_Init();
    int passed = tcl != 0;
    passed = passed && expect(tcl, "proc sq {n} {expr {$n * $n}}; sq 12", "144");
    passed = passed && expect(tcl, "puts {discarded}; set l {}; foreach x {1 2 3} {lappend l [sq $x]}; set l", "1 4 9");
    passed = passed && expect(tcl, "info commands gets", "");
    passed = passed && expect(tcl, "string length [string repeat ab 3]", "6");
    passed = passed && expect(tcl, "puts stderr {discarded too}; lindex {a b} 1", "b");
    passed = passed && expect(tcl, "set n 0; foreach c {lrange llength list lindex lassign lappend} {incr n [llength [info commands $c]]}; list $n [llength [info commands l*]]", "6 6");
    passed = passed && expect(tcl, "list [info commands upvar] [info commands uplevel] [catch {string is int 5}]", "{} {} 1");
    passed = passed && expect(tcl, "expr {1.5 * 2}", "3.0");
    passed = passed && expect(tcl, "expr {-1.25 / 2}", "-0.625");
    passed = passed && TCL_SetResultFloat(tcl, 0.5f) == TCL_OK && custom_memcmp(TCL_GetResult(tcl), "0.5", 4) == 0;
    passed = passed && TCL_Eval(tcl, "nope") == TCL_ERROR && custom_memcmp(TCL_GetResult(tcl), "invalid command name \"nope\"", 28) == 0;

    // rand() and srand(), with the state in the host.
    int state = 0;
    TCL_SetUserData(tcl, &state);
    passed = passed && expect(tcl, "list [expr {rand()}] [expr {rand()}] [expr {srand(0)}] [expr {srand(2)}] [expr {rand()}]", "0.25 0.5 0.25 0.75 0.0");
    passed = passed && state == 0;

    // source, which reads no files without stdio.h, until it's given a way to.
    passed = passed && expect_code(tcl, "source main.tcl", TCL_ERROR, "couldn't read file \"main.tcl\": operation not supported");
    TCL_SetReadFile(tcl, read_file, 0);
    passed = passed && expect_code(tcl, "source other.tcl", TCL_ERROR, "couldn't read file \"other.tcl\": no such file or directory");
    char message[64];
    const char* expected = "main.tcl:2: invalid command name \"nope\"";
    passed = passed && TCL_Eval(tcl, "source main.tcl") == TCL_ERROR && TCL_FormatError(tcl, message, sizeof(message)) == (int)custom_strlen(expected);
    passed = passed && custom_memcmp(message, expected, custom_strlen(expected) + 1) == 0;
    passed = passed && expect(tcl, "set sourced", "1");
    TCL_Quit(tcl);
    return passed ? 0 : 1;
}
