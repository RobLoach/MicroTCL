# MicroTCL

[![Tests](https://github.com/RobLoach/MicroTCL/actions/workflows/tests.yml/badge.svg)](https://github.com/RobLoach/MicroTCL/actions/workflows/tests.yml)

A single-header C99 library for a subset of the [Tcl programming language](https://en.wikipedia.org/wiki/Tcl_(programming_language)), to script applications and extend with your own commands, with a focus on ease-of-use.

## Features

- **Single-header**: Drop `MicroTCL.h` into your project
- **C99**: No dependencies beyond the C standard library, each part of it replaceable
- **Tcl syntax**: Braces, quotes, $variables, [command substitution], etc
- **Commands**: The [core of Tcl](#commands), plus your own
- **Files your way**: Scripts are evaluated from strings, and `source` reads files with `stdio.h`, your own function, or not at all
- **Errors**: Messages match Tcl's, and report the line that failed

## Usage

In **exactly one** C source file, define the implementation before including the header:

```c
#define MICROTCL_IMPLEMENTATION
#include "MicroTCL.h"
```

## Example

```c
#include <stdio.h>

#define MICROTCL_IMPLEMENTATION
#include "MicroTCL.h"

// Custom command to build a string "Hello %s!"
static TCL_Result Hello(TCL* tcl, int argc, const char* argv[], void* userdata) {
    if (argc != 2) {
        return TCL_WrongArgs(tcl, "hello name");
    }
    const char* name = argv[1];
    return TCL_SetResultFormat(tcl, "Hello, %s!", name);
}

int main(void) {
    TCL* tcl = TCL_Init();
    TCL_CreateCommand(tcl, "hello", Hello, NULL, NULL);

    if (TCL_Eval(tcl, "puts [hello World]") != TCL_OK) {
        printf("Error: %s\n", TCL_GetResult(tcl));
    }

    TCL_Quit(tcl);
    return 0;
}
```

```
Hello, World!
```

## Commands

| Group | Commands |
| --- | --- |
| Variables | `set`, `unset`, `incr`, `append`, `global`, `info exists` |
| Introspection | `info commands`, `info complete` |
| Control Flow | `if`, `switch`, `while`, `for`, `foreach`, `break`, `continue` |
| Procedures | `proc`, `return`, `upvar`, `uplevel` |
| Evaluation | `eval`, `catch`, `error`, `source` |
| Math | `expr`, with `+ - * / %`, `== != < > <= >=`, `eq`, `ne`, `& \| << >>`, `&& \|\| !` and `?:`, and the functions `abs`, `bool`, `double`, `int`, `max`, `min`, `round`, `sqrt`, `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `exp`, `log`, `log10`, `pow`, `floor`, `ceil`, `fmod`, `hypot`, `rand` and `srand` |
| Lists | `list`, `llength`, `lindex`, `lrange`, `lappend`, `lassign`, `lsearch`, `lsort`, `lreverse`, `lrepeat`, `concat`, `join`, `split` |
| Strings | `string`, with `compare`, `equal`, `first`, `index`, `is`, `length`, `match`, `range`, `repeat`, `tolower`, `toupper` and `trim` |
| Formatting | `format`, like `sprintf()`, with `%d %i %u %x %X %c %s %f %e %E %g %G`, the `-` and `0` flags, widths and precisions, and `scan`, like `sscanf()`, with `%c %d %x %s %f`, where `%c` gives a character's code |
| Input and Output | `puts`, `gets stdin` |

`{*}` gives each element of a list as its own argument, like `move {*}$position`.

## API

See [MicroTCL.h](MicroTCL.h) for a list of all available functions. These are the most common:

```c
// Environment
TCL* TCL_Init(void);
void TCL_Quit(TCL* tcl);
TCL_Result TCL_Eval(TCL* tcl, const char* script);
TCL_Result TCL_EvalNamed(TCL* tcl, const char* script, const char* name);
TCL_Result TCL_Call(TCL* tcl, int argc, const char* argv[]);
const char* TCL_GetResult(TCL* tcl);
int TCL_GetErrorLine(TCL* tcl);
const char* TCL_GetErrorName(TCL* tcl);
int TCL_FormatError(TCL* tcl, char* buffer, size_t size);
TCL_Result TCL_GetResultInt(TCL* tcl, int* value);
int TCL_IsComplete(const char* script);
void TCL_SetOutput(TCL* tcl, TCL_OutputFunc func, void* userdata);
void TCL_SetErrorOutput(TCL* tcl, TCL_OutputFunc func, void* userdata);
void TCL_SetTrace(TCL* tcl, TCL_TraceFunc func, void* userdata);
void TCL_SetReadFile(TCL* tcl, TCL_ReadFileFunc func, void* userdata);

// Variables
const char* TCL_GetVar(TCL* tcl, const char* name);
TCL_Result TCL_GetVarInt(TCL* tcl, const char* name, int* value);
TCL_Result TCL_GetVarFloat(TCL* tcl, const char* name, float* value);
TCL_Result TCL_SetVar(TCL* tcl, const char* name, const char* value);
TCL_Result TCL_SetVarInt(TCL* tcl, const char* name, int value);
TCL_Result TCL_SetVarFloat(TCL* tcl, const char* name, float value);

// Custom Commands
TCL_Result TCL_CreateCommand(TCL* tcl, const char* name, TCL_CommandFunc func, void* userdata, TCL_DeleteFunc deleteFunc);
TCL_Result TCL_CheckArgs(TCL* tcl, int argc, int minimum, int maximum, const char* usage);
TCL_Result TCL_ParseInt(TCL* tcl, const char* text, int* value);
TCL_Result TCL_GetIndex(TCL* tcl, const char* text, const char* const choices[], int count, const char* kind, int* index);
TCL_Result TCL_SetResult(TCL* tcl, const char* text);
TCL_Result TCL_SetResultFormat(TCL* tcl, const char* format, ...);
TCL_Result TCL_SetResultInt(TCL* tcl, int value);
TCL_Result TCL_SetResultFloat(TCL* tcl, float value);
TCL_Result TCL_SetResultList(TCL* tcl, int count, const char* const* items);
TCL_Result TCL_Error(TCL* tcl, const char* format, ...);
```

## Writing commands

[examples/embed.c](examples/embed.c) is a small game driven by scripts, which shows each of these.

- **Add them from a table** with `TCL_CreateCommands()`, with the application's state as each one's `userdata`. For state that every command shares, `TCL_SetUserData()` and `TCL_GetUserData()` work too.
- **Check the arguments first**, with `TCL_CheckArgs(tcl, argc, minimum, maximum, usage)`, where `usage` is how to call it, like `"move dx dy ?speed?"`, for Tcl's `wrong # args: should be "move dx dy ?speed?"`. Then parse them with `TCL_ParseInt()`, `TCL_ParseFloat()` and `TCL_ParseBoolean()`, which set Tcl's errors, like `expected integer but got "abc"`. `TCL_ParseIntRange()` limits the number too, like `speed must be from 1 to 10 but got "11"`, and `TCL_GetIndex()` finds a subcommand or an option in a list of choices, like `bad option "-x": must be -flip or -scale`.
- **Return a value** with `TCL_SetResult()`, `TCL_SetResultInt()`, `TCL_SetResultFloat()` or `TCL_SetResultBoolean()`, and a list, like a position, with `TCL_SetResultList()`, which quotes what needs it. Return `TCL_OK`.
- **Fail** with `return TCL_Error(tcl, "...")`, which is on the line of the command. Its arguments can include the result, like `TCL_Error(tcl, "failed: %s", TCL_GetResult(tcl))`. When a command evaluates a script and passes on its `TCL_ERROR` without a new message, the error keeps the name and line of that script.
- **Stop the script**, like for an exit command or a closed window, with `return TCL_Stop(tcl)`. Nothing in the script can catch it, and `TCL_Eval()` returns `TCL_STOP`.
- **Name the scripts** you evaluate, like with their file names, with `TCL_EvalNamed()`, so errors can be shown like `steps.tcl:12: ...`, with `TCL_GetErrorName()` and `TCL_GetErrorLine()`.
- **Show where errors are** with `TCL_FormatError(tcl, buffer, size)`, which writes them like `snprintf()`, as `steps.tcl:12: message`, `line 12: message` for a script of more than one line without a name, or only the message.
- **Call a command or `proc` from C**, like `update $dt` each frame or `on_click $x $y`, with `TCL_Call(tcl, argc, argv)`, which takes the words as they are, without quoting or parsing them. An error within a `proc` is at its line, otherwise it has no line.
- **Read files your own way**, like from a virtual file system, with `TCL_SetReadFile()`, which `source` reads them with. By default it's `fopen()`, relative to the current directory, like Tcl. To find them another way, like relative to the running script, replace `source` with `TCL_CreateCommand()` after `TCL_Init()`.
- **Limit untrusted scripts** with `TCL_SetCommandLimit()`, `TCL_SetDepthLimit()` and `TCL_SetStringLimit()`, so they can't run forever, nest too deeply or use up the memory.
- **Trace them** with `TCL_SetTrace()`, which is called before each command with its script's name and line, to print what a script is doing, or to stop at a command like a debugger.
- **Read a script a line at a time**, like in a shell, with `TCL_IsComplete()`, which says when its braces, brackets and quotes are closed.

Lifetimes:

- `TCL_GetResult()` and `TCL_GetVar()` stay valid until the result or variable changes, like with `TCL_Eval()`
- A command's `argv` is only valid during the call
- A command can call `TCL_Eval()`, and delete or replace any command, even itself or a running `proc`
- Don't call `TCL_Quit()` from within a command
- Use each interpreter from only one thread at a time. Separate interpreters share nothing

## C standard library

Define any of these before the implementation to use your own:

```c
#define MICROTCL_MALLOC(size) my_malloc(size)
#define MICROTCL_FREE(pointer) my_free(pointer)
#define MICROTCL_REALLOC(pointer, size) my_realloc(pointer, size) // Optional, to grow memory in place
#define MICROTCL_MEMCPY(destination, source, size) my_memcpy(destination, source, size)
#define MICROTCL_MEMCMP(a, b, size) my_memcmp(a, b, size)
#define MICROTCL_STRLEN(text) my_strlen(text)
#define MICROTCL_VSNPRINTF(buffer, size, format, args) my_vsnprintf(buffer, size, format, args)
#define MICROTCL_STRTOF(text, end) my_strtof(text, end)
#define MICROTCL_FTOA(value, buffer, size) my_ftoa(value, buffer, size) // Writes a float, for C libraries without vsnprintf's %e
#define MICROTCL_OUTPUT(text, length) my_write(text, length) // Where puts writes
#define MICROTCL_ERROR_OUTPUT(text, length) my_write_error(text, length) // Where puts stderr writes
#define MICROTCL_INPUT(buffer, size) my_read_line(buffer, size) // Where gets reads, returning the length
#define MICROTCL_RAND(tcl) my_random(tcl) // What rand() gives, a float from 0 up to but not including 1
#define MICROTCL_SRAND(tcl, seed) my_seed(tcl, seed) // Seeds it for srand(), and needed along with MICROTCL_RAND
#define MICROTCL_SEED my_first_seed() // What rand() starts from, without the two above. The same each time by default
#define MICROTCL_MAX_STRING 4096 // Stops a script using up the memory. Defaults to INT_MAX
#define MICROTCL_API static // How the functions are declared
#define MICROTCL_IMPLEMENTATION
#include "MicroTCL.h"
```

To have a smaller compilation, it's possible to use the following:

```c
#define MICROTCL_NO_FLOAT          // Whole numbers only, without needing strtof()
#define MICROTCL_NO_STRING         // No string command
#define MICROTCL_NO_STRING_IS      // No string is
#define MICROTCL_NO_LISTS          // No list commands, like lindex, lsort and split
#define MICROTCL_NO_LIST_EXTRAS    // No lsearch, lsort, lreverse or lrepeat
#define MICROTCL_NO_UPLEVEL        // No upvar or uplevel
#define MICROTCL_NO_FORMAT         // No format command
#define MICROTCL_NO_SCAN           // No scan command
#define MICROTCL_NO_EXPR_FUNCTIONS // No expr functions, like abs() and round()
#define MICROTCL_NO_MATH           // No expr math functions, like sqrt() and sin(), so no math.h or -lm
#define MICROTCL_NO_RAND           // No expr rand() or srand()
#define MICROTCL_NO_SOURCE         // No source command, or TCL_SetReadFile()
#define MICROTCL_IMPLEMENTATION
#include "MicroTCL.h"
```

To leave out `stdio.h`, define either:

- `MICROTCL_VSNPRINTF` and `MICROTCL_NO_STDIO`: there's no `gets`, and `puts` is discarded unless `MICROTCL_OUTPUT` or `TCL_SetOutput()` is used. `puts stderr` goes where `puts` does
- `MICROTCL_VSNPRINTF`, `MICROTCL_OUTPUT`, `MICROTCL_ERROR_OUTPUT` and `MICROTCL_INPUT`: `puts` and `gets` use yours

Either way, `source` reads no files unless `TCL_SetReadFile()` is used.

## Differences from Tcl

- Whole numbers are C `int`s, and wrap around rather than growing. Hex, octal and binary numbers go up to `0xFFFFFFFF`, and are the `int` with the same bits, as in C, so `expr {0xFF0000FF}` is `-16776961`, and `format 0x%08X` writes it back as `0xFF0000FF`. Decimal numbers outside an `int`, like `3000000000`, are `float`s, so they lose digits, or with `MICROTCL_NO_FLOAT`, are an error
- Other numbers are `float`s, rather than `double`s, so they have about 7 significant digits
- `rand()` gives the same numbers each time, unless `srand()` or `MICROTCL_SEED` is used, as there's no clock to start from
- Strings are bytes, so `string length` counts bytes rather than characters, and `string is` classes, like `alpha`, and `-nocase` are ASCII. `string is` has `-strict`, but not `-failindex`
- The channels are `stdin`, `stdout` and `stderr`, without `open` or `close`
- `source` has no `-encoding`
- Arrays are variables named like `name(index)`, without the `array` command
- `format` has no `%n$` positions, `*` widths, size letters like `%ld`, `+`, space or `#` flags, or `%o %b %p %a`. Its widths and precisions count bytes, and `%c` gives one byte. `scan` has no widths, `*` or `%n$`, and its `%c` gives a byte's code
- `switch` matches with `-exact` or `-glob`, without `-regexp` or `-nocase`
- `lsort` has `-ascii`, `-integer`, `-increasing` and `-decreasing`, and `lsearch` has `-exact` and `-glob`
- There are no namespaces (apart from `$::name` for a global), `regexp`, or `dict`
- `expr` has no `**`, `^`, `~`, `in` or `ni`, though there's `pow()`
- Expression syntax errors are reported more simply

## tclsh

[bin/tclsh.c](bin/tclsh.c) is a shell for MicroTCL, like Tcl's. Run it alone for an interactive shell, or give it a script, which gets `argv0`, `argv`, `argc`, `exit`, and `help` to list the available commands.

```tcl
# hello.tcl
if {$argc == 0} {
    puts "usage: $argv0 name ?name ...?"
    exit 1
}
foreach name $argv {
    puts "Hello, $name!"
}
puts [format "Greeted %d of them." $argc]
```

```bash
./build/tclsh hello.tcl first second
# Hello, first!
# Hello, second!
# Greeted 2 of them.

./build/tclsh # An interactive shell
```

## Playground

Try MicroTCL in your browser at [robloach.github.io/MicroTCL](https://robloach.github.io/MicroTCL/), which runs `tclsh` with WebAssembly. To build it with [Emscripten](https://emscripten.org):

```bash
make -C examples/web
python3 -m http.server -d examples/web
```

Each release publishes it to the `gh-pages` branch, with `npm run deploy` in `examples/web`.

## Build

Builds `tclsh` and the examples, and runs the tests:

```bash
cmake -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## CMake

MicroTCL is the `MicroTCL::MicroTCL` target, from FetchContent:

```cmake
include(FetchContent)
FetchContent_Declare(MicroTCL
    GIT_REPOSITORY https://github.com/RobLoach/MicroTCL.git
    GIT_TAG main
)
FetchContent_MakeAvailable(MicroTCL)
target_link_libraries(my_app PRIVATE MicroTCL::MicroTCL)
```

Or, once installed with `cmake --install build`, from `find_package(MicroTCL)`.

## License

[zlib](LICENSE), Copyright (c) 2026 [Rob Loach](https://robloach.net)
