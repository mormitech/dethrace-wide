#ifndef MCPTOOLS_H
#define MCPTOOLS_H

/* dethrace-wide, for the MCP server only: what the tools do, without the connection. */

#include "mcpjson.h"

/* Adds the list of all tools, as JSON */
void Mcp_ListTools(tSb* out);
/* Runs a tool and adds its answer. Nothing is added when the answer comes in a later frame (gMcp_later) */
void Mcp_CallTool(tJson* j, int args, const char* name, tSb* out);

int Mcp_Telemetry(tSb* text, tJson* j, int args); /* 0 when text says what went wrong */

/* An answer that comes later, set by Mcp_CallTool: a screenshot is taken from the next finished frame, and game_wait waits for something in the
 * race. The request waits in its client */
typedef struct {
    int requested;
    int wait;      /* for the race; else for a screenshot */
    unsigned shot; /* the number of the screenshot */
    unsigned mask; /* what ends the waiting, one bit each */
    double speed_above, speed_below, wall;
    unsigned timeout_ms;
} tMcp_later;

extern tMcp_later gMcp_later;

#endif
