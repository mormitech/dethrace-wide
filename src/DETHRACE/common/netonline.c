#include "netonline.h"
#include "globvars.h"
#include "displays.h"
#include "globvrpb.h"
#include "harness/config.h"
#include "harness/features.h"
#include "harness/os.h"
#include "harness/perf.h"
#include "harness/router.h"
#include "harness/secret.h"
#include "harness/trace.h"
#include "netcodec.h"
#include "netchat.h"
#include "netgame.h"
#include "netlink.h"
#include "network.h"
#include "newgame.h"
#include "pd/sys.h"
#include "session.h"
#include "structur.h"
#include "utility.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef DETHRACE_NET

// The attack test switches them off, to get at what is behind (docs/LAB.md)
#ifdef DETHRACE_PLATFORM_LAB
#define LIMITS (getenv("LAB_NO_LIMITS") == NULL)
#else
#define LIMITS 1
#endif

// The first byte of every packet of a connection
enum {
    ePacket_hello = 1,   // to the host: who we are. The first thing a computer says
    ePacket_welcome = 2, // the answer: your number
    ePacket_refuse = 3,  // or: no, and why. The connection ends then
    ePacket_question = 5, // host: there is a password; prove that you know it
    ePacket_proof = 6,
    ePacket_game = 4     // messages of the game: route, sender, their clock, how many, and the messages
};

#define MAGIC 0x57527844 // "DxRW"
#define TO_ALL 255
#define LOOSE 0xff // the first byte of a packet without a connection (harness/udp.h)
#define SEARCH_EVERY 1000.0
#define SEARCH_SIZE 200 // a question is as long as its answer, so that nobody can use a host to flood somebody else
#define HELLO_TIME 5000.0
#define JOIN_TIME 30000.0 // ms that a computer may be connected without a player in the game
#define SILENT 5000      // ms, then the players see that a computer is not heard from. harness/udp.h gives up after 15 seconds
#define TRY_AGAIN 3000   // ms, then a client knocks again: its address may have changed
#define MOST_CONTENTS 200
#define MOST_WAITING 64
#define MOST_BAD 50 // so many senseless messages, and the computer is out
#define OUT_TIME 1000.0 // ms that a refused computer has to hear why
#define SILENT_AFTER 5000 // ms without an answer from the address where a player looks for a game
#define MOST_WRONG 10 // passwords from one address
// What one computer may send: a player drives with well under 100 packets a second. Whoever comes back from a gap has a lot at once
#define PACKETS_PER_SECOND 500.0
#define PACKETS_AT_ONCE 3000.0
#define BYTES_PER_PACKET 600.0
#define HEADUPS_PER_SECOND 2.0
#define HEADUPS_AT_ONCE 12.0
#define ANSWERS_PER_SECOND 50.0

// So many at once, and so many a second after that
typedef struct tLimit {
    double left;
    double at; // ms, 0 = never asked
} tLimit;

static int Within(tLimit* p, double pCount, double pPer_second, double pMost) {
    double now = Perf_NowMs();

    p->left = p->at == 0.0 ? pMost : p->left + (now - p->at) * pPer_second / 1000.0;
    p->left = p->left > pMost ? pMost : p->left;
    p->at = now;
    if (p->left < pCount) {
        return 0;
    }
    p->left -= pCount;
    return 1;
}

typedef struct tComputer {
    int connected; // the connection stands
    int peer;
    int known; // host: it said hello and was let in. Client: the host let us in
    double since;
    int bad;
    double out; // host: since when it is not listened to any more, 0 = it is
    tLimit packets, bytes, headups;
    int asked; // for the password
    tU8 question[SECRET_SALT];
    tU32 secret; // belongs to the number: whoever comes back shows both
    tU32 newest;  // clock of the newest fast packet
    tPD_net_player_info address; // what the game is given as "from where"
} tComputer;

typedef struct tWaiting {
    int size;
    int guaranteed;
    tU8* data;
} tWaiting;

static tUdp* gEnd;
static int gHosting;
static int gMe = -1;
static tComputer gComputers[NET_COMPUTERS]; // [0] is the host
static int gAgain = -1;       // client: a second connection to the host, because the first one has gone silent
static const char* gHost_gone_text;
static int gNo_port; // the wanted one is used by another program
static int gAgain_ready;      // and it stands
static double gAgain_since;
static char gHost_address[UDP_ADDRESS_TEXT];
static char gKicked[16][UDP_ADDRESS_TEXT]; // addresses without port
static int gKicked_count;
static struct {
    char address[UDP_ADDRESS_TEXT];
    int count;
} gWrong[16]; // passwords
static tU8 gSalt[SECRET_SALT]; // of this game
static tU8 gKey[SECRET_SIZE];
static int gHas_password;
static tLimit gAnswers;
static double gWaited_for[NET_COMPUTERS]; // everybody was told that this one is silent

// What happened, for the crash report and network_info: only numbers of computers, never an address or a name
#define NOTES 32
static struct {
    unsigned at; // ms
    char text[56];
} gNotes[NOTES];
static unsigned gNote_count;

static void Note(const char* pFormat, ...) {
    va_list args;

    gNotes[gNote_count % NOTES].at = (unsigned)Perf_NowMs();
    va_start(args, pFormat);
    vsnprintf(gNotes[gNote_count % NOTES].text, sizeof(gNotes[0].text), pFormat, args);
    va_end(args);
    LOG_INFO2("%s", gNotes[gNote_count % NOTES].text);
    gNote_count++;
}
static tNet_reason gReason = eNet_reason_none;
static char gOther_version[32];
static int gRefused;
static unsigned long long gRefused_types;

// Messages that have arrived and were not read yet; all of one packet
static tNet_message* gArrived[MOST_CONTENTS + 16];
static int gArrived_count;
static int gArrived_at;
static tComputer* gArrived_from;

static tWaiting gWaiting[MOST_WAITING]; // said before the host let us in
static int gWaiting_count;

static char gFound[32][UDP_ADDRESS_TEXT]; // addresses of games
static int gFound_locked[32];
static double gFound_heard[32];
static int gFound_count;
static int gSearching;
static double gLast_search;
static char gAlso_search[UDP_ADDRESS_TEXT];
static int gOnly_there;
static tNet_search gSearch_state;    // of the address the player typed
static double gSearch_heard;

static int HasPort(const tPD_net_player_info* p) {
    return p->addr_in.port != 0;
}

// Cars have to be the same: their number is what the messages contain
static tU32 DataFingerprint(void) {
    tU32 sum = 2166136261u;
    const char* s;
    int i;

    for (i = 0; i < gNumber_of_racers; i++) {
        for (s = gOpponents[i].car_file_name; *s != '\0'; s++) {
            sum = (sum ^ (tU32)(*s >= 'a' && *s <= 'z' ? *s - 32 : *s)) * 16777619u;
        }
        sum = (sum ^ '/') * 16777619u;
    }
    return sum;
}

static void Version(char* pText, int pSize) {
    snprintf(pText, pSize, "%s", Harness_CrashVersion());
}

