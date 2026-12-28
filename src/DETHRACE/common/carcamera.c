#include "carcamera.h"
#include "car.h"
#include "globvars.h"
#include "globvrkm.h"
#include "graphics.h"
#include "harness/wide_tuning.h"
#include "opponent.h"
#include "split.h"
#include "view.h"
#include "world.h"
#include <math.h>

// dethrace-wide: angles and speeds for the camera behind the car, and which cars each picture of a split screen shows

#ifdef DETHRACE_FIX_BUGS

SEAT_VAR static tCar_spec* gCamera_slip_car;

// dethrace-wide: the physics moves the cars in steps of 40 ms, ahead of the time that is drawn. The original draws where a car is between two
// steps, but not how far it has turned: SimpleRotate ignores negative angles, so cars turned in 25 jumps per second. This turns the car back
// by pTime seconds, around its centre of mass like RotateCar. Only for drawing: PrepareCars puts the matrix of the physics back.
void TurnBackForDrawing(tCar_spec* car, br_scalar pTime) {
    br_vector3 axis;
    br_matrix34 m;
    br_scalar rad_rate = BrVector3Length(&car->omega);
    br_scalar rad = rad_rate * pTime;

    // not for cars that the step did not turn
    if (rad < 0.0001f || car->disabled || car->doing_nothing_flag || (gCar_flying && car == &gProgram_state.current_car)) {
        return;
    }
    BrVector3InvScale(&axis, &car->omega, rad_rate);
    BrMatrix34Rotate(&m, BrRadianToAngle(-rad), &axis);
    BrMatrix34PreTranslate(&m, -car->cmpos.v[0], -car->cmpos.v[1], -car->cmpos.v[2]);
    BrMatrix34PostTranslate(&m, car->cmpos.v[0], car->cmpos.v[1], car->cmpos.v[2]);
    BrMatrix34Pre(&car->car_master_actor->t.t.mat, &m);
}

// Which cars this view's camera sees, and in how much detail (as in MungeCarGraphics)
void ChooseCarsForView(void) {
    int cat;
    int i;
    int j;
    tCar_spec* the_car;

    for (cat = eVehicle_net_player; cat <= eVehicle_rozzer; cat++) {
        for (i = 0; i < GetCarCount(cat); i++) {
            the_car = GetCarSpec(cat, i);
            if (the_car->driver == eDriver_local_human || Split_IsPlayersCar(the_car)) {
                continue;
            }
            View_Keep(&the_car->car_master_actor->render_style, sizeof(the_car->car_master_actor->render_style));
            if (PointOutOfSight(&the_car->pos, gYon_squared)) {
                the_car->car_master_actor->render_style = BR_RSTYLE_NONE;
                continue;
            }
            the_car->car_master_actor->render_style = BR_RSTYLE_DEFAULT;
            if (the_car->car_model_variable) {
                View_Keep(&the_car->current_car_actor, sizeof(the_car->current_car_actor));
                for (j = 0; j < the_car->car_actor_count; j++) {
                    View_Keep(&the_car->car_model_actors[j].actor->render_style, sizeof(the_car->car_model_actors[j].actor->render_style));
                }
                ChooseCarDetail(the_car);
            }
        }
    }
}

// heading of a level direction, degrees: forward = (-sin h, -cos h), the same as the drive tool
double CamHeading(double pX, double pZ) {

    return atan2(-pX, -pZ) * 180.0 / 3.14159265358979;
}

// from a to b, degrees, -180..180 (+ = towards a larger heading, that is to the left)
double CamAngDiff(double pA, double pB) {
    double d = pB - pA;

    while (d > 180.0) {
        d -= 360.0;
    }
    while (d < -180.0) {
        d += 360.0;
    }
    return d;
}

void LimitCameraTurn(br_vector3* heading, const br_vector3* from, double max_rad) {
    double cross = from->v[0] * heading->v[2] - from->v[2] * heading->v[0];
    double dotv = from->v[0] * heading->v[0] + from->v[2] * heading->v[2];
    double ang = atan2(fabs(cross), dotv);
    double x, z;

    if (ang <= max_rad) {
        return;
    }
    // exact, the angle units are too coarse for the small steps of short frames
    if (cross < 0.0) {
        max_rad = -max_rad;
    }
    x = from->v[0] * cos(max_rad) - from->v[2] * sin(max_rad);
    z = from->v[0] * sin(max_rad) + from->v[2] * cos(max_rad);
    heading->v[0] = (br_scalar)x;
    heading->v[1] = 0.0f;
    heading->v[2] = (br_scalar)z;
}

// dethrace-wide: the camera follows the way the car goes. When a wheel hits a kerb that direction flickers by a degree or two from one step of
// the physics to the next, and the whole picture shook with it. So the camera turns with the car itself, without any delay, and only the
// angle between the car and the way it goes is evened out, by WIDE_CAM_SLIP_MAX_DEG at most: in slides and spins it follows as before.
void SteadyTravelDirection(tCar_spec* c, br_matrix34* pCar_mat, br_vector3* pDirection, tU32 pTime) {
    double car_h;
    double now;
    double off;

    if (BR_LENGTH2(pCar_mat->m[2][0], pCar_mat->m[2][2]) < 0.3f || BR_LENGTH2(pDirection->v[0], pDirection->v[2]) < 0.3f) {
        gCamera_slip_car = NULL; // on its nose or tail, or falling: there is no heading
        return;
    }
    car_h = CamHeading(-pCar_mat->m[2][0], -pCar_mat->m[2][2]);
    now = CamAngDiff(car_h, CamHeading(pDirection->v[0], pDirection->v[2]));
    if (gCamera_slip_car != c || gCamera_reset || gCar_flying || pTime >= 1000) {
        gCamera_slip = now;
        gCamera_slip_car = c;
    }
    off = CamAngDiff(now, gCamera_slip) * exp(-(double)pTime / WIDE_CAM_SLIP_MS);
    if (off > WIDE_CAM_SLIP_MAX_DEG) {
        off = WIDE_CAM_SLIP_MAX_DEG;
    } else if (off < -WIDE_CAM_SLIP_MAX_DEG) {
        off = -WIDE_CAM_SLIP_MAX_DEG;
    }
    gCamera_slip = now + off;
    car_h = (car_h + gCamera_slip) * 3.14159265358979 / 180.0;
    pDirection->v[0] = (br_scalar)-sin(car_h);
    pDirection->v[1] = 0.0f;
    pDirection->v[2] = (br_scalar)-cos(car_h);
}

// dethrace-wide: the turn (in the sense of DrVector3RotateY) that takes the heading "from" onto the heading "to"
br_angle SignedYaw(const br_vector3* from, const br_vector3* to) {
    double cr = from->v[0] * to->v[2] - from->v[2] * to->v[0];
    double dt = from->v[0] * to->v[0] + from->v[2] * to->v[2];
    br_angle da = BrRadianToAngle(atan2(fabs(cr), dt));
    br_vector3 t1;
    br_vector3 t2;

    BrVector3Copy(&t1, from);
    DrVector3RotateY(&t1, da);
    BrVector3Copy(&t2, from);
    DrVector3RotateY(&t2, (br_angle)(-da));
    return (t1.v[0] * to->v[0] + t1.v[2] * to->v[2]) >= (t2.v[0] * to->v[0] + t2.v[2] * to->v[2]) ? da : (br_angle)(-da);
}

#endif
