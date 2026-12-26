#include "joinscreen.h"
#include "gametype.h"
#include "brender.h"
#include "displays.h"
#include "errors.h"
#include "flicplay.h"
#include "globvars.h"
#include "globvrpb.h"
#include "globvrbm.h"
#include "graphics.h"
#include "harness/config.h"
#include "harness/devices.h"
#include "harness/keyboards.h"
#include "harness/features.h"
#include "harness/os.h"
#include "harness/trace.h"
#include "init.h"
#include "input.h"
#include "intrface.h"
#include "cutscene.h"
#include "drmem.h"
#include "loading.h"
#include "main.h"
#include "netgame.h"
#include "netlink.h"
#include "netonline.h"
#include "network.h"
#include "mainmenu.h"
#include "newgame.h"
#include "options.h"
#include "pd/sys.h"
#include "replay.h"
#include "seat.h"
#include "seatinput.h"
#include "session.h"
#include "sound.h"
#include "split.h"
#include "structur.h"
#include "utility.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef DETHRACE_FIX_BUGS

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
#define PICTURE_WIDTH 256
#define PICTURE_HEIGHT 160

typedef struct {
    int device; // 0 = the box is empty
    int keys;
    int home; // of a player with a whole keyboard: the half they joined with. The key of the other half lets somebody else join
    int ready;
    int car;       // index in gOpponents, -1 = none yet
    tU32 flash;    // when they joined or changed something
    char name[32]; // stays with the box
} tJoin_player;

static tJoin_player gJoin[MAX_SEATS];
static int gJoin_loaded;
static int gJoin_again;  // the same players set up another game
static int gJoin_played; // the race before
static int gJoin_shared; // these players play together with others at other computers
static int gJoin_network_pending; // the same, chosen while a race was running
static int gJoin_frame; // of this screen: in the first one everything that is down was down before

// What is chosen, until the game starts
static struct {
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
} gJoin_game;

// A thing to join with: a controller, or half a keyboard
typedef struct {
    int device;
    int half;
    unsigned down;
    tU32 repeat;
} tSource;

static tSource gSources[2 * DEVICES_MAX];

static struct {
    tFlic_descriptor flic;
    br_pixelmap* picture;
    int car;
    tU32 last_frame;
    tU8 colours[256];
} gPictures[MAX_SEATS];

// Names, and which way the screen is split. The file is for people too: any name can be written there

static void JoinFile(char* pPath) {

    if (OS_GetPrefPath(pPath, "dethrace")) {
        strcpy(pPath, "./");
    }
    strcat(pPath, "splitscreen.ini");
}

static void LoadPlayers(void) {
    char path[1024];
    char line[128];
    char name[32];
    FILE* f;
    int i, k;

    if (gJoin_loaded) {
        return;
    }
    gJoin_loaded = 1;
    for (i = 0; i < MAX_SEATS; i++) {
        gJoin[i].car = -1;
        if (i == 0 && gProgram_state.player_name[0][0] != '\0') {
            snprintf(gJoin[i].name, sizeof(gJoin[i].name), "%.12s", gProgram_state.player_name[0]);
        } else {
            sprintf(gJoin[i].name, "PLAYER %d", i + 1);
        }
    }
    JoinFile(path);
    f = fopen(path, "r");
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        if (sscanf(line, "name%d=%12[^\r\n]", &i, name) == 2 && i >= 1 && i <= MAX_SEATS) {
            for (k = 0; name[k] != '\0'; k++) {
                name[k] = name[k] >= ' ' && name[k] <= '~' ? (char)toupper((unsigned char)name[k]) : ' ';
            }
            strcpy(gJoin[i - 1].name, name);
        } else if (sscanf(line, "split=%d", &i) == 1 && i >= 0 && i <= 2 && harness_game_config.split_direction == 0) {
            harness_game_config.split_direction = i;
        }
    }
    fclose(f);
}

static void SavePlayers(void) {
    char path[1024];
    FILE* f;
    int i;

    JoinFile(path);
    f = fopen(path, "w");
    if (f == NULL) {
        return;
    }
    for (i = 0; i < MAX_SEATS; i++) {
        fprintf(f, "name%d=%.12s\n", i + 1, gJoin[i].name);
    }
    fprintf(f, "split=%d\n", harness_game_config.split_direction);
    fclose(f);
}

// Drawing. The menus are 320 x 200, in the middle of a wide screen

static void Text(int pX, int pY, int pColour, const char* pText) {

    BrPixelmapRectangleFill(gBack_screen, pX - 1, pY - 1, BrPixelmapTextWidth(gBack_screen, gFont_7, (char*)pText) + 2, gFont_7->glyph_y + 2, 0); // readable on a picture
    TransBrPixelmapText(gBack_screen, pX, pY, pColour, gFont_7, (char*)pText);
}

static int TextWidth(const char* pText) {

    return BrPixelmapTextWidth(gBack_screen, gFont_7, (char*)pText);
}

static void Centred(int pLeft, int pRight, int pY, int pColour, const char* pText) {

    Text((pLeft + pRight - TextWidth(pText)) / 2, pY, pColour, pText);
}

static void Frame(int pLeft, int pTop, int pRight, int pBottom, int pColour) {

    BrPixelmapRectangleFill(gBack_screen, pLeft, pTop, pRight - pLeft, 1, pColour);
    BrPixelmapRectangleFill(gBack_screen, pLeft, pBottom - 1, pRight - pLeft, 1, pColour);
    BrPixelmapRectangleFill(gBack_screen, pLeft, pTop, 1, pBottom - pTop, pColour);
    BrPixelmapRectangleFill(gBack_screen, pRight - 1, pTop, 1, pBottom - pTop, pColour);
}

// The words on the original's plate and its button make room for others
static void DrawBackground(const char* pTitle) {
    int i;

    BrPixelmapRectangleFill(gBack_screen, PLATE_LEFT + 5, 13, PLATE_RIGHT - PLATE_LEFT - 10, 8, 0);
    Centred(PLATE_LEFT, PLATE_RIGHT, 13, WHITE, pTitle);
    BrPixelmapRectangleFill(gBack_screen, INSIDE_LEFT, INSIDE_TOP + 4, INSIDE_RIGHT - INSIDE_LEFT, INSIDE_BOTTOM - INSIDE_TOP - 8, 0);
    for (i = 0; i < 4; i++) { // the corners of the frame are round
        BrPixelmapRectangleFill(gBack_screen, INSIDE_LEFT + 4 - i, INSIDE_TOP + i, INSIDE_RIGHT - INSIDE_LEFT - 8 + 2 * i, 1, 0);
        BrPixelmapRectangleFill(gBack_screen, INSIDE_LEFT + 4 - i, INSIDE_BOTTOM - 1 - i, INSIDE_RIGHT - INSIDE_LEFT - 8 + 2 * i, 1, 0);
    }
    BrPixelmapRectangleFill(gBack_screen, INSIDE_LEFT, 171, INSIDE_RIGHT - INSIDE_LEFT, 22, 0);
}

static void DrawHelp(const char* pFirst, const char* pSecond) {

    Centred(INSIDE_LEFT, INSIDE_RIGHT, 174, GREY, pFirst);
    Centred(INSIDE_LEFT, INSIDE_RIGHT, 184, GREY, pSecond);
}

static void OpenScreen(void) {

    gWs_menu_mode = 1;
    gJoin_frame = 0;
    KillSplashScreen();
    memset(gSources, 0, sizeof(gSources));
    RunFlic(BACKGROUND_FLIC);
}

static void CloseScreen(void) {

    gWs_menu_mode = 0;
}

static void ShowFrame(void) {

    PDScreenBufferSwap(0);
    EnsurePaletteUp();
    ServiceGame();
    gJoin_frame++;
}

// Input

