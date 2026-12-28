// dethrace-wide: opponents and cops in a game with several players (netopponents.h): choosing them, telling the others about them, and moving them there

#include "netopponents.h"
#include "brender.h"
#include "car.h"
#include "constants.h"
#include "crush.h"
#include "gametype.h"
#include "globvars.h"
#include "globvrkm.h"
#include "globvrpb.h"
#include "loading.h"
#include "netcars.h"
#include "netgame.h"
#include "network.h"
#include "opponent.h"
#include "raycast.h"
#include "session.h"
#include "spark.h"
#include "structur.h"
#include "utility.h"
#include "world.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define GRID_PLACES 8 // behind that there may be a wall, or no ground
#define KINDS 2       // opponents, cops
#define REST 500      // ms: how often a car that stands still is told about
#define FLAG_WRECK 1
#define FLAG_GONE 2
#define FLAG_LIFE 4 // and up: which car it is that this one has been, counted

typedef struct tNet_opponent {
    int index;
    br_matrix34 mat;
    tCar_spec* car;
} tNet_opponent;

static tNet_opponent gChosen[OPPONENT_COUNT];
static int gChosen_count;
static int gLoaded_count;
static int gLife[KINDS][COUNT_OF(gProgram_state.AI_vehicles.cops)];
static tU32 gTold[KINDS][COUNT_OF(gProgram_state.AI_vehicles.cops)];

static br_vector3* PlaceOf(br_matrix34* pMat) {

    return (br_vector3*)pMat->m[3];
}

// How far from everybody who has a place already, squared
static float Room(const br_vector3* pPlace, int pOpponents) {
    br_vector3 there;
    br_vector3 difference;
    float nearest = 1e9f;
    float d;
    int i;

    for (i = 0; i < gNumber_of_net_players + pOpponents; i++) {
        there = i < gNumber_of_net_players ? gNet_players[i].car->car_master_actor->t.t.translate.t : *PlaceOf(&gChosen[i - gNumber_of_net_players].mat);
        if (there.v[0] > 500.0f) {
            BrVector3Sub(&there, &there, &gDisabled_vector); // is not there yet, but will be
        }
        BrVector3Sub(&difference, &there, (br_vector3*)pPlace);
        difference.v[1] = 0.0f;
        d = BrVector3LengthSquared(&difference);
        nearest = d < nearest ? d : nearest;
    }
    return nearest;
}

static void ToTheGround(br_vector3* pPlace) {
    br_scalar above;
    br_scalar below;
    br_model* above_model;
    br_model* below_model;
    int above_face;
    int below_face;

    FindBestY(pPlace, gTrack_actor, 10.0f, &above, &below, &above_model, &below_model, &above_face, &below_face);
    if (above != 30000.0f) {
        pPlace->v[1] = above;
    } else if (below != -30000.0f) {
        pPlace->v[1] = below;
    }
}

static int PlaceOnGrid(br_matrix34* pMat, int pPlace, int pOpponents) {
    br_angle yaw = BrDegreeToAngle(gCurrent_race.initial_yaw);
    br_matrix34 turn;
    br_vector3 offset;
    br_vector3 place;

    // as in SetInitialPosition
    BrMatrix34RotateY(&turn, yaw);
    BrVector3Set(&offset, 0.0f - pPlace % 2, 0.0f, (pPlace / 2) * 2.0f + (pPlace % 2) * 0.4f);
    BrMatrix34ApplyV(&place, &offset, &turn);
    BrVector3Accumulate(&place, &gCurrent_race.initial_position);
    if (Room(&place, pOpponents) < 1.0f) {
        return 0;
    }
    ToTheGround(&place);
    BrMatrix34RotateY(pMat, yaw);
    BrVector3Copy(PlaceOf(pMat), &place);
    return 1;
}

