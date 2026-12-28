// dethrace-wide: the lab. The real game without a window, on a simulated clock, with scripted driving. It writes one line per drawn frame to a
// CSV file, so that movement can be measured and compared at any frame rate. For development only: cmake -DDETHRACE_PLATFORM_LAB=ON, see docs/LAB.md.
#include "harness/lab.h"
#include "brender.h"
#include "car.h"
#include "common/drivelog.h"
#include "common/replay.h"
#include "constants.h"
#include "controls.h"
#include "crush.h"
#include "globvars.h"
#include "globvrkm.h"
#include "globvrpb.h"
#include "graphics.h"
#include "harness/camtune.h"
#include "harness/capture.h"
#include "harness/config.h"
#include "harness/devices.h"
#include "harness/hooks.h"
#include "harness/keyboards.h"
#include "harness/perf.h"
#include "harness/text.h"
#include "harness/wide_tuning.h"
#include "input.h"
#include "mainloop.h"
#include "netcars.h"
#include "netgame.h"
#include "netonline.h"
#include "network.h"
#include "opponent.h"
#include "pd/sys.h"
#include "pedestrn.h"
#include "powerup.h"
#include "seat.h"
#include "seatinput.h"
#include "session.h"
#include "spark.h"
#include "structur.h"
#include "weather.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

static double gLab_time = 1000.0; // ms, the moment the picture is shown
static double gLab_late;          // ms, by how much the game starts its frame later than that (LAB_JITTER)
static double gLab_real = -1.0;   // LAB_REALTIME: this much real time had passed at 0
static int RealTime(void);
static int gLab_reads; // of the clock since the last picture
static int gLab_waits; // the game waits for the clock, as when it fades the screen
static double gLab_race_start = -1.0;
static double gLab_steer, gLab_gas;
static double gLab_look_x, gLab_look_y; // the right stick: LAB_LOOK
static struct {
    int player; // 1 to 3
    double steer, gas;
} gLab_pads[MAX_SEATS]; // the controllers of the other players: LAB_DRIVE_2 to LAB_DRIVE_4
static struct {
    unsigned buttons;
    double until;
    int stick;             // what is done with the list of messages
} gLab_buttons[MAX_SEATS]; // LAB_DO: press_<player><button>
static int gLab_key;
static double gLab_key_until;
static FILE* gLab_out;

static double Setting(const char* pName, double pDefault) {
    const char* s = getenv(pName);

    return s != NULL && *s != '\0' ? atof(s) : pDefault;
}

// LAB_REPLAY: a drive saved in the game, see drivelog.h. gRow is the frame that is calculated now.
static tDrive_row* gRows;
static int gRow_count;
static int gRow = -1;
static int gWarm_up;
static double gLast_sync;
static int gDrive_race, gDrive_car;
static int gDrive_opponents[32], gDrive_opponent_count;

static unsigned gLab_menu_buttons[MAX_SEATS];
static double gLab_menu_until; // some loops wait for the button to be let go and show no picture
static br_uint_32 gLab_menu_keys[8];
static br_uint_32 gLab_keyboards[2][8]; // kone_, ktwo_ in LAB_MENU
static br_colour gLab_palette[256];

extern tU32 gLast_mechanics_time;

static void DriveSetting(const char* pName, const char* pValue) {

    if (strcmp(pName, "race") == 0) {
        gDrive_race = atoi(pValue);
    } else if (strcmp(pName, "car") == 0) {
        gDrive_car = atoi(pValue);
    } else if (strcmp(pName, "physics_per_frame") == 0) {
        harness_game_config.physics_per_frame = atoi(pValue);
    } else if (strcmp(pName, "opponent") == 0 && gDrive_opponent_count < 32) {
        gDrive_opponents[gDrive_opponent_count++] = atoi(pValue);
    } else if (strncmp(pName, "set:", 4) == 0) {
        CamTune_Set(pName + 4, atof(pValue), NULL);
    }
}

int Lab_Opponent(int pIndex, int pChosen) {
    return pIndex < gDrive_opponent_count ? gDrive_opponents[pIndex] : pChosen;
}

static int Replaying(void) {
    return gRow_count > 0;
}

// Frames of the start countdown are left out: the lab starts a race without it
static int FirstRow(void) {
    int i = 0;
    double from = gRows[0].game_ms + Setting("LAB_FROM", 0.0) * 1000.0;

    while (i < gRow_count - 2 && (gRows[i].game_ms < 8000 || gRows[i].game_ms < from)) {
        i++;
    }
    return i + 1; // the one before gives the state
}

// LAB_SEATS=2..4: goes through the other seats before every frame and changes things there. Seat 0 has to drive as if it were alone.
static void VisitSeats(void) {
    int seats = (int)Setting("LAB_SEATS", 1.0);
    int i;

    if (seats < 2 || !gProgram_state.racing || Session_IsMultiplayer()) {
        return;
    }
    if (gSeat_count != seats && !Seat_SetCount(seats)) {
        exit(2);
    }
    if (seats > 1 && SeatInput_Device(0, NULL) == 0) {
        SeatInput_Give(0, Devices_FirstGamepad(), eKeys_all);
    }
    for (i = 1; i < seats; i++) {
        if (!Seat_Enter(i)) {
            exit(2);
        }
        gCamera_yaw += 91 * i;
        gCamera_zoom = 0.3f * i;
        gLap = 100 + i;
        gRace_finished = 5000;
        gMap_mode = !gMap_mode;
        gGas_pull = 0.5f;
        gProgram_state.credits -= 1000;
        gProgram_state.which_view = eView_left;
        memset(gKey_array, 1, sizeof(gKey_array));
        Seat_Leave();
    }
}

// Every player has a controller of their own
static void GiveControllers(void) {
    int i;

    for (i = 0; i < gSeat_count && Session_IsMultiplayer(); i++) {
        if (SeatInput_Device(i, NULL) == 0 && Devices_At(i) != NULL && !Seat_IsGone(i)) {
            SeatInput_Give(i, Devices_At(i)->id, eKeys_all);
        }
    }
}

