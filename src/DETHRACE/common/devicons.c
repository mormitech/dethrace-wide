#include "devparts.h"
#include "depth.h"
#include "displays.h"
#include "globvars.h"
#include "graphics.h"
#include <math.h>

// dethrace-wide: drawing for the controller's wheel (devroster.c): lines, words and the pictures on it

// The palette is 256 entries of 0x00RRGGBB
int Dev_NearestColour(int pR, int pG, int pB) {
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

void Dev_PutPixel(int pX, int pY, int pColour) {

    if (pX >= 0 && pY >= 0 && pX < gBack_screen->width && pY < gBack_screen->height) {
        ((tU8*)gBack_screen->pixels)[pY * gBack_screen->row_bytes + pX] = (tU8)pColour;
    }
}

void Dev_FillBox(int pX, int pY, int pW, int pH, int pColour) {
    int x;
    int y;

    for (y = pY; y < pY + pH; y++) {
        for (x = pX; x < pX + pW; x++) {
            Dev_PutPixel(x, y, pColour);
        }
    }
}

// Darkens a span of pixels with the game's shade table, the way the head-up boxes are dimmed
void Dev_DimSpan(int pLeft, int pRight, int pY, int pTimes) {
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

int Dev_FontHeight(int pFont) {

    LoadFont(pFont);
    return gFonts[pFont].height;
}

int Dev_TextWidth(int pFont, const char* pText) {

    LoadFont(pFont);
    return DRTextWidth(&gFonts[pFont], (char*)pText);
}

void Dev_DrawText(int pFont, int pX, int pY, const char* pText) {

    LoadFont(pFont);
    TransDRPixelmapText(gBack_screen, pX, pY, &gFonts[pFont], (char*)pText, gBack_screen->width);
}

void Dev_DrawPlate(int pCentre_x, int pY, int pW, int pH, int pFill, int pBorder, int pThickness) {
    int x = pCentre_x - pW / 2;

    Dev_FillBox(x, pY, pW, pH, pBorder);
    Dev_FillBox(x + pThickness, pY + pThickness, pW - 2 * pThickness, pH - 2 * pThickness, pFill);
}

// A thick line made of small squares
static void DrawLine(float pX0, float pY0, float pX1, float pY1, int pThickness, int pColour) {
    float dx = pX1 - pX0;
    float dy = pY1 - pY0;
    int steps = (int)(fabsf(dx) > fabsf(dy) ? fabsf(dx) : fabsf(dy)) * 2 + 1;
    int i;

    for (i = 0; i <= steps; i++) {
        float t = (float)i / steps;

        Dev_FillBox((int)floorf(pX0 + dx * t + 0.5f) - pThickness / 2, (int)floorf(pY0 + dy * t + 0.5f) - pThickness / 2, pThickness, pThickness, pColour);
    }
}

// A snowflake: six arms with two short branches each
void Dev_DrawSnowflakeIcon(int pCx, int pCy, int pSize, int pThickness, int pColour) {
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
    Dev_FillBox(pCx - pThickness, pCy - pThickness, pThickness * 2 + 1, pThickness * 2 + 1, pColour);
}

// Rain: slanted strokes in three rows
void Dev_DrawRainIcon(int pCx, int pCy, int pSize, int pThickness, int pColour) {
    static const float at[7][2] = { { -0.35f, -0.62f }, { 0.35f, -0.62f }, { -0.70f, 0.0f }, { 0.0f, 0.0f }, { 0.70f, 0.0f }, { -0.35f, 0.62f }, { 0.35f, 0.62f } };
    int i;

    for (i = 0; i < 7; i++) {
        float x = pCx + at[i][0] * pSize;
        float y = pCy + at[i][1] * pSize;

        DrawLine(x + pSize * 0.09f, y - pSize * 0.24f, x - pSize * 0.09f, y + pSize * 0.24f, pThickness, pColour);
    }
}

// A rev counter with "FPS" under it, made of big pixels. The letters are grey while the counter is off.
void Dev_DrawFpsIcon(int pCx, int pCy, int pSize, int pOn) {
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
    int c_green = Dev_NearestColour(60, 200, 60);
    int c_yellow = Dev_NearestColour(250, 220, 50);
    int c_red = Dev_NearestColour(235, 30, 30);
    int c_needle = Dev_NearestColour(255, 170, 40);
    int c_white = Dev_NearestColour(255, 255, 255);
    int c_text = pOn ? c_white : Dev_NearestColour(130, 130, 130);
    int x;
    int y;

    for (y = 0; y < 15; y++) {
        for (x = 0; x < 17; x++) {
            char c = rows[y][x];

            if (c != '.') {
                Dev_FillBox(pCx - 17 * cell / 2 + x * cell, pCy - 15 * cell / 2 + y * cell, cell, cell,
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
                Dev_FillBox(pCx - pWidth * cell / 2 + x * cell, pCy - pHeight * cell / 2 + y * cell, cell, cell, pRows[y][x] == '#' ? pMain : pOther);
            }
        }
    }
}

// A screen, whole while vsync is on, torn in the middle while it is off
void Dev_DrawVsyncIcon(int pCx, int pCy, int pSize, int pOn) {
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

    DrawRows(pOn ? whole : torn, 17, 13, pCx, pCy, pSize, pOn ? Dev_NearestColour(255, 255, 255) : Dev_NearestColour(130, 130, 130), pOn ? Dev_NearestColour(60, 200, 60) : Dev_NearestColour(235, 30, 30));
}

// A steering wheel
void Dev_DrawDriveIcon(int pCx, int pCy, int pSize) {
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

    DrawRows(wheel, 13, 13, pCx, pCy, pSize, Dev_NearestColour(255, 255, 255), Dev_NearestColour(255, 170, 40));
}

// The letter of the bar at the right edge of the screen, and under it the levels there are, in the bar's colour
void Dev_DrawPowerIcon(int pCx, int pCy, int pSize, int pIndex) {
    static const char* const letters[3][7] = {
        { ".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#" },
        { "####.", "#...#", "#...#", "####.", "#....", "#....", "#...." },
        { ".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." },
    };
    static const int colours[3] = { 45, 99, 4 }; // as DoPSPowerupHeadups
    int cell = pSize / 17 > 0 ? pSize / 17 : 1;
    int i;

    DrawRows(letters[pIndex], 5, 7, pCx, pCy - 2 * cell, pSize * 3 / 2, Dev_NearestColour(255, 255, 255), 0);
    for (i = 0; i < 4; i++) {
        Dev_FillBox(pCx - 8 * cell + i * 4 * cell, pCy + 5 * cell, 3 * cell, 2 * cell, i < gProgram_state.current_car.power_up_levels[pIndex] ? colours[pIndex] : 0);
    }
}

void Dev_DrawBadge(int pCx, int pCy, int pRadius, int pThickness, int pFill, int pBorder) {
    int x;
    int y;

    for (y = -pRadius; y <= pRadius; y++) {
        for (x = -pRadius; x <= pRadius; x++) {
            int d2 = x * x + y * y;

            if (d2 <= pRadius * pRadius) {
                int inner = pRadius - pThickness;

                Dev_PutPixel(pCx + x, pCy + y, d2 > inner * inner ? pBorder : pFill);
            }
        }
    }
}
