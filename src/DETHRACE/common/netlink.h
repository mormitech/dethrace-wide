#ifndef NETLINK_H
#define NETLINK_H

// dethrace-wide: what carries the messages of a session to other computers. All sending and receiving goes through gNet_link.

#include "dr_types.h"

typedef struct tNet_link {
    int online;     // 0: there is nobody else, no socket is opened and messages go nowhere
    int guarantees; // 1: a guaranteed message arrives, or the connection is lost; nothing has to be repeated or confirmed by the game
    int (*header_size)(void);
    int (*open)(void); // 0 = it worked
    int (*close)(void);
    int (*host)(tNet_game_details* pGame, char* pHost_name, void** pHost_address);
    void (*finish)(tNet_game_details* pGame); // the host ends the game
    void (*leave)(tNet_game_details* pGame);
    void (*set_address)(tNet_game_player_info* pPlayer, void* pAddress);
    int (*join)(tNet_game_details* pGame, char* pPlayer_name); // 0 = it worked
    void (*search)(int pOn);
    int (*found)(tNet_game_details* pGame); // the next game that was found or heard from again; 0 = no news
    tU32 (*game_id)(tNet_game_details* pGame);
    int (*send)(tNet_game_details* pGame, tNet_message* pMessage, void* pAddress, int pGuaranteed);
    int (*send_to_all)(tNet_game_details* pGame, tNet_message* pMessage, int pGuaranteed);
    tNet_message* (*receive)(tNet_game_details* pGame, void** pSender_address);
} tNet_link;

extern const tNet_link gLink_network;
extern const tNet_link gLink_nothing; // all players are at this computer

extern const tNet_link* gNet_link; // the network, unless a game chose otherwise. Choose before NetInitialise; NetShutdown goes back.

#endif
