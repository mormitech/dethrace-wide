#ifndef HARNESS_UDP_H
#define HARNESS_UDP_H

// dethrace-wide: packets between computers. Knows nothing about the game; the library behind it (ENet) is only seen by net/udp.c.
//
// One end is opened on a port and takes others in (the host of a game), the others connect to it. Every packet is sent either guaranteed (arrives once and
// in order) or fast (may get lost or overtake each other, never comes twice; whoever reads it puts it in order by its time). A guaranteed packet that is late
// does not hold up the fast ones. Keep a fast one below UDP_MAX_FAST, so that it stays in one piece.
// Nothing here ends the program: what goes wrong is returned.

#include <stddef.h>

#define UDP_MAX_PEERS 16 // a few more than play, so that a full game can still answer "it is full"
#define UDP_MAX_PACKET 4096
#define UDP_MAX_FAST 1200
#define UDP_ADDRESS_TEXT 64

typedef struct tUdp tUdp;

typedef enum tUdp_event_type {
    eUdp_nothing,
    eUdp_connected,
    eUdp_disconnected, // reason: what the other end gave to Udp_Disconnect, UDP_LOST if it just went silent
    eUdp_packet,
    eUdp_loose // a packet without a connection, for searching: address says from where
} tUdp_event_type;

#define UDP_LOST 0

typedef struct tUdp_event {
    tUdp_event_type type;
    int peer;
    unsigned reason;
    int guaranteed;
    const unsigned char* data; // valid until the next call
    int size;
    char address[UDP_ADDRESS_TEXT]; // "192.168.1.20:12286"
} tUdp_event;

typedef struct tUdp_stats {
    int ping;                          // ms, there and back
    int jitter;                        // ms
    int loss;                          // percent, of the guaranteed packets
    int silence;                       // ms since anything arrived from there
    unsigned long long sent, received; // bytes, over all connections
} tUdp_stats;

typedef enum tUdp_error {
    eUdp_ok,
    eUdp_error_none_here, // this build has no network (browser)
    eUdp_error_port_taken,
    eUdp_error_system
} tUdp_error;

// pPort 0: any free one, for an end that only connects
tUdp* Udp_Open(int pPort, int pMax_peers, tUdp_error* pError);
void Udp_Close(tUdp* pUdp); // at once; call Udp_Disconnect and Udp_Finish before, to say goodbye
int Udp_Port(tUdp* pUdp);

// "address", "address:port" or a name. Returns the number of the peer, -1 if the address means nothing. eUdp_connected follows, or eUdp_disconnected.
// May wait for the name server; plain numbers do not.
int Udp_Connect(tUdp* pUdp, const char* pAddress, int pDefault_port);
// What was sent before still arrives; the reason must not be 0
void Udp_Disconnect(tUdp* pUdp, int pPeer, unsigned pReason);
// Waits until everything guaranteed has arrived and all disconnects are answered, or until the time is over
void Udp_Finish(tUdp* pUdp, int pMs);

// 0 = not sent: no connection, or bigger than UDP_MAX_PACKET. 1 does not mean that it has arrived
int Udp_Send(tUdp* pUdp, int pPeer, const void* pData, int pSize, int pGuaranteed);
void Udp_Flush(tUdp* pUdp); // sends now instead of with the next Udp_Next
// The next thing that happened; 0 if nothing did. Never waits.
int Udp_Next(tUdp* pUdp, tUdp_event* pEvent);
void Udp_Wait(tUdp* pUdp, int pMs); // until something may have arrived, at most that long

// Without a connection: to "address:port", or to every computer of the local network with "255.255.255.255:port". Starts with a byte 0xff, see udp.c.
int Udp_SendLoose(tUdp* pUdp, const char* pAddress, int pDefault_port, const void* pData, int pSize);

// "1.2.3.4:port" for an address or a name. May wait for the name server. 0 if it means nothing
int Udp_Resolve(const char* pAddress, int pDefault_port, char* pText); // UDP_ADDRESS_TEXT

// 1 when the connection stands, 0 while it is still being made
int Udp_Connected(tUdp* pUdp, int pPeer);
void Udp_Address(tUdp* pUdp, int pPeer, char* pText); // UDP_ADDRESS_TEXT
void Udp_Stats(tUdp* pUdp, int pPeer, tUdp_stats* pStats);

// For testing: makes every end's connection worse. Each end adds pLag to the way there and back (so two of them that do it add it twice), pJitter is the most that a single packet is late on top
// (so packets overtake each other), pLoss is in percent, for each direction.
void Udp_Worsen(int pLag, int pJitter, double pLoss);
void Udp_Cut(int pMs);      // nothing gets through for so long, as with the cable out
int Udp_Rebind(tUdp* pUdp); // another port, as when a computer goes from Wi-Fi to a cable: the others do not know it any more

// Forgets a connection without a word, and without an event
void Udp_Drop(tUdp* pUdp, int pPeer);

int Udp_Test(void); // see udptest.c

#endif
