#ifndef HARNESS_MCP_H
#define HARNESS_MCP_H

/*
 * dethrace-wide: a small MCP (Model Context Protocol) server inside the game, for tuning the automatic camera while the game runs.
 *
 * Off by default. Start the game with --mcp-port=7777 (or just --mcp for that port) and connect an MCP client to
 *   http://127.0.0.1:7777/mcp
 * The server listens on the loopback address only, checks the Host and Origin headers, and runs inside the game loop (one poll per
 * frame), so every change is applied on the game thread. Not available in the web build.
 */

#define HARNESS_MCP_DEFAULT_PORT 7777

/* Once per frame: answers what has been asked. Does not wait */
void Harness_McpPoll(void);

/* The parts that need no connection, for the tests. The answer is malloc'd, NULL when there is none */
char* Harness_McpAnswer(char* pRequest);
int Harness_McpOriginAllowed(const char* pOrigin);

#endif
