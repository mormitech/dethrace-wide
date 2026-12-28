#include "devroster.h"
#ifdef DETHRACE_PLATFORM_LAB
#include "harness/lab.h"
#endif
#include "cutscene.h"
#include "gametype.h"
#include "globvars.h"
#include "globvrpb.h"
#include "graphics.h"
#include "harness/config.h"
#include "init.h"
#include "joinscreen.h"
#include "loading.h"
#include "newgame.h"
#include "pd/sys.h"
#include "racestrt.h"
#include "world.h"
#include <stdlib.h>
#include <time.h>

// dethrace-wide: -quickstart, --local-players, --host and --connect: from the command line straight into a race

static unsigned QuickRandom(unsigned pRange) {
    static unsigned seed;

    if (seed == 0) {
        seed = (unsigned)time(NULL) * 2654435761u + (unsigned)PDGetTotalTime();
    }
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % pRange;
}

static int QuickCar(void) {
    int i;

    for (i = 0; i < 100; i++) {
        int c = (int)QuickRandom((unsigned)gNumber_of_racers);

        if (gOpponents[c].car_file_name[0] != '\0') {
            return c;
        }
    }
    return -1;
}

// --local-players=N: a split screen game without the join screen; with --host others can join, --connect=address joins them
static int QuickStartLocalGame(int pPlayers) {
    tNet_game_type type;
    tNet_game_options options;
    int cars[MAX_SEATS];
    int race;
    int i;
    char names[MAX_SEATS][32];
    const char* own = harness_game_config.net_name[0] != '\0' ? harness_game_config.net_name : gProgram_state.player_name[0];

    for (i = 0; i < MAX_SEATS; i++) {
        snprintf(names[i], sizeof(names[i]), i == 0 ? "%.12s" : "%.12s %d", own, i + 1);
    }
    if (harness_game_config.net_connect[0] != '\0') {
        return JoinScreen_JoinGame(harness_game_config.net_connect, pPlayers, names);
    }
    if (harness_game_config.game_type >= 0 && harness_game_config.game_type < GameType_Count()) {
        gLast_game_type = harness_game_config.game_type;
    }
    GameType_ChooseLaps(harness_game_config.laps);
    LoadRaces(gRace_list, &gNumber_of_races, gLast_game_type);
    ReadNetGameChoices(&type, &options, &race);
#ifdef DETHRACE_PLATFORM_LAB
    race = Lab_Pick("LAB_RACE", gNumber_of_races);
    if (getenv("LAB_GRID") != NULL) {
        options.grid_start = atoi(getenv("LAB_GRID")); // 1: next to each other
    }
    if (getenv("LAB_RANDOM_CARS") != NULL) { // others in every race
        options.random_car_choice = 1;
        options.car_choice = eNet_car_all;
    }
#endif
    gCar_details = BrMemCalloc(gNumber_of_racers, sizeof(tCar_detail_info), kMem_net_car_spec);
    SetNetAvailability(&options);
    for (i = 0; i < pPlayers; i++) {
        cars[i] = PickARandomCar();
#ifdef DETHRACE_PLATFORM_LAB
        if (i == 0) {
            cars[i] = Lab_Pick("LAB_CAR", gNumber_of_racers);
        }
#endif
        gCar_details[cars[i]].ownership = eCar_owner_someone;
    }
    if (!JoinScreen_StartGame(type, &options, race, pPlayers, cars, harness_game_config.net_host ? names : NULL, harness_game_config.net_host)) {
        return 0;
    }
    gQuickstart_active = 1;
    gQuickstart_instant = !harness_game_config.net_host; // friends want the countdown
#ifdef DETHRACE_PLATFORM_LAB
    gQuickstart_instant = 1;
#endif
    return 1;
}

int QuickStartNewGame(void) {
    int car_index = -1;
    int i;

    if (gNumber_of_racers <= 0 || gNumber_of_races <= 0) {
        return 0;
    }
    if (harness_game_config.local_players > 1 || harness_game_config.net_host || harness_game_config.net_connect[0] != '\0') {
        return QuickStartLocalGame(harness_game_config.local_players);
    }
    car_index = QuickCar();
#ifdef DETHRACE_PLATFORM_LAB
    car_index = Lab_Pick("LAB_CAR", gNumber_of_racers);
#endif
    if (car_index < 0) {
        return 0;
    }
    gProgram_state.frank_or_anniness = eFrankie;
    StartLoadingScreen();
    AboutToLoadFirstCar();
    SwitchToRealResolution();
    LoadCar(gOpponents[car_index].car_file_name,
        eDriver_local_human,
        &gProgram_state.current_car,
        car_index,
        gProgram_state.player_name[gProgram_state.frank_or_anniness],
        &gOur_car_storage_space);
    SwitchToLoresMode();
    SetCarStorageTexturingLevel(&gOur_car_storage_space, GetCarTexturingLevel(), eCTL_full);
    gNet_mode = eNet_mode_none;
    InitGame(0);
    for (i = 0; i < COUNT_OF(gProgram_state.current_car.power_up_levels); i++) {
        gProgram_state.current_car.power_up_levels[i] = 5;
    }
    gProgram_state.cars_available[0] = car_index;
    gProgram_state.current_race_index = (int)QuickRandom((unsigned)gNumber_of_races);
#ifdef DETHRACE_PLATFORM_LAB
    gProgram_state.current_race_index = Lab_Pick("LAB_RACE", gNumber_of_races);
#endif
    gQuickstart_active = 1;
    gQuickstart_instant = 1;
    return 1;
}

// The grid screen without the screen: the player's car goes to the last slot
void QuickStartGrid(void) {

    SortOpponents();
    ActuallySwapOrder(gOur_starting_position, gCurrent_race.number_of_racers - 1);
}