static const char* const gOK_keys[] = { "", "SPACE", "ENTER" };

static void ReadSources(void) {
    const tDevice* d;
    unsigned down;
    int i, half, n = 0;

    // a device that is pulled out leaves its place in the list, so the numbers do not change under a pressed key
    for (i = 0; i < Devices_Count(); i++) {
        d = Devices_At(i);
        for (half = d->kind == eDevice_keyboard ? eKeys_left : eKeys_all; half <= (d->kind == eDevice_keyboard ? eKeys_right : eKeys_all) && n < COUNT_OF(gSources); half++, n++) {
            down = d->connected ? SeatInput_MenuButtons(d->id, half) : 0;
            if (gSources[n].device != d->id || gSources[n].half != half) {
                gSources[n].device = d->id;
                gSources[n].half = half;
                gSources[n].down = d->by_key ? 0 : down | ~0u; // new: what is pressed now does not count, or it would not be there without
            }
            // the low half: down now. The high half: pressed in this frame
            {
                unsigned before = gSources[n].down & 0xffff;
                unsigned pressed = down & ~before;

                if (gJoin_frame == 0) {
                    pressed = 0;
                }
                if (pressed) {
                    gSources[n].repeat = PDGetTotalTime() + 400;
                } else if ((down & (eMenu_up | eMenu_down | eMenu_left | eMenu_right)) && PDGetTotalTime() >= gSources[n].repeat && gJoin_frame > 0) {
                    pressed = down & (eMenu_up | eMenu_down | eMenu_left | eMenu_right);
                    gSources[n].repeat = PDGetTotalTime() + 120;
                }
                gSources[n].down = down | pressed << 16;
            }
        }
    }
    for (; n < COUNT_OF(gSources); n++) {
        gSources[n].device = 0;
        gSources[n].down = 0;
    }
}

static unsigned Pressed(int pSource) {

    return gSources[pSource].down >> 16;
}

static int PlayerOf(int pDevice, int pHalf) {
    int i;

    for (i = 0; i < MAX_SEATS; i++) {
        if (gJoin[i].device != 0 && gJoin[i].device == pDevice && (gJoin[i].keys == eKeys_all || gJoin[i].keys == pHalf)) {
            return i;
        }
    }
    return -1;
}

static void DeviceName(const tJoin_player* pPlayer, char* pText, size_t pSize) {
    const tDevice* d = Devices_Get(pPlayer->device);
    int number = 0;
    int same = 0;
    int i;

    if (d == NULL) {
        snprintf(pText, pSize, "NO DEVICE");
        return;
    }
    for (i = 0; i < Devices_Count(); i++) {
        if (Devices_At(i)->kind == d->kind && Devices_At(i)->connected) {
            same++;
            if (Devices_At(i)->id <= d->id) {
                number++;
            }
        }
    }
    snprintf(pText, pSize, "%s", d->kind == eDevice_gamepad ? "CONTROLLER" : "KEYBOARD");
    if (same > 1) {
        snprintf(pText + strlen(pText), pSize - strlen(pText), " %d", number);
    }
    if (pPlayer->keys != eKeys_all) {
        snprintf(pText + strlen(pText), pSize - strlen(pText), "%s", pPlayer->keys == eKeys_left ? ", LEFT HALF" : ", RIGHT HALF");
    }
}

static const char* OKKey(const tJoin_player* pPlayer) {
    const tDevice* d = Devices_Get(pPlayer->device);

    return d != NULL && d->kind == eDevice_gamepad ? "A" : gOK_keys[pPlayer->keys == eKeys_all ? pPlayer->home : pPlayer->keys];
}

static void Signal(tJoin_player* pPlayer) {

    pPlayer->flash = PDGetTotalTime();
    Devices_Vibrate(pPlayer->device, 0.4f, 0.4f, 120);
}

static void Leave(int pIndex) {
    int i;

    for (i = 0; i < MAX_SEATS; i++) { // the other half of the keyboard is free again
        if (i != pIndex && gJoin[i].device == gJoin[pIndex].device && gJoin[i].keys != eKeys_all) {
            gJoin[i].home = gJoin[i].keys;
            gJoin[i].keys = eKeys_all;
        }
    }
    gJoin[pIndex].device = 0;
    gJoin[pIndex].ready = 0;
}

// 1 if a device was pulled out whose player was here
static int CheckDevices(void) {
    const tDevice* d;
    int i, gone = 0;

    for (i = 0; i < MAX_SEATS; i++) {
        d = Devices_Get(gJoin[i].device);
        if (gJoin[i].device != 0 && (d == NULL || !d->connected)) {
            Leave(i);
            gone = 1;
        }
    }
    return gone;
}

static int JoinWith(int pDevice, int pHalf) {
    int whole = pHalf != eKeys_all; // a free keyboard is given out as a whole
    int i;

    for (i = 0; i < MAX_SEATS; i++) {
        if (gJoin[i].device == pDevice) {
            whole = 0;
            if (gJoin[i].keys == eKeys_all) {
                gJoin[i].keys = gJoin[i].home;
            }
        }
    }
    for (i = 0; i < MAX_SEATS; i++) {
        if (gJoin[i].device == 0) {
            gJoin[i].device = pDevice;
            gJoin[i].keys = whole ? eKeys_all : pHalf;
            gJoin[i].home = pHalf;
            gJoin[i].ready = 0;
            Signal(&gJoin[i]);
            return 1;
        }
    }
    return 0;
}

static int FirstPlayer(void) {
    int i;

    for (i = 0; i < MAX_SEATS && gJoin[i].device == 0; i++) {
    }
    return i;
}

static int CountPlayers(int* pReady) {
    int i, n = 0;

    *pReady = 0;
    for (i = 0; i < MAX_SEATS; i++) {
        if (gJoin[i].device != 0) {
            n++;
            *pReady += gJoin[i].ready;
        }
    }
    return n;
}

static const char* NameChoice(int pIndex) {
    static char name[16];

    if (pIndex < MAX_SEATS) {
        sprintf(name, "PLAYER %d", pIndex + 1);
        return name;
    }
    return gOpponents[pIndex - MAX_SEATS].abbrev_name;
}

// The next name nobody has: PLAYER 1 to 4, and the drivers of the game
static void ChangeName(int pIndex, int pStep) {
    tJoin_player* p = &gJoin[pIndex];
    int count = MAX_SEATS + gNumber_of_racers;
    int at = pStep > 0 ? -1 : count;
    int i, k, taken;

    for (i = 0; i < count; i++) {
        if (strncmp(NameChoice(i), p->name, 12) == 0) {
            at = i;
        }
    }
    for (i = 0; i < count; i++) {
        at = (at + pStep + count) % count;
        taken = NameChoice(at)[0] == '\0';
        for (k = 0; k < MAX_SEATS; k++) {
            taken |= k != pIndex && strncmp(NameChoice(at), gJoin[k].name, 12) == 0;
        }
        if (!taken) {
            snprintf(p->name, sizeof(p->name), "%.12s", NameChoice(at));
            return;
        }
    }
}

// Places change with everything that belongs to the player
static void SwapPlaces(int pIndex, int pStep) {
    int other = (pIndex + pStep + MAX_SEATS) % MAX_SEATS;
    tJoin_player p = gJoin[pIndex];

    gJoin[pIndex] = gJoin[other];
    gJoin[other] = p;
}

// The boxes are the places in the race from here on
static void CloseGaps(void) {
    int i, n;

    for (n = 0; n < MAX_SEATS - 1; n++) {
        for (i = MAX_SEATS - 2; i >= n; i--) {
            if (gJoin[i].device == 0 && gJoin[i + 1].device != 0) {
                SwapPlaces(i, 1);
            }
        }
    }
}