static void Gone(tNet_game_details* pGame, tNet_message* pMessage) {

    pMessage->guarantee_number = 0;
    NetDisposeMessage(pGame, pMessage);
}

static void Forget(void) {

    memset(gComputers, 0, sizeof(gComputers));
    memset(gWaited_for, 0, sizeof(gWaited_for));
    gAgain = -1;
    gKicked_count = 0;
    memset(gWrong, 0, sizeof(gWrong));
    gHas_password = 0;
    gHosting = 0;
    gMe = -1;
    gReason = eNet_reason_none;
    gOther_version[0] = '\0';
    while (gWaiting_count > 0) {
        free(gWaiting[--gWaiting_count].data);
    }
    while (gArrived_at < gArrived_count) {
        Gone(gCurrent_net_game, gArrived[gArrived_at++]); // nobody will read it; not freed, it would keep all later ones in memory too
    }
    gArrived_count = 0;
    gArrived_at = 0;
}

static void CloseEnd(void) {

    Router_Close();
    Udp_Close(gEnd);
    gEnd = NULL;
    Forget();
}

static int OpenForClient(void) {
    tUdp_error error;

    if (!Feature_On(eFeature_network_play)) {
        return 0;
    }
    if (gEnd != NULL && !gHosting) {
        return 1;
    }
    CloseEnd();
    gEnd = Udp_Open(0, 3, &error);
    return gEnd != NULL;
}

static int Zero(void) {
    return 0;
}

static int Open(void) {

    CloseEnd();
    gRefused = 0;
    gSearching = 0;
    return !OpenForClient();
}

static int Close(void) {

    CloseEnd();
    gSearching = 0;
    return 0;
}

static int Host(tNet_game_details* pGame, char* pHost_name, void** pHost_address) {
    static tPD_net_player_info mine; // computer 0
    tUdp_error error = eUdp_error_system;
    int i;

    CloseEnd();
    if (!Feature_On(eFeature_network_play)) {
        return 0;
    }
    if (harness_game_config.net_port != 0) {
        gEnd = Udp_Open(harness_game_config.net_port, NET_COMPUTERS, &error);
    } else {
        for (i = 0; gEnd == NULL && i < NET_PORTS; i++) {
            gEnd = Udp_Open(NET_DEFAULT_PORT + i, NET_COMPUTERS, &error);
        }
    }
    if (gEnd == NULL) {
        LOG_WARN2("no port for the game (error %d)", error);
        gNo_port = error == eUdp_error_port_taken;
        return 0;
    }
    if (harness_game_config.net_password[0] != '\0') {
        if (!Secret_Random(gSalt, sizeof(gSalt))) {
            CloseEnd();
            return 0; // open to all is not what was asked for
        }
        Secret_Key(harness_game_config.net_password, gSalt, gKey);
        gHas_password = 1;
    }
    if (harness_game_config.net_open_router) {
        Router_Open(Udp_Port(gEnd));
    }
    Note(gHas_password ? "game with a password opened" : "game opened");
    gHosting = 1;
    gMe = 0;
    memset(&mine, 0, sizeof(mine));
    pGame->pd_net_info = mine;
    *pHost_address = &mine;
    return 1;
}

static void Goodbye(tNet_reason pReason) {
    int i;

    if (gEnd == NULL) {
        return;
    }
    for (i = 0; i < NET_COMPUTERS; i++) {
        if (gComputers[i].connected) {
            Udp_Disconnect(gEnd, gComputers[i].peer, pReason);
        }
    }
    Udp_Finish(gEnd, 1500);
    CloseEnd();
}

static void Finish(tNet_game_details* pGame) {
    Goodbye(eNet_reason_host_ended);
}

static void Leave(tNet_game_details* pGame) {
    Goodbye(eNet_reason_left);
}

static void SetAddress(tNet_game_player_info* pPlayer, void* pAddress) {
    pPlayer->pd_net_info = *(tPD_net_player_info*)pAddress;
}

static int Join(tNet_game_details* pGame, char* pPlayer_name) {
    return OpenForClient() ? 0 : -1;
}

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
        Forget();
    }
}

void NetOnline_SearchOnly(const char* pAddress) {

    NetOnline_AlsoSearch(pAddress);
    gOnly_there = pAddress[0] != '\0';
}

static void Search(int pOn) {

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
        sprintf(address, "255.255.255.255:%d", NET_DEFAULT_PORT + i);
        Udp_SendLoose(gEnd, address, NET_DEFAULT_PORT, question, sizeof(question));
        sprintf(address, "127.0.0.1:%d", NET_DEFAULT_PORT + i); // another copy at this computer; a call to all does not always come back
        Udp_SendLoose(gEnd, address, NET_DEFAULT_PORT, question, sizeof(question));
    }
    if (gAlso_search[0] != '\0') {
        Udp_SendLoose(gEnd, gAlso_search, NET_DEFAULT_PORT, question, sizeof(question));
    }
}

