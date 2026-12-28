#include "readyscreen.h"
#include "displays.h"
#include "globvars.h"
#include "globvrpb.h"
#include "grafdata.h"
#include "harness/config.h"
#include "harness/router.h"
#include "input.h"
#include "intrface.h"
#include "netgame.h"
#include "controls.h"
#include "network.h"
#include "netonline.h"
#include "harness/devices.h"
#include "seatinput.h"
#include "pd/sys.h"
#include "session.h"
#include "sound.h"
#include "harness/text.h"

// dethrace-wide: before a network race: every player at this computer says that they are ready, and the host can throw somebody out

#ifdef DETHRACE_FIX_BUGS

// The host goes up to a player from another computer and throws them out, after a question
static tPlayer_ID gThrow_id;

static int gThrow_chosen;

int PlayersSayReady(void) {

    return Session_IsOnline() && !harness_game_config.net_host && harness_game_config.net_connect[0] == '\0';
}

static int MayThrowOut(int pIndex) {

    return gNet_mode == eNet_mode_host && Session_IsOnline() && Session_SeatOfPlayer(pIndex) < 0 && !Net_IsGone(pIndex);
}

// The chosen one's number, which changes when others come and go; -1 = nobody
int ThrowIndex(void) {
    int i;

    for (i = 0; gThrow_chosen && i < gNumber_of_net_players; i++) {
        if (gNet_players[i].ID == gThrow_id && MayThrowOut(i)) {
            return i;
        }
    }
    gThrow_chosen = 0;
    gThrow_sure = 0;
    return -1;
}

static void ChooseToThrow(int pIndex) {

    gThrow_sure = 0;
    gThrow_chosen = pIndex >= 0;
    if (gThrow_chosen) {
        gThrow_id = gNet_players[pIndex].ID;
    }
}

// 1 if there was a player to go to
static int StepToThrow(int pStep) {
    int i = ThrowIndex();

    if (i < 0) {
        i = pStep < 0 ? gNumber_of_net_players : -1;
    }
    for (i += pStep; i >= 0 && i < gNumber_of_net_players; i += pStep) {
        if (MayThrowOut(i)) {
            ChooseToThrow(i);
            return 1;
        }
    }
    return 0;
}

void AskOrThrow(void) {
    int i = ThrowIndex();

    DRS3StartSound(gEffects_outlet, 3004);
    if (!gThrow_sure) {
        gThrow_sure = 1;
        return;
    }
    ChooseToThrow(-1);
    Net_ThrowOut(i);
}

unsigned ReadyButtons(int pSeat) {
    int keys;
    int device = SeatInput_Device(pSeat, &keys);

    return device != 0 ? SeatInput_MenuButtons(device, keys) : 0;
}

// With several players here each one has their own buttons. A single one uses the menu's
void PollReady(int pCurrent_choice) {
    const tDevice* d;
    unsigned down, pressed;
    int i;

    for (i = 0; gSeat_count > 1 && i < gSeat_count; i++) {
        down = i == 0 && gEntering_message ? ~0u : ReadyButtons(i); // Space and Enter belong to what is typed
        pressed = down & ~gReady_down[i];
        gReady_down[i] = down;
        if ((pressed & eMenu_ok) && (i > 0 || (pCurrent_choice < 0 && ThrowIndex() < 0))) {
            Session_SetReady(i, !Session_IsReady(i));
            if (i > 0) {
                DRS3StartSound(gEffects_outlet, 3004);
            }
        } else if ((pressed & eMenu_back) && (i > 0 || ThrowIndex() < 0)) {
            d = Devices_Get(SeatInput_Device(i, NULL));
            if (i > 0 || d == NULL || d->kind != eDevice_gamepad) { // the first player's B is the menu's Escape, see ReadyEscape
                Session_SetReady(i, 0);
            }
        }
    }
}

static int ReadyEscape(int* pCurrent_choice, int* pCurrent_mode) {

    if (ThrowIndex() >= 0) {
        ChooseToThrow(-1);
        gReady_down[0] = ~0u; // this key has done its work
        return 0;
    }
    if (Session_IsReady(0)) {
        Session_SetReady(0, 0);
        return 0;
    }
    return 1;
}

