// dethrace-wide: the lab. The real game without a window, on a simulated clock, with scripted driving. It writes one line per drawn frame to a
// CSV file, so that movement can be measured and compared at any frame rate. For development only: cmake -DDETHRACE_PLATFORM_LAB=ON, see docs/LAB.md.
#include "brender.h"
#include "globvars.h"
#include "harness/camtune.h"
#include "harness/hooks.h"
#include "harness/lab.h"
#include "mainloop.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double gLab_time = 1000.0; // ms, the moment the picture is shown
static double gLab_late;          // ms, by how much the game starts its frame later than that (LAB_JITTER)
static int gLab_reads;            // of the clock since the last picture
static double gLab_race_start = -1.0;
static double gLab_steer, gLab_gas;
static FILE* gLab_out;

static double Setting(const char* pName, double pDefault) {
    const char* s = getenv(pName);

    return s != NULL && *s != '\0' ? atof(s) : pDefault;
}

int Lab_Pick(const char* pName, int pCount) {
    int n = (int)Setting(pName, 0);

    return n >= 0 && n < pCount ? n : 0;
}

static br_uint_32 Lab_GetTicks(void) {
    // Code that waits for the time to pass without drawing would wait for ever
    if (++gLab_reads > 20000) {
        gLab_reads = 0;
        gLab_time += 1.0;
    }
    return (br_uint_32)(gLab_time + gLab_late);
}

static void Lab_Sleep(br_uint_32 pMs) {
    gLab_time += pMs;
}

// LAB_DRIVE is a list of "second:steer:gas", in force from that second of the race on: "0:0:0.1,3:0.2:0.1"
static void Script(double pSeconds) {
    const char* s = getenv("LAB_DRIVE");
    double t, steer, gas;

    if (s == NULL) {
        s = "0:0:0.1,3:0.2:0.1";
    }
    while (s != NULL && sscanf(s, "%lf:%lf:%lf", &t, &steer, &gas) == 3) {
        if (pSeconds >= t) {
            gLab_steer = steer;
            gLab_gas = gas;
        }
        s = strchr(s, ',');
        if (s != NULL) {
            s++;
        }
    }
}

static int Lab_GetGamepadState(tHarness_gamepad* pState) {
    static int wiggle;

    memset(pState, 0, sizeof(*pState));
    if (gLab_race_start >= 0.0) {
        pState->left_x = (float)gLab_steer;
        pState->right_trigger = gLab_gas > 0.0 ? (float)gLab_gas : 0.0f;
        pState->left_trigger = gLab_gas < 0.0 ? (float)-gLab_gas : 0.0f;
        if (wiggle < 4) {
            pState->right_trigger = wiggle++ & 1 ? 1.0f : 0.0f; // the game switches to the controller when it is moved
        }
    }
    return 1;
}

static double Degrees(double x, double z) {
    return atan2(x, z) * 180.0 / 3.14159265358979;
}

