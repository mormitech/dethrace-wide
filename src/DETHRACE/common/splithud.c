// dethrace-wide: the instruments of each player on a split screen

#include "splithud.h"
#include "displays.h"
#include "globvars.h"
#include "grafdata.h"
#include "graphics.h"
#include "pd/sys.h"
#include "split.h"

// dethrace-wide: the number of the picture of a character in the font, or -1. The original took what is in the memory behind the font for one that
// it doesn't have, and in a network game the text can be somebody else's.
int Letter(const tDR_font* pFont, unsigned char pCh) {
    int chr = pCh - pFont->offset;

#ifdef DETHRACE_FIX_BUGS
    if (chr < 0 || chr >= pFont->num_entries || chr >= COUNT_OF(pFont->width_table) || pFont->images == NULL
        || (chr + 1) * pFont->height > pFont->images->height || pFont->width_table[chr] > pFont->images->width) {
        return -1;
    }
#endif
    return chr;
}

#ifdef DETHRACE_FIX_BUGS

// The bars belong to the right edge, of the screen or of a player's view
int PowerBarsShift(void) {

    if (Split_On()) {
        return gBack_screen->width - gGraf_specs[gGraf_spec_index].total_width;
    }
    return gCurrent_graf_data->ps_dim_left > gGraf_specs[gGraf_spec_index].total_width / 2 ? gGraf_specs[gGraf_spec_index].phys_width - gGraf_specs[gGraf_spec_index].total_width : 0;
}

#endif

// How wide the screen is that the big messages cross
int FancyWidth(void) {
#ifdef DETHRACE_FIX_BUGS
    int width;
    int height;

    if (Split_On()) {
        Split_Size(&width, &height);
        return width;
    }
#endif
    return gBack_screen->width;
}

#ifdef DETHRACE_FIX_BUGS

// In a player's view: at its right edge, as large as there is room between the armour, power and offence bars and the line with the target
void DrawSplitDamage(tCar_spec* pPictures, tU32 pThe_time) {
    static br_pixelmap* whole;
    const br_pixelmap* image;
    const tDamage_unit* unit;
    int left = 10000;
    int top = 10000;
    int right = 0;
    int bottom = 0;
    int first = gCurrent_graf_data->offense_headup_y[0] + gCurrent_graf_data->ps_dim_height + 4;
    int text = gFonts[kFont_NEWHITE].height;
    int last = gBack_screen->height - text - text / 4 - 4;
    int width;
    int height;
    int step;
    int pitch;
    int x;
    int y;
    int i;

    // what it all covers, in its own coordinates
    if (pPictures->damage_background != NULL) {
        left = pPictures->damage_background_x;
        top = pPictures->damage_background_y;
        right = left + pPictures->damage_background->width;
        bottom = top + pPictures->damage_background->height;
    }
    for (i = 0; i < COUNT_OF(pPictures->damage_units); i++) {
        unit = &pPictures->damage_units[i];
        if (i != eDamage_driver) {
            x = pPictures->damage_x_offset + unit->x_coord;
            y = pPictures->damage_y_offset + unit->y_coord;
            left = MIN(left, x);
            top = MIN(top, y);
            right = MAX(right, x + unit->images->width);
            bottom = MAX(bottom, y + unit->images->height / 10);
        }
    }
    if (right <= left || bottom <= top || last <= first) {
        return;
    }
    if (whole == NULL || whole->width < right - left || whole->height < bottom - top) {
        if (whole != NULL) {
            BrPixelmapFree(whole);
        }
        whole = BrPixelmapAllocate(gBack_screen->type, (right - left + 3) & ~3, bottom - top, NULL, BR_PMAF_NORMAL);
    }
    BrPixelmapFill(whole, 0);
    if (pPictures->damage_background != NULL) {
        DRPixelmapRectangleMaskedCopy(whole, pPictures->damage_background_x - left, pPictures->damage_background_y - top, pPictures->damage_background,
            0, 0, pPictures->damage_background->width, pPictures->damage_background->height);
    }
    for (i = 0; i < COUNT_OF(pPictures->damage_units); i++) {
        if (i != eDamage_driver) {
            unit = &pPictures->damage_units[i];
            image = unit->images;
            step = 5 * gProgram_state.current_car.damage_units[i].damage_level / 100;
            pitch = (image->height / 2) / 5;
            DRPixelmapRectangleMaskedCopy(whole, pPictures->damage_x_offset + unit->x_coord - left, pPictures->damage_y_offset + unit->y_coord - top, (br_pixelmap*)image,
                0, pitch * (2 * step + ((pThe_time / unit->periods[step]) & 1)), image->width, pitch);
        }
    }
    height = MIN(last - first, bottom - top);
    width = (right - left) * height / (bottom - top);
    for (y = 0; y < height; y++) {
        const tU8* from = (const tU8*)whole->pixels + (2 * y + 1) * (bottom - top) / (2 * height) * whole->row_bytes;
        tU8* to = (tU8*)gBack_screen->pixels + (last - height + y) * gBack_screen->row_bytes + gBack_screen->width - 2 - width;

        for (x = 0; x < width; x++) {
            tU8 colour = from[(2 * x + 1) * (right - left) / (2 * width)];

            if (colour != 0) {
                to[x] = colour;
            }
        }
    }
}

