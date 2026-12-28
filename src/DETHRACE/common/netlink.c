// dethrace-wide: the two simplest ways for messages (netlink.h): to nobody, when all players sit here, and the original's own network

#include "netlink.h"
#include "network.h"
#include "pd/net.h"
#include <stddef.h>
#include <string.h>

#ifndef DETHRACE_NET

// Builds without the new network (browser, comparison with the original): the old one. With it gLink_network is in netonline.c

static void OldSearch(int pOn) {

    if (pOn) {
        PDNetStartProducingJoinList();
    } else {
        PDNetEndJoinList();
    }
}

static int OldSend(tNet_game_details* pGame, tNet_message* pMessage, void* pAddress, int pGuaranteed) {
    return PDNetSendMessageToAddress(pGame, pMessage, pAddress);
}

static int OldSendToAll(tNet_game_details* pGame, tNet_message* pMessage, int pGuaranteed) {
    return PDNetSendMessageToAllPlayers(pGame, pMessage);
}

const tNet_link gLink_network = {
    1,
    0,
    PDNetGetHeaderSize,
    PDNetInitialise,
    PDNetShutdown,
    PDNetHostGame,
    PDNetHostFinishGame,
    PDNetLeaveGame,
    PDNetSetPlayerSystemInfo,
    PDNetJoinGame,
    OldSearch,
    NULL,
    PDNetExtractGameID,
    OldSend,
    OldSendToAll,
    PDNetGetNextMessage,
};

#endif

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
static int ThrowAway(tNet_game_details* pGame, tNet_message* pMessage, int pGuaranteed) {

    pMessage->guarantee_number = 0;
    NetDisposeMessage(pGame, pMessage);
    return 0;
}

static int ThrowAwayTo(tNet_game_details* pGame, tNet_message* pMessage, void* pAddress, int pGuaranteed) {

    return ThrowAway(pGame, pMessage, pGuaranteed);
}

static int NoJoin(tNet_game_details* pGame, char* pPlayer_name) {
    return -1;
}

static void NoSearch(int pOn) {
}

static int NotFound(tNet_game_details* pGame) {
    return 0;
}

static tU32 NoID(tNet_game_details* pGame) {
    return 0;
}

static tNet_message* NoMessage(tNet_game_details* pGame, void** pSender_address) {

    *pSender_address = NULL;
    return NULL;
}

const tNet_link gLink_nothing = {
    0,
    1,
    Zero,
    Zero,
    Zero,
    Host,
    Nothing,
    Nothing,
    NoAddress,
    NoJoin,
    NoSearch,
    NotFound,
    NoID,
    ThrowAwayTo,
    ThrowAway,
    NoMessage,
};

const tNet_link* gNet_link = &gLink_network;