static void Lab_Swap(br_pixelmap* pBack_buffer) {
    double fps = Setting("LAB_FPS", 120.0);
    double jitter = Setting("LAB_JITTER", 0.0);
    double seconds;
    static unsigned noise = 1;

    if (gProgram_state.racing && gProgram_state.current_car.car_master_actor != NULL) {
        if (gLab_race_start < 0.0) {
            const char* name = getenv("LAB_OUT");

            gLab_race_start = gLab_time;
            gLab_out = fopen(name != NULL ? name : "lab.csv", "w");
            if (gLab_out == NULL) {
                exit(2);
            }
            fprintf(gLab_out, "t,frame_ms,tick_ms,car_yaw,car_x,car_y,car_z,cm_x,cm_z,cam_yaw,cam_x,cam_y,cam_z,dir_yaw,omega,wheel,speed,phys_yaw,follow,swing,pitch,roll\n");
        }
        seconds = (gLab_time - gLab_race_start) / 1000.0;
        {
            tCar_spec* c = &gProgram_state.current_car;
            br_matrix34* m = &c->car_master_actor->t.t.mat;
            br_matrix34* k = &gCamera->t.t.mat;

            fprintf(gLab_out, "%.4f,%u,%u,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.5f,%.5f,%.6f,%.6f\n", gLab_time - gLab_race_start, gFrame_period, gTick_period,
                Degrees(m->m[2][0], m->m[2][2]), m->m[3][0], m->m[3][1], m->m[3][2], c->pos.v[0], c->pos.v[2],
                Degrees(k->m[2][0], k->m[2][2]), k->m[3][0], k->m[3][1], k->m[3][2],
                Degrees(-c->direction.v[0], -c->direction.v[2]), c->omega.v[1], c->curvature, c->speedo_speed * 2236.94, // about mph
                Degrees(c->oldmat.m[2][0], c->oldmat.m[2][2]), gCamFrame.d_follow, gCamFrame.d_swing, asin(m->m[2][1]) * 57.29578, asin(m->m[0][1]) * 57.29578);
        }
        Script(seconds);
        if (seconds > Setting("LAB_SECONDS", 10.0)) {
            fclose(gLab_out);
            exit(0);
        }
    }
    gLab_time += 1000.0 / fps;
    noise = noise * 1664525u + 1013904223u;
    gLab_late = jitter * ((noise >> 8) % 1000) / 1000.0;
    gLab_reads = 0;
}

static void Nothing(void) {
}

static int Lab_SetWindowPos(void* hWnd, int x, int y, int nWidth, int nHeight) {
    return 0;
}

static int Lab_ShowCursor(int pShow) {
    return 0;
}

static void Lab_SetKeyHandler(void (*pHandler)(void)) {
}

static void Lab_GetKeyboardState(br_uint_32* pBuffer) {
    memset(pBuffer, 0, 32);
}

static int Lab_GetMouse(int* pA, int* pB) {
    *pA = 0;
    *pB = 0;
    return 0;
}

static int Lab_ShowErrorMessage(char* pTitle, char* pMessage) {
    fprintf(stderr, "%s: %s\n", pTitle, pMessage);
    exit(3);
}

static void Lab_CreateWindow(const char* pTitle, int pWidth, int pHeight, tHarness_window_type pType) {
}

static void Lab_PaletteChanged(br_colour pEntries[256]) {
}

static void Lab_GetViewport(int* pX, int* pY, float* pWidth, float* pHeight) {
    *pX = *pY = 0;
    *pWidth = *pHeight = 1.0f;
}

static int Lab_Init(tHarness_platform* pPlatform) {
    pPlatform->ProcessWindowMessages = Nothing;
    pPlatform->Sleep = Lab_Sleep;
    pPlatform->GetTicks = Lab_GetTicks;
    pPlatform->ShowCursor = Lab_ShowCursor;
    pPlatform->SetWindowPos = Lab_SetWindowPos;
    pPlatform->DestroyWindow = Nothing;
    pPlatform->SetKeyHandler = Lab_SetKeyHandler;
    pPlatform->GetKeyboardState = Lab_GetKeyboardState;
    pPlatform->GetMousePosition = Lab_GetMouse;
    pPlatform->GetMouseButtons = Lab_GetMouse;
    pPlatform->GetGamepadState = Lab_GetGamepadState;
    pPlatform->ShowErrorMessage = Lab_ShowErrorMessage;
    pPlatform->CreateWindow_ = Lab_CreateWindow;
    pPlatform->Swap = Lab_Swap;
    pPlatform->PaletteChanged = Lab_PaletteChanged;
    pPlatform->GetViewport = Lab_GetViewport;
    return 0;
}

const tPlatform_bootstrap LAB_bootstrap = {
    "lab",
    "No window, simulated time (development)",
    ePlatform_cap_software,
    Lab_Init,
};
