// dethrace-wide: connections to other computers over UDP, with the library ENet: guaranteed and fast packets, and packets without a connection

#include "harness/udp.h"
#include "harness/text.h"
#include "harness/trace.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef DETHRACE_NET

#include <enet/enet.h>
#include <enet/time.h>

// Channel 0 is guaranteed, channel 1 fast
#define CHANNELS 2

// How long without a sign of life until a connection counts as lost, ms. Until then it goes on by itself when the way is free again.
#define TIMEOUT 15000
#define CONNECT_TIMEOUT 10000
// A guaranteed packet without an answer is sent again after the ping and this many ms. ENet doubles the time with every try, up to many seconds.
#define REPEAT_MARGIN 150

// Packets on their way, held back by Udp_Worsen
#define HELD_MAX 2048

typedef struct tHeld {
    struct tHeld* next;
    enet_uint32 due;
    ENetAddress address;
    size_t size;
    unsigned char data[1];
} tHeld;

struct tUdp {
    ENetHost* host;
    tUdp* next;
    ENetPacket* packet; // the one of the last event
    tUdp_event loose;
    unsigned char loose_data[ENET_PROTOCOL_MAXIMUM_MTU];
    int loose_waiting;
    tHeld* incoming;
    tHeld* outgoing;
    int held;
    unsigned long long sent, received;
    enet_uint32 since[UDP_MAX_PEERS]; // when each was connected
};

static tUdp* gUdp_ends; // to find the one of a socket
static int gUdp_users;
static int gUdp_lag, gUdp_jitter;
static double gUdp_loss;
static int gUdp_cut; // everything is lost until gUdp_cut_end
static enet_uint32 gUdp_cut_end;
static unsigned gUdp_random = 2463534242u; // its own: the game's random numbers must not be used up here

static double Chance(void) {

    gUdp_random ^= gUdp_random << 13;
    gUdp_random ^= gUdp_random >> 17;
    gUdp_random ^= gUdp_random << 5;
    return (gUdp_random >> 1) / 2147483648.0;
}

static int IsDue(enet_uint32 pDue) {
    return ENET_TIME_GREATER_EQUAL(enet_time_get(), pDue);
}

static tUdp* EndOf(ENetSocket pSocket) {
    tUdp* u;

    for (u = gUdp_ends; u != NULL; u = u->next) {
        if (u->host->socket == pSocket) {
            return u;
        }
    }
    return NULL;
}

static int IsCut(void) {

    if (gUdp_cut && IsDue(gUdp_cut_end)) {
        gUdp_cut = 0;
    }
    return gUdp_cut;
}

static int Worse(void) {
    if (IsCut()) {
        return 1;
    }
    return gUdp_lag > 0 || gUdp_jitter > 0 || gUdp_loss > 0.0;
}

static void Hold(tUdp* pUdp, tHeld** pList, const ENetAddress* pAddress, const ENetBuffer* pBuffers, size_t pCount, size_t pSize) {
    tHeld* h;
    size_t at = 0;
    size_t i;

    if (IsCut() || Chance() * 100.0 < gUdp_loss || pUdp->held >= HELD_MAX) {
        return;
    }
    h = malloc(sizeof(tHeld) + pSize);
    if (h == NULL) {
        return;
    }
    h->due = enet_time_get() + gUdp_lag / 2 + (enet_uint32)(Chance() * gUdp_jitter);
    h->address = *pAddress;
    h->size = pSize;
    for (i = 0; i < pCount && at < pSize; i++) {
        size_t n = pBuffers[i].dataLength < pSize - at ? pBuffers[i].dataLength : pSize - at;

        memcpy(h->data + at, pBuffers[i].data, n);
        at += n;
    }
    while (*pList != NULL && ENET_TIME_LESS_EQUAL((*pList)->due, h->due)) {
        pList = &(*pList)->next;
    }
    h->next = *pList;
    *pList = h;
    pUdp->held++;
}

static tHeld* TakeDue(tUdp* pUdp, tHeld** pList) {
    tHeld* h = *pList;

    if (h == NULL || !IsDue(h->due)) {
        return NULL;
    }
    *pList = h->next;
    pUdp->held--;
    return h;
}

