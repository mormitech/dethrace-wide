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
void Join_Text(int pX, int pY, int pColour, const char* pText);
int Join_TextWidth(const char* pText);
void Join_Centred(int pLeft, int pRight, int pY, int pColour, const char* pText);
void Join_Frame(int pLeft, int pTop, int pRight, int pBottom, int pColour);
void Join_DrawBackground(const char* pTitle);
void Join_DrawHelp(const char* pFirst, const char* pSecond);
void Join_OpenScreen(void);
void Join_CloseScreen(void);
void Join_ShowFrame(void);
void Join_ReadSources(void);
unsigned Join_Pressed(int pSource);

// jointyping.c
void Join_CleanLine(char* pText, int pAddress);
int Join_TypingScreen(const char* pTitle, tLine* pLines, int pCount, const char* pWhy, const char* (*pCheck)(tLine*));

// joinplayers.c
extern tJoin_player gJoin[MAX_SEATS];
extern char gJoin_address[UDP_ADDRESS_TEXT]; // of a game on the internet, as it was typed
void Join_LoadPlayers(void);
void Join_SavePlayers(void);
int Join_PlayerOf(int pDevice, int pHalf);
const char* Join_OKKey(const tJoin_player* pPlayer);
void Join_Signal(tJoin_player* pPlayer);
void Join_Leave(int pIndex);
int Join_CheckDevices(void);
int Join_CountPlayers(int* pReady);
void Join_CloseGaps(void);
void Join_BoxPlace(int pIndex, int* pX, int* pY);
void Join_DrawBox(int pIndex);
int Join_PlayersScreen(void);

// joincars.c
int Join_CarsScreen(void);

// joinscreen.c
extern int gJoin_again;  // the same players set up another game
extern int gJoin_played; // the race before
extern tJoin_game gJoin_game;

#endif