static void Answer(const tUdp_event* e) {
    tU8 answer[SEARCH_SIZE];
    tU8 locked = (tU8)gHas_password;
    tNet_contents contents;
    tCodec c;

    if (gCurrent_net_game == NULL || gNet_mode != eNet_mode_host || gDont_allow_joiners || e->size != SEARCH_SIZE || e->data[1] != 'q'
        || e->data[2] != (MAGIC & 255) || !Within(&gAnswers, 1.0, ANSWERS_PER_SECOND, ANSWERS_PER_SECOND)) {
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

static int Found(tNet_game_details* pGame) {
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

static tU32 GameID(tNet_game_details* pGame) {
    return (tU32)pGame->pd_net_info.addr_in.address + 1;
}

/* ---- Sending ---- */

static void SendBytes(tComputer* pTo, const void* pData, int pSize, int pGuaranteed) {
    tWaiting* w;

    if (pTo->connected && pTo->known) {
        Udp_Send(gEnd, pTo->peer, pData, pSize, pGuaranteed);
    } else if (!gHosting && pTo == &gComputers[0] && pGuaranteed && gWaiting_count < MOST_WAITING) {
        w = &gWaiting[gWaiting_count];
        w->data = malloc(pSize);
        if (w->data != NULL) {
            memcpy(w->data, pData, pSize);
            w->size = pSize;
            w->guaranteed = pGuaranteed;
            gWaiting_count++;
        }
    }
}

static int HasPlayer(int pComputer) {
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        if (NetOnline_ComputerOf(i) == pComputer) {
            return 1;
        }
    }
    return 0;
}

static void SendRouted(int pTo, int pNot_to, const void* pData, int pSize, int pGuaranteed) {
    int i;

    if (!gHosting) {
        SendBytes(&gComputers[0], pData, pSize, pGuaranteed);
    } else if (pTo == TO_ALL) {
        for (i = 1; i < NET_COMPUTERS; i++) {
            if (i != pNot_to && gComputers[i].known && HasPlayer(i)) {
                SendBytes(&gComputers[i], pData, pSize, pGuaranteed);
            }
        }
    } else if (pTo > 0 && pTo < NET_COMPUTERS && pTo != pNot_to && gComputers[pTo].known) {
        SendBytes(&gComputers[pTo], pData, pSize, pGuaranteed);
    }
}

// The contents of a message go into two packets: what has to arrive, and what the next one replaces anyway
static void SendContents(tNet_message* pMessage, int pTo, int pGuaranteed) {
    tU8 packet[UDP_MAX_PACKET];
    int guaranteed;
    int limit;
    int count;
    int before;
    int i;
    tCodec c;
    tU8 kind = ePacket_game;
    tU8 to = (tU8)pTo;
    tU32 whom = pMessage->version == NET_FOR_ALL ? 0 : (tU32)pMessage->version; // of the players at that computer
    tNet_contents* contents;

    for (guaranteed = 1; guaranteed >= 0; guaranteed--) {
        contents = &pMessage->contents;
        limit = guaranteed ? UDP_MAX_PACKET : UDP_MAX_FAST;
        count = 0;
        for (i = 0; i <= pMessage->num_contents; i++) {
            if (i < pMessage->num_contents && (pGuaranteed || Codec_NeedsGuarantee(contents->header.type)) != guaranteed) {
                contents = (tNet_contents*)((tU8*)contents + contents->header.contents_size);
                continue;
            }
            if (count > 0 && (i == pMessage->num_contents || c.at > limit - 200 || count == MOST_CONTENTS)) {
                packet[10] = (tU8)count;
                SendRouted(pTo, 0, packet, c.at, guaranteed);
                count = 0;
            }
            if (i == pMessage->num_contents) {
                break;
            }
            if (count == 0) {
                Codec_StartWriting(&c, packet, limit);
                Codec_U8(&c, &kind);
                Codec_U8(&c, &to);
                Codec_U32(&c, &pMessage->sender);
                Codec_U32(&c, &pMessage->senders_time_stamp);
                c.at = 11;
                Codec_U32(&c, &whom);
            }
            before = c.at;
            Codec_Contents(&c, contents, pMessage->num_contents == 1 && contents->header.type != NETMSGID_MECHANICS ? 0 : contents->header.contents_size);
            if (c.bad) {
                LOG_WARN2("message %d has a value that cannot be, it is not sent", contents->header.type);
                c.bad = 0;
                c.at = before;
            } else {
                count++;
            }
            contents = (tNet_contents*)((tU8*)contents + contents->header.contents_size);
        }
    }
    Udp_Flush(gEnd);
}

static void SayHello(int pPeer, int pAgain) {
    tU8 packet[64];
    tCodec c;
    tU8 kind = ePacket_hello;
    tU8 protocol = NET_PROTOCOL;
    tU32 magic = MAGIC;
    tU32 data = DataFingerprint();
    tU8 number = pAgain ? (tU8)gMe : 0;
    tU32 secret = pAgain ? gComputers[0].secret : 0;
    char version[32];

    Version(version, sizeof(version));
    Codec_StartWriting(&c, packet, sizeof(packet));
    Codec_U8(&c, &kind);
    Codec_U32(&c, &magic);
    Codec_U8(&c, &protocol); // up to here it never changes
    Codec_U32(&c, &data);
    Codec_Text(&c, version, sizeof(version));
    Codec_U8(&c, &number);
    Codec_U32(&c, &secret);
    Udp_Send(gEnd, pPeer, packet, c.at, 1);
    Udp_Flush(gEnd);
}

static int Send(tNet_game_details* pGame, tNet_message* pMessage, void* pAddress, int pGuaranteed) {
    tPD_net_player_info* to = pAddress;
    int result = 0;

    if (gEnd == NULL) {
        result = -1;
    } else if (HasPort(to)) { // the host of a game that was found
        if (gHosting || to->addr_in.address >= (tU32)gFound_count) {
            result = -1;
        } else {
            if (!gComputers[0].connected && gComputers[0].since == 0.0) {
                strcpy(gHost_address, gFound[to->addr_in.address]);
                gComputers[0].peer = Udp_Connect(gEnd, gHost_address, NET_DEFAULT_PORT);
                gComputers[0].since = Perf_NowMs();
                gReason = gComputers[0].peer < 0 ? eNet_reason_lost : eNet_reason_none;
            }
            SendContents(pMessage, 0, pGuaranteed);
        }
    } else {
        SendContents(pMessage, (int)to->addr_in.address, pGuaranteed);
    }
    Gone(pGame, pMessage);
    return result;
}

static int SendToAll(tNet_game_details* pGame, tNet_message* pMessage, int pGuaranteed) {

    if (gEnd != NULL) {
        SendContents(pMessage, TO_ALL, pGuaranteed);
    }
    Gone(pGame, pMessage);
    return 0;
}

/* ---- Receiving ---- */

// Not listened to from now on. It still hears why, and then its place is free, whatever it answers (Receive)
static void ThrowOut(tComputer* p, tNet_reason pReason) {

    if (p->out == 0.0) {
        p->out = Perf_NowMs();
        Udp_Disconnect(gEnd, p->peer, pReason);
        Udp_Flush(gEnd);
    }
}

static void Bad(tComputer* p, const char* pWhat) {

    gRefused++;
    if (gHosting && ++p->bad == MOST_BAD && LIMITS) {
        Note("computer %d sends nonsense (%s)", (int)(p - gComputers), pWhat);
        ThrowOut(p, eNet_reason_nonsense);
    }
}

static tNet_message* Arrive(const tNet_contents* pContents, tPlayer_ID pSender, tU32 pTime, tU32 pWhom) {
    tNet_message* m;

    if (gArrived_count == COUNT_OF(gArrived)) {
        return NULL;
    }
    m = NetAllocateMessage(sizeof(tNet_message));
    if (m != NULL) {
        m->sender = pSender;
        m->version = pWhom == 0 ? NET_FOR_ALL : (int)pWhom;
        m->senders_time_stamp = pTime;
        m->num_contents = 1;
        m->overall_size = sizeof(tNet_message);
        m->contents = *pContents;
        gArrived[gArrived_count++] = m;
    }
    return m;
}

// One message can speak for all players at a computer
static int PlaysAt(tPlayer_ID pWho, int pComputer) {
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gNet_players[i].ID == pWho) {
            return NetOnline_ComputerOf(i) == pComputer;
        }
    }
    return 0;
}

