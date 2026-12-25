#ifndef HARNESS_WIDE_TUNING_H
#define HARNESS_WIDE_TUNING_H

/*
 * dethrace-wide: every number that was picked by feel, in one place, so it is easy to find and change.
 * Times are in milliseconds, speeds in the units noted. These only affect the dethrace-wide additions
 * (game controller, camera, recorder); the original game's own values are not here.
 */

/* ---- Game controller: stick and trigger dead zones (0..1 of full travel) ---- */
#define WIDE_PAD_DEADZONE_STEER 0.12f   /* left stick, steering */
#define WIDE_PAD_DEADZONE_TRIGGER 0.05f /* accelerator and brake triggers */
/* Which device is "in use": a stick must move more than this and be past the second value to count as the player using the pad */
#define WIDE_PAD_ACTIVE_AXIS_DELTA 0.05f
#define WIDE_PAD_ACTIVE_AXIS_MIN 0.25f

/* ---- Analog steering (game controller only) ---- */
/* The stick's range is spread over a smaller turn as the car gets faster: 1 / (1 + (mph / this)^2). 50 = half the turn at 50 mph */
#define WIDE_STEER_HALF_MPH 50.0
/* How fast the wheel may move towards the stick, in curvature per physics step */
#define WIDE_STEER_MAX_STEP 0.015

/* ---- Gas pedal: the right trigger asks for a speed, not for engine power that keeps adding speed ---- */
#define WIDE_GAS_FULL 0.95f      /* trigger pull (0..1) from which it is full power, no target speed (overtaking, top speed) */
#define WIDE_GAS_EASE_MPH 4.0f     /* the push fades out over this many mph below the target speed, */
#define WIDE_GAS_EASE 0.25f        /* or over this part of the target speed if that is more */
#define WIDE_GAS_CURVE 0.7f        /* push = pull to this power: below 1 makes a slight pull stronger, so that it overcomes the rolling resistance */
#define WIDE_GAS_GRIP 0.88f        /* part of the tyres' grip a nearly full pull uses: about what the spinning wheels of a full one leave */
#define WIDE_GAS_IDLE_REVS 1000.0f /* the engine does not sound slower than this while the trigger is pulled */
#define WIDE_GAS_TOP_DEFAULT 150 /* mph, when the car file gives no top speed */
#define WIDE_MPH_PER_SPEEDO 15525.0f /* speedo_speed to mph */
#define WIDE_CAM_SLIP_MS 150.0 /* how slowly the camera takes over small changes of the angle between the car and the way it goes */
#define WIDE_CAM_SLIP_MAX_DEG 3.0 /* and how far it may be behind */
#define WIDE_MPH_PER_MS 2.23694 /* metres a second (the physics code) to mph */

/* ---- Drifting: handbrake (A) and gas together, like the handbrake key and the accelerate key ---- */
#define WIDE_DRIFT_GAS_MIN 0.15f              /* trigger pull (0..1) from which the gas counts as full power while the handbrake is held. Steering is also not softened at speed then */

/* ---- Outside camera: right stick orbit and the way it drifts back (game controller only) ---- */
#define WIDE_CAM_IDLE_MS 400.0f               /* was 600.0f, before that 1200.0f. wait after the stick is released before the camera drifts back (sideways; up and down has WIDE_PITCH_RETURN_IDLE_MS) */
#define WIDE_CAM_YAW_RETURN_DEG_PER_MS 0.05f  /* was 0.02f, before that 0.03f. sideways drift back: 0.05 = 50 degrees a second */
#define WIDE_CAM_YAW_RETURN_MIN_SPEED 0.00015 /* was 0.0003. only drifts back while the car is moving (speedo units) */

/* ---- Reverse and forward camera (GTA style, game controller only) ---- */
#define WIDE_CAM_FLIP_DELAY_REVERSE_MS 1   /* was 1300. going backwards this long before the camera swings round */
#define WIDE_CAM_FLIP_DELAY_FORWARD_MS 1    /* was 700. going forward again this long before it swings back */
#define WIDE_CAM_FLIP_MIN_SPEED 0.0012        /* was 0.0006. slower than this does not count as going anywhere (speedo units) */
#define WIDE_CAM_FLIP_SWING_SCALE 0.84        /* was 0.6, before that 0.4. speed of that swing compared to the original (1.0) */
#define WIDE_CAM_SWING_STOP_SPEED 0.0004      /* the car slower than this (speedo units) stops a swing in progress where it is */

/* ---- How the swing itself moves (game controller only; the keyboard keeps the original numbers) ---- */
/* The swing turns the camera by a small angle every frame. It starts at start * frame ms degrees, grows by accel * frame ms degrees every frame
   (so it eases in) and never exceeds max * frame ms degrees a frame. All in degrees per millisecond of frame time. */