// The nearest colour of the race's palette, remembered for every colour that was asked for
static tU8 MixedColour(int pRed, int pGreen, int pBlue) {
    static short known[32 * 32 * 32];
    static br_uint_32 palette[256];
    static int begun;
    int index = (pRed >> 3) << 10 | (pGreen >> 3) << 5 | pBlue >> 3;

    if (pRed < 0) { // a new picture begins
        if (!begun || memcmp(palette, gRender_palette->pixels, sizeof(palette)) != 0) {
            memcpy(palette, gRender_palette->pixels, sizeof(palette));
            memset(known, -1, sizeof(known));
            begun = 1;
        }
        return 0;
    }
    if (known[index] < 0) {
        known[index] = Split_NearestColour(pRed, pGreen, pBlue, gRender_palette);
    }
    return (tU8)known[index];
}

// A part of a picture, smaller. Every pixel is the mean of 16 places, so that thin lines stay; 0 is transparent
static void DrawSmaller(const br_pixelmap* pFrom, int pLeft, int pTop, int pWidth, int pHeight, int pX, int pY, int pNew_width, int pNew_height) {
    const br_uint_32* palette = gRender_palette->pixels;
    int x, y, i;

    MixedColour(-1, 0, 0);
    for (y = 0; y < pNew_height; y++) {
        for (x = 0; x < pNew_width; x++) {
            int red = 0, green = 0, blue = 0, count = 0;

            if (pX + x < 0 || pX + x >= gBack_screen->width || pY + y < 0 || pY + y >= gBack_screen->height) {
                continue;
            }
            for (i = 0; i < 16; i++) {
                int from_x = pLeft + (8 * x + 2 * (i & 3) + 1) * pWidth / (8 * pNew_width);
                int from_y = pTop + (8 * y + 2 * (i >> 2) + 1) * pHeight / (8 * pNew_height);
                tU8 colour = ((const tU8*)pFrom->pixels)[from_y * pFrom->row_bytes + from_x];

                if (colour != 0) {
                    red += palette[colour] >> 16 & 0xff;
                    green += palette[colour] >> 8 & 0xff;
                    blue += palette[colour] & 0xff;
                    count++;
                }
            }
            if (count >= 6) {
                ((tU8*)gBack_screen->pixels)[(pY + y) * gBack_screen->row_bytes + pX + x] = MixedColour(red / count, green / count, blue / count);
            }
        }
    }
}

