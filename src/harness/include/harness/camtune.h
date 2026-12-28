#ifndef HARNESS_CAMTUNE_H
#define HARNESS_CAMTUNE_H

/*
 * dethrace-wide: live tuning of the automatic camera alignment.
 *
 * Every number that decides how the outside camera follows the car, when it swings round for reverse and forward, and when it gives
 * way to the player, lives in gCamTune. The defaults come from harness/wide_tuning.h. The MCP server (harness/mcp.c, switch --mcp-port)
 * reads and writes the values while the game runs; the camera code reads them where it needs them, so a change is felt at once.
 */

typedef struct tCam_tune {
    /* when does the camera flip between behind and in front of the car */
    double flip_delay_reverse_ms;
    double flip_delay_forward_ms;
    double flip_min_speed;
    double flip_direction_tolerance;
    double swing_stop_speed;
    /* how a swing moves */
    double swing_start_deg_per_ms;
    double swing_accel_deg_per_ms;
    double swing_max_deg_per_ms;
    double flip_swing_scale;
    /* the way to the other side in two stages, see harness/camflip.h */
    double flip_two_stage;
    double flip_start_speed;
    double flip_start_distance_m;
    double flip_pause_speed;
    double flip_stage2_min_speed;
    double flip_reverse_stage1_share;
    double flip_reverse_stage1_deg_per_s;
    double flip_reverse_stage2_after_m;
    double flip_reverse_stage2_after_ms;
    double flip_reverse_stage2_deg_per_s;
    double flip_reverse_ease_in_ms;
    double flip_reverse_ease_out_ms;
    double flip_reverse_stop_ms;
    double flip_forward_stage1_share;
    double flip_forward_stage1_deg_per_s;
    double flip_forward_stage2_after_m;
    double flip_forward_stage2_after_ms;
    double flip_forward_stage2_deg_per_s;
    double flip_forward_ease_in_ms;
    double flip_forward_ease_out_ms;
    double flip_forward_stop_ms;
    /* everyday following */
    double follow_deadzone;
    double follow_turn_factor;
    double stationary_speed;
    double max_turn_rad_per_s;
    double collision_recover_speed;
    /* a car out of control */
    double spin_min_align;
    double spin_min_speed;
    double spin_yaw_rate;
    double spin_calm_ms;
    /* the player takes over */
    double override_idle_ms;
    double yaw_return_deg_per_ms;
    double yaw_return_min_speed;
    double override_cancels_wait;
    double override_stops_swing;
    /* keeping the view, and the correction after the stick is let go */
    double keep_view;
    double legacy_crash_camera;
    double correct_ignore_deg;
    double correct_ease_in_ms;
    double correct_ease_out_deg;
    double correct_speed_influence;
    double correct_full_speed;
    /* the manual camera: right stick, see harness/camstick.h */
    double stick_yaw_deadzone;
    double stick_yaw_full_at;
    double stick_yaw_curve;
    double stick_yaw_curve_amount;
    double stick_yaw_min_speed;
    double stick_yaw_speed;
    double stick_yaw_ease_in;
    double stick_yaw_ease_in_ms;
    double stick_yaw_ease_out;
    double stick_yaw_ease_out_ms;
    double stick_yaw_max_accel;
    double stick_yaw_invert;
    double stick_pitch_deadzone;
    double stick_pitch_full_at;
    double stick_pitch_curve;
    double stick_pitch_curve_amount;
    double stick_pitch_min_speed;
    double stick_pitch_speed;
    double stick_pitch_ease_in;
    double stick_pitch_ease_in_ms;
    double stick_pitch_ease_out;
    double stick_pitch_ease_out_ms;
    double stick_pitch_max_accel;
    double stick_pitch_invert;
    double stick_deadzone_shape;
    double stick_axis_lock;
    double stick_cockpit_look_at;
    double stick_yaw_max_deg;
    double stick_pitch_max_deg;
    double stick_pitch_min_deg;
    double pitch_return_idle_ms;
    double pitch_return_deg_per_s;
    double pitch_return_min_speed;
    double pitch_return_ease_in_ms;
    double pitch_return_ease_out_deg;
    /* controller vibration (not the camera, but tuned the same way) */
    double vibrate_ped_low;
    double vibrate_ped_high;
    double vibrate_ped_ms;
    double vibrate_crash_from_mph;
    double vibrate_crash_full_mph;
    double vibrate_crash_weakest;
    double vibrate_crash_strongest;
    double vibrate_crash_light_share;
    double vibrate_crash_ms;
    /* the developer wheel (LB), see common/devroster.c */
    double roster_pointer_from;
    /* 1 = wait for the display. The platform code applies a change at the next frame */
    double vsync;
    /* for testing: how often the picture of a frame is drawn, 1 = as usual, see DrawAgain in common/graphics.c */
    double draw_times;
} tCam_tune;

