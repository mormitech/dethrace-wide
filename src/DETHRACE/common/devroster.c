#include "devroster.h"

#include "brender.h"
#include "constants.h"
#include "cutscene.h"
#include "depth.h"
#include "displays.h"
#include "globvars.h"
#include "globvrpb.h"
#include "graphics.h"
#include "harness/capture.h"
#include "harness/config.h"
#include "harness/os.h"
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

#define ROSTER_SLOTS 8
#define ROSTER_ITEM_COUNT 2
#define ROSTER_ITEM_SNOW 0
#define ROSTER_ITEM_RECORD 1

#define ROSTER_PI 3.14159265358979f
#define ROSTER_HOLD_MS 500 // LB must be held this long before the wheel comes in (a short press is free for another action)
#define ROSTER_FADE_MS 130 // fade in and fade out

static int gRoster_selected = 0;
static int gRoster_last_slot = 0; // the slot of the last opening: the pointer starts there next time (slot 0 at first)
static int gRoster_session = 0; // 1 from the moment the wheel opened until LB is released (DevRosterClose leaves it alone)
static int gRoster_lb_down = 0;
static tU32 gRoster_lb_time = 0;
static int gRoster_missed = 0; // pad polls that did not reach DevRosterInput (a menu, the pad went quiet)
static float gRoster_alpha = 0.0f; // 0 = invisible, 1 = fully in
static float gRoster_angle = 0.0f; // where the pointer is on the ring: 0 = up, clockwise, radians
static int gRoster_prev_rb = 0;
static tU32 gRoster_strong_time = 0; // when the stick was last pushed clearly (>= 0.5)
static int gRoster_pending = -1; // an item chosen by releasing LB, run once the wheel has faded out (it must not be in a screenshot)
static int gRoster_snow_on = 0;
static int gSnow_width; // defined with the snow code below

#define ROSTER_OPTION_COUNT 3
static int gRoster_record_option = 0; // 0 video, 1 gif, 2 screenshot (RB cycles it)
static const char* gRoster_option_names[ROSTER_OPTION_COUNT] = { "VIDEO", "GIF", "SCREENSHOT" };

static const char* gRoster_names[ROSTER_ITEM_COUNT] = { "SNOW", "RECORD" };
static const char* gRoster_groups[ROSTER_ITEM_COUNT] = { "WEATHER", "CAPTURE" };

static void RosterRunItem(int pIndex) {
    char msg[300];

    switch (pIndex) {
    case ROSTER_ITEM_SNOW:
        gRoster_snow_on = !gRoster_snow_on;
        gSnow_width = 0; // a new fall every time it is switched on
        NewTextHeadupSlot(eHeadupSlot_misc, 0, 2000, -kFont_ORANGHED, gRoster_snow_on ? "Snow on" : "Snow off");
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
    }
}

void DevRosterClose(void) {

    // Called at the top of every pad poll; the wheel is opened again by DevRosterInput while LB is held, so the
    // session (and with it the opening animation) must survive this call.
    gDev_roster_open = 0;
    if (++gRoster_missed >= 2 && gRoster_session) {
        // the poll after the last one skipped DevRosterInput (menu, pad inactive): the wheel is cancelled, nothing runs
        gRoster_session = 0;
        gRoster_lb_down = 0;
    }
}

