/*
 * tclsh.c - A shell for MicroTCL
 *
 * Usage:
 *   tclsh                    Read commands interactively, printing each result.
 *   tclsh file.tcl ?arg ...? Run a script, with argv0, argv and argc set like Tcl's tclsh. It
 *                            can read stdin with gets.
 *   tclsh < file.tcl         Run the script from stdin.
 *
 * Sets tcl_interactive to 1 in the interactive shell, and 0 otherwise, like Tcl's tclsh. Adds the
 * exit command, which ends the shell with an optional exit code. Define TCLSH_NO_MAIN to
 * include it without its main(), like its tests do.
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

/* Reads commands a line at a time with gets, until each is complete, printing their results. */
static int Interactive(void) {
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
        // gets gives -1 at the end of the input, and the line is put back with its newline.
        if (TCL_Eval(tcl, "gets stdin tclsh_line") != TCL_OK || strcmp(TCL_GetResult(tcl), "-1") == 0) {
            break;
        }
        const char* line = TCL_GetVar(tcl, "tclsh_line");
        if (line == NULL) {
            break;
        }
        size_t lineLength = strlen(line);
        if (length + lineLength + 2 > capacity) {
            capacity = (length + lineLength + 2) * 2;
            char* grown = (char*)realloc(command, capacity);
            if (grown == NULL) {
                break;
            }
            command = grown;
        }
        memcpy(command + length, line, lineLength);
        length += lineLength;
        command[length++] = '\n';
        command[length] = '\0';
        TCL_UnsetVar(tcl, "tclsh_line");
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

    // Whether someone is typing, for scripts to know whether to prompt.
    int interactive = argc <= 1 && TCLSH_INTERACTIVE();
    TCL_SetVar(tcl, "tcl_interactive", interactive ? "1" : "0");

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
    else if (interactive) {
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
#endif // TCLSH_NO_MAIN