// Puts the car right behind the checkpoint this player needs next, as if it had just driven through it
static void PassCheckpoint(int pPlayer) {
    tNet_game_player_info* p = &gNet_players[pPlayer];
    br_matrix34* m = &p->car->car_master_actor->t.t.mat;
    const br_vector3* v;
    br_vector3 n;
    int i = 0;
    int k;

    if (gCurrent_net_game->type == eNet_game_type_checkpoint) {
        while (i < gCurrent_race.check_point_count - 1 && !(p->score & (1 << i))) {
            i++;
        }
    } else {
        i = p->score % gCurrent_race.check_point_count;
    }
    v = gCurrent_race.checkpoints[i].vertices[0];
    n = gCurrent_race.checkpoints[i].normal[0];
    for (k = 0; k < 3; k++) {
        float middle = (v[0].v[k] + v[1].v[k] + v[2].v[k]) / 3.0f;

        m->m[3][k] = middle + n.v[k] * 0.5f;
        p->car->old_frame_mat.m[3][k] = middle - n.v[k] * 0.5f;
        p->car->oldmat.m[3][k] = m->m[3][k] * WORLD_SCALE;
    }
}

// LAB_DO is a list of "second:what", done once at that second of the race: "1:snow,3:cockpit,5:power_12"
static void DoThings(void) {
    static double done = -1.0;
    const char* p = getenv("LAB_DO");
    double seconds;

    if (p == NULL || gLab_race_start < 0.0 || !gProgram_state.racing) {
        return;
    }
    seconds = (gLab_time - gLab_race_start) / 1000.0;
    while (p != NULL && *p != '\0') {
        double at = 0.0;
        char what[40] = "";
        int number = 0;

        if (sscanf(p, "%lf:%39[a-z]_%d", &at, what, &number) >= 2 && at > done && at <= seconds) {
            if (strcmp(what, "snow") == 0) {
                WeatherSet(eWeather_snow);
            } else if (strcmp(what, "rain") == 0) {
                WeatherSet(eWeather_rain);
            } else if (strcmp(what, "clear") == 0) {
                WeatherSet(eWeather_none);
            } else if (strcmp(what, "cover") == 0) {
                WeatherCoverReport();
            } else if (strcmp(what, "record") == 0) { // for so many seconds
                char message[200];

                Capture_Start("gif", number > 0 ? number : 2.0, 2, message, sizeof(message));
                printf("recording: %s\n", message);
            } else if (strcmp(what, "cockpit") == 0) {
                ToggleCockpit();
            } else if (strcmp(what, "mirror") == 0) {
                ToggleMirror();
            } else if (strcmp(what, "map") == 0) {
                ToggleMap();
            } else if (strcmp(what, "power") == 0) {
                GotPowerup(&gProgram_state.current_car, number);
            } else if (strcmp(what, "barrel") == 0 && number >= 0 && number < gSeat_count) { // this player gets the one that shows pedestrians on the map
                int from = Seat_Switch(number);
                int i;

                for (i = 0; i < gNumber_of_powerups; i++) {
                    if (gPowerup_array[i].got_proc == ShowPedestrians) {
                        GotPowerup(&gProgram_state.current_car, i);
                        break;
                    }
                }
                Seat_Switch(from);
            } else if (strcmp(what, "smoke") == 0) {
                CreateSmokeColumn(&gProgram_state.current_car, number, 0, 10000);
            } else if (strcmp(what, "smash") == 0 && number >= 0 && number < GetCarCount(eVehicle_opponent) + GetCarCount(eVehicle_rozzer)) {
                int opponents = GetCarCount(eVehicle_opponent);
                tCar_spec* car = number < opponents ? GetCarSpec(eVehicle_opponent, number) : GetCarSpec(eVehicle_rozzer, number - opponents); // one of the computer's

                car->damage_units[eDamage_engine].damage_level = 99;
                SetKnackeredFlag(car);
            } else if (strcmp(what, "wreck") == 0 && number < gNumber_of_net_players) {
                KnackerThisCar(gNet_players[number].car);
            } else if (strcmp(what, "win") == 0 && number < gNumber_of_net_players) {
                DeclareWinner(number);
            } else if (strcmp(what, "target") == 0 && Session_IsMultiplayer()) {
                gCurrent_net_game->options.race_end_target = number;
            } else if (strcmp(what, "peds") == 0) { // only so many are left; the others are run over by player 0
                PedestriansKeep(number, gNet_players[0].ID);
            } else if (strcmp(what, "score") == 0 && number < gNumber_of_net_players) {
                gNet_players[number].score++;
            } else if (strcmp(what, "check") == 0 && number < gNumber_of_net_players) {
                PassCheckpoint(number);
            } else if (strncmp(what, "press", 5) == 0 && strlen(what) == 6 && number >= 0 && number < MAX_SEATS) {
                // pressa_1: A on the controller of player 1 (from 0), for a fifth of a second; also b (repair), x, y (recover), m (map), l (the developer wheel, held), h (horn), r (the messages, held, a few down), u (the same, one up), n (the same, without the stick), and s = Start
                // (once more after a second, which closes the menu)
                static const char letters[] = "abxysmlhrun";
                static const unsigned buttons[] = { eGamepad_a, eGamepad_b, eGamepad_x, eGamepad_y, eGamepad_start, eGamepad_back, eGamepad_left_shoulder, eGamepad_left_stick, eGamepad_right_shoulder, eGamepad_right_shoulder, eGamepad_right_shoulder };
                const char* letter = strchr(letters, what[5]);

                gLab_buttons[number].buttons = letter != NULL ? buttons[letter - letters] : 0;
                gLab_buttons[number].until = gLab_time + (strchr("lrun", what[5]) != NULL ? 2500.0 : 200.0);
                gLab_buttons[number].stick = what[5];
            } else if (strcmp(what, "key") == 0) { // the key with this scan code, for a tenth of a second
                gLab_key = number;
                gLab_key_until = gLab_time + 100.0;
            } else if (strcmp(what, "pull") == 0 && number >= 0 && number < MAX_SEATS) {
                Devices_Unplugged(eDevice_gamepad, number == 0 ? (void*)&gLab_steer : (void*)&gLab_pads[number]);
            } else if (strcmp(what, "replay") == 0) { // the player's wish, or back to the race
                if (gAction_replay_mode) {
                    ToggleReplay();
                } else {
                    int from = Seat_Switch(number);

                    ToggleReplay();
                    Seat_Switch(from);
                }
            } else if (strcmp(what, "fps") == 0) {
                Lab_ShowFps();
            } else if (strcmp(what, "cut") == 0) { // for so many seconds
                Udp_Cut(number * 1000);
            } else if (strcmp(what, "address") == 0) {
                NetOnline_ChangeAddress();
            } else if (strcmp(what, "gone") == 0 && number < gNumber_of_net_players) {
                Net_PlayerLeaves(number);
            } else if (strcmp(what, "throw") == 0) {
                Net_ThrowOut(number);
            } else if (strcmp(what, "kick") == 0) {
                NetOnline_Kick(number);
            } else if (strcmp(what, "abandon") == 0) {
                gAbandon_game = 1;
            } else if (strcmp(what, "leave") == 0) {
                gProgram_state.prog_status = eProg_idling;
            } else {
                fprintf(stderr, "LAB_DO: what is \"%s\"?\n", what);
                exit(4);
            }
        }
        p = strchr(p, ',');
        if (p != NULL) {
            p++;
        }
    }
    done = seconds;
}

