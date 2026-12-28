// dethrace-wide: the questions before a game with several players (joinscreen.h), in their order: together or over the network, who plays, which game, which cars

#include "joinscreen.h"
#include "cutscene.h"
#include "errors.h"
#include "flicplay.h"
#include "globvars.h"
#include "globvrpb.h"
#include "graphics.h"
#include "harness/config.h"
#include "harness/features.h"
#include "harness/text.h"
#include "harness/trace.h"
#include "intrface.h"
#include "joinparts.h"
#include "loading.h"
#include "netlink.h"
#include "network.h"
#include "newgame.h"
#include "pd/sys.h"
#include "seatinput.h"
#include "session.h"
#include "structur.h"
#include <stdio.h>
#include <string.h>

#ifdef DETHRACE_FIX_BUGS

int gJoin_again;                  // the same players set up another game
int gJoin_played;                 // the race before
static int gJoin_shared;          // these players play together with others at other computers
static int gJoin_network_pending; // the same, chosen while a race was running
tJoin_game gJoin_game;

// The first question, in the original's own way of asking

#define KINDS 3
#define KIND_HEIGHT 44
#define KIND_AREA(i)                                                                                                                                                 \
    {                                                                                                                                                                \
        { INSIDE_LEFT, 2 * INSIDE_LEFT }, { INSIDE_TOP + 1 + (i) * (KIND_HEIGHT + 1), (INSIDE_TOP + 1 + (i) * (KIND_HEIGHT + 1)) * 12 / 5 },                         \
        { INSIDE_RIGHT, 2 * INSIDE_RIGHT }, { INSIDE_TOP + (i + 1) * (KIND_HEIGHT + 1) - 1, (INSIDE_TOP + (i + 1) * (KIND_HEIGHT + 1) - 1) * 12 / 5 }, i, 0, 0, NULL \
    }

static void DrawKind(int pCurrent_choice, int pCurrent_mode) {
    static const char* const lines[KINDS][2] = {
        { "SPLIT SCREEN", "2 TO 4 PLAYERS AT THIS COMPUTER" },
        { "NETWORK", "YOU, AND PLAYERS AT OTHER COMPUTERS" },
        { "SPLIT SCREEN AND NETWORK", "2 TO 4 PLAYERS HERE, AND OTHERS AT OTHER COMPUTERS" },
    };
    int i, y;

    Join_DrawBackground("GAME WITH OTHERS");
    for (i = 0; i < KINDS; i++) {
        y = INSIDE_TOP + 1 + i * (KIND_HEIGHT + 1);
        Join_Frame(INSIDE_LEFT + 2, y + 1, INSIDE_RIGHT - 2, y + KIND_HEIGHT - 1, i == pCurrent_choice ? Split_PlayersColour(0, gCurrent_palette) : GREY);
        if (i == pCurrent_choice) {
            Join_Frame(INSIDE_LEFT + 3, y + 2, INSIDE_RIGHT - 3, y + KIND_HEIGHT - 2, Split_PlayersColour(0, gCurrent_palette));
        }
        Join_Centred(INSIDE_LEFT, INSIDE_RIGHT, y + 12, i == pCurrent_choice ? WHITE : GREY, lines[i][0]);
        Join_Centred(INSIDE_LEFT, INSIDE_RIGHT, y + 26, GREY, lines[i][1]);
    }
    Join_DrawHelp("", "");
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
    return result == 0 ? eJoin_started : result == 1 || result == 2 ? eJoin_network
                                                                    : eJoin_cancelled;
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
    if (Join_CarsScreen() != 1) {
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

    for (i = 0; i < MAX_SEATS; i++) { // without gaps, see Join_PlayersScreen
        if (gJoin[i].device != 0) {
            Text_Copy(names[count], sizeof(names[count]), gJoin[i].name);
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

// Typing. A keyboard types; a controller chooses from letters on the screen

#define LINES_MAX 2

static const char* CheckInternet(tLine* pLines) {

    Join_Centred(INSIDE_LEFT, INSIDE_RIGHT, 174, WHITE, "ONE MOMENT...");
    if (pLines[0].text[0] != '\0') { // a name may take a while
        PDScreenBufferSwap(0);
    }
    return NetOnline_SearchAt(pLines[0].text) ? NULL : "NO SUCH ADDRESS";
}

void JoinScreen_Internet(void) {
    tLine lines[LINES_MAX] = {
        { "ADDRESS OF A GAME ON THE INTERNET", 1, UDP_ADDRESS_TEXT, "" },
        { "PASSWORD, FOR JOINING AND FOR HOSTING", 0, sizeof(harness_game_config.net_password), "" },
    };

    Join_LoadPlayers();
    Text_Copy(lines[0].text, sizeof(lines[0].text), gJoin_address);
    snprintf(lines[1].text, lines[1].size, "%s", harness_game_config.net_password);
    if (Join_TypingScreen("ADDRESS AND PASSWORD", lines, 2, NULL, CheckInternet)) {
        Text_Copy(gJoin_address, sizeof(gJoin_address), lines[0].text);
        Text_Copy(harness_game_config.net_password, sizeof(harness_game_config.net_password), lines[1].text); // not saved
        Join_SavePlayers();
    }
}

const char* JoinScreen_InternetAddress(void) {

    return gJoin_address;
}

static const char* CheckPassword(tLine* pLines) {

    return pLines[0].text[0] != '\0' ? NULL : "THIS GAME NEEDS A PASSWORD";
}

int JoinScreen_AskPassword(const char* pWhy) {
    tLine line = { "PASSWORD OF THIS GAME", 0, sizeof(harness_game_config.net_password), "" };

    snprintf(line.text, line.size, "%s", harness_game_config.net_password);
    if (!Join_TypingScreen("PASSWORD", &line, 1, pWhy, CheckPassword)) {
        return 0;
    }
    Text_Copy(harness_game_config.net_password, sizeof(harness_game_config.net_password), line.text);
    return 1;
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
        NetDisposeGameDetails(game);
        gNet_link->close();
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

    Join_LoadPlayers();
    for (;;) {
        if (pSame_players && !Join_CheckDevices() && Join_CountPlayers(&i) >= 2) {
            LOG_INFO("another game with the same %d players", Join_CountPlayers(&i));
        } else if (!Join_PlayersScreen()) {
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
            result = Join_CarsScreen();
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
            Text_Copy(gJoin_game.names[gJoin_game.count], sizeof(gJoin_game.names[gJoin_game.count]), gJoin[i].name);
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

// The menu in a race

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
            Join_LoadPlayers();
            if (Join_PlayersScreen()) {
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