static void BoxPlace(int pIndex, int* pX, int* pY) {

    *pX = INSIDE_LEFT + (pIndex & 1) * (BOX_WIDTH + 2);
    *pY = INSIDE_TOP + 1 + (pIndex >> 1) * (BOX_HEIGHT + 1);
}

static void DrawBox(int pIndex) {
    const tJoin_player* p = &gJoin[pIndex];
    int colour = Split_PlayersColour(pIndex, gCurrent_palette);
    int x, y;
    char s[64];

    BoxPlace(pIndex, &x, &y);
    if (p->device == 0) {
        Frame(x + 2, y + 1, x + BOX_WIDTH - 2, y + BOX_HEIGHT - 1, GREY);
        Centred(x, x + BOX_WIDTH, y + 16, GREY, "PRESS TO JOIN:");
        Centred(x, x + BOX_WIDTH, y + 28, GREY, "A ON A CONTROLLER");
        Centred(x, x + BOX_WIDTH, y + 40, GREY, "SPACE OR ENTER");
        return;
    }
    Frame(x + 2, y + 1, x + BOX_WIDTH - 2, y + BOX_HEIGHT - 1, colour);
    if (p->ready || PDGetTotalTime() - p->flash < 250) {
        Frame(x + 3, y + 2, x + BOX_WIDTH - 3, y + BOX_HEIGHT - 2, colour);
    }
    BrPixelmapRectangleFill(gBack_screen, x + 6, y + 6, 11, 11, colour);
    sprintf(s, "%d", pIndex + 1);
    TransBrPixelmapText(gBack_screen, x + 6 + (11 - TextWidth(s)) / 2, y + 8, 0, gFont_7, s);
    Text(x + 21, y + 8, WHITE, p->name);
}

// 1 = go on, 0 = back
static int PlayersScreen(void) {
    static const char* const directions[] = { "AUTOMATIC", "SIDE BY SIDE", "ONE ABOVE THE OTHER" };
    unsigned pressed;
    char s[96];
    int i, n, x, y, seat, players, ready, result = -1;

    for (i = 0; i < MAX_SEATS; i++) {
        gJoin[i].ready = 0;
    }
    Keyboards_Separate(); // if that is possible
    OpenScreen();
    while (result < 0) {
        CheckDevices();
        ReadSources();
        for (n = 0; n < COUNT_OF(gSources) && result < 0; n++) {
            pressed = Pressed(n);
            if (pressed == 0) {
                continue;
            }
            seat = PlayerOf(gSources[n].device, gSources[n].half);
            if (pressed & eMenu_escape) {
                DRS3StartSound(gEffects_outlet, 3005);
                result = 0;
            } else if ((pressed & eMenu_ok) && (seat < 0 || (gJoin[seat].keys == eKeys_all && gJoin[seat].home != gSources[n].half))) {
                DRS3StartSound(gEffects_outlet, JoinWith(gSources[n].device, gSources[n].half) ? 3004 : 3100);
            } else if ((pressed & eMenu_back) && (seat < 0 || (seat == FirstPlayer() && !gJoin[seat].ready))) {
                DRS3StartSound(gEffects_outlet, 3005);
                result = 0;
            } else if (seat < 0) {
                continue;
            } else if (pressed & eMenu_ok) {
                gJoin[seat].ready = !gJoin[seat].ready;
                Signal(&gJoin[seat]);
                DRS3StartSound(gEffects_outlet, 3004);
            } else if (pressed & eMenu_back) {
                DRS3StartSound(gEffects_outlet, 3005);
                if (gJoin[seat].ready) {
                    gJoin[seat].ready = 0;
                } else {
                    Leave(seat);
                }
            } else if (pressed & eMenu_other) {
                harness_game_config.split_direction = (harness_game_config.split_direction + 1) % 3;
                DRS3StartSound(gEffects_outlet, 3000);
            } else if (!gJoin[seat].ready) {
                DRS3StartSound(gEffects_outlet, 3000);
                if (pressed & (eMenu_up | eMenu_down)) {
                    ChangeName(seat, pressed & eMenu_down ? 1 : -1);
                } else {
                    SwapPlaces(seat, pressed & eMenu_right ? 1 : -1);
                }
            }
        }
        DrawBackground("WHO PLAYS?");
        for (i = 0; i < MAX_SEATS; i++) {
            DrawBox(i);
            if (gJoin[i].device != 0) {
                BoxPlace(i, &x, &y);
                DeviceName(&gJoin[i], s, sizeof(s));
                Text(x + 7, y + 23, GREY, s);
                if (gJoin[i].ready) {
                    Text(x + 7, y + 53, GREEN, "READY");
                } else {
                    sprintf(s, "%s WHEN READY", OKKey(&gJoin[i]));
                    Text(x + 7, y + 53, WHITE, s);
                }
            }
        }
        players = CountPlayers(&ready);
        if (players == 2) {
            sprintf(s, "X OR TAB: SCREEN %s", directions[harness_game_config.split_direction]);
        } else {
            strcpy(s, players < 2 ? "AT LEAST TWO PLAYERS" : "ON WE GO WHEN ALL ARE READY");
        }
        DrawHelp("UP, DOWN: NAME   LEFT, RIGHT: PLACE   B: BACK", s);
        ShowFrame();
        if (gProgram_state.prog_status == eProg_quit) {
            result = 0;
        }
        if (players >= 2 && ready == players) {
            result = 1;
        }
    }
    CloseScreen();
    FadePaletteDown();
    SavePlayers();
    if (result == 0) { // gone back: who comes here again starts afresh, maybe with another device
        for (i = 0; i < MAX_SEATS; i++) {
            gJoin[i].device = 0;
        }
        return 0;
    }
    CloseGaps();
    return result;
}

// Cars. The pictures are the original's little films of a car being stolen

static int CarFree(int pCar) {
    int i;

    if (gCar_details[pCar].ownership != eCar_owner_none) {
        return 0;
    }
    for (i = 0; i < MAX_SEATS; i++) {
        if (gJoin[i].device != 0 && gJoin[i].car == pCar) {
            return 0;
        }
    }
    return 1;
}

static void ChangeOwnCar(tJoin_player* pPlayer, int pStep) {
    int car = pPlayer->car;
    int i;

    for (i = 0; i < gNumber_of_racers; i++) {
        car = (car + pStep + gNumber_of_racers) % gNumber_of_racers;
        if (CarFree(car)) {
            pPlayer->car = car;
            return;
        }
    }
}

static void StopPicture(int pIndex) {

    if (gPictures[pIndex].picture != NULL) {
        EndFlic(&gPictures[pIndex].flic);
        if (gPictures[pIndex].car >= 0) {
            MAMSUnlock((void**)&gOpponents[gPictures[pIndex].car].stolen_car_image_data);
        }
        gPictures[pIndex].car = -1;
    }
}

static void StartPicture(int pIndex) {
    tOpponent* o = &gOpponents[gPictures[pIndex].car];

    StartFlic(o->stolen_car_flic_name, pIndex, &gPictures[pIndex].flic, o->stolen_car_image_data_length, (tS8*)o->stolen_car_image_data, gPictures[pIndex].picture, 0, 0, 0);
}

static void NextPicture(int pIndex) {

    gPictures[pIndex].last_frame = PDGetTotalTime();
    if (PlayNextFlicFrame2(&gPictures[pIndex].flic, 1)) {
        EndFlic(&gPictures[pIndex].flic);
        StartPicture(pIndex);
    }
}

