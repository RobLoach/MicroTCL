# MicroTCL

A single-header C99 library for a subset of the [Tcl](https://www.tcl-lang.org/) language, to script applications and extend with your own commands.

## Features

- **Single-header**: Drop `MicroTCL.h` into your project
- **C99**: No dependencies beyond the C standard library, and each part of it can be replaced
- **Tcl syntax**: Braces, quotes, `$variables`, `[command substitution]`, backslashes and comments, following [Tcl's rules](https://www.tcl-lang.org/man/tcl8.6/TclCmd/Tcl.htm)
- **Commands**: Variables, `if`, `while`, `for`, `foreach`, `proc`, `expr`, `catch`, lists and strings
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
static TCL_Result Hello(TCL_Interp* interp, int argc, const char* argv[], void* userdata) {
    (void)userdata;
    if (argc != 2) {
        return TCL_Error(interp, "wrong # args: should be \"hello name\"");
    }
    return TCL_SetResultf(interp, "Hello, %s!", argv[1]);
}

int main(void) {
    TCL_Interp* interp = TCL_Init();
    TCL_CreateCommand(interp, "hello", Hello, NULL, NULL);

    const char* script =
        "proc square {n} {\n"
        "    expr {$n * $n}\n"
        "}\n"
        "set total 0\n"
        "foreach n {1 2 3} {\n"
        "    incr total [square $n]\n"
        "}\n"
        "puts [hello \"total $total\"]\n";

    if (TCL_Eval(interp, script) != TCL_OK) {
        printf("Error on line %d: %s\n", TCL_GetErrorLine(interp), TCL_GetResult(interp));
    }

    TCL_Quit(interp);
    return 0;
}
```

```
Hello, total 14!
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
#define MICROTCL_STRTOD(text, end) my_strtod(text, end)
#define MICROTCL_OUTPUT(text, length) my_write(text, length) // Where puts writes
#define MICROTCL_IMPLEMENTATION
#include "MicroTCL.h"
```

A standard header is only included when something from it is still needed. Define `MICROTCL_NO_STDIO` to leave out `stdio.h`, which discards `puts` unless `MICROTCL_OUTPUT` or `TCL_SetOutput()` says otherwise, and also define `MICROTCL_VSNPRINTF`.

## Commands

| Command | Description |
| --- | --- |
| `set`, `unset`, `incr`, `append`, `global`, `info exists` | Variables |
| `if`, `while`, `for`, `foreach`, `break`, `continue` | Control flow |
| `proc`, `return` | Procedures, with default arguments and `args` |
| `expr` | Arithmetic, comparisons, bitwise, logical, `?:`, `eq`, `ne`, `in`, `ni`, and `abs`, `bool`, `double`, `int`, `max`, `min`, `round` |
| `eval`, `catch`, `error` | Evaluation and errors |
| `list`, `llength`, `lindex`, `lrange`, `lappend`, `concat`, `join`, `split` | Lists |
| `string` | `compare`, `equal`, `first`, `index`, `last`, `length`, `match`, `range`, `repeat`, `tolower`, `toupper`, `trim`, `trimleft`, `trimright` |
| `puts` | Output, through `TCL_SetOutput()` |

## Differences from Tcl

- Whole numbers are 64-bit, and wrap around rather than growing.
- Strings are bytes, so `string length` counts bytes rather than characters.
- Arrays are variables named like `name(index)`, without the `array` command.
- `**` only takes whole exponents, and there are no other math functions, like `sqrt`.
- There's no `{*}`, namespaces, `upvar`, `uplevel`, `switch`, `format`, `regexp`, or `dict`.
- Expression syntax errors are reported more simply.

## API

```c
int TCL_GetVersion(void);
TCL_Interp* TCL_Init(void);
void TCL_Quit(TCL_Interp* interp);
TCL_Result TCL_Eval(TCL_Interp* interp, const char* script);
TCL_Result TCL_EvalExpr(TCL_Interp* interp, const char* expression);
const char* TCL_GetResult(TCL_Interp* interp);
int TCL_GetErrorLine(TCL_Interp* interp);
TCL_Result TCL_SetResult(TCL_Interp* interp, const char* text);
TCL_Result TCL_SetResultf(TCL_Interp* interp, const char* format, ...);
TCL_Result TCL_SetResultInt(TCL_Interp* interp, long long value);
TCL_Result TCL_Error(TCL_Interp* interp, const char* format, ...);
int TCL_CreateCommand(TCL_Interp* interp, const char* name, TCL_CommandFunc func, void* userdata, TCL_DeleteFunc deleteFunc);
int TCL_DeleteCommand(TCL_Interp* interp, const char* name);
const char* TCL_GetVar(TCL_Interp* interp, const char* name);
TCL_Result TCL_SetVar(TCL_Interp* interp, const char* name, const char* value);
int TCL_UnsetVar(TCL_Interp* interp, const char* name);
TCL_Result TCL_GetInt(TCL_Interp* interp, const char* text, long long* value);
TCL_Result TCL_GetDouble(TCL_Interp* interp, const char* text, double* value);
TCL_Result TCL_GetBoolean(TCL_Interp* interp, const char* text, int* value);
char** TCL_SplitList(TCL_Interp* interp, const char* list, int* count);
char* TCL_Merge(int count, const char* const* items);
void TCL_Free(void* memory);
void TCL_SetOutput(TCL_Interp* interp, TCL_OutputFunc func, void* userdata);
void TCL_SetUserData(TCL_Interp* interp, void* userdata);
void* TCL_GetUserData(TCL_Interp* interp);
```

## Build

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
