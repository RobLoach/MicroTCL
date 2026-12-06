/*
 * tclsh.c - A shell for MicroTCL
 *
 * Usage:
 *   tclsh                    Read commands interactively, printing each result.
 *   tclsh file.tcl ?arg ...? Run a script, with argv0, argv and argc set like Tcl's tclsh.
 *   tclsh < file.tcl         Run the script from stdin.
 *
 * Adds the exit command, which ends the shell with an optional exit code.
 */
// isatty() is POSIX rather than C99.
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200112L
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <io.h>
#define TCLSH_INTERACTIVE() _isatty(_fileno(stdin))
#elif defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#define TCLSH_INTERACTIVE() isatty(STDIN_FILENO)
#else
#define TCLSH_INTERACTIVE() 1
#endif

#define MICROTCL_IMPLEMENTATION
#include "../MicroTCL.h"

static TCL* tcl = NULL;

/* exit ?returnCode? */
static TCL_Result Exit(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)userdata;
    long long code = 0;
    if (argc > 2) {
        return TCL_Error(tcl, "wrong # args: should be \"exit ?returnCode?\"");
    }
    if (argc == 2 && TCL_GetInt(tcl, argv[1], &code) != TCL_OK) {
        return TCL_ERROR;
    }
    fflush(stdout);
    exit((int)code);
}

/* Reads a whole file or stream into memory, to free with free(). */
static char* ReadAll(FILE* file) {
    size_t length = 0;
    size_t capacity = 4096;
    char* text = (char*)malloc(capacity);
    while (text != NULL) {
        size_t read = fread(text + length, 1, capacity - length - 1, file);
        length += read;
        if (length + 1 < capacity) {
            break;
        }
        capacity *= 2;
        char* grown = (char*)realloc(text, capacity);
        if (grown == NULL) {
            free(text);
            return NULL;
        }
        text = grown;
    }
    if (text != NULL) {
        text[length] = '\0';
    }
    return text;
}

/* Runs a whole script, reporting where an error is. */
static int RunScript(const char* name, const char* script) {
    if (TCL_Eval(tcl, script) != TCL_OK) {
        // Flushed first, so that the error comes after the output before it.
        fflush(stdout);
        fprintf(stderr, "%s:%d: %s\n", name, TCL_GetErrorLine(tcl), TCL_GetResult(tcl));
        return 1;
    }
    return 0;
}

/* Reads commands a line at a time, until each is complete, printing their results. */
static int Interactive(void) {
    char line[4096];
    size_t length = 0;
    size_t capacity = 4096;
    char* command = (char*)malloc(capacity);
    if (command == NULL) {
        return 1;
    }
    command[0] = '\0';
    for (;;) {
        fputs((length == 0) ? "% " : "> ", stdout);
        fflush(stdout);
        if (fgets(line, sizeof(line), stdin) == NULL) {
            break;
        }
        size_t lineLength = strlen(line);
        if (length + lineLength + 1 > capacity) {
            capacity = (length + lineLength + 1) * 2;
            char* grown = (char*)realloc(command, capacity);
            if (grown == NULL) {
                break;
            }
            command = grown;
        }
        memcpy(command + length, line, lineLength + 1);
        length += lineLength;
        if (!TCL_IsComplete(command)) {
            continue;
        }

        if (TCL_Eval(tcl, command) == TCL_OK) {
            if (TCL_GetResult(tcl)[0] != '\0') {
                printf("%s\n", TCL_GetResult(tcl));
            }
        }
        else {
            fflush(stdout);
            fprintf(stderr, "%s\n", TCL_GetResult(tcl));
        }
        length = 0;
        command[0] = '\0';
    }
    fputs("\n", stdout);
    free(command);
    return 0;
}

int main(int argc, char* argv[]) {
    tcl = TCL_Init();
    if (tcl == NULL) {
        fprintf(stderr, "tclsh: out of memory\n");
        return 1;
    }
    TCL_CreateCommand(tcl, "exit", Exit, NULL, NULL);

    // argv0, argv and argc, like Tcl's tclsh.
    TCL_SetVar(tcl, "argv0", (argc > 1) ? argv[1] : argv[0]);
    char* args = TCL_Merge((argc > 2) ? argc - 2 : 0, (const char* const*)argv + 2);
    TCL_SetVar(tcl, "argv", (args != NULL) ? args : "");
    TCL_Free(args);
    char count[16];
    snprintf(count, sizeof(count), "%d", (argc > 2) ? argc - 2 : 0);
    TCL_SetVar(tcl, "argc", count);

    int result = 0;
    if (argc > 1) {
        FILE* file = fopen(argv[1], "rb");
        if (file == NULL) {
            fprintf(stderr, "couldn't read file \"%s\": no such file or directory\n", argv[1]);
            result = 1;
        }
        else {
            char* script = ReadAll(file);
            fclose(file);
            result = (script != NULL) ? RunScript(argv[1], script) : 1;
            free(script);
        }
    }
    else if (TCLSH_INTERACTIVE()) {
        result = Interactive();
    }
    else {
        char* script = ReadAll(stdin);
        result = (script != NULL) ? RunScript("stdin", script) : 1;
        free(script);
    }

    TCL_Quit(tcl);
    return result;
}
