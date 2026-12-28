// dethrace-wide: the settings of the camera by name, with their limits (camtune.h), and the recording of what the camera did.
// The values they start with are in wide_tuning.h

#include "harness/camtune.h"

#include "harness/hooks.h"
#include "harness/wide_tuning.h"

#include "harness/seat_var.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

tCam_tune gCamTune = {
    WIDE_CAM_FLIP_DELAY_REVERSE_MS,
    WIDE_CAM_FLIP_DELAY_FORWARD_MS,
    WIDE_CAM_FLIP_MIN_SPEED,
    WIDE_CAM_FLIP_DIRECTION_TOLERANCE,
    WIDE_CAM_SWING_STOP_SPEED,
    WIDE_CAM_SWING_START_DEG_PER_MS,
    WIDE_CAM_SWING_ACCEL_DEG_PER_MS,
    WIDE_CAM_SWING_MAX_DEG_PER_MS,
    WIDE_CAM_FLIP_SWING_SCALE,
    WIDE_CAM_FLIP_TWO_STAGE,
    WIDE_CAM_FLIP_START_SPEED,
    WIDE_CAM_FLIP_START_DISTANCE_M,
    WIDE_CAM_FLIP_PAUSE_SPEED,
    WIDE_CAM_FLIP_STAGE2_MIN_SPEED,
    WIDE_CAM_FLIP_REVERSE_STAGE1_SHARE,
    WIDE_CAM_FLIP_REVERSE_STAGE1_DEG_PER_S,
    WIDE_CAM_FLIP_REVERSE_STAGE2_AFTER_M,
    WIDE_CAM_FLIP_REVERSE_STAGE2_AFTER_MS,
    WIDE_CAM_FLIP_REVERSE_STAGE2_DEG_PER_S,
    WIDE_CAM_FLIP_REVERSE_EASE_IN_MS,
    WIDE_CAM_FLIP_REVERSE_EASE_OUT_MS,
    WIDE_CAM_FLIP_REVERSE_STOP_MS,
    WIDE_CAM_FLIP_FORWARD_STAGE1_SHARE,
    WIDE_CAM_FLIP_FORWARD_STAGE1_DEG_PER_S,
    WIDE_CAM_FLIP_FORWARD_STAGE2_AFTER_M,
    WIDE_CAM_FLIP_FORWARD_STAGE2_AFTER_MS,
    WIDE_CAM_FLIP_FORWARD_STAGE2_DEG_PER_S,
    WIDE_CAM_FLIP_FORWARD_EASE_IN_MS,
    WIDE_CAM_FLIP_FORWARD_EASE_OUT_MS,
    WIDE_CAM_FLIP_FORWARD_STOP_MS,
    WIDE_CAM_FOLLOW_DEADZONE,
    WIDE_CAM_FOLLOW_TURN_FACTOR,
    WIDE_CAM_STATIONARY_SPEED,
    WIDE_CAM_MAX_TURN_RAD_PER_S,
    WIDE_CAM_COLLISION_RECOVER_SPEED,
    WIDE_SPIN_MIN_ALIGN,
    WIDE_SPIN_MIN_SPEED,
    WIDE_SPIN_YAW_RATE,
    WIDE_SPIN_CALM_MS,
    WIDE_CAM_IDLE_MS,
    WIDE_CAM_YAW_RETURN_DEG_PER_MS,
    WIDE_CAM_YAW_RETURN_MIN_SPEED,
    WIDE_CAM_OVERRIDE_CANCELS_WAIT,
    WIDE_CAM_OVERRIDE_STOPS_SWING,
    WIDE_CAM_KEEP_VIEW,
    WIDE_CAM_LEGACY_CRASH_CAMERA,
    WIDE_CAM_CORRECT_IGNORE_DEG,
    WIDE_CAM_CORRECT_EASE_IN_MS,
    WIDE_CAM_CORRECT_EASE_OUT_DEG,
    WIDE_CAM_CORRECT_SPEED_INFLUENCE,
    WIDE_CAM_CORRECT_FULL_SPEED,
    WIDE_STICK_YAW_DEADZONE,
    WIDE_STICK_YAW_FULL_AT,
    WIDE_STICK_YAW_CURVE,
    WIDE_STICK_YAW_CURVE_AMOUNT,
    WIDE_STICK_YAW_MIN_SPEED,
    WIDE_STICK_YAW_SPEED,
    WIDE_STICK_YAW_EASE_IN,
    WIDE_STICK_YAW_EASE_IN_MS,
    WIDE_STICK_YAW_EASE_OUT,
    WIDE_STICK_YAW_EASE_OUT_MS,
    WIDE_STICK_YAW_MAX_ACCEL,
    WIDE_STICK_YAW_INVERT,
    WIDE_STICK_PITCH_DEADZONE,
    WIDE_STICK_PITCH_FULL_AT,
    WIDE_STICK_PITCH_CURVE,
    WIDE_STICK_PITCH_CURVE_AMOUNT,
    WIDE_STICK_PITCH_MIN_SPEED,
    WIDE_STICK_PITCH_SPEED,
    WIDE_STICK_PITCH_EASE_IN,
    WIDE_STICK_PITCH_EASE_IN_MS,
    WIDE_STICK_PITCH_EASE_OUT,
    WIDE_STICK_PITCH_EASE_OUT_MS,
    WIDE_STICK_PITCH_MAX_ACCEL,
    WIDE_STICK_PITCH_INVERT,
    WIDE_STICK_DEADZONE_SHAPE,
    WIDE_STICK_AXIS_LOCK,
    WIDE_STICK_COCKPIT_LOOK_AT,
    WIDE_STICK_YAW_MAX_DEG,
    WIDE_STICK_PITCH_MAX_DEG,
    WIDE_STICK_PITCH_MIN_DEG,
    WIDE_PITCH_RETURN_IDLE_MS,
    WIDE_PITCH_RETURN_DEG_PER_S,
    WIDE_PITCH_RETURN_MIN_SPEED,
    WIDE_PITCH_RETURN_EASE_IN_MS,
    WIDE_PITCH_RETURN_EASE_OUT_DEG,
    WIDE_VIBRATE_PED_LOW,
    WIDE_VIBRATE_PED_HIGH,
    WIDE_VIBRATE_PED_MS,
    WIDE_VIBRATE_CRASH_FROM_MPH,
    WIDE_VIBRATE_CRASH_FULL_MPH,
    WIDE_VIBRATE_CRASH_WEAKEST,
    WIDE_VIBRATE_CRASH_STRONGEST,
    WIDE_VIBRATE_CRASH_LIGHT_SHARE,
    WIDE_VIBRATE_CRASH_MS,
    WIDE_ROSTER_POINTER_FROM,
    WIDE_VSYNC,
    WIDE_DRAW_TIMES,
};

SEAT_VAR tCam_telemetry gCamTelemetry;

static int gChange_notice;

int CamTune_TakeChangeNotice(void) {
    int n = gChange_notice;

    gChange_notice = 0;
    return n;
}

