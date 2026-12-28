#include "cargas.h"
#include "carcamera.h"
#include "car.h"
#include "globvars.h"
#include "input.h"
#include "globvrkm.h"
#include "harness/camflip.h"
#include "harness/camtune.h"
#include "harness/wide_tuning.h"
#include <math.h>
#include <stdlib.h>

// dethrace-wide: gas that comes in gently with the trigger of the controller, and turning a car over in two stages

#ifdef DETHRACE_FIX_BUGS

// A partly pulled trigger pushes the car directly, a part of what engine and tyres can do, and less and less close to the speed it asks for.
// The original way is through the flywheel: it revs up in neutral, then lets go of all of it at once and spins the wheels, however small the
// pull, and holding a speed with it was full power and nothing in turns, several times a second.
int GentleGas(tCar_spec* c) {
    int seat = Seat_OfCar(c); // the physics goes through all cars, whoever is up

    if (seat < 0) {
        return 0;
    }
    if (c->joystick.acc <= 0 || c->joystick.dec > 0 || c->keys.acc || c->keys.dec || c->keys.brake || gCountdown) {
        return 0;
    }
    // in reverse the game has already swapped the two triggers
    return c->keys.backwards ? SEAT_VALUE(float, seat, gReverse_pull) > 0.0f && c->gear <= 0 : SEAT_VALUE(float, seat, gGas_pull) > 0.0f && !c->keys.change_down && c->gear >= 0;
}

void GentleGasForce(tCar_spec* c) {
    float way = c->gear < 0 ? -1.0f : 1.0f;
    int seat = Seat_OfCar(c);
    float pull = c->gear < 0 ? SEAT_VALUE(float, seat, gReverse_pull) : SEAT_VALUE(float, seat, gGas_pull);
    float speed = -c->velocity_car_space.v[2] * (float)WIDE_MPH_PER_MS * way;
    float target = pull * (c->max_speed > 0 ? (float)c->max_speed : (float)WIDE_GAS_TOP_DEFAULT);
    float ease = MIN(target, MAX(WIDE_GAS_EASE_MPH, WIDE_GAS_EASE * target));
    float most = c->force_torque_ratio * c->torque / (float)abs(c->gear);
    float grip = c->max_force_rear * c->friction_elipticity * c->freduction * WIDE_GAS_GRIP;
    float left = (target - speed) / ease;

    if (most > grip) {
        most = grip;
    }
    left = left < 0.0f ? 0.0f : left > 1.0f ? 1.0f : left;
    c->acc_force = way * most * powf(pull, WIDE_GAS_CURVE) * left;
    c->torque = c->acc_force * (float)c->gear / c->force_torque_ratio;
}

// dethrace-wide, two stages: the camera sets off for the side where the car drives to now (harness/camflip.h)
void StartTwoStageFlip(tCar_spec* c, const br_vector3* pTravel, double pAlign) {

    gCamera_sign = pAlign < 0.0;
    gCamera_swing_cut = 0;
    gCamera_swing_stale = 0;
    if (gCamera_yaw != 0 && gCamTune.yaw_return_deg_per_ms > 0.0) {
        CamTune_Event("offset set to 0: the change of side starts from where the camera looks");
        gCamera_yaw = 0; // it would drift back anyway; the way round is measured from the real view
    }
    CAM_SYNC();
    CamFlip_Start(!gCamera_sign, CamAngDiff(CamHeading(gView_direction.v[0], gView_direction.v[2]), CamHeading(pTravel->v[0], pTravel->v[2])));
    CamTune_Event("FLIP in two stages: camera goes %s the car, %.0f deg (speed %.4f)", gCamera_sign ? "IN FRONT OF" : "BEHIND", gCamFlip.left, c->speedo_speed);
}

#endif