// The film has its own colours: what each is in those of the screen
static void MatchColours(int pIndex) {
    const tU8* data = gOpponents[gPictures[pIndex].car].stolen_car_image_data;
    const tU8* chunk = data + 128 + 16; // after the head of the file and that of the first frame
    const tU8* rgb;
    int chunks = data[128 + 6] | data[128 + 7] << 8;
    int shift, packets, colour, count;

    for (colour = 0; colour < 256; colour++) {
        gPictures[pIndex].colours[colour] = (tU8)colour;
    }
    for (; chunks > 0; chunks--) {
        if (chunk[4] == 4 || chunk[4] == 11) { // 0 to 255, or 0 to 63
            shift = chunk[4] == 11 ? 2 : 0;
            packets = chunk[6] | chunk[7] << 8;
            rgb = chunk + 8;
            for (colour = 0; packets > 0; packets--) {
                colour += rgb[0];
                count = rgb[1] != 0 ? rgb[1] : 256;
                for (rgb += 2; count > 0; count--, colour++, rgb += 3) {
                    if (colour < 256) {
                        gPictures[pIndex].colours[colour] = (tU8)Split_NearestColour(rgb[0] << shift, rgb[1] << shift, rgb[2] << shift, gCurrent_palette);
                    }
                }
            }
            return;
        }
        chunk += chunk[0] | chunk[1] << 8 | chunk[2] << 16;
    }
}

static void DrawCarPicture(int pIndex) {
    const tFlic_descriptor* f = &gPictures[pIndex].flic;
    const br_pixelmap* from;
    int car = gJoin[pIndex].car;
    int from_disk = FlicsPlayedFromDisk();
    int x, y, px, py, width, height, step;

    if (gPictures[pIndex].picture == NULL) {
        gPictures[pIndex].picture = BrPixelmapAllocate(BR_PMT_INDEX_8, PICTURE_WIDTH, PICTURE_HEIGHT, NULL, 0);
        gPictures[pIndex].car = -1;
    }
    DontLetFlicFuckWithPalettes();
    TurnFlicTransparencyOff();
    PlayFlicsFromMemory();
    if (gPictures[pIndex].car != car) {
        StopPicture(pIndex);
        BrPixelmapFill(gPictures[pIndex].picture, 0);
        if (gOpponents[car].stolen_car_image_data == NULL) {
            LoadFlicData(gOpponents[car].stolen_car_flic_name, &gOpponents[car].stolen_car_image_data, &gOpponents[car].stolen_car_image_data_length);
        } else {
            MAMSLock((void**)&gOpponents[car].stolen_car_image_data);
        }
        gPictures[pIndex].car = car;
        if (gOpponents[car].stolen_car_image_data != NULL) {
            MatchColours(pIndex);
            StartPicture(pIndex);
            NextPicture(pIndex);
        }
    } else if (gOpponents[car].stolen_car_image_data != NULL && PDGetTotalTime() - gPictures[pIndex].last_frame >= f->frame_period) {
        NextPicture(pIndex);
    }
    if (from_disk) {
        PlayFlicsFromDisk();
    }
    LetFlicFuckWithPalettes();
    // the original's picture has more room: every second point is enough here
    BoxPlace(pIndex, &x, &y);
    step = f->width > BOX_WIDTH - 8 || f->height > BOX_HEIGHT - 6 ? 2 : 1;
    width = f->width / step < BOX_WIDTH - 8 ? f->width / step : BOX_WIDTH - 8;
    height = f->height / step < BOX_HEIGHT - 6 ? f->height / step : BOX_HEIGHT - 6;
    x += (BOX_WIDTH - width) / 2 + WsScreenOffsetX();
    y += (BOX_HEIGHT - height) / 2;
    from = gPictures[pIndex].picture;
    for (py = 0; py < height; py++) {
        const tU8* source = (const tU8*)from->pixels + py * step * from->row_bytes;
        tU8* to = (tU8*)gBack_screen->pixels + (y + py) * gBack_screen->row_bytes + x;

        for (px = 0; px < width; px++) {
            to[px] = gPictures[pIndex].colours[source[px * step]];
        }
    }
}

// 1 = everybody has one, 0 = back, -1 = somebody is gone
static int CarsScreen(void) {
    unsigned pressed;
    char s[64];
    int i, n, x, y, seat, players, ready, result = -2;

    for (i = 0; i < MAX_SEATS; i++) {
        gJoin[i].ready = 0;
        if (gJoin[i].car >= 0) { // from the last game: still allowed, and only one of each?
            int car = gJoin[i].car;

            gJoin[i].car = -1;
            if (car < gNumber_of_racers && CarFree(car)) {
                gJoin[i].car = car;
            }
        }
    }
    for (i = 0; i < MAX_SEATS; i++) {
        if (gJoin[i].device != 0 && gJoin[i].car < 0) {
            ChangeOwnCar(&gJoin[i], 1);
            if (gJoin[i].car < 0) {
                return 0; // fewer cars than players
            }
        }
    }
    OpenScreen();
    while (result == -2) {
        ReadSources();
        for (n = 0; n < COUNT_OF(gSources) && result == -2; n++) {
            pressed = Pressed(n);
            if (pressed == 0) {
                continue;
            }
            seat = PlayerOf(gSources[n].device, gSources[n].half);
            if (pressed & eMenu_escape) {
                DRS3StartSound(gEffects_outlet, 3005);
                result = 0;
            } else if (seat < 0) {
                continue;
            } else if (pressed & eMenu_ok) {
                gJoin[seat].ready = 1;
                Signal(&gJoin[seat]);
                DRS3StartSound(gEffects_outlet, 3004);
            } else if (pressed & eMenu_back) {
                DRS3StartSound(gEffects_outlet, 3005);
                if (gJoin[seat].ready) {
                    gJoin[seat].ready = 0;
                } else {
                    result = 0;
                }
            } else if (!gJoin[seat].ready && (pressed & eMenu_other)) {
                DRS3StartSound(gEffects_outlet, 3000);
                for (i = IRandomBetween(1, gNumber_of_racers); i > 0; i--) {
                    ChangeOwnCar(&gJoin[seat], 1);
                }
            } else if (!gJoin[seat].ready && (pressed & (eMenu_up | eMenu_down | eMenu_left | eMenu_right))) {
                DRS3StartSound(gEffects_outlet, 3000);
                ChangeOwnCar(&gJoin[seat], pressed & (eMenu_down | eMenu_right) ? 1 : -1);
            }
        }
        DrawBackground("CHOOSE YOUR CAR");
        for (i = 0; i < MAX_SEATS; i++) {
            if (gJoin[i].device == 0) {
                continue;
            }
            DrawCarPicture(i);
            DrawBox(i);
            BoxPlace(i, &x, &y);
            if (gJoin[i].ready) {
                strcpy(s, "READY");
            } else {
                sprintf(s, "%s WHEN READY", OKKey(&gJoin[i]));
            }
            Text(x + 7, y + 55, gJoin[i].ready ? GREEN : WHITE, s);
        }
        DrawHelp("LEFT, RIGHT: ANOTHER CAR", "X OR TAB: ANY CAR");
        ShowFrame();
        if (gProgram_state.prog_status == eProg_quit) {
            result = 0;
        }
        players = CountPlayers(&ready);
        if (ready == players) {
            result = 1;
        }
        if (CheckDevices()) {
            result = -1;
        }
    }
    for (i = 0; i < MAX_SEATS; i++) {
        StopPicture(i);
        if (gPictures[i].picture != NULL) {
            BrPixelmapFree(gPictures[i].picture);
            gPictures[i].picture = NULL;
        }
    }
    CloseScreen();
    FadePaletteDown();
    return result;
}

// The first question, in the original's own way of asking

#define KINDS 3
#define KIND_HEIGHT 44
#define KIND_AREA(i)                                                                                                                  \
    {                                                                                                                                 \
        { INSIDE_LEFT, 2 * INSIDE_LEFT }, { INSIDE_TOP + 1 + (i) * (KIND_HEIGHT + 1), (INSIDE_TOP + 1 + (i) * (KIND_HEIGHT + 1)) * 12 / 5 }, \
            { INSIDE_RIGHT, 2 * INSIDE_RIGHT }, { INSIDE_TOP + (i + 1) * (KIND_HEIGHT + 1) - 1, (INSIDE_TOP + (i + 1) * (KIND_HEIGHT + 1) - 1) * 12 / 5 }, i, 0, 0, NULL \
    }

