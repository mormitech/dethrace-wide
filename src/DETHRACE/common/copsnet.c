#include "copsnet.h"
#include "car.h"
#include "gametype.h"
#include "globvrpb.h"
#include "netopponents.h"
#include "opponent.h"
#include <float.h>

// dethrace-wide: police in a game with several players: whom they hunt, and which of them come back

#define STAYS_WITH_PREY 1.5f // as long as nobody else is so many times nearer

// In a game against the police the cops do not wait at the side of the road, and do not turn back: they drive like opponents
int ActsAsCop(const tOpponent_spec* pOpponent_spec) {

    return CAR_SPEC_IS_ROZZER(pOpponent_spec->car_spec) && !GameType_Hunt();
}

static float FarFrom(const br_vector3* pPlace, const tCar_spec* pCar) {
    br_vector3 difference;

    BrVector3Sub(&difference, (br_vector3*)pPlace, &pCar->car_master_actor->t.t.translate.t);
    return BrVector3Length(&difference);
}

int SeenByOthers(const br_vector3* pPlace) {
    int i;

    for (i = 0; gNet_mode != eNet_mode_none && i < gNumber_of_net_players; i++) {
        if (FarFrom(pPlace, gNet_players[i].car) < gIn_view_distance) {
            return 1;
        }
    }
    return 0;
}

void ChoosePrey(tOpponent_spec* pOpponent_spec, tCar_spec** pPrey) {
    br_vector3* here = &pOpponent_spec->car_spec->car_master_actor->t.t.translate.t;
    int pursues = pOpponent_spec->current_objective == eOOT_pursue_and_twat;
    tCar_spec* hit_by = pOpponent_spec->car_spec->last_person_to_hit_us;
    tCar_spec* before;
    tCar_spec* nearest = NULL;
    float d;
    float nearest_d = 0.0f;
    float before_d = -1.0f;
    int i;

    if (gNet_mode == eNet_mode_none) {
        gPrey = &gProgram_state.current_car;
        return;
    }
    before = pursues ? pOpponent_spec->pursue_car_data.pursuee : *pPrey;
    for (i = 0; i < gNumber_of_net_players; i++) {
        tCar_spec* car = gNet_players[i].car;

        if (car->disabled || car->knackered) {
            continue;
        }
        d = FarFrom(here, car);
        if (car == before) {
            before_d = d;
        }
        if (car == hit_by) {
            d *= 0.3f; // that is who it is angry with
        }
        if (nearest == NULL || d < nearest_d) {
            nearest = car;
            nearest_d = d;
        }
    }
    if (nearest == NULL) {
        // everybody is wrecked, and waits for a new car
        gPrey = before != NULL ? before : gNet_players[0].car;
    } else if (before_d >= 0.0f && before_d <= nearest_d * STAYS_WITH_PREY + 5.0f) {
        gPrey = before;
    } else {
        gPrey = nearest;
    }
    if (pursues && gPrey != pOpponent_spec->pursue_car_data.pursuee) {
        NewObjective(pOpponent_spec, eOOT_pursue_and_twat, gPrey);
    } else if (pursues && nearest == NULL) {
        ObjectiveComplete(pOpponent_spec);
    }
    *pPrey = gPrey;
}

void RecordTrails(void) {
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        tCar_spec* car = gNet_players[i].car;

        if (car->disabled) {
            continue;
        }
        if (car->no_of_processes_recording_my_trail != 0) {
            RecordNextTrailNode(car);
        } else {
            StartRecordingTrail(car);
        }
    }
}

// The track has as many as it has. Every computer has to come to the same number, and to the same cars
void CopsOfGameType(void) {
    tIntelligent_vehicles* ai = &gProgram_state.AI_vehicles;
    int wanted = GameType_WithCops();
    int missing = wanted - ai->number_of_cops;
    int i;

    for (i = 0; i < missing && ai->number_of_path_sections > 0; i++) {
        tPath_section* section = &ai->path_sections[(i * 2 + 1) * ai->number_of_path_sections / (missing * 2)];
        br_vector3* from = &ai->path_nodes[section->node_indices[0]].p;
        br_vector3* to = &ai->path_nodes[section->node_indices[1]].p;

        BrVector3Add(&ai->cop_start_points[ai->number_of_cops], from, to);
        BrVector3Scale(&ai->cop_start_points[ai->number_of_cops], &ai->cop_start_points[ai->number_of_cops], 0.5f);
        BrVector3Sub(&ai->cop_start_vectors[ai->number_of_cops], to, from);
        ai->number_of_cops++;
    }
    if (ai->number_of_cops > wanted) {
        ai->number_of_cops = wanted;
    }
    gBIG_APC_index = GameType_Is(eNet_game_type_police_king) ? KING : -1;
}

