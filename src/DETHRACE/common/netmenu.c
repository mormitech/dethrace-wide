// dethrace-wide: what we added to the menus for a network game: the list of game types that scrolls, and the line for a game on the internet

#include "netmenu.h"
#include "displays.h"
#include "flicplay.h"
#include "gametype.h"
#include "globvars.h"
#include "grafdata.h"
#include "graphics.h"
#include "harness/config.h"
#include "harness/devices.h"
#include "joinscreen.h"
#include "netonline.h"
#include "network.h"
#include "newgame.h"
#include "seatinput.h"
#include "sound.h"
#include "split.h"
#include <string.h>

#define TYPES_SHOWN 7

#define DOT_SIZE 6

#define ARROW_PLACE 14 // at the right end of the first and the last line, for the mouse

static br_pixelmap* gDots[2][2]; // before a name: off or on, and in the line that is chosen

static void DrawInternetLine(int pX, int pY, int pFont, const char* pText) {

    TransDRPixelmapText(gBack_screen, pX, pY, &gFonts[pFont], (char*)pText, gBack_screen->width);
}

void DrawInternet(int pGames) {
    char s[128];
    const char* address = JoinScreen_InternetAddress();
    int left = gCurrent_graf_data->joinable_games_sel_left;
    int width = gCurrent_graf_data->joinable_games_sel_right - left;

    BrPixelmapRectangleFill(gBack_screen, left, INTERNET_Y, width, 7, 0);
    snprintf(s, sizeof(s), "X, TAB: ADDRESS, PASSWORD%s", harness_game_config.net_password[0] != '\0' ? "    A PASSWORD IS SET" : "");
    DrawInternetLine(gCurrent_graf_data->joinable_games_x_1, INTERNET_Y, kFont_GRYLIT, s);
    if (pGames >= COUNT_OF(gGames_to_join)) {
        return;
    }
    switch (NetOnline_SearchState()) {
    case eNet_search_asking:
        snprintf(s, sizeof(s), "ASKING %.40s...", address);
        break;
    case eNet_search_silent:
        snprintf(s, sizeof(s), "NO ANSWER FROM %.40s", address);
        break;
    case eNet_search_version:
        snprintf(s, sizeof(s), "%.40s: ANOTHER VERSION OF THE GAME", address);
        break;
    default: // found: it is in the list
        return;
    }
    DrawInternetLine(gCurrent_graf_data->joinable_games_x_1, INTERNET_Y - 10, kFont_GRNLIT, s);
}

int InternetClick(int* pCurrent_choice, int* pCurrent_mode, int pX_offset, int pY_offset) {

    gInternet_clicked = 1;
    return 0;
}

// Leaves the list for that screen
int InternetChosen(int* pCurrent_choice, int* pCurrent_mode) {
    const tDevice* d;
    unsigned down = 0;
    int chosen, i;

    for (i = 0; i < Devices_Count(); i++) {
        d = Devices_At(i);
        down |= d->connected ? SeatInput_MenuButtons(d->id, eKeys_all) : 0;
    }
    chosen = gInternet_clicked || (down & ~gInternet_down & eMenu_other);
    gInternet_down = down;
    gInternet_clicked = 0;
    if (chosen) {
        DRS3StartSound(gEffects_outlet, 3004);
        *pCurrent_choice = 3;
        *pCurrent_mode = 0;
    }
    return chosen;
}

int TypesScroll(void) {

    return GameType_Count() > TYPES_SHOWN;
}

int TypeOfChoice(int pChoice) {

    return (TypesScroll() ? gType_top : 0) + pChoice - 4;
}

// Scrolls no further than needed to have this type in the list, with another one before and after it. Returns the choice that it is then
int ScrollToType(int pType) {

    gType_top = MIN(gType_top, pType - 1);
    gType_top = MAX(gType_top, pType - (TYPES_SHOWN - 2));
    gType_top = MAX(0, MIN(gType_top, GameType_Count() - TYPES_SHOWN));
    return pType - gType_top + 4;
}

static void PlayFlicInto(br_pixelmap* pMap, int pIndex) {
    tFlic_descriptor flic;

    memset(&flic, 0, sizeof(flic));
    LoadFlic(pIndex);
    if (StartFlic(gMain_flic_list[pIndex].file_name, pIndex, &flic, gMain_flic_list[pIndex].the_size, gMain_flic_list[pIndex].data_ptr, pMap, 0, 0, 0) == 0
        && flic.width <= pMap->width && flic.height <= pMap->height) {
        PlayNextFlicFrame(&flic);
    }
    EndFlic(&flic);
    UnlockFlic(pIndex);
}

// As the original's animations leave them: the one for on or off, then the one of a line, which starts with the ring of the dot
void KeepDots(void) {
    static const int on_flics[] = { 287, 288 };
    static const int line_flics[] = { 182, 162 };
    int on, chosen;

    DontLetFlicFuckWithPalettes();
    TurnFlicTransparencyOn();
    for (on = 0; on < 2; on++) {
        for (chosen = 0; chosen < 2; chosen++) {
            if (gDots[on][chosen] == NULL) {
                gDots[on][chosen] = BrPixelmapAllocate(gBack_screen->type, 320, 32, NULL, 0);
            }
            BrPixelmapFill(gDots[on][chosen], 0);
            PlayFlicInto(gDots[on][chosen], on_flics[on]);
            PlayFlicInto(gDots[on][chosen], line_flics[chosen]);
        }
    }
    TurnFlicTransparencyOff();
    LetFlicFuckWithPalettes();
}