static void DrawKind(int pCurrent_choice, int pCurrent_mode) {
    static const char* const lines[KINDS][2] = {
        { "SPLIT SCREEN", "2 TO 4 PLAYERS AT THIS COMPUTER" },
        { "NETWORK", "YOU, AND PLAYERS AT OTHER COMPUTERS" },
        { "SPLIT SCREEN AND NETWORK", "2 TO 4 PLAYERS HERE, AND OTHERS AT OTHER COMPUTERS" },
    };
    int i, y;

    DrawBackground("GAME WITH OTHERS");
    for (i = 0; i < KINDS; i++) {
        y = INSIDE_TOP + 1 + i * (KIND_HEIGHT + 1);
        Frame(INSIDE_LEFT + 2, y + 1, INSIDE_RIGHT - 2, y + KIND_HEIGHT - 1, i == pCurrent_choice ? Split_PlayersColour(0, gCurrent_palette) : GREY);
        if (i == pCurrent_choice) {
            Frame(INSIDE_LEFT + 3, y + 2, INSIDE_RIGHT - 3, y + KIND_HEIGHT - 2, Split_PlayersColour(0, gCurrent_palette));
        }
        Centred(INSIDE_LEFT, INSIDE_RIGHT, y + 12, i == pCurrent_choice ? WHITE : GREY, lines[i][0]);
        Centred(INSIDE_LEFT, INSIDE_RIGHT, y + 26, GREY, lines[i][1]);
    }
    DrawHelp("", "");
}

static int KindScreen(void) {
    static tFlicette none[1] = { { -1, { 0, 0 }, { 0, 0 } } };
    static tMouse_area mouse_areas[KINDS] = { KIND_AREA(0), KIND_AREA(1), KIND_AREA(2) };
    static tInterface_spec spec = {
        0, BACKGROUND_FLIC, 0, -1, -1, -1, -1,
        { -1, 0 }, { -1, 0 }, { 0, 0 }, { KINDS - 1, 0 }, { NULL, NULL },
        { -1, 0 }, { 1, 0 }, { 0, 0 }, { KINDS - 1, 0 }, { NULL, NULL },
        { -1, 0 }, { -1, 0 }, { 0, 0 }, { KINDS - 1, 0 }, { NULL, NULL },
        { -1, 0 }, { 1, 0 }, { 0, 0 }, { KINDS - 1, 0 }, { NULL, NULL },
        { 1, 1 }, { NULL, NULL }, { 1, 1 }, { NULL, NULL },
        NULL, DrawKind, 0, NULL, NULL, NULL, 0, { 0, 0 },
        NULL, KINDS, 1,
        0, none, none, none,
        COUNT_OF(mouse_areas), mouse_areas, 0, NULL
    };
    static int last;
    int result;

    FadePaletteDown(); // the frame has other colours than the main menu
    result = DoInterfaceScreen(&spec, 0, last);

    if (result < KINDS) {
        last = result;
    }
    gJoin_shared = result == 2;
    return result == 0 ? eJoin_started : result == 1 || result == 2 ? eJoin_network : eJoin_cancelled;
}

// Several players here, and others at other computers. The original's network menus do the rest; they ask here for what belongs to the players

int JoinScreen_Shared(void) {

    return gJoin_shared;
}

int JoinScreen_ChooseCars(tNet_game_options* pOptions, int pHost) {
    int i;

    SeatInput_MenuDevice(0);
    if (pOptions->random_car_choice) {
        for (i = 0; i < MAX_SEATS; i++) {
            gJoin[i].car = -1; // the host picks one for each
            if (pHost && gJoin[i].device != 0) {
                gJoin[i].car = PickARandomCar();
                gCar_details[gJoin[i].car].ownership = eCar_owner_someone;
            }
        }
        return 1;
    }
    SuspendPendingFlic(); // the end of the list of games would play in the next screen, with its own colours
    FadePaletteDown();
    if (CarsScreen() != 1) {
        return 0;
    }
    for (i = 0; pHost && i < MAX_SEATS; i++) {
        if (gJoin[i].device != 0) {
            gCar_details[gJoin[i].car].ownership = eCar_owner_someone;
        }
    }
    return 1;
}

int JoinScreen_FirstCar(void) {

    return gJoin[0].car;
}

char* JoinScreen_FirstName(void) {

    return gJoin[0].name;
}

int JoinScreen_SeatAll(void) {
    char names[MAX_SEATS][32];
    int cars[MAX_SEATS];
    int count = 0;
    int i;

    for (i = 0; i < MAX_SEATS; i++) { // without gaps, see PlayersScreen
        if (gJoin[i].device != 0) {
            strcpy(names[count], gJoin[i].name);
            cars[count++] = gJoin[i].car;
        }
    }
    if (!Session_SeatPlayers(count, cars)) {
        return 0;
    }
    Session_NamePlayers(names);
    return 1;
}

void JoinScreen_AllSeated(void) {
    int i;

    for (i = 0; i < gSeat_count; i++) {
        SeatInput_Release(i);
    }
    for (i = 0; i < gSeat_count; i++) {
        SeatInput_Give(i, gJoin[i].device, gJoin[i].keys);
        if (Session_PlayerOfSeat(i) >= 0) {
            SEAT_VALUE(int, i, gProgram_state.current_car_index) = gNet_players[Session_PlayerOfSeat(i)].car_index;
        }
    }
}

int JoinScreen_NetworkPending(void) {

    return gJoin_network_pending;
}

int JoinScreen_StartGame(tNet_game_type pType, tNet_game_options* pOptions, int pRace, int pCount, const int* pCars, char (*pNames)[32], int pOnline) {
    int i;

    gNet_link = pOnline ? &gLink_network : &gLink_nothing;
    if (NetInitialise()) {
        gNet_link = &gLink_network;
        return 0;
    }
    gSynch_race_start = 0;
    gPending_race = -1;
    gCurrent_race.number_of_racers = 0;
    AboutToLoadFirstCar();
    gProgram_state.frank_or_anniness = eFrankie;
    LoadRaces(gRace_list, &gNumber_of_races, pType);
    if (gCar_details == NULL) {
        gCar_details = BrMemCalloc(gNumber_of_racers, sizeof(tCar_detail_info), kMem_net_car_spec);
    }
    SetNetAvailability(pOptions);
    for (i = 0; i < pCount; i++) {
        gCar_details[pCars[i]].ownership = eCar_owner_someone;
    }
    StartLoadingScreen();
    InitNetStorageSpace();
    if (!Session_SeatPlayers(pCount, pCars)) {
        DisposeNetStorageSpace();
        ReenableNetService();
        return 0;
    }
    if (pNames != NULL) {
        Session_NamePlayers(pNames);
    }
    if (NetHostGame(pType, pOptions, pRace, gProgram_state.player_name[0], pCars[0]) == NULL) {
        if (pOnline) {
            Net_SayWhyNot();
        }
        Session_Ended();
        DisposeNetStorageSpace();
        ReenableNetService();
        return 0;
    }
    SetUpOtherNetThings(gCurrent_net_game);
    ReenableNetService();
    return 1;
}

