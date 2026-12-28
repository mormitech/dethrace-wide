// dethrace-wide: what all screens for several players are made of: the frame, words, and the buttons of every device

#include "displays.h"
#include "flicplay.h"
#include "globvars.h"
#include "graphics.h"
#include "joinparts.h"
#include "main.h"
#include "pd/sys.h"
#include "seatinput.h"
#include <string.h>

#ifdef DETHRACE_FIX_BUGS

tSource gSources[2 * DEVICES_MAX];

int gJoin_frame; // of this screen: in the first one everything that is down was down before

// Drawing. The menus are 320 x 200, in the middle of a wide screen

void Join_Text(int pX, int pY, int pColour, const char* pText) {

    BrPixelmapRectangleFill(gBack_screen, pX - 1, pY - 1, BrPixelmapTextWidth(gBack_screen, gFont_7, (char*)pText) + 2, gFont_7->glyph_y + 2, 0); // readable on a picture
    TransBrPixelmapText(gBack_screen, pX, pY, pColour, gFont_7, (char*)pText);
}

int Join_TextWidth(const char* pText) {

    return BrPixelmapTextWidth(gBack_screen, gFont_7, (char*)pText);
}

void Join_Centred(int pLeft, int pRight, int pY, int pColour, const char* pText) {

    Join_Text((pLeft + pRight - Join_TextWidth(pText)) / 2, pY, pColour, pText);
}

void Join_Frame(int pLeft, int pTop, int pRight, int pBottom, int pColour) {

    BrPixelmapRectangleFill(gBack_screen, pLeft, pTop, pRight - pLeft, 1, pColour);
    BrPixelmapRectangleFill(gBack_screen, pLeft, pBottom - 1, pRight - pLeft, 1, pColour);
    BrPixelmapRectangleFill(gBack_screen, pLeft, pTop, 1, pBottom - pTop, pColour);
    BrPixelmapRectangleFill(gBack_screen, pRight - 1, pTop, 1, pBottom - pTop, pColour);
}

// The words on the original's plate and its button make room for others
void Join_DrawBackground(const char* pTitle) {
    int i;

    BrPixelmapRectangleFill(gBack_screen, PLATE_LEFT + 5, 13, PLATE_RIGHT - PLATE_LEFT - 10, 8, 0);
    Join_Centred(PLATE_LEFT, PLATE_RIGHT, 13, WHITE, pTitle);
    BrPixelmapRectangleFill(gBack_screen, INSIDE_LEFT, INSIDE_TOP + 4, INSIDE_RIGHT - INSIDE_LEFT, INSIDE_BOTTOM - INSIDE_TOP - 8, 0);
    for (i = 0; i < 4; i++) { // the corners of the frame are round
        BrPixelmapRectangleFill(gBack_screen, INSIDE_LEFT + 4 - i, INSIDE_TOP + i, INSIDE_RIGHT - INSIDE_LEFT - 8 + 2 * i, 1, 0);
        BrPixelmapRectangleFill(gBack_screen, INSIDE_LEFT + 4 - i, INSIDE_BOTTOM - 1 - i, INSIDE_RIGHT - INSIDE_LEFT - 8 + 2 * i, 1, 0);
    }
    BrPixelmapRectangleFill(gBack_screen, INSIDE_LEFT, 171, INSIDE_RIGHT - INSIDE_LEFT, 22, 0);
}

void Join_DrawHelp(const char* pFirst, const char* pSecond) {

    Join_Centred(INSIDE_LEFT, INSIDE_RIGHT, 174, GREY, pFirst);
    Join_Centred(INSIDE_LEFT, INSIDE_RIGHT, 184, GREY, pSecond);
}

void Join_OpenScreen(void) {

    gWs_menu_mode = 1;
    gJoin_frame = 0;
    KillSplashScreen();
    memset(gSources, 0, sizeof(gSources));
    RunFlic(BACKGROUND_FLIC);
}

void Join_CloseScreen(void) {

    gWs_menu_mode = 0;
}

void Join_ShowFrame(void) {

    PDScreenBufferSwap(0);
    EnsurePaletteUp();
    ServiceGame();
    gJoin_frame++;
}

// Input

void Join_ReadSources(void) {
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
                } else if ((down & (eMenu_up | eMenu_down | eMenu_left | eMenu_right)) && (tU32)PDGetTotalTime() >= gSources[n].repeat && gJoin_frame > 0) {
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

unsigned Join_Pressed(int pSource) {

    return gSources[pSource].down >> 16;
}

#endif