extern tCam_tune gCamTune;

/* What the camera code saw in the last frame. Written by the game, read by the MCP server. */
typedef struct tCam_telemetry {
    int valid;
    int gamepad_connected;
    int camera_mode; /* -2 .. 1, see NormalPositionExternalCamera */
    int camera_sign; /* 1 = the camera is in front of the car (reverse), 0 = behind it */
    int flying;
    int spinning;               /* the camera is holding its heading because the car is out of control */
    int swinging;               /* a swing is under way */
    int flip_pending;           /* the car goes the other way and the camera is waiting to swing */
    double flip_wait_ms;        /* how long it has been waiting */
    double flip_delay_ms;       /* how long it will wait in total */
    double speedo_speed;        /* signed, speedo units */
    double speed;               /* absolute, physics units */
    double align;               /* -dot(car axis, velocity direction): +1 forward, -1 backwards, 0 sideways */
    double car_yaw_rate;        /* radians a second */
    double camera_yaw_deg;      /* the player's own camera offset, degrees */
    double swing_deg_per_frame; /* current swing step */
    double heading_error_deg;   /* angle between where the camera looks and where it wants to look */
    double target_heading_deg;  /* where the automatic camera wants to look, player offset included */
    int flip_stage;             /* 0 none, 1 first stage, 2 waiting for the car to go further, 3 second stage (harness/camflip.h) */
    int flip_swinging;          /* the running swing is the slow flip swing */
    int swung_now;              /* this frame a swing turned the view (also its first frame) */
    double offset_view_deg;     /* what the player offset adds to the view heading (target minus base) */
    int spin_reason;            /* 0 none, 1 sliding, 2 fast rotation, 3 crash */
    int crash_hold;
    double view_heading_deg; /* where the camera really looks, forward = (-sin h, -cos h) like the drive tool */
    double base_heading_deg; /* the automatic heading before the player offset is applied */
    double stick_x;
    double stick_y;
    double camera_pitch_deg; /* how far the player raised (+) or lowered (-) the camera */
    double frame_ms;
    unsigned updated_ms; /* game clock (ms) of the last update; old = the camera is not in use now */
} tCam_telemetry;

extern tCam_telemetry gCamTelemetry;

typedef struct tCam_param {
    const char* name;
    const char* group;
    const char* unit;
    const char* macro; /* the #define in wide_tuning.h that holds the default */
    const char* description;
    double def;
    double min;
    double max;
    double* value;
} tCam_param;

/* How many settings there are */
int CamTune_Count(void);
/* NULL when there is no such number */
const tCam_param* CamTune_At(int pIndex);
/* By name, NULL when there is none */
const tCam_param* CamTune_Find(const char* pName);
/* Sets a value, clamped to its range. Returns 0 if the name is unknown. *pApplied gets the value that was used. */
int CamTune_Set(const char* pName, double pValue, double* pApplied);
void CamTune_Reset(const char* pName); /* NULL = all */
int CamTune_Changed(void);             /* how many values differ from the default */

/* Text for the MCP tool that explains the algorithm */
const char* CamTune_Algorithm(void);

/* Events (a flip started, a swing was stopped, ...) and a rolling trace of samples, for "what just happened" questions */
void CamTune_Event(const char* pFormat, ...);
unsigned CamTune_Now(void);

/* 1 once after a setting was changed (set or reset) since the last call; the game shows a message for it */
int CamTune_TakeChangeNotice(void);
void CamTune_Sample(void); /* called once per rendered frame by the camera code */
int CamTune_EventCount(void);
void CamTune_EventAt(int pIndexFromNewest, unsigned* pTime_ms, const char** pText);
int CamTune_SampleCount(void);
typedef struct tCam_sample {
    unsigned time_ms;
    float speedo_speed;
    float align;
    float camera_yaw_deg;
    float swing_deg_per_frame;
    float car_yaw_rate;
    float heading_error_deg;
    float flip_wait_ms;
    unsigned char flags; /* 1 camera_sign, 2 spinning, 4 swinging, 8 flip pending, 16 flying */
    /* added later, after the original fields: the angles at the end of the frame and what turned the view since the previous kept sample */
    float view, target, base, travel, view_to_travel;
    float d_follow, d_swing, d_flip_swing, d_crash, d_collision, d_external, d_stick, d_correction;
    float d_follow_auto, d_follow_stick, d_follow_corr, d_unattributed, d_follow_jump;
    unsigned char flip_stage; /* as in tCam_telemetry */
    unsigned char state;      /* 1 crash hold, 2 turn capped, 4 travel direction valid; bits 4-7 = camera mode + 2 */
} tCam_sample;

/* One row per rendered frame, in every camera mode. Angles are world headings in degrees, like the drive tool's heading
   (forward = (-sin h, -cos h)). The d_ columns are how many degrees the view (or, for stick and correction, the player's offset)
   changed this frame because of each cause. */
