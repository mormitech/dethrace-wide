// dethrace-wide, playing with other computers: the messages of the game, in packets and out of them

#include "globvrpb.h"
#include "harness/perf.h"
#include "harness/text.h"
#include "harness/trace.h"
#include "netchat.h"
#include "netcodec.h"
#include "netparts.h"
#include "network.h"
#include <stdlib.h>
#include <string.h>

#ifdef DETHRACE_NET

// Messages that have arrived and were not read yet; all of one packet
tNet_message* gArrived[MOST_CONTENTS + 16];
int gArrived_count;
int gArrived_at;
tComputer* gArrived_from;

tWaiting gWaiting[MOST_WAITING]; // said before the host let us in
int gWaiting_count;

/* ---- Sending ---- */

void NetOn_ForgetMessages(void) {

    while (gWaiting_count > 0) {
        free(gWaiting[--gWaiting_count].data);
    }
    while (gArrived_at < gArrived_count) {
        NetOn_Gone(gCurrent_net_game, gArrived[gArrived_at++]); // nobody will read it; not freed, it would keep all later ones in memory too
    }
    gArrived_count = 0;
    gArrived_at = 0;
}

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

int NetOn_HasPlayer(int pComputer) {
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        if (NetOnline_ComputerOf(i) == pComputer) {
            return 1;
        }
    }
    return 0;
}

void NetOn_SendRouted(int pTo, int pNot_to, const void* pData, int pSize, int pGuaranteed) {
    int i;

    if (!gHosting) {
        SendBytes(&gComputers[0], pData, pSize, pGuaranteed);
    } else if (pTo == TO_ALL) {
        for (i = 1; i < NET_COMPUTERS; i++) {
            if (i != pNot_to && gComputers[i].known && NetOn_HasPlayer(i)) {
                SendBytes(&gComputers[i], pData, pSize, pGuaranteed);
            }
        }
    } else if (pTo > 0 && pTo < NET_COMPUTERS && pTo != pNot_to && gComputers[pTo].known) {
        SendBytes(&gComputers[pTo], pData, pSize, pGuaranteed);
    }
}

// The contents of a message go into two packets: what has to arrive, and what the next one replaces anyway
void NetOn_SendContents(tNet_message* pMessage, int pTo, int pGuaranteed) {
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
                NetOn_SendRouted(pTo, 0, packet, c.at, guaranteed);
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

void NetOn_SayHello(int pPeer, int pAgain) {
    tU8 packet[64];
    tCodec c;
    tU8 kind = ePacket_hello;
    tU8 protocol = NET_PROTOCOL;
    tU32 magic = MAGIC;
    tU32 data = NetOn_DataFingerprint();
    tU8 number = pAgain ? (tU8)gMe : 0;
    tU32 secret = pAgain ? gComputers[0].secret : 0;
    char version[32];

    NetOn_Version(version, sizeof(version));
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

int NetOn_Send(tNet_game_details* pGame, tNet_message* pMessage, void* pAddress, int pGuaranteed) {
    tPD_net_player_info* to = pAddress;
    int result = 0;

    if (gEnd == NULL) {
        result = -1;
    } else if (NetOn_HasPort(to)) { // the host of a game that was found
        if (gHosting || to->addr_in.address >= (tU32)gFound_count) {
            result = -1;
        } else {
            if (!gComputers[0].connected && gComputers[0].since == 0.0) {
                Text_Copy(gHost_address, sizeof(gHost_address), gFound[to->addr_in.address]);
                gComputers[0].peer = Udp_Connect(gEnd, gHost_address, NET_DEFAULT_PORT);
                gComputers[0].since = Perf_NowMs();
                gReason = gComputers[0].peer < 0 ? eNet_reason_lost : eNet_reason_none;
            }
            NetOn_SendContents(pMessage, 0, pGuaranteed);
        }
    } else {
        NetOn_SendContents(pMessage, (int)to->addr_in.address, pGuaranteed);
    }
    NetOn_Gone(pGame, pMessage);
    return result;
}

int NetOn_SendToAll(tNet_game_details* pGame, tNet_message* pMessage, int pGuaranteed) {

    if (gEnd != NULL) {
        NetOn_SendContents(pMessage, TO_ALL, pGuaranteed);
    }
    NetOn_Gone(pGame, pMessage);
    return 0;
}

/* ---- Receiving ---- */

// Not listened to from now on. It still hears why, and then its place is free, whatever it answers (Receive)
void NetOn_ThrowOut(tComputer* p, tNet_reason pReason) {

    if (p->out == 0.0) {
        p->out = Perf_NowMs();
        Udp_Disconnect(gEnd, p->peer, pReason);
        Udp_Flush(gEnd);
    }
}

void NetOn_Bad(tComputer* p, const char* pWhat) {

    gRefused++;
    if (gHosting && ++p->bad == MOST_BAD && LIMITS) {
        NetOn_Note("computer %d sends nonsense (%s)", (int)(p - gComputers), pWhat);
        NetOn_ThrowOut(p, eNet_reason_nonsense);
    }
}

tNet_message* NetOn_Arrive(const tNet_contents* pContents, tPlayer_ID pSender, tU32 pTime, tU32 pWhom) {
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

void NetOn_ReadGame(int pComputer, const tUdp_event* e) {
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
        NetOn_Bad(from, "beginning");
        return;
    }
    for (i = 0; i < count && !c.bad; i++) {
        Codec_Contents(&c, &contents[i], 0);
    }
    if (!Codec_Done(&c)) {
        NetOn_Bad(from, "contents");
        return;
    }
    if (gHosting) {
        player = NetPlayerFromID(sender);
        if (player != NULL && (NetOn_HasPort(&player->pd_net_info) || player->pd_net_info.addr_in.address != (tU32)pComputer)) {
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
            if ((contents[i].header.type == NETMSGID_HEADUP || contents[i].header.type == NETMSGID_WEATHER) && !NetOn_Within(&from->headups, 1.0, HEADUPS_PER_SECOND, HEADUPS_AT_ONCE)) {
                return;
            }
            if (contents[i].header.type == NETMSGID_JOIN && (NetOn_HasPlayer(pComputer) || (contents[i].data.join.group_index == 0 && groups++ > 0))) {
                return; // all of a computer come at once; one computer must not take all places
            }
        }
        if (to != 0) {
            if (player != NULL) {
                NetOn_SendRouted(to, pComputer, e->data, e->size, e->guaranteed);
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
                NetOn_Arrive(&contents[i], sender, time + stats.ping / 2, whom); // the clock over there has gone on since
                continue;
            }
        }
        NetOn_Arrive(&contents[i], sender, time, whom);
    }
    if (!e->guaranteed && (tS32)(time - from->newest) > 0) {
        from->newest = time;
    }
}

#endif