// LAB_TEXTS=1: prints what the players are told
void Lab_Text(const char* pText) {

    if (getenv("LAB_TEXTS") != NULL && pText[0] != '\0') {
        printf("%8.3f  TEXT %d: %s\n", gLab_race_start < 0.0 ? 0.0 : ((RealTime() ? Perf_NowMs() - gLab_real : gLab_time) - gLab_race_start) / 1000.0, gSeat_active, pText);
    }
}

// With several players (--local-players): a line whenever the state of one of them changes
static void ShowPlayers(void) {
    static char shown[6][200];
    char line[200];
    int seat;
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        tNet_game_player_info* p = &gNet_players[i];

        seat = Session_SeatOfPlayer(i);
        snprintf(line, sizeof(line), "%d %s: seat %d, car %d, status %d, %s%s%sgames %d, won %d, points %d%s", i, p->player_name, seat, p->car_index, p->player_status,
            seat >= 0 && SEAT_VALUE(int, seat, gShow_peds_on_map) ? "pedestrians on the map, " : "", p->car->knackered ? "wrecked, " : "", p->car->disabled ? "not in the race, " : "", p->played, p->won, p->games_score,
            seat >= 0 && SEAT_VALUE(tU32, seat, gRace_finished) ? ", finished" : "");
        if (strcmp(line, shown[i]) != 0) {
            Text_Copy(shown[i], sizeof(shown[i]), line);
            setvbuf(stdout, NULL, _IOLBF, 0);
            printf("%8.3f  %s  (score %d, at %.2f %.2f %.2f, credits %d, reason %d)\n", gLab_race_start < 0.0 ? 0.0 : (gLab_time - gLab_race_start) / 1000.0, line, p->score,
                p->car->car_master_actor->t.t.mat.m[3][0], p->car->car_master_actor->t.t.mat.m[3][1], p->car->car_master_actor->t.t.mat.m[3][2],
                seat >= 0 ? SEAT_VALUE(int, seat, gProgram_state.credits_earned) : 0, seat >= 0 ? (int)SEAT_VALUE(tRace_over_reason, seat, gRace_over_reason) : 0);
        }
    }
}

void Lab_BeforeFrame(void) {
    const tDrive_row* now;
    const tDrive_row* before;
    double every = Setting("LAB_RESYNC", WIDE_TICK_MS);
    int start;
    int gap;

    VisitSeats();
    GiveControllers();
    DoThings();
    ShowPlayers();
    if (gRow < 1) {
        return;
    }
    now = &gRows[gRow];
    before = &gRows[gRow - 1];
    start = gLast_sync < 0.0;
    gap = before->game_ms + before->frame_ms != now->game_ms; // a menu, or a long stop
    if (start || gap) {
        gRace_start = gLast_tick_count - now->game_ms;
        gLast_mechanics_time = now->game_ms + (gap ? 0 : before->ahead_ms);
    }
    if (start || gap || (every > 0.0 && gLab_time - gLast_sync >= every)) {
        DriveLog_Apply(before, start);
        gLast_sync = gLab_time;
    }
    DriveLog_ApplyOthers(before);
}

int Lab_Pick(const char* pName, int pCount) {
    int n = (int)Setting(pName, 0);
    const char* replay = getenv("LAB_REPLAY");

    if (replay != NULL && !Replaying()) {
        gRow_count = DriveLog_Load(replay, &gRows, DriveSetting);
        if (gRow_count < 3) {
            fprintf(stderr, "%s is not a drive\n", replay);
            exit(4);
        }
    }
    if (Replaying()) {
        n = strcmp(pName, "LAB_RACE") == 0 ? gDrive_race : gDrive_car;
    }

    return n >= 0 && n < pCount ? n : 0;
}

// LAB_REALTIME=1: the clock is the real one, for copies that play with each other over the network
static int RealTime(void) {
    static int on = -1;

    if (on < 0) {
        on = Setting("LAB_REALTIME", 0.0) != 0.0;
        gLab_real = Perf_NowMs() - gLab_time;
    }
    return on;
}

static br_uint_32 Lab_GetTicks(void) {
    if (RealTime()) {
        return (br_uint_32)(Perf_NowMs() - gLab_real);
    }
    // Code that waits for the time to pass without drawing would wait for ever
    // (the fades before the race do little else, so they need not take long)
    if (++gLab_reads > (gLab_waits || gLab_race_start < 0.0 || !gProgram_state.racing ? 20 : 20000)) {
        gLab_reads = 0;
        gLab_waits = 1;
        gLab_time += 1.0;
    }
    return (br_uint_32)(gLab_time + gLab_late);
}

// The game waits for the button to be let go without drawing anything: with the real clock gLab_time stands still then
static int MenuHolds(void) {
    return (RealTime() ? Perf_NowMs() - gLab_real : gLab_time) < gLab_menu_until;
}

static void RealSleep(double pMs) {
#ifdef _WIN32
    Sleep((DWORD)pMs);
#else
    usleep((unsigned)(pMs * 1000.0));
#endif
}

static void Lab_Sleep(br_uint_32 pMs) {
    if (RealTime()) {
        RealSleep(pMs);
        return;
    }
    gLab_time += pMs;
}

