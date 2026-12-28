#include "camswing.h"
#include "car.h"
#include "carcamera.h"
#include "globvrkm.h"
#include "harness/camflip.h"
#include "harness/camtune.h"
#include "harness/wide_tuning.h"
#include "input.h"
#include "seat.h"
#include <math.h>

// dethrace-wide: how the camera behind the car swings when a controller drives: it does not chase a car that spins, waits before it goes to the
// other side of a car that reverses, and never takes the view from the player. SwingCamera (car.c) calls these in this order.

#ifdef DETHRACE_FIX_BUGS

// What the camera remembers from one frame to the next
typedef struct {
    // how long the car has been going the other way, and whether a slow turn round is under way
    int pad_flip_ms;
    int flip_swing;
    double other_way_metres; // how far the car has gone the other way
    // spinning car: the camera keeps its last heading instead of chasing it
    int spinning;
    int spin_calm_ms;
    int spin_reason;
    int crash_hold;
    int crash_only; // the hold is because of a crash, the car did not slide or spin
    br_vector3 hold_vn;
    // keeping the player's view: last frame's automatic heading and state
    br_vector3 prev_base;
    int prev_base_valid;
    int prev_sign;
    int prev_spin;
    int was_paused;
    double burst;    // degrees per WIDE_CAM_FRAME_MS: a swing that starts because the view is too far off starts fast
    double burst_ms; // for this long, two of the original's frames
    double rest;     // of the speed, less than one angle unit
} tSwing;

SEAT_VAR static tSwing gSwing;
// an automatic swing round was stopped part-way (car stopped, or the player took the camera): what is left of it only counts while the car
// still goes that way
SEAT_VAR int gCamera_swing_cut = 0;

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

void Swing_Begin(tSwing_now* n, tCar_spec* c, const br_vector3* vn, tU32 pTime) {

    n->two_stage = gGamepad_connected && gCamTune.flip_two_stage != 0.0 && BrVector3Length(&gView_direction) > 0.5f;
    n->metres = fabs(c->speedo_speed) * (WIDE_MPH_PER_SPEEDO / WIDE_MPH_PER_MS) * pTime / 1000.0;
    n->had_offset = gCamera_yaw != 0;
    n->swing_scale = gSwing.flip_swing ? gCamTune.flip_swing_scale : 1.0;
    n->spin_hold = 0;
    n->dir_waits = 0;
    n->align = 0.0;
    CAM_CHECK("start of SwingCamera");
    if (gCamera_yaw == 0 || !gGamepad_connected) {
        gCamera_swing_cut = 0; // nothing is left of it: the camera got there, or was reset
    }
    gCamera_swing_stale = 0; // decided again below
    n->entry_h = CamHeading(vn->v[0], vn->v[2]);
}

