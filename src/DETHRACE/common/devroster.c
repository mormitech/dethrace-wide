#ifdef DETHRACE_PLATFORM_LAB
#include "harness/lab.h"
#endif
#include "devroster.h"
#include "netonline.h"
#include "netcars.h"
#include "netgame.h"

#include "brender.h"
#include "constants.h"
#include "cutscene.h"
#include "depth.h"
#include "displays.h"
#include "drivelog.h"
#include "gametype.h"
#include "globvars.h"
#include "globvrpb.h"
#include "graphics.h"
#include "harness/camtune.h"
#include "harness/capture.h"
#include "harness/config.h"
#include "harness/os.h"
#include "init.h"
#include "loading.h"
#include "netlink.h"
#include "network.h"
#include "newgame.h"
#include "pd/sys.h"
#include "racestrt.h"
#include "seat.h"
#include "session.h"
#include "sound.h"
#include "split.h"
#include "structur.h"
#include "utility.h"
#include "weather.h"
#include "world.h"
#include "joinscreen.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int gDev_roster_open = 0;
int gDev_roster_seat = 0;
int gQuickstart_pending = 0;
int gQuickstart_active = 0;
int gQuickstart_instant = 0;

// ---------------------------------------------------------------------------------------------------------------------
// the roster
// ---------------------------------------------------------------------------------------------------------------------

#define ROSTER_SLOTS 8
#define ROSTER_ITEM_COUNT 8
#define ROSTER_ITEM_WEATHER 0
#define ROSTER_ITEM_RECORD 1
#define ROSTER_ITEM_FPS 2
#define ROSTER_ITEM_VSYNC 3
#define ROSTER_ITEM_DRIVE 4
#define ROSTER_ITEM_ARMOUR 5 // and power and offence, in the order of power_up_levels
#define ROSTER_ITEM_OFFENCE 7

#define ROSTER_PI 3.14159265358979f
#define ROSTER_HOLD_MS 500 // LB must be held this long before the wheel comes in (a short press is free for another action)
#define ROSTER_FADE_MS 130 // fade in and fade out


static int gRoster_selected = -1; // the slot the pointer is at, -1 = no pointer (the stick is not touched): releasing LB then does nothing
static float gRoster_rest_x = 0.0f; // where the untouched stick rests: a worn one is a few percent off the middle
static float gRoster_rest_y = 0.0f;
static int gRoster_session = 0; // 1 from the moment the wheel opened until LB is released (DevRosterClose leaves it alone)
static int gRoster_lb_down = 0;
static tU32 gRoster_lb_time = 0;
static int gRoster_missed = 0; // pad polls that did not reach DevRosterInput (a menu, the pad went quiet)
static float gRoster_alpha = 0.0f; // 0 = invisible, 1 = fully in
static float gRoster_angle = 0.0f; // where the pointer is on the ring: 0 = up, clockwise, radians
static int gRoster_prev_rb = 0;
static tU32 gRoster_strong_time = 0; // when the stick was last pushed clearly (>= 0.5)
static int gRoster_pending = -1; // an item chosen by releasing LB, run once the wheel has faded out (it must not be in a screenshot)

#define ROSTER_OPTION_COUNT 3
static int gRoster_record_option = 0; // 0 video, 1 gif, 2 screenshot (RB cycles it)
static int gRoster_weather_option = 0; // 0 snow, 1 rain (RB cycles it)
static int gFps_shown = 0; // the frames per second in the top right corner
static const char* gRoster_weather_names[2] = { "SNOW", "RAIN" };
static const char* gRoster_option_names[ROSTER_OPTION_COUNT] = { "VIDEO", "GIF", "SCREENSHOT" };

static const char* gRoster_names[ROSTER_ITEM_COUNT] = { "WEATHER", "RECORD", "TOGGLE FPS", "TOGGLE VSYNC", "SAVE TELEMETRY", "ARMOUR", "POWER", "OFFENCE" };
static const char* gRoster_groups[ROSTER_ITEM_COUNT] = { "WEATHER", "CAPTURE", "FPS", "VSYNC", "LAST 60 S", "", "", "" };

// The weather is for developers only (--developer); everybody has the rest
static int ItemIsThere(int pIndex) {

    return pIndex >= 0 && pIndex < ROSTER_ITEM_COUNT && (pIndex != ROSTER_ITEM_WEATHER || harness_game_config.developer);
}

void Dev_ToggleFps(void) {

    gFps_shown = !gFps_shown;
}

void Dev_ToggleVsync(void) {

    // the drawing code sees the new value with the next frame
    gCamTune.vsync = gCamTune.vsync >= 0.5 ? 0.0 : 1.0;
    NewTextHeadupSlot(eHeadupSlot_misc, 0, 2000, -kFont_ORANGHED, gCamTune.vsync >= 0.5 ? "Vsync on" : "Vsync off");
}

void Dev_NextWeather(void) {
    int next = gWeather == eWeather_none ? eWeather_snow : gWeather == eWeather_snow ? eWeather_rain : eWeather_none;

    if (!harness_game_config.developer) {
        return;
    }
    WeatherSet(next);
    NewTextHeadupSlot(eHeadupSlot_misc, 0, 2000, -kFont_ORANGHED, next == eWeather_snow ? "Snow on" : next == eWeather_rain ? "Rain on" : "Rain off");
}

static void RosterRunItem(int pIndex) {
    char msg[300];
    int seat;

    switch (pIndex) {
    case ROSTER_ITEM_WEATHER:
        {
            // the shown weather on, or off when it is already the one that falls; choosing the other one changes over
            int chosen = gRoster_weather_option == 1 ? eWeather_rain : eWeather_snow;
            int on = gWeather != chosen;

            WeatherSet(on ? chosen : eWeather_none);
            NewTextHeadupSlot(eHeadupSlot_misc, 0, 2000, -kFont_ORANGHED,
                chosen == eWeather_rain ? (on ? "Rain on" : "Rain off") : (on ? "Snow on" : "Snow off"));
        }
        break;
    case ROSTER_ITEM_RECORD:
        if (Capture_Active()) {
            Capture_Stop(msg, sizeof(msg));
            NewTextHeadupSlot(eHeadupSlot_misc, 0, 2000, -kFont_ORANGHED, "Saving recording");
        } else if (gRoster_record_option == 2) {
            Capture_RequestShot(1, 1);
        } else if (Capture_Start(gRoster_record_option == 1 ? "gif" : "video", 0.0, gRoster_record_option == 1 ? 2 : 1, msg, sizeof(msg))) {
            NewTextHeadupSlot(eHeadupSlot_misc, 0, 2000, -kFont_ORANGHED, gRoster_record_option == 1 ? "Recording gif" : "Recording video");
        } else {
            NewTextHeadupSlot(eHeadupSlot_misc, 0, 2000, -kFont_ORANGHED, "Cannot record here");
        }
        break;
    case ROSTER_ITEM_FPS:
        Dev_ToggleFps();
        break;
    case ROSTER_ITEM_VSYNC:
        Dev_ToggleVsync();
        break;
    case ROSTER_ITEM_DRIVE:
        seat = Seat_Switch(0); // the first player's drive is the one that is remembered
        DriveLog_Save(msg, sizeof(msg));
        Seat_Switch(seat);
        NewTextHeadupSlot(eHeadupSlot_misc, 0, 3000, -kFont_ORANGHED, msg);
        break;
    case ROSTER_ITEM_ARMOUR:
        BuyArmour();
        break;
    case ROSTER_ITEM_ARMOUR + 1:
        BuyPower();
        break;
    case ROSTER_ITEM_OFFENCE:
        BuyOffense();
        break;
    }
}