// LAB_DRIVE is a list of "second:steer:gas", in force from that second of the race on: "0:0:0.1,3:0.2:0.1"
static void ScriptOf(const char* s, double pSeconds, double* pSteer, double* pGas) {
    double t, steer, gas;

    while (s != NULL && sscanf(s, "%lf:%lf:%lf", &t, &steer, &gas) == 3) {
        if (pSeconds >= t) {
            *pSteer = steer;
            *pGas = gas;
        }
        s = strchr(s, ',');
        if (s != NULL) {
            s++;
        }
    }
}

// LAB_CHASE=<player>: the first player here steers at that car; the gas is still what LAB_DRIVE says
static void Chase(void) {
    const char* s = getenv("LAB_CHASE");
    br_matrix34* me;
    br_matrix34* them;
    double x, z, ahead, side;
    int i = s != NULL ? atoi(s) : -1;

    if (i < 0 || i >= gNumber_of_net_players || gNet_players[i].car == NULL || gNet_players[i].car == &gProgram_state.current_car || gProgram_state.current_car.car_master_actor == NULL) {
        return;
    }
    me = &gProgram_state.current_car.car_master_actor->t.t.mat;
    them = &gNet_players[i].car->car_master_actor->t.t.mat;
    x = them->m[3][0] - me->m[3][0];
    z = them->m[3][2] - me->m[3][2];
    ahead = -(x * me->m[2][0] + z * me->m[2][2]); // a car looks along its -z
    side = x * me->m[0][0] + z * me->m[0][2];
    gLab_steer = atan2(side, ahead) * 1.5;
    gLab_steer = gLab_steer > 1.0 ? 1.0 : gLab_steer < -1.0 ? -1.0
                                                            : gLab_steer;
}

static void Script(double pSeconds) {
    const char* s = getenv("LAB_DRIVE");
    char name[20];
    int i;

    ScriptOf(s != NULL ? s : "0:0:0.1,3:0.2:0.1", pSeconds, &gLab_steer, &gLab_gas);
    ScriptOf(getenv("LAB_LOOK"), pSeconds, &gLab_look_x, &gLab_look_y);
    for (i = 1; i < MAX_SEATS; i++) {
        snprintf(name, sizeof(name), "LAB_DRIVE_%d", i + 1);
        ScriptOf(getenv(name), pSeconds, &gLab_pads[i].steer, &gLab_pads[i].gas);
    }
    Chase();
}

static int Lab_ReadGamepad(void* pHandle, tHarness_gamepad* pState) {
    static int wiggle;
    static int wiggle_other[MAX_SEATS];
    int i;

    memset(pState, 0, sizeof(*pState));
    for (i = 0; i < MAX_SEATS; i++) {
        if (pHandle == &gLab_pads[i] || (i == 0 && pHandle == &gLab_steer)) {
            pState->buttons = MenuHolds() ? gLab_menu_buttons[i] : 0;
        }
        if ((pHandle == &gLab_pads[i] || (i == 0 && pHandle == &gLab_steer)) && (gLab_time < gLab_buttons[i].until || (gLab_buttons[i].buttons == eGamepad_start && gLab_time > gLab_buttons[i].until + 1000.0 && gLab_time < gLab_buttons[i].until + 1200.0))) {
            pState->buttons = gLab_buttons[i].buttons;
            if (pState->buttons == eGamepad_left_shoulder && getenv("LAB_WHEEL") != NULL && gLab_time > gLab_buttons[i].until - 1500.0) { // points at this item
                pState->right_x = sinf(atoi(getenv("LAB_WHEEL")) * 0.785398f);
                pState->right_y = -cosf(atoi(getenv("LAB_WHEEL")) * 0.785398f);
            }
            if (pState->buttons == eGamepad_right_shoulder && gLab_time > gLab_buttons[i].until - 2000.0 && gLab_time < gLab_buttons[i].until - 1200.0) {
                pState->right_y = gLab_buttons[i].stick == 'r' ? 1.0f : 0.0f; // down the list of messages
                if (gLab_buttons[i].stick == 'u' && gLab_time < gLab_buttons[i].until - 1880.0) {
                    pState->right_y = -1.0f;
                }
            }
        }
        if (i > 0 && pHandle == &gLab_pads[i]) {
            if (gLab_race_start >= 0.0) {
                pState->left_x = (float)gLab_pads[i].steer;
                pState->right_trigger = gLab_pads[i].gas > 0.0 ? (float)gLab_pads[i].gas : 0.0f;
                pState->left_trigger = gLab_pads[i].gas < 0.0 ? (float)-gLab_pads[i].gas : 0.0f;
                if (wiggle_other[i] < 4) {
                    pState->right_trigger = wiggle_other[i]++ & 1 ? 1.0f : 0.0f;
                }
            }
            return 1;
        }
    }
    if (Replaying()) {
        const tDrive_row* r = gRow >= 1 ? &gRows[gRow] : &gRows[FirstRow()];

        if (gRow < 1) {
            if (r->pad_active) {
                pState->right_trigger = wiggle++ & 1 ? 1.0f : 0.0f;
            }
            return r->pad;
        }
        pState->left_x = r->pad_axis[0];
        pState->left_y = r->pad_axis[1];
        pState->right_x = r->pad_axis[2];
        pState->right_y = r->pad_axis[3];
        pState->left_trigger = r->pad_axis[4];
        pState->right_trigger = r->pad_axis[5];
        pState->buttons = (unsigned)r->pad_buttons & ~(unsigned)eGamepad_start;
        return r->pad;
    }
    if (gLab_race_start >= 0.0) {
        pState->left_x = (float)gLab_steer;
        if (getenv("LAB_LOOK") != NULL) {
            pState->right_x = (float)gLab_look_x;
            pState->right_y = (float)gLab_look_y;
        }
        pState->right_trigger = gLab_gas > 0.0 ? (float)gLab_gas : 0.0f;
        pState->left_trigger = gLab_gas < 0.0 ? (float)-gLab_gas : 0.0f;
        if (wiggle < 4) {
            pState->right_trigger = wiggle++ & 1 ? 1.0f : 0.0f; // the game switches to the controller when it is moved
        }
    }
    return 1;
}