static void SendDue(tUdp* pUdp) {
    tHeld* h;
    ENetBuffer b;

    while ((h = TakeDue(pUdp, &pUdp->outgoing)) != NULL) {
        b.data = h->data;
        b.dataLength = h->size;
        enet_socket_send(pUdp->host->socket, &h->address, &b, 1);
        free(h);
    }
}

// ENet calls these two instead of its own (see lib/enet/CMakeLists.txt)
int ENET_CALLBACK Udp_SocketSend(ENetSocket pSocket, const ENetAddress* pAddress, const ENetBuffer* pBuffers, size_t pCount);
int ENET_CALLBACK Udp_SocketReceive(ENetSocket pSocket, ENetAddress* pAddress, ENetBuffer* pBuffers, size_t pCount);

int ENET_CALLBACK Udp_SocketSend(ENetSocket pSocket, const ENetAddress* pAddress, const ENetBuffer* pBuffers, size_t pCount) {
    tUdp* u = EndOf(pSocket);
    size_t size = 0;
    size_t i;
    int sent;

    for (i = 0; i < pCount; i++) {
        size += pBuffers[i].dataLength;
    }
    if (u != NULL) {
        u->sent += size;
        if (Worse() || u->outgoing != NULL) {
            Hold(u, &u->outgoing, pAddress, pBuffers, pCount, size);
            return (int)size;
        }
    }
    sent = enet_socket_send(pSocket, pAddress, pBuffers, pCount);
    // An address that cannot be reached at the moment (cable out, Wi-Fi changing) counts as a lost packet. ENet would give up all connections at once.
    return sent < 0 ? (int)size : sent;
}

int ENET_CALLBACK Udp_SocketReceive(ENetSocket pSocket, ENetAddress* pAddress, ENetBuffer* pBuffers, size_t pCount) {
    tUdp* u = EndOf(pSocket);
    int got = enet_socket_receive(pSocket, pAddress, pBuffers, pCount);
    int i;

    if (got < 0) {
        got = -2; // "try the next one": errors about one address must not stop the others
    }
    if (u == NULL || (!Worse() && u->incoming == NULL)) {
        if (u != NULL && got > 0) {
            u->received += got;
        }
        return got;
    }
    for (i = 0; got != 0 && i < 256; i++) {
        if (got > 0) {
            u->received += got;
            Hold(u, &u->incoming, pAddress, pBuffers, pCount, got);
        }
        got = enet_socket_receive(pSocket, pAddress, pBuffers, pCount);
    }
    {
        tHeld* h = TakeDue(u, &u->incoming);

        if (h == NULL) {
            return 0;
        }
        got = (int)(h->size < pBuffers[0].dataLength ? h->size : pBuffers[0].dataLength);
        memcpy(pBuffers[0].data, h->data, got);
        *pAddress = h->address;
        free(h);
    }
    return got;
}

static void AddressText(const ENetAddress* pAddress, char* pText) {
    char ip[UDP_ADDRESS_TEXT - 8];

    if (enet_address_get_host_ip(pAddress, ip, sizeof(ip)) != 0) {
        Text_Copy(ip, sizeof(ip), "?");
    }
    snprintf(pText, UDP_ADDRESS_TEXT, "%s:%d", ip, pAddress->port);
}

static int ReadAddress(const char* pText, int pDefault_port, ENetAddress* pAddress) {
    char name[256];
    const char* colon = strrchr(pText, ':');
    size_t n = colon != NULL ? (size_t)(colon - pText) : strlen(pText);
    long port = pDefault_port;
    char* end;

    if (n == 0 || n >= sizeof(name)) {
        return 0;
    }
    if (colon != NULL) {
        port = strtol(colon + 1, &end, 10);
        if (end == colon + 1 || *end != '\0') {
            return 0;
        }
    }
    if (port < 1 || port > 65535) {
        return 0;
    }
    memcpy(name, pText, n);
    name[n] = '\0';
    pAddress->port = (enet_uint16)port;
    return enet_address_set_host(pAddress, name) == 0;
}

int Udp_Resolve(const char* pAddress, int pDefault_port, char* pText) {
    ENetAddress address;

    if (!ReadAddress(pAddress, pDefault_port, &address)) {
        return 0;
    }
    AddressText(&address, pText);
    return 1;
}

