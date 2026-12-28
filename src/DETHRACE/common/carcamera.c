#include "carcamera.h"
#include "car.h"
#include "globvars.h"
#include "globvrkm.h"
#include "graphics.h"
#include "harness/camstick.h"
#include "harness/camtune.h"
#include "harness/wide_tuning.h"
#include "input.h"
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

// dethrace-wide: what moved the view, degree by degree and by cause, for the developer's tools and the recorded drive

typedef struct { // from the last frame
    double view;
    double offset;
    double push;
    int valid;
    // look back (right stick pressed): the camera is only shown from the other side; everything it follows and remembers stays as it was
    int looked_back;
    br_vector3 followed_pos;
} tCam_last;

SEAT_VAR static tCam_last gCam_last;

void CamView_Begin(tCam_now* n) {

    // where the view was when this frame began; anything that moved it since the end of the last frame (the camera was initialised or
    // repositioned elsewhere) is reported as external
    n->began = gView_direction.v[0] != 0.0f || gView_direction.v[2] != 0.0f ? CamHeading(gView_direction.v[0], gView_direction.v[2]) : 0.0;
    n->view = n->began;
    n->look_back = gGamepad_look_back && !gProgram_state.cockpit_on;
    n->turn_capped = 0;
    memset(&gCamFrame.d_follow, 0, sizeof(float) * 8);
    gCamFrame.d_follow_auto = gCamFrame.d_follow_stick = gCamFrame.d_follow_corr = gCamFrame.d_unattributed = gCamFrame.d_follow_jump = 0.0f;
    gCamTelemetry.swung_now = 0;
    n->stick = gCamPending_stick;
    n->correction = gCamPending_correction;
    gCamFrame.d_stick = gCamPending_stick;
    gCamFrame.d_correction = gCamPending_correction;
    gCamPending_stick = 0.0f;
    gCamPending_correction = 0.0f;
    gCamFrame.d_external = gCam_last.valid ? (float)CamAngDiff(gCam_last.view, n->began) : 0.0f;
}

// Returns 1 when the player began or stopped to look back
int CamView_LookBack(tCam_now* n, br_matrix34* m2, int swoop) {

    if (gCam_last.looked_back && !gProgram_state.cockpit_on) {
        BrVector3Copy((br_vector3*)m2->m[3], &gCam_last.followed_pos);
    }
    n->look_back = n->look_back && !swoop;
    if (n->look_back != gCam_last.looked_back) {
        CamTune_Event(n->look_back ? "look back ON (right stick pressed)" : "look back OFF");
        return 1; // the camera is put somewhere else at once, on purpose
    }
    return 0;
}

// The view may only turn so fast
void CamView_Limit(tCam_now* n, br_vector3* vn, tU32 pTime) {
    double wanted_h = CamHeading(vn->v[0], vn->v[2]);

    LimitCameraTurn(vn, &gView_direction, gCamTune.max_turn_rad_per_s * pTime / 1000.0);
    n->turn_capped = fabs(CamAngDiff(wanted_h, CamHeading(vn->v[0], vn->v[2]))) > 0.05;
}

// After the view has followed the car: how much of it had which cause
void CamView_Moved(tCam_now* n) {
    float turned;

    n->view = CamHeading(gView_direction.v[0], gView_direction.v[2]);
    turned = (float)CamAngDiff(n->began, n->view);

    if (gCamera_mode == 1) {
        gCamFrame.d_crash = turned;
    } else if (gCamTelemetry.swung_now && gCamTelemetry.flip_swinging) {
        gCamFrame.d_flip_swing = turned;
    } else if (gCamTelemetry.swung_now) {
        gCamFrame.d_swing = turned;
    } else {
        // the view follows the target directly: what the player offset added is split into the reported stick and correction
        // (offset degrees, turned into view degrees by the side) and whatever else moved the offset (a flip, view kept, ...)
        double ov = gCamTelemetry.offset_view_deg;
        double d_ov = gCam_last.valid ? CamAngDiff(gCam_last.offset, ov) : 0.0;
        double k = gCamera_sign ? -1.0 : 1.0;
        double stick_part = k * n->stick;
        double corr_part = k * n->correction;

        gCamFrame.d_follow = turned;
        gCamFrame.d_follow_stick = (float)stick_part;
        gCamFrame.d_follow_corr = (float)corr_part;
        gCamFrame.d_follow_jump = (float)(d_ov - stick_part - corr_part);
        gCamFrame.d_follow_auto = (float)(turned - d_ov);
    }
    gCam_last.offset = gCamTelemetry.offset_view_deg;
}

// Up or down around the car at the same distance, like GTA
void CamView_Tilt(tCar_spec* c, br_matrix34* m2) {
    float dx = m2->m[3][0] - c->pos.v[0];
    float dz = m2->m[3][2] - c->pos.v[2];
    float h = m2->m[3][1] - c->pos.v[1];
    float d = sqrtf(dx * dx + dz * dz);
    if (d > 0.0001f) {
        float nd = d * cosf(gCamera_pitch) - h * sinf(gCamera_pitch);
        float nh = h * cosf(gCamera_pitch) + d * sinf(gCamera_pitch);
        if (nd < 0.05f) {
            nd = 0.05f;
        }
        m2->m[3][0] = c->pos.v[0] + dx * nd / d;
        m2->m[3][2] = c->pos.v[2] + dz * nd / d;
        m2->m[3][1] = c->pos.v[1] + nh;
    }
}