static void PlaceOnRoad(br_matrix34* pMat, int pOpponents) {
    tIntelligent_vehicles* ai = &gProgram_state.AI_vehicles;
    br_matrix34 best;
    br_vector3 along;
    float room;
    float best_room = -1.0f;
    int i;

    BrMatrix34Identity(&best);
    BrVector3Copy(PlaceOf(&best), &gCurrent_race.initial_position);
    for (i = 0; i < 40 && best_room < 400.0f && ai->number_of_path_sections > 0; i++) {
        tPath_section* section = &ai->path_sections[IRandomBetween(0, ai->number_of_path_sections - 1)];
        br_vector3* from = &ai->path_nodes[section->node_indices[0]].p;
        br_vector3* to = &ai->path_nodes[section->node_indices[1]].p;
        br_vector3 place;

        if (section->type == ePST_cheat_only) {
            continue;
        }
        BrVector3Add(&place, from, to);
        BrVector3Scale(&place, &place, 0.5f);
        room = Room(&place, pOpponents);
        if (room > best_room) {
            best_room = room;
            BrVector3Sub(&along, to, from);
            BrMatrix34RotateY(&best, BrRadianToAngle(atan2f(-along.v[0], -along.v[2])));
            BrVector3Copy(PlaceOf(&best), &place);
        }
    }
    ToTheGround(PlaceOf(&best));
    *pMat = best;
}

static int Free(int pIndex, int pStrength) {
    int i;

    if (gOpponents[pIndex].strength_rating < 1 || gOpponents[pIndex].strength_rating > 5 || pIndex == 3 || pIndex == BIGAPC_OPPONENT_INDEX
        || (pStrength > 0 && gOpponents[pIndex].strength_rating != pStrength)) {
        return 0;
    }
    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gNet_players[i].car_index == pIndex) {
            return 0;
        }
    }
    for (i = 0; i < gChosen_count; i++) {
        if (gChosen[i].index == pIndex) {
            return 0;
        }
    }
    return 1;
}

static int PickOne(int pStrength) {
    int found[64];
    int count = 0;
    int i;

    for (i = 0; i < gNumber_of_racers && count < COUNT_OF(found); i++) {
        if (Free(i, pStrength)) {
            found[count++] = i;
        }
    }
    if (count == 0) {
        return pStrength > 0 ? PickOne(0) : -1;
    }
    return found[IRandomBetween(0, count - 1)];
}

void NetOpponents_Choose(void) {
    int band = gCurrent_race.suggested_rank >= 0 && gCurrent_race.suggested_rank < 100 ? gCurrent_race.suggested_rank / 10 : 0;
    int place = 0;
    int index;

    gChosen_count = 0;
    while (GameType_WithOpponents() && gChosen_count < OPPONENT_COUNT) {
        index = PickOne(gOpponent_mix[band][gChosen_count]);
        if (index < 0) {
            break;
        }
        while (place < GRID_PLACES && !PlaceOnGrid(&gChosen[gChosen_count].mat, place, gChosen_count)) {
            place++;
        }
        if (place >= GRID_PLACES) {
            PlaceOnRoad(&gChosen[gChosen_count].mat, gChosen_count);
        }
        gChosen[gChosen_count++].index = index;
    }
}

void NetOpponents_Tell(tNet_message_start_race* pMessage) {
    int i;

    pMessage->opponent_count = gChosen_count;
    for (i = 0; i < gChosen_count; i++) {
        pMessage->opponents[i].index = gChosen[i].index;
        pMessage->opponents[i].next_car_index = -1;
        pMessage->opponents[i].mat = gChosen[i].mat;
    }
}

void NetOpponents_Told(const tNet_message_start_race* pMessage) {
    int i;

    gChosen_count = pMessage->opponent_count;
    for (i = 0; i < gChosen_count; i++) {
        gChosen[i].index = pMessage->opponents[i].index;
        gChosen[i].mat = pMessage->opponents[i].mat;
    }
}