static double Degrees(double x, double z) {
    return atan2(x, z) * 180.0 / 3.14159265358979;
}

static int gLab_same, gLab_other;

static unsigned Checksum(const br_pixelmap* pPicture) {
    unsigned sum = 2166136261u;
    int bytes = pPicture->type == BR_PMT_INDEX_8 ? pPicture->width : pPicture->row_bytes;
    int x;
    int y;

    for (y = 0; y < pPicture->height; y++) {
        const unsigned char* row = (const unsigned char*)pPicture->pixels + y * pPicture->row_bytes;

        for (x = 0; x < bytes; x++) {
            sum = (sum ^ row[x]) * 16777619u;
        }
    }
    return sum;
}

// LAB_PICTURE=<file name start>: the picture of every LAB_PICTURE_EVERY seconds, in the colours of the race
static void SavePicture(const br_pixelmap* pPicture, double pSeconds) {
    static double next;
    const br_colour* colours = gRender_palette->pixels;
    char name[500];
    FILE* f;
    int x;
    int y;

    if (pSeconds < next || pPicture->type != BR_PMT_INDEX_8 || Setting("LAB_PICTURE_EVERY", 0.0) <= 0.0) {
        return;
    }
    snprintf(name, sizeof(name), "%s%07.3f.ppm", getenv("LAB_PICTURE"), pSeconds);
    next += Setting("LAB_PICTURE_EVERY", 0.0);
    f = fopen(name, "wb");
    if (f == NULL) {
        return;
    }
    fprintf(f, "P6 %d %d 255\n", pPicture->width, pPicture->height);
    for (y = 0; y < pPicture->height; y++) {
        for (x = 0; x < pPicture->width; x++) {
            br_colour c = colours[((const unsigned char*)pPicture->pixels)[y * pPicture->row_bytes + x]];

            fputc(BR_RED(c), f);
            fputc(BR_GRN(c), f);
            fputc(BR_BLU(c), f);
        }
    }
    fclose(f);
}

// LAB_DRAWS: the pictures of the frame that were drawn before (pReal 0) have to be the same as the real one, to the pixel. This is compared
// within one run, as two runs of the game differ in a few pixels.
void Lab_Drawn(br_pixelmap* pPicture, int pReal) {
    static unsigned sums[8];
    static int count;
    static unsigned char* copy; // LAB_SHOW=1: prints the pixels that differ from the last picture before
    int i;

    if (gCamTune.draw_times < 2.0 || count == 8) {
        return;
    }
    if (!pReal) {
        sums[count++] = Checksum(pPicture);
        if (getenv("LAB_SHOW") != NULL) {
            if (copy == NULL) {
                copy = malloc((size_t)pPicture->row_bytes * pPicture->height);
            }
            if (copy != NULL) {
                memcpy(copy, pPicture->pixels, (size_t)pPicture->row_bytes * pPicture->height);
            }
        }
        return;
    }
    for (i = 0; i < count; i++) {
        gLab_same += sums[i] == Checksum(pPicture);
        gLab_other += sums[i] != Checksum(pPicture);
    }
    if (copy != NULL && count > 0 && sums[count - 1] != Checksum(pPicture)) {
        printf("%.3f:", (gLab_time - gLab_race_start) / 1000.0);
        for (i = 0; i < pPicture->row_bytes * pPicture->height; i++) {
            if (copy[i] != ((unsigned char*)pPicture->pixels)[i]) {
                printf(" %d,%d %d>%d", i % pPicture->row_bytes, i / pPicture->row_bytes, copy[i], ((unsigned char*)pPicture->pixels)[i]);
            }
        }
        printf("\n");
    }
    count = 0;
}

static int gLab_views, gLab_views_wrong;

void Lab_View(br_pixelmap* pWhole, int pX, int pY, int pWidth, int pHeight, int pBegin) {
    static unsigned char* copy;
    static int left, top, right, bottom;
    size_t size = (size_t)pWhole->row_bytes * pWhole->height;
    const unsigned char* now = pWhole->pixels;
    int wrong = 0;
    int x;
    int y;

    if (Setting("LAB_SPEED", 0.0) != 0.0) {
        return; // the check takes longer than drawing a small view
    }
    if (copy == NULL && (copy = malloc(size)) == NULL) {
        return;
    }
    if (pBegin) {
        memcpy(copy, now, size);
        left = pX;
        top = pY;
        right = pX + pWidth;
        bottom = pY + pHeight;
        return;
    }
    gLab_views++;
    for (y = 0; y < pWhole->height; y++) {
        for (x = 0; x < pWhole->row_bytes; x++) {
            if ((x < left || x >= right || y < top || y >= bottom) && copy[y * pWhole->row_bytes + x] != now[y * pWhole->row_bytes + x]) {
                if (wrong++ == 0 && gLab_views_wrong < 20) {
                    printf("%.3f: seat %d drew outside its view %d,%d to %d,%d: at %d,%d\n", (gLab_time - gLab_race_start) / 1000.0, gSeat_active, left, top, right, bottom, x, y);
                }
            }
        }
    }
    gLab_views_wrong += wrong != 0;
}