// A car sliding sideways or turning very fast is out of control, not reversing: don't let the camera swing round and chase it.
// Returns 1 while the camera holds its heading.
int Swing_Guard(tSwing_now* n, tCar_spec* c, br_vector3* vn, tU32 pTime, br_scalar ts, int* pOther_way, br_angle* pOmega) {

    if (gCamFlip.stage && (!n->two_stage || gCar_flying || gCamera_reset || gCamera_mode == -1)) {
        CamFlip_Cancel();
    }
    if (gGamepad_connected) {
        int wild;

        // a crash holds the view too (the crash camera is off with a controller), until the car is properly on its way again
        // (a car that touches something but is already that fast is on its way: no hold, not one that starts and ends in every frame)
        if (c->frame_collision_flag && fabs(c->speedo_speed) <= gCamTune.collision_recover_speed && gCamTune.keep_view != 0.0
            && gCamTune.legacy_crash_camera == 0.0) {
            if (!gSwing.crash_hold) {
                CamTune_Event("crash hold START: collision at speed %.4f, view %.1f deg", c->speedo_speed, gCamFrame.view);
            }
            gSwing.crash_hold = 1;
        }
        if (gSwing.crash_hold && fabs(c->speedo_speed) > gCamTune.collision_recover_speed) {
            CamTune_Event("crash hold END: speed %.4f is above collision_recover_speed", c->speedo_speed);
            gSwing.crash_hold = 0;
        }
        wild = gSwing.crash_hold || (fabs(c->speedo_speed) > gCamTune.spin_min_speed && fabs(ts) < gCamTune.spin_min_align)
            || BrVector3Length(&c->omega) > gCamTune.spin_yaw_rate;
        gSwing.spin_reason = gSwing.crash_hold ? 3 : BrVector3Length(&c->omega) > gCamTune.spin_yaw_rate ? 2
                                                                                                         : 1;
        if (wild) {
            if (!gSwing.spinning) {
                CamTune_Event("spin guard ON (%s): align %.2f, yaw rate %.2f rad/s, speed %.4f", gSwing.spin_reason == 3 ? "crash" : gSwing.spin_reason == 2 ? "fast rotation"
                                                                                                                                                             : "sliding",
                    n->align, BrVector3Length(&c->omega), c->speedo_speed);
            }
            gSwing.crash_only = gSwing.spin_reason == 3 && (!gSwing.spinning || gSwing.crash_only);
            gSwing.spinning = 1;
            gSwing.spin_calm_ms = 0;
        } else if (gSwing.spinning) {
            gSwing.spin_calm_ms += (int)pTime;
            if (gSwing.spin_calm_ms >= gCamTune.spin_calm_ms) {
                gSwing.spinning = 0;
                CamTune_Event("spin guard OFF: the car has been calm for %d ms", gSwing.spin_calm_ms);
                if (gCamTune.keep_view != 0.0 && fabs(c->speedo_speed) > gCamTune.collision_recover_speed) {
                    // choose the side (behind or in front) by the way the car goes now; the view is kept below, so this moves nothing, and
                    // waiting for the normal flip would first correct towards the wrong side when the car drives off slowly after reversing
                    if (n->two_stage && gSwing.crash_only && *pOther_way) {
                        // stood against something and now drives away the other way: that is a normal change of side
                        StartTwoStageFlip(c, vn, n->align);
                    } else {
                        CamTune_Event("side chosen at hold end: %s the car (align %.2f)", ts < 0.0f ? "in front of" : "behind", n->align);
                        gCamera_sign = ts < 0.0f;
                        gCamera_swing_cut = 0;
                        CAM_SYNC(); // side chosen at hold end
                    }
                    *pOther_way = 0;
                    gSwing.pad_flip_ms = 0;
                }
            }
        }
    } else {
        gSwing.spinning = 0;
        gSwing.crash_hold = 0;
    }
    n->spin_hold = gSwing.spinning && !gCar_flying;
    if (n->spin_hold) {
        if (!gSwing.prev_spin && gCamTune.keep_view != 0.0 && BrVector3Length(&gView_direction) > 0.5f) {
            // a swing under way when the slide starts is stopped: the camera holds the way it looks now, not the way it was heading
            br_angle eff = gCamera_sign ? -gCamera_yaw : gCamera_yaw;

            if (*pOmega != 0 || gCamFlip.stage) {
                CamTune_Event("swing STOPPED: spin guard engaged, holding the current view");
            }
            BrVector3Copy(&gSwing.hold_vn, &gView_direction);
            DrVector3RotateY(&gSwing.hold_vn, (br_angle)(-eff));
            *pOmega = 0;
            gSwing.flip_swing = 0;
        }
        CamFlip_Cancel();
        BrVector3Copy(vn, &gSwing.hold_vn);
        gSwing.pad_flip_ms = 0;
    }
    return n->spin_hold;
}