void DevRosterClose(void) {

    // Called at the top of every pad poll; the wheel is opened again by DevRosterInput while LB is held, so the
    // session (and with it the opening animation) must survive this call.
    if (gDev_roster_seat >= gSeat_count || Seat_IsGone(gDev_roster_seat)) { // the last game had more players, or this one has left
        gDev_roster_seat = 0;
        gRoster_session = 0;
        gRoster_lb_down = 0;
    }
    if (gDev_roster_seat != gSeat_active) {
        return;
    }
    gDev_roster_open = 0;
    if (++gRoster_missed >= 2) {
        // the poll after the last one skipped DevRosterInput (menu, pad inactive): the wheel is cancelled, nothing runs
        gRoster_session = 0;
        gRoster_lb_down = 0;
    }
}

void DevRosterInput(int pLB, int pRB, float pStick_x, float pStick_y) {
    float mag;
    tU32 now = PDGetTotalTime();

    if (gDev_roster_seat != gSeat_active) {
        // one wheel for all: whoever holds LB first has it until it is gone from their screen
        if (!pLB || gRoster_lb_down || gRoster_alpha > 0.0f || gRoster_pending >= 0) {
            return;
        }
        gDev_roster_seat = gSeat_active;
        gRoster_prev_rb = pRB;
    }
    gRoster_missed = 0;
    if (!pLB) {
        if (gRoster_session && ItemIsThere(gRoster_selected)) {
            // releasing LB with the pointer on an item runs it (no pointer or an empty slot: nothing happens)
            gRoster_pending = gRoster_selected;
        }
        gDev_roster_open = 0;
        gRoster_session = 0;
        gRoster_lb_down = 0;
        gRoster_prev_rb = pRB;
        return;
    }
    if (!gRoster_lb_down) {
        gRoster_lb_down = 1;
        gRoster_lb_time = now;
    }
    if (!gRoster_session && now - gRoster_lb_time < ROSTER_HOLD_MS) {
        // not held long enough yet: LB, RB and the right stick still belong to the game
        gDev_roster_open = 0;
        gRoster_prev_rb = pRB;
        return;
    }
    gDev_roster_open = 1;
    if (!gRoster_session) {
        gRoster_session = 1;
        gRoster_pending = -1;
        gRoster_selected = -1;
        mag = sqrtf(pStick_x * pStick_x + pStick_y * pStick_y);
        gRoster_rest_x = mag < 0.15f ? pStick_x : 0.0f;
        gRoster_rest_y = mag < 0.15f ? pStick_y : 0.0f;
        gRoster_strong_time = 0;
        // RB held when the wheel opens must not change anything: only a fresh press counts
        gRoster_prev_rb = 1;
    }
    pStick_x -= gRoster_rest_x;
    pStick_y -= gRoster_rest_y;
    mag = sqrtf(pStick_x * pStick_x + pStick_y * pStick_y);
    if (mag >= 0.5f) {
        gRoster_strong_time = now;
    }
    // The pointer is only there while the stick is pushed: it follows the stick's direction (like the GTA and RDR wheels) and disappears
    // when the stick is let go. The stick snapping back to the middle overshoots a little to the other side: that is ignored.
    if (mag < gCamTune.roster_pointer_from) {
        gRoster_selected = -1;
    } else if (!(mag < 0.35f && gRoster_strong_time != 0 && now - gRoster_strong_time < 150)) {
        float angle = atan2f(pStick_x, -pStick_y);

        if (angle < 0.0f) {
            angle += 2.0f * ROSTER_PI;
        }
        gRoster_angle = angle;
        gRoster_selected = (int)(angle / (2.0f * ROSTER_PI / ROSTER_SLOTS) + 0.5f) % ROSTER_SLOTS;
    }
    if (pRB && !gRoster_prev_rb && gRoster_selected == ROSTER_ITEM_RECORD && !Capture_Active()) {
        gRoster_record_option = (gRoster_record_option + 1) % ROSTER_OPTION_COUNT;
        DRS3StartSound(gEffects_outlet, 3000);
    }
    if (pRB && !gRoster_prev_rb && gRoster_selected == ROSTER_ITEM_WEATHER && ItemIsThere(ROSTER_ITEM_WEATHER)) {
        gRoster_weather_option = !gRoster_weather_option;
        DRS3StartSound(gEffects_outlet, 3000);
    }
    gRoster_prev_rb = pRB;
}

// ---------------------------------------------------------------------------------------------------------------------
// drawing helpers
// ---------------------------------------------------------------------------------------------------------------------

// The palette is 256 entries of 0x00RRGGBB
static int NearestColour(int pR, int pG, int pB) {
    const tU32* palette = (const tU32*)gCurrent_palette_pixels;
    int best = 0;
    int best_dist = 0x7fffffff;
    int i;

    if (palette == NULL) {
        return 0;
    }
    for (i = 0; i < 256; i++) {
        int r = (palette[i] >> 16) & 0xff;
        int g = (palette[i] >> 8) & 0xff;
        int b = palette[i] & 0xff;
        int dist = (r - pR) * (r - pR) + (g - pG) * (g - pG) + (b - pB) * (b - pB);
        if (dist < best_dist) {
            best_dist = dist;
            best = i;
        }
    }
    return best;
}

static void PutPixel(int pX, int pY, int pColour) {

    if (pX >= 0 && pY >= 0 && pX < gBack_screen->width && pY < gBack_screen->height) {
        ((tU8*)gBack_screen->pixels)[pY * gBack_screen->row_bytes + pX] = (tU8)pColour;
    }
}