void NetOpponents_Load(void) {
    int i;

    if (!GameType_WithOpponents()) {
        gChosen_count = 0;
    }
    DisableNetService();
    for (i = 0; i < gChosen_count; i++) {
        tOpponent* who = &gOpponents[gChosen[i].index];

        gChosen[i].car = BrMemAllocate(sizeof(tCar_spec), kMem_oppo_car_spec);
        LoadCar(who->car_file_name, eDriver_oppo, gChosen[i].car, gChosen[i].index, who->name, &gTheir_cars_storage_space);
        BrMatrix34Copy(&gChosen[i].car->car_master_actor->t.t.mat, &gChosen[i].mat);
    }
    gLoaded_count = gChosen_count;
    if (gLoaded_count > 0) {
        SetCarStorageTexturingLevel(&gTheir_cars_storage_space, GetCarTexturingLevel(), eCTL_full);
    }
    ReenableNetService();
}

// After DisposeRace: that does the cops
void NetOpponents_Dispose(void) {
    int i;

    gProgram_state.AI_vehicles.number_of_opponents = 0;
    for (i = 0; i < gLoaded_count; i++) {
        DisposeCar(gChosen[i].car, gChosen[i].index);
        BrMemFree(gChosen[i].car);
        gChosen[i].car = NULL;
    }
    gLoaded_count = 0;
    gChosen_count = 0;
    ClearOutStorageSpace(&gTheir_cars_storage_space);
}

int NetOpponents_Count(void) {

    return gLoaded_count;
}

int NetOpponents_Index(int pOpponent) {

    return gChosen[pOpponent].index;
}

tCar_spec* NetOpponents_Car(int pOpponent) {

    return gChosen[pOpponent].car;
}

static int Known(int pCar_ID) {
    int kind = pCar_ID >> 8;

    return (kind == eVehicle_opponent || kind == eVehicle_rozzer) && (pCar_ID & 0xff) < GetCarCount(kind);
}

tPlayer_ID NetOpponents_IDOfCar(tCar_spec* pCar) {
    tNet_game_player_info* player = NetPlayerFromCar(pCar);

    return player != NULL ? player->ID : 0 - (tPlayer_ID)pCar->car_ID;
}

tCar_spec* NetOpponents_CarFromID(tPlayer_ID pID) {
    int id = (int)pID; // a tPlayer_ID has no sign, and the computer's cars are the negative ones

    if (id >= 0 || id < -0xffff || !Known(-id)) {
        return NULL;
    }
    return GetCarSpec(-id >> 8, -id & 0xff);
}

const char* NetOpponents_Name(tPlayer_ID pID) {
    tCar_spec* car = NetOpponents_CarFromID(pID);

    if (car == NULL || !CAR_SPEC_IS_OPPONENT(car)) {
        return GetMiscString(kMiscString_COP);
    }
    return gOpponents[car->index].abbrev_name;
}

static void SendOne(tOpponent_spec* pSpec, int pKind, int pNumber, tU32 pTime) {
    tCar_spec* car = pSpec->car_spec;
    tNet_message_cop_info* info;
    int i;

    if (pTime >= gTold[pKind][pNumber] && pTime - gTold[pKind][pNumber] < REST
        && (!pSpec->physics_me || BrVector3LengthSquared(&car->v) + BrVector3LengthSquared(&car->omega) < 1e-6f) && !pSpec->cheating) {
        return;
    }
    gTold[pKind][pNumber] = pTime;
    info = &NetGetBroadcastContents(NETMSGID_COPINFO, 0)->data.cop_info;
    info->ID = car->car_ID;
    info->time = pTime;
    GetReducedMatrix(&info->mat, &car->car_master_actor->t.t.mat);
    BrVector3Copy(&info->omega, &car->omega);
    BrVector3Copy(&info->v, &car->v);
    info->curvature = car->maxcurve != 0.0f ? car->curvature / car->maxcurve * 32767.0f : 0.0f;
    for (i = 0; i < COUNT_OF(info->damage); i++) {
        info->damage[i] = car->damage_units[i].damage_level;
    }
    for (i = 0; i < COUNT_OF(info->d); i++) {
        info->d[i] = (int)(car->oldd[i] / car->susp_height[i >> 1] * 255.0f); // as it is read
    }
    info->flags = (car->knackered ? FLAG_WRECK : 0) | (pSpec->finished_for_this_race ? FLAG_GONE : 0) | gLife[pKind][pNumber] * FLAG_LIFE;
    if (!pSpec->physics_me) {
        // It is moved along its road from picture to picture. In metres like the others, which the physics has done for them
        for (i = 0; i < 3; i++) {
            info->mat.translation.v[i] = car->car_master_actor->t.t.translate.t.v[i] * WORLD_SCALE;
        }
        BrVector3Set(&info->omega, 0.0f, 0.0f, 0.0f);
    }
}