int JoinScreen_JoinGame(const char* pAddress, int pCount, char (*pNames)[32]) {
    static const int any_car[MAX_SEATS] = { -1, -1, -1, -1 };
    tNet_game_details found;
    tNet_game_details* game;
    tU32 start;
    int here = 0;
    int i;

    gNet_link = &gLink_network;
    if (NetInitialise()) {
        return 0;
    }
    gSynch_race_start = 0;
    gPending_race = -1;
    gCurrent_race.number_of_racers = 0;
    AboutToLoadFirstCar();
    gProgram_state.frank_or_anniness = eFrankie;
    if (gCar_details == NULL) {
        gCar_details = BrMemCalloc(gNumber_of_racers, sizeof(tCar_detail_info), kMem_net_car_spec);
    }
    NetOnline_SearchOnly(pAddress);
    gNet_link->search(1);
    start = PDGetTotalTime();
    while (!(here = gNet_link->found(&found)) && !NetOnline_Failed() && PDGetTotalTime() - start < 15000) {
        gHarness_platform.Sleep(10);
    }
    gNet_link->search(0);
    NetOnline_SearchOnly("");
    if (!here) {
        Net_SayWhyNot();
        gNet_link->close();
        return 0;
    }
    game = NetAllocatePIDGameDetails();
    *game = found;
    StartLoadingScreen();
    InitNetStorageSpace();
    if (!Session_SeatPlayers(pCount, any_car)) {
        DisposeNetStorageSpace();
        return 0;
    }
    if (pNames != NULL) {
        Session_NamePlayers(pNames);
    }
    if (NetJoinGame(game, gProgram_state.player_name[0], -1) != 0) {
        Net_SayWhyNot();
        gNet_mode = eNet_mode_none;
        Session_Ended();
        DisposeNetStorageSpace();
        gNet_link->leave(game);
        NetDisposeGameDetails(game);
        gCurrent_net_game = NULL;
        ReenableNetService();
        return 0;
    }
    for (i = 0; i < gSeat_count; i++) {
        if (Session_PlayerOfSeat(i) >= 0) {
            SEAT_VALUE(int, i, gProgram_state.current_car_index) = gNet_players[Session_PlayerOfSeat(i)].car_index;
        }
    }
    LoadRaces(gRace_list, &gNumber_of_races, gCurrent_net_game->type);
    SetUpOtherNetThings(game);
    ReenableNetService();
    return 1;
}

static int StartChosen(void) {
    int i;

    if (!JoinScreen_StartGame(gJoin_game.type, &gJoin_game.options, gJoin_game.race, gJoin_game.count, gJoin_game.cars, gJoin_game.names, 0)) {
        return 0;
    }
    for (i = 0; i < gJoin_game.count; i++) {
        SeatInput_Release(i);
    }
    for (i = 0; i < gJoin_game.count; i++) {
        SeatInput_Give(i, gJoin_game.device[i], gJoin_game.keys[i]);
    }
    return 1;
}

static int SetUpGame(int pSame_players);

int JoinScreen_StartPending(void) {
    int i;

    if (gJoin_again) {
        gJoin_again = 0;
        return SetUpGame(1) == eJoin_started && StartChosen();
    }
    if (!gJoin_game.pending) {
        return 0;
    }
    gJoin_game.pending = 0;
    if (!StartChosen()) {
        return 0;
    }
    for (i = 0; gJoin_game.carry && i < gJoin_game.count; i++) {
        gNet_players[i].games_score = gJoin_game.points[i];
        gNet_players[i].won = gJoin_game.won[i];
        gNet_players[i].played = gJoin_game.played[i];
    }
    gJoin_game.carry = 0;
    return 1;
}

static int SetUpGame(int pSame_players) {
    int i, first, result;

    LoadPlayers();
    for (;;) {
        if (pSame_players && !CheckDevices() && CountPlayers(&i) >= 2) {
            LOG_INFO("another game with the same %d players", CountPlayers(&i));
        } else if (!PlayersScreen()) {
            return eJoin_cancelled;
        }
        pSame_players = 0;
        for (first = 0; gJoin[first].device == 0;) {
            first++;
        }
        for (;;) {
            // player 1 chooses: in menus only one controller works, and any keyboard
            SeatInput_MenuDevice(gJoin[first].device);
            ReadNetGameChoices(&gJoin_game.type, &gJoin_game.options, &gJoin_game.race);
            LoadRaces(gRace_list, &gNumber_of_races, gJoin_game.type);
            gJoin_game.race = PickNetRace(-1, gJoin_game.options.race_sequence_type);
            result = NetGameChoices(&gJoin_game.type, &gJoin_game.options, &gJoin_game.race);
            SeatInput_MenuDevice(0);
            FadePaletteDown();
            if (!result) {
                break; // back to the players
            }
            gJoin_game.options.random_car_choice = 0; // everybody chooses, and keeps the car for the next races
            if (gCar_details == NULL) {
                gCar_details = BrMemCalloc(gNumber_of_racers, sizeof(tCar_detail_info), kMem_net_car_spec);
            }
            SetNetAvailability(&gJoin_game.options);
            result = CarsScreen();
            if (result != 0) {
                break;
            }
            result = 0;
            if (gProgram_state.prog_status == eProg_quit) {
                return eJoin_cancelled;
            }
        }
        if (result == 1) {
            break;
        }
        if (gProgram_state.prog_status == eProg_quit) {
            return eJoin_cancelled;
        }
    }
    gJoin_game.count = 0;
    for (i = 0; i < MAX_SEATS; i++) {
        if (gJoin[i].device != 0) {
            strcpy(gJoin_game.names[gJoin_game.count], gJoin[i].name);
            gJoin_game.device[gJoin_game.count] = gJoin[i].device;
            gJoin_game.keys[gJoin_game.count] = gJoin[i].keys;
            gJoin_game.cars[gJoin_game.count] = gJoin[i].car;
            gJoin_game.count++;
        }
    }
    return eJoin_started;
}

void JoinScreen_RacePlayed(int pRace) {

    gJoin_played = pRace;
}

enum { eEnd_next, eEnd_same, eEnd_other_game, eEnd_leave, eEnd_count };

// The players by their points, the best first
static void SortPlayers(int* pOrder) {
    int i, k, p;

    for (i = 0; i < gNumber_of_net_players; i++) {
        p = i;
        for (k = i; k > 0 && gNet_players[pOrder[k - 1]].games_score < gNet_players[p].games_score; k--) {
            pOrder[k] = pOrder[k - 1];
        }
        pOrder[k] = p;
    }
}

static void RightText(int pRight, int pY, int pColour, const char* pText) {

    Text(pRight - TextWidth(pText), pY, pColour, pText);
}

static void DrawTable(const int* pOrder) {
    const tNet_game_player_info* p;
    char s[64];
    int i, y, colour, seat;

    y = INSIDE_TOP + 8;
    Text(INSIDE_LEFT + 22, y, GREY, "PLAYER");
    RightText(INSIDE_LEFT + 152, y, GREY, "THIS RACE");
    RightText(INSIDE_LEFT + 196, y, GREY, "POINTS");
    RightText(INSIDE_LEFT + 242, y, GREY, "WON");
    for (i = 0; i < gNumber_of_net_players; i++) {
        p = &gNet_players[pOrder[i]];
        seat = Session_SeatOfPlayer(pOrder[i]);
        colour = seat < 0 ? GREY : Split_PlayersColour(seat, gCurrent_palette);
        y = INSIDE_TOP + 20 + i * 13;
        BrPixelmapRectangleFill(gBack_screen, INSIDE_LEFT + 7, y - 2, 11, 11, colour);
        sprintf(s, "%d", seat + 1);
        TransBrPixelmapText(gBack_screen, INSIDE_LEFT + 7 + (11 - TextWidth(s)) / 2, y, 0, gFont_7, s);
        snprintf(s, sizeof(s), "%.12s", p->player_name);
        Text(INSIDE_LEFT + 22, y, pOrder[i] == Net_RaceWinner() || Net_RaceWinner() == eRace_everybody_won ? GREEN : WHITE, s);
        if (Seat_IsGone(seat)) {
            RightText(INSIDE_LEFT + 152, y, GREY, "LEFT");
        } else {
            sprintf(s, "+%d", Net_RacePoints(pOrder[i]));
            RightText(INSIDE_LEFT + 152, y, WHITE, s);
        }
        sprintf(s, "%d", p->games_score);
        RightText(INSIDE_LEFT + 196, y, WHITE, s);
        sprintf(s, "%d OF %d", p->won, p->played);
        RightText(INSIDE_LEFT + 242, y, WHITE, s);
    }
}

