/*
 * embed.c - Embedding MicroTCL in an application, with commands of its own.
 *
 * A tiny game holds its state in C, and scripts drive it through commands: they move the player,
 * read where it is, and quit. It shows adding commands from a table with the state as their
 * userdata, checking and parsing arguments, returning lists, errors with the name and line of
 * the script, stopping a script, limits, and tracing.
 *
 *     embed            Run the scripts below.
 *     embed --trace    The same, printing each command as it runs.
 */
#include <stdio.h>
#include <string.h>

#define MICROTCL_IMPLEMENTATION
#include "../MicroTCL.h"

typedef struct Game {
    int x;
    int y;
    int moves;
} Game;

/* move dx dy: Move the player, returning how many moves it's made. */
static TCL_Result Move(TCL* tcl, int argc, const char* argv[], void* userdata) {
    Game* game = (Game*)userdata;
    int dx = 0;
    int dy = 0;
    if (TCL_CheckArgs(tcl, argc, 2, 2, "move dx dy") != TCL_OK ||
        TCL_ParseInt(tcl, argv[1], &dx) != TCL_OK || TCL_ParseInt(tcl, argv[2], &dy) != TCL_OK) {
        return TCL_ERROR;
    }
    if (dx < -1 || dx > 1 || dy < -1 || dy > 1) {
        return TCL_Error(tcl, "can only move one step at a time, not %d %d", dx, dy);
    }
    game->x += dx;
    game->y += dy;
    game->moves++;
    return TCL_SetResultInt(tcl, game->moves);
}

/* position: Where the player is, as a list, like "2 3". */
static TCL_Result Position(TCL* tcl, int argc, const char* argv[], void* userdata) {
    Game* game = (Game*)userdata;
    (void)argv;
    if (TCL_CheckArgs(tcl, argc, 0, 0, "position") != TCL_OK) {
        return TCL_ERROR;
    }
    char x[16];
    char y[16];
    snprintf(x, sizeof(x), "%d", game->x);
    snprintf(y, sizeof(y), "%d", game->y);
    const char* items[] = {x, y};
    return TCL_SetResultList(tcl, 2, items);
}

/* quit: Stop the script, which nothing in it can catch. */
static TCL_Result Quit(TCL* tcl, int argc, const char* argv[], void* userdata) {
    (void)argc;
    (void)argv;
    (void)userdata;
    return TCL_Stop(tcl);
}

/* Prints each command as it runs, with the script's name and the line it's on. */
static TCL_Result Trace(TCL* tcl, const char* name, int line, int argc, const char* argv[], void* userdata) {
    (void)tcl;
    (void)argc;
    (void)userdata;
    printf("  [%s:%d] %s\n", (name != NULL) ? name : "script", line, argv[0]);
    return TCL_OK;
}

/* Runs a script, saying how it went, like where an error is. */
static void Run(TCL* tcl, const char* name, const char* script) {
    printf("%s:\n", name);
    TCL_Result result = TCL_EvalNamed(tcl, script, name);
    if (result == TCL_OK) {
        printf("  ok: %s\n", TCL_GetResult(tcl));
    }
    else if (result == TCL_STOP) {
        printf("  stopped\n");
    }
    else {
        printf("  %s:%d: %s\n", TCL_GetErrorName(tcl), TCL_GetErrorLine(tcl), TCL_GetResult(tcl));
    }
}

int main(int argc, char* argv[]) {
    Game game = {0, 0, 0};
    TCL* tcl = TCL_Init();
    if (tcl == NULL) {
        return 1;
    }

    const TCL_CommandDef commands[] = {
        {"move", Move, &game},
        {"position", Position, &game},
        {"quit", Quit, NULL},
    };
    if (TCL_CreateCommands(tcl, commands, (int)(sizeof(commands) / sizeof(commands[0]))) != TCL_OK) {
        TCL_Quit(tcl);
        return 1;
    }

    // Scripts can't run forever, or nest too deeply.
    TCL_SetCommandLimit(tcl, 100000);
    if (argc > 1 && strcmp(argv[1], "--trace") == 0) {
        TCL_SetTrace(tcl, Trace, NULL);
    }

    Run(tcl, "walk.tcl",
        "foreach step {{1 0} {1 0} {0 1}} {\n"
        "    lassign $step dx dy\n"
        "    move $dx $dy\n"
        "}\n"
        "position\n");
    Run(tcl, "jump.tcl",
        "move 1 0\n"
        "move 2 0\n");
    Run(tcl, "done.tcl",
        "catch {quit}\n"
        "move 1 1\n");
    Run(tcl, "forever.tcl",
        "while 1 {}\n");

    printf("The player is at %d %d, after %d moves.\n", game.x, game.y, game.moves);
    TCL_Quit(tcl);
    return 0;
}