#define P(field, grp, unit, macro, def, lo, hi, text) \
    { #field, grp, unit, #macro, text, def, lo, hi, &gCamTune.field }

static tCam_param gParams[] = {
    /* ---- when the camera flips between behind and in front of the car ---- */
    P(flip_delay_reverse_ms, "flip", "ms", WIDE_CAM_FLIP_DELAY_REVERSE_MS, WIDE_CAM_FLIP_DELAY_REVERSE_MS, 0, 10000,
        "How long the car must keep going backwards before the camera swings round to the front. Longer = the camera stays behind the car through short reverses and three-point turns."),
    P(flip_delay_forward_ms, "flip", "ms", WIDE_CAM_FLIP_DELAY_FORWARD_MS, WIDE_CAM_FLIP_DELAY_FORWARD_MS, 0, 10000,
        "How long the car must keep going forward again before the camera swings back behind it."),
    P(flip_min_speed, "flip", "speedo units", WIDE_CAM_FLIP_MIN_SPEED, WIDE_CAM_FLIP_MIN_SPEED, 0, 0.01,
        "A car slower than this does not count as going anywhere: the flip wait is reset. Raise it to need a faster reverse before the camera reacts."),
    P(flip_direction_tolerance, "flip", "cosine", WIDE_CAM_FLIP_DIRECTION_TOLERANCE, WIDE_CAM_FLIP_DIRECTION_TOLERANCE, 0, 0.95,
        "Hysteresis for the forward/backward decision. 0 = the car counts as reversing as soon as its velocity has any component backwards. Above 0 it must clearly go the other way (cosine of the angle to its own axis) before the wait for a flip even starts. Helps when the car is sliding sideways and flickers between forward and backward."),
    P(swing_stop_speed, "flip", "speedo units", WIDE_CAM_SWING_STOP_SPEED, WIDE_CAM_SWING_STOP_SPEED, 0, 0.01,
        "A flip swing in progress stops where it is when the car gets slower than this."),
    /* ---- how a swing moves ---- */
    P(swing_start_deg_per_ms, "swing", "deg per ms of frame time", WIDE_CAM_SWING_START_DEG_PER_MS, WIDE_CAM_SWING_START_DEG_PER_MS, 0.001, 0.5,
        "Size of the first step of a swing (0.03 = 30 degrees a second at the start)."),
    P(swing_accel_deg_per_ms, "swing", "deg per ms of frame time", WIDE_CAM_SWING_ACCEL_DEG_PER_MS, WIDE_CAM_SWING_ACCEL_DEG_PER_MS, 0, 0.5,
        "How fast the swing speeds up: every 10 ms the step grows by this times the frame time, at every frame rate. 0 = a constant speed, higher = snappier ease-in."),
    P(swing_max_deg_per_ms, "swing", "deg per ms of frame time", WIDE_CAM_SWING_MAX_DEG_PER_MS, WIDE_CAM_SWING_MAX_DEG_PER_MS, 0.001, 1.0,
        "The fastest a swing may get (0.1 = 100 degrees a second)."),
    P(flip_swing_scale, "swing", "factor", WIDE_CAM_FLIP_SWING_SCALE, WIDE_CAM_FLIP_SWING_SCALE, 0.05, 3.0,
        "Multiplies the swing's acceleration and top speed while it is the reverse/forward flip (1.0 = like the original game, 0.4 = slower and calmer)."),
    /* ---- the way to the other side in two stages ---- */
    P(flip_two_stage, "flip", "0 or 1", WIDE_CAM_FLIP_TWO_STAGE, WIDE_CAM_FLIP_TWO_STAGE, 0, 1,
        "1 (default) = when the car starts to go the other way the camera goes quickly through the first part of the way round (flip_..._stage1_share), waits there until the car has gone further (flip_..._stage2_after_m) and then does the rest, with soft ends and a soft stop. 0 = the swing in one go, as before; the two-stage settings are then not used."),
    P(flip_start_speed, "flip", "speedo units", WIDE_CAM_FLIP_START_SPEED, WIDE_CAM_FLIP_START_SPEED, 2e-05, 0.01,
        "Two stages: the camera starts to go round once the car is faster than this the other way (0.0003 = 4.7 mph). Replaces flip_min_speed. Keep it above flip_pause_speed."),
    P(flip_start_distance_m, "flip", "metres", WIDE_CAM_FLIP_START_DISTANCE_M, WIDE_CAM_FLIP_START_DISTANCE_M, 0, 50,
        "Two stages: and once the car has gone this far the other way, so a small bump backwards does not move the camera."),
    P(flip_pause_speed, "flip", "speedo units", WIDE_CAM_FLIP_PAUSE_SPEED, WIDE_CAM_FLIP_PAUSE_SPEED, 0, 0.01,
        "Two stages: when the car gets slower than this the camera stops softly where it is; it goes on from there when the car drives on. Replaces swing_stop_speed."),
    P(flip_stage2_min_speed, "flip", "speedo units", WIDE_CAM_FLIP_STAGE2_MIN_SPEED, WIDE_CAM_FLIP_STAGE2_MIN_SPEED, 0, 0.01,
        "Two stages: the car must be faster than this for the second stage to start (0.0006 = 9 mph). 0 = any speed."),
    P(flip_reverse_stage1_share, "flip", "0..1", WIDE_CAM_FLIP_REVERSE_STAGE1_SHARE, WIDE_CAM_FLIP_REVERSE_STAGE1_SHARE, 0, 1,
        "Two stages, forward to reverse: how much of the half turn the first stage does. 0.8 = it stops 36 degrees before the new side. 1 = all of it, no second stage."),
    P(flip_reverse_stage1_deg_per_s, "flip", "deg/s", WIDE_CAM_FLIP_REVERSE_STAGE1_DEG_PER_S, WIDE_CAM_FLIP_REVERSE_STAGE1_DEG_PER_S, 0, 1000,
        "Two stages, forward to reverse: top speed of the first stage. 0 = swing_max_deg_per_ms * flip_swing_scale (0.15 * 0.84 = 126 degrees a second)."),
    P(flip_reverse_stage2_after_m, "flip", "metres", WIDE_CAM_FLIP_REVERSE_STAGE2_AFTER_M, WIDE_CAM_FLIP_REVERSE_STAGE2_AFTER_M, 0, 500,
        "Two stages, forward to reverse: the second stage starts when the car has gone this much further after the end of the first. 0 = distance does not matter. Distance, time (flip_reverse_stage2_after_ms) and speed (flip_stage2_min_speed) must all be reached."),
    P(flip_reverse_stage2_after_ms, "flip", "ms", WIDE_CAM_FLIP_REVERSE_STAGE2_AFTER_MS, WIDE_CAM_FLIP_REVERSE_STAGE2_AFTER_MS, 0, 60000,
        "Two stages, forward to reverse: and when it has driven on for this long after the end of the first stage. 0 = time does not matter."),
    P(flip_reverse_stage2_deg_per_s, "flip", "deg/s", WIDE_CAM_FLIP_REVERSE_STAGE2_DEG_PER_S, WIDE_CAM_FLIP_REVERSE_STAGE2_DEG_PER_S, 1, 1000,
        "Two stages, forward to reverse: top speed of the second stage."),
    P(flip_reverse_ease_in_ms, "flip", "ms", WIDE_CAM_FLIP_REVERSE_EASE_IN_MS, WIDE_CAM_FLIP_REVERSE_EASE_IN_MS, 0, 5000,
        "Two stages, forward to reverse: time to get from standing to the top speed, both stages."),
    P(flip_reverse_ease_out_ms, "flip", "ms", WIDE_CAM_FLIP_REVERSE_EASE_OUT_MS, WIDE_CAM_FLIP_REVERSE_EASE_OUT_MS, 0, 5000,
        "Two stages, forward to reverse: time to slow down from the top speed to standing, at the end of the first stage and of the full turn."),
    P(flip_reverse_stop_ms, "flip", "ms", WIDE_CAM_FLIP_REVERSE_STOP_MS, WIDE_CAM_FLIP_REVERSE_STOP_MS, 0, 5000,
        "Two stages, forward to reverse: soft stop: time from the top speed to standing when the car stops during the switch."),
    P(flip_forward_stage1_share, "flip", "0..1", WIDE_CAM_FLIP_FORWARD_STAGE1_SHARE, WIDE_CAM_FLIP_FORWARD_STAGE1_SHARE, 0, 1,
        "Two stages, reverse to forward: how much of the half turn the first stage does. 0.8 = it stops 36 degrees before the new side. 1 = all of it, no second stage."),
    P(flip_forward_stage1_deg_per_s, "flip", "deg/s", WIDE_CAM_FLIP_FORWARD_STAGE1_DEG_PER_S, WIDE_CAM_FLIP_FORWARD_STAGE1_DEG_PER_S, 0, 1000,
        "Two stages, reverse to forward: top speed of the first stage. 0 = swing_max_deg_per_ms * flip_swing_scale (0.15 * 0.84 = 126 degrees a second)."),
    P(flip_forward_stage2_after_m, "flip", "metres", WIDE_CAM_FLIP_FORWARD_STAGE2_AFTER_M, WIDE_CAM_FLIP_FORWARD_STAGE2_AFTER_M, 0, 500,
        "Two stages, reverse to forward: the second stage starts when the car has gone this much further after the end of the first. 0 = distance does not matter. Distance, time (flip_forward_stage2_after_ms) and speed (flip_stage2_min_speed) must all be reached."),
    P(flip_forward_stage2_after_ms, "flip", "ms", WIDE_CAM_FLIP_FORWARD_STAGE2_AFTER_MS, WIDE_CAM_FLIP_FORWARD_STAGE2_AFTER_MS, 0, 60000,
        "Two stages, reverse to forward: and when it has driven on for this long after the end of the first stage. 0 = time does not matter."),
    P(flip_forward_stage2_deg_per_s, "flip", "deg/s", WIDE_CAM_FLIP_FORWARD_STAGE2_DEG_PER_S, WIDE_CAM_FLIP_FORWARD_STAGE2_DEG_PER_S, 1, 1000,
        "Two stages, reverse to forward: top speed of the second stage."),
    P(flip_forward_ease_in_ms, "flip", "ms", WIDE_CAM_FLIP_FORWARD_EASE_IN_MS, WIDE_CAM_FLIP_FORWARD_EASE_IN_MS, 0, 5000,
        "Two stages, reverse to forward: time to get from standing to the top speed, both stages."),
    P(flip_forward_ease_out_ms, "flip", "ms", WIDE_CAM_FLIP_FORWARD_EASE_OUT_MS, WIDE_CAM_FLIP_FORWARD_EASE_OUT_MS, 0, 5000,
        "Two stages, reverse to forward: time to slow down from the top speed to standing, at the end of the first stage and of the full turn."),
    P(flip_forward_stop_ms, "flip", "ms", WIDE_CAM_FLIP_FORWARD_STOP_MS, WIDE_CAM_FLIP_FORWARD_STOP_MS, 0, 5000,
        "Two stages, reverse to forward: soft stop: time from the top speed to standing when the car stops during the switch."),
    /* ---- everyday following ---- */
    P(follow_deadzone, "follow", "sine of angle", WIDE_CAM_FOLLOW_DEADZONE, WIDE_CAM_FOLLOW_DEADZONE, 0, 0.9,
        "How far the camera may be off the wanted heading before it starts to follow (sine of the angle: 0.1 = 5.7 degrees, 0.3 = 17 degrees, 0.5 = 30 degrees). Bigger = a looser, lazier camera."),
    P(follow_turn_factor, "follow", "factor", WIDE_CAM_FOLLOW_TURN_FACTOR, WIDE_CAM_FOLLOW_TURN_FACTOR, 0, 5,
        "How much of the car's own turn rate is added to the dead zone, so a car that is turning fast does not drag the camera along at once. 0 = none, 1 = as in the original."),
    P(stationary_speed, "follow", "physics speed", WIDE_CAM_STATIONARY_SPEED, WIDE_CAM_STATIONARY_SPEED, 0, 0.01,
        "A car slower than this lets the camera settle straight behind it by itself."),
    P(max_turn_rad_per_s, "follow", "rad/s", WIDE_CAM_MAX_TURN_RAD_PER_S, WIDE_CAM_MAX_TURN_RAD_PER_S, 0.2, 20,
        "The camera heading never turns faster than this, so a sudden change of the car's direction is a quick turn, not a jump (2.8 = 160 degrees a second)."),
    P(collision_recover_speed, "follow", "speedo units", WIDE_CAM_COLLISION_RECOVER_SPEED, WIDE_CAM_COLLISION_RECOVER_SPEED, 0, 0.01,
        "After a crash the camera holds the view it really has until the car is faster than this (this ends the crash hold), then the usual calm time applies and the camera follows again."),
    /* ---- a car out of control ---- */
    P(spin_min_align, "spin", "cosine", WIDE_SPIN_MIN_ALIGN, WIDE_SPIN_MIN_ALIGN, 0, 1,
        "A car moving along its own axis less than this (cosine of the slip angle: 0.7 = 45 degrees) counts as sliding. Lower = only really sideways slides count."),
    P(spin_min_speed, "spin", "speedo units", WIDE_SPIN_MIN_SPEED, WIDE_SPIN_MIN_SPEED, 0, 0.01,
        "The slide test only applies above this speed."),
    P(spin_yaw_rate, "spin", "rad/s", WIDE_SPIN_YAW_RATE, WIDE_SPIN_YAW_RATE, 0.2, 30,
        "Turning faster than this counts as a spin (2.5 = 143 degrees a second)."),
    P(spin_calm_ms, "spin", "ms", WIDE_SPIN_CALM_MS, WIDE_SPIN_CALM_MS, 0, 5000,
        "The car must be calm this long before the camera follows it again after a spin or slide. While spinning the camera keeps its last heading."),
    /* ---- the player takes over ---- */
    P(override_idle_ms, "override", "ms", WIDE_CAM_IDLE_MS, WIDE_CAM_IDLE_MS, 0, 10000,
        "After the stick is released the camera waits this long before it drifts back sideways by itself (up/down: pitch_return_idle_ms)."),
    P(yaw_return_deg_per_ms, "override", "deg per ms", WIDE_CAM_YAW_RETURN_DEG_PER_MS, WIDE_CAM_YAW_RETURN_DEG_PER_MS, 0, 1,
        "How fast the sideways offset that the player set drifts back to behind/in front of the car (0.03 = 30 degrees a second). 0 = never, it stays where the player put it."),
    P(yaw_return_min_speed, "override", "speedo units", WIDE_CAM_YAW_RETURN_MIN_SPEED, WIDE_CAM_YAW_RETURN_MIN_SPEED, 0, 0.01,
        "The offset only drifts back while the car moves faster than this."),
    P(override_cancels_wait, "override", "0 or 1", WIDE_CAM_OVERRIDE_CANCELS_WAIT, WIDE_CAM_OVERRIDE_CANCELS_WAIT, 0, 1,
        "1 = touching the camera restarts the wait before a flip. 0 = the wait carries on while the player moves the camera."),
    P(override_stops_swing, "override", "0 or 1", WIDE_CAM_OVERRIDE_STOPS_SWING, WIDE_CAM_OVERRIDE_STOPS_SWING, 0, 1,
        "1 = touching the camera during an automatic swing stops the swing at once. 0 = the swing carries on."),
    /* ---- keeping the view and the correction afterwards ---- */
    P(keep_view, "correct", "0 or 1", WIDE_CAM_KEEP_VIEW, WIDE_CAM_KEEP_VIEW, 0, 1,
        "1 = the player's own view direction is kept when the automatic heading jumps (the spin guard lets go after a slide). The offset the player built is re-expressed so the camera looks the same way in the world; only what is really left is corrected afterwards. Also: a swing under way when the spin guard engages is stopped, and the drift back does not run during a slide. 0 = the old behaviour (offset stays, view swings round with the jump, which overcorrects)."),
    P(legacy_crash_camera, "correct", "0 or 1", WIDE_CAM_LEGACY_CRASH_CAMERA, WIDE_CAM_LEGACY_CRASH_CAMERA, 0, 1,
        "With a controller: 1 = the original crash camera (after a collision the camera stays where it is, then re-aligns) is used again. 0 (default) = the crash camera is off and the camera simply keeps following the car; its re-alignment was the source of overturning after slides."),
    P(correct_ignore_deg, "correct", "degrees", WIDE_CAM_CORRECT_IGNORE_DEG, WIDE_CAM_CORRECT_IGNORE_DEG, 0, 30,
        "A leftover angle between the camera and the wanted heading smaller than this is eased away without a correction event."),
    P(correct_ease_in_ms, "correct", "ms", WIDE_CAM_CORRECT_EASE_IN_MS, WIDE_CAM_CORRECT_EASE_IN_MS, 0, 5000,
        "The correction after the stick is let go starts slowly and reaches its full speed over this time."),
    P(correct_ease_out_deg, "correct", "degrees", WIDE_CAM_CORRECT_EASE_OUT_DEG, WIDE_CAM_CORRECT_EASE_OUT_DEG, 0, 180,
        "Over the last this many degrees the correction slows down in proportion to what is left, so it arrives softly and never passes the target. 0 = no slowing down."),
    P(correct_speed_influence, "correct", "0..1", WIDE_CAM_CORRECT_SPEED_INFLUENCE, WIDE_CAM_CORRECT_SPEED_INFLUENCE, 0, 1,
        "How much the car's speed scales the correction: 0 = not at all, 1 = fully (a slow car corrects slowly). The top speed is yaw_return_deg_per_ms, reached at correct_full_speed."),
    P(correct_full_speed, "correct", "speedo units", WIDE_CAM_CORRECT_FULL_SPEED, WIDE_CAM_CORRECT_FULL_SPEED, 0.0001, 0.05,
        "The car speed at which the correction runs at its top speed (yaw_return_deg_per_ms)."),
    /* ---- the manual camera (right stick) ---- */
    P(stick_yaw_deadzone, "stick_yaw", "0..1 of stick travel", WIDE_STICK_YAW_DEADZONE, WIDE_STICK_YAW_DEADZONE, 0, 0.9,
        "How far the right stick must move sideways before it moves the camera and counts as the player grabbing it."),
    P(stick_yaw_full_at, "stick_yaw", "0..1 of stick travel", WIDE_STICK_YAW_FULL_AT, WIDE_STICK_YAW_FULL_AT, 0.1, 1,
        "The stick travel sideways that already counts as fully pushed. Below 1 helps with a stick that does not reach its end."),
    P(stick_yaw_curve, "stick_yaw", "method 0..3", WIDE_STICK_YAW_CURVE, WIDE_STICK_YAW_CURVE, 0, 3,
        "Response curve sideways, stick travel to speed: 0 = linear, 1 = power (travel to the power of curve_amount), 2 = S shape (fine near the middle and near the end), 3 = exponential (strength curve_amount)."),
    P(stick_yaw_curve_amount, "stick_yaw", "exponent / strength", WIDE_STICK_YAW_CURVE_AMOUNT, WIDE_STICK_YAW_CURVE_AMOUNT, 0.2, 8,
        "Strength of curve 1 and 3 sideways. Above 1 = finer aiming near the middle, for curve 1 below 1 = quicker near the middle. Not used by curves 0 and 2."),
    P(stick_yaw_min_speed, "stick_yaw", "deg/s", WIDE_STICK_YAW_MIN_SPEED, WIDE_STICK_YAW_MIN_SPEED, 0, 200,
        "Turning speed sideways right at the edge of the dead zone; the curve runs from here to the full speed."),
    P(stick_yaw_speed, "stick_yaw", "deg/s", WIDE_STICK_YAW_SPEED, WIDE_STICK_YAW_SPEED, 0, 1000,
        "Turning speed sideways with the stick fully pushed."),
    P(stick_yaw_ease_in, "stick_yaw", "method 0..6", WIDE_STICK_YAW_EASE_IN, WIDE_STICK_YAW_EASE_IN, 0, 6,
        "How the camera gets up to speed sideways after the stick is pushed or reversed, over ease_in_ms: 0 = none (at once), 1 = linear, 2 = slow start (square), 3 = slower start (cube), 4 = fast start, soft end, 5 = soft at both ends, 6 = exponential (very fast start, long soft end)."),
    P(stick_yaw_ease_in_ms, "stick_yaw", "ms", WIDE_STICK_YAW_EASE_IN_MS, WIDE_STICK_YAW_EASE_IN_MS, 0, 5000,
        "How long that takes sideways. Only used when ease_in is not 0."),
    P(stick_yaw_ease_out, "stick_yaw", "method 0..6", WIDE_STICK_YAW_EASE_OUT, WIDE_STICK_YAW_EASE_OUT, 0, 6,
        "How the camera comes to a stop sideways after the stick is let go, over ease_out_ms: 0 = none (at once), 1 = linear, 2 = slow start (square), 3 = slower start (cube), 4 = fast start, soft end, 5 = soft at both ends, 6 = exponential (very fast start, long soft end)."),
    P(stick_yaw_ease_out_ms, "stick_yaw", "ms", WIDE_STICK_YAW_EASE_OUT_MS, WIDE_STICK_YAW_EASE_OUT_MS, 0, 5000,
        "How long that takes sideways. Only used when ease_out is not 0. The wait before the drift back starts after it."),
    P(stick_yaw_max_accel, "stick_yaw", "deg/s per second", WIDE_STICK_YAW_MAX_ACCEL, WIDE_STICK_YAW_MAX_ACCEL, 0, 20000,
        "The turning speed sideways never changes faster than this, on top of the easing (500 = from standing to 50 deg/s in 0.1 s). 0 = no limit."),
    P(stick_yaw_invert, "stick_yaw", "0 or 1", WIDE_STICK_YAW_INVERT, WIDE_STICK_YAW_INVERT, 0, 1,
        "1 = the stick works the other way round sideways."),
    P(stick_pitch_deadzone, "stick_pitch", "0..1 of stick travel", WIDE_STICK_PITCH_DEADZONE, WIDE_STICK_PITCH_DEADZONE, 0, 0.9,
        "How far the right stick must move up/down before it moves the camera and counts as the player grabbing it."),
    P(stick_pitch_full_at, "stick_pitch", "0..1 of stick travel", WIDE_STICK_PITCH_FULL_AT, WIDE_STICK_PITCH_FULL_AT, 0.1, 1,
        "The stick travel up/down that already counts as fully pushed. Below 1 helps with a stick that does not reach its end."),
    P(stick_pitch_curve, "stick_pitch", "method 0..3", WIDE_STICK_PITCH_CURVE, WIDE_STICK_PITCH_CURVE, 0, 3,
        "Response curve up/down, stick travel to speed: 0 = linear, 1 = power (travel to the power of curve_amount), 2 = S shape (fine near the middle and near the end), 3 = exponential (strength curve_amount)."),
    P(stick_pitch_curve_amount, "stick_pitch", "exponent / strength", WIDE_STICK_PITCH_CURVE_AMOUNT, WIDE_STICK_PITCH_CURVE_AMOUNT, 0.2, 8,
        "Strength of curve 1 and 3 up/down. Above 1 = finer aiming near the middle, for curve 1 below 1 = quicker near the middle. Not used by curves 0 and 2."),
    P(stick_pitch_min_speed, "stick_pitch", "deg/s", WIDE_STICK_PITCH_MIN_SPEED, WIDE_STICK_PITCH_MIN_SPEED, 0, 200,
        "Turning speed up/down right at the edge of the dead zone; the curve runs from here to the full speed."),
    P(stick_pitch_speed, "stick_pitch", "deg/s", WIDE_STICK_PITCH_SPEED, WIDE_STICK_PITCH_SPEED, 0, 1000,
        "Turning speed up/down with the stick fully pushed."),
    P(stick_pitch_ease_in, "stick_pitch", "method 0..6", WIDE_STICK_PITCH_EASE_IN, WIDE_STICK_PITCH_EASE_IN, 0, 6,
        "How the camera gets up to speed up/down after the stick is pushed or reversed, over ease_in_ms: 0 = none (at once), 1 = linear, 2 = slow start (square), 3 = slower start (cube), 4 = fast start, soft end, 5 = soft at both ends, 6 = exponential (very fast start, long soft end)."),
    P(stick_pitch_ease_in_ms, "stick_pitch", "ms", WIDE_STICK_PITCH_EASE_IN_MS, WIDE_STICK_PITCH_EASE_IN_MS, 0, 5000,
        "How long that takes up/down. Only used when ease_in is not 0."),
    P(stick_pitch_ease_out, "stick_pitch", "method 0..6", WIDE_STICK_PITCH_EASE_OUT, WIDE_STICK_PITCH_EASE_OUT, 0, 6,
        "How the camera comes to a stop up/down after the stick is let go, over ease_out_ms: 0 = none (at once), 1 = linear, 2 = slow start (square), 3 = slower start (cube), 4 = fast start, soft end, 5 = soft at both ends, 6 = exponential (very fast start, long soft end)."),
    P(stick_pitch_ease_out_ms, "stick_pitch", "ms", WIDE_STICK_PITCH_EASE_OUT_MS, WIDE_STICK_PITCH_EASE_OUT_MS, 0, 5000,
        "How long that takes up/down. Only used when ease_out is not 0. The wait before the drift back starts after it."),
    P(stick_pitch_max_accel, "stick_pitch", "deg/s per second", WIDE_STICK_PITCH_MAX_ACCEL, WIDE_STICK_PITCH_MAX_ACCEL, 0, 20000,
        "The turning speed up/down never changes faster than this, on top of the easing (500 = from standing to 50 deg/s in 0.1 s). 0 = no limit."),
    P(stick_pitch_invert, "stick_pitch", "0 or 1", WIDE_STICK_PITCH_INVERT, WIDE_STICK_PITCH_INVERT, 0, 1,
        "1 = the stick works the other way round up/down."),
    P(stick_deadzone_shape, "stick", "0 or 1", WIDE_STICK_DEADZONE_SHAPE, WIDE_STICK_DEADZONE_SHAPE, 0, 1,
        "0 = each axis has its own dead zone (easy to move along one axis only). 1 = round: the distance from the middle counts, so diagonals are smooth; each axis still uses its own dead zone value."),
    P(stick_axis_lock, "stick", "0..1", WIDE_STICK_AXIS_LOCK, WIDE_STICK_AXIS_LOCK, 0, 1,
        "An axis pushed less than this share of the other one is ignored, so a mostly sideways push does not also tilt the camera (0.3 = ignore below 30 percent). 0 = off, 1 = only ever one axis."),
    P(stick_cockpit_look_at, "stick", "0..1 of stick travel", WIDE_STICK_COCKPIT_LOOK_AT, WIDE_STICK_COCKPIT_LOOK_AT, 0.05, 0.95,
        "Cockpit view: how far the stick must go sideways to look left or right."),
    P(stick_yaw_max_deg, "stick_yaw", "degrees", WIDE_STICK_YAW_MAX_DEG, WIDE_STICK_YAW_MAX_DEG, 5, 180,
        "The furthest the stick can turn the camera sideways away from its automatic place. 180 = all the way round, no limit."),
    P(stick_pitch_max_deg, "stick_pitch", "degrees", WIDE_STICK_PITCH_MAX_DEG, WIDE_STICK_PITCH_MAX_DEG, 0, 80,
        "The highest the stick can raise the camera above its normal place."),
    P(stick_pitch_min_deg, "stick_pitch", "degrees", WIDE_STICK_PITCH_MIN_DEG, WIDE_STICK_PITCH_MIN_DEG, -60, 0,
        "The lowest the stick can bring it (negative = below its normal place)."),
    P(pitch_return_idle_ms, "override", "ms", WIDE_PITCH_RETURN_IDLE_MS, WIDE_PITCH_RETURN_IDLE_MS, 0, 10000,
        "After the stick is released up/down the camera waits this long before it drifts back to its normal height (sideways: override_idle_ms)."),
    P(pitch_return_deg_per_s, "override", "deg/s", WIDE_PITCH_RETURN_DEG_PER_S, WIDE_PITCH_RETURN_DEG_PER_S, 0, 500,
        "How fast the up/down angle drifts back. 0 = never, it stays where the player put it."),
    P(pitch_return_min_speed, "override", "speedo units", WIDE_PITCH_RETURN_MIN_SPEED, WIDE_PITCH_RETURN_MIN_SPEED, 0, 0.01,
        "The up/down angle only drifts back while the car is at least this fast. 0 = also when it stands."),
    P(pitch_return_ease_in_ms, "override", "ms", WIDE_PITCH_RETURN_EASE_IN_MS, WIDE_PITCH_RETURN_EASE_IN_MS, 0, 5000,
        "The up/down drift back reaches its full speed over this time. 0 = at once."),
    P(pitch_return_ease_out_deg, "override", "degrees", WIDE_PITCH_RETURN_EASE_OUT_DEG, WIDE_PITCH_RETURN_EASE_OUT_DEG, 0, 90,
        "Over the last this many degrees the up/down drift back slows down. 0 = no slowing down."),
    /* ---- controller vibration ---- */
    P(vibrate_ped_low, "vibration", "0..1", WIDE_VIBRATE_PED_LOW, WIDE_VIBRATE_PED_LOW, 0, 1,
        "Controller vibration when your car hits a pedestrian: strength of the heavy motor (a dull thump). 0 = off."),
    P(vibrate_ped_high, "vibration", "0..1", WIDE_VIBRATE_PED_HIGH, WIDE_VIBRATE_PED_HIGH, 0, 1,
        "The same: strength of the light motor (a fine buzz). Both at 0 = no vibration."),
    P(vibrate_ped_ms, "vibration", "ms", WIDE_VIBRATE_PED_MS, WIDE_VIBRATE_PED_MS, 0, 2000,
        "The same: how long it lasts."),
    P(vibrate_crash_from_mph, "vibration", "mph", WIDE_VIBRATE_CRASH_FROM_MPH, WIDE_VIBRATE_CRASH_FROM_MPH, 0, 100,
        "Controller vibration when your car crashes into a wall, another car or an object: a crash that changes your speed by less than this is not felt."),
    P(vibrate_crash_full_mph, "vibration", "mph", WIDE_VIBRATE_CRASH_FULL_MPH, WIDE_VIBRATE_CRASH_FULL_MPH, 1, 200,
        "A crash that changes your speed by this much or more has the strongest vibration."),
    P(vibrate_crash_weakest, "vibration", "0..1", WIDE_VIBRATE_CRASH_WEAKEST, WIDE_VIBRATE_CRASH_WEAKEST, 0, 1,
        "Strength of the lightest crash that is felt. In between it grows with the crash."),
    P(vibrate_crash_strongest, "vibration", "0..1", WIDE_VIBRATE_CRASH_STRONGEST, WIDE_VIBRATE_CRASH_STRONGEST, 0, 1,
        "Strength of the hardest crash. Both strengths at 0 = no crash vibration."),
    P(vibrate_crash_light_share, "vibration", "0..1", WIDE_VIBRATE_CRASH_LIGHT_SHARE, WIDE_VIBRATE_CRASH_LIGHT_SHARE, 0, 1,
        "How strong the light motor runs compared to the heavy one in a crash."),
    P(vibrate_crash_ms, "vibration", "ms", WIDE_VIBRATE_CRASH_MS, WIDE_VIBRATE_CRASH_MS, 0, 2000,
        "How long the hardest crash vibrates; the lightest takes 40 percent of it."),
    /* ---- the developer wheel ---- */
    P(roster_pointer_from, "roster", "0..1 of stick travel", WIDE_ROSTER_POINTER_FROM, WIDE_ROSTER_POINTER_FROM, 0.01, 0.9,
        "The developer wheel (hold LB): how far the right stick must be pushed for the pointer to appear. Below this it is hidden and nothing is selected (0.15 = 15% of the way)."),
    /* ---- the display ---- */
    P(vsync, "display", "0 or 1", WIDE_VSYNC, WIDE_VSYNC, 0, 1,
        "Vertical sync. 1 = the display paces the game (120 Hz = 120 fps), no tearing. 0 = as many frames as the computer can draw, up to 500 fps; the picture can tear. Works at once."),
    P(draw_times, "display", "times", WIDE_DRAW_TIMES, WIDE_DRAW_TIMES, 1, 4,
        "For testing: how often every frame's picture is drawn. More than 1 must look and play exactly the same, only slower: 2 = the same picture twice, 3 and 4 = also once from another place."),
};

int CamTune_Count(void) {

    return (int)(sizeof(gParams) / sizeof(gParams[0]));
}

const tCam_param* CamTune_At(int pIndex) {

    if (pIndex < 0 || pIndex >= CamTune_Count()) {
        return NULL;
    }
    return &gParams[pIndex];
}

const tCam_param* CamTune_Find(const char* pName) {
    int i;

    for (i = 0; i < CamTune_Count(); i++) {
        if (strcmp(gParams[i].name, pName) == 0) {
            return &gParams[i];
        }
    }
    return NULL;
}

int CamTune_Set(const char* pName, double pValue, double* pApplied) {
    const tCam_param* p;

    if (strcmp(pName, "camera_stick_deadzone") == 0) {
        /* the name from before the axes were separate: sets both */
        CamTune_Set("stick_pitch_deadzone", pValue, NULL);
        pName = "stick_yaw_deadzone";
    }
    p = CamTune_Find(pName);

    if (p == NULL) {
        return 0;
    }
    if (pValue < p->min) {
        pValue = p->min;
    }
    if (pValue > p->max) {
        pValue = p->max;
    }
    if (*p->value != pValue) {
        gChange_notice = 1;
    }
    *p->value = pValue;
    if (pApplied != NULL) {
        *pApplied = pValue;
    }
    return 1;
}

void CamTune_Reset(const char* pName) {
    int i;

    for (i = 0; i < CamTune_Count(); i++) {
        if (pName == NULL || strcmp(gParams[i].name, pName) == 0) {
            if (*gParams[i].value != gParams[i].def) {
                gChange_notice = 1;
            }
            *gParams[i].value = gParams[i].def;
        }
    }
}

int CamTune_Changed(void) {
    int i;
    int n = 0;

    for (i = 0; i < CamTune_Count(); i++) {
        if (*gParams[i].value != gParams[i].def) {
            n++;
        }
    }
    return n;
}

const char* CamTune_Algorithm(void) {

    return "HOW THE AUTOMATIC CAMERA ALIGNMENT WORKS (outside view, game controller)\n"
           "\n"
           "Each frame the camera computes a wanted heading from the car's velocity direction ('direction'), flattened to the ground. 'align' is the\n"
           "cosine between the car's own axis and that direction: +1 driving forwards, -1 driving backwards, 0 sliding sideways. The camera is either\n"
           "BEHIND the car (camera_sign 0, driving forwards) or IN FRONT of it (camera_sign 1, reversing), so you always look along the road you are going.\n"
           "\n"
           "1. SPIN GUARD (group 'spin'). If the car is moving fast enough (spin_min_speed) but its align is below spin_min_align (a sideways slide), or its\n"
           "   yaw rate exceeds spin_yaw_rate, the car is out of control. The camera then HOLDS its last heading and the flip wait is cleared. It follows\n"
           "   again only after the car has been calm for spin_calm_ms.\n"
           "2. FLIP DECISION (group 'flip'). If the car goes the other way than the camera expects (align < 0 while the camera is behind, align >= 0 while it\n"
           "   is in front, widened by flip_direction_tolerance), the camera does NOT move at first: it keeps looking where it was. A timer counts how long\n"
           "   the car has gone the other way, only while it is faster than flip_min_speed. When the timer passes flip_delay_reverse_ms (going backwards)\n"
           "   or flip_delay_forward_ms (going forwards again) the camera flips side and a swing starts. If the car goes the right way again the timer resets.\n"
           "   Any camera movement by the player resets the timer (override_cancels_wait) and a flying car never flips.\n"
           "3. THE SWING (group 'swing'). The camera turns round at a small angle per frame: it starts at swing_start_deg_per_ms * frame ms, grows by\n"
           "   swing_accel_deg_per_ms * frame ms for every 10 ms (ease-in, the same at every frame rate), and is capped at swing_max_deg_per_ms * frame ms.\n"
           "   For a flip swing these are scaled by flip_swing_scale. The swing stops when the camera reaches the wanted heading, when the car slows below\n"
           "   swing_stop_speed, or when the player touches the right stick (override_stops_swing); in the last two cases the camera stays exactly where it is.\n"
           "   What is left of a stopped swing is completed (by the correction, 5.) only while the car still goes that way. When the car sets off the other way\n"
           "   (faster than swing_stop_speed) the rest is dropped at once, event 'unfinished swing DROPPED', and the camera goes back from where it is.\n"
           "   TWO STAGES (flip_two_stage 1, the default) replaces the timer and the swing above for the change of side: the camera starts once the car goes the other\n"
           "   way faster than flip_start_speed for flip_start_distance_m (and flip_delay_..._ms). Each way has its own settings, flip_reverse_... and\n"
           "   flip_forward_...: stage 1 turns it through ..._stage1_share of the half turn, top speed ..._stage1_deg_per_s or, when that is 0,\n"
           "   swing_max_deg_per_ms * flip_swing_scale, not limited by max_turn_rad_per_s. There it waits, and only follows the car's own turning, until the car has gone\n"
           "   ..._stage2_after_m further, ..._stage2_after_ms have passed and it is faster than flip_stage2_min_speed; stage 2 does the rest at ..._stage2_deg_per_s.\n"
           "   Speeds change over ..._ease_in_ms and ..._ease_out_ms. When the car gets\n"
           "   slower than flip_pause_speed the camera stops softly (..._stop_ms) and goes on from there; when it drives the other way again the camera goes back.\n"
           "4. EVERYDAY FOLLOW (group 'follow'). Without a swing the camera starts to follow when the sine of the angle between its heading and the wanted\n"
           "   heading exceeds follow_deadzone plus the car's own turn this frame (times follow_turn_factor), or when the car is nearly stopped\n"
           "   (stationary_speed). Whatever the camera does, its heading never turns faster than max_turn_rad_per_s. After a crash the camera stays put\n"
           "   until the car is faster than collision_recover_speed.\n"
           "5. THE PLAYER TAKES OVER (group 'override'). Moving the right stick past stick_yaw_deadzone sets a manual offset (camera_yaw_deg). While the stick is\n"
           "   active nothing is automatic; after override_idle_ms of stick idleness the offset drifts back at yaw_return_deg_per_ms, but only while the car is\n"
           "   faster than yaw_return_min_speed. That drift is the CORRECTION (group 'correct'): it takes the shortest way, eases in over correct_ease_in_ms,\n"
           "   slows down over the last correct_ease_out_deg degrees (never passes the target), scales with car speed (correct_speed_influence, correct_full_speed),\n"
           "   its top speed is yaw_return_deg_per_ms, and a leftover below correct_ignore_deg is eased away without an event. It does not run during a slide (spin guard).\n"
           "   keep_view: when the spin guard lets go after a slide the automatic heading jumps; the player's own offset is re-expressed so the camera keeps looking\n"
           "   the same way in the world, and only the real leftover is corrected. Events 'view kept', 'correction START' and 'correction END' (with the leftover angle) show it.\n"
           "6. THE MANUAL CAMERA (groups 'stick', 'stick_yaw' = sideways, 'stick_pitch' = up/down; group=stick lists all three). Each axis has the same settings:\n"
           "   dead zone (deadzone, full_at) -> response curve (curve, curve_amount) -> speed between min_speed and speed -> easing when pushed or reversed (ease_in,\n"
           "   ease_in_ms) and when let go (ease_out, ease_out_ms) -> limit on the change of speed (max_accel) -> limits of the angle (stick_yaw_max_deg,\n"
           "   stick_pitch_max_deg, stick_pitch_min_deg). A push that comes while the camera still moves starts from the speed it has. Both axes together: stick_deadzone_shape,\n"
           "   stick_axis_lock. The way back: sideways see 5., up/down the pitch_return_ values in 'override'. camera_get_state shows the stick at every stage;\n"
           "   the camera_stick tool holds the stick for a moment, to compare settings without touching the controller.\n"
           "\n"
           "TYPICAL COMPLAINTS AND WHICH VALUES TO TRY\n"
           "- Camera swings round too early when I reverse a little: raise flip_start_distance_m, flip_start_speed (with flip_two_stage 0: flip_delay_reverse_ms, flip_min_speed).\n"
           "- Camera is slow to show the road when I reverse for a long time: raise flip_swing_scale, lower flip_reverse_stage2_after_m (with flip_two_stage 0: lower flip_delay_reverse_ms, flip_min_speed).\n"
           "- Two stages: faster first part: raise flip_swing_scale. The camera reacts to small bumps: raise flip_start_distance_m, flip_start_speed. The last part comes too\n"
           "  early or late: flip_reverse_stage2_after_m, flip_forward_stage2_after_m. Stops too hard or too soft when the car stops: the ..._stop_ms values.\n"
           "- The swing starts abruptly or feels jerky: lower swing_start_deg_per_ms or swing_accel_deg_per_ms.\n"
           "- The camera flickers between front and back while the car slides sideways: raise flip_direction_tolerance, raise spin_min_align (more slides count as out of control), raise spin_calm_ms.\n"
           "- The camera lags too much behind in corners: lower follow_deadzone, raise max_turn_rad_per_s.\n"
           "- The camera is too nervous (always correcting): raise follow_deadzone and follow_turn_factor.\n"
           "- The camera chases a spinning car: lower spin_yaw_rate, raise spin_min_align, raise spin_calm_ms (all make the spin guard engage sooner and stay longer).\n"
           "- After a drift the camera overcorrects / turns too far: keep_view must be 1; lower yaw_return_deg_per_ms, raise correct_ease_out_deg.\n"
           "- The correction is too abrupt: raise correct_ease_in_ms and correct_ease_out_deg, raise correct_speed_influence.\n"
           "- The camera fights me when I use the right stick: raise override_idle_ms, make sure override_stops_swing is 1.\n"
           "- The stick is too slow or too fast: stick_yaw_speed, stick_pitch_speed. Too twitchy for small moves: curve 1 with curve_amount 1.5 to 2.5.\n"
           "- The stick starts or stops too abruptly: ease_in / ease_out 5 with 100 to 300 ms. The camera drifts without touching it: raise the dead zones.\n"
           "- Sideways pushes also tilt the camera: stick_axis_lock 0.2 to 0.4.\n"
           "Use camera_get_state and camera_get_recent to see what the camera actually did, then change values with camera_set_params.\n";
}

/* ---- events and trace ---- */

#define EVENT_RING 256
#define SAMPLE_RING 600
#define SAMPLE_PERIOD_MS 33

typedef struct {
    unsigned time_ms;
    char text[112];
} tEvent;

static tEvent gEvents[EVENT_RING];
static int gEvent_head; /* next slot */
static int gEvent_count;
static tCam_sample gSamples[SAMPLE_RING];
static int gSample_head;
static int gSample_count;
static unsigned gLast_sample_time;

SEAT_VAR tCam_frame gCamFrame;
SEAT_VAR const char* gCamTune_why;
SEAT_VAR const char* gCamTune_idle_why;

SEAT_VAR static double gSh_yaw;
SEAT_VAR static int gSh_sign = -1;
SEAT_VAR static double gUnattr_pending;

static double OffsetDeg(int pYaw) {

    return (double)(short)(unsigned short)pYaw * 360.0 / 65536.0;
}

static double AngDiffDeg(double pA, double pB) {
    double d = pB - pA;

    while (d > 180.0) {
        d -= 360.0;
    }
    while (d < -180.0) {
        d += 360.0;
    }
    return d;
}

void CamTune_Accept(int pYaw, int pSign) {

    gSh_yaw = OffsetDeg(pYaw);
    gSh_sign = pSign != 0;
}

void CamTune_Shadow(const char* pPoint, int pYaw, int pSign) {
    double y = OffsetDeg(pYaw);

    if (gSh_sign >= 0 && gCamTune_why == NULL) {
        double d = AngDiffDeg(gSh_yaw, y);

        if (fabs(d) > 0.1) {
            CamTune_Event("UNATTRIBUTED offset %.1f deg at %s", d, pPoint);
            gUnattr_pending += d;
        }
        if ((pSign != 0) != gSh_sign) {
            CamTune_Event("UNATTRIBUTED side change at %s", pPoint);
        }
    }
    gSh_yaw = y;
    gSh_sign = pSign != 0;
}

void CamTune_UnattributedBase(double pDeg, const char* pPoint) {

    CamTune_Event("UNATTRIBUTED base %.1f deg at %s", pDeg, pPoint);
    gUnattr_pending += pDeg;
}

double CamTune_TakeUnattributed(void) {
    double d = gUnattr_pending;

    gUnattr_pending = 0.0;
    return d;
}
SEAT_VAR float gCamPending_stick;
SEAT_VAR float gCamPending_correction;
SEAT_VAR static tCam_sample gAccum; /* sums of the d_ values over the frames since the last kept sample */

#define RECORD_MAX 8192
static tCam_frame* gRecord;
static int gRecord_count;
static int gRecord_on;
static unsigned gRecord_start_ms;
static unsigned gRecord_end_ms;
static unsigned gRecord_seq;

unsigned CamTune_Now(void);

static unsigned Now(void) {

    return gHarness_platform.GetTicks != NULL ? (unsigned)gHarness_platform.GetTicks() : 0u;
}

void CamTune_Event(const char* pFormat, ...) {
    va_list ap;
    tEvent* e = &gEvents[gEvent_head];

    e->time_ms = Now();
    va_start(ap, pFormat);
    vsnprintf(e->text, sizeof(e->text), pFormat, ap);
    va_end(ap);
    gEvent_head = (gEvent_head + 1) % EVENT_RING;
    if (gEvent_count < EVENT_RING) {
        gEvent_count++;
    }
}

unsigned CamTune_Now(void) {

    return Now();
}

int CamTune_EventCount(void) {

    return gEvent_count;
}

void CamTune_EventAt(int pIndexFromNewest, unsigned* pTime_ms, const char** pText) {
    int slot = (gEvent_head - 1 - pIndexFromNewest + 2 * EVENT_RING) % EVENT_RING;

    *pTime_ms = gEvents[slot].time_ms;
    *pText = gEvents[slot].text;
}

void CamTune_Sample(void) {
    unsigned now = Now();
    tCam_sample* s;

    if (!gCamTelemetry.valid || now - gLast_sample_time < SAMPLE_PERIOD_MS) {
        return;
    }
    gLast_sample_time = now;
    s = &gSamples[gSample_head];
    s->time_ms = now;
    s->speedo_speed = (float)gCamTelemetry.speedo_speed;
    s->align = (float)gCamTelemetry.align;
    s->camera_yaw_deg = (float)gCamTelemetry.camera_yaw_deg;
    s->swing_deg_per_frame = (float)gCamTelemetry.swing_deg_per_frame;
    s->flip_stage = (unsigned char)gCamTelemetry.flip_stage;
    s->car_yaw_rate = (float)gCamTelemetry.car_yaw_rate;
    s->heading_error_deg = (float)gCamTelemetry.heading_error_deg;
    s->flip_wait_ms = (float)gCamTelemetry.flip_wait_ms;
    s->flags = (unsigned char)((gCamTelemetry.camera_sign ? 1 : 0) | (gCamTelemetry.spinning ? 2 : 0) | (gCamTelemetry.swinging ? 4 : 0)
        | (gCamTelemetry.flip_pending ? 8 : 0) | (gCamTelemetry.flying ? 16 : 0));
    s->view = gCamFrame.view;
    s->target = gCamFrame.target;
    s->base = gCamFrame.base;
    s->travel = gCamFrame.travel;
    s->view_to_travel = gCamFrame.view_to_travel;
    s->d_follow = gAccum.d_follow;
    s->d_swing = gAccum.d_swing;
    s->d_flip_swing = gAccum.d_flip_swing;
    s->d_crash = gAccum.d_crash;
    s->d_collision = gAccum.d_collision;
    s->d_external = gAccum.d_external;
    s->d_stick = gAccum.d_stick;
    s->d_correction = gAccum.d_correction;
    s->d_follow_auto = gAccum.d_follow_auto;
    s->d_follow_stick = gAccum.d_follow_stick;
    s->d_follow_corr = gAccum.d_follow_corr;
    s->d_unattributed = gAccum.d_unattributed;
    s->d_follow_jump = gAccum.d_follow_jump;
    s->state = (unsigned char)(((gCamFrame.flags & 4) ? 1 : 0) | ((gCamFrame.flags & 16) ? 2 : 0) | ((gCamFrame.flags & 32) ? 4 : 0) | ((gCamFrame.mode + 2) << 4));
    memset(&gAccum, 0, sizeof(gAccum));
    gSample_head = (gSample_head + 1) % SAMPLE_RING;
    if (gSample_count < SAMPLE_RING) {
        gSample_count++;
    }
}

int CamTune_SampleCount(void) {

    return gSample_count;
}

const tCam_sample* CamTune_SampleAt(int pIndexFromNewest) {
    int slot;

    if (pIndexFromNewest < 0 || pIndexFromNewest >= gSample_count) {
        return NULL;
    }
    slot = (gSample_head - 1 - pIndexFromNewest + 2 * SAMPLE_RING) % SAMPLE_RING;
    return &gSamples[slot];
}

/* ---- every frame ---- */

void CamTune_EndFrame(void) {
    tCam_frame* f = &gCamFrame;

    /* the sums for the next kept sample (all frames, also the ones that are not kept) */
    gAccum.d_follow += f->d_follow;
    gAccum.d_swing += f->d_swing;
    gAccum.d_flip_swing += f->d_flip_swing;
    gAccum.d_crash += f->d_crash;
    gAccum.d_collision += f->d_collision;
    gAccum.d_external += f->d_external;
    gAccum.d_stick += f->d_stick;
    gAccum.d_correction += f->d_correction;
    gAccum.d_follow_auto += f->d_follow_auto;
    gAccum.d_follow_stick += f->d_follow_stick;
    gAccum.d_follow_corr += f->d_follow_corr;
    gAccum.d_unattributed += f->d_unattributed;
    gAccum.d_follow_jump += f->d_follow_jump;
    if (gRecord_on) {
        unsigned now = Now();

        if (gRecord_count >= RECORD_MAX || (int)(now - gRecord_end_ms) >= 0) {
            gRecord_on = 0;
        } else {
            f->seq = gRecord_seq++;
            f->time_ms = now - gRecord_start_ms;
            gRecord[gRecord_count++] = *f;
        }
    }
    f->seq = 0;
}

int CamTune_RecordStart(double pSeconds) {

    if (gRecord == NULL) {
        gRecord = (tCam_frame*)malloc(sizeof(tCam_frame) * RECORD_MAX);
        if (gRecord == NULL) {
            return 0;
        }
    }
    if (pSeconds < 1.0) {
        pSeconds = 1.0;
    }
    if (pSeconds > 60.0) {
        pSeconds = 60.0;
    }
    gRecord_count = 0;
    gRecord_seq = 0;
    gRecord_start_ms = Now();
    gRecord_end_ms = gRecord_start_ms + (unsigned)(pSeconds * 1000.0);
    gRecord_on = 1;
    return 1;
}

void CamTune_RecordStop(void) {

    gRecord_on = 0;
}

int CamTune_RecordActive(void) {

    if (gRecord_on && (int)(Now() - gRecord_end_ms) >= 0) {
        gRecord_on = 0;
    }
    return gRecord_on;
}

int CamTune_RecordCount(void) {

    return gRecord_count;
}

const tCam_frame* CamTune_RecordAt(int pIndex) {

    return (gRecord != NULL && pIndex >= 0 && pIndex < gRecord_count) ? &gRecord[pIndex] : NULL;
}

double CamTune_RecordSeconds(void) {

    return gRecord_count > 0 ? gRecord[gRecord_count - 1].time_ms / 1000.0 : 0.0;
}
