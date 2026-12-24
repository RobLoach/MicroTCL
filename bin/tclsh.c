/*
 * tclsh.c - A shell for MicroTCL
 *
 * Usage:
 *   tclsh                    Read commands interactively, printing each result.
 *   tclsh file.tcl ?arg ...? Run a script.
 *
 * A script is run with `source`, so its errors say where they are, like "script.tcl:3: message".
 * Sets tcl_interactive to 1 in the interactive shell, and 0 otherwise, like Tcl's tclsh. Adds the
 * help command, which lists the available commands, and the exit command, which ends the shell
 * with an optional exit code. Exit codes are cut down to their lowest byte by POSIX, like Tcl's
 * tclsh, but a non-zero one that would become 0 is 1 instead.
 */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MICROTCL_IMPLEMENTATION
#include "../MicroTCL.h"

static TCL* tcl = NULL;

/* The code given to exit, once it's stopped the script. */
static int exitCode = 0;

/* exit ?returnCode? */
static TCL_Result Exit(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)userdata;
    int code = 0;
    if (argc > 2) {
        return TCL_WrongArgs(tcl, "exit ?returnCode?");
    }
    if (argc == 2 && TCL_ParseInt(tcl, argv[1], &code) != TCL_OK) {
        return TCL_ERROR;
    }
    // A non-zero code that would be cut down to 0 by POSIX, like 256, is 1 instead.
    exitCode = (code != 0 && code % 256 == 0) ? 1 : code;
    return TCL_Stop(tcl);
}

/* help, returning the available commands in order. */
static TCL_Result Help(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)argv;
    (void)userdata;
    if (argc != 1) {
        return TCL_WrongArgs(tcl, "help");
    }
    return TCL_Eval(tcl, "lsort [info commands]");
}

/* Runs a script file with source, reporting where an error is, and returning the exit code. */
static int RunScript(const char* fileName) {
    const char* call[] = {"source", fileName};
    TCL_Result result = TCL_Call(tcl, 2, call);
    if (result == TCL_STOP) {
        return exitCode;
    }
    if (result != TCL_OK) {
        // Like "script.tcl:3: message", or only the message when the file couldn't be read.
        int length = TCL_FormatError(tcl, NULL, 0);
        char* message = (length >= 0) ? (char*)malloc((size_t)length + 1) : NULL;
        if (message != NULL) {
            TCL_FormatError(tcl, message, (size_t)length + 1);
        }
        // Flushed first, so that the error comes after the output before it.
        fflush(stdout);
        fprintf(stderr, "%s\n", (message != NULL) ? message : TCL_GetResult(tcl));
        free(message);
        return 1;
    }
    return 0;
}

/*
 * Appends a line of stdin to a command, ending it with a newline, growing the command as needed.
 * Returns 1 for a line, 0 at the end of the input, and -1 when out of memory.
 */
static int ReadLine(char** command, size_t* length, size_t* capacity) {
    size_t start = *length;
    for (;;) {
        if (*capacity - *length < 256) {
            char* grown = (char*)realloc(*command, *capacity * 2);
            if (grown == NULL) {
                return -1;
            }
            *command = grown;
            *capacity *= 2;
        }
        size_t room = *capacity - *length;
        if (fgets(*command + *length, (room > INT_MAX) ? INT_MAX : (int)room, stdin) == NULL) {
            (*command)[*length] = '\0';
            break;
        }
        *length += strlen(*command + *length);
        if (*length > start && (*command)[*length - 1] == '\n') {
            break;
        }
    }
    if (*length == start) {
        return 0;
    }

    // The last line might not have a newline, and Windows line endings lose their \r, like gets.
    if ((*command)[*length - 1] != '\n') {
        (*command)[(*length)++] = '\n';
    }
    else if (*length - start >= 2 && (*command)[*length - 2] == '\r') {
        (*command)[--(*length) - 1] = '\n';
    }
    (*command)[*length] = '\0';
    return 1;
}

/*
 * Reads commands from stdin a line at a time, until each is complete, printing their results. It
 * reads them itself, rather than with gets, so that scripts can't change how the shell reads. One
 * that's unfinished when the input ends still runs, like in a script, to say what it's missing.
 */
static int Interactive(void) {
    size_t length = 0;
    size_t capacity = 4096;
    char* command = (char*)malloc(capacity);
    if (command == NULL) {
        fprintf(stderr, "tclsh: out of memory\n");
        return 1;
    }
    command[0] = '\0';
    int result = 0;
    for (;;) {
        fputs((length == 0) ? "% " : "> ", stdout);
        fflush(stdout);
        int status = ReadLine(&command, &length, &capacity);
        if (status < 0) {
            fflush(stdout);
            fprintf(stderr, "tclsh: out of memory\n");
            result = 1;
            break;
        }
        if (status == 0) {
            fputs("\n", stdout);
            if (length == 0) {
                break;
            }
        }
        else if (!TCL_IsComplete(command)) {
            continue;
        }

        TCL_Result evaluated = TCL_Eval(tcl, command);
        if (evaluated == TCL_STOP) {
            result = exitCode;
            break;
        }
        if (evaluated == TCL_OK) {
            if (TCL_GetResult(tcl)[0] != '\0') {
                printf("%s\n", TCL_GetResult(tcl));
            }
        }
        else {
            fflush(stdout);
            fprintf(stderr, "%s\n", TCL_GetResult(tcl));
        }
        if (status == 0) {
            break;
        }
        length = 0;
        command[0] = '\0';
    }
    free(command);
    return result;
}

int main(int argc, char* argv[]) {
    tcl = TCL_Init();
    if (tcl == NULL) {
        fprintf(stderr, "tclsh: out of memory\n");
        return 1;
    }
    TCL_CreateCommand(tcl, "exit", Exit, NULL, NULL);
    TCL_CreateCommand(tcl, "help", Help, NULL, NULL);

    // argv0, argv and argc, like Tcl's tclsh.
    TCL_SetVar(tcl, "argv0", (argc > 1) ? argv[1] : argv[0]);
    int count = (argc > 2) ? argc - 2 : 0;
    char* args = TCL_MergeList(count, (const char* const*)argv + 2);
    TCL_SetVar(tcl, "argv", (args != NULL) ? args : "");
    TCL_Free(args);
    TCL_SetVarInt(tcl, "argc", count);

    TCL_SetVar(tcl, "tcl_interactive", (argc > 1) ? "0" : "1");

    int result = 0;
    if (argc > 1) {
        result = RunScript(argv[1]);
    }
    else {
        result = Interactive();
    }

    TCL_Quit(tcl);
    return result;
}
