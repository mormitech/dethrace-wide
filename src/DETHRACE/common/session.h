#ifndef SESSION_H
#define SESSION_H

// dethrace-wide: a session is one game with several players and the rules of the original network game (docs/MULTIPLAYER.md). Some of its players
// sit at this computer (seats, see seat.h), others elsewhere. The network is an optional part of it, see netlink.h.

#include "dr_types.h"

int Session_IsMultiplayer(void);    // the rules for several players are on
int Session_IsHost(void);           // and this computer decides: scores, who won, the next race
int Session_IsOnline(void);         // there is a connection: others may play or join, so the game cannot wait for one of its players
int Session_HasRemotePlayers(void); // somebody plays at another computer now

// A player's number at this computer, -1 if they sit elsewhere. pIndex is their place in gNet_players.
int Session_SeatOfPlayer(int pIndex);
int Session_SeatOfID(tPlayer_ID pID);
// The other way round: the place in gNet_players of the player in this seat, -1 if they are not in the list
int Session_PlayerOfSeat(int pSeat);

// The ID of the player in this seat. New ones for every session; two computers do not get the same.
void Session_NewIDs(void);
tPlayer_ID Session_IDOfSeat(int pSeat);

// Several players at this computer: call it before NetHostGame, with the car of each (from gOpponents). The first one is seat 0.
int Session_SeatPlayers(int pCount, const int* pCars);
// Their names, after that. The first one's own name comes back when the game is over
void Session_NamePlayers(char (*pNames)[32]);
int Session_CarOfSeat(int pSeat);

// What network.c and the game loop report, so that it reaches the other seats too
void Session_ListChanged(void);
void Session_CarLoaded(int pPlayer_index);
void Session_GameBegins(void);
void Session_RaceBegins(void);
void Session_StatusChanged(tPlayer_status pNew_status);

// In the waiting room before a race every player says for themselves whether they are ready
int Session_IsReady(int pSeat);
void Session_SetReady(int pSeat, int pReady);
void Session_Ended(void);

// For the other players at this computer: a line of text, or a message that says something to one player
void Session_ShowToOthers(const char* pText);
void Session_Deliver(int pSeat, tNet_message* pMessage);
// 1 while such a message is read: what it says about the game was done already, only the player has to hear it
int Session_Delivering(void);
// From another computer: news for one player goes to the seat of that player, news for all to every seat
void Session_Arrived(tNet_message* pMessage, void* pSender_address, tU32 pReceive_time);

// Part of DETHRACE_SEAT_TEST=1. 1 = everything is right
int Session_Test(void);

#endif
