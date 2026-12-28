#ifndef NETPARTS_H
#define NETPARTS_H

// dethrace-wide: what the parts of playing with other computers share: netonline.c and the files below. The rest of the game uses netonline.h

#include "dr_types.h"
#include "harness/secret.h"
#include "harness/udp.h"
#include "netonline.h"

// The attack test switches them off, to get at what is behind (docs/LAB.md)
#ifdef DETHRACE_PLATFORM_LAB
#define LIMITS (getenv("LAB_NO_LIMITS") == NULL)
#else
#define LIMITS 1
#endif

// The first byte of every packet of a connection
enum {
    ePacket_hello = 1,    // to the host: who we are. The first thing a computer says
    ePacket_welcome = 2,  // the answer: your number
    ePacket_refuse = 3,   // or: no, and why. The connection ends then
    ePacket_question = 5, // host: there is a password; prove that you know it
    ePacket_proof = 6,
    ePacket_game = 4 // messages of the game: route, sender, their clock, how many, and the messages
};

#define MAGIC 0x57527844 // "DxRW"
#define TO_ALL 255
#define LOOSE 0xff // the first byte of a packet without a connection (harness/udp.h)
#define SEARCH_EVERY 1000.0
#define SEARCH_SIZE 200 // a question is as long as its answer, so that nobody can use a host to flood somebody else
#define HELLO_TIME 5000.0
#define JOIN_TIME 30000.0 // ms that a computer may be connected without a player in the game
#define SILENT 5000       // ms, then the players see that a computer is not heard from. harness/udp.h gives up after 15 seconds
#define TRY_AGAIN 3000    // ms, then a client knocks again: its address may have changed
#define MOST_CONTENTS 200
#define MOST_WAITING 64
#define MOST_BAD 50       // so many senseless messages, and the computer is out
#define OUT_TIME 1000.0   // ms that a refused computer has to hear why
#define SILENT_AFTER 5000 // ms without an answer from the address where a player looks for a game
#define MOST_WRONG 10     // passwords from one address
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
    tU32 secret;                 // belongs to the number: whoever comes back shows both
    tU32 newest;                 // clock of the newest fast packet
    tPD_net_player_info address; // what the game is given as "from where"
} tComputer;

typedef struct tWaiting {
    int size;
    int guaranteed;
    tU8* data;
} tWaiting;

// netsearch.c
extern char gFound[32][UDP_ADDRESS_TEXT]; // addresses of games
extern int gFound_locked[32];
extern int gFound_count;
extern int gSearching;
// 1 = ask for games from now on, 0 = stop
void NetOn_Search(int pOn);
// Host: somebody asked. Not answered when the game takes nobody, or too many ask
void NetOn_Answer(const tUdp_event* e);
// Every frame while searching. 1 = pGame is a game that answered; call again, there may be more
int NetOn_Found(tNet_game_details* pGame);

// netmessages.c
extern tNet_message* gArrived[MOST_CONTENTS + 16];
extern int gArrived_count;
extern int gArrived_at;
extern tComputer* gArrived_from;
extern tWaiting gWaiting[MOST_WAITING]; // said before the host let us in
extern int gWaiting_count;
// Both those that wait to be sent and those nobody has read yet
void NetOn_ForgetMessages(void);
// Does a player of the game sit at this computer?
int NetOn_HasPlayer(int pComputer);
// A finished packet to computer pTo, or TO_ALL without pNot_to. A client's goes to the host, whatever pTo is
void NetOn_SendRouted(int pTo, int pNot_to, const void* pData, int pSize, int pGuaranteed);
// Writes the message and sends it. The caller still has to free it
void NetOn_SendContents(tNet_message* pMessage, int pTo, int pGuaranteed);
// Client: the first packet. pAgain: we were here before, and show our number and secret
void NetOn_SayHello(int pPeer, int pAgain);
// To pAddress; the first message to a host opens the connection. Frees the message. 0, or -1 when there is no way there
int NetOn_Send(tNet_game_details* pGame, tNet_message* pMessage, void* pAddress, int pGuaranteed);
// Frees the message too
int NetOn_SendToAll(tNet_game_details* pGame, tNet_message* pMessage, int pGuaranteed);
// It is not listened to from now on, but still hears why
void NetOn_ThrowOut(tComputer* p, tNet_reason pReason);
// Counts a senseless message. After MOST_BAD the host throws the computer out
void NetOn_Bad(tComputer* p, const char* pWhat);
// Puts something into the game's queue as if it had come over the network. pWhom: a player here, 0 = all. NULL when the queue is full
tNet_message* NetOn_Arrive(const tNet_contents* pContents, tPlayer_ID pSender, tU32 pTime, tU32 pWhom);
// A packet with messages of the game: checks who may say what, passes it on (host), and puts it into the queue
void NetOn_ReadGame(int pComputer, const tUdp_event* e);

// netjoin.c
extern char gKicked[16][UDP_ADDRESS_TEXT]; // addresses without port
extern int gKicked_count;
extern int gHas_password;
// A new game: nobody is thrown out any more, no wrong passwords, no password
void NetOn_ForgetGuests(void);
// Host, "" = none. 0 = no random numbers, so the game must not open
int NetOn_SetPassword(const char* pPassword);
// Without the port. pText has UDP_ADDRESS_TEXT characters
void NetOn_AddressOnly(int pPeer, char* pText);
// Host: lets the computer in, asks for the password, or refuses
void NetOn_ReadHello(int pComputer, const tUdp_event* e);
// Host: the answer to the question for the password
void NetOn_ReadProof(int pComputer, const tUdp_event* e);
// Client: the host has a password
void NetOn_ReadQuestion(const tUdp_event* e);
// Client: we are in, and this is our number
void NetOn_ReadWelcome(const tUdp_event* e);
// Client: we are not, and gReason says why
void NetOn_ReadRefusal(const tUdp_event* e);

// netonline.c
extern tUdp* gEnd;
extern int gHosting;
extern int gMe;
extern tComputer gComputers[NET_COMPUTERS]; // [0] is the host
extern int gAgain;                          // client: a second connection to the host, because the first one has gone silent
extern char gHost_address[UDP_ADDRESS_TEXT];
extern tLimit gAnswers;
extern tNet_reason gReason;
extern char gOther_version[32];
extern int gRefused;
extern unsigned long long gRefused_types;
// Takes pCount from the limit. 0 = it is used up, and nothing was taken
int NetOn_Within(tLimit* p, double pCount, double pPer_second, double pMost);
// One of the last events, for the log and crash reports. No addresses and no names of players in it
void NetOn_Note(const char* pFormat, ...);
// 1 = the address of a game that was found, 0 = the number of a computer in this game
int NetOn_HasPort(const tPD_net_player_info* p);
// A number made of the cars and races. Two computers can only play when it is the same
tU32 NetOn_DataFingerprint(void);
// Of this program, as text
void NetOn_Version(char* pText, int pSize);
// Frees a message that nobody else needs
void NetOn_Gone(tNet_game_details* pGame, tNet_message* pMessage);
// Everything about the game before
void NetOn_Forget(void);

#endif