// Raw packets, before ENet looks at them. Its own begin with flags and the number of a peer: 0xff would mean "compressed", which is never used here.
static int ENET_CALLBACK Intercept(ENetHost* pHost, ENetEvent* pEvent) {
    tUdp* u = EndOf(pHost->socket);

    (void)pEvent;
    if (u == NULL || pHost->receivedDataLength < 2 || pHost->receivedData[0] != 0xff) {
        return 0;
    }
    if (!u->loose_waiting) { // one at a time, the others are lost: whoever searches asks again
        memcpy(u->loose_data, pHost->receivedData, pHost->receivedDataLength);
        u->loose.type = eUdp_loose;
        u->loose.peer = -1;
        u->loose.data = u->loose_data;
        u->loose.size = (int)pHost->receivedDataLength;
        AddressText(&pHost->receivedAddress, u->loose.address);
        u->loose_waiting = 1;
    }
    return 1;
}

tUdp* Udp_Open(int pPort, int pMax_peers, tUdp_error* pError) {
    ENetAddress a;
    tUdp* u;
    tUdp_error dummy;

    if (pError == NULL) {
        pError = &dummy;
    }
    *pError = eUdp_error_system;
    if (gUdp_users == 0 && enet_initialize() != 0) {
        return NULL;
    }
    gUdp_users++;
    u = calloc(1, sizeof(tUdp));
    a.host = ENET_HOST_ANY;
    a.port = (enet_uint16)pPort;
    if (u != NULL) {
        u->host = enet_host_create(&a, pMax_peers < UDP_MAX_PEERS ? pMax_peers : UDP_MAX_PEERS, CHANNELS, 0, 0);
    }
    if (u == NULL || u->host == NULL) {
        free(u);
        if (--gUdp_users == 0) {
            enet_deinitialize();
        }
        if (pPort != 0) {
            *pError = eUdp_error_port_taken; // ENet does not say why; with a given port it is this one, as a rule
        }
        return NULL;
    }
    u->host->maximumPacketSize = UDP_MAX_PACKET;
    u->host->maximumWaitingData = 64 * 1024;
    u->host->duplicatePeers = UDP_MAX_PEERS / 2; // several computers behind one router have one address; one address must not take all places
    u->host->intercept = Intercept;
    enet_socket_set_option(u->host->socket, ENET_SOCKOPT_BROADCAST, 1);
    u->next = gUdp_ends;
    gUdp_ends = u;
    *pError = eUdp_ok;
    return u;
}

static void FreeList(tHeld* pList) {

    while (pList != NULL) {
        tHeld* next = pList->next;

        free(pList);
        pList = next;
    }
}

void Udp_Close(tUdp* pUdp) {
    tUdp** p;

    if (pUdp == NULL) {
        return;
    }
    for (p = &gUdp_ends; *p != NULL && *p != pUdp; p = &(*p)->next) {
    }
    if (pUdp->packet != NULL) {
        enet_packet_destroy(pUdp->packet);
    }
    enet_host_destroy(pUdp->host);
    if (*p != NULL) {
        *p = pUdp->next;
    }
    FreeList(pUdp->incoming);
    FreeList(pUdp->outgoing);
    free(pUdp);
    if (--gUdp_users == 0) {
        enet_deinitialize();
    }
}

int Udp_Port(tUdp* pUdp) {
    return pUdp->host->address.port;
}

static ENetPeer* PeerOf(tUdp* pUdp, int pPeer) {
    return pUdp != NULL && pPeer >= 0 && pPeer < (int)pUdp->host->peerCount ? &pUdp->host->peers[pPeer] : NULL;
}

static void Timeouts(ENetPeer* pPeer) {

    enet_peer_timeout(pPeer, 1u << 30, CONNECT_TIMEOUT, CONNECT_TIMEOUT);
}

static void Configure(tUdp* pUdp, ENetPeer* pPeer) {

    // DropSilent decides when a connection is lost. ENet goes by a single packet that got no answer, which on a bad line is no proof
    enet_peer_timeout(pPeer, 1u << 30, 4 * TIMEOUT, 4 * TIMEOUT);
    pUdp->since[pPeer - pUdp->host->peers] = enet_time_get();
    // ENet would throw fast packets away when the ping changes. There are few of them, and each is newer than the last: always send.
    enet_peer_throttle_configure(pPeer, ENET_PEER_PACKET_THROTTLE_INTERVAL, ENET_PEER_PACKET_THROTTLE_SCALE, 0);
}

