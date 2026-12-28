#include "globvars.h"
#include "graphics.h"
#include "pedestrn.h"
#include "shortcut.h"
#include "trig.h"
#include "view.h"

// dethrace-wide: pedestrians for each picture of a split screen, and in a network game

#ifdef DETHRACE_FIX_BUGS

// The pictures that show the pedestrian from where this view's camera is, and turned towards it. Only for drawing: View_End undoes it.
static void TurnPedestrianToView(tPedestrian_data* pPedestrian) {
    tPedestrian_action* the_action;
    tPedestrian_sequence* before;
    tPedestrian_sequence* now;
    float bearing;
    float angle;
    int frame;
    int i;

    the_action = &pPedestrian->action_list[pPedestrian->current_action];
    if (pPedestrian->ref_number < 100) {
        angle = FastScalarArcTan2(pPedestrian->direction.v[X], pPedestrian->direction.v[Z]);
        bearing = FastScalarArcTan2(pPedestrian->pos.v[X] - gCamera_to_world.m[3][X], pPedestrian->pos.v[Z] - gCamera_to_world.m[3][Z]);
        if (angle < bearing) {
            angle += 360.f;
        }
        bearing = angle - bearing;
    } else {
        bearing = gCamera_to_horiz_angle;
    }
    for (i = 0; i < the_action->number_of_bearings; i++) {
        if (bearing <= the_action->sequences[i].max_bearing) {
            break;
        }
    }
    if (i < the_action->number_of_bearings && the_action->sequences[i].sequence_index != pPedestrian->current_sequence) {
        // as far into the movement as it is now
        before = &pPedestrian->sequences[pPedestrian->current_sequence];
        now = &pPedestrian->sequences[the_action->sequences[i].sequence_index];
        frame = MAX(pPedestrian->current_frame, 0);
        if (frame >= before->looping_frame_start) {
            frame += now->looping_frame_start - before->looping_frame_start;
        }
        frame = MIN(frame, now->number_of_frames - 1);
        pPedestrian->current_sequence = the_action->sequences[i].sequence_index;
        pPedestrian->current_frame = MAX(frame, 0);
        pPedestrian->colour_map = now->frames[pPedestrian->current_frame].pixelmap;
    }
    MungePedModel(pPedestrian);
}

void TurnPedestriansToView(void) {
    int old_index;
    int i;
    br_actor* actor;

    old_index = gCurrent_lollipop_index;
    for (i = 0; i < gNumber_of_lollipops; i++) {
        actor = gLollipops[i];
        View_Keep(&actor->t, sizeof(actor->t));
        View_Keep(actor->type_data, sizeof(tPedestrian_data));
        gCurrent_lollipop_index = i; // its own place in the queue, not another one
        TurnPedestrianToView(((tPedestrian_data*)actor->type_data));
    }
    gCurrent_lollipop_index = old_index;
}

#endif

// dethrace-wide: how many can still be run over
int PedestriansLeft(void) {
    br_vector3 place;
    int left = 0;
    int i;

    for (i = 0; i < gPed_count; i++) {
        left += GetPedPosition(i, &place) > 0;
    }
    return left;
}

// For the lab: all but so many of them are dead at once
void PedestriansKeep(int pCount, tPlayer_ID pMurderer) {
    int i;

    for (i = 0; i < gPed_count; i++) {
        br_vector3 place;

        if (GetPedPosition(i, &place) > 0 && --pCount < 0) {
            gPedestrian_array[i].murderer = pMurderer;
            KillPedestrian(&gPedestrian_array[i]);
        }
    }
}

// dethrace-wide: the car is about to go (its player has left the race)
void Peds_ForgetCar(tCar_spec* pCar) {
    br_actor* actor;
    tNon_car_spec* ncar;
    int i;

    for (i = 0; i < gPed_count; i++) {
        if (gPedestrian_array[i].fate == pCar) {
            gPedestrian_array[i].fate = NULL;
        }
    }
    for (i = 0; i < gProgram_state.track_spec.ampersand_digits; i++) { // whose fault it is when a lamp post falls on somebody
        actor = gProgram_state.track_spec.non_car_list[i];
        ncar = actor != NULL ? actor->type_data : NULL;
        if (ncar != NULL && ncar->collision_info.driver == eDriver_non_car && ncar->collision_info.car_ID == i
            && ncar->collision_info.who_last_hit_me == pCar) {
            ncar->collision_info.who_last_hit_me = NULL;
        }
    }
}
