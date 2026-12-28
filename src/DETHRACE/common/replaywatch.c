// dethrace-wide: whose car the replay shows, when several players race at this computer

#include "replaywatch.h"
#include "car.h"
#include "controls.h"
#include "globvars.h"
#include "globvrkm.h"
#include "globvrpb.h"
#include "harness/camtune.h"
#include "harness/lab.h"
#include "netgame.h"
#include "piping.h"
#include "replay.h"
#include "session.h"
#include "structur.h"
#include "sys.h"

#ifdef DETHRACE_FIX_BUGS

static int gWas_inside;

int Replay_AfterRace(void) {

    return gNet_mode != eNet_mode_none && gProgram_state.racing && gRace_finished && gRace_over_reason != eRace_not_over_yet && IsActionReplayAvailable();
}

void Replay_Want(int pSeat) {

    gWanted = pSeat;
}

static void Watch(int pPlayer) {

    gWatched = pPlayer;
#ifdef DETHRACE_PLATFORM_LAB
    Lab_Text(gNet_players[pPlayer].player_name);
#endif
    gCar_to_view = gNet_players[pPlayer].car;
    gCam_change_time = PDGetTotalTime();
    gCamera_yaw = 0;
    CAM_WHY("replay: the car of another player");
    InitialiseExternalCamera();
    PositionExternalCamera(gCar_to_view, 200);
}

static int CanBeWatched(int pPlayer) {
    const tCar_spec* car = gNet_players[pPlayer].car;

    return car != NULL && car->car_master_actor != NULL && !Net_IsGone(pPlayer);
}

void WatchNext(void) {
    int i, player;

    for (i = 1; gWatched >= 0 && i <= gNumber_of_net_players; i++) {
        player = (gWatched + i) % gNumber_of_net_players;
        if (CanBeWatched(player)) {
            Watch(player);
            return;
        }
    }
}

void WatchBegins(void) {
    int player;

    gWatched = -1;
    if (gNet_mode == eNet_mode_none) {
        return;
    }
    gWas_inside = gProgram_state.cockpit_on;
    if (gWas_inside) {
        ToggleCockpit();
    }
    gOpponent_viewing_mode = 0;
    player = Session_PlayerOfSeat(gWanted >= 0 ? gWanted : 0);
    Watch(player >= 0 && CanBeWatched(player) ? player : gThis_net_player_index);
}

void WatchEnds(void) {

    if (gWatched < 0) {
        return;
    }
    gWatched = -1;
#ifdef DETHRACE_PLATFORM_LAB
    Lab_Text("THE REPLAY ENDS");
#endif
    gCar_to_view = &gProgram_state.current_car;
    InitialiseExternalCamera();
    if (gWas_inside) {
        ToggleCockpit();
    }
}

#endif
