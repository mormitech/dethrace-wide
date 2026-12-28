#ifndef NETONLINE_H
#define NETONLINE_H

// dethrace-wide: gLink_network (netlink.h) over UDP. The host is the centre: every computer is connected to the host only, and what a player says to all goes
// through the host, which also checks that they may say it. docs/NETWORK.md
//
// In pd_net_info a player has the number of their computer (the host is 0) with port 0. A game that was found has a number in the list of found games and
// a port that is not 0; until one joins it, there is no connection.

#include "dr_types.h"
#include "harness/udp.h"

#define NET_COMPUTERS UDP_MAX_PEERS
#define NET_DEFAULT_PORT 12286
#define NET_PORTS 8 // the host takes the first free one, whoever searches asks them all

// Why there is no connection (any more). The host says it to the other computer, so the numbers are part of the protocol
typedef enum tNet_reason {
    eNet_reason_lost = 0, // nothing was heard for too long, or nobody is there
    eNet_reason_left = 1,
    eNet_reason_host_ended = 2,
    eNet_reason_version = 3,
    eNet_reason_data = 4, // other cars
    eNet_reason_nonsense = 5,
    eNet_reason_kicked = 6,
    eNet_reason_password = 7,
    eNet_reason_none = 8
} tNet_reason;

typedef struct tNet_online_state {
    int open;
    int hosting;
    int port;
    int me;        // the number of this computer, 0 = host, -1 = not in a game
    int computers; // connected, without this one
    int refused;   // messages thrown away because something in them could not be, or was not allowed
    tNet_reason reason;
    char other_version[32]; // of the host, if it was the reason
} tNet_online_state;

// The game at an address the player typed in ("192.168.1.20", with ":port" if it is not the usual one). 0 if the address means nothing
int NetOnline_GameAt(const char* pAddress, tNet_game_details* pGame);
// Looks there too when searching: for a game that a search in the local network does not reach
void NetOnline_AlsoSearch(const char* pAddress);
// The same for what a player typed, a name too; "" = nowhere else. 0 if it means nothing. NetOnline_SearchState tells what came of it
int NetOnline_SearchAt(const char* pAddress);
typedef enum tNet_search {
    eNet_search_none, // no address
    eNet_search_asking,
    eNet_search_silent, // no answer for some seconds
    eNet_search_found,
    eNet_search_version // there is a game, of another version
} tNet_search;
// Has the address of NetOnline_SearchAt answered?
tNet_search NetOnline_SearchState(void);
// Client: after a refusal. Forgets the connection, not the games that were found
void NetOnline_TryAgain(void);
// Only there; "" = everywhere again
void NetOnline_SearchOnly(const char* pAddress);

// A copy of everything about the connection, for the screens, the MCP server and crash reports. Without addresses
void NetOnline_State(tNet_online_state* pState);
const char* NetOnline_Note(int pIndex, int* pSeconds_ago); // what happened, oldest first; NULL after the last one. No addresses, no names
void NetOnline_CrashContext(void (*print)(const char* fmt, ...));
int NetOnline_IsConnected(int pComputer);
int NetOnline_NeedsPassword(const tNet_game_details* pGame); // a game that was found
int NetOnline_Failed(void);                                  // the host refused us or cannot be reached
int NetOnline_StatsOf(int pComputer, tUdp_stats* pStats);
int NetOnline_ComputerOf(int pPlayer_index); // -1: this one
void NetOnline_Kick(int pComputer);          // and nobody from that address comes back into this game
const char* NetOnline_WhyNot(void);          // the reason why there is no game, for the player
const char* NetOnline_HostGoneText(void);    // in place of the usual message, or NULL
void NetOnline_Service(void);                // looks after silent connections; NetService calls it
void NetOnline_ChangeAddress(void);          // for testing

#endif
