#include "devroster.h"

#include "brender.h"
#include "constants.h"
#include "cutscene.h"
#include "depth.h"
#include "displays.h"
#include "globvars.h"
#include "globvrpb.h"
#include "graphics.h"
#include "harness/config.h"
#include "init.h"
#include "loading.h"
#include "newgame.h"
#include "pd/sys.h"
#include "racestrt.h"
#include "sound.h"
#include "structur.h"
#include "utility.h"
#include "world.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int gDev_roster_open = 0;
int gQuickstart_pending = 0;
int gQuickstart_active = 0;
int gQuickstart_instant = 0;

// ---------------------------------------------------------------------------------------------------------------------
// the roster
// ---------------------------------------------------------------------------------------------------------------------

#define ROSTER_ITEM_COUNT 1

// The snow effect is written but not hooked up yet: the item is only listed. Set to 1 to switch A on for it.
#define ROSTER_ITEMS_ACTIVE 0
#define ROSTER_PI 3.14159265358979f

static int gRoster_selected = 0;
static int gRoster_prev_a = 0;
static tU32 gRoster_open_time = 0;
static int gRoster_snow_on = 0;

static const char* gRoster_names[ROSTER_ITEM_COUNT] = { "SNOW" };

static int RosterItemIsOn(int pIndex) {
    switch (pIndex) {
    case 0:
        return gRoster_snow_on;
    }
    return 0;
}

static void RosterToggleItem(int pIndex) {
    if (!ROSTER_ITEMS_ACTIVE) {
        return;
    }
    switch (pIndex) {
    case 0:
        gRoster_snow_on = !gRoster_snow_on;
        break;
    }
}

void DevRosterClose(void) {

    gDev_roster_open = 0;
    gRoster_prev_a = 0;
}

