#ifndef _MCPGAME_H_
#define _MCPGAME_H_

// dethrace-wide: the game's side of the MCP tools for cheats, cars, race, opponents and map, see mcpgame.c.

// Around the part of the race loop where the MCP server is polled: only there may a tool change the game.
void McpGameEnter(void);
void McpGameLeave(void);

#endif