// The car goes the other way: to its other side, but not at once
void Swing_WaitForFlip(tSwing_now* n, tCar_spec* c, br_vector3* vn, tU32 pTime, br_angle* pOmega) {
    br_angle yaw;
    br_angle theta;

    // Like GTA: when the car starts to reverse (or go forward again) the camera stays where it is, behind the car.
    // Only after going the other way steadily for a while does it swing round, slowly. Any camera movement by the
    // player (right stick or the camera keys) cancels the wait.
    // The gentle correction moves the offset too, but it is not the player: it must not hold up the flip.
    int player_moved = gGamepad_camera_yaw != 0.0f || gGamepad_camera_tilt != 0.0f || gCamFrame.d_stick != 0.0f;
    int hold = gCamTune.override_cancels_wait != 0.0 && player_moved;
    // The car set off the other way before the swing round was complete: the rest of that swing is dropped at once, without the wait
    // and at a lower speed than a new flip needs. The view stays where it is and goes back from there.
    int drop_swing = (gCamera_swing_cut || gSwing.flip_swing) && !player_moved && !gCar_flying && fabs(c->speedo_speed) > gCamTune.swing_stop_speed;
    int delay = (int)(gCamera_sign ? gCamTune.flip_delay_forward_ms : gCamTune.flip_delay_reverse_ms);
    int far_enough = 1;
    gCamTelemetry.flip_delay_ms = delay;
    if (n->two_stage) {
        drop_swing = (gCamera_swing_cut || gCamFlip.stage) && !player_moved && !gCar_flying && fabs(c->speedo_speed) > gCamTune.flip_start_speed;
        gSwing.other_way_metres += n->metres;
        far_enough = gSwing.other_way_metres >= gCamTune.flip_start_distance_m;
    }
    if (hold || gCar_flying || fabs(c->speedo_speed) <= (n->two_stage ? gCamTune.flip_start_speed : gCamTune.flip_min_speed)) {
        if (gSwing.pad_flip_ms > 0) {
            CamTune_Event("flip wait reset after %d ms (%s)", gSwing.pad_flip_ms, hold ? "player moved the camera" : gCar_flying ? "car is flying"
                                                                                                                                 : "car too slow");
        }
        gSwing.pad_flip_ms = 0;
        if (hold || gCar_flying) {
            gSwing.other_way_metres = 0.0;
        }
    } else {
        gSwing.pad_flip_ms += (int)pTime;
    }
    gCamera_swing_stale = gCamera_swing_cut;
    if (drop_swing) {
        CamTune_Event("unfinished swing DROPPED: the car drives the other way (align %.2f, speed %.4f)", n->align, c->speedo_speed);
    }
    if (n->two_stage && (drop_swing || (gSwing.pad_flip_ms > 0 && gSwing.pad_flip_ms >= delay && far_enough))) {
        gSwing.pad_flip_ms = 0;
        gSwing.other_way_metres = 0.0;
        *pOmega = 0;
        gSwing.flip_swing = 0;
        StartTwoStageFlip(c, vn, n->align);
    } else if (!n->two_stage && (drop_swing || gSwing.pad_flip_ms >= delay)) {
        gCamera_swing_cut = 0;
        gCamera_swing_stale = 0;
        CamTune_Event("FLIP: camera goes %s the car after %d ms (align %.2f, speed %.4f)", gCamera_sign ? "BEHIND" : "IN FRONT OF", gSwing.pad_flip_ms, n->align, c->speedo_speed);
        gSwing.pad_flip_ms = 0;
        gCamera_sign = gCamera_sign == 0;
        *pOmega = BrDegreeToAngle(WIDE_CAM_FRAME_MS * gCamTune.swing_start_deg_per_ms);
        gSwing.flip_swing = 1;
        if (gCamera_yaw > BR_ANGLE_DEG(180)) {
            yaw = gCamera_yaw - BR_ANGLE_DEG(180);
        } else {
            yaw = gCamera_yaw;
        }
        theta = gCamera_yaw + BR_ANGLE_DEG(90);
        if (theta > BR_ANGLE_DEG(180)) {
            gCamera_yaw = BR_ANGLE_DEG(180) - gCamera_yaw;
        } else if (yaw > BR_ANGLE_DEG(45) && yaw < BR_ANGLE_DEG(135)) {
            gCamera_yaw = BR_ANGLE_DEG(180) - gCamera_yaw;
        }
        CAM_SYNC(); // named by the FLIP event above
    } else {
        BrVector3Negate(vn, vn);
    }
}

void Swing_SameWay(void) {

    gSwing.pad_flip_ms = 0;
    gSwing.other_way_metres = 0.0;
}

