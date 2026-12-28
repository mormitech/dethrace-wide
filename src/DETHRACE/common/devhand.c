#include "devparts.h"
#include "graphics.h"
#include "loading.h"
#include "pd/sys.h"
#include <math.h>

// dethrace-wide: the pointer of the controller's wheel (devroster.c): the game's own severed hand (HANDX.PIX / HANDPX.PIX), rotated so the finger points outwards

#define HAND_FRAME 3  // the frame with the finger most upright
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
        gHand_map[i] = (tU8)Dev_NearestColour((from[i] >> 16) & 0xff, (from[i] >> 8) & 0xff, from[i] & 0xff);
    }
}

void Dev_DrawPointer(int pCx, int pCy, int pRadius, int pScale) {
    float theta = gRoster_angle;
    float sx = sinf(theta);
    float cxv = cosf(theta);
    float tipx = pCx + sx * pRadius;
    float tipy = pCy - cxv * pRadius;
    int on_item = Dev_ItemIsThere(gRoster_selected);
    tU32 now = PDGetTotalTime();
    int i;

    if (!gHand_tried) {
        LoadHand();
    }
    if (gHand[0] == NULL) {
        // no hand pictures: a plain dot
        Dev_DrawBadge((int)tipx, (int)tipy, 5 * pScale, pScale, Dev_NearestColour(255, 170, 40), Dev_NearestColour(150, 30, 20));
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
        int c_blood = Dev_NearestColour(170, 12, 12);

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
                        Dev_PutPixel(x, y, gHand_map[c]);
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
                Dev_FillBox(px, py, pScale + 1, 2 * pScale + 1, c_blood);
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