static void ReadGame(int pComputer, const tUdp_event* e) {
    static tNet_contents contents[MOST_CONTENTS];
    tComputer* from = &gComputers[pComputer];
    tNet_game_player_info* player;
    tU32 whom;
    tU8 kind, to, count;
    tU32 sender, time;
    tPlayer_ID who;
    tUdp_stats stats;
    tCodec c;
    int groups = 0;
    int i;

    Codec_StartReading(&c, e->data, e->size);
    Codec_U8(&c, &kind);
    Codec_U8(&c, &to);
    Codec_U32(&c, &sender);
    Codec_U32(&c, &time);
    Codec_U8(&c, &count);
    Codec_U32(&c, &whom);
    if (c.bad || count == 0 || count > MOST_CONTENTS) {
        Bad(from, "beginning");
        return;
    }
    for (i = 0; i < count && !c.bad; i++) {
        Codec_Contents(&c, &contents[i], 0);
    }
    if (!Codec_Done(&c)) {
        Bad(from, "contents");
        return;
    }
    if (gHosting) {
        player = NetPlayerFromID(sender);
        if (player != NULL && (HasPort(&player->pd_net_info) || player->pd_net_info.addr_in.address != (tU32)pComputer)) {
            gRefused++;
            return;
        }
        for (i = 0; i < count; i++) {
            if (!Codec_ClientMaySay(&contents[i], &who) || (who != 0 && who != sender && !PlaysAt(who, pComputer)) || (player == NULL && contents[i].header.type >= NETMSGID_LEAVE)) {
                // Somebody who was just taken out of the game may still be talking. Nobody is sent away for this, it does no harm
                if (player != NULL) {
                    gRefused++;
                    if (!(gRefused_types & (1ull << contents[i].header.type))) {
                        gRefused_types |= 1ull << contents[i].header.type;
                        LOG_WARN3("a message of type %d from computer %d was not allowed", contents[i].header.type, pComputer);
                    }
                }
                return;
            }
            if (contents[i].header.type == NETMSGID_CHAT && !Chat_HostPassesOn(who)) {
                return;
            }
            if ((contents[i].header.type == NETMSGID_HEADUP || contents[i].header.type == NETMSGID_WEATHER) && !Within(&from->headups, 1.0, HEADUPS_PER_SECOND, HEADUPS_AT_ONCE)) {
                return;
            }
            if (contents[i].header.type == NETMSGID_JOIN && (HasPlayer(pComputer) || (contents[i].data.join.group_index == 0 && groups++ > 0))) {
                return; // all of a computer come at once; one computer must not take all places
            }
        }
        if (to != 0) {
            if (player != NULL) {
                SendRouted(to, pComputer, e->data, e->size, e->guaranteed);
            }
            if (to != TO_ALL) {
                return;
            }
        }
    }
    Udp_Stats(gEnd, from->peer, &stats);
    for (i = 0; i < count; i++) {
        if (contents[i].header.type == NETMSGID_SCORES || contents[i].header.type == NETMSGID_TIMESYNC) {
            if (!e->guaranteed && (tS32)(time - from->newest) < 0) {
                continue; // overtaken by a newer one
            }
            if (contents[i].header.type == NETMSGID_TIMESYNC) {
                Arrive(&contents[i], sender, time + stats.ping / 2, whom); // the clock over there has gone on since
                continue;
            }
        }
        Arrive(&contents[i], sender, time, whom);
    }
    if (!e->guaranteed && (tS32)(time - from->newest) > 0) {
        from->newest = time;
    }
}

static void Refuse(tComputer* p, tNet_reason pReason) {
    tU8 packet[64];
    tCodec c;
    tU8 kind = ePacket_refuse;
    tU8 reason = (tU8)pReason;
    char version[32];

    Version(version, sizeof(version));
    Codec_StartWriting(&c, packet, sizeof(packet));
    Codec_U8(&c, &kind);
    Codec_U8(&c, &reason);
    Codec_Text(&c, version, sizeof(version));
    Udp_Send(gEnd, p->peer, packet, c.at, 1);
    ThrowOut(p, pReason);
}

static void AddressOnly(int pPeer, char* pText) {
    char* colon;

    Udp_Address(gEnd, pPeer, pText);
    colon = strrchr(pText, ':');
    if (colon != NULL) {
        *colon = '\0';
    }
}

static int IsKicked(int pPeer) {
    char address[UDP_ADDRESS_TEXT];
    int i;

    AddressOnly(pPeer, address);
    for (i = 0; i < gKicked_count; i++) {
        if (strcmp(gKicked[i], address) == 0) {
            return 1;
        }
    }
    for (i = 0; i < COUNT_OF(gWrong); i++) {
        if (gWrong[i].count >= MOST_WRONG && strcmp(gWrong[i].address, address) == 0) {
            return 1;
        }
    }
    return 0;
}

// What was said to this computer in the meantime is lost, also what was guaranteed
static void BringUpToDate(int pComputer) {
    tNet_message question;
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        if (NetOnline_ComputerOf(i) == pComputer) {
            memset(&question, 0, sizeof(question));
            question.sender = gNet_players[i].ID;
            SendOutPlayerList();
            ReceivedHostQuery(&question.contents, &question); // like somebody who has finished loading and asks what is going on
            return;
        }
    }
}

static void Bytes(tCodec* c, tU8* p, int pSize) {
    int i;

    for (i = 0; i < pSize; i++) {
        Codec_U8(c, &p[i]);
    }
}

static void LetIn(int pComputer, int pAgain) {
    tComputer* p = &gComputers[pComputer];
    tU8 kind, number;
    tU8 packet[64];
    char version[32];
    tCodec c;

    p->known = 1;
    // Only to tell computers apart that come back, not a protection against somebody who reads the packets
    if (!pAgain && !Secret_Random(&p->secret, sizeof(p->secret))) {
        p->secret = (tU32)(Perf_NowMs() * 1000.0) * 2654435761u ^ Session_IDOfSeat(0);
    }
    number = (tU8)pComputer;
    kind = ePacket_welcome;
    Version(version, sizeof(version));
    Codec_StartWriting(&c, packet, sizeof(packet));
    Codec_U8(&c, &kind);
    Codec_U8(&c, &number);
    Codec_U32(&c, &p->secret);
    Codec_Text(&c, version, sizeof(version));
    Udp_Send(gEnd, p->peer, packet, c.at, 1);
    Udp_Flush(gEnd);
    Note("computer %d is connected", pComputer);
    if (pAgain) {
        BringUpToDate(pComputer);
    }
}