static int ReadyLeft(int* pCurrent_choice, int* pCurrent_mode) {

    DRS3StartSound(gEffects_outlet, 3000);
    ChooseToThrow(-1);
    *pCurrent_choice = gNet_mode == eNet_mode_host ? 1 : 0;
    return 1;
}

static int ReadyRight(int* pCurrent_choice, int* pCurrent_mode) {

    DRS3StartSound(gEffects_outlet, 3000);
    ChooseToThrow(-1);
    *pCurrent_choice = 0;
    return 1;
}

static int ReadyUp(int* pCurrent_choice, int* pCurrent_mode) {

    DRS3StartSound(gEffects_outlet, 3000);
    if (*pCurrent_choice < 0) {
        StepToThrow(-1);
    }
    *pCurrent_choice = -1;
    return 1;
}

static int ReadyDown(int* pCurrent_choice, int* pCurrent_mode) {

    if (ThrowIndex() < 0) {
        return ReadyLeft(pCurrent_choice, pCurrent_mode);
    }
    DRS3StartSound(gEffects_outlet, 3000);
    if (!StepToThrow(1)) {
        ChooseToThrow(-1);
    }
    return 1;
}

static int ReadyClick(int* pCurrent_choice, int* pCurrent_mode, int pX_offset, int pY_offset) {
    int x, y, i;

    GetMousePosition(&x, &y);
    y -= gCurrent_graf_data->start_synch_top - 4;
    i = y < 0 ? -1 : y / gCurrent_graf_data->start_synch_y_pitch;
    if (i >= 0 && i < gNumber_of_net_players && MayThrowOut(i)) {
        *pCurrent_choice = -1;
        if (ThrowIndex() == i) {
            AskOrThrow();
        } else {
            DRS3StartSound(gEffects_outlet, 3000);
            ChooseToThrow(i);
        }
        return 0;
    }
    ChooseToThrow(-1);
    DRS3StartSound(gEffects_outlet, 3004);
    *pCurrent_choice = -1;
    Session_SetReady(0, !Session_IsReady(0));
    return 0;
}

// Host: where the others find this computer, and the way in from the internet. X or Tab opens it, but only when pressed twice
void DrawWayIn(void) {
    static unsigned down_before = ~0u;
    static tU32 asked;
    static int last_frame;
    tNet_online_state net;
    const tDevice* d;
    unsigned down = 0;
    char text[80];
    int colour = 83;
    int i;

    if (gNet_mode != eNet_mode_host || !Session_IsOnline()) {
        return;
    }
    NetOnline_State(&net);
    for (i = 0; !gEntering_message && i < Devices_Count(); i++) {
        d = Devices_At(i);
        down |= d->connected ? SeatInput_MenuButtons(d->id, eKeys_all) : 0;
    }
    if (PDGetTotalTime() - last_frame > 1000) { // the screen is new
        down_before = ~0u;
        asked = 0;
    }
    last_frame = PDGetTotalTime();
    if (asked != 0 && PDGetTotalTime() - asked > 8000) {
        asked = 0;
    }
    if (down & ~down_before & eMenu_other) {
        DRS3StartSound(gEffects_outlet, 3004);
        if (Router_State() == eRouter_open || Router_State() == eRouter_open_inside || Router_State() == eRouter_asking) {
            Router_Close();
        } else if (asked != 0) {
            asked = 0;
            Router_Open(net.port);
        } else {
            asked = PDGetTotalTime() | 1;
        }
    }
    down_before = down;
    if (asked != 0) {
        if (harness_game_config.net_password[0] == '\0') {
            Text_Copy(text, sizeof(text), "NO PASSWORD! LET THE INTERNET IN? X, TAB: YES");
        } else {
            snprintf(text, sizeof(text), "LET THE INTERNET IN AT PORT %d? X, TAB: YES", net.port);
        }
        colour = 52;
    } else {
        switch (Router_State()) {
        case eRouter_asking:
            Text_Copy(text, sizeof(text), "ASKING THE ROUTER...");
            colour = 52;
            break;
        case eRouter_open:
            if (Router_Address()[0] != '\0') {
                snprintf(text, sizeof(text), "FROM THE INTERNET: %s", Router_Address());
            } else {
                snprintf(text, sizeof(text), "PORT %d IS OPEN TO THE INTERNET", net.port);
            }
            break;
        case eRouter_open_inside:
            Text_Copy(text, sizeof(text), "NO WAY IN: THE PROVIDER SHARES YOUR ADDRESS");
            colour = 4;
            break;
        case eRouter_none:
            Text_Copy(text, sizeof(text), "THE ROUTER DOES NOT ANSWER, SEE THE README");
            colour = 4;
            break;
        case eRouter_refused:
            Text_Copy(text, sizeof(text), "THE ROUTER REFUSES, SEE THE README");
            colour = 4;
            break;
        case eRouter_taken:
            snprintf(text, sizeof(text), "PORT %d GOES TO ANOTHER COMPUTER", net.port);
            colour = 4;
            break;
        default:
            snprintf(text, sizeof(text), "%s:%d   X, TAB: INTERNET", Router_LocalAddress(), net.port);
            break;
        }
    }
    BrPixelmapRectangleFill(gBack_screen, 34, 1, 252, 9, 0);
    TransBrPixelmapText(gBack_screen, 160 - BrPixelmapTextWidth(gBack_screen, gFont_7, text) / 2, 2, colour, gFont_7, text);
}

