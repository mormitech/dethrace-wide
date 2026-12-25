#include "netlink.h"
#include "network.h"
#include "pd/net.h"
#include <stddef.h>
#include <string.h>

const tNet_link gLink_network = {
    1,
    PDNetGetHeaderSize,
    PDNetInitialise,
    PDNetShutdown,
    PDNetHostGame,
    PDNetHostFinishGame,
    PDNetLeaveGame,
    PDNetSetPlayerSystemInfo,
    PDNetSendMessageToAddress,
    PDNetSendMessageToAllPlayers,
    PDNetGetNextMessage,
};

static int Zero(void) {
    return 0;
}

static int Host(tNet_game_details* pGame, char* pHost_name, void** pHost_address) {

    *pHost_address = NULL;
    return 1;
}

static void Nothing(tNet_game_details* pGame) {
}

static void NoAddress(tNet_game_player_info* pPlayer, void* pAddress) {

    memset(&pPlayer->pd_net_info, 0, sizeof(pPlayer->pd_net_info));
}

// As with the network, the message is gone after it was sent
static int ThrowAway(tNet_game_details* pGame, tNet_message* pMessage) {

    pMessage->guarantee_number = 0;
    NetDisposeMessage(pGame, pMessage);
    return 0;
}

static int ThrowAwayTo(tNet_game_details* pGame, tNet_message* pMessage, void* pAddress) {

    return ThrowAway(pGame, pMessage);
}

static tNet_message* NoMessage(tNet_game_details* pGame, void** pSender_address) {

    *pSender_address = NULL;
    return NULL;
}

const tNet_link gLink_nothing = {
    0,
    Zero,
    Zero,
    Zero,
    Host,
    Nothing,
    Nothing,
    NoAddress,
    ThrowAwayTo,
    ThrowAway,
    NoMessage,
};

const tNet_link* gNet_link = &gLink_network;