static void ReadHello(int pComputer, const tUdp_event* e) {
    tComputer* p = &gComputers[pComputer];
    tU8 kind, protocol, number;
    tU32 magic, data, secret;
    char version[32];
    tU8 packet[64];
    int again = 0;
    tCodec c;

    Codec_StartReading(&c, e->data, e->size);
    Codec_U8(&c, &kind);
    Codec_U32(&c, &magic);
    Codec_U8(&c, &protocol);
    if (c.bad || magic != MAGIC || p->known) {
        ThrowOut(p, eNet_reason_nonsense);
        return;
    }
    if (protocol != NET_PROTOCOL) {
        Refuse(p, eNet_reason_version);
        return;
    }
    Codec_U32(&c, &data);
    Codec_Text(&c, version, sizeof(version));
    Codec_U8(&c, &number);
    Codec_U32(&c, &secret);
    if (!Codec_Done(&c)) {
        ThrowOut(p, eNet_reason_nonsense);
        return;
    }
    if (data != DataFingerprint()) {
        Refuse(p, eNet_reason_data);
        return;
    }
    if (IsKicked(p->peer)) {
        Refuse(p, eNet_reason_kicked);
        return;
    }
    if (number != 0) {
        // Somebody whose connection broke, or who has another address now
        if (number >= NET_COMPUTERS || !gComputers[number].known || gComputers[number].secret != secret) {
            Refuse(p, eNet_reason_lost);
            return;
        }
        Udp_Drop(gEnd, gComputers[number].peer);
        gComputers[number].peer = p->peer;
        gComputers[number].newest = 0;
        memset(p, 0, sizeof(*p));
        pComputer = number;
        p = &gComputers[number];
        again = 1;
        Note("computer %d is back with another connection", pComputer);
    }
    if (gHas_password && !again) {
        kind = ePacket_question;
        if (p->asked || !Secret_Random(p->question, sizeof(p->question))) {
            ThrowOut(p, eNet_reason_nonsense);
            return;
        }
        p->asked = 1;
        Codec_StartWriting(&c, packet, sizeof(packet));
        Codec_U8(&c, &kind);
        Bytes(&c, gSalt, sizeof(gSalt));
        Bytes(&c, p->question, sizeof(p->question));
        Udp_Send(gEnd, p->peer, packet, c.at, 1);
        Udp_Flush(gEnd);
        return;
    }
    LetIn(pComputer, again);
}

// The answer to the question for the password
static void ReadProof(int pComputer, const tUdp_event* e) {
    tComputer* p = &gComputers[pComputer];
    tU8 proof[SECRET_SIZE];
    char address[UDP_ADDRESS_TEXT];
    int fewest = 0;
    int i;

    if (!p->asked || p->known || e->size != 1 + SECRET_SIZE) {
        ThrowOut(p, eNet_reason_nonsense);
        return;
    }
    Secret_Proof(gKey, p->question, proof);
    p->asked = 0; // one try for each question
    if (Secret_Same(proof, e->data + 1)) {
        LetIn(pComputer, 0);
        return;
    }
    Note("computer %d has another password", pComputer);
    AddressOnly(p->peer, address);
    for (i = 0; i < COUNT_OF(gWrong) && strcmp(gWrong[i].address, address) != 0; i++) {
        if (gWrong[i].count < gWrong[fewest].count) {
            fewest = i;
        }
    }
    if (i == COUNT_OF(gWrong)) { // a new one, in a free place or instead of the one that was wrong the fewest times
        i = fewest;
        gWrong[i].count = 0;
        strcpy(gWrong[i].address, address);
    }
    gWrong[i].count++;
    Refuse(p, eNet_reason_password);
}

// Client: the host has a password
static void ReadQuestion(const tUdp_event* e) {
    tU8 packet[1 + SECRET_SIZE];
    tU8 key[SECRET_SIZE];

    if (e->size != 1 + 2 * SECRET_SALT || gComputers[0].known || gAgain >= 0) {
        return;
    }
    if (harness_game_config.net_password[0] == '\0') {
        gReason = eNet_reason_password;
        Udp_Disconnect(gEnd, e->peer, eNet_reason_left);
        return;
    }
    Secret_Key(harness_game_config.net_password, e->data + 1, key);
    packet[0] = ePacket_proof;
    Secret_Proof(key, e->data + 1 + SECRET_SALT, packet + 1);
    Udp_Send(gEnd, e->peer, packet, sizeof(packet), 1);
    Udp_Flush(gEnd);
}

static void ReadWelcome(const tUdp_event* e) {
    tU8 kind, number;
    tCodec c;
    int i;

    Codec_StartReading(&c, e->data, e->size);
    Codec_U8(&c, &kind);
    Codec_U8(&c, &number);
    Codec_U32(&c, &gComputers[0].secret);
    Codec_Text(&c, gOther_version, sizeof(gOther_version));
    if (!Codec_Done(&c) || number == 0 || number >= NET_COMPUTERS) {
        return;
    }
    if (gAgain >= 0 && e->peer == gAgain) {
        Udp_Drop(gEnd, gComputers[0].peer);
        gComputers[0].peer = gAgain;
        gComputers[0].connected = 1;
        gAgain = -1;
        Note("connected again");
    }
    gMe = number;
    Note("in the game as computer %d", gMe);
    gComputers[0].known = 1;
    for (i = 0; i < gWaiting_count; i++) {
        Udp_Send(gEnd, gComputers[0].peer, gWaiting[i].data, gWaiting[i].size, gWaiting[i].guaranteed);
        free(gWaiting[i].data);
    }
    gWaiting_count = 0;
    Udp_Flush(gEnd);
}

static void ReadRefusal(const tUdp_event* e) {
    tU8 kind, reason;
    tCodec c;

    Codec_StartReading(&c, e->data, e->size);
    Codec_U8(&c, &kind);
    Codec_U8(&c, &reason);
    Codec_Text(&c, gOther_version, sizeof(gOther_version));
    gReason = !c.bad && reason < eNet_reason_none ? reason : eNet_reason_nonsense;
}

// Everybody at that computer has left the game
static void ComputerGone(int pComputer, tNet_reason pReason) {
    tNet_contents contents;
    char s[256];
    int i;

    memset(&contents, 0, sizeof(contents));
    contents.header.type = NETMSGID_LEAVE;
    for (i = 0; i < gNumber_of_net_players; i++) {
        if (NetOnline_ComputerOf(i) == pComputer && Arrive(&contents, gNet_players[i].ID, PDGetTotalTime(), 0) != NULL) {
            if (Net_IsGone(i)) {
                continue; // everybody knows
            }
            sprintf(s, "%s %s", gNet_players[i].player_name, GetMiscString(pReason == eNet_reason_lost ? kMiscString_IS_NO_LONGER_RESPONDING : kMiscString_HasLeftTheGame));
            NetSendHeadupToEverybody(s);
        }
    }
}

static void HostGone(tNet_reason pReason) {

    if (gReason == eNet_reason_none) {
        gReason = pReason >= eNet_reason_none ? eNet_reason_nonsense : pReason;
    }
    Note("the host is gone (reason %d)", (int)gReason);
    memset(&gComputers[0], 0, sizeof(gComputers[0]));
    gComputers[0].since = -1.0; // not again by itself
    if (gNet_mode == eNet_mode_client && gNumber_of_net_players != 0 && !gHost_died) {
        gHost_gone_text = gReason == eNet_reason_kicked ? "YOU WERE THROWN OUT OF THE GAME" : NULL;
        HostHasBittenTheDust(gReason == eNet_reason_host_ended ? kMiscString_GAME_TERMINATED_BY_HOST : kMiscString_PANIC_HOST_HAS_DISAPPEARED);
    }
}

static int ComputerOfPeer(int pPeer) {
    int i;

    for (i = 0; i < NET_COMPUTERS; i++) {
        if (gComputers[i].connected && gComputers[i].peer == pPeer) {
            return i;
        }
    }
    return -1;
}

