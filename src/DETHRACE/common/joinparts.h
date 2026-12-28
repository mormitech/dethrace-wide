#ifndef JOINPARTS_H
#define JOINPARTS_H

// dethrace-wide: what the parts of the screens for several players (join*.c) share. The rest of the game uses joinscreen.h

#include "dr_types.h"
#include "harness/devices.h"
#include "joinscreen.h"
#include "netonline.h"
#include "seat.h"
#include "split.h"

#define BACKGROUND_FLIC 209 // the frame of the original's waiting room: 320 x 200
#define WHITE Split_NearestColour(255, 255, 255, gCurrent_palette)
#define GREY Split_NearestColour(130, 130, 130, gCurrent_palette)
#define GREEN Split_NearestColour(60, 220, 40, gCurrent_palette)
#define BLACK Split_NearestColour(0, 0, 0, gCurrent_palette)
#define PLATE_LEFT 86
#define PLATE_RIGHT 239
#define INSIDE_LEFT 36
#define INSIDE_TOP 28
#define INSIDE_RIGHT 288
#define INSIDE_BOTTOM 165
#define BOX_WIDTH 125
#define BOX_HEIGHT 67

// A thing to join with: a controller, or half a keyboard
typedef struct {
    int device;
    int half;
    unsigned down;
    tU32 repeat;
} tSource;

// What is chosen, until the game starts
typedef struct {
    int pending;
    int carry; // the same game goes on without those who have left: the points stay
    int points[MAX_SEATS];
    int won[MAX_SEATS];
    int played[MAX_SEATS];
    tNet_game_type type;
    tNet_game_options options;
    int race;
    int count;
    int cars[MAX_SEATS];
    int device[MAX_SEATS];
    int keys[MAX_SEATS];
    char names[MAX_SEATS][32];
} tJoin_game;

typedef struct {
    const char* label;
    int address;
    int size;
    char text[UDP_ADDRESS_TEXT];
} tLine;

typedef struct {
    int device; // 0 = the box is empty
    int keys;
    int home; // of a player with a whole keyboard: the half they joined with. The key of the other half lets somebody else join
    int ready;
    int car;       // index in gOpponents, -1 = none yet
    tU32 flash;    // when they joined or changed something
    char name[32]; // stays with the box
} tJoin_player;

// joinmenu.c
extern tSource gSources[2 * DEVICES_MAX];
extern int gJoin_frame; // of this screen: in the first one everything that is down was down before
// Draws into gBack_screen, in a black box. All places are in the 320 x 200 of the original's screen
void Join_Text(int pX, int pY, int pColour, const char* pText);
// In pixels
int Join_TextWidth(const char* pText);
// In the middle between pLeft and pRight
void Join_Centred(int pLeft, int pRight, int pY, int pColour, const char* pText);
// A line around the box. pRight and pBottom are just outside
void Join_Frame(int pLeft, int pTop, int pRight, int pBottom, int pColour);
// First in every frame: the original's frame with our title, everything else empty
void Join_DrawBackground(const char* pTitle);
// The two lines at the bottom
void Join_DrawHelp(const char* pFirst, const char* pSecond);
// Before the first frame. Join_CloseScreen has to follow, also after "back"
void Join_OpenScreen(void);
// The screen has its usual size again
void Join_CloseScreen(void);
// Last in every frame
void Join_ShowFrame(void);
// Once per frame, before Join_Pressed: which buttons of all devices are down
void Join_ReadSources(void);
// The buttons (eMenu_...) of gSources[pSource] that went down in this frame
unsigned Join_Pressed(int pSource);

// jointyping.c
void Join_CleanLine(char* pText, int pAddress);
int Join_TypingScreen(const char* pTitle, tLine* pLines, int pCount, const char* pWhy, const char* (*pCheck)(tLine*));

// joinplayers.c
extern tJoin_player gJoin[MAX_SEATS];
extern char gJoin_address[UDP_ADDRESS_TEXT]; // of a game on the internet, as it was typed
// Names and the direction of the screen from splitscreen.ini. Only the first call reads
void Join_LoadPlayers(void);
// And into it. Devices and cars are not saved
void Join_SavePlayers(void);
// Index in gJoin, or -1 when nobody has this device, or this half of the keyboard
int Join_PlayerOf(int pDevice, int pHalf);
// The name of the button that says yes for this player
const char* Join_OKKey(const tJoin_player* pPlayer);
// The player's box flashes and the controller shakes: "that was you"
void Join_Signal(tJoin_player* pPlayer);
// Gives the device away. The name stays with the box
void Join_Leave(int pIndex);
// 1 = a device was pulled out, and its player has left
int Join_CheckDevices(void);
// How many are here, and in pReady how many of them are ready
int Join_CountPlayers(int* pReady);
// Moves the players into the first boxes, because a box is a place in the race
void Join_CloseGaps(void);
// The upper left corner of a player's box
void Join_BoxPlace(int pIndex, int* pX, int* pY);
// With the player in it, or how to join
void Join_DrawBox(int pIndex);
// "Who plays?" 1 = go on, 0 = back
int Join_PlayersScreen(void);

// joincars.c
int Join_CarsScreen(void);

// joinscreen.c
extern int gJoin_again;  // the same players set up another game
extern int gJoin_played; // the race before
extern tJoin_game gJoin_game;

#endif