// In the letters the original's names have in the picture
static void WriteType(int pX, int pY, int pChosen, char* pText) {
    static const tU8 greys[3][3] = { { 99, 99, 99 }, { 115, 115, 107 }, { 123, 115, 115 } }; // the lines of a letter there, from the top: 0, 1, 1, 2, 2
    int font = pChosen ? kFont_GRYLIT : kFont_GRYDK;
    int line = 0;
    int colour;
    int found;
    int x, y;

    LoadFont(font);
    BrPixelmapRectangleFill(gBack_screen, pX, pY, DRTextWidth(&gFonts[font], pText), gFonts[font].height, 0); // the picture's black is another one
    TransDRPixelmapText(gBack_screen, pX, pY, &gFonts[font], pText, gBack_screen->width);
    for (y = pY; y < pY + gFonts[font].height && !pChosen; y++) { // the font is a little lighter than the picture
        const tU8* grey = greys[MIN((line + 1) / 2, 2)];

        colour = Split_NearestColour(grey[0], grey[1], grey[2], gCurrent_palette);
        found = 0;
        for (x = pX; x < pX + DRTextWidth(&gFonts[font], pText); x++) {
            tU8* pixel = (tU8*)gBack_screen->pixels + y * gBack_screen->row_bytes + x;

            if (*pixel != 0) {
                *pixel = colour;
                found = 1;
            }
        }
        line += found;
    }
}

static void DrawArrow(int pX, int pY, int pDown) {
    int colour = Split_NearestColour(115, 115, 107, gCurrent_palette);
    int i;

    for (i = 0; i < 4; i++) {
        BrPixelmapRectangleFill(gBack_screen, pX + 3 - i, pDown ? pY + 3 - i : pY + i, 2 * i + 1, 1, colour);
    }
}

// The whole list, in every frame. pChosen: the line, or -1
void WriteTypes(int pChosen) {
    const tMouse_area* area = &gThe_interface_spec__newgame->mouse_areas[4];
    const tFlicette* row;
    char s[64];
    int x, y, right, type;
    int i;

    if (!TypesScroll()) {
        return;
    }
    right = area->right[gGraf_data_index] + WsScreenOffsetX();
    for (i = 0; i < TYPES_SHOWN; i++) {
        row = &gThe_interface_spec__newgame->pushed_flics[i + 4];
        type = gType_top + i;
        x = row->x[gGraf_data_index] + WsScreenOffsetX();
        y = row->y[gGraf_data_index];
        BrPixelmapRectangleFill(gBack_screen, x, y - 1, right - x, 7, 0);
        BrPixelmapRectangleCopy(gBack_screen, x, y, gDots[type == gCurrent_game_selection][i == pChosen], 0, 0, DOT_SIZE, DOT_SIZE);
        snprintf(s, sizeof(s), "%s", GameType_Name(type));
        if (type == eNet_game_type_race && GameType_ChosenLaps() > 0) {
            snprintf(s, sizeof(s), "%s, %d %s", GameType_Name(type), GameType_ChosenLaps(), GameType_ChosenLaps() == 1 ? "LAP" : "LAPS");
        }
        WriteType(x + 9, y, i == pChosen, s);
        if (i == 0 && gType_top > 0) {
            DrawArrow(right - ARROW_PLACE + 3, y, 0);
        } else if (i == TYPES_SHOWN - 1 && type < GameType_Count() - 1) {
            DrawArrow(right - ARROW_PLACE + 3, y, 1);
        }
    }
}

int NetChooseUp(int* pCurrent_choice, int* pCurrent_mode) {
    int type = TypeOfChoice(*pCurrent_choice);

    if (*pCurrent_mode == 1) {
        if (type < 0) {
            type = GameType_Count() - 1;
        }
        *pCurrent_choice = TypesScroll() ? ScrollToType(type) : type + 4;
    }
    return 0;
}

int NetChooseDown(int* pCurrent_choice, int* pCurrent_mode) {
    int type = TypeOfChoice(*pCurrent_choice);

    if (*pCurrent_mode == 1) {
        if (type >= GameType_Count()) {
            type = 0;
        }
        *pCurrent_choice = TypesScroll() ? ScrollToType(type) : type + 4;
    }
    return 0;
}

// The mouse on the first or the last line: the arrow there scrolls, the rest chooses the type
int NetChooseArrow(int* pCurrent_choice, int* pCurrent_mode, int pX_offset, int pY_offset) {
    const tMouse_area* area = &gThe_interface_spec__newgame->mouse_areas[4];
    int down = *pCurrent_choice != 4;

    if (!TypesScroll() || pX_offset < area->right[gGraf_data_index] - area->left[gGraf_data_index] - ARROW_PLACE
        || (down ? gType_top >= GameType_Count() - TYPES_SHOWN : gType_top <= 0)) {
        return 1;
    }
    gType_top += down ? 1 : -1;
    return 0;
}

// The game did not let us in. 1 if the player has another password to try; otherwise they are told why
int AnotherPassword(void) {
    tNet_online_state net;

    NetOnline_State(&net);
    if (net.reason != eNet_reason_password) {
        Net_SayWhyNot();
        return 0;
    }
    if (!JoinScreen_AskPassword(NetOnline_WhyNot())) {
        return 0;
    }
    NetOnline_TryAgain();
    return 1;
}