static void Connected(int pPeer) {
    tComputer* p;
    int i;

    if (!gHosting) {
        if (pPeer == gAgain) {
            gAgain_ready = 1;
            SayHello(pPeer, 1);
        } else if (pPeer == gComputers[0].peer) {
            gComputers[0].connected = 1;
            SayHello(pPeer, 0);
        }
        return;
    }
    for (i = 1; i < NET_COMPUTERS; i++) {
        p = &gComputers[i];
        // The number of somebody whose players are still in the list is not free
        if (!p->connected && !HasPlayer(i)) {
            memset(p, 0, sizeof(*p));
            p->connected = 1;
            p->peer = pPeer;
            p->since = Perf_NowMs();
            p->address.addr_in.address = i;
            return;
        }
    }
    Udp_Disconnect(gEnd, pPeer, eNet_reason_left);
}

static void Handle(const tUdp_event* e) {
    int computer = e->peer >= 0 ? ComputerOfPeer(e->peer) : -1;
    int i;

    if (!gHosting && gAgain >= 0 && e->peer == gAgain) {
        computer = 0;
    }
    switch (e->type) {
    case eUdp_connected:
        Connected(e->peer);
        break;
    case eUdp_disconnected:
        if (!gHosting && e->peer == gAgain) {
            gAgain = -1; // this attempt failed, or the host does not want us back
            if (!gComputers[0].connected || gReason != eNet_reason_none) {
                HostGone(e->reason);
            }
        } else if (!gHosting && gAgain >= 0 && gAgain_ready) {
            gComputers[0].connected = 0; // the new one is about to take over
        } else if (!gHosting) {
            if (gAgain >= 0) {
                Udp_Drop(gEnd, gAgain);
                gAgain = -1;
            }
            HostGone(e->reason);
        } else if (computer > 0 && gComputers[computer].connected) {
            Note("computer %d is gone (reason %d)", computer, (int)e->reason);
            gComputers[computer].connected = 0;
            gComputers[computer].known = 0;
            ComputerGone(computer, e->reason);
        }
        break;
    case eUdp_loose:
        if (gHosting) {
            Answer(e);
        }
        break;
    case eUdp_packet:
        if (computer < 0 || (gHosting && gComputers[computer].out != 0.0)) {
            break;
        }
        if (gHosting && LIMITS
            && (!Within(&gComputers[computer].packets, 1.0, PACKETS_PER_SECOND, PACKETS_AT_ONCE)
                || !Within(&gComputers[computer].bytes, e->size, PACKETS_PER_SECOND * BYTES_PER_PACKET, PACKETS_AT_ONCE * BYTES_PER_PACKET))) {
            Note("computer %d sends too much", computer);
            ThrowOut(&gComputers[computer], eNet_reason_nonsense);
            break;
        }
        if (gHosting && e->data[0] == ePacket_hello) {
            ReadHello(computer, e);
        } else if (gHosting && e->data[0] == ePacket_proof) {
            ReadProof(computer, e);
        } else if (!gHosting && e->data[0] == ePacket_question) {
            ReadQuestion(e);
        } else if (!gHosting && e->data[0] == ePacket_welcome) {
            ReadWelcome(e);
        } else if (!gHosting && e->data[0] == ePacket_refuse) {
            ReadRefusal(e);
        } else if (e->data[0] == ePacket_game && gComputers[computer].known) {
            // Whoever is heard of is there: all players of that computer, and at a client everybody, as it hears the others through the host
            for (i = 0; i < gNumber_of_net_players; i++) {
                if (!gHosting || NetOnline_ComputerOf(i) == computer) {
                    gNet_players[i].last_heard_from_him = PDGetTotalTime();
                }
            }
            gArrived_from = &gComputers[computer];
            ReadGame(computer, e);
        } else {
            Bad(&gComputers[computer], "kind");
        }
        break;
    default:
        break;
    }
}

static tNet_message* Receive(tNet_game_details* pGame, void** pSender_address) {
    tUdp_event e;
    int packets;
    int i;

    if (gSearching && !gHosting) {
        *pSender_address = NULL;
        return NULL; // Found reads what comes
    }
    for (packets = 0; gEnd != NULL && packets < 1000; packets++) {
        if (gArrived_at < gArrived_count) {
            *pSender_address = gArrived_from != NULL ? &gArrived_from->address : &gComputers[0].address;
            return gArrived[gArrived_at++];
        }
        gArrived_at = 0;
        gArrived_count = 0;
        if (!Udp_Next(gEnd, &e)) {
            break;
        }
        Handle(&e);
    }
    for (i = 1; gHosting && gEnd != NULL && i < NET_COMPUTERS; i++) {
        if (gComputers[i].connected && !gComputers[i].known && Perf_NowMs() - gComputers[i].since > HELLO_TIME) {
            ThrowOut(&gComputers[i], eNet_reason_nonsense);
        }
        if (HasPlayer(i)) {
            gComputers[i].since = Perf_NowMs();
        } else if (gComputers[i].connected && gComputers[i].known && gComputers[i].out == 0.0 && Perf_NowMs() - gComputers[i].since > JOIN_TIME) {
            Note("computer %d is connected but does not play", i);
            ThrowOut(&gComputers[i], eNet_reason_lost); // its place is for others
        }
        if (gComputers[i].connected && gComputers[i].out != 0.0 && Perf_NowMs() - gComputers[i].out > OUT_TIME) {
            Udp_Drop(gEnd, gComputers[i].peer); // it need not agree
            gComputers[i].connected = 0;
            gComputers[i].known = 0;
            ComputerGone(i, eNet_reason_nonsense);
        }
    }
    *pSender_address = NULL;
    return NULL;
}

// Everybody but that computer: it would read it when it is back
static void SayAbout(int pComputer, const char* pBefore, const char* pAfter) {
    tNet_message* message;
    char s[64];
    int told[NET_COMPUTERS];
    int computer;
    int i, j;

    for (i = 0; i < gNumber_of_net_players; i++) {
        if (NetOnline_ComputerOf(i) != pComputer) {
            continue;
        }
        snprintf(s, sizeof(s), "%s%.20s%s", pBefore, gNet_players[i].player_name, pAfter);
        if (gProgram_state.racing) {
            NewTextHeadupSlot(eHeadupSlot_misc, 0, 1500, -kFont_MEDIUMHD, s);
            Session_ShowToOthers(s);
        }
        memset(told, 0, sizeof(told));
        for (j = 0; gHosting && j < gNumber_of_net_players; j++) {
            computer = NetOnline_ComputerOf(j);
            if (computer > 0 && computer < NET_COMPUTERS && computer != pComputer && !told[computer]) {
                told[computer] = 1;
                message = NetBuildMessage(NETMSGID_HEADUP, 0);
                strcpy(message->contents.data.headup.text, s);
                NetGuaranteedSendMessageToPlayer(gCurrent_net_game, message, gNet_players[j].ID, NULL);
            }
        }
    }
}