static void FillBox(int pX, int pY, int pW, int pH, int pColour) {
    int x;
    int y;

    for (y = pY; y < pY + pH; y++) {
        for (x = pX; x < pX + pW; x++) {
            PutPixel(x, y, pColour);
        }
    }
}

// Darkens a span of pixels with the game's shade table, the way the head-up boxes are dimmed
static void DimSpan(int pLeft, int pRight, int pY, int pTimes) {
    const tU8* table;
    tU8* ptr;
    int x;
    int t;

    if (pY < 0 || pY >= gBack_screen->height) {
        return;
    }
    if (pLeft < 0) {
        pLeft = 0;
    }
    if (pRight > gBack_screen->width) {
        pRight = gBack_screen->width;
    }
    table = (const tU8*)gDepth_shade_table->pixels + gDepth_shade_table->row_bytes * gDim_amount;
    ptr = (tU8*)gBack_screen->pixels + pY * gBack_screen->row_bytes;
    for (x = pLeft; x < pRight; x++) {
        for (t = 0; t < pTimes; t++) {
            ptr[x] = table[ptr[x]];
        }
    }
}

static int FontHeight(int pFont) {

    LoadFont(pFont);
    return gFonts[pFont].height;
}

static int TextWidth(int pFont, const char* pText) {

    LoadFont(pFont);
    return DRTextWidth(&gFonts[pFont], (char*)pText);
}

static void DrawText(int pFont, int pX, int pY, const char* pText) {

    LoadFont(pFont);
    TransDRPixelmapText(gBack_screen, pX, pY, &gFonts[pFont], (char*)pText, gBack_screen->width);
}

static void DrawPlate(int pCentre_x, int pY, int pW, int pH, int pFill, int pBorder, int pThickness) {
    int x = pCentre_x - pW / 2;

    FillBox(x, pY, pW, pH, pBorder);
    FillBox(x + pThickness, pY + pThickness, pW - 2 * pThickness, pH - 2 * pThickness, pFill);
}

// A thick line made of small squares
static void DrawLine(float pX0, float pY0, float pX1, float pY1, int pThickness, int pColour) {
    float dx = pX1 - pX0;
    float dy = pY1 - pY0;
    int steps = (int)(fabsf(dx) > fabsf(dy) ? fabsf(dx) : fabsf(dy)) * 2 + 1;
    int i;

    for (i = 0; i <= steps; i++) {
        float t = (float)i / steps;

        FillBox((int)floorf(pX0 + dx * t + 0.5f) - pThickness / 2, (int)floorf(pY0 + dy * t + 0.5f) - pThickness / 2, pThickness, pThickness, pColour);
    }
}

// A snowflake: six arms with two short branches each
static void DrawSnowflakeIcon(int pCx, int pCy, int pSize, int pThickness, int pColour) {
    int arm;

    for (arm = 0; arm < 6; arm++) {
        float a = arm * ROSTER_PI / 3.0f;
        float ux = sinf(a);
        float uy = -cosf(a);
        float bx = pCx + ux * pSize * 0.58f;
        float by = pCy + uy * pSize * 0.58f;
        int side;

        DrawLine((float)pCx, (float)pCy, pCx + ux * pSize, pCy + uy * pSize, pThickness, pColour);
        for (side = -1; side <= 1; side += 2) {
            float ba = a + side * ROSTER_PI * 0.28f;

            DrawLine(bx, by, bx + sinf(ba) * pSize * 0.36f, by - cosf(ba) * pSize * 0.36f, pThickness > 1 ? pThickness - 1 : 1, pColour);
        }
    }
    FillBox(pCx - pThickness, pCy - pThickness, pThickness * 2 + 1, pThickness * 2 + 1, pColour);
}

// Rain: slanted strokes in three rows
static void DrawRainIcon(int pCx, int pCy, int pSize, int pThickness, int pColour) {
    static const float at[7][2] = { { -0.35f, -0.62f }, { 0.35f, -0.62f }, { -0.70f, 0.0f }, { 0.0f, 0.0f }, { 0.70f, 0.0f }, { -0.35f, 0.62f }, { 0.35f, 0.62f } };
    int i;

    for (i = 0; i < 7; i++) {
        float x = pCx + at[i][0] * pSize;
        float y = pCy + at[i][1] * pSize;

        DrawLine(x + pSize * 0.09f, y - pSize * 0.24f, x - pSize * 0.09f, y + pSize * 0.24f, pThickness, pColour);
    }
}

// A rev counter with "FPS" under it, made of big pixels. The letters are grey while the counter is off.
static void DrawFpsIcon(int pCx, int pCy, int pSize, int pOn) {
    static const char* const rows[15] = {
        ".....ggyyyrr.....",
        "...ggggyyyrrrr...",
        "..ggg.......rrr..",
        ".ggg.......o.rrr.",
        ".gg.......oo..rr.",
        "ggg......oo...rrr",
        "gg......oo.....rr",
        "gg.....www.....rr",
        ".......www.......",
        ".................",
        "...ttt.ttt.ttt...",
        "...t...t.t.t.....",
        "...tt..ttt.ttt...",
        "...t...t.....t...",
        "...t...t...ttt...",
    };
    int cell = pSize / 17 > 0 ? pSize / 17 : 1;
    int c_green = NearestColour(60, 200, 60);
    int c_yellow = NearestColour(250, 220, 50);
    int c_red = NearestColour(235, 30, 30);
    int c_needle = NearestColour(255, 170, 40);
    int c_white = NearestColour(255, 255, 255);
    int c_text = pOn ? c_white : NearestColour(130, 130, 130);
    int x;
    int y;

    for (y = 0; y < 15; y++) {
        for (x = 0; x < 17; x++) {
            char c = rows[y][x];

            if (c != '.') {
                FillBox(pCx - 17 * cell / 2 + x * cell, pCy - 15 * cell / 2 + y * cell, cell, cell,
                    c == 'g' ? c_green : c == 'y' ? c_yellow : c == 'r' ? c_red : c == 'o' ? c_needle : c == 't' ? c_text : c_white);
            }
        }
    }
}

static void DrawRows(const char* const* pRows, int pWidth, int pHeight, int pCx, int pCy, int pSize, int pMain, int pOther) {
    int cell = pSize / 17 > 0 ? pSize / 17 : 1;
    int x;
    int y;

    for (y = 0; y < pHeight; y++) {
        for (x = 0; x < pWidth; x++) {
            if (pRows[y][x] != '.') {
                FillBox(pCx - pWidth * cell / 2 + x * cell, pCy - pHeight * cell / 2 + y * cell, cell, cell, pRows[y][x] == '#' ? pMain : pOther);
            }
        }
    }
}

