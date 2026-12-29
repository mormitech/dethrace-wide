// mormiRace: the wheel of a controller in a race (devroster.h): opening and closing it, choosing with the stick, and what its items do.
// The hand is in devhand.c, the pictures in devicons.c

#include "devroster.h"
#include "devparts.h"
#ifdef DETHRACE_PLATFORM_LAB
#include "harness/lab.h"
#endif
#include "netcars.h"
#include "netgame.h"
#include "netonline.h"

#include "depth.h"
#include "displays.h"
#include "drivelog.h"
#include "globvars.h"
#include "globvrpb.h"
#include "graphics.h"
#include "harness/camtune.h"
#include "harness/capture.h"
#include "harness/config.h"
#include "harness/os.h"
#include "pd/sys.h"
#include "session.h"
#include "sound.h"
#include "split.h"
#include "weather.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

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

#define ROSTER_HOLD_MS 500 // LB must be held this long before the wheel comes in (a short press is free for another action)
#define ROSTER_FADE_MS 130 // fade in and fade out

int gRoster_selected = -1;          // the slot the pointer is at, -1 = no pointer (the stick is not touched): releasing LB then does nothing
static float gRoster_rest_x = 0.0f; // where the untouched stick rests: a worn one is a few percent off the middle
static float gRoster_rest_y = 0.0f;
static int gRoster_session = 0; // 1 from the moment the wheel opened until LB is released (DevRosterClose leaves it alone)
static int gRoster_lb_down = 0;
static tU32 gRoster_lb_time = 0;
static int gRoster_missed = 0;     // pad polls that did not reach DevRosterInput (a menu, the pad went quiet)
static float gRoster_alpha = 0.0f; // 0 = invisible, 1 = fully in
float gRoster_angle = 0.0f;        // where the pointer is on the ring: 0 = up, clockwise, radians
static int gRoster_prev_rb = 0;
static tU32 gRoster_strong_time = 0; // when the stick was last pushed clearly (>= 0.5)
static int gRoster_pending = -1;     // an item chosen by releasing LB, run once the wheel has faded out (it must not be in a screenshot)

#define ROSTER_OPTION_COUNT 3
static int gRoster_record_option = 0;  // 0 video, 1 gif, 2 screenshot (RB cycles it)
static int gRoster_weather_option = 0; // 0 snow, 1 rain (RB cycles it)
static int gFps_shown = 0;             // the frames per second in the top right corner
static const char* gRoster_weather_names[2] = { "SNOW", "RAIN" };
static const char* gRoster_option_names[ROSTER_OPTION_COUNT] = { "VIDEO", "GIF", "SCREENSHOT" };

static const char* gRoster_names[ROSTER_ITEM_COUNT] = { "WEATHER", "RECORD", "TOGGLE FPS", "TOGGLE VSYNC", "SAVE TELEMETRY", "ARMOUR", "POWER", "OFFENCE" };
static const char* gRoster_groups[ROSTER_ITEM_COUNT] = { "WEATHER", "CAPTURE", "FPS", "VSYNC", "LAST 60 S", "", "", "" };

// The weather is for developers only (--developer), and armour, power and offence can only be bought in a game with several players
int Dev_ItemIsThere(int pIndex) {

    if (pIndex == ROSTER_ITEM_WEATHER) {
        return harness_game_config.developer;
    }
    if (pIndex >= ROSTER_ITEM_ARMOUR && pIndex <= ROSTER_ITEM_OFFENCE) {
        return gNet_mode != eNet_mode_none;
    }
    return pIndex >= 0 && pIndex < ROSTER_ITEM_COUNT;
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
    int next = gWeather == eWeather_none ? eWeather_snow : gWeather == eWeather_snow ? eWeather_rain
                                                                                     : eWeather_none;

    if (!harness_game_config.developer) {
        return;
    }
    WeatherSet(next);
    NewTextHeadupSlot(eHeadupSlot_misc, 0, 2000, -kFont_ORANGHED, next == eWeather_snow ? "Snow on" : next == eWeather_rain ? "Rain on"
                                                                                                                            : "Rain off");
}

