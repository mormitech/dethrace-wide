// dethrace-wide: the camera on the right stick of the controller, and the zoom that is kept between two starts of the game

#include "cameracontrols.h"
#include "controls.h"
#include "globvars.h"
#include "globvrkm.h"
#include "harness/camstick.h"
#include "harness/camtune.h"
#include "harness/os.h"
#include "harness/text.h"
#include "input.h"
#include "pd/sys.h"
#include "seat.h"
#include "seatinput.h"
#include <stdio.h>
#include <string.h>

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

// dethrace-wide: the camera distance set with the zoom keys and the d-pad is kept in a small file and used again after a restart. In a split
// screen it belongs to what somebody plays with, not to the number of the player: a line for the controller, one for the keyboard, and so on.
// "zoom" is the distance of somebody who plays alone.
#define ZOOM_ALONE "zoom"
#define ZOOM_DEFAULT 0.2f // the original's

static int ZoomOfLine(const char* pLine, const char* pName, float* pZoom) {
    size_t length = strlen(pName);

    return strncmp(pLine, pName, length) == 0 && pLine[length] == '=' && sscanf(pLine + length + 1, "%f", pZoom) == 1;
}

int CameraZoom_Read(const char* pPath, const char* pName, float* pZoom) {
    char line[128];
    FILE* f = fopen(pPath, "r");
    float v;
    int found = 0;

    if (f == NULL) {
        return 0;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        if (ZoomOfLine(line, pName, &v) && v >= 0.1f && v <= 2.0f) {
            *pZoom = v;
            found = 1;
        }
    }
    fclose(f);
    return found;
}

void CameraZoom_Write(const char* pPath, const char* pName, float pZoom) {
    char others[2048] = "";
    char line[128];
    FILE* f = fopen(pPath, "r");
    float v;

    if (f != NULL) {
        while (fgets(line, sizeof(line), f) != NULL) {
            if (strchr(line, '\n') != NULL && !ZoomOfLine(line, pName, &v) && strlen(others) + strlen(line) < sizeof(others)) {
                Text_Add(others, sizeof(others), line);
            }
        }
        fclose(f);
    }
    f = fopen(pPath, "w");
    if (f != NULL) {
        fprintf(f, "%s%s=%.4f\n", others, pName, (double)pZoom);
        fclose(f);
    }
}

static void SaveZoom(const char* pName, float pZoom) {
    char path[1024];

    Text_SettingsPath(path, sizeof(path), "camera.ini");
    CameraZoom_Write(path, pName, pZoom);
}

static float LoadZoom(const char* pName) {
    char path[1024];
    float zoom = ZOOM_DEFAULT;

    Text_SettingsPath(path, sizeof(path), "camera.ini");
    if (!CameraZoom_Read(path, pName, &zoom)) {
        CameraZoom_Read(path, ZOOM_ALONE, &zoom);
    }
    return zoom;
}

void RememberCameraZoom(tU32 pTime_difference, int pOwn_change, int pMay_load) {
    SEAT_VAR static char current[32] = ""; // whose distance this is: a name in the file
    SEAT_VAR static int dirty = 0;
    SEAT_VAR static float to_save = 0.0f;
    SEAT_VAR static tU32 still_ms = 0;
    char name[32] = "";
    int known = 1;

#ifdef DETHRACE_FIX_BUGS
    known = SeatInput_MethodName(gSeat_active, name, sizeof(name));
#endif
    if (name[0] == '\0') {
        Text_Copy(name, sizeof(name), ZOOM_ALONE);
    }
    if (pMay_load && known && strcmp(name, current) != 0) {
        // the first time, or this player has another device now
        if (dirty) {
            dirty = 0;
            SaveZoom(current, to_save);
        }
        Text_Copy(current, sizeof(current), name);
        gCamera_zoom = LoadZoom(name);
    } else if (pOwn_change) {
        dirty = 1;
        to_save = gCamera_zoom;
        still_ms = 0;
    } else if (dirty) {
        still_ms += pTime_difference;
        if (still_ms >= 600) {
            // the key or d-pad has been let go for a moment
            dirty = 0;
            SaveZoom(current, to_save);
        }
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