// When something came last. ENet's own time stays 0 until the first answer: that one then is the ping, instead of moving it a little from 500 ms.
static enet_uint32 LastHeard(tUdp* pUdp, const ENetPeer* pPeer) {
    return pPeer->lastReceiveTime != 0 ? pPeer->lastReceiveTime : pUdp->since[pPeer - pUdp->host->peers];
}

static void RepeatSooner(tUdp* pUdp) {
    enet_uint32 now = enet_time_get();
    size_t i;

    for (i = 0; i < pUdp->host->peerCount; i++) {
        ENetPeer* p = &pUdp->host->peers[i];
        enet_uint32 most = p->roundTripTime + 4 * p->roundTripTimeVariance + REPEAT_MARGIN;
        enet_uint32 next = 0;
        ENetListIterator c;

        if (p->state == ENET_PEER_STATE_DISCONNECTED || p->state == ENET_PEER_STATE_ZOMBIE) {
            continue; // all others, also while they connect: ENet would wait twice as long after every lost request
        }
        if (p->state == ENET_PEER_STATE_ACKNOWLEDGING_CONNECT) {
            // The client may be connected already and only its answer got lost. ENet would drop it after five seconds, and it would never hear why.
            enet_peer_timeout(p, 1u << 30, TIMEOUT, TIMEOUT);
        }
        for (c = enet_list_begin(&p->sentReliableCommands); c != enet_list_end(&p->sentReliableCommands); c = enet_list_next(c)) {
            ENetOutgoingCommand* o = (ENetOutgoingCommand*)c;

            if (o->roundTripTimeout > most) {
                o->roundTripTimeout = most;
            }
            if (o->sendAttempts > 16) {
                o->sendAttempts = 16;
            }
            if (next == 0 || ENET_TIME_LESS(o->sentTime + o->roundTripTimeout, next)) {
                next = o->sentTime + o->roundTripTimeout;
            }
        }
        if (next != 0) {
            p->nextTimeout = ENET_TIME_LESS(next, now) ? now : next;
        }
    }
}

// One connection from which nothing at all has come for too long; -1 if there is none. Asked only when everything that has arrived was read, so a
// computer that was busy loading does not take the others for lost.
static int DropSilent(tUdp* pUdp) {
    enet_uint32 now = enet_time_get();
    size_t i;

    for (i = 0; i < pUdp->host->peerCount; i++) {
        ENetPeer* p = &pUdp->host->peers[i];

        if (p->state == ENET_PEER_STATE_CONNECTED && ENET_TIME_DIFFERENCE(now, LastHeard(pUdp, p)) >= TIMEOUT) {
            enet_peer_reset(p);
            return (int)i;
        }
    }
    return -1;
}

int Udp_Connect(tUdp* pUdp, const char* pAddress, int pDefault_port) {
    ENetAddress a;
    ENetPeer* p;

    if (!ReadAddress(pAddress, pDefault_port, &a)) {
        return -1;
    }
    p = enet_host_connect(pUdp->host, &a, CHANNELS, 0);
    if (p == NULL) {
        return -1;
    }
    Timeouts(p);
    return (int)(p - pUdp->host->peers);
}

void Udp_Disconnect(tUdp* pUdp, int pPeer, unsigned pReason) {
    ENetPeer* p = PeerOf(pUdp, pPeer);

    if (p != NULL && p->state != ENET_PEER_STATE_DISCONNECTED) {
        if (p->state == ENET_PEER_STATE_CONNECTED) {
            enet_peer_disconnect_later(p, pReason);
        } else {
            enet_peer_disconnect(p, pReason);
        }
    }
}

void Udp_Wait(tUdp* pUdp, int pMs) {
    enet_uint32 what = ENET_SOCKET_WAIT_RECEIVE;

    enet_socket_wait(pUdp->host->socket, &what, pMs);
}

void Udp_Finish(tUdp* pUdp, int pMs) {
    enet_uint32 end = enet_time_get() + pMs;
    tUdp_event e;
    size_t i;
    int busy;

    do {
        while (Udp_Next(pUdp, &e)) {
        }
        busy = 0;
        for (i = 0; i < pUdp->host->peerCount; i++) {
            ENetPeer* p = &pUdp->host->peers[i];

            busy |= p->state != ENET_PEER_STATE_DISCONNECTED
                && (p->state != ENET_PEER_STATE_CONNECTED || !enet_list_empty(&p->sentReliableCommands) || !enet_list_empty(&p->outgoingSendReliableCommands)
                    || !enet_list_empty(&p->outgoingCommands));
        }
        if (busy) {
            Udp_Wait(pUdp, 5);
        }
    } while (busy && !IsDue(end));
}