// A screen, whole while vsync is on, torn in the middle while it is off
static void DrawVsyncIcon(int pCx, int pCy, int pSize, int pOn) {
    static const char* const whole[13] = {
        "#################",
        "#...............#",
        "#......oo.......#",
        "#......oo.......#",
        "#......oo.......#",
        "#......oo.......#",
        "#......oo.......#",
        "#......oo.......#",
        "#......oo.......#",
        "#...............#",
        "#################",
        ".......###.......",
        ".....#######.....",
    };
    static const char* const torn[13] = {
        "#################",
        "#...............#",
        "#...oo..........#",
        "#...oo..........#",
        "#...oo..........#",
        "#...oo..........#",
        "#.........oo....#",
        "#.........oo....#",
        "#.........oo....#",
        "#...............#",
        "#################",
        ".......###.......",
        ".....#######.....",
    };

    DrawRows(pOn ? whole : torn, 17, 13, pCx, pCy, pSize, pOn ? NearestColour(255, 255, 255) : NearestColour(130, 130, 130), pOn ? NearestColour(60, 200, 60) : NearestColour(235, 30, 30));
}

// A steering wheel
static void DrawDriveIcon(int pCx, int pCy, int pSize) {
    static const char* const wheel[13] = {
        "....#####....",
        "..##.....##..",
        ".#.........#.",
        ".#.........#.",
        "#...........#",
        "#....ooo....#",
        "#oooooooooooo",
        "#....ooo....#",
        "#.....o.....#",
        ".#....o....#.",
        ".#....o....#.",
        "..##..o..##..",
        "....#####....",
    };

    DrawRows(wheel, 13, 13, pCx, pCy, pSize, NearestColour(255, 255, 255), NearestColour(255, 170, 40));
}

// The letter of the bar at the right edge of the screen, and under it the levels there are, in the bar's colour
static void DrawPowerIcon(int pCx, int pCy, int pSize, int pIndex) {
    static const char* const letters[3][7] = {
        { ".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#" },
        { "####.", "#...#", "#...#", "####.", "#....", "#....", "#...." },
        { ".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." },
    };
    static const int colours[3] = { 45, 99, 4 }; // as DoPSPowerupHeadups
    int cell = pSize / 17 > 0 ? pSize / 17 : 1;
    int i;

    DrawRows(letters[pIndex], 5, 7, pCx, pCy - 2 * cell, pSize * 3 / 2, NearestColour(255, 255, 255), 0);
    for (i = 0; i < 4; i++) {
        FillBox(pCx - 8 * cell + i * 4 * cell, pCy + 5 * cell, 3 * cell, 2 * cell, i < gProgram_state.current_car.power_up_levels[pIndex] ? colours[pIndex] : 0);
    }
}

