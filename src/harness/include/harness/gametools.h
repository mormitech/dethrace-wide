#ifndef HARNESS_GAMETOOLS_H
#define HARNESS_GAMETOOLS_H

/*
 * dethrace-wide: the MCP tools that need the game's own data (cheats, cars, race, opponents, map). The MCP server parses the
 * request and formats the answer, the game (mcpgame.c) does the work: it fills in gGame_tool. All of it runs on the game thread.
 */

typedef struct {
    const char* name;  /* cheat or attribute; NULL = not given */
    const char* car;   /* one car */
    const char* cars;  /* several, separated by commas */
    const char* group;
    int has_value;
    double value;
    int has_seconds;
    double seconds;
    int on;       /* 1 = on (also when not given), 0 = off */
    int all;      /* every car of the game, read from the car files */
    int describe; /* with units, ranges and explanations */
} tGame_tool_args;

/* Answers with malloc'd text. *pError is set when the request was refused. NULL until a race has run. */
extern char* (*gGame_tool)(const char* pTool, const tGame_tool_args* pArgs, int* pError);

#endif