void CamView_FromOtherSide(tCar_spec* c, br_matrix34* m1, br_matrix34* m2) {
    // on the far side of the car, on its own axis, at the same distance and height: looks back over the car
    float dx = m2->m[3][0] - c->pos.v[0];
    float dz = m2->m[3][2] - c->pos.v[2];
    float d = sqrtf(dx * dx + dz * dz);
    float ax = m1->m[2][0];
    float az = m1->m[2][2];
    float len = sqrtf(ax * ax + az * az);

    BrVector3Copy(&gCam_last.followed_pos, (br_vector3*)m2->m[3]);
    if (len > 0.1f) {
        // the car's axis points to its rear; driving forwards the camera goes in front of the car, in reverse behind it
        float k = (gCamera_sign ? d : -d) / len;

        m2->m[3][0] = c->pos.v[0] + ax * k;
        m2->m[3][2] = c->pos.v[2] + az * k;
    } else {
        // the car stands on its nose or tail: just the opposite side
        m2->m[3][0] = c->pos.v[0] - dx;
        m2->m[3][2] = c->pos.v[2] - dz;
    }
}

void CamView_End(tCam_now* n, tCar_spec* c, br_matrix34* m2) {
    // the frame's row: the final view (from the camera matrix, after the collisions and PointCameraAtCar), the targets and the state
    double final_h = CamHeading(-m2->m[2][0], -m2->m[2][2]);
    double push = CamAngDiff(n->view, final_h);
    double travel_h = CamHeading(c->direction.v[0], c->direction.v[2]);
    tCam_frame* f = &gCamFrame;

    f->rt = gGamepad_raw_rt;
    f->lt = gGamepad_raw_lt;
    f->gas = c->keys.acc ? 1.0f : gGas_pull > 0.0f ? gGas_pull
        : c->joystick.acc > 0                      ? c->joystick.acc / 65535.0f
                                                   : 0.0f;
    f->push = c->M > 0.0f ? c->acc_force / c->M : 0.0f;
    f->speed_mph = c->speedo_speed * WIDE_MPH_PER_SPEEDO;
    f->revs = c->revs;
    f->gear = (signed char)c->gear;
    if (!gProgram_state.cockpit_on) {
        f->d_collision = gCam_last.valid ? (float)CamAngDiff(gCam_last.push, push) : 0.0f;
        gCam_last.push = push;
    }
    if (n->look_back || gCam_last.looked_back) {
        f->d_collision = 0.0f; // the other side is not a push; the events say when it was on
    }
    gCam_last.looked_back = n->look_back;
    if (fabs(f->d_external) > 0.1f) {
        CamTune_Event("view jumped %.1f deg outside the camera update: %s", f->d_external, gCamTune_why ? gCamTune_why : "unknown (not named)");
    }
    gCamTune_why = NULL;
    f->d_unattributed = (float)CamTune_TakeUnattributed();
    CAM_CHECK("end of the frame");
    gCam_last.view = n->view;
    gCam_last.valid = 1;
    f->view = (float)final_h;
    f->target = (float)gCamTelemetry.target_heading_deg;
    f->base = (float)gCamTelemetry.base_heading_deg;
    f->travel = (float)travel_h;
    f->view_to_travel = (float)CamAngDiff(travel_h, final_h);
    f->offset = (float)((short)gCamera_yaw * 360.0 / 65536.0);
    f->swing_dpf = (float)gCamTelemetry.swing_deg_per_frame;
    f->stick_x = gGamepad_camera_yaw;
    f->stick_y = gGamepad_camera_tilt;
    f->pitch = gCamera_pitch * 57.29578f;
    f->stick_yaw_v = (float)gCamStick.speed[eCamStick_yaw];
    f->stick_pitch_v = (float)gCamStick.speed[eCamStick_pitch];
    f->mode = (signed char)gCamera_mode;
    f->flip_stage = (unsigned char)gCamTelemetry.flip_stage;
    f->spin_reason = (unsigned char)gCamTelemetry.spin_reason;
    f->flags = (unsigned char)((gCamera_sign ? 1 : 0) | (gCamTelemetry.spinning ? 2 : 0) | (gCamTelemetry.crash_hold ? 4 : 0) | (gCar_flying ? 8 : 0) | (n->turn_capped ? 16 : 0)
        | (fabs(c->speedo_speed) > 0.0003 ? 32 : 0) | (gCamTelemetry.swinging ? 64 : 0) | (gProgram_state.cockpit_on ? 128 : 0));
    gCamTelemetry.view_heading_deg = final_h;
    CamTune_EndFrame();
    CamTune_Sample();
}

#endif