static void DrawBadge(int pCx, int pCy, int pRadius, int pThickness, int pFill, int pBorder) {
    int x;
    int y;

    for (y = -pRadius; y <= pRadius; y++) {
        for (x = -pRadius; x <= pRadius; x++) {
            int d2 = x * x + y * y;

            if (d2 <= pRadius * pRadius) {
                int inner = pRadius - pThickness;

                PutPixel(pCx + x, pCy + y, d2 > inner * inner ? pBorder : pFill);
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// the pointer: the game's own severed hand (HANDX.PIX / HANDPX.PIX), rotated so the finger points outwards
// ---------------------------------------------------------------------------------------------------------------------

#define HAND_FRAME 3 // the frame with the finger most upright
#define HAND_TIP_X 36 // the finger tip and the middle of the wrist in the picture (these are the game's cursor hot spot)
#define HAND_TIP_Y 5
#define HAND_WRIST_X 39
#define HAND_WRIST_Y 40
#define HAND_DRIPS 12

static br_pixelmap* gHand[2]; // open, pressed
static int gHand_tried = 0;
static tU8 gHand_map[256];
static tU32 gHand_palette_key = 0;

typedef struct {
    float x;
    float y;
    float vy;
    tU32 born;
    int live;
} tDrip;

static tDrip gDrips[HAND_DRIPS];

static void LoadHand(void) {
    br_pixelmap* maps[4];
    int k;
    int i;

    gHand_tried = 1;
    for (k = 0; k < 2; k++) {
        for (i = 0; i < 4; i++) {
            maps[i] = NULL;
        }
        if (LoadPixelmaps(k == 0 ? "HANDX.PIX" : "HANDPX.PIX", maps, 4) == 4) {
            gHand[k] = maps[HAND_FRAME];
            maps[HAND_FRAME] = NULL;
        }
        for (i = 0; i < 4; i++) {
            if (maps[i] != NULL) {
                BrPixelmapFree(maps[i]);
            }
        }
        if (gHand[k] == NULL || gHand[k]->width != 56 || gHand[k]->height != 48) {
            gHand[0] = gHand[1] = NULL; // anything unexpected: the plain dot is used instead
            return;
        }
    }
}

// The hand's colours come from the interface palette; the race has another one, so each colour is matched once
static void RemapHand(void) {
    const tU32* from = gFlic_palette != NULL ? (const tU32*)gFlic_palette->pixels : NULL;
    const tU32* now = (const tU32*)gCurrent_palette_pixels;
    tU32 key = 0;
    int i;

    if (from == NULL || now == NULL) {
        for (i = 0; i < 256; i++) {
            gHand_map[i] = (tU8)i;
        }
        return;
    }
    for (i = 0; i < 256; i += 7) {
        key = key * 31u + now[i];
    }
    if (key == gHand_palette_key) {
        return;
    }
    gHand_palette_key = key;
    for (i = 0; i < 256; i++) {
        gHand_map[i] = (tU8)NearestColour((from[i] >> 16) & 0xff, (from[i] >> 8) & 0xff, from[i] & 0xff);
    }
}

static void DrawPointer(int pCx, int pCy, int pRadius, int pScale) {
    float theta = gRoster_angle;
    float sx = sinf(theta);
    float cxv = cosf(theta);
    float tipx = pCx + sx * pRadius;
    float tipy = pCy - cxv * pRadius;
    int on_item = ItemIsThere(gRoster_selected);
    tU32 now = PDGetTotalTime();
    int i;

    if (!gHand_tried) {
        LoadHand();
    }
    if (gHand[0] == NULL) {
        // no hand pictures: a plain dot
        DrawBadge((int)tipx, (int)tipy, 5 * pScale, pScale, NearestColour(255, 170, 40), NearestColour(150, 30, 20));
        return;
    }
    RemapHand();
    {
        const br_pixelmap* hand = gHand[on_item ? 1 : 0];
        // the picture is scaled to about 0.7 and turned: the finger in the picture points a little left of up
        float scale = 0.7f * pScale;
        float phi = theta + 0.085f;
        float sp = sinf(phi);
        float cp = cosf(phi);
        float reach = 48.0f * scale;
        int x0 = (int)(tipx - reach);
        int y0 = (int)(tipy - reach);
        int x;
        int y;
        float wrist_dx = (HAND_WRIST_X - HAND_TIP_X) * scale;
        float wrist_dy = (HAND_WRIST_Y - HAND_TIP_Y) * scale;
        float wx = tipx + wrist_dx * cp - wrist_dy * sp;
        float wy = tipy + wrist_dx * sp + wrist_dy * cp;
        int c_blood = NearestColour(170, 12, 12);

        for (y = y0; y <= y0 + (int)(2 * reach); y++) {
            for (x = x0; x <= x0 + (int)(2 * reach); x++) {
                // destination to picture: the inverse of "scale, then turn by phi about the tip"
                float vx = (x - tipx) / scale;
                float vy = (y - tipy) / scale;
                int px = HAND_TIP_X + (int)floorf(vx * cp + vy * sp + 0.5f);
                int py = HAND_TIP_Y + (int)floorf(-vx * sp + vy * cp + 0.5f);

                if (px >= 0 && py >= 0 && px < hand->width && py < hand->height) {
                    tU8 c = ((const tU8*)hand->pixels)[py * hand->row_bytes + px];

                    if (c != 0) {
                        PutPixel(x, y, gHand_map[c]);
                    }
                }
            }
        }
        // blood drips from the wrist and falls straight down
        for (i = 0; i < HAND_DRIPS; i++) {
            tDrip* d = &gDrips[i];

            if (d->live) {
                float age = (now - d->born) / 1000.0f;
                int px;
                int py;

                if (age > 0.7f) {
                    d->live = 0;
                    continue;
                }
                px = (int)d->x;
                py = (int)(d->y + d->vy * age + 220.0f * age * age * pScale);
                FillBox(px, py, pScale + 1, 2 * pScale + 1, c_blood);
            }
        }
        {
            static tU32 last_spawn = 0;

            if (now - last_spawn > 90) {
                for (i = 0; i < HAND_DRIPS; i++) {
                    if (!gDrips[i].live) {
                        gDrips[i].live = 1;
                        gDrips[i].born = now;
                        gDrips[i].x = wx + ((now * 7u) % 9u) * 0.5f * pScale - 2.0f * pScale;
                        gDrips[i].y = wy;
                        gDrips[i].vy = 10.0f * pScale;
                        last_spawn = now;
                        break;
                    }
                }
            }
        }
    }
}

// The wheel: eight slots on a ring around a centre disc. The slots and the disc are translucent (the scene shows through,
// darkened); the item badges on the slots are solid so they stay readable.
static void DrawRoster(void) {
    static float bound_sin[ROSTER_SLOTS];
    static float bound_cos[ROSTER_SLOTS];
    static int tables_ready = 0;
    int width = gBack_screen->width;
    int height = gBack_screen->height;
    int s = height / 480; // a 480 line display is the design size
    int cx = width / 2;
    int cy = height / 2 + 12 * s;
    int full_radius = height * 38 / 100;
    int radius = full_radius;
    int rin;
    int rcentre;
    int rin2;
    int rout2;
    int rc2;
    int rdeco_in;
    int rdeco_out;
    int gap_half;
    int c_bright;
    int c_dark;
    int c_fill;
    int c_tint;
    int c_navy;
    const tU8* table;
    int x;
    int y;
    int i;

    if (s < 1) {
        s = 1;
    }
    if (!tables_ready) {
        for (i = 0; i < ROSTER_SLOTS; i++) {
            // boundary i lies between slot i and slot i + 1
            float a = (i * 45.0f + 22.5f) * ROSTER_PI / 180.0f;

            bound_sin[i] = sinf(a);
            bound_cos[i] = cosf(a);
        }
        tables_ready = 1;
    }
    // grows a little while it fades in
    radius = full_radius * (int)(60 + gRoster_alpha * 40.0f) / 100;
    rin = radius * 58 / 100;
    rcentre = rin - 6 * s;
    gap_half = 2 * s;
    rin2 = rin * rin;
    rout2 = radius * radius;
    rc2 = rcentre * rcentre;
    rdeco_in = radius + 5 * s;
    rdeco_out = radius + 6 * s + (s > 1 ? 1 : 0);

    c_bright = NearestColour(255, 170, 40);
    c_dark = NearestColour(150, 30, 20);
    c_fill = NearestColour(16, 16, 40);
    c_tint = NearestColour(110, 38, 12);
    c_navy = NearestColour(24, 28, 70);
    table = (const tU8*)gDepth_shade_table->pixels + gDepth_shade_table->row_bytes * gDim_amount;

    // the whole scene goes a little darker, like the pause of a GTA wheel
    for (y = 0; y < height; y++) {
        DimSpan(0, width, y, 1);
    }

    for (y = cy - rdeco_out; y <= cy + rdeco_out; y++) {
        tU8* row;

        if (y < 0 || y >= height) {
            continue;
        }
        row = (tU8*)gBack_screen->pixels + y * gBack_screen->row_bytes;
        for (x = cx - rdeco_out; x <= cx + rdeco_out; x++) {
            int dx = x - cx;
            int dy = y - cy;
            int d2 = dx * dx + dy * dy;

            if (x < 0 || x >= width) {
                continue;
            }
            if (d2 <= rc2) {
                // centre disc
                row[x] = table[table[row[x]]];
                if (d2 > (rcentre - s) * (rcentre - s)) {
                    row[x] = (tU8)c_dark;
                }
            } else if (d2 >= rin2 && d2 <= rout2) {
                int ax = dx < 0 ? -dx : dx;
                int ay = dy < 0 ? -dy : dy;
                int slot;
                int selected;
                float d_prev;
                float d_next;
                float dist;

                // which of the eight slots this pixel is in (the up direction is -y)
                if (ax * 100 < ay * 41) {
                    slot = dy < 0 ? 0 : 4;
                } else if (ay * 100 < ax * 41) {
                    slot = dx > 0 ? 2 : 6;
                } else if (dx > 0) {
                    slot = dy < 0 ? 1 : 3;
                } else {
                    slot = dy > 0 ? 5 : 7;
                }
                // distance in pixels to the two straight edges of the slot
                d_prev = fabsf(-dx * bound_cos[(slot + 7) % 8] - dy * bound_sin[(slot + 7) % 8]);
                d_next = fabsf(-dx * bound_cos[slot] - dy * bound_sin[slot]);
                dist = d_prev < d_next ? d_prev : d_next;
                if (dist < gap_half) {
                    continue; // the gap between two slots: only the dimmed scene
                }
                selected = slot == gRoster_selected;
                row[x] = table[table[row[x]]];
                if (selected && ((x + y) & 1) == 0) {
                    row[x] = (tU8)c_tint; // a dithered glow behind the chosen slot
                }
                if (dist < gap_half + s || d2 > (radius - s) * (radius - s) || d2 < (rin + s) * (rin + s)) {
                    row[x] = (tU8)(selected ? c_bright : c_dark);
                }
            } else if (d2 >= rdeco_in * rdeco_in && d2 <= rdeco_out * rdeco_out) {
                row[x] = (tU8)c_dark;
            }
        }
    }

    // title plate above the wheel
    {
        const char* title = harness_game_config.developer ? "DEVELOPER" : "DETHRACE WIDE";
        int w = TextWidth(kFont_ORANGHED, title);
        int h = FontHeight(kFont_ORANGHED) + 6 * s;
        int py = cy - rdeco_out - h - 6 * s;

        if (py < 2) {
            py = 2;
        }
        char version[48];
        const char* v = Harness_CrashVersion();
        int vw;

        // the version of the build, small and grey, next to the label ("v1.0.19"; a build between releases shows its git description)
        snprintf(version, sizeof(version), "%s%s", (v[0] == 'v' || v[0] == 'V') ? "" : "v", v);
        vw = TextWidth(kFont_GRYDK, version);
        w += 0; /* the label's own width */
        DrawPlate(cx, py, w + vw + 36 * s, h, c_fill, c_bright, s);
        DrawText(kFont_ORANGHED, cx - (w + vw + 8 * s) / 2, py + 3 * s, title);
        DrawText(kFont_GRYDK, cx - (w + vw + 8 * s) / 2 + w + 8 * s, py + 3 * s + (FontHeight(kFont_ORANGHED) - FontHeight(kFont_GRYDK)) / 2 + s, version);
    }
    // the chosen item's name and group in the middle of the wheel
    if (ItemIsThere(gRoster_selected)) {
        const char* name = gRoster_names[gRoster_selected];
        const char* group = gRoster_groups[gRoster_selected];
        const char* hint = NULL;
        char hint_text[40];
        int nw;
        int gw;
        int nh = FontHeight(kFont_ORANGHED);
        int gh = FontHeight(kFont_BLUEHEAD);
        int lines;
        int top;

        if (gRoster_selected == ROSTER_ITEM_WEATHER) {
            name = gRoster_weather_names[gRoster_weather_option];
            hint = "RB";
        } else if (gRoster_selected == ROSTER_ITEM_RECORD) {
            if (Capture_Active()) {
                name = "STOP";
            } else {
                // the option of the item: RB changes it
                snprintf(hint_text, sizeof(hint_text), "RB: %s", gRoster_option_names[gRoster_record_option]);
                group = gRoster_option_names[gRoster_record_option];
                hint = "RB";
            }
        } else if (gRoster_selected == ROSTER_ITEM_FPS) {
            group = gFps_shown ? "NOW ON" : "NOW OFF";
        } else if (gRoster_selected == ROSTER_ITEM_VSYNC) {
            group = gCamTune.vsync >= 0.5 ? "NOW ON" : "NOW OFF";
        } else if (gRoster_selected >= ROSTER_ITEM_ARMOUR) {
            int level = gProgram_state.current_car.power_up_levels[gRoster_selected - ROSTER_ITEM_ARMOUR];

            // what the next level costs
            if (gNet_mode == eNet_mode_none) {
                group = "NET GAMES";
            } else if (level >= 4) {
                group = "MAXIMUM";
            } else {
                snprintf(hint_text, sizeof(hint_text), "%d CR", gPowerup_cost[level]);
                group = hint_text;
            }
        }
        nw = TextWidth(kFont_ORANGHED, name);
        gw = TextWidth(kFont_BLUEHEAD, group);
        lines = hint != NULL ? 3 : 2;
        top = cy - (nh + gh * (lines - 1) + 4 * s * (lines - 1)) / 2;
        if (nw > 2 * rin - 12 * s && strchr(name, ' ') != NULL) {
            // too long for the middle of the wheel: the first word on a line of its own
            char word[24];

            snprintf(word, sizeof(word), "%.*s", (int)strcspn(name, " "), name);
            name = strchr(name, ' ') + 1;
            nw = TextWidth(kFont_ORANGHED, name);
            top -= nh / 2;
            DrawText(kFont_ORANGHED, cx - TextWidth(kFont_ORANGHED, word) / 2, top, word);
            top += nh;
        }
        DrawText(kFont_ORANGHED, cx - nw / 2, top, name);
        DrawText(kFont_BLUEHEAD, cx - gw / 2, top + nh + 4 * s, group);
        if (hint != NULL) {
            int hw = TextWidth(kFont_BLUEHEAD, hint);

            DrawText(kFont_BLUEHEAD, cx - hw / 2, top + nh + gh + 8 * s, hint);
        }
    } else if (gRoster_selected >= 0) {
        const char* empty = "EMPTY";
        int ew = TextWidth(kFont_BLUEHEAD, empty);

        DrawText(kFont_BLUEHEAD, cx - ew / 2, cy - FontHeight(kFont_BLUEHEAD) / 2, empty);
    }
    // the solid item badges, one per occupied slot
    for (i = 0; i < ROSTER_ITEM_COUNT; i++) {
        float a = i * 2.0f * ROSTER_PI / ROSTER_SLOTS;
        int rmid = (rin + radius) / 2;
        int bx = cx + (int)floorf(sinf(a) * rmid + 0.5f);
        int by = cy - (int)floorf(cosf(a) * rmid + 0.5f);
        int br = (radius - rin) * 38 / 100;
        int sel = i == gRoster_selected;

        if (!ItemIsThere(i)) {
            continue;
        }
        DrawBadge(bx, by, br, (sel ? 2 : 1) * s, c_navy, sel ? c_bright : c_dark);
        if (i == ROSTER_ITEM_WEATHER) {
            if (gRoster_weather_option == 1) {
                DrawRainIcon(bx, by, br * 68 / 100, s + 1, NearestColour(150, 190, 255));
            } else {
                DrawSnowflakeIcon(bx, by, br * 68 / 100, s + 1, NearestColour(255, 255, 255));
            }
        } else if (i == ROSTER_ITEM_FPS) {
            DrawFpsIcon(bx, by, br * 134 / 100, gFps_shown);
        } else if (i == ROSTER_ITEM_VSYNC) {
            DrawVsyncIcon(bx, by, br * 134 / 100, gCamTune.vsync >= 0.5);
        } else if (i == ROSTER_ITEM_DRIVE) {
            DrawDriveIcon(bx, by, br * 134 / 100);
        } else if (i >= ROSTER_ITEM_ARMOUR) {
            DrawPowerIcon(bx, by, br * 134 / 100, i - ROSTER_ITEM_ARMOUR);
        } else if (i == ROSTER_ITEM_RECORD) {
            // a red dot while idle, a red square (stop) while recording
            int red = NearestColour(235, 30, 30);

            if (Capture_Active()) {
                FillBox(bx - br * 40 / 100, by - br * 40 / 100, br * 80 / 100, br * 80 / 100, red);
            } else {
                DrawBadge(bx, by, br * 48 / 100, s, red, NearestColour(255, 255, 255));
            }
        }
    }
    if (gRoster_selected >= 0) {
        DrawPointer(cx, cy, radius * 80 / 100, s);
    }
}

// 0..63, the ordered-dither threshold of a pixel
static int Bayer8(int pX, int pY) {
    int xc = (pX ^ pY) & 7;
    int y = pY & 7;

    return ((y & 1) << 5) | ((xc & 1) << 4) | ((y & 2) << 2) | ((xc & 2) << 1) | ((y & 4) >> 1) | ((xc & 4) >> 2);
}

// Draws the wheel and fades it in or out: the screen is kept, the wheel is drawn in full, then the pixels the dither
// pattern does not let through at this fade level are put back.
static void DrawRosterFaded(void) {
    static tU8* saved = NULL;
    static size_t saved_size = 0;
    // one player's part of the screen ends before the last row does
    size_t size = (size_t)gBack_screen->row_bytes * (gBack_screen->height - 1) + gBack_screen->width;
    int threshold;
    int x;
    int y;

    if (gRoster_alpha >= 1.0f) {
        DrawRoster();
        return;
    }
    if (saved_size < size) {
        tU8* bigger = (tU8*)realloc(saved, size);

        if (bigger == NULL) {
            return;
        }
        saved = bigger;
        saved_size = size;
    }
    memcpy(saved, gBack_screen->pixels, size);
    DrawRoster();
    threshold = (int)(gRoster_alpha * 64.0f);
    for (y = 0; y < gBack_screen->height; y++) {
        tU8* row = (tU8*)gBack_screen->pixels + (size_t)y * gBack_screen->row_bytes;
        const tU8* old = saved + (size_t)y * gBack_screen->row_bytes;

        for (x = 0; x < gBack_screen->width; x++) {
            if (Bayer8(x, y) >= threshold) {
                row[x] = old[x];
            }
        }
    }
}

// The frames per second, and nothing else, in the top right corner. The same number and the same font as the display of the I key.
// The corner is free: the credits end well before it and the armour, power and offence bars start below it.
static void DrawFps(void) {
    char text[16];
    int margin = gBack_screen->height >= 480 ? 6 : 3;

    snprintf(text, sizeof(text), "%d", (gFrame_rate + 5) / 10);
    DrawText(kFont_ORANGHED, gBack_screen->width - margin - TextWidth(kFont_ORANGHED, text), margin, text);
}

// In a game with other computers, further down on the right: ping, lost packets, what goes in and out per second, and how far the cars of the others had to be put right on
// average. At the host it is the worst of the connections.
static void DrawNetwork(void) {
    static tU32 last;
    static unsigned long long last_sent, last_received;
    static double out, in;
    char text[3][24];
    tUdp_stats way;
    tUdp_stats worst;
    tNet_car_stats car;
    float corrected = 0.0f;
    int margin = gBack_screen->height >= 480 ? 6 : 3;
    int height = gFonts[kFont_ORANGHED].height;
    int top = gBack_screen->height * 27 / 100; // below the credits and the three bars
    int cars = 0;
    int i;

    if (!Session_IsOnline()) {
        return;
    }
    memset(&worst, 0, sizeof(worst));
    for (i = 0; i < gNumber_of_net_players; i++) {
        if (Session_SeatOfPlayer(i) >= 0 || !NetOnline_StatsOf(NetOnline_ComputerOf(i), &way)) {
            continue;
        }
        worst.ping = MAX(worst.ping, way.ping);
        worst.loss = MAX(worst.loss, way.loss);
        worst.sent = way.sent;
        worst.received = way.received;
        NetCars_Stats((const tCollision_info*)gNet_players[i].car, &car);
        corrected += car.average;
        cars++;
    }
    if (cars == 0) {
        return;
    }
    if (last == 0 || worst.sent < last_sent || PDGetTotalTime() - last >= 1000) {
        double seconds = (PDGetTotalTime() - last) / 1000.0;

        out = last != 0 && worst.sent >= last_sent ? (worst.sent - last_sent) / seconds / 1024.0 : 0.0;
        in = last != 0 && worst.received >= last_received ? (worst.received - last_received) / seconds / 1024.0 : 0.0;
        last = PDGetTotalTime();
        last_sent = worst.sent;
        last_received = worst.received;
    }
    snprintf(text[0], sizeof(text[0]), "%d MS %d%%", worst.ping, worst.loss);
    snprintf(text[1], sizeof(text[1]), "%.0f/%.0f KB", out, in);
    snprintf(text[2], sizeof(text[2]), "%d CM", (int)(corrected / cars * 100.0f));
    for (i = 0; i < 3; i++) {
        DrawText(kFont_ORANGHED, gBack_screen->width - margin - TextWidth(kFont_ORANGHED, text[i]), top + i * (height + margin / 3), text[i]);
    }
}

static void ShowRoster(void) {

    if (gRoster_alpha > 0.0f) {
        DrawRosterFaded();
    } else if (gRoster_pending >= 0) {
        // the wheel is gone: now the chosen item runs (so a screenshot or recording does not show the wheel)
        int item = gRoster_pending;

        gRoster_pending = -1;
        RosterRunItem(item);
    }
}

#ifdef DETHRACE_PLATFORM_LAB
void Lab_ShowFps(void) {
    gFps_shown = 1;
}
#endif

void DevRosterDraw(void) {
    static tU32 last_time = 0;
    tU32 now = PDGetTotalTime();
    float step = (now - last_time) / (float)ROSTER_FADE_MS;

    last_time = now;
    if (!gProgram_state.racing || gInterface_within_race_mode || gBack_screen == NULL) {
        gRoster_session = 0;
        gRoster_alpha = 0.0f;
        gRoster_pending = -1;
        return;
    }
    if (gFps_shown && !gAction_replay_mode) {
        DrawFps(); // before the wheel, which goes on top of everything
        DrawNetwork();
    }
    if (step > 1.0f || step < 0.0f) {
        step = 1.0f;
    }
    if (gDev_roster_open) {
        gRoster_alpha += step;
        if (gRoster_alpha > 1.0f) {
            gRoster_alpha = 1.0f;
        }
    } else {
        gRoster_alpha -= step;
        if (gRoster_alpha < 0.0f) {
            gRoster_alpha = 0.0f;
        }
    }
    if (gRoster_alpha <= 0.0f && gRoster_pending < 0) {
        return;
    }
    if (Split_On() && Seat_IsGone(gDev_roster_seat)) {
        return;
    }
    if (Split_On() && gDev_roster_seat < gSeat_count) {
        Split_BeginOver(gDev_roster_seat); // only on the screen of the player who opened it
        ShowRoster();
        Split_End();
    } else {
        ShowRoster();
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// -quickstart
// ---------------------------------------------------------------------------------------------------------------------

static unsigned QuickRandom(unsigned pRange) {
    static unsigned seed;

    if (seed == 0) {
        seed = (unsigned)time(NULL) * 2654435761u + (unsigned)PDGetTotalTime();
    }
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % pRange;
}

static int QuickCar(void) {
    int i;

    for (i = 0; i < 100; i++) {
        int c = (int)QuickRandom((unsigned)gNumber_of_racers);

        if (gOpponents[c].car_file_name[0] != '\0') {
            return c;
        }
    }
    return -1;
}

// --local-players=N: a split screen game without the join screen; with --host others can join, --connect=address joins them
static int QuickStartLocalGame(int pPlayers) {
    tNet_game_type type;
    tNet_game_options options;
    int cars[MAX_SEATS];
    int race;
    int i;
    char names[MAX_SEATS][32];
    const char* own = harness_game_config.net_name[0] != '\0' ? harness_game_config.net_name : gProgram_state.player_name[0];

    for (i = 0; i < MAX_SEATS; i++) {
        snprintf(names[i], sizeof(names[i]), i == 0 ? "%.12s" : "%.12s %d", own, i + 1);
    }
    if (harness_game_config.net_connect[0] != '\0') {
        return JoinScreen_JoinGame(harness_game_config.net_connect, pPlayers, names);
    }
    if (harness_game_config.game_type >= 0 && harness_game_config.game_type < GameType_Count()) {
        gLast_game_type = harness_game_config.game_type;
    }
    GameType_ChooseLaps(harness_game_config.laps);
    LoadRaces(gRace_list, &gNumber_of_races, gLast_game_type);
    ReadNetGameChoices(&type, &options, &race);
#ifdef DETHRACE_PLATFORM_LAB
    race = Lab_Pick("LAB_RACE", gNumber_of_races);
    if (getenv("LAB_GRID") != NULL) {
        options.grid_start = atoi(getenv("LAB_GRID")); // 1: next to each other
    }
    if (getenv("LAB_RANDOM_CARS") != NULL) { // others in every race
        options.random_car_choice = 1;
        options.car_choice = eNet_car_all;
    }
#endif
    gCar_details = BrMemCalloc(gNumber_of_racers, sizeof(tCar_detail_info), kMem_net_car_spec);
    SetNetAvailability(&options);
    for (i = 0; i < pPlayers; i++) {
        cars[i] = PickARandomCar();
#ifdef DETHRACE_PLATFORM_LAB
        if (i == 0) {
            cars[i] = Lab_Pick("LAB_CAR", gNumber_of_racers);
        }
#endif
        gCar_details[cars[i]].ownership = eCar_owner_someone;
    }
    if (!JoinScreen_StartGame(type, &options, race, pPlayers, cars, harness_game_config.net_host ? names : NULL, harness_game_config.net_host)) {
        return 0;
    }
    gQuickstart_active = 1;
    gQuickstart_instant = !harness_game_config.net_host; // friends want the countdown
#ifdef DETHRACE_PLATFORM_LAB
    gQuickstart_instant = 1;
#endif
    return 1;
}

int QuickStartNewGame(void) {
    int car_index = -1;
    int i;

    if (gNumber_of_racers <= 0 || gNumber_of_races <= 0) {
        return 0;
    }
    if (harness_game_config.local_players > 1 || harness_game_config.net_host || harness_game_config.net_connect[0] != '\0') {
        return QuickStartLocalGame(harness_game_config.local_players);
    }
    car_index = QuickCar();
#ifdef DETHRACE_PLATFORM_LAB
    car_index = Lab_Pick("LAB_CAR", gNumber_of_racers);
#endif
    if (car_index < 0) {
        return 0;
    }
    gProgram_state.frank_or_anniness = eFrankie;
    StartLoadingScreen();
    AboutToLoadFirstCar();
    SwitchToRealResolution();
    LoadCar(gOpponents[car_index].car_file_name,
        eDriver_local_human,
        &gProgram_state.current_car,
        car_index,
        gProgram_state.player_name[gProgram_state.frank_or_anniness],
        &gOur_car_storage_space);
    SwitchToLoresMode();
    SetCarStorageTexturingLevel(&gOur_car_storage_space, GetCarTexturingLevel(), eCTL_full);
    gNet_mode = eNet_mode_none;
    InitGame(0);
    for (i = 0; i < COUNT_OF(gProgram_state.current_car.power_up_levels); i++) {
        gProgram_state.current_car.power_up_levels[i] = 5;
    }
    gProgram_state.cars_available[0] = car_index;
    gProgram_state.current_race_index = (int)QuickRandom((unsigned)gNumber_of_races);
#ifdef DETHRACE_PLATFORM_LAB
    gProgram_state.current_race_index = Lab_Pick("LAB_RACE", gNumber_of_races);
#endif
    gQuickstart_active = 1;
    gQuickstart_instant = 1;
    return 1;
}

// The grid screen without the screen: the player's car goes to the last slot
void QuickStartGrid(void) {

    SortOpponents();
    ActuallySwapOrder(gOur_starting_position, gCurrent_race.number_of_racers - 1);
}
