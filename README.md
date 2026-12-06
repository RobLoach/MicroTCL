# MicroTCL

A single-header C99 library for a subset of the [Tcl](https://www.tcl-lang.org/) language, to script applications and extend with your own commands.

## Features

- **Single-header**: Drop `MicroTCL.h` into your project
- **C99**: No dependencies beyond the C standard library, and each part of it can be replaced
- **Tcl syntax**: Braces, quotes, `$variables`, `[command substitution]`, backslashes and comments, following [Tcl's rules](https://www.tcl-lang.org/man/tcl8.6/TclCmd/Tcl.htm)
- **Commands**: Variables, `if`, `while`, `for`, `foreach`, `proc`, `expr`, `catch`, `format`, lists and strings
- **Strings only**: Scripts are evaluated from strings, with no file access
- **Errors**: Messages match Tcl's, and report the line that failed
- **Robust**: Tested under sanitizers, including running out of memory at every allocation

## Usage

In **exactly one** C source file, define the implementation before including the header:

```c
#define MICROTCL_IMPLEMENTATION
#include "MicroTCL.h"
```

In all other files, include the header normally:

```c
#include "MicroTCL.h"
```

## Example

```c
#include <stdio.h>

#define MICROTCL_IMPLEMENTATION
#include "MicroTCL.h"

// A command that scripts can call, like: hello World
static TCL_Result Hello(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)userdata;
    if (argc != 2) {
        return TCL_Error(tcl, "wrong # args: should be \"hello name\"");
    }
    return TCL_SetResultf(tcl, "Hello, %s!", argv[1]);
}

int main(void) {
    TCL* tcl = TCL_Init();
    TCL_CreateCommand(tcl, "hello", Hello, NULL, NULL);

    const char* script =
        "proc square {n} {\n"
        "    expr {$n * $n}\n"
        "}\n"
        "set total 0\n"
        "foreach n {1 2 3} {\n"
        "    incr total [square $n]\n"
        "}\n"
        "puts [hello \"total $total\"]\n";

    if (TCL_Eval(tcl, script) != TCL_OK) {
        printf("Error on line %d: %s\n", TCL_GetErrorLine(tcl), TCL_GetResult(tcl));
    }

    TCL_Quit(tcl);
    return 0;
}
```

```
Hello, total 14!
```

## tclsh

[bin/tclsh.c](bin/tclsh.c) is a shell for MicroTCL, like Tcl's. Run it alone for an interactive shell, which reads each line with `gets`, or give it a script, which gets `argv0`, `argv` and `argc` like Tcl's, and an `exit` command. Scripts can read stdin with `gets stdin`.

```bash
./build/tclsh
./build/tclsh hello.tcl first second
```

## Replacing the C standard library

Define any of these before the implementation to use your own:

```c
#define MICROTCL_MALLOC(size) my_malloc(size)
#define MICROTCL_REALLOC(pointer, size) my_realloc(pointer, size)
#define MICROTCL_FREE(pointer) my_free(pointer)
#define MICROTCL_MEMCPY(destination, source, size) my_memcpy(destination, source, size)
#define MICROTCL_MEMCMP(a, b, size) my_memcmp(a, b, size)
#define MICROTCL_STRLEN(text) my_strlen(text)
#define MICROTCL_VSNPRINTF(buffer, size, format, args) my_vsnprintf(buffer, size, format, args)
#define MICROTCL_STRTOF(text, end) my_strtof(text, end)
#define MICROTCL_FTOA(value, buffer, size) my_ftoa(value, buffer, size) // Writes a float, rather than vsnprintf's %e
#define MICROTCL_OUTPUT(text, length) my_write(text, length) // Where puts writes
#define MICROTCL_INPUT(buffer, size) my_read_line(buffer, size) // Where gets reads, returning the length
#define MICROTCL_MAX_STRING 4096 // The most bytes a string can grow to, which defaults to INT_MAX
#define MICROTCL_IMPLEMENTATION
#include "MicroTCL.h"
```

To make it smaller, leave parts out:

```c
#define MICROTCL_NO_FLOAT          // Whole numbers only, without needing strtof()
#define MICROTCL_NO_STRING         // No string command
#define MICROTCL_NO_LISTS          // No list commands, like lindex and split
#define MICROTCL_NO_FORMAT         // No format command
#define MICROTCL_NO_EXPR_FUNCTIONS // No expr functions, like abs() and round()
#define MICROTCL_IMPLEMENTATION
#include "MicroTCL.h"
```

Floats are written with `MICROTCL_VSNPRINTF`'s `%e` by default, which some small C libraries leave out, like newlib-nano without `-u _printf_float`. Define `MICROTCL_FTOA` to write them yourself, as text that `MICROTCL_STRTOF` reads back the same. MicroTCL adds `.0` to whole numbers, like Tcl. The `format` command's `%f`, `%e` and `%g` still use `MICROTCL_VSNPRINTF`.

`MICROTCL_MAX_STRING` stops a script from using up the memory, like with `string repeat` or an `append` in a loop. A string that would grow past it fails as out of memory.

A standard header is only included when something from it is still needed. `stdio.h` is left out when nothing needs it, which takes defining `MICROTCL_VSNPRINTF`, along with either `MICROTCL_NO_STDIO`, or both `MICROTCL_OUTPUT` and `MICROTCL_INPUT`. Defining `MICROTCL_NO_STDIO` without `MICROTCL_VSNPRINTF` is an error, as `vsnprintf()` is from `stdio.h`. With `MICROTCL_NO_STDIO`, `puts` is discarded and `gets` has no input, unless `MICROTCL_OUTPUT`, `MICROTCL_INPUT`, `TCL_SetOutput()` or `TCL_SetInput()` say otherwise.

## Commands

| Command | Description |
| --- | --- |
| `set`, `unset`, `incr`, `append`, `global`, `info exists` | Variables |
| `if`, `while`, `for`, `foreach`, `break`, `continue` | Control flow |
| `proc`, `return` | Procedures, with default arguments and `args` |
| `expr` | Arithmetic, comparisons, bitwise, logical, `?:`, `eq`, `ne`, `in`, `ni`, and `abs`, `bool`, `double`, `int`, `max`, `min`, `round` |
| `eval`, `catch`, `error` | Evaluation and errors |
| `list`, `llength`, `lindex`, `lrange`, `lappend`, `lassign`, `concat`, `join`, `split` | Lists |
| `string` | `compare`, `equal`, `first`, `index`, `last`, `length`, `match`, `range`, `repeat`, `tolower`, `toupper`, `trim`, `trimleft`, `trimright` |
| `format` | Formatting like `sprintf()`, with `%d %i %u %o %x %X %b %c %s %f %e %E %g %G %a %A %p`, flags, widths, precisions and `%n$` positions |
| `puts` | Output, through `TCL_SetOutput()` |
| `gets stdin ?varName?` | A line of input, through `TCL_SetInput()` |

## Differences from Tcl

- Whole numbers are C `int`s, and wrap around rather than growing. Other numbers are `float`s, rather than `double`s, so they have about 7 significant digits. A whole number too large for an `int`, like `3000000000`, is a float.
- Strings are bytes, so `string length` counts bytes rather than characters.
- Arrays are variables named like `name(index)`, without the `array` command.
- `**` only takes whole exponents, and there are no other math functions, like `sqrt`.
- `format`'s `l` size is accepted, but numbers are always `int`s.
- There's no `{*}`, namespaces, `upvar`, `uplevel`, `switch`, `regexp`, or `dict`.
- Expression syntax errors are reported more simply.

## API

```c
int TCL_GetVersion(void);
TCL* TCL_Init(void);
void TCL_Quit(TCL* tcl);
TCL_Result TCL_Eval(TCL* tcl, const char* script);
TCL_Result TCL_EvalExpr(TCL* tcl, const char* expression);
const char* TCL_GetResult(TCL* tcl);
int TCL_GetErrorLine(TCL* tcl);
TCL_Result TCL_SetResult(TCL* tcl, const char* text);
TCL_Result TCL_SetResultf(TCL* tcl, const char* format, ...);
TCL_Result TCL_SetInt(TCL* tcl, int value);
TCL_Result TCL_SetFloat(TCL* tcl, float value);
TCL_Result TCL_SetBoolean(TCL* tcl, int value);
TCL_Result TCL_Error(TCL* tcl, const char* format, ...);
int TCL_CreateCommand(TCL* tcl, const char* name, TCL_CommandFunc func, void* userdata, TCL_DeleteFunc deleteFunc);
int TCL_DeleteCommand(TCL* tcl, const char* name);
const char* TCL_GetVar(TCL* tcl, const char* name);
TCL_Result TCL_SetVar(TCL* tcl, const char* name, const char* value);
int TCL_UnsetVar(TCL* tcl, const char* name);
TCL_Result TCL_GetInt(TCL* tcl, const char* text, int* value);
TCL_Result TCL_GetFloat(TCL* tcl, const char* text, float* value);
TCL_Result TCL_GetBoolean(TCL* tcl, const char* text, int* value);
char** TCL_SplitList(TCL* tcl, const char* list, int* count);
char* TCL_Merge(int count, const char* const* items);
void TCL_Free(void* memory);
void TCL_SetOutput(TCL* tcl, TCL_OutputFunc func, void* userdata);
void TCL_SetInput(TCL* tcl, TCL_InputFunc func, void* userdata);
void TCL_SetUserData(TCL* tcl, void* userdata);
void* TCL_GetUserData(TCL* tcl);
```

## Build

Builds `tclsh` and runs the tests:

```bash
cmake -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## License

Unless stated otherwise, all works are:

- Copyright (c) 2026 [Rob Loach](https://robloach.net)

... and licensed under:

- [zlib License](LICENSE)
