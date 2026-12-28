// dethrace-wide: playing with other computers (netonline.h): the connection itself, from opening to closing, and how much each computer may send.
// Its parts: netsearch.c finds games, netjoin.c lets computers in, netmessages.c passes the messages on; netparts.h is what they share

#include "netonline.h"
#include "displays.h"
#include "globvars.h"
#include "globvrpb.h"
#include "harness/config.h"
#include "harness/features.h"
#include "harness/os.h"
#include "harness/perf.h"
#include "harness/router.h"
#include "harness/text.h"
#include "harness/trace.h"
#include "netcodec.h"
#include "netgame.h"
#include "netlink.h"
#include "netparts.h"
#include "network.h"
#include "pd/sys.h"
#include "session.h"
#include "utility.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef DETHRACE_NET

int NetOn_Within(tLimit* p, double pCount, double pPer_second, double pMost) {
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

tUdp* gEnd;
int gHosting;
int gMe = -1;
tComputer gComputers[NET_COMPUTERS]; // [0] is the host
int gAgain = -1;                     // client: a second connection to the host, because the first one has gone silent
static const char* gHost_gone_text;
static int gNo_port;     // the wanted one is used by another program
static int gAgain_ready; // and it stands
static double gAgain_since;
char gHost_address[UDP_ADDRESS_TEXT];
tLimit gAnswers;
static double gWaited_for[NET_COMPUTERS]; // everybody was told that this one is silent

// What happened, for the crash report and network_info: only numbers of computers, never an address or a name
#define NOTES 32
static struct {
    unsigned at; // ms
    char text[56];
} gNotes[NOTES];
static unsigned gNote_count;

void NetOn_Note(const char* pFormat, ...) {
    va_list args;

    gNotes[gNote_count % NOTES].at = (unsigned)Perf_NowMs();
    va_start(args, pFormat);
    vsnprintf(gNotes[gNote_count % NOTES].text, sizeof(gNotes[0].text), pFormat, args);
    va_end(args);
    LOG_INFO2("%s", gNotes[gNote_count % NOTES].text);
    gNote_count++;
}
tNet_reason gReason = eNet_reason_none;
char gOther_version[32];
int gRefused;
unsigned long long gRefused_types;

int NetOn_HasPort(const tPD_net_player_info* p) {
    return p->addr_in.port != 0;
}

// Cars have to be the same: their number is what the messages contain
tU32 NetOn_DataFingerprint(void) {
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

void NetOn_Version(char* pText, int pSize) {
    snprintf(pText, pSize, "%s", Harness_CrashVersion());
}

void NetOn_Gone(tNet_game_details* pGame, tNet_message* pMessage) {

    pMessage->guarantee_number = 0;
    NetDisposeMessage(pGame, pMessage);
}

void NetOn_Forget(void) {

    memset(gComputers, 0, sizeof(gComputers));
    memset(gWaited_for, 0, sizeof(gWaited_for));
    gAgain = -1;
    NetOn_ForgetGuests();
    gHosting = 0;
    gMe = -1;
    gReason = eNet_reason_none;
    gOther_version[0] = '\0';
    NetOn_ForgetMessages();
}

static void CloseEnd(void) {

    Router_Close();
    Udp_Close(gEnd);
    gEnd = NULL;
    NetOn_Forget();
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
    if (harness_game_config.net_password[0] != '\0' && !NetOn_SetPassword(harness_game_config.net_password)) {
        CloseEnd();
        return 0; // open to all is not what was asked for
    }
    if (harness_game_config.net_open_router) {
        Router_Open(Udp_Port(gEnd));
    }
    NetOn_Note(gHas_password ? "game with a password opened" : "game opened");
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

static tU32 GameID(tNet_game_details* pGame) {
    return (tU32)pGame->pd_net_info.addr_in.address + 1;
}

// Everybody at that computer has left the game
static void ComputerGone(int pComputer, tNet_reason pReason) {
    tNet_contents contents;
    char s[256];
    int i;

    memset(&contents, 0, sizeof(contents));
    contents.header.type = NETMSGID_LEAVE;
    for (i = 0; i < gNumber_of_net_players; i++) {
        if (NetOnline_ComputerOf(i) == pComputer && NetOn_Arrive(&contents, gNet_players[i].ID, PDGetTotalTime(), 0) != NULL) {
            if (Net_IsGone(i)) {
                continue; // everybody knows
            }
            snprintf(s, sizeof(s), "%s %s", gNet_players[i].player_name, GetMiscString(pReason == eNet_reason_lost ? kMiscString_IS_NO_LONGER_RESPONDING : kMiscString_HasLeftTheGame));
            NetSendHeadupToEverybody(s);
        }
    }
}

static void HostGone(tNet_reason pReason) {

    if (gReason == eNet_reason_none) {
        gReason = pReason >= eNet_reason_none ? eNet_reason_nonsense : pReason;
    }
    NetOn_Note("the host is gone (reason %d)", (int)gReason);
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
            NetOn_SayHello(pPeer, 1);
        } else if (pPeer == gComputers[0].peer) {
            gComputers[0].connected = 1;
            NetOn_SayHello(pPeer, 0);
        }
        return;
    }
    for (i = 1; i < NET_COMPUTERS; i++) {
        p = &gComputers[i];
        // The number of somebody whose players are still in the list is not free
        if (!p->connected && !NetOn_HasPlayer(i)) {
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
            NetOn_Note("computer %d is gone (reason %d)", computer, (int)e->reason);
            gComputers[computer].connected = 0;
            gComputers[computer].known = 0;
            ComputerGone(computer, e->reason);
        }
        break;
    case eUdp_loose:
        if (gHosting) {
            NetOn_Answer(e);
        }
        break;
    case eUdp_packet:
        if (computer < 0 || (gHosting && gComputers[computer].out != 0.0)) {
            break;
        }
        if (gHosting && LIMITS
            && (!NetOn_Within(&gComputers[computer].packets, 1.0, PACKETS_PER_SECOND, PACKETS_AT_ONCE)
                || !NetOn_Within(&gComputers[computer].bytes, e->size, PACKETS_PER_SECOND * BYTES_PER_PACKET, PACKETS_AT_ONCE * BYTES_PER_PACKET))) {
            NetOn_Note("computer %d sends too much", computer);
            NetOn_ThrowOut(&gComputers[computer], eNet_reason_nonsense);
            break;
        }
        if (gHosting && e->data[0] == ePacket_hello) {
            NetOn_ReadHello(computer, e);
        } else if (gHosting && e->data[0] == ePacket_proof) {
            NetOn_ReadProof(computer, e);
        } else if (!gHosting && e->data[0] == ePacket_question) {
            NetOn_ReadQuestion(e);
        } else if (!gHosting && e->data[0] == ePacket_welcome) {
            NetOn_ReadWelcome(e);
        } else if (!gHosting && e->data[0] == ePacket_refuse) {
            NetOn_ReadRefusal(e);
        } else if (e->data[0] == ePacket_game && gComputers[computer].known) {
            // Whoever is heard of is there: all players of that computer, and at a client everybody, as it hears the others through the host
            for (i = 0; i < gNumber_of_net_players; i++) {
                if (!gHosting || NetOnline_ComputerOf(i) == computer) {
                    gNet_players[i].last_heard_from_him = PDGetTotalTime();
                }
            }
            gArrived_from = &gComputers[computer];
            NetOn_ReadGame(computer, e);
        } else {
            NetOn_Bad(&gComputers[computer], "kind");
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
        return NULL; // NetOn_Found reads what comes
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
            NetOn_ThrowOut(&gComputers[i], eNet_reason_nonsense);
        }
        if (NetOn_HasPlayer(i)) {
            gComputers[i].since = Perf_NowMs();
        } else if (gComputers[i].connected && gComputers[i].known && gComputers[i].out == 0.0 && Perf_NowMs() - gComputers[i].since > JOIN_TIME) {
            NetOn_Note("computer %d is connected but does not play", i);
            NetOn_ThrowOut(&gComputers[i], eNet_reason_lost); // its place is for others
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
                Text_Copy(message->contents.data.headup.text, sizeof(message->contents.data.headup.text), s);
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
        tPlayer_ID who = r % 8 == 0 ? ids[r >> 8 & 3] : r % 8 < 5 ? mine
                                                                  : gNet_players[(r >> 8) % gNumber_of_net_players].ID;

        if (type == NETMSGID_HOSTICIDE || type == NETMSGID_LEAVE || (type == NETMSGID_GAMEPLAY && contents.data.gameplay.mess == eNet_gameplay_host_paused)
            || (getenv("LAB_NET_WORST") == NULL
                && (type == NETMSGID_NEWPLAYERLIST || type == NETMSGID_STARTRACE || type == NETMSGID_RACEOVER || type == NETMSGID_DISABLECAR))) {
            continue; // the game would be over
        }
        // clang-format off: a table, easier to read like this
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
        // clang-format on
        m = NetAllocateMessage(sizeof(tNet_message));
        m->contents = contents;
        m->sender = r % 32 == 1 ? who : mine;
        m->version = r % 16 == 2 ? (int)r : NET_FOR_ALL;
        m->senders_time_stamp = PDGetTotalTime();
        m->num_contents = 1;
        NetOn_SendContents(m, r >> 20 & 1 ? TO_ALL : r >> 20 & 2 ? 0
                                                                 : (int)(r >> 24),
            r >> 4 & 1);
        m->guarantee_number = 0;
        NetDisposeMessage(gCurrent_net_game, m);
        if (r % 500 == 0) { // no message at all
            for (k = 0; k < COUNT_OF(junk); k++) {
                junk[k] = (tU8)(k < 1 ? (gHosting || !LIMITS ? ePacket_game : 1 + r / 500 % 6) : r * (k + 7) >> (k & 15));
            }
            NetOn_SendRouted(gHosting ? TO_ALL : 0, 0, junk, 1 + r % 299, r >> 5 & 1);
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
            NetOn_Note("router: %s", words[before]); // no address: this goes into crash reports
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
        if (!gComputers[i].connected || !gComputers[i].known || !NetOn_HasPlayer(i)) {
            gWaited_for[i] = 0;
            continue;
        }
        Udp_Stats(gEnd, gComputers[i].peer, &stats);
        if (stats.silence > SILENT && gProgram_state.racing) {
            if (gWaited_for[i] == 0.0) {
                NetOn_Note("computer %d is silent", i);
            }
            if (now - gWaited_for[i] > 1200.0 || gWaited_for[i] == 0.0) {
                gWaited_for[i] = now;
                SayAbout(i, "WAITING FOR ", "");
            }
        } else if (stats.silence < 1000 && gWaited_for[i] != 0) {
            gWaited_for[i] = 0;
            NetOn_Note("computer %d is heard again", i);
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
    NetOn_Search,
    NetOn_Found,
    GameID,
    NetOn_Send,
    NetOn_SendToAll,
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

    return NetOn_HasPort(&pGame->pd_net_info) && pGame->pd_net_info.addr_in.address < (tU32)gFound_count && gFound_locked[pGame->pd_net_info.addr_in.address];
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
            NetOn_AddressOnly(gComputers[pComputer].peer, gKicked[gKicked_count++]);
        }
        NetOn_Note("computer %d is thrown out", pComputer);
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
    Text_Copy(pState->other_version, sizeof(pState->other_version), gOther_version);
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