// Before the race. LAB_MENU: a list of "second:what" from the start of the program on, each for a tenth of a second: "3:a_1" is A on the
// controller of player 1 (from 0; also b, x, y, s = Start, u, d, l, r = the directions), "4:key_57" the key with that scan code.
// LAB_MENU_PICTURE=<file name start>: the picture of every LAB_MENU_EVERY seconds
// LAB_MENU_RACE: the same with the seconds since the first race began, for the menus in it and after it
static void Menus(const br_pixelmap* pPicture) {
    static double next;
    static const char letters[] = "abxysudlr";
    static const unsigned buttons[] = { eGamepad_a, eGamepad_b, eGamepad_x, eGamepad_y, eGamepad_start, eGamepad_dpad_up, eGamepad_dpad_down, eGamepad_dpad_left, eGamepad_dpad_right };
    const char* p = getenv(gLab_race_start < 0.0 ? "LAB_MENU" : "LAB_MENU_RACE");
    double seconds = (gLab_time - 1000.0) / 1000.0;
    double at_now = gLab_race_start < 0.0 ? seconds : (gLab_time - gLab_race_start) / 1000.0;

    gLab_menu_until = gLab_time + 200.0;
    memset(gLab_menu_buttons, 0, sizeof(gLab_menu_buttons));
    memset(gLab_menu_keys, 0, sizeof(gLab_menu_keys));
    memset(gLab_keyboards, 0, sizeof(gLab_keyboards));
    while (p != NULL && *p != '\0') {
        double at = 0.0;
        double held = 0.1;
        char what[8] = "";
        int number = 0;

        if (sscanf(p, "%lf:%7[a-z]_%d+%lf", &at, what, &number, &held) >= 3 && at_now >= at && at_now < at + held) {
            if (strcmp(what, "key") == 0) {
                gLab_menu_keys[(number >> 5) & 7] |= 1u << (number & 31);
            } else if (strcmp(what, "kone") == 0 || strcmp(what, "ktwo") == 0) { // a keyboard of its own
                gLab_keyboards[what[1] == 't'][(number >> 5) & 7] |= 1u << (number & 31);
                gLab_menu_keys[(number >> 5) & 7] |= 1u << (number & 31);
            } else if (strcmp(what, "pull") == 0) {
                Devices_Unplugged(eDevice_gamepad, number == 0 ? (void*)&gLab_steer : (void*)&gLab_pads[number]);
            } else if (number >= 0 && number < MAX_SEATS && strchr(letters, what[0]) != NULL) {
                gLab_menu_buttons[number] |= buttons[strchr(letters, what[0]) - letters];
            }
        }
        p = strchr(p, ',');
        if (p != NULL) {
            p++;
        }
    }
    for (int k = 0; k < COUNT_OF(gLab_keyboards); k++) {
        static br_uint_32 before[COUNT_OF(gLab_keyboards)][8];

        for (int key = 1; key < 256; key++) {
            if (((gLab_keyboards[k][key >> 5] ^ before[k][key >> 5]) >> (key & 31)) & 1) {
                Keyboards_Key(&gLab_keyboards[k], key, (gLab_keyboards[k][key >> 5] >> (key & 31)) & 1);
            }
        }
        memcpy(before[k], gLab_keyboards[k], sizeof(before[k]));
    }
    // the screen after a race in a game with several players waits for a button
    if (p == NULL && getenv("LAB_MENU_RACE") == NULL && gLab_race_start >= 0.0 && !gProgram_state.racing && Session_IsMultiplayer()
        && fmod(gLab_time, 1000.0) < 100.0) {
        gLab_menu_buttons[0] |= eGamepad_a;
    }
    if (getenv("LAB_MENU_PICTURE") != NULL && seconds >= next && pPicture->type == BR_PMT_INDEX_8) {
        char name[500];
        FILE* f;
        int x, y;

        next = seconds + Setting("LAB_MENU_EVERY", 1.0);
        snprintf(name, sizeof(name), "%s%07.3f.ppm", getenv("LAB_MENU_PICTURE"), seconds);
        f = fopen(name, "wb");
        if (f != NULL) {
            fprintf(f, "P6 %d %d 255\n", pPicture->width, pPicture->height);
            for (y = 0; y < pPicture->height; y++) {
                for (x = 0; x < pPicture->width; x++) {
                    br_colour c = gLab_palette[((const unsigned char*)pPicture->pixels)[y * pPicture->row_bytes + x]];

                    fputc((c >> 16) & 0xff, f);
                    fputc((c >> 8) & 0xff, f);
                    fputc(c & 0xff, f);
                }
            }
            fclose(f);
        }
    }
    if (seconds > Setting("LAB_MENU_SECONDS", 1000.0)) {
        exit(0);
    }
}

// In a network game: <LAB_OUT>.net, one line per player and frame: where this copy shows them at which moment of the race
static void WriteNet(void) {
    static FILE* f;
    char name[500];
    tNet_car_stats s;
    int i;

    if (!Session_IsOnline() || getenv("LAB_OUT") == NULL) {
        return;
    }
    if (f == NULL) {
        snprintf(name, sizeof(name), "%s.net", getenv("LAB_OUT"));
        f = fopen(name, "w");
        if (f == NULL) {
            return;
        }
        fprintf(f, "race_ms,player,here,x,y,z,yaw,px,pz,speed,news,age,corrected,worst,jumps,offset,credits,disabled\n");
    }
    for (i = 0; i < gNumber_of_net_players; i++) {
        tCar_spec* c = gNet_players[i].car;
        br_matrix34* m = &c->car_master_actor->t.t.mat;

        NetCars_Stats((tCollision_info*)c, &s);
        fprintf(f, "%d,%s,%d,%.4f,%.4f,%.4f,%.3f,%.4f,%.4f,%.2f,%d,%d,%.3f,%.3f,%d,%.3f,%d,%d\n", (int)(gLast_tick_count - gRace_start), gNet_players[i].player_name, Session_SeatOfPlayer(i),
            m->m[3][0] * WORLD_SCALE, m->m[3][1] * WORLD_SCALE, m->m[3][2] * WORLD_SCALE, Degrees(m->m[2][0], m->m[2][2]), c->oldmat.m[3][0], c->oldmat.m[3][2], c->speedo_speed * 2236.94,
            s.news, s.age, s.corrected, s.worst, s.jumps, s.offset, gNet_players[i].score, c->disabled);
    }
    fflush(f);
}