int Udp_Send(tUdp* pUdp, int pPeer, const void* pData, int pSize, int pGuaranteed) {
    ENetPeer* p = PeerOf(pUdp, pPeer);
    ENetPacket* packet;

    if (p == NULL || p->state != ENET_PEER_STATE_CONNECTED || pSize < 1 || pSize > UDP_MAX_PACKET) {
        return 0;
    }
    packet = enet_packet_create(pData, pSize, pGuaranteed ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNSEQUENCED);
    if (packet == NULL) {
        return 0;
    }
    if (enet_peer_send(p, pGuaranteed ? 0 : 1, packet) != 0) {
        enet_packet_destroy(packet);
        return 0;
    }
    return 1;
}

void Udp_Flush(tUdp* pUdp) {

    enet_host_flush(pUdp->host);
    SendDue(pUdp);
}

int Udp_Next(tUdp* pUdp, tUdp_event* pEvent) {
    ENetEvent e;
    int more;

    memset(pEvent, 0, sizeof(*pEvent));
    pEvent->peer = -1;
    if (pUdp->packet != NULL) {
        enet_packet_destroy(pUdp->packet);
        pUdp->packet = NULL;
    }
    SendDue(pUdp);
    if (pUdp->loose_waiting) {
        pUdp->loose_waiting = 0;
        *pEvent = pUdp->loose;
        return 1;
    }
    memset(&e, 0, sizeof(e));
    RepeatSooner(pUdp);
    // What has been worked out already comes first; only then the socket is asked
    more = enet_host_check_events(pUdp->host, &e);
    if (more <= 0) {
        more = enet_host_service(pUdp->host, &e, 0);
    }
    if (more <= 0) {
        if (pUdp->loose_waiting) {
            pUdp->loose_waiting = 0;
            *pEvent = pUdp->loose;
            return 1;
        }
        pEvent->peer = DropSilent(pUdp);
        if (pEvent->peer >= 0) {
            pEvent->type = eUdp_disconnected;
            pEvent->reason = UDP_LOST;
            return 1;
        }
        return 0;
    }
    pEvent->peer = (int)(e.peer - pUdp->host->peers);
    switch (e.type) {
    case ENET_EVENT_TYPE_CONNECT:
        pEvent->type = eUdp_connected;
        Configure(pUdp, e.peer); // not earlier: a request to connect has to be alone in its packet
        AddressText(&e.peer->address, pEvent->address);
        break;
    case ENET_EVENT_TYPE_DISCONNECT:
        pEvent->type = eUdp_disconnected;
        pEvent->reason = e.data;
        break;
    case ENET_EVENT_TYPE_RECEIVE:
        pEvent->type = eUdp_packet;
        pEvent->guaranteed = e.channelID == 0;
        pEvent->data = e.packet->data;
        pEvent->size = (int)e.packet->dataLength;
        pUdp->packet = e.packet;
        break;
    default:
        return 0;
    }
    return 1;
}

int Udp_SendLoose(tUdp* pUdp, const char* pAddress, int pDefault_port, const void* pData, int pSize) {
    ENetAddress a;
    ENetBuffer b;

    if (!ReadAddress(pAddress, pDefault_port, &a)) {
        return 0;
    }
    b.data = (void*)pData;
    b.dataLength = pSize;
    return Udp_SocketSend(pUdp->host->socket, &a, &b, 1) == pSize;
}

int Udp_Connected(tUdp* pUdp, int pPeer) {
    ENetPeer* p = PeerOf(pUdp, pPeer);

    return p != NULL && p->state == ENET_PEER_STATE_CONNECTED;
}

void Udp_Address(tUdp* pUdp, int pPeer, char* pText) {
    ENetPeer* p = PeerOf(pUdp, pPeer);

    pText[0] = '\0';
    if (p != NULL) {
        AddressText(&p->address, pText);
    }
}

