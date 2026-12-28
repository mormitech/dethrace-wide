#include "cameracontrols.h"
#include "controls.h"
#include "globvars.h"
#include "globvrkm.h"
#include "harness/camstick.h"
#include "harness/camtune.h"
#include "harness/os.h"
#include "input.h"
#include "pd/sys.h"

// dethrace-wide: the camera on the right stick of the controller, and the zoom that is kept between two starts of the game

SEAT_VAR static float gPitch_idle_ms;

#ifdef DETHRACE_FIX_BUGS

// dethrace-wide: the right stick, sideways. Right swings the camera the way the right key does.
void PollStickYaw(tU32 pTime_difference, int pSwirl_mode) {
    SEAT_VAR static double rest; // the part of an angle unit left from the last poll, so slow movements are not rounded away
    double step = CamStick_Step(eCamStick_yaw, gGamepad_camera_yaw, pTime_difference);
    double limit = gCamTune.stick_yaw_max_deg;
    double offset = (short)gCamera_yaw * 360.0 / 65536.0;
    double units;
    br_angle y0 = gCamera_yaw;

    if (step == 0.0 || gCamera_reset) {
        rest = 0.0;
        return;
    }
    if (!gCamera_sign) {
        step = -step;
    }
    if (limit < 180.0) {
        // only outward movement is limited, so a camera that is already further out can still be brought back
        if (step > 0.0 && offset + step > limit) {
            step = offset < limit ? limit - offset : 0.0;
        } else if (step < 0.0 && offset + step < -limit) {
            step = offset > -limit ? -limit - offset : 0.0;
        }
    }
    units = step * 65536.0 / 360.0 + rest;
    rest = units - (int)units;
    gCamera_yaw += (br_angle)(int)units;
    CAM_APPLIED(y0, pSwirl_mode);
}

// dethrace-wide: the right stick, up and down, and the way back
void PollStickPitch(tU32 pTime_difference) {
    SEAT_VAR static float return_ms;
    float deg = gCamera_pitch * 57.29578f;
    float off = fabsf(deg);
    float step = (float)CamStick_Step(eCamStick_pitch, gGamepad_camera_tilt, pTime_difference);

    if (CamStick_Moving(eCamStick_pitch)) {
        gPitch_idle_ms = 0.0f;
        return_ms = 0.0f;
        deg -= step;
        if (deg > gCamTune.stick_pitch_max_deg) {
            deg = (float)gCamTune.stick_pitch_max_deg;
        }
        if (deg < gCamTune.stick_pitch_min_deg) {
            deg = (float)gCamTune.stick_pitch_min_deg;
        }
    } else {
        gPitch_idle_ms += pTime_difference;
        if (deg != 0.0f && gPitch_idle_ms >= gCamTune.pitch_return_idle_ms && gCamTune.pitch_return_deg_per_s > 0.0
            && fabs(gProgram_state.current_car.speedo_speed) >= gCamTune.pitch_return_min_speed) {
            tU32 ms;

            // in steps of 1 ms, so it goes the same way at every frame rate
            for (ms = 0; ms < pTime_difference && off > 0.0f; ms++) {
                float back = (float)gCamTune.pitch_return_deg_per_s / 1000.0f;

                return_ms += 1.0f;
                if (return_ms < gCamTune.pitch_return_ease_in_ms) {
                    back *= return_ms / (float)gCamTune.pitch_return_ease_in_ms;
                }
                if (off < gCamTune.pitch_return_ease_out_deg) {
                    float part = off / (float)gCamTune.pitch_return_ease_out_deg;

                    back *= part < 0.1f ? 0.1f : part; // never so slow that it does not arrive
                }
                off = off <= back ? 0.0f : off - back;
            }
            deg = deg > 0.0f ? off : -off;
        } else {
            return_ms = 0.0f;
        }
    }
    gCamera_pitch = deg / 57.29578f;
}

#endif

// dethrace-wide: the camera distance set with the zoom keys and the d-pad is kept in a small file and used again after a restart
static int CameraZoomFile(char* path) {

    if (OS_GetPrefPath(path, "dethrace")) {
        strcpy(path, "./");
    }
    strcat(path, "camera.ini");
    return 1;
}

void LoadCameraZoom(void) {
    char path[1024];
    char line[128];
    FILE* f;

    CameraZoomFile(path);
    f = fopen(path, "r");
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        float v;

        if (sscanf(line, "zoom=%f", &v) == 1 && v >= 0.1f && v <= 2.0f) {
            gCamera_zoom = v;
        }
    }
    fclose(f);
}

void SaveCameraZoom(void) {
    char path[1024];
    FILE* f;

    CameraZoomFile(path);
    f = fopen(path, "w");
    if (f != NULL) {
        fprintf(f, "zoom=%.4f\n", (double)gCamera_zoom);
        fclose(f);
    }
}

#ifdef DETHRACE_FIX_BUGS

// dethrace-wide: looking back from the cockpit borrows the outside camera while the right stick is pressed, then the cockpit comes back
void LookBackFromCockpit(void) {
    SEAT_VAR static int borrowed = 0;

    if (gMap_mode || gAction_replay_mode) {
        return; // the switch does not work there: later
    }
    if (gGamepad_look_back && gProgram_state.cockpit_on && !borrowed) {
        ToggleCockpit();
        borrowed = !gProgram_state.cockpit_on;
    } else if (!gGamepad_look_back && borrowed) {
        borrowed = 0;
        if (!gProgram_state.cockpit_on) {
            ToggleCockpit();
        }
    }
}

#endif
