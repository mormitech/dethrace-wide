// dethrace-wide, playing with other computers: who is let in: versions, the password, those who were thrown out, and coming back

#include "globvrpb.h"
#include "harness/config.h"
#include "harness/perf.h"
#include "harness/text.h"
#include "netcodec.h"
#include "netparts.h"
#include "network.h"
#include "session.h"
#include <stdlib.h>
#include <string.h>

#ifdef DETHRACE_NET

char gKicked[16][UDP_ADDRESS_TEXT]; // addresses without port
int gKicked_count;

static struct {
    char address[UDP_ADDRESS_TEXT];
    int count;
} gWrong[16]; // passwords

static tU8 gSalt[SECRET_SALT]; // of this game

static tU8 gKey[SECRET_SIZE];

int gHas_password;

void NetOn_ForgetGuests(void) {

    gKicked_count = 0;
    memset(gWrong, 0, sizeof(gWrong));
    gHas_password = 0;
}

// For the game that this computer hosts. 0 = it cannot be kept safe
int NetOn_SetPassword(const char* pPassword) {

    if (!Secret_Random(gSalt, sizeof(gSalt))) {
        return 0;
    }
    Secret_Key(pPassword, gSalt, gKey);
    gHas_password = 1;
    return 1;
}

static void Refuse(tComputer* p, tNet_reason pReason) {
    tU8 packet[64];
    tCodec c;
    tU8 kind = ePacket_refuse;
    tU8 reason = (tU8)pReason;
    char version[32];

    NetOn_Version(version, sizeof(version));
    Codec_StartWriting(&c, packet, sizeof(packet));
    Codec_U8(&c, &kind);
    Codec_U8(&c, &reason);
    Codec_Text(&c, version, sizeof(version));
    Udp_Send(gEnd, p->peer, packet, c.at, 1);
    NetOn_ThrowOut(p, pReason);
}

void NetOn_AddressOnly(int pPeer, char* pText) {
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

    NetOn_AddressOnly(pPeer, address);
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
    NetOn_Version(version, sizeof(version));
    Codec_StartWriting(&c, packet, sizeof(packet));
    Codec_U8(&c, &kind);
    Codec_U8(&c, &number);
    Codec_U32(&c, &p->secret);
    Codec_Text(&c, version, sizeof(version));
    Udp_Send(gEnd, p->peer, packet, c.at, 1);
    Udp_Flush(gEnd);
    NetOn_Note("computer %d is connected", pComputer);
    if (pAgain) {
        BringUpToDate(pComputer);
    }
}

void NetOn_ReadHello(int pComputer, const tUdp_event* e) {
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
        NetOn_ThrowOut(p, eNet_reason_nonsense);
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
        NetOn_ThrowOut(p, eNet_reason_nonsense);
        return;
    }
    if (data != NetOn_DataFingerprint()) {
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
        NetOn_Note("computer %d is back with another connection", pComputer);
    }
    if (gHas_password && !again) {
        kind = ePacket_question;
        if (p->asked || !Secret_Random(p->question, sizeof(p->question))) {
            NetOn_ThrowOut(p, eNet_reason_nonsense);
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
void NetOn_ReadProof(int pComputer, const tUdp_event* e) {
    tComputer* p = &gComputers[pComputer];
    tU8 proof[SECRET_SIZE];
    char address[UDP_ADDRESS_TEXT];
    int fewest = 0;
    int i;

    if (!p->asked || p->known || e->size != 1 + SECRET_SIZE) {
        NetOn_ThrowOut(p, eNet_reason_nonsense);
        return;
    }
    Secret_Proof(gKey, p->question, proof);
    p->asked = 0; // one try for each question
    if (Secret_Same(proof, e->data + 1)) {
        LetIn(pComputer, 0);
        return;
    }
    NetOn_Note("computer %d has another password", pComputer);
    NetOn_AddressOnly(p->peer, address);
    for (i = 0; i < COUNT_OF(gWrong) && strcmp(gWrong[i].address, address) != 0; i++) {
        if (gWrong[i].count < gWrong[fewest].count) {
            fewest = i;
        }
    }
    if (i == COUNT_OF(gWrong)) { // a new one, in a free place or instead of the one that was wrong the fewest times
        i = fewest;
        gWrong[i].count = 0;
        Text_Copy(gWrong[i].address, sizeof(gWrong[i].address), address);
    }
    gWrong[i].count++;
    Refuse(p, eNet_reason_password);
}

// Client: the host has a password
void NetOn_ReadQuestion(const tUdp_event* e) {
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

void NetOn_ReadWelcome(const tUdp_event* e) {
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
        NetOn_Note("connected again");
    }
    gMe = number;
    NetOn_Note("in the game as computer %d", gMe);
    gComputers[0].known = 1;
    for (i = 0; i < gWaiting_count; i++) {
        Udp_Send(gEnd, gComputers[0].peer, gWaiting[i].data, gWaiting[i].size, gWaiting[i].guaranteed);
        free(gWaiting[i].data);
    }
    gWaiting_count = 0;
    Udp_Flush(gEnd);
}

void NetOn_ReadRefusal(const tUdp_event* e) {
    tU8 kind, reason;
    tCodec c;

    Codec_StartReading(&c, e->data, e->size);
    Codec_U8(&c, &kind);
    Codec_U8(&c, &reason);
    Codec_Text(&c, gOther_version, sizeof(gOther_version));
    gReason = !c.bad && reason < eNet_reason_none ? reason : eNet_reason_nonsense;
}

#endif