#define WIDE_CAM_SWING_START_DEG_PER_MS 0.002  /* was 0.03. the first step of a swing: 0.03 = 30 degrees a second */
#define WIDE_CAM_SWING_ACCEL_DEG_PER_MS 0.0016  /* was 0.03. how fast the swing speeds up (in the original: 0.03) */
#define WIDE_CAM_SWING_MAX_DEG_PER_MS 0.15     /* was 0.05, before that 0.1. the fastest a swing may get: 0.15 = 150 degrees a second (in the original: 0.1) */

/* ---- Reverse and forward camera in two stages (harness/camflip.c) ----
   The top speed of the first stage is WIDE_CAM_SWING_MAX_DEG_PER_MS * WIDE_CAM_FLIP_SWING_SCALE. */
#define WIDE_CAM_FLIP_TWO_STAGE 1 /* was 0. 1 = the camera goes round in two stages, 0 = in one go like before (flip_min_speed, swing_accel, swing_stop_speed) */
#define WIDE_CAM_FLIP_START_SPEED 0.0003 /* the car must be faster than this for the first stage to start or go on: 0.0003 = 4.7 mph (speedo units) */
#define WIDE_CAM_FLIP_START_DISTANCE_M 0.5 /* and must have gone this far the other way, so a little bump backwards does nothing (metres) */
#define WIDE_CAM_FLIP_PAUSE_SPEED 0.00015 /* slower than this the car counts as stopped and the camera stops softly: 0.00015 = 2.3 mph (speedo units) */
#define WIDE_CAM_FLIP_STAGE2_MIN_SPEED 0.0 /* the car must be faster than this for the second stage to start (speedo units), 0 = any speed */
/* forward to reverse */
#define WIDE_CAM_FLIP_REVERSE_STAGE1_SHARE 0.8 /* how much of the half turn the first stage does. 0.8 = it stops 36 degrees before the new side. 1 = all of it, no second stage */
#define WIDE_CAM_FLIP_REVERSE_STAGE1_DEG_PER_S 0 /* top speed of the first stage. 0 = swing_max_deg_per_ms * flip_swing_scale (0.15 * 0.84 = 126 degrees a second) */
#define WIDE_CAM_FLIP_REVERSE_STAGE2_AFTER_M 2.0 /* was 6. the second stage starts when the car has gone this much further after the end of the first. 0 = distance does not matter. Distance, time (stage2_after_ms) and speed (flip_stage2_min_speed) must all be reached */
#define WIDE_CAM_FLIP_REVERSE_STAGE2_AFTER_MS 0 /* and when it has driven on for this long after the end of the first stage. 0 = time does not matter */
#define WIDE_CAM_FLIP_REVERSE_STAGE2_DEG_PER_S 45.0 /* top speed of the second stage */
#define WIDE_CAM_FLIP_REVERSE_EASE_IN_MS 500 /* time to get from standing to the top speed, both stages */
#define WIDE_CAM_FLIP_REVERSE_EASE_OUT_MS 400 /* time to slow down from the top speed to standing, at the end of the first stage and of the full turn */
#define WIDE_CAM_FLIP_REVERSE_STOP_MS 400 /* soft stop: time from the top speed to standing when the car stops during the switch */
/* reverse to forward */
#define WIDE_CAM_FLIP_FORWARD_STAGE1_SHARE 0.8 /* how much of the half turn the first stage does. 0.8 = it stops 36 degrees before the new side. 1 = all of it, no second stage */
#define WIDE_CAM_FLIP_FORWARD_STAGE1_DEG_PER_S 0 /* top speed of the first stage. 0 = swing_max_deg_per_ms * flip_swing_scale (0.15 * 0.84 = 126 degrees a second) */
#define WIDE_CAM_FLIP_FORWARD_STAGE2_AFTER_M 2.0 /* was 6. the second stage starts when the car has gone this much further after the end of the first. 0 = distance does not matter. Distance, time (stage2_after_ms) and speed (flip_stage2_min_speed) must all be reached */
#define WIDE_CAM_FLIP_FORWARD_STAGE2_AFTER_MS 0 /* and when it has driven on for this long after the end of the first stage. 0 = time does not matter */
#define WIDE_CAM_FLIP_FORWARD_STAGE2_DEG_PER_S 45.0 /* top speed of the second stage */
#define WIDE_CAM_FLIP_FORWARD_EASE_IN_MS 500 /* time to get from standing to the top speed, both stages */
#define WIDE_CAM_FLIP_FORWARD_EASE_OUT_MS 400 /* time to slow down from the top speed to standing, at the end of the first stage and of the full turn */
#define WIDE_CAM_FLIP_FORWARD_STOP_MS 400 /* soft stop: time from the top speed to standing when the car stops during the switch */