// Games with several players: <LAB_OUT>.cars, the computer's cars as this copy has them, every LAB_CARS_EVERY ms (500)
static void WriteOpponents(void) {
    static FILE* f;
    static int next;
    char name[500];
    int now = (int)(gLast_tick_count - gRace_start);
    int cat;
    int i;

    if (gNet_mode == eNet_mode_none || getenv("LAB_OUT") == NULL || now < next) {
        return;
    }
    next = now + (int)Setting("LAB_CARS_EVERY", 500.0);
    if (f == NULL) {
        snprintf(name, sizeof(name), "%s.cars", getenv("LAB_OUT"));
        f = fopen(name, "w");
        if (f == NULL) {
            return;
        }
        fprintf(f, "race_ms,car,file,x,y,z,mph,does,after,physics,wreck,worst,jumps,corrected,seen,actor\n");
    }
    for (cat = eVehicle_opponent; cat <= eVehicle_rozzer; cat++) {
        for (i = 0; i < GetCarCount(cat); i++) {
            const tOpponent_spec* o = cat == eVehicle_opponent ? &gProgram_state.AI_vehicles.opponents[i] : &gProgram_state.AI_vehicles.cops[i];
            tCar_spec* c = GetCarSpec(cat, i);
            tNet_game_player_info* after = o->current_objective == eOOT_pursue_and_twat ? NetPlayerFromCar(o->pursue_car_data.pursuee) : NULL;
            br_matrix34* m = &c->car_master_actor->t.t.mat;
            tNet_car_stats stats;
            int worst = 0;
            int j;

            for (j = 0; j < COUNT_OF(c->damage_units); j++) {
                worst = c->damage_units[j].damage_level > worst ? c->damage_units[j].damage_level : worst;
            }
            NetCars_Stats((tCollision_info*)c, &stats);
            fprintf(f, "%d,%x,%s,%.2f,%.2f,%.2f,%.1f,%d,%d,%d,%d,%d,%d,%.3f,%d,%d\n", now, c->car_ID, c->name, m->m[3][0], m->m[3][1], m->m[3][2], c->speedo_speed * 2236.94,
                (int)o->current_objective, after == NULL ? -1 : (int)(after - gNet_players), o->physics_me, c->knackered, worst, stats.jumps, stats.worst, !o->cheating, c->car_master_actor->render_style);
        }
    }
    fflush(f);
}

static void Swap(br_pixelmap* pBack_buffer) {
    double fps = Setting("LAB_FPS", 120.0);
    double jitter = Setting("LAB_JITTER", 0.0);
    double seconds;
    static unsigned noise = 1;

    gLab_waits = 0;
    if (gProgram_state.racing && gProgram_state.current_car.car_master_actor != NULL) {
        if (gLab_race_start < 0.0) {
            const char* name = getenv("LAB_OUT");

            // what happened before the race, and how often the clock was read for it, must not matter
            if (!RealTime()) {
                gLab_time = ceil(gLab_time / 1000.0) * 1000.0;
            }
            gLab_late = 0.0;
            gLab_reads = 0;
            noise = 1;
            gLab_race_start = gLab_time;
            gLab_out = fopen(name != NULL ? name : "lab.csv", "w");
            if (gLab_out == NULL) {
                exit(2);
            }
            fprintf(gLab_out, "t,frame_ms,tick_ms,car_yaw,car_x,car_y,car_z,cm_x,cm_z,cam_yaw,cam_x,cam_y,cam_z,dir_yaw,omega,wheel,speed,phys_yaw,follow,swing,pitch,roll,rec_t,rec_car_yaw,rec_cam_yaw,rec_x,rec_z%s\n", getenv("LAB_PICTURE") != NULL ? ",picture" : "");
            gCamTune.draw_times = Setting("LAB_DRAWS", 1.0); // CamTune_Set would show a message
        }
        seconds = (gLab_time - gLab_race_start) / 1000.0;
        {
            tCar_spec* c = &gProgram_state.current_car;
            br_matrix34* m = &c->car_master_actor->t.t.mat;
            br_matrix34* k = &gCamera->t.t.mat;

            fprintf(gLab_out, "%.4f,%u,%u,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.5f,%.5f,%.6f,%.6f", gLab_time - gLab_race_start, gFrame_period, gTick_period,
                Degrees(m->m[2][0], m->m[2][2]), m->m[3][0], m->m[3][1], m->m[3][2], c->pos.v[0], c->pos.v[2],
                Degrees(k->m[2][0], k->m[2][2]), k->m[3][0], k->m[3][1], k->m[3][2],
                Degrees(-c->direction.v[0], -c->direction.v[2]), c->omega.v[1], c->curvature, c->speedo_speed * 2236.94, // about mph
                Degrees(c->oldmat.m[2][0], c->oldmat.m[2][2]), gCamFrame.d_follow, gCamFrame.d_swing, asin(m->m[2][1]) * 57.29578, asin(m->m[0][1]) * 57.29578);
            if (gRow >= 1) {
                const tDrive_row* r = &gRows[gRow];

                fprintf(gLab_out, ",%.3f,%.6f,%.6f,%.6f,%.6f", (double)(r->game_ms - gRows[0].game_ms), Degrees(r->drawn_axis.v[0], r->drawn_axis.v[2]),
                    Degrees(r->cam_axis.v[0], r->cam_axis.v[2]), r->drawn_pos.v[0], r->drawn_pos.v[2]);
            } else {
                fprintf(gLab_out, ",,,,,");
            }
            if (getenv("LAB_PICTURE") != NULL) {
                fprintf(gLab_out, ",%08x", Checksum(pBack_buffer));
                SavePicture(pBack_buffer, seconds);
            }
            fprintf(gLab_out, "\n");
        }
        WriteNet();
        WriteOpponents();
        Script(seconds);
        if (Replaying()) {
            if (gRow < 1) {
                gLab_time = floor(gLab_time);
                if (++gWarm_up > 6) {
                    gRow = FirstRow();
                    gLast_sync = -1.0;
                }
            } else {
                gRow++;
            }
        }
        if (Replaying() ? gRow >= gRow_count || seconds > Setting("LAB_SECONDS", 1000.0) : seconds > Setting("LAB_SECONDS", 10.0)) {
            if (getenv("LAB_SAVE") != NULL) {
                char name[400];

                if (strcmp(getenv("LAB_SAVE"), "telemetry") == 0) {
                    double t = Perf_NowMs();
                    double t2;

                    DriveLog_Save(name, sizeof(name)); // as the developer wheel does
                    t2 = Perf_NowMs();
                    printf("%s: the game waited %.2f ms", name, t2 - t);
                    DriveLog_Save(name, sizeof(name));
                    printf(", a second one: %s\n", name);
                } else {
                    printf("saved %d frames\n", DriveLog_SaveTo(getenv("LAB_SAVE")));
                }
            }
            if (gCamTune.draw_times >= 2.0) {
                printf("drawn again: %d pictures the same, %d different\n", gLab_same, gLab_other);
            }
            for (int i = 0; i < gSeat_count && Session_IsMultiplayer(); i++) {
                int damage = 0;

                for (int k = 0; k < (int)(sizeof(gSeat_cars[i].damage_units) / sizeof(gSeat_cars[i].damage_units[0])); k++) {
                    damage += gSeat_cars[i].damage_units[k].damage_level;
                }
                printf("player %d: killed %d, earned %d, lost %d, damage %d, power-ups %d%d%d\n", i + 1, SEAT_VALUE(int, i, gProgram_state.peds_killed),
                    SEAT_VALUE(int, i, gProgram_state.credits_earned), SEAT_VALUE(int, i, gProgram_state.credits_lost), damage,
                    gSeat_cars[i].power_up_levels[0], gSeat_cars[i].power_up_levels[1], gSeat_cars[i].power_up_levels[2]);
            }
            if (gLab_views > 0) {
                printf("%d views drawn, %d with something outside\n", gLab_views, gLab_views_wrong);
            }
            if (Setting("LAB_SPEED", 0.0) != 0.0) {
                Perf_WriteParts(stdout);
            }
            fclose(gLab_out);
            exit(0);
        }
    }
    if (!gProgram_state.racing || getenv("LAB_MENU_RACE") != NULL) {
        Menus(pBack_buffer);
    }
    if (gRow >= 1) {
        gLab_time += gRows[gRow].frame_ms;
        gLab_reads = 0;
        return;
    }
    gLab_time += 1000.0 / fps;
    if (RealTime()) {
        double now = Perf_NowMs() - gLab_real;

        if (gLab_time > now) {
            RealSleep(gLab_time - now);
        } else {
            gLab_time = now;
        }
        return;
    }
    noise = noise * 1664525u + 1013904223u;
    gLab_late = jitter * ((noise >> 8) % 1000) / 1000.0;
    gLab_reads = 0;
}

