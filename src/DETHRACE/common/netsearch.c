#include "netparts.h"
#include "globvrpb.h"
#include "harness/perf.h"
#include "netcodec.h"
#include "network.h"
#include <stdio.h>
#include <string.h>

// dethrace-wide, playing with other computers: finding games, here on the network and at an address

#ifdef DETHRACE_NET

char gFound[32][UDP_ADDRESS_TEXT]; // addresses of games
int gFound_locked[32];
static double gFound_heard[32];
int gFound_count;
int gSearching;
static double gLast_search;
static char gAlso_search[UDP_ADDRESS_TEXT];
static int gOnly_there;
static tNet_search gSearch_state;    // of the address the player typed
static double gSearch_heard;

/* ---- Searching ---- */

static int FoundNumber(const char* pAddress) {
    int oldest = 0;
    int i;

    for (i = 0; i < gFound_count; i++) {
        if (strcmp(gFound[i], pAddress) == 0) {
            gFound_heard[i] = Perf_NowMs();
            return i;
        }
        if (gFound_heard[i] < gFound_heard[oldest]) {
            oldest = i;
        }
    }
    // Full: the one that has not been heard of for the longest time makes room. The games in the list answer all the time
    i = gFound_count < COUNT_OF(gFound) ? gFound_count++ : oldest;
    snprintf(gFound[i], sizeof(gFound[0]), "%s", pAddress);
    gFound_locked[i] = 0;
    gFound_heard[i] = Perf_NowMs();
    return i;
}

static void SetFound(tNet_game_details* pGame, const char* pAddress) {

    memset(&pGame->pd_net_info, 0, sizeof(pGame->pd_net_info));
    pGame->pd_net_info.addr_in.address = FoundNumber(pAddress);
    pGame->pd_net_info.addr_in.port = 1;
}

int NetOnline_GameAt(const char* pAddress, tNet_game_details* pGame) {

    memset(pGame, 0, sizeof(*pGame));
    if (pAddress[0] == '\0' || strlen(pAddress) >= UDP_ADDRESS_TEXT) {
        return 0;
    }
    SetFound(pGame, pAddress);
    return 1;
}

void NetOnline_AlsoSearch(const char* pAddress) {
    snprintf(gAlso_search, sizeof(gAlso_search), "%s", pAddress);
    gOnly_there = 0;
}

int NetOnline_SearchAt(const char* pAddress) {
    char address[UDP_ADDRESS_TEXT];

    gSearch_state = eNet_search_none;
    NetOnline_AlsoSearch("");
    if (pAddress[0] == '\0') {
        return 1;
    }
    if (!Udp_Resolve(pAddress, NET_DEFAULT_PORT, address)) {
        return 0;
    }
    NetOnline_AlsoSearch(address);
    gSearch_state = eNet_search_asking;
    gSearch_heard = Perf_NowMs();
    gLast_search = -1e9;
    return 1;
}

tNet_search NetOnline_SearchState(void) {

    if (gSearch_state != eNet_search_none && Perf_NowMs() - gSearch_heard > SILENT_AFTER) {
        return eNet_search_silent;
    }
    return gSearch_state;
}

void NetOnline_TryAgain(void) {

    if (gEnd != NULL && !gHosting) {
        if (gComputers[0].connected) {
            Udp_Drop(gEnd, gComputers[0].peer);
        }
        NetOn_Forget();
    }
}

void NetOnline_SearchOnly(const char* pAddress) {

    NetOnline_AlsoSearch(pAddress);
    gOnly_there = pAddress[0] != '\0';
}

void NetOn_Search(int pOn) {

    gSearching = pOn;
    gLast_search = -1e9;
}

static void Ask(void) {
    tU8 question[SEARCH_SIZE];
    char address[UDP_ADDRESS_TEXT];
    int i;

    memset(question, 0, sizeof(question));
    question[0] = LOOSE;
    question[1] = 'q';
    question[2] = MAGIC & 255;
    question[3] = NET_PROTOCOL;
    for (i = 0; i < NET_PORTS && !gOnly_there; i++) {
        snprintf(address, sizeof(address), "255.255.255.255:%d", NET_DEFAULT_PORT + i);
        Udp_SendLoose(gEnd, address, NET_DEFAULT_PORT, question, sizeof(question));
        snprintf(address, sizeof(address), "127.0.0.1:%d", NET_DEFAULT_PORT + i); // another copy at this computer; a call to all does not always come back
        Udp_SendLoose(gEnd, address, NET_DEFAULT_PORT, question, sizeof(question));
    }
    if (gAlso_search[0] != '\0') {
        Udp_SendLoose(gEnd, gAlso_search, NET_DEFAULT_PORT, question, sizeof(question));
    }
}

void NetOn_Answer(const tUdp_event* e) {
    tU8 answer[SEARCH_SIZE];
    tU8 locked = (tU8)gHas_password;
    tNet_contents contents;
    tCodec c;

    if (gCurrent_net_game == NULL || gNet_mode != eNet_mode_host || gDont_allow_joiners || e->size != SEARCH_SIZE || e->data[1] != 'q'
        || e->data[2] != (MAGIC & 255) || !NetOn_Within(&gAnswers, 1.0, ANSWERS_PER_SECOND, ANSWERS_PER_SECOND)) {
        return;
    }
    memset(answer, 0, sizeof(answer));
    answer[0] = LOOSE;
    answer[1] = 'a';
    answer[2] = MAGIC & 255;
    answer[3] = NET_PROTOCOL; // what follows can only be read by the same one
    memset(&contents, 0, sizeof(contents));
    contents.header.type = NETMSGID_DETAILS;
    contents.data.details.details = *gCurrent_net_game;
    Codec_StartWriting(&c, answer + 4, sizeof(answer) - 4);
    Codec_Contents(&c, &contents, 0);
    Codec_U8(&c, &locked);
    if (!c.bad) {
        Udp_SendLoose(gEnd, e->address, NET_DEFAULT_PORT, answer, 4 + c.at);
    }
}

int NetOn_Found(tNet_game_details* pGame) {
    tUdp_event e;
    tNet_contents contents;
    tU8 locked;
    tCodec c;

    if (gEnd == NULL || !gSearching) {
        return 0;
    }
    if (Perf_NowMs() - gLast_search > SEARCH_EVERY) {
        gLast_search = Perf_NowMs();
        Ask();
    }
    while (Udp_Next(gEnd, &e)) {
        if (e.type != eUdp_loose || e.size < 5 || e.data[1] != 'a' || e.data[2] != (MAGIC & 255)) {
            continue;
        }
        if (gSearch_state != eNet_search_none && strcmp(e.address, gAlso_search) == 0) {
            gSearch_state = e.data[3] == NET_PROTOCOL ? eNet_search_found : eNet_search_version;
            gSearch_heard = Perf_NowMs();
        }
        if (e.data[3] != NET_PROTOCOL) {
            if (gOnly_there) {
                gReason = eNet_reason_version; // it is the one that is meant
            }
            continue;
        }
        Codec_StartReading(&c, e.data + 4, e.size - 4);
        Codec_Contents(&c, &contents, 0);
        Codec_U8(&c, &locked);
        if (Codec_Done(&c) && contents.header.type == NETMSGID_DETAILS) {
            *pGame = contents.data.details.details;
            SetFound(pGame, e.address);
            gFound_locked[pGame->pd_net_info.addr_in.address] = locked != 0;
            return 1;
        }
    }
    return 0;
}

#endif