/* ---- Following the car in everyday driving (game controller only) ---- */
#define WIDE_CAM_FOLLOW_DEADZONE 0.05         /* was 0.1. sine of the angle between camera and wanted heading that is ignored: 0.05 = 2.9 degrees. Bigger = looser camera */
#define WIDE_CAM_FOLLOW_TURN_FACTOR 1.0       /* how much of the car's own turn rate counts on top of the dead zone (0 = none) */
#define WIDE_CAM_STATIONARY_SPEED 0.0001      /* a car slower than this lets the camera settle straight behind it (speedo units) */
#define WIDE_CAM_FLIP_DIRECTION_TOLERANCE 0.0 /* 0 = a flip is considered as soon as the car points the other way. Above 0 the car must go this far (cosine of the angle to its own axis) past sideways before it counts as going the other way */
#define WIDE_CAM_COLLISION_RECOVER_SPEED 0.0006 /* after a crash the camera follows the car again once it is faster than this (speedo units) */

/* ---- The player takes over the camera (game controller only) ---- */
#define WIDE_CAM_OVERRIDE_CANCELS_WAIT 1      /* 1 = touching the camera restarts the wait before a flip, 0 = the wait carries on */
#define WIDE_CAM_OVERRIDE_STOPS_SWING 1       /* 1 = touching the camera during a swing stops the swing at once, 0 = the swing carries on */

/* ---- Keeping the player's view, and the way the camera comes back after the player let go of the stick (game controller only) ---- */
#define WIDE_CAM_KEEP_VIEW 1                  /* 1 = when the automatic heading jumps (a slide ends), the player's own view direction stays where it is instead of swinging round with the jump */
#define WIDE_CAM_LEGACY_CRASH_CAMERA 0       /* 1 = with a controller the original "crash camera" (camera stays put after a collision, then aligns) is used again. 0 = the camera just keeps following the car */
#define WIDE_CAM_CORRECT_IGNORE_DEG 1.5       /* a leftover angle smaller than this is eased away without an event (degrees) */
#define WIDE_CAM_CORRECT_EASE_IN_MS 250       /* was 400. the correction speeds up over this time */
#define WIDE_CAM_CORRECT_EASE_OUT_DEG 18      /* was 25. and slows down over the last this many degrees, so it never overshoots */
#define WIDE_CAM_CORRECT_SPEED_INFLUENCE 0.25 /* was 0.5. 0 = the correction speed does not depend on the car's speed, 1 = it is proportional to it (up to WIDE_CAM_CORRECT_FULL_SPEED) */
#define WIDE_CAM_CORRECT_FULL_SPEED 0.003     /* the car speed (speedo units) at which the correction runs at its top speed (WIDE_CAM_YAW_RETURN_DEG_PER_MS) */

/* ---- Camera heading speed limit (game controller only) ---- */
/* The camera heading never turns faster than this, so a sudden change of the car's direction (a slide) is a quick turn, not a jump */
#define WIDE_CAM_MAX_TURN_RAD_PER_S 2.24      /* was 1.6, before that 2.8. radians a second; 2.24 = 128 degrees a second */

/* ---- Spinning car: the camera must not flip and chase while the car is out of control (game controller only) ---- */
#define WIDE_SPIN_MIN_ALIGN 0.75               /* was 0.95, before that 0.7. car moving along its own axis less than this (cosine of the slip angle, 0.75 = 41 degrees) counts as sliding */
#define WIDE_SPIN_MIN_SPEED 0.0002            /* was 0.0006. the slide test only applies above this speed (speedo units) */
#define WIDE_SPIN_YAW_RATE 2.5                 /* was 1.6. turning faster than this counts as a spin (radians a second; 2.5 = 143 degrees a second) */
#define WIDE_SPIN_CALM_MS 150                  /* was 400. the car must be calm this long before the camera follows it again */

/* ---- Developer wheel (hold LB, common/devroster.c) ---- */
#define WIDE_ROSTER_POINTER_FROM 0.15         /* was 0.05. how far the right stick must be pushed (0..1) for the pointer to appear; less than this and it is gone again */

/* ---- Frame time recorder (I key) ---- */
#define WIDE_PERF_FRAME_RING 600              /* frames kept in memory */
#define WIDE_PERF_EVENT_RING 256              /* file and loading events kept */
#define WIDE_PERF_MAX_HITCHES 400
#define WIDE_PERF_WARMUP_FRAMES 90            /* frames ignored after turning it on */
#define WIDE_PERF_HITCH_FACTOR 1.11           /* a frame this much longer than typical is a hitch (1.11 = 10% fps drop) */
#define WIDE_PERF_LOAD_FRAME_MS 400.0         /* a frame longer than this is loading, not a hitch */