void DevRosterInput(int pLB, int pA, float pStick_x, float pStick_y) {
    float mag;

    if (!pLB) {
        gDev_roster_open = 0;
        gRoster_prev_a = pA;
        return;
    }
    if (!gDev_roster_open) {
        gDev_roster_open = 1;
        gRoster_open_time = PDGetTotalTime();
        // A held when the wheel opens must not switch anything: only a fresh press counts
        gRoster_prev_a = 1;
    }
    mag = sqrtf(pStick_x * pStick_x + pStick_y * pStick_y);
    if (ROSTER_ITEM_COUNT > 1 && mag > 0.5f) {
        // 0 = up, clockwise
        float angle = atan2f(pStick_x, -pStick_y);
        int index;

        if (angle < 0.0f) {
            angle += 2.0f * ROSTER_PI;
        }
        index = (int)(angle / (2.0f * ROSTER_PI / ROSTER_ITEM_COUNT) + 0.5f) % ROSTER_ITEM_COUNT;
        gRoster_selected = index;
    }
    if (ROSTER_ITEMS_ACTIVE && pA && !gRoster_prev_a) {
        RosterToggleItem(gRoster_selected);
        DRS3StartSound(gEffects_outlet, 3000);
    }
    gRoster_prev_a = pA;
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

static void DrawRing(int pCx, int pCy, int pRadius, int pThickness, int pColour) {
    int r;
    int steps;
    int i;

    for (r = pRadius; r > pRadius - pThickness; r--) {
        steps = (int)(2.0f * ROSTER_PI * r) * 2 + 8;
        for (i = 0; i < steps; i++) {
            float a = 2.0f * ROSTER_PI * i / steps;
            PutPixel(pCx + (int)floorf(cosf(a) * r + 0.5f), pCy + (int)floorf(sinf(a) * r + 0.5f), pColour);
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

static void DrawRosterItem(int pIndex, int pCx, int pCy, int pScale, int pSelected, int pBright, int pDark, int pFill) {
    const char* name = gRoster_names[pIndex];
    const char* state = RosterItemIsOn(pIndex) ? "ON" : "OFF";
    int name_font = pSelected ? kFont_ORANGHED : kFont_BLUEHEAD;
    int state_font = RosterItemIsOn(pIndex) ? kFont_GREENHED : kFont_BLUEHEAD;
    int name_w = TextWidth(name_font, name);
    int state_w = TextWidth(state_font, state);
    int pad = 4 * pScale;
    int w = (ROSTER_ITEMS_ACTIVE && state_w > name_w ? state_w : name_w) + 2 * pad + 8 * pScale;
    int h = ROSTER_ITEMS_ACTIVE ? FontHeight(name_font) + FontHeight(state_font) + 3 * pad : FontHeight(name_font) + 2 * pad + 2 * pScale;
    int y = pCy - h / 2;

    DrawPlate(pCx, y, w, h, pFill, pSelected ? pBright : pDark, pScale * (pSelected ? 2 : 1));
    DrawText(name_font, pCx - name_w / 2, y + pad + pScale, name);
    if (ROSTER_ITEMS_ACTIVE) {
        DrawText(state_font, pCx - state_w / 2, y + 2 * pad + FontHeight(name_font) + pScale, state);
    }
}

static void DrawRoster(void) {
    int scale = gBack_screen->height >= 400 ? 2 : 1;
    int cx = gBack_screen->width / 2;
    int cy = gBack_screen->height / 2;
    int full_radius = gBack_screen->height * 5 / 16;
    tU32 age = PDGetTotalTime() - gRoster_open_time;
    int radius = full_radius;
    int bright;
    int dark;
    int fill;
    int y;
    int i;

    // opens quickly instead of popping up
    if (age < 120) {
        radius = full_radius * (int)(40 + age * 60 / 120) / 100;
    }
    bright = NearestColour(255, 170, 40);
    dark = NearestColour(150, 30, 20);
    fill = NearestColour(16, 16, 40);

    // the translucent disc: the scene shows through, darkened
    for (y = -radius; y <= radius; y++) {
        int half = (int)sqrtf((float)(radius * radius - y * y));
        DimSpan(cx - half, cx + half, cy + y, 2);
    }
    DrawRing(cx, cy, radius, scale, dark);
    DrawRing(cx, cy, radius - 2 * scale, scale, bright);

    if (age < 120) {
        return;
    }

    // title plate above the wheel
    {
        const char* title = "DEVELOPER";
        int w = TextWidth(kFont_ORANGHED, title);
        int h = FontHeight(kFont_ORANGHED) + 6 * scale;
        int py = cy - radius - h - 4 * scale;

        DrawPlate(cx, py, w + 16 * scale, h, fill, bright, scale);
        DrawText(kFont_ORANGHED, cx - w / 2, py + 3 * scale, title);
    }
    // hint plate below the wheel
    if (ROSTER_ITEMS_ACTIVE) {
        const char* hint = "A: SWITCH";
        int w = TextWidth(kFont_BLUEHEAD, hint);
        int h = FontHeight(kFont_BLUEHEAD) + 6 * scale;
        int py = cy + radius + 4 * scale;

        DrawPlate(cx, py, w + 16 * scale, h, fill, dark, scale);
        DrawText(kFont_BLUEHEAD, cx - w / 2, py + 3 * scale, hint);
    }
    // the items are solid, so they stay readable on top of the translucent disc
    for (i = 0; i < ROSTER_ITEM_COUNT; i++) {
        int ix = cx;
        int iy = cy;

        if (ROSTER_ITEM_COUNT > 1) {
            float a = 2.0f * ROSTER_PI * i / ROSTER_ITEM_COUNT;
            ix = cx + (int)(sinf(a) * radius * 0.62f);
            iy = cy - (int)(cosf(a) * radius * 0.62f);
        }
        DrawRosterItem(i, ix, iy, scale, i == gRoster_selected, bright, dark, fill);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// snow: a drifting cloud along the top of the screen and falling flakes
// ---------------------------------------------------------------------------------------------------------------------

#define SNOW_FLAKES 280

typedef struct {
    float x;
    float y;
    float vy;
    float sway;
    float phase;
    int size;
} tSnowflake;

static tSnowflake gSnowflakes[SNOW_FLAKES];
static int gSnow_width = 0;
static int gSnow_height = 0;
static tU32 gSnow_last_time = 0;
static tU32 gSnow_seed = 12345u;

// a private random generator, so the game's own rand() sequence stays untouched
static float SnowRandom(void) {

    gSnow_seed = gSnow_seed * 1664525u + 1013904223u;
    return (float)((gSnow_seed >> 8) & 0xffff) / 65535.0f;
}

static void SnowInit(int pWidth, int pHeight, int pScale) {
    int i;

    gSnow_width = pWidth;
    gSnow_height = pHeight;
    for (i = 0; i < SNOW_FLAKES; i++) {
        float near_flake = SnowRandom();

        gSnowflakes[i].x = SnowRandom() * pWidth;
        gSnowflakes[i].y = SnowRandom() * pHeight;
        gSnowflakes[i].size = near_flake > 0.8f ? 2 * pScale : pScale;
        gSnowflakes[i].vy = (28.0f + near_flake * 70.0f) * pScale;
        gSnowflakes[i].sway = (6.0f + SnowRandom() * 14.0f) * pScale;
        gSnowflakes[i].phase = SnowRandom() * 6.28f;
    }
}

static void DrawSnowCloud(int pWidth, int pHeight, tU32 pTime) {
    static const int bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    int light = NearestColour(225, 230, 240);
    int mid = NearestColour(150, 155, 170);
    float drift = pTime * 0.00025f;
    int band = pHeight * 17 / 100;
    int x;
    int y;

    for (x = 0; x < pWidth; x++) {
        float fx = (float)x * 640.0f / pWidth;
        float shape = 0.5f * sinf(fx * 0.011f + drift) + 0.3f * sinf(fx * 0.027f + drift * 1.7f) + 0.2f * sinf(fx * 0.061f - drift * 0.7f);
        int depth = (int)(band * (0.62f + 0.38f * shape));

        if (depth < 2) {
            depth = 2;
        }
        for (y = 0; y < depth; y++) {
            // density thins out towards the lower edge, the dither pattern makes the cloud look soft
            float density = 1.0f - (float)y / depth;
            int threshold = bayer[y & 3][x & 3];

            if (density * 17.0f > threshold + 1) {
                PutPixel(x, y, density > 0.55f ? light : mid);
            }
        }
    }
}

static void DrawSnow(void) {
    int scale = gBack_screen->height >= 400 ? 2 : 1;
    int width = gBack_screen->width;
    int height = gBack_screen->height;
    tU32 now = PDGetTotalTime();
    float dt;
    int white;
    int grey;
    int i;

    if (width != gSnow_width || height != gSnow_height) {
        gSnow_seed ^= (tU32)time(NULL);
        SnowInit(width, height, scale);
        gSnow_last_time = now;
    }
    dt = (now - gSnow_last_time) / 1000.0f;
    if (dt > 0.1f) {
        dt = 0.1f;
    }
    gSnow_last_time = now;
    white = NearestColour(255, 255, 255);
    grey = NearestColour(200, 205, 215);

    DrawSnowCloud(width, height, now);
    for (i = 0; i < SNOW_FLAKES; i++) {
        tSnowflake* f = &gSnowflakes[i];
        int ix;
        int iy;
        int dx;
        int dy;

        f->y += f->vy * dt;
        f->x += sinf(now * 0.0013f + f->phase) * f->sway * dt;
        if (f->y >= height) {
            f->y = -(float)f->size;
            f->x = SnowRandom() * width;
        }
        if (f->x < 0.0f) {
            f->x += width;
        } else if (f->x >= width) {
            f->x -= width;
        }
        ix = (int)f->x;
        iy = (int)f->y;
        for (dy = 0; dy < f->size; dy++) {
            for (dx = 0; dx < f->size; dx++) {
                PutPixel(ix + dx, iy + dy, f->size > scale ? white : grey);
            }
        }
    }
}

void DevRosterDraw(void) {

    if (!gProgram_state.racing || gInterface_within_race_mode || gBack_screen == NULL) {
        return;
    }
    if (gRoster_snow_on) {
        DrawSnow();
    }
    if (gDev_roster_open) {
        DrawRoster();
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

int QuickStartNewGame(void) {
    int car_index = -1;
    int i;

    if (gNumber_of_racers <= 0 || gNumber_of_races <= 0) {
        return 0;
    }
    for (i = 0; i < 100 && car_index < 0; i++) {
        int c = (int)QuickRandom((unsigned)gNumber_of_racers);

        if (gOpponents[c].car_file_name[0] != '\0') {
            car_index = c;
        }
    }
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
    gQuickstart_active = 1;
    gQuickstart_instant = 1;
    return 1;
}

// The grid screen without the screen: the player's car goes to the last slot
void QuickStartGrid(void) {

    SortOpponents();
    ActuallySwapOrder(gOur_starting_position, gCurrent_race.number_of_racers - 1);
}