// A wrecked one goes, and another comes, where none of the players sees it
int Cops_Renew(int pCop) {
    tIntelligent_vehicles* ai = &gProgram_state.AI_vehicles;
    tOpponent_spec* cop = &ai->cops[pCop];
    float far_off;
    float best = -1.0f;
    int start = 0;
    int i;
    int j;

    for (i = 0; i < ai->number_of_cops; i++) {
        far_off = 1e9f;
        for (j = 0; j < gNumber_of_net_players; j++) {
            far_off = MIN(far_off, FarFrom(&ai->cop_start_points[i], gNet_players[j].car));
        }
        for (j = 0; j < ai->number_of_cops; j++) {
            if (j != pCop && FarFrom(&ai->cop_start_points[i], ai->cops[j].car_spec) < 3.0f) {
                far_off = 0.0f;
            }
        }
        if (far_off > best) {
            best = far_off;
            start = i;
        }
    }
    if (best < 15.0f) {
        return 0;
    }
    BrVector3Copy(&cop->car_spec->car_master_actor->t.t.translate.t, &ai->cop_start_points[start]);
    PointActorAlongThisBloodyVector(cop->car_spec->car_master_actor, &ai->cop_start_vectors[start]);
    InitialiseCar(cop->car_spec);
    InitCop(pCop);
    UnStunTheBugger(cop);
    BrVector3Copy(&cop->car_spec->car_master_actor->t.t.translate.t, &ai->cop_start_points[start]);
    PointActorAlongThisBloodyVector(cop->car_spec->car_master_actor, &ai->cop_start_vectors[start]);
    cop->physics_me = 0;
    RematerialiseOpponent(cop, 0.0f);
    gCops_prey[pCop] = NULL;
    gActive_car_list_rebuild_required = 1;
    RebuildActiveCarList();
    NetOpponents_Renewed(cop->car_spec);
    return 1;
}

#ifdef DETHRACE_FIX_BUGS

static void ForgetCar(tOpponent_spec* pSpec, tCar_spec** pPrey, tCar_spec* pCar) {

    if (*pPrey == pCar) {
        *pPrey = NULL;
    }
    if (pSpec->pursue_car_data.pursuee == pCar) {
        pSpec->pursue_car_data.pursuee = &gProgram_state.current_car; // until a new one is chosen
    }
}

// dethrace-wide: the car is about to go (its player has left the race), and nobody may chase it or bear it a grudge any more
void Opponents_ForgetCar(tCar_spec* pCar) {
    tCar_spec* c;
    int i;

    for (i = 0; i < gProgram_state.AI_vehicles.number_of_opponents; i++) {
        ForgetCar(&gProgram_state.AI_vehicles.opponents[i], &gOpponents_prey[i], pCar);
    }
    for (i = 0; i < gProgram_state.AI_vehicles.number_of_cops; i++) {
        ForgetCar(&gProgram_state.AI_vehicles.cops[i], &gCops_prey[i], pCar);
    }
    if (gPrey == pCar) {
        gPrey = &gProgram_state.current_car;
    }
    for (i = 0; i < gNumber_of_net_players + gProgram_state.AI_vehicles.number_of_opponents + gProgram_state.AI_vehicles.number_of_cops; i++) {
        c = i < gNumber_of_net_players ? gNet_players[i].car
            : i < gNumber_of_net_players + gProgram_state.AI_vehicles.number_of_opponents
            ? gProgram_state.AI_vehicles.opponents[i - gNumber_of_net_players].car_spec
            : gProgram_state.AI_vehicles.cops[i - gNumber_of_net_players - gProgram_state.AI_vehicles.number_of_opponents].car_spec;
        if (c == NULL || c == pCar) {
            continue;
        }
        if (c->last_person_to_hit_us == pCar) {
            c->last_person_to_hit_us = NULL;
        }
        if (c->last_person_we_hit == pCar) {
            c->last_person_we_hit = NULL;
        }
        if (c->who_last_hit_me == pCar) {
            c->who_last_hit_me = NULL;
        }
    }
}

#endif