static void DrawEndChoices(int pFirst, int pChoice, int pNext) {
    char s[eEnd_count][64];
    int i, y;

    snprintf(s[eEnd_next], sizeof(s[0]), "NEXT TRACK: %s", gRace_list[pNext].name);
    snprintf(s[eEnd_same], sizeof(s[0]), "AGAIN: %s", gRace_list[gJoin_played].name);
    strcpy(s[eEnd_other_game], "OTHER GAME OR CARS");
    strcpy(s[eEnd_leave], "MAIN MENU");
    for (i = pFirst; i < eEnd_count; i++) {
        y = INSIDE_TOP + 80 + i * 13;
        while (TextWidth(s[i]) > INSIDE_RIGHT - INSIDE_LEFT - 34) {
            s[i][strlen(s[i]) - 1] = '\0';
        }
        if (i == pChoice) {
            Frame(INSIDE_LEFT + 6, y - 3, INSIDE_RIGHT - 6, y + 10, GREEN);
        }
        Text(INSIDE_LEFT + 22, y, i == pChoice ? WHITE : GREY, s[i]);
    }
}

// Those who have left are no longer among the players
static void ForgetGone(void) {
    int i;

    for (i = 0; i < gSeat_count; i++) {
        if (Seat_IsGone(i) && gJoin[i].device != 0) {
            Leave(i);
        }
    }
    CloseGaps();
}

// The next race without them is a new game of the same kind
static void GoOnWithoutGone(void) {
    const tNet_game_player_info* p;
    int i, n = 0;

    gJoin_game.type = gCurrent_net_game->type;
    gJoin_game.options = gCurrent_net_game->options;
    gJoin_game.race = gProgram_state.current_race_index;
    for (i = 0; i < gSeat_count; i++) {
        if (Seat_IsGone(i)) {
            continue;
        }
        p = &gNet_players[Session_PlayerOfSeat(i)];
        snprintf(gJoin_game.names[n], sizeof(gJoin_game.names[n]), "%s", p->player_name);
        gJoin_game.keys[n] = eKeys_all;
        gJoin_game.device[n] = SeatInput_Device(i, &gJoin_game.keys[n]);
        gJoin_game.cars[n] = Session_CarOfSeat(i);
        gJoin_game.points[n] = p->games_score;
        gJoin_game.won[n] = p->won;
        gJoin_game.played[n] = p->played;
        n++;
    }
    gJoin_game.count = n;
    gJoin_game.carry = 1;
    gJoin_game.pending = 1;
    gProgram_state.prog_status = eProg_idling;
}

int JoinScreen_EndOfRace(void) {
    int order[COUNT_OF(gNet_players)];
    int winner = Net_RaceWinner();
    int first = Seat_CountHere() < 2 ? eEnd_other_game : eEnd_next; // alone there is no next race
    int choice = first;
    int next = gProgram_state.current_race_index;
    int done = 0;
    unsigned pressed;
    char title[64];
    int n;

    if (gSeat_count < 2 || gNet_mode == eNet_mode_none || Session_IsOnline() || gProgram_state.prog_status != eProg_game_ongoing) {
        return 0;
    }
    if (next < 0 || next >= gNumber_of_races) {
        next = PickNetRace(gJoin_played, gCurrent_net_game->options.race_sequence_type);
    }
    SortPlayers(order);
    if (winner >= 0) {
        snprintf(title, sizeof(title), "%.12s WINS", gNet_players[winner].player_name);
    } else {
        strcpy(title, winner == eRace_everybody_won ? "YOU HAVE WON" : winner == eRace_nobody_won ? GameType_IsTeam() ? "YOU HAVE LOST" : "NOBODY WINS" : "RACE ENDED");
    }
    OpenScreen();
    while (!done) {
        ReadSources();
        for (n = 0; n < COUNT_OF(gSources) && !done; n++) { // everybody can choose
            pressed = Pressed(n);
            if (pressed & eMenu_ok) {
                DRS3StartSound(gEffects_outlet, 3004);
                done = 1;
            } else if (pressed & (eMenu_up | eMenu_down)) {
                DRS3StartSound(gEffects_outlet, 3000);
                choice += pressed & eMenu_down ? 1 : -1;
                choice = choice < first ? eEnd_count - 1 : choice >= eEnd_count ? first : choice;
            } else if ((pressed & (eMenu_left | eMenu_right)) && first == eEnd_next) {
                DRS3StartSound(gEffects_outlet, 3000);
                choice = eEnd_next;
                next = (next + (pressed & eMenu_right ? 1 : gNumber_of_races - 1)) % gNumber_of_races;
            } else if (pressed & (eMenu_back | eMenu_escape)) {
                DRS3StartSound(gEffects_outlet, 3005);
                choice = eEnd_leave;
            }
        }
        DrawBackground(title);
        DrawTable(order);
        DrawEndChoices(first, choice, next);
        DrawHelp(first == eEnd_next ? "UP, DOWN: CHOOSE   LEFT, RIGHT: OTHER TRACK" : "UP, DOWN: CHOOSE", "A, SPACE OR ENTER: GO ON");
        ShowFrame();
        if (gProgram_state.prog_status == eProg_quit) {
            done = 1;
        }
    }
    CloseScreen();
    FadePaletteDown();
    if (gProgram_state.prog_status == eProg_quit) {
        return 1;
    }
    switch (choice) {
    case eEnd_next:
    case eEnd_same:
        gProgram_state.current_race_index = choice == eEnd_next ? next : gJoin_played;
        gCurrent_net_game->start_race = gProgram_state.current_race_index;
        if (Seat_CountHere() < gSeat_count) {
            GoOnWithoutGone();
            ForgetGone();
        }
        break;
    case eEnd_other_game:
        ForgetGone();
        gJoin_again = 1;
        // fallthrough
    default:
        gProgram_state.prog_status = eProg_idling;
        break;
    }
    return 1;
}

// The menu in a race

enum { ePause_go_on, ePause_replay, ePause_options, ePause_leave, ePause_end_race, ePause_main_menu, ePause_quit, ePause_count };

// Who holds Start or Escape. Escape is a key of the whole keyboard, whichever half the player has
int JoinScreen_WhoPaused(int pSeat) {
    int i, seat;

    memset(gSources, 0, sizeof(gSources));
    ReadSources();
    for (i = 0; i < COUNT_OF(gSources); i++) {
        if (gSources[i].device == 0 || !(gSources[i].down & (eMenu_start | eMenu_escape))) {
            continue;
        }
        seat = SeatInput_Owner(gSources[i].device, gSources[i].half);
        if (seat < 0 && gSources[i].half != eKeys_all) {
            seat = SeatInput_Owner(gSources[i].device, gSources[i].half == eKeys_left ? eKeys_right : eKeys_left);
        }
        if (seat >= 0) {
            return seat;
        }
    }
    while (Seat_IsGone(pSeat)) {
        pSeat = (pSeat + 1) % gSeat_count;
    }
    return pSeat;
}

// Only who paused has the menu, and a keyboard nobody plays with. If their controller is lost, everybody
static int MayChoose(int pSource, int pSeat) {
    int owner = SeatInput_Owner(gSources[pSource].device, gSources[pSource].half);
    const tDevice* own = Devices_Get(SeatInput_Device(pSeat, NULL));

    return owner == pSeat || own == NULL || !own->connected
        || (owner < 0 && gSources[pSource].half != eKeys_all);
}