/* ---- The manual camera, right stick (harness/camstick.c). What each value means is in the texts in harness/camtune.c. Degrees, degrees a second ---- */
/* sideways */
#define WIDE_STICK_YAW_DEADZONE 0.15
#define WIDE_STICK_YAW_FULL_AT 1.0
#define WIDE_STICK_YAW_CURVE 0
#define WIDE_STICK_YAW_CURVE_AMOUNT 2.0
#define WIDE_STICK_YAW_MIN_SPEED 0.0
#define WIDE_STICK_YAW_SPEED 78.0                  /* was 50 */
#define WIDE_STICK_YAW_EASE_IN 2                   /* was 0. 2 = slow start (square) */
#define WIDE_STICK_YAW_EASE_IN_MS 200
#define WIDE_STICK_YAW_EASE_OUT 0
#define WIDE_STICK_YAW_EASE_OUT_MS 200
#define WIDE_STICK_YAW_MAX_ACCEL 0.0
#define WIDE_STICK_YAW_INVERT 0
/* up/down */
#define WIDE_STICK_PITCH_DEADZONE 0.15
#define WIDE_STICK_PITCH_FULL_AT 1.0
#define WIDE_STICK_PITCH_CURVE 0
#define WIDE_STICK_PITCH_CURVE_AMOUNT 2.0
#define WIDE_STICK_PITCH_MIN_SPEED 0.0
#define WIDE_STICK_PITCH_SPEED 89.4                /* was 57.3 */
#define WIDE_STICK_PITCH_EASE_IN 2                 /* was 0. 2 = slow start (square) */
#define WIDE_STICK_PITCH_EASE_IN_MS 200
#define WIDE_STICK_PITCH_EASE_OUT 0
#define WIDE_STICK_PITCH_EASE_OUT_MS 200
#define WIDE_STICK_PITCH_MAX_ACCEL 0.0
#define WIDE_STICK_PITCH_INVERT 0
/* both, limits, and the up/down drift back */
#define WIDE_STICK_DEADZONE_SHAPE 0
#define WIDE_STICK_AXIS_LOCK 0.0
#define WIDE_STICK_COCKPIT_LOOK_AT 0.35
#define WIDE_STICK_YAW_MAX_DEG 180.0
#define WIDE_STICK_PITCH_MAX_DEG 63.0
#define WIDE_STICK_PITCH_MIN_DEG -23.0
#define WIDE_PITCH_RETURN_IDLE_MS 400
#define WIDE_PITCH_RETURN_DEG_PER_S 17.2
#define WIDE_PITCH_RETURN_MIN_SPEED 0.0
#define WIDE_PITCH_RETURN_EASE_IN_MS 0
#define WIDE_PITCH_RETURN_EASE_OUT_DEG 0.0

/* ---- Controller vibration when the player's own car hits a pedestrian: light and short. Strengths 0..1 ---- */
#define WIDE_VIBRATE_PED_LOW 0.12  /* the heavy motor */
#define WIDE_VIBRATE_PED_HIGH 0.30 /* the light motor */
#define WIDE_VIBRATE_PED_MS 120
/* and when it crashes into a wall, a car or an object: the more speed the crash takes, the stronger and longer */
#define WIDE_VIBRATE_CRASH_FROM_MPH 3.0
#define WIDE_VIBRATE_CRASH_FULL_MPH 35.0
#define WIDE_VIBRATE_CRASH_WEAKEST 0.35
#define WIDE_VIBRATE_CRASH_STRONGEST 1.0
#define WIDE_VIBRATE_CRASH_LIGHT_SHARE 0.6
#define WIDE_VIBRATE_CRASH_MS 450

/* ---- Vertical sync. 1 = the display paces the game, 0 = as many frames as the computer can draw ---- */
#define WIDE_VSYNC 1
/* Testing: how often the picture of a frame is drawn */
#define WIDE_DRAW_TIMES 1.0
/* Shortest frame without vsync. The game counts time in whole milliseconds, and parts of it stand still at 1 ms */
#define WIDE_NO_VSYNC_MIN_FRAME_MS 2
/* Some things the game does once per frame (steering with the keys, the opponents' gas pedal, sparks, splashes, smoke). They are now
   scaled with time, so that at every frame rate they are as strong as at 120 frames per second, where this version was tuned. */
#define WIDE_TUNED_FRAME_MS (1000.0 / 120.0)
/* Opponents, damage chances, repairs and other things made for whole rounds run once per step of the physics, 25 times a
   second, at every frame rate (the original game ran at about that rate) */
#define WIDE_TICK_MS 40
/* The camera never counted less than this per frame, and its speeds were tuned like that at 120 frames per second */
#define WIDE_CAM_FRAME_MS 10

#endif