#ifdef DETHRACE_PLATFORM_LAB
// LAB_NET_NONSENSE=<count>: with every call so many messages that are well formed, but make no sense: whatever a changed program could say
static void Attack(int pCount) {
    static tPlayer_ID ids[] = { 0, 1, (tPlayer_ID)-1, (tPlayer_ID)-2 };
    tNet_message* m;
    tNet_contents contents;
    tNet_contents* o = &contents;
    tPlayer_ID mine = gNet_players[gThis_net_player_index].ID;
    tU8 junk[300];
    int i, k;

    for (i = 0; i < pCount && gEnd != NULL; i++) {
        tU32 r = NetCodec_RandomContents(&contents);
        int type = contents.header.type;
        tPlayer_ID who = r % 8 == 0 ? ids[r >> 8 & 3] : r % 8 < 5 ? mine : gNet_players[(r >> 8) % gNumber_of_net_players].ID;

        if (type == NETMSGID_HOSTICIDE || type == NETMSGID_LEAVE || (type == NETMSGID_GAMEPLAY && contents.data.gameplay.mess == eNet_gameplay_host_paused)
            || (getenv("LAB_NET_WORST") == NULL
                && (type == NETMSGID_NEWPLAYERLIST || type == NETMSGID_STARTRACE || type == NETMSGID_RACEOVER || type == NETMSGID_DISABLECAR))) {
            continue; // the game would be over
        }
        switch (type) {
        case NETMSGID_CRUSHPOINT: o->data.crush.id = who; break;
        case NETMSGID_CHAT: o->data.chat.player = who; break;
        case NETMSGID_MECHANICS: o->data.mech.ID = who; o->data.mech.time = PDGetTotalTime() + r % 400 - 200; break;
        case NETMSGID_RECOVER: o->data.recover.ID = who; break;
        case NETMSGID_POWERUP: o->data.powerup.player = who; o->data.powerup.powerup_index = r >> 12 & 63; break;
        case NETMSGID_OILSPILL: o->data.oil_spill.player = who; break;
        case NETMSGID_CONFIRM: o->data.confirm.player = who; break;
        case NETMSGID_WASTED: o->data.wasted.victim = who; o->data.wasted.culprit = gNet_players[(r >> 16) % gNumber_of_net_players].ID; break;
        case NETMSGID_PEDESTRIAN: o->data.pedestrian.index = r >> 12 & 255; o->data.pedestrian.murderer = who; break;
        case NETMSGID_NONCAR_INFO: o->data.non_car.ID = r >> 12 & 127; break;
        case NETMSGID_NONCARPOSITION: o->data.non_car_position.ID = r >> 12 & 127; break;
        default: break;
        }
        m = NetAllocateMessage(sizeof(tNet_message));
        m->contents = contents;
        m->sender = r % 32 == 1 ? who : mine;
        m->version = r % 16 == 2 ? (int)r : NET_FOR_ALL;
        m->senders_time_stamp = PDGetTotalTime();
        m->num_contents = 1;
        SendContents(m, r >> 20 & 1 ? TO_ALL : r >> 20 & 2 ? 0 : (int)(r >> 24), r >> 4 & 1);
        m->guarantee_number = 0;
        NetDisposeMessage(gCurrent_net_game, m);
        if (r % 500 == 0) { // no message at all
            for (k = 0; k < COUNT_OF(junk); k++) {
                junk[k] = (tU8)(k < 1 ? (gHosting || !LIMITS ? ePacket_game : 1 + r / 500 % 6) : r * (k + 7) >> (k & 15));
            }
            SendRouted(gHosting ? TO_ALL : 0, 0, junk, 1 + r % 299, r >> 5 & 1);
        }
    }
}
#endif

void NetOnline_Service(void) {
    static double last;
    static int said;
    double now = Perf_NowMs();
    tUdp_stats stats;
    int i;

    {
        static const char* const words[] = { "off", "asking", "open", "open, but behind another router", "no answer", "refused", "the port is taken" };
        static tRouter_state before;

        Router_Service();
        if (Router_State() != before) {
            before = Router_State();
            Note("router: %s", words[before]); // no address: this goes into crash reports
        }
    }
#ifdef DETHRACE_PLATFORM_LAB
    if (getenv("LAB_NET_NONSENSE") != NULL && gEnd != NULL && gNumber_of_net_players > 1 && gThis_net_player_index >= 0
        && ((gProgram_state.racing && !gWait_for_it) || getenv("LAB_NET_WORST") != NULL)) {
        Attack(atoi(getenv("LAB_NET_NONSENSE")));
    }
#endif
    if (gEnd == NULL || now - last < 250.0) {
        return;
    }
    last = now;
    if (!gProgram_state.racing) {
        said = 0;
    } else if (harness_game_config.developer && !said && !gWait_for_it && gThis_net_player_index >= 0 && gThis_net_player_index < gNumber_of_net_players) {
        char s[64];

        said = 1; // the others shall know: it shows more than the picture does, and its clock stands still
        snprintf(s, sizeof(s), "%.20s USES DEVELOPER MODE", gNet_players[gThis_net_player_index].player_name);
        NetSendHeadupToEverybody(s);
    }
    if (!gHosting && gComputers[0].known && gNet_mode == eNet_mode_client) {
        Udp_Stats(gEnd, gComputers[0].peer, &stats);
        if (gComputers[0].connected && stats.silence > TRY_AGAIN && gAgain < 0) {
            gAgain = Udp_Connect(gEnd, gHost_address, NET_DEFAULT_PORT);
            gAgain_ready = 0;
            gAgain_since = now;
        } else if (gAgain >= 0 && !gAgain_ready && now - gAgain_since > TRY_AGAIN) {
            Udp_Drop(gEnd, gAgain); // a request that started in the middle of a gap: a new one gets through sooner
            gAgain = -1;
        }
    }
    for (i = 0; i < NET_COMPUTERS; i++) {
        if (!gComputers[i].connected || !gComputers[i].known || !HasPlayer(i)) {
            gWaited_for[i] = 0;
            continue;
        }
        Udp_Stats(gEnd, gComputers[i].peer, &stats);
        if (stats.silence > SILENT && gProgram_state.racing) {
            if (gWaited_for[i] == 0.0) {
                Note("computer %d is silent", i);
            }
            if (now - gWaited_for[i] > 1200.0 || gWaited_for[i] == 0.0) {
                gWaited_for[i] = now;
                SayAbout(i, "WAITING FOR ", "");
            }
        } else if (stats.silence < 1000 && gWaited_for[i] != 0) {
            gWaited_for[i] = 0;
            Note("computer %d is heard again", i);
            SayAbout(i, "", " IS BACK");
        }
    }
}

const tNet_link gLink_network = {
    1,
    1,
    Zero,
    Open,
    Close,
    Host,
    Finish,
    Leave,
    SetAddress,
    Join,
    Search,
    Found,
    GameID,
    Send,
    SendToAll,
    Receive,
};

/* ---- For the rest of the game ---- */