// Revs, gear and speed in a player's view: those of the outside view, smaller, at the left edge above the line with the credits
void DoSplitInstruments(tU32 pThe_time) {
    static br_pixelmap* whole;
    const tCar_spec* car = &gSeat_cars[0]; // only this one was loaded with the pictures
    const tGraf_spec* spec = &gGraf_specs[gGraf_spec_index];
    br_pixelmap* screen = gBack_screen;
    int text = gFonts[kFont_NEWHITE].height;
    int last = screen->height - text - text / 4 - 4;
    int gear_height = gGraf_spec_index ? 28 : 16;
    int cockpit_on = gProgram_state.cockpit_on;
    int left, top, right, bottom;
    int width, height;
    int i;

    if (car->gears_image == NULL || car->speedo_image[0] == NULL) {
        return;
    }
    left = car->gear_x[0];
    top = car->gear_y[0];
    right = left + car->gears_image->width;
    bottom = top + gear_height;
    if (car->tacho_image[0] != NULL) {
        left = MIN(left, car->tacho_x[0]);
        top = MIN(top, car->tacho_y[0]);
        right = MAX(right, car->tacho_x[0] + car->tacho_image[0]->width);
        bottom = MAX(bottom, car->tacho_y[0] + car->tacho_image[0]->height);
    }
    left = MIN(left, car->speedo_x[0]);
    top = MIN(top, car->speedo_y[0]);
    if (car->speedo_radius_2[0] < 0) {
        right = MAX(right, car->speedo_x[0] + 2 * car->speedo_x_pitch[0] + car->speedo_image[0]->width);
        bottom = MAX(bottom, car->speedo_y[0] + car->speedo_y_pitch[0]);
    } else {
        right = MAX(right, car->speedo_x[0] + car->speedo_image[0]->width);
        bottom = MAX(bottom, car->speedo_y[0] + car->speedo_image[0]->height);
    }
    for (i = 0; i < car->dim_count[0]; i++) { // the dark plates behind the numbers
        if (car->dim_left[0][i] < right && car->dim_right[0][i] > left && car->dim_top[0][i] < bottom && car->dim_bottom[0][i] > top) {
            right = MAX(right, car->dim_right[0][i]);
            bottom = MAX(bottom, car->dim_bottom[0][i]);
        }
    }
    left = MAX(left, 0);
    top = MAX(top, 0);
    right = MIN(right, spec->total_width);
    bottom = MIN(bottom, spec->total_height);
    if (right <= left || bottom <= top) {
        return;
    }
    width = (right - left) * 7 / 10;
    height = (bottom - top) * 7 / 10;
    if (whole != NULL && (whole->width != spec->total_width || whole->height != spec->total_height)) {
        BrPixelmapFree(whole);
        whole = NULL;
    }
    if (whole == NULL) {
        whole = BrPixelmapAllocate(screen->type, spec->total_width, spec->total_height, NULL, BR_PMAF_NORMAL);
    }
    BrPixelmapRectangleFill(whole, left, top, right - left, bottom - top, 0);
    gBack_screen = whole;
    gInstruments_of = car;
    gProgram_state.cockpit_on = 0;
    DoInstruments(pThe_time);
    gProgram_state.cockpit_on = cockpit_on;
    gInstruments_of = NULL;
    gBack_screen = screen;
    for (i = 0; i < car->dim_count[0]; i++) {
        if (car->dim_left[0][i] >= left && car->dim_right[0][i] <= right && car->dim_top[0][i] >= top && car->dim_bottom[0][i] <= bottom) {
            DimRectangle(screen, 2 + (car->dim_left[0][i] - left) * 7 / 10, last - height + (car->dim_top[0][i] - top) * 7 / 10,
                2 + (car->dim_right[0][i] - left) * 7 / 10, last - height + (car->dim_bottom[0][i] - top) * 7 / 10, 0);
        }
    }
    DrawSmaller(whole, left, top, right - left, bottom - top, 2, last - height, width, height);
}

#endif