// The end of the automatic swing, if the player or the car wants it
void Swing_Stop(tSwing_now* n, tCar_spec* c, br_vector3* vn, int pOther_way, br_angle* pOmega) {

    CAM_CHECK("after the flips");
    // after a new flip the side has been changed and this is no longer so
    n->dir_waits = pOther_way && (n->align < 0.0) != gCamera_sign;
    if (!n->spin_hold) {
        BrVector3Copy(&gSwing.hold_vn, vn);
    }
    if (gGamepad_connected && (*pOmega != 0 || gCamFlip.stage)
        && (((gCamTune.override_stops_swing != 0.0 || gCamFlip.stage) && (gGamepad_camera_yaw != 0.0f || gGamepad_camera_tilt != 0.0f))
            || (gSwing.flip_swing && fabs(c->speedo_speed) <= gCamTune.swing_stop_speed))) {
        CamTune_Event("swing STOPPED: %s", (gGamepad_camera_yaw != 0.0f || gGamepad_camera_tilt != 0.0f) ? "player grabbed the camera" : "car slower than swing_stop_speed");
        // The player grabbed the camera (right stick) during the automatic swing, or the car stopped: stop the swing at once and keep the
        // camera exactly where it is now, by turning how far it had got into the player's own offset. From here the stick
        // moves it freely; the automatic drift back only starts once the stick is idle again.
        br_vector3 cur, t;
        br_angle cur_yaw = gCamera_sign ? -gCamera_yaw : gCamera_yaw;
        br_angle da;
        double d1, d2, cross, dotv;

        BrVector3Copy(&cur, vn);
        DrVector3RotateY(&cur, cur_yaw);
        cross = cur.v[0] * gView_direction.v[2] - cur.v[2] * gView_direction.v[0];
        dotv = cur.v[0] * gView_direction.v[0] + cur.v[2] * gView_direction.v[2];
        da = BrRadianToAngle(atan2(fabs(cross), dotv));
        BrVector3Copy(&t, &cur);
        DrVector3RotateY(&t, da);
        d1 = t.v[0] * gView_direction.v[0] + t.v[2] * gView_direction.v[2];
        BrVector3Copy(&t, &cur);
        DrVector3RotateY(&t, (br_angle)(-da));
        d2 = t.v[0] * gView_direction.v[0] + t.v[2] * gView_direction.v[2];
        cur_yaw = (br_angle)(cur_yaw + (d1 >= d2 ? da : (br_angle)(-da)));
        gCamera_yaw = gCamera_sign ? (br_angle)(-cur_yaw) : cur_yaw;
        gCamera_swing_cut = gSwing.flip_swing || gCamFlip.stage;
        CamFlip_Cancel();
        *pOmega = 0;
        gSwing.flip_swing = 0;
        gSwing.pad_flip_ms = 0;
        CAM_SYNC(); // swing stopped: the offset takes over what the swing had turned
    }
}

void Swing_KeepView(tSwing_now* n, br_vector3* vn, br_angle* pOmega) {
    // Keeping the player's view. When the automatic heading jumps (the spin guard lets go after a slide), after the crash camera, the
    // camera must not swing to a target computed from the old heading: the offset is set so that the target is exactly where the camera
    // really looks now (gView_direction), nothing swings, and the gentle correction takes care of what is left.
    int request = gCamera_rebase;
    int jumped = 0;
    double jump = 0.0;

    gCamera_rebase = 0;
    if (gGamepad_connected && gCamTune.keep_view != 0.0 && !gCar_flying && BrVector3Length(&gView_direction) > 0.5f) {
        if (gSwing.prev_base_valid) {
            double cr = gSwing.prev_base.v[0] * vn->v[2] - gSwing.prev_base.v[2] * vn->v[0];
            double dt = gSwing.prev_base.v[0] * vn->v[0] + gSwing.prev_base.v[2] * vn->v[2];

            jump = atan2(fabs(cr), dt) * 180.0 / 3.14159265358979;
            jumped = (gSwing.prev_spin && !n->spin_hold) || (gCamera_sign == gSwing.prev_sign ? jump > 25.0 : n->had_offset != 0);
        }
        if (!gCamFlip.stage && (request || jumped)) {
            br_angle a = SignedYaw(vn, &gView_direction);

            CamTune_Event("view kept (%s): base jumped %.0f deg, offset %.0f -> %.0f deg, nothing swings", request ? "crash camera ended" : "heading jump", jump,
                (double)(short)gCamera_yaw * 360.0 / 65536.0, (double)(short)(gCamera_sign ? (br_angle)(-a) : a) * 360.0 / 65536.0);
            gCamera_yaw = gCamera_sign ? (br_angle)(-a) : a;
            CAM_SYNC(); // named by the "view kept" event above
            *pOmega = 0;
            gSwing.flip_swing = 0;
        }
    }

    CAM_CHECK("after view kept");
    gCamTelemetry.base_heading_deg = atan2(-vn->v[0], -vn->v[2]) * 180.0 / 3.14159265358979;
    {
        // the automatic heading is the car's direction (or its opposite while waiting to flip), or the held heading in a slide
        double d = fabs(CamAngDiff(n->entry_h, gCamTelemetry.base_heading_deg));

        if (!n->spin_hold && !gCamera_reset && !gCar_flying && gCamera_mode == 0 && fabs(d - 180.0) > 0.5 && d > 0.5) {
            CamTune_UnattributedBase(CamAngDiff(n->entry_h, gCamTelemetry.base_heading_deg), "SwingCamera");
        }
    }
    BrVector3Copy(&gSwing.prev_base, vn);
    gSwing.prev_base_valid = 1;
    gSwing.prev_sign = gCamera_sign;
    gSwing.prev_spin = n->spin_hold;
}

