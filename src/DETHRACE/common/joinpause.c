#include "flicplay.h"
#include "globvars.h"
#include "globvrpb.h"
#include "graphics.h"
#include "harness/text.h"
#include "harness/trace.h"
#include "joinparts.h"
#include "main.h"
#include "mainmenu.h"
#include "options.h"
#include "pd/sys.h"
#include "replay.h"
#include "seatinput.h"
#include "session.h"
#include "sound.h"
#include "structur.h"
#include <stdio.h>
#include <string.h>

// dethrace-wide: the menu in a race with several players

#ifdef DETHRACE_FIX_BUGS

enum { ePause_go_on,
    ePause_replay,
    ePause_options,
    ePause_leave,
    ePause_end_race,
    ePause_main_menu,
    ePause_quit,
    ePause_count };

// Who holds Start or Escape. Escape is a key of the whole keyboard, whichever half the player has
int JoinScreen_WhoPaused(int pSeat) {
    int i, seat;

    memset(gSources, 0, sizeof(gSources));
    Join_ReadSources();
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
    Text_Copy(s[ePause_go_on], sizeof(s[ePause_go_on]), "GO ON");
    Text_Copy(s[ePause_replay], sizeof(s[ePause_replay]), "ACTION REPLAY");
    Text_Copy(s[ePause_options], sizeof(s[ePause_options]), "OPTIONS");
    snprintf(s[ePause_leave], sizeof(s[0]), Seat_CountHere() > 2 ? "%.12s LEAVES, THE OTHERS GO ON" : "%.12s GIVES UP", name);
    Text_Copy(s[ePause_end_race], sizeof(s[ePause_end_race]), "END THE RACE");
    Text_Copy(s[ePause_main_menu], sizeof(s[ePause_main_menu]), "MAIN MENU");
    Text_Copy(s[ePause_quit], sizeof(s[ePause_quit]), "QUIT");
    if (pSure) {
        Text_Add(s[pChoice], sizeof(s[pChoice]), ": SURE?");
    }
    Join_DrawBackground(title);
    Join_Frame(INSIDE_LEFT + 2, INSIDE_TOP + 5, INSIDE_RIGHT - 2, INSIDE_BOTTOM - 5, colour);
    Join_Frame(INSIDE_LEFT + 3, INSIDE_TOP + 6, INSIDE_RIGHT - 3, INSIDE_BOTTOM - 6, colour);
    for (i = 0; i < ePause_count; i++) {
        y = INSIDE_TOP + 15 + i * 16;
        if (i == pChoice) {
            Join_Frame(INSIDE_LEFT + 8, y - 5, INSIDE_RIGHT - 8, y + 12, GREEN);
        }
        Join_Text(INSIDE_LEFT + 22, y, i == pChoice ? WHITE : GREY, s[i]);
    }
    Join_DrawHelp(pSure ? "A, SPACE OR ENTER: YES" : "UP, DOWN: CHOOSE   A, SPACE OR ENTER: OK", pSure ? "B: NO" : "B OR START: GO ON");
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
    Join_OpenScreen();
    LOG_INFO("player %d pauses the race", pSeat + 1);
    while (!done) {
        Join_ReadSources();
        pressed = 0;
        for (n = 0; n < COUNT_OF(gSources); n++) {
            if (gSources[n].device != 0 && MayChoose(n, pSeat)) {
                pressed |= Join_Pressed(n);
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
                Join_CloseScreen();
                FadePaletteDown();
                SeatInput_MenuDevice(SeatInput_Device(pSeat, NULL));
                LoadSoundOptionsData();
                DoOptions();
                FreeSoundOptionsData();
                SeatInput_MenuDevice(0);
                FadePaletteDown();
                SuspendPendingFlic(); // the film with which the options leave: it would bring its colours
                Join_OpenScreen();
                break;
            case ePause_quit:
                Join_CloseScreen();
                FadePaletteDown();
                SeatInput_MenuDevice(SeatInput_Device(pSeat, NULL));
                if (DoVerifyQuit(0)) {
                    gProgram_state.prog_status = eProg_quit;
                }
                SeatInput_MenuDevice(0);
                FadePaletteDown();
                GoingToInterfaceFromRace(); // the question went back to the race
                Join_OpenScreen();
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
        Join_ShowFrame();
    }
    // the button that closed the menu must not open it again, nor do something in the race
    closed = PDGetTotalTime();
    do {
        held = 0;
        ServiceGame();
        Join_ReadSources();
        for (n = 0; n < COUNT_OF(gSources); n++) {
            held |= gSources[n].device != 0 && MayChoose(n, pSeat) ? gSources[n].down & (eMenu_ok | eMenu_back | eMenu_escape) : 0;
        }
    } while (held && PDGetTotalTime() - closed < 1500);
    Join_CloseScreen();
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

#endif
