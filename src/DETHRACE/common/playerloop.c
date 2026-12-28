#include "playerloop.h"
#include "car.h"
#include "controls.h"
#include "depth.h"
#include "displays.h"
#include "globvars.h"
#include "graphics.h"
#include "harness/wide_tuning.h"
#include "input.h"
#include "joinscreen.h"
#include "mainloop.h"
#include "netgame.h"
#include "pd/sys.h"
#include "powerup.h"
#include "seatinput.h"
#include "session.h"
#include "split.h"
#include "structur.h"
#include "utility.h"

// dethrace-wide: what the main loop does for each player at this computer, and the steps between two pictures

#ifdef DETHRACE_FIX_BUGS

// dethrace-wide: WIDE_TICK_MS for every step of the physics that this frame does, 0 in the frames in between. What the original did
// once per frame, and what cannot be divided into parts of time, is done in these steps, so it does not depend on the frame rate.
void UpdateTick(void) {
    static tU32 waiting;
    tU32 start;

    if (gAction_replay_mode) {
        waiting += gFrame_period;
        gTick_period = waiting / WIDE_TICK_MS * WIDE_TICK_MS;
        waiting %= WIDE_TICK_MS;
    } else {
        // the same times at which ApplyPhysicsToCars makes its steps
        start = gLast_tick_count - gRace_start + WIDE_TICK_MS - 1;
        gTick_period = ((start + gFrame_period) / WIDE_TICK_MS - start / WIDE_TICK_MS) * WIDE_TICK_MS;
        if (gTick_period > gFrame_period + WIDE_TICK_MS) {
            gTick_period = WIDE_TICK_MS; // the time went through 0
        }
    }
}

// dethrace-wide: the original counts at least 10 ms per frame for the camera, so its speed depended on the frame rate. Its settings were
// tuned like that at 120 frames per second. Now it runs at that speed at every frame rate; what is left of a millisecond is kept.
tU32 CameraPeriod(tU32 pPeriod) {
    SEAT_VAR static double rest;
    double ms = pPeriod * (WIDE_CAM_FRAME_MS / WIDE_TUNED_FRAME_MS) + rest;
    tU32 whole = (tU32)(ms + 1e-6);

    rest = ms - whole;
    return whole;
}

void PlayerKeys(tU32 pUnused) {

    CyclePollKeys();
    CheckPlayersKeys();
    PollKeys();
}

void PlayerControls(tU32 pCamera_period) {

    DoPowerupPeriodics(gFrame_period);
    PollCarControls(gFrame_period);
    PollCameraControls(pCamera_period);
    ControlOurCar(gFrame_period);
    if (KeyIsDown(KEYMAP_ESCAPE)) {
        gMenu_wanted = gSeat_active;
    }
}

// Anybody can stop the game for all. The menu is theirs, and says so
void PlayersPause(void) {
    tU32 start = PDGetTotalTime();
    int seat = JoinScreen_WhoPaused(gMenu_wanted);
    int leaver;

    FadePaletteDown();
    ClearEntireScreen();
    GoingToInterfaceFromRace();
    leaver = JoinScreen_Pause(seat);
    GoingBackToRaceFromInterface();
    AddLostTime(PDGetTotalTime() - start);
    if (leaver >= 0 && Session_IsOnline() && Seat_CountHere() < 2) {
        gProgram_state.prog_status = eProg_idling; // nobody plays here any more: the whole computer leaves
    } else if (leaver >= 0) {
        Net_PlayerLeaves(Session_PlayerOfSeat(leaver));
    }
}

void PlayerRecovery(tU32 pEnd_frame_time) {

    CheckRecoveryOfCars(pEnd_frame_time);
}

void PlayerPicture(tU32 pCamera_period) {

    ChangingView();
    CameraBugFix(&gProgram_state.current_car, pCamera_period);
    MungeHeadups();
    ChangeDepthEffect();
}

// A controller was pulled out, or is out of power: its player goes on with any free device
void CheckPlayersDevices(void) {
    static tU32 last_shown;
    int seat, back, from;

    if (!Split_On()) {
        return;
    }
    seat = SeatInput_Lost();
    back = SeatInput_Rejoin(); // always, it has to know which buttons were held before
    if (seat < 0) {
        last_shown = 0;
        return;
    }
    from = Seat_Switch(seat);
    if (back >= 0) {
        NewTextHeadupSlot(eHeadupSlot_misc, 0, 1000, -kFont_MEDIUMHD, "HERE WE GO AGAIN");
    } else if (last_shown == 0 || PDGetTotalTime() - last_shown > 1500) {
        last_shown = PDGetTotalTime();
        NewTextHeadupSlot(eHeadupSlot_misc, 0, 2000, -kFont_MEDIUMHD, "CONTROLLER LOST: PRESS A BUTTON");
    }
    Seat_Switch(from);
}

void OtherPlayers(void (*pDo)(tU32), tU32 pPeriod) {
    int i;

    for (i = 1; Split_On() && i < gSeat_count; i++) {
        if (Seat_IsGone(i)) {
            continue;
        }
        Seat_Enter(i);
        pDo(pPeriod);
        Seat_Leave();
    }
}

#endif