// For the developer's tools, the recorded drive and the MCP server
void Swing_Tell(const tSwing_now* n, tCar_spec* c, const br_vector3* vn, tU32 pTime, br_scalar sin_dtheta, br_scalar cos_dtheta, br_angle pOmega) {

    gCamTelemetry.valid = 1;
    gCamTelemetry.updated_ms = CamTune_Now();
    gCamTelemetry.gamepad_connected = gGamepad_connected;
    gCamTelemetry.camera_mode = gCamera_mode;
    gCamTelemetry.camera_sign = gCamera_sign;
    gCamTelemetry.flying = gCar_flying;
    gCamTelemetry.spinning = n->spin_hold;
    gCamTelemetry.swinging = pOmega != 0 || gCamFlip.stage;
    gCamTelemetry.flip_stage = gCamFlip.stage;
    gCamTelemetry.flip_pending = gSwing.pad_flip_ms > 0;
    gCamTelemetry.flip_wait_ms = gSwing.pad_flip_ms;
    if (gSwing.pad_flip_ms == 0) {
        gCamTelemetry.flip_delay_ms = 0;
    }
    gCamTelemetry.speedo_speed = c->speedo_speed;
    gCamTelemetry.speed = c->speed;
    gCamTelemetry.align = n->align;
    gCamTelemetry.car_yaw_rate = BrVector3Length(&c->omega);
    gCamTelemetry.camera_yaw_deg = (double)(br_angle)gCamera_yaw * 360.0 / 65536.0;
    gCamTelemetry.swing_deg_per_frame = (double)pOmega * 360.0 / 65536.0 * pTime / WIDE_CAM_FRAME_MS;
    gCamTelemetry.heading_error_deg = atan2(fabs(sin_dtheta), cos_dtheta) * 180.0 / 3.14159265358979;
    gCamTelemetry.stick_x = gGamepad_camera_yaw;
    gCamTelemetry.stick_y = gGamepad_camera_tilt;
    gCamTelemetry.camera_pitch_deg = gCamera_pitch * 57.29578;
    gCamTelemetry.frame_ms = pTime;
    gCamTelemetry.target_heading_deg = atan2(-vn->v[0], -vn->v[2]) * 180.0 / 3.14159265358979;
    gCamTelemetry.flip_swinging = gSwing.flip_swing || gCamFlip.stage;
    gCamTelemetry.offset_view_deg = CamAngDiff(gCamTelemetry.base_heading_deg, gCamTelemetry.target_heading_deg);
    gCamTelemetry.crash_hold = gSwing.crash_hold;
    gCamTelemetry.spin_reason = n->spin_hold ? gSwing.spin_reason : 0;
}