// With LAB_SPEED the real time is measured: what an average frame costs this computer, by parts
static void Lab_Swap(br_pixelmap* pBack_buffer) {
    int on = Setting("LAB_SPEED", 0.0) != 0.0;

    if (on) {
        Perf_SetEnabled(1);
    }
    Perf_SwapBegin();
    Swap(pBack_buffer);
    Perf_SwapEnd();
}

static void Nothing(void) {
}

static int Lab_SetWindowPos(void* hWnd, int x, int y, int nWidth, int nHeight) {
    return 0;
}

static int Lab_ShowCursor(int pShow) {
    return 0;
}

static void (*gLab_key_handler)(void);

static int Lab_SeparateKeyboards(void) {

    return getenv("LAB_KEYBOARDS") != NULL;
}

static void Lab_SetKeyHandler(void (*pHandler)(void)) {
    gLab_key_handler = pHandler;
}

// Tells the menus about the keys of LAB_MENU, as a window would when one is pressed
static void Lab_ProcessWindowMessages(void) {
    if (gLab_key_handler != NULL && (gLab_time < gLab_key_until + 200.0 || getenv("LAB_MENU") != NULL || getenv("LAB_MENU_RACE") != NULL)) {
        gLab_key_handler();
    }
}

static void Lab_GetKeyboardState(br_uint_32* pBuffer) {
    if (MenuHolds()) {
        memcpy(pBuffer, gLab_menu_keys, 32);
    } else {
        memset(pBuffer, 0, 32);
    }
    if (gLab_time < gLab_key_until) {
        pBuffer[(gLab_key >> 5) & 7] |= 1u << (gLab_key & 31);
    }
    if (Replaying() && gRow >= 1) {
        memcpy(pBuffer, gRows[gRow].keys, 32);
        pBuffer[0] &= ~(1u << 1); // not Escape
    }
}

static int Lab_GetMouse(int* pA, int* pB) {
    *pA = 0;
    *pB = 0;
    return 0;
}

static int Lab_ShowErrorMessage(char* pTitle, char* pMessage) {
    fprintf(stderr, "%s: %s\n", pTitle, pMessage);
    exit(3);
}

static void Lab_CreateWindow(const char* pTitle, int pWidth, int pHeight, tHarness_window_type pType) {
}

static void Lab_PaletteChanged(br_colour pEntries[256]) {
    memcpy(gLab_palette, pEntries, sizeof(gLab_palette));
}

static void Lab_GetViewport(int* pX, int* pY, float* pWidth, float* pHeight) {
    *pX = *pY = 0;
    *pWidth = *pHeight = 1.0f;
}

static int Lab_Init(tHarness_platform* pPlatform) {
    static char name[20];
    int i;

    pPlatform->ProcessWindowMessages = Lab_ProcessWindowMessages;
    pPlatform->Sleep = Lab_Sleep;
    pPlatform->GetTicks = Lab_GetTicks;
    pPlatform->ShowCursor = Lab_ShowCursor;
    pPlatform->SetWindowPos = Lab_SetWindowPos;
    pPlatform->DestroyWindow = Nothing;
    pPlatform->SetKeyHandler = Lab_SetKeyHandler;
    pPlatform->GetKeyboardState = Lab_GetKeyboardState;
    pPlatform->SeparateKeyboards = Lab_SeparateKeyboards;
    pPlatform->GetMousePosition = Lab_GetMouse;
    pPlatform->GetMouseButtons = Lab_GetMouse;
    pPlatform->ReadGamepad = Lab_ReadGamepad;
    if (Setting("LAB_PADS", 1.0) >= 1.0) { // 0: the keyboard alone, with the keys of LAB_MENU_RACE
        Devices_Plugged(eDevice_gamepad, &gLab_steer, "Lab");
    }
    for (i = 1; i < MAX_SEATS && (i < harness_game_config.local_players || i < (int)Setting("LAB_PADS", 1.0)); i++) {
        snprintf(name, sizeof(name), "Lab %d", i + 1);
        Devices_Plugged(eDevice_gamepad, &gLab_pads[i], name);
    }
    pPlatform->ShowErrorMessage = Lab_ShowErrorMessage;
    pPlatform->CreateWindow_ = Lab_CreateWindow;
    pPlatform->Swap = Lab_Swap;
    pPlatform->PaletteChanged = Lab_PaletteChanged;
    pPlatform->GetViewport = Lab_GetViewport;
    return 0;
}

const tPlatform_bootstrap LAB_bootstrap = {
    "lab",
    "No window, simulated time (development)",
    ePlatform_cap_software,
    Lab_Init,
};