void DevRosterInput(int pLB, int pRB, float pStick_x, float pStick_y) {
    float mag;
    tU32 now = PDGetTotalTime();

    gRoster_missed = 0;
    // the roster only exists in developer mode (--developer)
    if (!harness_game_config.developer) {
        pLB = 0;
    }
    if (!pLB) {
        if (gRoster_session && gRoster_selected < ROSTER_ITEM_COUNT) {
            // releasing LB with the pointer on an item runs it (an empty slot cancels)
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
        gRoster_selected = gRoster_last_slot;
        gRoster_angle = gRoster_selected * 2.0f * ROSTER_PI / ROSTER_SLOTS;
        gRoster_strong_time = 0;
        // RB held when the wheel opens must not change anything: only a fresh press counts
        gRoster_prev_rb = 1;
    }
    mag = sqrtf(pStick_x * pStick_x + pStick_y * pStick_y);
    if (mag >= 0.5f) {
        gRoster_strong_time = now;
    }
    // The pointer always sits on the ring and follows the stick's direction (like the GTA and RDR wheels); it moves from a
    // slight push on. The stick snapping back to the middle on release overshoots a little: that is ignored.
    if (mag >= 0.12f && !(mag < 0.35f && gRoster_strong_time != 0 && now - gRoster_strong_time < 150)) {
        float angle = atan2f(pStick_x, -pStick_y);

        if (angle < 0.0f) {
            angle += 2.0f * ROSTER_PI;
        }
        gRoster_angle = angle;
        gRoster_selected = (int)(angle / (2.0f * ROSTER_PI / ROSTER_SLOTS) + 0.5f) % ROSTER_SLOTS;
        gRoster_last_slot = gRoster_selected;
    }
    if (pRB && !gRoster_prev_rb && gRoster_selected == ROSTER_ITEM_RECORD && !Capture_Active()) {
        gRoster_record_option = (gRoster_record_option + 1) % ROSTER_OPTION_COUNT;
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
    int on_item = gRoster_selected < ROSTER_ITEM_COUNT;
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
        const char* title = "DEVELOPER";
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
    if (gRoster_selected < ROSTER_ITEM_COUNT) {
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

        if (gRoster_selected == ROSTER_ITEM_RECORD) {
            if (Capture_Active()) {
                name = "STOP";
            } else {
                // the option of the item: RB changes it
                snprintf(hint_text, sizeof(hint_text), "RB: %s", gRoster_option_names[gRoster_record_option]);
                group = gRoster_option_names[gRoster_record_option];
                hint = "RB";
            }
        }
        nw = TextWidth(kFont_ORANGHED, name);
        gw = TextWidth(kFont_BLUEHEAD, group);
        lines = hint != NULL ? 3 : 2;
        top = cy - (nh + gh * (lines - 1) + 4 * s * (lines - 1)) / 2;
        DrawText(kFont_ORANGHED, cx - nw / 2, top, name);
        DrawText(kFont_BLUEHEAD, cx - gw / 2, top + nh + 4 * s, group);
        if (hint != NULL) {
            int hw = TextWidth(kFont_BLUEHEAD, hint);

            DrawText(kFont_BLUEHEAD, cx - hw / 2, top + nh + gh + 8 * s, hint);
        }
    } else {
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

        DrawBadge(bx, by, br, (sel ? 2 : 1) * s, c_navy, sel ? c_bright : c_dark);
        if (i == ROSTER_ITEM_SNOW) {
            DrawSnowflakeIcon(bx, by, br * 68 / 100, s + 1, NearestColour(255, 255, 255));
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
    DrawPointer(cx, cy, radius * 80 / 100, s);
}

// ---------------------------------------------------------------------------------------------------------------------
// snow: a drifting cloud along the top of the screen and falling flakes
// ---------------------------------------------------------------------------------------------------------------------

#define SNOW_FLAKES 360

// Everything is drawn on the game's own pixel grid: one "game pixel" is pHeight / 480 screen pixels (the original hires mode is
// 640x480), flakes are whole game pixels, only palette colours of the running game are used, no blending.
typedef struct {
    float x;
    float y;
    float vy;
    float sway;
    float phase;
    int layer; // 0 far, 1 middle, 2 near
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

static void SnowInit(int pWidth, int pHeight, int pUnit) {
    int i;

    gSnow_width = pWidth;
    gSnow_height = pHeight;
    for (i = 0; i < SNOW_FLAKES; i++) {
        float r = SnowRandom();
        tSnowflake* f = &gSnowflakes[i];

        f->layer = r < 0.50f ? 0 : (r < 0.82f ? 1 : 2);
        f->x = SnowRandom() * pWidth;
        f->y = SnowRandom() * pHeight;
        // far flakes are slow and small, near flakes are fast and big (in game pixels per second)
        f->vy = (f->layer == 0 ? 14.0f : (f->layer == 1 ? 26.0f : 46.0f)) * (0.85f + 0.3f * SnowRandom()) * pUnit;
        f->sway = (f->layer == 0 ? 3.0f : (f->layer == 1 ? 6.0f : 10.0f)) * (0.7f + 0.6f * SnowRandom()) * pUnit;
        f->phase = SnowRandom() * 6.28f;
    }
}

static void SnowBlock(int pX, int pY, int pSize, int pColour) {
    int dx;
    int dy;

    for (dy = 0; dy < pSize; dy++) {
        for (dx = 0; dx < pSize; dx++) {
            PutPixel(pX + dx, pY + dy, pColour);
        }
    }
}

// a soft cloud along the top edge, ordered-dither on the game pixel grid
static void DrawSnowCloud(int pWidth, int pHeight, int pUnit, tU32 pTime) {
    static const int bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    int light = NearestColour(225, 230, 240);
    int mid = NearestColour(150, 155, 170);
    float drift = pTime * 0.00025f;
    int band = (pHeight / pUnit) * 15 / 100;
    int gx;
    int gy;
    int gw = pWidth / pUnit + 1;

    for (gx = 0; gx < gw; gx++) {
        float fx = (float)gx * 640.0f / (pWidth / pUnit);
        float shape = 0.5f * sinf(fx * 0.011f + drift) + 0.3f * sinf(fx * 0.027f + drift * 1.7f) + 0.2f * sinf(fx * 0.061f - drift * 0.7f);
        int depth = (int)(band * (0.62f + 0.38f * shape));

        if (depth < 2) {
            depth = 2;
        }
        for (gy = 0; gy < depth; gy++) {
            float density = 1.0f - (float)gy / depth;

            if (density * 17.0f > bayer[gy & 3][gx & 3] + 1) {
                SnowBlock(gx * pUnit, gy * pUnit, pUnit, density > 0.55f ? light : mid);
            }
        }
    }
}

static void DrawSnow(void) {
    int width = gBack_screen->width;
    int height = gBack_screen->height;
    int unit = (height + 240) / 480; // screen pixels per game pixel
    tU32 now = PDGetTotalTime();
    float dt;
    float wind;
    int white;
    int grey;
    int dim;
    int i;

    if (unit < 1) {
        unit = 1;
    }
    if (width != gSnow_width || height != gSnow_height) {
        gSnow_seed ^= (tU32)time(NULL);
        SnowInit(width, height, unit);
        gSnow_last_time = now;
    }
    dt = (now - gSnow_last_time) / 1000.0f;
    if (dt > 0.1f) {
        dt = 0.1f;
    }
    gSnow_last_time = now;
    white = NearestColour(255, 255, 255);
    grey = NearestColour(205, 210, 222);
    dim = NearestColour(150, 156, 170);
    // a slow, gentle gust that comes and goes, in game pixels per second
    wind = (6.0f * sinf(now * 0.00031f) + 4.0f * sinf(now * 0.00079f + 1.3f)) * unit;

    DrawSnowCloud(width, height, unit, now);
    for (i = 0; i < SNOW_FLAKES; i++) {
        tSnowflake* f = &gSnowflakes[i];
        int size = f->layer == 2 ? 2 : 1; // in game pixels
        int colour = f->layer == 0 ? dim : (f->layer == 1 ? grey : white);
        int ix;
        int iy;

        f->y += f->vy * dt;
        f->x += (sinf(now * 0.0013f + f->phase) * f->sway + wind * (0.4f + 0.3f * f->layer)) * dt;
        if (f->y >= height) {
            f->y = -(float)(size * unit);
            f->x = SnowRandom() * width;
        }
        if (f->x < 0.0f) {
            f->x += width;
        } else if (f->x >= width) {
            f->x -= width;
        }
        // snapped to the game pixel grid
        ix = ((int)f->x / unit) * unit;
        iy = ((int)f->y / unit) * unit;
        SnowBlock(ix, iy, size * unit, colour);
        if (f->layer == 2) {
            // the near flakes get a small plus shape, like a bigger flake
            SnowBlock(ix - unit, iy, unit, grey);
            SnowBlock(ix + 2 * unit, iy, unit, grey);
            SnowBlock(ix, iy - unit, unit, grey);
            SnowBlock(ix, iy + 2 * unit, unit, grey);
        }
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
    size_t size = (size_t)gBack_screen->row_bytes * gBack_screen->height;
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
    if (gRoster_snow_on) {
        DrawSnow();
    }
    if (gRoster_alpha > 0.0f) {
        DrawRosterFaded();
    } else if (gRoster_pending >= 0) {
        // the wheel is gone: now the chosen item runs (so a screenshot or recording does not show the wheel)
        int item = gRoster_pending;

        gRoster_pending = -1;
        RosterRunItem(item);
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