void DrawReadyHelp(void) {
    static const char* const help[4][2] = {
        { "A, SPACE OR ENTER:", "READY, NOT READY" },
        { "UP, THEN A OR ENTER:", "THROW A PLAYER OUT" },
        { "A, SPACE OR ENTER:", "THROW OUT" },
        { "A, ENTER: YES", "B, ESC: NO" },
    };
    const char* const* lines = help[0];
    int i;

    if (ThrowIndex() >= 0) {
        lines = help[gThrow_sure ? 3 : 2];
    } else if (gNet_mode == eNet_mode_host && Session_HasRemotePlayers() && PDGetTotalTime() % 8000 > 5000) {
        lines = help[1];
    }

    BrPixelmapRectangleFill(gBack_screen, 106, 172, 108, 21, 0);
    for (i = 0; i < 2; i++) {
        TransBrPixelmapText(gBack_screen, 160 - BrPixelmapTextWidth(gBack_screen, gFont_7, (char*)lines[i]) / 2, 175 + 9 * i, 83, gFont_7, (char*)lines[i]);
    }
}

// The original's screen with these buttons
int ReadyScreen(const tInterface_spec* pSpec) {
    static tMouse_area areas[3];
    tInterface_spec spec = *pSpec;
    int result, i;

    for (i = 0; i < 2; i++) {
        spec.move_left_new_mode[i] = spec.move_right_new_mode[i] = spec.move_up_new_mode[i] = spec.move_down_new_mode[i] = -1;
        spec.move_left_delta[i] = spec.move_right_delta[i] = spec.move_up_delta[i] = spec.move_down_delta[i] = 0;
        spec.move_left_proc[i] = ReadyLeft;
        spec.move_right_proc[i] = ReadyRight;
        spec.move_up_proc[i] = ReadyUp;
        spec.move_down_proc[i] = ReadyDown;
        spec.escape_proc[i] = ReadyEscape;
    }
    memcpy(areas, pSpec->mouse_areas, pSpec->number_of_mouse_areas * sizeof(areas[0]));
    memset(&areas[pSpec->number_of_mouse_areas], 0, sizeof(areas[0]));
    areas[pSpec->number_of_mouse_areas] = (tMouse_area) { { 36, 72 }, { 28, 67 }, { 288, 576 }, { 165, 396 }, -1, -1, 0, ReadyClick };
    spec.mouse_areas = areas;
    spec.number_of_mouse_areas++;
    memset(gReady_down, 0xff, sizeof(gReady_down));
    ChooseToThrow(-1);
    NetPlayerStatusChanged(ePlayer_status_unknown);
    SeatInput_MenuDevice(gSeat_count > 1 ? SeatInput_Device(0, NULL) : 0);
    result = DoInterfaceScreen(&spec, 0, -1);
    SeatInput_MenuDevice(0);
    return result;
}

#endif