static void DrawPause(int pSeat, int pChoice, int pSure) {
    const char* name = gNet_players[Session_PlayerOfSeat(pSeat)].player_name;
    int colour = Split_PlayersColour(pSeat, gCurrent_palette);
    char s[ePause_count][48];
    char title[48];
    int i, y;

    snprintf(title, sizeof(title), "PAUSED BY %.12s", name);
    strcpy(s[ePause_go_on], "GO ON");
    strcpy(s[ePause_replay], "ACTION REPLAY");
    strcpy(s[ePause_options], "OPTIONS");
    snprintf(s[ePause_leave], sizeof(s[0]), Seat_CountHere() > 2 ? "%.12s LEAVES, THE OTHERS GO ON" : "%.12s GIVES UP", name);
    strcpy(s[ePause_end_race], "END THE RACE");
    strcpy(s[ePause_main_menu], "MAIN MENU");
    strcpy(s[ePause_quit], "QUIT");
    if (pSure) {
        strcat(s[pChoice], ": SURE?");
    }
    DrawBackground(title);
    Frame(INSIDE_LEFT + 2, INSIDE_TOP + 5, INSIDE_RIGHT - 2, INSIDE_BOTTOM - 5, colour);
    Frame(INSIDE_LEFT + 3, INSIDE_TOP + 6, INSIDE_RIGHT - 3, INSIDE_BOTTOM - 6, colour);
    for (i = 0; i < ePause_count; i++) {
        y = INSIDE_TOP + 15 + i * 16;
        if (i == pChoice) {
            Frame(INSIDE_LEFT + 8, y - 5, INSIDE_RIGHT - 8, y + 12, GREEN);
        }
        Text(INSIDE_LEFT + 22, y, i == pChoice ? WHITE : GREY, s[i]);
    }
    DrawHelp(pSure ? "A, SPACE OR ENTER: YES" : "UP, DOWN: CHOOSE   A, SPACE OR ENTER: OK", pSure ? "B: NO" : "B OR START: GO ON");
}

int JoinScreen_Pause(int pSeat) {
    int choice = ePause_go_on;
    int sure = 0;
    int done = 0;
    int result = -1;
    unsigned pressed;
    unsigned held;
    tU32 closed;
    int n;

    PlayFlicsFromDisk();
    OpenScreen();
    LOG_INFO("player %d pauses the race", pSeat + 1);
    while (!done) {
        ReadSources();
        pressed = 0;
        for (n = 0; n < COUNT_OF(gSources); n++) {
            if (gSources[n].device != 0 && MayChoose(n, pSeat)) {
                pressed |= Pressed(n);
            }
        }
        if (pressed & eMenu_start) {
            choice = ePause_go_on;
            done = 1;
        } else if ((pressed & (eMenu_back | eMenu_escape)) && sure) {
            DRS3StartSound(gEffects_outlet, 3005);
            sure = 0;
        } else if (pressed & (eMenu_back | eMenu_escape)) {
            DRS3StartSound(gEffects_outlet, 3005);
            choice = ePause_go_on;
            done = 1;
        } else if (pressed & eMenu_ok) {
            DRS3StartSound(gEffects_outlet, 3004);
            switch (choice) {
            case ePause_options:
                CloseScreen();
                FadePaletteDown();
                SeatInput_MenuDevice(SeatInput_Device(pSeat, NULL));
                LoadSoundOptionsData();
                DoOptions();
                FreeSoundOptionsData();
                SeatInput_MenuDevice(0);
                FadePaletteDown();
                SuspendPendingFlic(); // the film with which the options leave: it would bring its colours
                OpenScreen();
                break;
            case ePause_quit:
                CloseScreen();
                FadePaletteDown();
                SeatInput_MenuDevice(SeatInput_Device(pSeat, NULL));
                if (DoVerifyQuit(0)) {
                    gProgram_state.prog_status = eProg_quit;
                }
                SeatInput_MenuDevice(0);
                FadePaletteDown();
                GoingToInterfaceFromRace(); // the question went back to the race
                OpenScreen();
                break;
            case ePause_go_on:
                done = 1;
                break;
            case ePause_replay:
                done = 1;
                n = Seat_Switch(pSeat);
                ToggleReplay(); // or says why not
                Seat_Switch(n);
                break;
            default:
                done = sure;
                sure = 1;
                break;
            }
        } else if (pressed & (eMenu_up | eMenu_down)) {
            DRS3StartSound(gEffects_outlet, 3000);
            choice = (choice + (pressed & eMenu_down ? 1 : ePause_count - 1)) % ePause_count;
            sure = 0;
        }
        if (gProgram_state.prog_status == eProg_quit) {
            break;
        }
        DrawPause(pSeat, choice, sure && !done);
        ShowFrame();
    }
    // the button that closed the menu must not open it again, nor do something in the race
    closed = PDGetTotalTime();
    do {
        held = 0;
        ServiceGame();
        ReadSources();
        for (n = 0; n < COUNT_OF(gSources); n++) {
            held |= gSources[n].device != 0 && MayChoose(n, pSeat) ? gSources[n].down & (eMenu_ok | eMenu_back | eMenu_escape) : 0;
        }
    } while (held && PDGetTotalTime() - closed < 1500);
    CloseScreen();
    FadePaletteDown();
    if (gProgram_state.prog_status == eProg_quit) {
        return -1;
    }
    switch (choice) {
    case ePause_leave:
        result = pSeat;
        break;
    case ePause_end_race:
        gAbandon_game = 1;
        break;
    case ePause_main_menu:
        gProgram_state.prog_status = eProg_idling;
        break;
    default:
        break;
    }
    return result;
}

int JoinScreen_Do(void) {
    int result;

    if (gJoin_network_pending) { // everybody has said already that they play
        gJoin_network_pending = 0;
        SeatInput_MenuDevice(gJoin[0].device);
        return eJoin_network;
    }
    gJoin_shared = 0;
    for (;;) {
        if (Feature_On(eFeature_network_play)) {
            result = KindScreen();
        } else {
            FadePaletteDown(); // nothing to ask; the frame has other colours than the main menu
            result = eJoin_started;
        }
        if (result != eJoin_started && !gJoin_shared) {
            return result;
        }
        if (harness_game_config.opengl_3dfx_mode) {
            DoErrorInterface(kMiscString_NetworkPlayIsNotAvailable);
            return eJoin_cancelled;
        }
        if (gJoin_shared) {
            LoadPlayers();
            if (PlayersScreen()) {
                if (gProgram_state.racing || gNet_mode != eNet_mode_none) {
                    gJoin_network_pending = 1;
                    return eJoin_later;
                }
                SeatInput_MenuDevice(gJoin[0].device);
                return eJoin_network;
            }
            gJoin_shared = 0;
            if (gProgram_state.prog_status == eProg_quit) {
                return eJoin_cancelled;
            }
            continue;
        }
        if (SetUpGame(0) != eJoin_cancelled) {
            break;
        }
        if (gProgram_state.prog_status == eProg_quit || !Feature_On(eFeature_network_play)) {
            return eJoin_cancelled;
        }
    }
    if (gProgram_state.racing || gNet_mode != eNet_mode_none) {
        gJoin_game.pending = 1;
        gJoin_game.carry = 0;
        return eJoin_later;
    }
    return StartChosen() ? eJoin_started : eJoin_cancelled;
}

#else

int JoinScreen_EndOfRace(void) {
    return 0;
}

void JoinScreen_RacePlayed(int pRace) {
}

int JoinScreen_Pause(int pSeat) {
    return -1;
}

int JoinScreen_WhoPaused(int pSeat) {
    return 0;
}

int JoinScreen_Do(void) {
    return eJoin_network;
}

int JoinScreen_StartPending(void) {
    return 0;
}

#endif