void NetOpponents_Send(tU32 pTime) {
    int i;

    for (i = 0; i < GetCarCount(eVehicle_opponent); i++) {
        SendOne(&gProgram_state.AI_vehicles.opponents[i], 0, i, pTime);
    }
    for (i = 0; i < GetCarCount(eVehicle_rozzer); i++) {
        SendOne(&gProgram_state.AI_vehicles.cops[i], 1, i, pTime);
    }
}

void NetOpponents_Received(const tNet_message_cop_info* pInfo) {
    tCar_spec* c;
    int* life;
    int i;

    if (gNet_mode != eNet_mode_client || !Known(pInfo->ID)) {
        return;
    }
    c = GetCarSpec(pInfo->ID >> 8, pInfo->ID & 0xff);
    if (c == NULL || c->message.time > pInfo->time) {
        return;
    }
    life = &gLife[pInfo->ID >> 8 == eVehicle_rozzer][pInfo->ID & 0xff];
    if (*life != pInfo->flags / FLAG_LIFE) {
        *life = pInfo->flags / FLAG_LIFE;
        c->knackered = 0;
        TotallyRepairACar(c);
        NetCars_Forget((tCollision_info*)c);
    }
    c->message.time = pInfo->time;
    c->message.type = NETMSGID_MECHANICS;
    c->message.mat = pInfo->mat;
    BrVector3Copy(&c->message.v, &pInfo->v);
    BrVector3Copy(&c->message.omega, &pInfo->omega);
    c->message.curvature = (tS16)pInfo->curvature;
    for (i = 0; i < COUNT_OF(c->message.d); i++) {
        c->message.d[i] = (tU8)pInfo->d[i];
    }
    for (i = 0; i < COUNT_OF(c->message.damage); i++) {
        c->message.damage[i] = pInfo->damage[i];
    }
    if ((pInfo->flags & FLAG_WRECK) && !c->knackered) {
        c->knackered = 1;
        CreateSmokeColumn(c, 0, IRandomBetween(0, 11), 180000);
    }
}

void NetOpponents_RaceBegins(void) {

    memset(gLife, 0, sizeof(gLife));
    memset(gTold, 0, sizeof(gTold));
}

void NetOpponents_Renewed(tCar_spec* pCar) {
    int* life = &gLife[CAR_SPEC_IS_ROZZER(pCar) != 0][pCar->car_ID & 0xff];

    *life = (*life + 1) % 32;
    gTold[CAR_SPEC_IS_ROZZER(pCar) != 0][pCar->car_ID & 0xff] = 0;
}

void NetOpponents_Wrecked(tCar_spec* pVictim, tCar_spec* pCulprit) {
    tNet_game_player_info* player = NetPlayerFromCar(pCulprit);
    char s[128];

    if (gNet_mode != eNet_mode_host || player == NULL) {
        return;
    }
    player->score += GameType_ScoreForWrecks();
    snprintf(s, sizeof(s), "%s %s %s", NetOpponents_Name(NetOpponents_IDOfCar(pVictim)), GetMiscString(kMiscString_WastedBy), player->player_name);
    NetSendHeadupToEverybody(s);
}

int NetOpponents_PlayerNear(const br_vector3* pPos, float pDistance_squared) {
    br_vector3 difference;
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        BrVector3Sub(&difference, &gNet_players[i].car->pos, (br_vector3*)pPos);
        if (BrVector3LengthSquared(&difference) < pDistance_squared) {
            return 1;
        }
    }
    return 0;
}
