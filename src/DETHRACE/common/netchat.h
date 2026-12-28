#ifndef NETCHAT_H
#define NETCHAT_H

#include "dr_types.h"

// dethrace-wide: messages between the players, in the race and in the waiting room. Typed with the original's key, or a phrase from a list for
// those with a controller: hold RB, choose with the right stick or the D-pad, let go. docs/MULTIPLAYER.md

int Chat_Allowed(void); // the host can switch messages off for a game ("Abuse-o-Matic" in the game's options)
void Chat_GameBegins(void);

// A message of the active seat. A host's text can be an order: "/MUTE NAME", "/UNMUTE NAME", "/KICK NAME"
void Chat_Say(const char* pText);
void Chat_Received(const tNet_message_chat* pChat);
int Chat_HostPassesOn(tPlayer_ID pSender); // not from the muted, and not too many

// The list of phrases, of the active seat, once per poll of its controller. 1 = open: the right stick and the D-pad belong to it
int Chat_Input(int pRB, float pStick_y, int pUp, int pDown);
int Chat_IsOpen(void);
void Chat_Close(void);

void Chat_Draw(void);  // in the race, over the finished picture
void Chat_Lobby(void); // in the waiting room, after the keys were read: takes them away from the screen while somebody types
void Chat_DrawLobby(void);

#endif
