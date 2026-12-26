#ifndef SPLIT_H
#define SPLIT_H

#include "dr_types.h"

// dethrace-wide: several players at one screen (docs/MULTIPLAYER.md, "Split screen"). Every player has a view: a part of the picture that is a
// whole small screen for all code that draws. Between Split_Begin and Split_End gBack_screen and gRender_screen are the view of that player.

enum {
    eSplit_auto = 0, // two players: side by side on a very wide screen, else one above the other
    eSplit_side_by_side = 1,
    eSplit_stacked = 2,
};

typedef struct tSplit_view {
    int x;
    int y;
    int width;
    int height;
} tSplit_view;

#define SPLIT_VIEWS 4

// Where the views are. With three players the fourth one is for the map. Returns how many were written
int Split_Layout(int pPlayers, int pWidth, int pHeight, int pDirection, tSplit_view* pViews);

// 1 in a game with several players at this computer
int Split_On(void);

// The view from inside. It is drawn as large as for one player, into a picture of its own, and then fitted into the player's view
int Split_InCockpit(void);
int Split_CanSitInside(void);                   // not while the map is open
int Split_NeedsCockpit(const tCar_spec* pCar);  // a car of player 2 to 4 at this computer
void Split_CarComes(tCar_spec* pCar);           // the cameras inside of it
void Split_CarGoes(tCar_spec* pCar);
// Where this seat's view is, for the sound: -1 the left half of the screen, 1 the right half, 0 the whole width
float Split_Side(int pSeat);
// The size of the active seat's view
void Split_Size(int* pWidth, int* pHeight);

// The size of the picture of the world in it: smaller while the player looks at the map
void Split_RenderSize(int* pWidth, int* pHeight);
// The active player opens or closes their map
void Split_ToggleMap(void);

// Their own cameras and surfaces for the seats, when they sit down; the start of a race; and all back as it was
void Split_Prepare(void);
void Split_RaceBegins(void);
void Split_Finish(void);
void Split_ReplayBegins(void); // the first player's picture is as large as the screen; Split_Begin makes it small again

// Enters the seat, and everything is drawn in its view until Split_End
void Split_Begin(int pSeat);
void Split_End(void);
// The same for something that lies over the finished view
void Split_BeginOver(int pSeat);
// What belongs to nobody's view: the lines between them, and the map in the free quarter
void Split_DrawRest(tU32 pTime);
// The colour of a player (from 0) in the palette of the moment: red, blue, yellow, green, and two more for players elsewhere
int Split_PlayersColour(int pPlayer, const br_pixelmap* pPalette);
int Split_NearestColour(int pRed, int pGreen, int pBlue, const br_pixelmap* pPalette);
// Messages and scores, in place of the instruments that need a whole screen
void Split_DrawHud(tU32 pTime);
void Split_DrawScores(void);
// Makes the player of this car the active one, as long as something happens to the car: Seat_Switch(<result>) afterwards. Nothing changes for the car
// of anybody else, or without a split screen
int Split_SwitchToCar(const void* pCar);
// Is this the car of a player at this computer, in a race with several? They are always drawn whole
int Split_IsPlayersCar(const tCar_spec* pCar);
// The camera nearest to this place: what happens near any player has to happen (gCamera_to_world with one player)
br_matrix34* Split_NearestCamera(const br_vector3* pPlace);
// How far it is to the nearest player's car, squared
br_scalar Split_NearestCarSquared(const br_vector3* pPlace);
// Where a message goes in a view
tHeadup_slot* Split_HeadupSlot(int pSlot);

#endif