static void RosterRunItem(int pIndex) {
    char msg[300];
    int seat;

    switch (pIndex) {
    case ROSTER_ITEM_WEATHER: {
        // the shown weather on, or off when it is already the one that falls; choosing the other one changes over
        int chosen = gRoster_weather_option == 1 ? eWeather_rain : eWeather_snow;
        int on = gWeather != chosen;

        WeatherSet(on ? chosen : eWeather_none);
        NewTextHeadupSlot(eHeadupSlot_misc, 0, 2000, -kFont_ORANGHED,
            chosen == eWeather_rain ? (on ? "Rain on" : "Rain off") : (on ? "Snow on" : "Snow off"));
    } break;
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
        if (gRoster_session && Dev_ItemIsThere(gRoster_selected)) {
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
    if (pRB && !gRoster_prev_rb && gRoster_selected == ROSTER_ITEM_WEATHER && Dev_ItemIsThere(ROSTER_ITEM_WEATHER)) {
        gRoster_weather_option = !gRoster_weather_option;
        DRS3StartSound(gEffects_outlet, 3000);
    }
    gRoster_prev_rb = pRB;
}

// ---------------------------------------------------------------------------------------------------------------------
// drawing helpers
// ---------------------------------------------------------------------------------------------------------------------
// ---------------------------------------------------------------------------------------------------------------------
// the pointer: the game's own severed hand (HANDX.PIX / HANDPX.PIX), rotated so the finger points outwards
// ---------------------------------------------------------------------------------------------------------------------
// The wheel as it is drawn now: it grows a little while it fades in
typedef struct {
    int cx; // the middle
    int cy;
    int s; // screen pixels per pixel of a 480 line display
    int radius;
    int rin;    // where the slots begin
    int edge;   // of the thin circle around all
    int bright; // colours
    int dark;
    int fill;
    int tint;
    int navy;
} tWheel;

static void MeasureWheel(tWheel* w) {
    int height = gBack_screen->height;

    w->s = height / 480; // a 480 line display is the design size
    w->cx = gBack_screen->width / 2;
    w->cy = height / 2 + 12 * w->s;
    if (w->s < 1) {
        w->s = 1;
    }
    w->radius = height * 38 / 100 * (int)(60 + gRoster_alpha * 40.0f) / 100;
    w->rin = w->radius * 58 / 100;
    w->edge = w->radius + 6 * w->s + (w->s > 1 ? 1 : 0);
    w->bright = Dev_NearestColour(255, 170, 40);
    w->dark = Dev_NearestColour(150, 30, 20);
    w->fill = Dev_NearestColour(16, 16, 40);
    w->tint = Dev_NearestColour(110, 38, 12);
    w->navy = Dev_NearestColour(24, 28, 70);
}

// The slots and the disc in the middle are translucent: the scene shows through, darkened
static void DrawRing(const tWheel* w) {
    static float bound_sin[ROSTER_SLOTS];
    static float bound_cos[ROSTER_SLOTS];
    static int tables_ready = 0;
    int width = gBack_screen->width;
    int height = gBack_screen->height;
    int rcentre = w->rin - 6 * w->s;
    int gap_half = 2 * w->s;
    int rin2 = w->rin * w->rin;
    int rout2 = w->radius * w->radius;
    int rc2 = rcentre * rcentre;
    int rdeco_in = w->radius + 5 * w->s;
    const tU8* table = (const tU8*)gDepth_shade_table->pixels + gDepth_shade_table->row_bytes * gDim_amount;
    int x;
    int y;
    int i;

    if (!tables_ready) {
        for (i = 0; i < ROSTER_SLOTS; i++) {
            // boundary i lies between slot i and slot i + 1
            float a = (i * 45.0f + 22.5f) * ROSTER_PI / 180.0f;

            bound_sin[i] = sinf(a);
            bound_cos[i] = cosf(a);
        }
        tables_ready = 1;
    }
    for (y = w->cy - w->edge; y <= w->cy + w->edge; y++) {
        tU8* row;

        if (y < 0 || y >= height) {
            continue;
        }
        row = (tU8*)gBack_screen->pixels + y * gBack_screen->row_bytes;
        for (x = w->cx - w->edge; x <= w->cx + w->edge; x++) {
            int dx = x - w->cx;
            int dy = y - w->cy;
            int d2 = dx * dx + dy * dy;

            if (x < 0 || x >= width) {
                continue;
            }
            if (d2 <= rc2) {
                // centre disc
                row[x] = table[table[row[x]]];
                if (d2 > (rcentre - w->s) * (rcentre - w->s)) {
                    row[x] = (tU8)w->dark;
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
                    row[x] = (tU8)w->tint; // a dithered glow behind the chosen slot
                }
                if (dist < gap_half + w->s || d2 > (w->radius - w->s) * (w->radius - w->s) || d2 < (w->rin + w->s) * (w->rin + w->s)) {
                    row[x] = (tU8)(selected ? w->bright : w->dark);
                }
            } else if (d2 >= rdeco_in * rdeco_in && d2 <= w->edge * w->edge) {
                row[x] = (tU8)w->dark;
            }
        }
    }
}

// The label above the wheel, and the version of the build
static void DrawTitle(const tWheel* w) {
    const char* title = harness_game_config.developer ? "DEVELOPER" : "MORMIRACE";
    int width = Dev_TextWidth(kFont_ORANGHED, title);
    int h = Dev_FontHeight(kFont_ORANGHED) + 6 * w->s;
    int py = w->cy - w->edge - h - 6 * w->s;
    char version[48];
    const char* v = Harness_CrashVersion();
    int vw;

    if (py < 2) {
        py = 2;
    }

    // the version of the build, small and grey, next to the label ("v1.0.19"; a build between releases shows its git description)
    snprintf(version, sizeof(version), "%s%s", (v[0] == 'v' || v[0] == 'V') ? "" : "v", v);
    vw = Dev_TextWidth(kFont_GRYDK, version);
    Dev_DrawPlate(w->cx, py, width + vw + 36 * w->s, h, w->fill, w->bright, w->s);
    Dev_DrawText(kFont_ORANGHED, w->cx - (width + vw + 8 * w->s) / 2, py + 3 * w->s, title);
    Dev_DrawText(kFont_GRYDK, w->cx - (width + vw + 8 * w->s) / 2 + width + 8 * w->s, py + 3 * w->s + (Dev_FontHeight(kFont_ORANGHED) - Dev_FontHeight(kFont_GRYDK)) / 2 + w->s, version);
}

// The chosen item's name and group in the middle of the wheel
static void DrawChosen(const tWheel* w) {
    if (Dev_ItemIsThere(gRoster_selected)) {
        const char* name = gRoster_names[gRoster_selected];
        const char* group = gRoster_groups[gRoster_selected];
        const char* hint = NULL;
        char hint_text[40];
        int nw;
        int gw;
        int nh = Dev_FontHeight(kFont_ORANGHED);
        int gh = Dev_FontHeight(kFont_BLUEHEAD);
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
            if (level >= 4) {
                group = "MAXIMUM";
            } else {
                snprintf(hint_text, sizeof(hint_text), "%d CR", gPowerup_cost[level]);
                group = hint_text;
            }
        }
        nw = Dev_TextWidth(kFont_ORANGHED, name);
        gw = Dev_TextWidth(kFont_BLUEHEAD, group);
        lines = hint != NULL ? 3 : 2;
        top = w->cy - (nh + gh * (lines - 1) + 4 * w->s * (lines - 1)) / 2;
        if (nw > 2 * w->rin - 12 * w->s && strchr(name, ' ') != NULL) {
            // too long for the middle of the wheel: the first word on a line of its own
            char word[24];

            snprintf(word, sizeof(word), "%.*s", (int)strcspn(name, " "), name);
            name = strchr(name, ' ') + 1;
            nw = Dev_TextWidth(kFont_ORANGHED, name);
            top -= nh / 2;
            Dev_DrawText(kFont_ORANGHED, w->cx - Dev_TextWidth(kFont_ORANGHED, word) / 2, top, word);
            top += nh;
        }
        Dev_DrawText(kFont_ORANGHED, w->cx - nw / 2, top, name);
        Dev_DrawText(kFont_BLUEHEAD, w->cx - gw / 2, top + nh + 4 * w->s, group);
        if (hint != NULL) {
            int hw = Dev_TextWidth(kFont_BLUEHEAD, hint);

            Dev_DrawText(kFont_BLUEHEAD, w->cx - hw / 2, top + nh + gh + 8 * w->s, hint);
        }
    } else if (gRoster_selected >= 0) {
        const char* empty = "EMPTY";
        int ew = Dev_TextWidth(kFont_BLUEHEAD, empty);

        Dev_DrawText(kFont_BLUEHEAD, w->cx - ew / 2, w->cy - Dev_FontHeight(kFont_BLUEHEAD) / 2, empty);
    }
}

// One per slot with something in it. They are solid, so that they stay readable
static void DrawBadges(const tWheel* w) {
    int i;

    for (i = 0; i < ROSTER_ITEM_COUNT; i++) {
        float a = i * 2.0f * ROSTER_PI / ROSTER_SLOTS;
        int rmid = (w->rin + w->radius) / 2;
        int bx = w->cx + (int)floorf(sinf(a) * rmid + 0.5f);
        int by = w->cy - (int)floorf(cosf(a) * rmid + 0.5f);
        int br = (w->radius - w->rin) * 38 / 100;
        int sel = i == gRoster_selected;

        if (!Dev_ItemIsThere(i)) {
            continue;
        }
        Dev_DrawBadge(bx, by, br, (sel ? 2 : 1) * w->s, w->navy, sel ? w->bright : w->dark);
        if (i == ROSTER_ITEM_WEATHER) {
            if (gRoster_weather_option == 1) {
                Dev_DrawRainIcon(bx, by, br * 68 / 100, w->s + 1, Dev_NearestColour(150, 190, 255));
            } else {
                Dev_DrawSnowflakeIcon(bx, by, br * 68 / 100, w->s + 1, Dev_NearestColour(255, 255, 255));
            }
        } else if (i == ROSTER_ITEM_FPS) {
            Dev_DrawFpsIcon(bx, by, br * 134 / 100, gFps_shown);
        } else if (i == ROSTER_ITEM_VSYNC) {
            Dev_DrawVsyncIcon(bx, by, br * 134 / 100, gCamTune.vsync >= 0.5);
        } else if (i == ROSTER_ITEM_DRIVE) {
            Dev_DrawDriveIcon(bx, by, br * 134 / 100);
        } else if (i >= ROSTER_ITEM_ARMOUR) {
            Dev_DrawPowerIcon(bx, by, br * 134 / 100, i - ROSTER_ITEM_ARMOUR);
        } else if (i == ROSTER_ITEM_RECORD) {
            // a red dot while idle, a red square (stop) while recording
            int red = Dev_NearestColour(235, 30, 30);

            if (Capture_Active()) {
                Dev_FillBox(bx - br * 40 / 100, by - br * 40 / 100, br * 80 / 100, br * 80 / 100, red);
            } else {
                Dev_DrawBadge(bx, by, br * 48 / 100, w->s, red, Dev_NearestColour(255, 255, 255));
            }
        }
    }
}

// The wheel: eight slots on a ring around a disc
static void DrawRoster(void) {
    tWheel wheel;
    int y;

    MeasureWheel(&wheel);
    // the whole scene goes a little darker, like the pause of a GTA wheel
    for (y = 0; y < gBack_screen->height; y++) {
        Dev_DimSpan(0, gBack_screen->width, y, 1);
    }
    DrawRing(&wheel);
    DrawTitle(&wheel);
    DrawChosen(&wheel);
    DrawBadges(&wheel);
    if (gRoster_selected >= 0) {
        Dev_DrawPointer(wheel.cx, wheel.cy, wheel.radius * 80 / 100, wheel.s);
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
    Dev_DrawText(kFont_ORANGHED, gBack_screen->width - margin - Dev_TextWidth(kFont_ORANGHED, text), margin, text);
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
        Dev_DrawText(kFont_ORANGHED, gBack_screen->width - margin - Dev_TextWidth(kFont_ORANGHED, text[i]), top + i * (height + margin / 3), text[i]);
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