void Udp_Stats(tUdp* pUdp, int pPeer, tUdp_stats* pStats) {
    ENetPeer* p = PeerOf(pUdp, pPeer);

    memset(pStats, 0, sizeof(*pStats));
    if (pUdp != NULL) {
        pStats->sent = pUdp->sent;
        pStats->received = pUdp->received;
    }
    if (p != NULL && p->state == ENET_PEER_STATE_CONNECTED) {
        pStats->ping = (int)p->roundTripTime;
        pStats->jitter = (int)p->roundTripTimeVariance;
        pStats->loss = (int)(p->packetLoss * 100 / ENET_PEER_PACKET_LOSS_SCALE);
        pStats->silence = (int)ENET_TIME_DIFFERENCE(enet_time_get(), LastHeard(pUdp, p));
    }
}

void Udp_Worsen(int pLag, int pJitter, double pLoss) {

    gUdp_lag = pLag > 0 ? pLag : 0;
    gUdp_jitter = pJitter > 0 ? pJitter : 0;
    gUdp_loss = pLoss > 0.0 ? pLoss : 0.0;
}

void Udp_Cut(int pMs) {

    gUdp_cut = pMs > 0;
    gUdp_cut_end = enet_time_get() + pMs;
}

int Udp_Rebind(tUdp* pUdp) {
    ENetSocket s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    ENetAddress a;

    a.host = ENET_HOST_ANY;
    a.port = 0;
    if (s == ENET_SOCKET_NULL || enet_socket_bind(s, &a) < 0) {
        return 0;
    }
    enet_socket_set_option(s, ENET_SOCKOPT_NONBLOCK, 1);
    enet_socket_set_option(s, ENET_SOCKOPT_BROADCAST, 1);
    enet_socket_set_option(s, ENET_SOCKOPT_RCVBUF, ENET_HOST_RECEIVE_BUFFER_SIZE);
    enet_socket_set_option(s, ENET_SOCKOPT_SNDBUF, ENET_HOST_SEND_BUFFER_SIZE);
    enet_socket_destroy(pUdp->host->socket);
    pUdp->host->socket = s;
    enet_socket_get_address(s, &pUdp->host->address);
    return 1;
}

void Udp_Drop(tUdp* pUdp, int pPeer) {

    if (pPeer >= 0 && pPeer < (int)pUdp->host->peerCount) {
        enet_peer_reset(&pUdp->host->peers[pPeer]);
    }
}

#else

// The browser build and the comparison build: nobody can be reached

tUdp* Udp_Open(int pPort, int pMax_peers, tUdp_error* pError) {

    if (pError != NULL) {
        *pError = eUdp_error_none_here;
    }
    return NULL;
}

void Udp_Close(tUdp* pUdp) {
}

int Udp_Port(tUdp* pUdp) {
    return 0;
}

int Udp_Connect(tUdp* pUdp, const char* pAddress, int pDefault_port) {
    return -1;
}

void Udp_Disconnect(tUdp* pUdp, int pPeer, unsigned pReason) {
}

void Udp_Finish(tUdp* pUdp, int pMs) {
}

void Udp_Wait(tUdp* pUdp, int pMs) {
}

int Udp_Send(tUdp* pUdp, int pPeer, const void* pData, int pSize, int pGuaranteed) {
    return 0;
}

void Udp_Flush(tUdp* pUdp) {
}

int Udp_Next(tUdp* pUdp, tUdp_event* pEvent) {
    return 0;
}

int Udp_SendLoose(tUdp* pUdp, const char* pAddress, int pDefault_port, const void* pData, int pSize) {
    return 0;
}

int Udp_Resolve(const char* pAddress, int pDefault_port, char* pText) {

    pText[0] = '\0';
    return 0;
}

int Udp_Connected(tUdp* pUdp, int pPeer) {
    return 0;
}

void Udp_Address(tUdp* pUdp, int pPeer, char* pText) {

    pText[0] = '\0';
}

void Udp_Stats(tUdp* pUdp, int pPeer, tUdp_stats* pStats) {

    memset(pStats, 0, sizeof(*pStats));
}

void Udp_Worsen(int pLag, int pJitter, double pLoss) {
}

void Udp_Cut(int pMs) {
}

int Udp_Rebind(tUdp* pUdp) {
    return 0;
}

void Udp_Drop(tUdp* pUdp, int pPeer) {
}

#endif
