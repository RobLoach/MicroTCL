/*
 * tclsh.c - A shell for MicroTCL
 *
 * Usage:
 *   tclsh                    Read commands interactively, printing each result.
 *   tclsh file.tcl ?arg ...? Run a script.
 *
 * Sets tcl_interactive to 1 in the interactive shell, and 0 otherwise, like Tcl's tclsh. Adds the
 * exit command, which ends the shell with an optional exit code. Exit codes are cut down to their
 * lowest byte by POSIX, like Tcl's tclsh, but a non-zero one that would become 0 is 1 instead.
 */
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MICROTCL_IMPLEMENTATION
#include "../MicroTCL.h"

/* Completeness, which follows Tcl's parsing rules without evaluating anything. */

static int ScanScript(const char** text, int nested);

static int IsSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f';
}

static int IsWordEnd(char c, int nested) {
    return c == '\0' || IsSpace(c) || c == '\n' || c == ';' || (nested && c == ']');
}

/* Skips a word, returning 0 if the script ends before the word does. */
static int ScanWord(const char** text, int nested) {
    const char* p = *text;
    if (*p == '{') {
        int depth = 1;
        for (p++; depth > 0; p++) {
            if (*p == '\0') {
                return 0;
            }
            if (*p == '\\') {
                if (*++p == '\0') {
                    return 0;
                }
            }
            else if (*p == '{') {
                depth++;
            }
            else if (*p == '}') {
                depth--;
            }
        }
        *text = p;
        return 1;
    }

    int quoted = *p == '"';
    if (quoted) {
        p++;
    }
    for (;;) {
        if (quoted ? *p == '"' : IsWordEnd(*p, nested)) {
            break;
        }
        if (*p == '\0') {
            return 0;
        }
        if (*p == '\\') {
            if (*++p == '\0') {
                return 0;
            }
            p++;
        }
        else if (*p == '[') {
            p++;
            if (!ScanScript(&p, 1)) {
                return 0;
            }
        }
        else {
            p++;
        }
    }
    *text = quoted ? p + 1 : p;
    return 1;
}

/* Skips the commands of a script, or of a [command substitution] up to its ]. */
static int ScanScript(const char** text, int nested) {
    const char* p = *text;
    for (;;) {
        while (IsSpace(*p) || *p == '\n' || *p == ';') {
            p++;
        }
        if (*p == '\\') {
            if (p[1] == '\0') {
                return 0;
            }
            if (p[1] == '\n') {
                p += 2;
                continue;
            }
        }
        if (*p == '\0') {
            return !nested;
        }
        if (nested && *p == ']') {
            *text = p + 1;
            return 1;
        }
        if (*p == '#') {
            while (*p != '\0' && *p != '\n') {
                if (*p == '\\' && *++p == '\0') {
                    return 0;
                }
                p++;
            }
            continue;
        }
        for (;;) {
            while (IsSpace(*p)) {
                p++;
            }
            if (*p == '\\' && p[1] == '\n') {
                p += 2;
                continue;
            }
            if (*p == '\\' && p[1] == '\0') {
                return 0;
            }
            if (*p == '\0' || *p == '\n' || *p == ';' || (nested && *p == ']')) {
                break;
            }
            if (!ScanWord(&p, nested)) {
                return 0;
            }
        }
    }
}

/*
 * Whether a script is complete, with its braces, brackets and quotes closed, and not ending with a
 * backslash, so the shell knows when to stop reading lines.
 */
static int IsComplete(const char* script) {
    return ScanScript(&script, 0);
}

#ifndef TCLSH_NO_MAIN
static TCL* tcl = NULL;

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
    if (code != 0 && code % 256 == 0) {
        code = 1;
    }
    fflush(stdout);
    exit(code);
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
 * reads them itself, rather than with gets, so that scripts can't change how the shell reads.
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
            break;
        }
        if (!IsComplete(command)) {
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
    free(command);
    return result;
}

/* Describes why a file couldn't be read, like Tcl does. */
static const char* FileError(int error) {
    switch (error) {
#ifdef ENOENT
        case ENOENT:
            return "no such file or directory";
#endif
#ifdef EACCES
        case EACCES:
            return "permission denied";
#endif
#ifdef EISDIR
        case EISDIR:
            return "illegal operation on a directory";
#endif
        default:
            return strerror(error);
    }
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
    char* args = TCL_MergeList((argc > 2) ? argc - 2 : 0, (const char* const*)argv + 2);
    TCL_SetVar(tcl, "argv", (args != NULL) ? args : "");
    TCL_Free(args);
    char count[16];
    snprintf(count, sizeof(count), "%d", (argc > 2) ? argc - 2 : 0);
    TCL_SetVar(tcl, "argc", count);

    TCL_SetVar(tcl, "tcl_interactive", (argc > 1) ? "0" : "1");

    int result = 0;
    if (argc > 1) {
        errno = 0;
        FILE* file = fopen(argv[1], "rb");
        char* script = (file != NULL) ? ReadAll(file) : NULL;
        // A directory opens, but can't be read.
        if (file == NULL || (script != NULL && ferror(file))) {
            fprintf(stderr, "couldn't read file \"%s\": %s\n", argv[1], FileError(errno));
            result = 1;
        }
        else if (script == NULL) {
            fprintf(stderr, "tclsh: out of memory\n");
            result = 1;
        }
        else {
            result = RunScript(argv[1], script);
        }
        if (file != NULL) {
            fclose(file);
        }
        free(script);
    }
    else {
        result = Interactive();
    }

    TCL_Quit(tcl);
    return result;
}
#endif // TCLSH_NO_MAIN