typedef struct tCam_frame {
    unsigned seq;
    unsigned time_ms;
    float view, target, base, travel, view_to_travel;
    float d_follow;     /* the view following the wanted heading, no swing running (corners, standing start, ...) */
    float d_swing;      /* a normal swing */
    float d_flip_swing; /* the slow swing after the car changed direction (behind <-> in front) */
    float d_crash;      /* the legacy crash camera (keyboard, or legacy_crash_camera=1) */
    float d_collision;  /* change of the push by a wall or another car (CollideCamera2 and CollideCameraWithOtherCars) */
    float d_external;   /* the view was set by something outside the camera update since the last frame (camera initialised, repositioned, ...) */
    float d_stick;      /* the player's stick or camera keys changed the offset */
    float d_correction; /* the gentle correction changed the offset */
    float offset;       /* the player's offset, degrees */
    float swing_dpf;
    float stick_x, stick_y;
    signed char mode;
    unsigned char flags;       /* 1 side (in front), 2 spin hold, 4 crash hold, 8 flying, 16 turn capped, 32 travel valid, 64 swing running, 128 external camera not in use (cockpit) */
    unsigned char spin_reason; /* 0 none, 1 sliding, 2 fast rotation, 3 crash */
    /* added at the end: d_follow split in VIEW degrees (same sign as the view; the three add up to d_follow in a follow frame), and the check */
    float d_follow_auto, d_follow_stick, d_follow_corr;
    float d_follow_jump;              /* the part of the view turn that came from the offset, but not from the stick or the correction (a flip, view kept, ...) */
    float pitch;                      /* the player's up/down angle, degrees */
    float stick_yaw_v, stick_pitch_v; /* how fast the stick turns the camera now, degrees a second */
    unsigned char flip_stage;         /* as in tCam_telemetry */
    float d_unattributed;             /* offset, side and base changes that no code branch named (shadow check, see CAM_CHECK); should be 0 */
    float rt, lt;                     /* the triggers as the controller gives them, 0..1 */
    float gas;                        /* the pull the engine works with: 0..1, 1 = full power */
    float push;                       /* what the driven wheels push the car with in the last physics step, m/s^2, negative = they brake it */
    float speed_mph;                  /* forwards, as in the last physics step */
    float revs;
    signed char gear;
} tCam_frame;

/* "camera live": the outside camera runs when this is NULL, otherwise the reason it does not (set by the game every frame) */
extern const char* gCamTune_idle_why;

/* the frame being built: the camera code adds to it, CamTune_EndFrame() closes it */
extern tCam_frame gCamFrame;
extern float gCamPending_stick; /* changes made by PollCameraControls since the last frame */
extern float gCamPending_correction;
/* Once per frame, after the camera is done: adds its movements up for the recording */
void CamTune_EndFrame(void);
/* why the view is about to jump outside the camera update; the next frame row names it and clears it */
extern const char* gCamTune_why;
/* Shadow check of the player's offset and the side: CamTune_Shadow compares them with the values at the previous check point; a change that
   nobody accepted (CamTune_Accept, after a named change) or named (CAM_WHY) is logged as UNATTRIBUTED. Only reads the values. */
void CamTune_Shadow(const char* pPoint, int pYaw, int pSign);
void CamTune_Accept(int pYaw, int pSign);
double CamTune_TakeUnattributed(void);
void CamTune_UnattributedBase(double pDeg, const char* pPoint);
#define CAM_CHECK(point) CamTune_Shadow((point), (int)gCamera_yaw, gCamera_sign)
/* RULE: call CAM_SYNC only inside the branch that made the change, together with an event or a reported degree count (never after a block that
   "might" have changed something, that would hide it from the check). A new place that writes gCamera_yaw or gCamera_sign does the same. */
#define CAM_SYNC() CamTune_Accept((int)gCamera_yaw, gCamera_sign)
/* the player's stick or key moved the offset: report the degrees (not during the circling after the race, then it only accepts itself) */
#define CAM_APPLIED(y0, circling)                                                                                            \
    do {                                                                                                                     \
        if (!(circling)) {                                                                                                   \
            gCamPending_stick += (float)((short)(unsigned short)((br_angle)gCamera_yaw - (br_angle)(y0)) * 360.0 / 65536.0); \
        }                                                                                                                    \
        CAM_SYNC();                                                                                                          \
    } while (0)
#define CAM_WHY(s) (gCamTune_why = (s))

/* recording of every frame, for the MCP server */
int CamTune_RecordStart(double pSeconds);
void CamTune_RecordStop(void);
int CamTune_RecordCount(void);
int CamTune_RecordActive(void);
const tCam_frame* CamTune_RecordAt(int pIndex); /* oldest first */
double CamTune_RecordSeconds(void);
const tCam_sample* CamTune_SampleAt(int pIndexFromNewest);

#endif