int NetOnline_ComputerOf(int pPlayer_index) {
    int computer;

    if (pPlayer_index < 0 || pPlayer_index >= gNumber_of_net_players || Session_SeatOfPlayer(pPlayer_index) >= 0) {
        return -1;
    }
    computer = (int)gNet_players[pPlayer_index].pd_net_info.addr_in.address;
    return computer >= 0 && computer < NET_COMPUTERS ? computer : -1;
}

const char* NetOnline_Note(int pIndex, int* pSeconds_ago) {
    unsigned first = gNote_count > NOTES ? gNote_count - NOTES : 0;

    if (first + pIndex >= gNote_count) {
        return NULL;
    }
    *pSeconds_ago = (int)(((unsigned)Perf_NowMs() - gNotes[(first + pIndex) % NOTES].at) / 1000);
    return gNotes[(first + pIndex) % NOTES].text;
}

void NetOnline_CrashContext(void (*print)(const char* fmt, ...)) {
    tUdp_stats stats;
    const char* note;
    int ago;
    int i;

    print("Network: mode %d, players %d (%d here), computer %d, open %d, messages refused %d, reason %d\n", (int)gNet_mode, gNumber_of_net_players, gSeat_count, gMe, gEnd != NULL, gRefused, (int)gReason);
    for (i = 0; gEnd != NULL && i < NET_COMPUTERS; i++) {
        if (gComputers[i].connected) {
            Udp_Stats(gEnd, gComputers[i].peer, &stats);
            print("Network computer %d: ping %d ms, jitter %d ms, loss %d%%, silent for %d ms\n", i, stats.ping, stats.jitter, stats.loss, stats.silence);
        }
    }
    for (i = 0; (note = NetOnline_Note(i, &ago)) != NULL; i++) {
        print("Network, %d s ago: %s\n", ago, note);
    }
}

int NetOnline_IsConnected(int pComputer) {
    return pComputer >= 0 && pComputer < NET_COMPUTERS && gComputers[pComputer].connected;
}

int NetOnline_NeedsPassword(const tNet_game_details* pGame) {

    return HasPort(&pGame->pd_net_info) && pGame->pd_net_info.addr_in.address < (tU32)gFound_count && gFound_locked[pGame->pd_net_info.addr_in.address];
}

int NetOnline_Failed(void) {
    return gEnd == NULL || gReason != eNet_reason_none;
}

int NetOnline_StatsOf(int pComputer, tUdp_stats* pStats) {

    if (!gHosting) {
        pComputer = 0; // whatever comes from another computer comes through the host
    }
    if (gEnd == NULL || pComputer < 0 || pComputer >= NET_COMPUTERS || !gComputers[pComputer].connected) {
        memset(pStats, 0, sizeof(*pStats));
        return 0;
    }
    Udp_Stats(gEnd, gComputers[pComputer].peer, pStats);
    return 1;
}

void NetOnline_Kick(int pComputer) {

    if (gHosting && pComputer > 0 && pComputer < NET_COMPUTERS && gComputers[pComputer].connected) {
        if (gKicked_count < COUNT_OF(gKicked)) {
            AddressOnly(gComputers[pComputer].peer, gKicked[gKicked_count++]);
        }
        Note("computer %d is thrown out", pComputer);
        Udp_Disconnect(gEnd, gComputers[pComputer].peer, eNet_reason_kicked);
        gComputers[pComputer].connected = 0; // for the others at once, not when that computer has confirmed it
        gComputers[pComputer].known = 0;
        ComputerGone(pComputer, eNet_reason_kicked);
    }
}

const char* NetOnline_WhyNot(void) {
    static char text[96];

    if (gNo_port) {
        gNo_port = 0;
        if (harness_game_config.net_port != 0) {
            snprintf(text, sizeof(text), "PORT %d IS USED BY ANOTHER PROGRAM", harness_game_config.net_port);
            return text;
        }
        return "NO FREE PORT FOR THE GAME";
    }
    switch (gReason) {
    case eNet_reason_version:
        snprintf(text, sizeof(text), "THE HOST HAS ANOTHER VERSION%s%s", gOther_version[0] != '\0' ? ": " : "", gOther_version);
        return text;
    case eNet_reason_data:
        return "THE HOST HAS OTHER CARS";
    case eNet_reason_kicked:
        return "THE HOST DOES NOT LET YOU IN AGAIN";
    case eNet_reason_password:
        return harness_game_config.net_password[0] != '\0' ? "THE PASSWORD IS NOT RIGHT" : "THIS GAME NEEDS A PASSWORD";
    case eNet_reason_host_ended:
        return "THE HOST HAS ENDED THE GAME";
    case eNet_reason_nonsense:
        return "THE HOST DID NOT UNDERSTAND THIS COMPUTER";
    default:
        return "NO ANSWER FROM THE HOST";
    }
}

const char* NetOnline_HostGoneText(void) {
    return gHost_gone_text;
}

void NetOnline_ChangeAddress(void) {

    if (gEnd != NULL) {
        Udp_Rebind(gEnd);
    }
}

void NetOnline_State(tNet_online_state* pState) {
    int i;

    memset(pState, 0, sizeof(*pState));
    pState->open = gEnd != NULL;
    pState->hosting = gHosting;
    pState->port = gEnd != NULL ? Udp_Port(gEnd) : 0;
    pState->me = gMe;
    pState->refused = gRefused;
    pState->reason = gReason;
    strcpy(pState->other_version, gOther_version);
    for (i = 0; i < NET_COMPUTERS; i++) {
        pState->computers += gComputers[i].known;
    }
}

#else

int NetOnline_GameAt(const char* pAddress, tNet_game_details* pGame) {
    return 0;
}

void NetOnline_AlsoSearch(const char* pAddress) {
}

int NetOnline_SearchAt(const char* pAddress) {
    return 0;
}

tNet_search NetOnline_SearchState(void) {
    return eNet_search_none;
}

void NetOnline_TryAgain(void) {
}

void NetOnline_SearchOnly(const char* pAddress) {
}

void NetOnline_State(tNet_online_state* pState) {

    memset(pState, 0, sizeof(*pState));
    pState->me = -1;
    pState->reason = eNet_reason_none;
}

const char* NetOnline_Note(int pIndex, int* pSeconds_ago) {
    return NULL;
}

void NetOnline_CrashContext(void (*print)(const char* fmt, ...)) {
}

int NetOnline_IsConnected(int pComputer) {
    return 0;
}

int NetOnline_NeedsPassword(const tNet_game_details* pGame) {
    return 0;
}

int NetOnline_Failed(void) {
    return 0;
}

int NetOnline_StatsOf(int pComputer, tUdp_stats* pStats) {

    memset(pStats, 0, sizeof(*pStats));
    return 0;
}

int NetOnline_ComputerOf(int pPlayer_index) {
    return -1;
}

void NetOnline_Kick(int pComputer) {
}

void NetOnline_Service(void) {
}

const char* NetOnline_WhyNot(void) {
    return "NO NETWORK IN THIS VERSION";
}

const char* NetOnline_HostGoneText(void) {
    return NULL;
}

void NetOnline_ChangeAddress(void) {
}

#endif