// One step of a flip in two stages. 0 if there is none.
int Swing_FlipStep(const tSwing_now* n, tCar_spec* c, br_vector3* vn, tU32 pTime, br_angle* pOmega) {
    int was = gCamFlip.stage;
    int paused;
    double view;
    double turn;

    if (!was) {
        return 0;
    }
    paused = n->dir_waits || fabs(c->speedo_speed) < (gCamFlip.paused ? gCamTune.flip_start_speed : gCamTune.flip_pause_speed);
    view = CamHeading(gView_direction.v[0], gView_direction.v[2]);
    turn = CamFlip_Step(CamAngDiff(view, CamHeading(vn->v[0], vn->v[2])), pTime, n->metres, fabs(c->speedo_speed), paused);

    if (paused != gSwing.was_paused) {
        CamTune_Event(paused ? "FLIP paused: the car stopped, the camera stops softly" : "FLIP goes on");
        gSwing.was_paused = paused;
    }
    if (gCamFlip.stage != was) {
        CamTune_Event(gCamFlip.stage == eCamFlip_waiting ? "FLIP stage 1 done: waiting for the car to go on" : gCamFlip.stage == eCamFlip_stage2 ? "FLIP stage 2"
                                                                                                                                                 : "FLIP finished: camera is on the wanted heading");
    }
    gCamTelemetry.swung_now = 1;
    gCamTelemetry.swing_deg_per_frame = fabs(turn);
    view = (view + turn) * 3.14159265358979 / 180.0;
    vn->v[0] = (br_scalar)-sin(view);
    vn->v[1] = 0.0f;
    vn->v[2] = (br_scalar)-cos(view);
    *pOmega = 0;
    return 1;
}

// Turns the view towards where it has to be, at the same speed at any number of frames per second. 0 if it is there.
int Swing_Turn(const tSwing_now* n, tCar_spec* c, br_vector3* vn, tU32 pTime, br_scalar ts, br_scalar sin_dtheta, br_scalar cos_dtheta, const tSwing_speeds* t, int manual_swing, br_angle* pOmega) {
    double top = WIDE_CAM_FRAME_MS * t->max * n->swing_scale;
    double speed;
    double turn = 0.0;
    tU32 ms;

    if (*pOmega == 0) {
        gSwing.rest = 0.0;
        gSwing.burst_ms = 0.0;
        if (ts > 0.0f) {
            double sine = sin(BrVector3Length(&c->omega) * t->turn * WIDE_CAM_FRAME_MS / 1000.0) + t->deadzone;

            gSwing.burst = asin(sine > 1.0 ? 1.0 : sine) * 180.0 / 3.14159265358979;
            gSwing.burst_ms = 2.0 * WIDE_CAM_FRAME_MS;
            *pOmega = BrDegreeToAngle(top);
        } else {
            *pOmega = BrDegreeToAngle(WIDE_CAM_FRAME_MS * t->start);
        }
    }
    speed = *pOmega * 360.0 / 65536.0 + gSwing.rest;
    for (ms = 0; ms < pTime && turn < 180.0; ms++) {
        turn += (gSwing.burst_ms > 0.0 && gSwing.burst > speed ? gSwing.burst : speed) / WIDE_CAM_FRAME_MS;
        gSwing.burst_ms -= 1.0;
        speed += t->accel * n->swing_scale;
        if (speed > top) {
            speed = top;
        }
    }
    turn *= 3.14159265358979 / 180.0;
    if (turn < 3.14159265358979 && cos(turn) > cos_dtheta) {
        // only when there is something to turn: a standing car comes here every frame
        if (!gCamTelemetry.swinging) {
            CamTune_Event("swing START (%s): view %.1f deg, wanted %.1f deg", gSwing.flip_swing ? "flip" : gCamera_reset ? "camera reset"
                    : (c->speed < t->stationary && !manual_swing)                                                        ? "standstill"
                    : gCamera_mode == -1                                                                                 ? "mode -1"
                                                                                                                         : "follow threshold",
                atan2(-gView_direction.v[0], -gView_direction.v[2]) * 180.0 / 3.14159265358979, gCamTelemetry.target_heading_deg);
        }
        if (sin_dtheta <= 0.0f) {
            turn = -turn;
        }
        vn->v[0] = (br_scalar)(cos(turn) * gView_direction.v[0] + sin(turn) * gView_direction.v[2]);
        vn->v[2] = (br_scalar)(cos(turn) * gView_direction.v[2] - sin(turn) * gView_direction.v[0]);
        *pOmega = BrDegreeToAngle(speed);
        if (*pOmega == 0) {
            *pOmega = 1; // 0 means that there is no swing
        }
        gSwing.rest = speed - *pOmega * 360.0 / 65536.0;
        return 1;
    }
    return 0;
}

void Swing_Done(void) {

    gSwing.flip_swing = 0;
}

#endif
