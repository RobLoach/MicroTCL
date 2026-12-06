/*
 * MicroTCL_test_custom.c - MicroTCL with every C standard library function it uses replaced.
 *
 * Memory comes from a fixed pool, there's no stdio.h, and with MICROTCL_NO_STDIO, puts is
 * discarded and gets has no input. Floats are written with MICROTCL_FTOA, as its vsnprintf has
 * no float support. Checks that none of the standard headers are needed.
 */
#include <stdarg.h>
#include <stddef.h>

static char pool[1 << 16];
static size_t used = 0;

/* A bump allocator, with the size stored before each block for realloc. */
static void* custom_malloc(size_t size) {
    size = (size + 15) & ~(size_t)15;
    if (used + size + 16 > sizeof(pool)) {
        return NULL;
    }
    *(size_t*)(void*)(pool + used) = size;
    used += 16;
    void* memory = pool + used;
    used += size;
    return memory;
}

static void custom_free(void* memory) {
    (void)memory;
}

static void* custom_realloc(void* memory, size_t size) {
    char* grown = (char*)custom_malloc(size);
    if (grown != NULL && memory != NULL) {
        size_t old = *(size_t*)(void*)((char*)memory - 16);
        for (size_t i = 0; i < old && i < size; i++) {
            grown[i] = ((char*)memory)[i];
        }
    }
    return grown;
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

#define MICROTCL_NO_STDIO
#define MICROTCL_MALLOC(size) custom_malloc(size)
#define MICROTCL_REALLOC(memory, size) custom_realloc((memory), (size))
#define MICROTCL_FREE(memory) custom_free(memory)
#define MICROTCL_STRLEN(text) custom_strlen(text)
#define MICROTCL_MEMCPY(destination, source, size) custom_memcpy((destination), (source), (size))
#define MICROTCL_MEMCMP(a, b, size) custom_memcmp((a), (b), (size))
#define MICROTCL_STRTOF(text, end) custom_strtof((text), (end))
#define MICROTCL_FTOA(value, buffer, size) custom_ftoa((value), (buffer), (size))
#define MICROTCL_VSNPRINTF(buffer, size, format, args) custom_vsnprintf((buffer), (size), (format), (args))
#define MICROTCL_IMPLEMENTATION
#include "../MicroTCL.h"

/* The standard headers weren't included, so this would fail to build if MicroTCL needed them. */
#ifdef EOF
#error "MicroTCL included stdio.h"
#endif

static int expect(TCL* tcl, const char* script, const char* expected) {
    if (TCL_Eval(tcl, script) != TCL_OK) {
        return 0;
    }
    const char* result = TCL_GetResult(tcl);
    return custom_memcmp(result, expected, custom_strlen(expected) + 1) == 0;
}

int main(void) {
    TCL* tcl = TCL_Init();
    int passed = tcl != 0;
    passed = passed && expect(tcl, "proc sq {n} {expr {$n * $n}}; sq 12", "144");
    passed = passed && expect(tcl, "puts {discarded}; set l {}; foreach x {1 2 3} {lappend l [sq $x]}; set l", "1 4 9");
    passed = passed && expect(tcl, "list [gets stdin line] $line", "-1 {}");
    passed = passed && expect(tcl, "string length [string repeat ab 3]", "6");
    passed = passed && expect(tcl, "expr {1.5 * 2}", "3.0");
    passed = passed && expect(tcl, "expr {-1.25 / 2}", "-0.625");
    passed = passed && TCL_SetFloat(tcl, 0.5f) == TCL_OK && custom_memcmp(TCL_GetResult(tcl), "0.5", 4) == 0;
    passed = passed && TCL_Eval(tcl, "nope") == TCL_ERROR && custom_memcmp(TCL_GetResult(tcl), "invalid command name \"nope\"", 28) == 0;
    TCL_Quit(tcl);
    return passed ? 0 : 1;
}
