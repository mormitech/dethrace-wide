#include "displays.h"
#include "brender.h"
#include "constants.h"
#include "controls.h"
#include "depth.h"
#include "errors.h"
#include "flicplay.h"
#include "globvars.h"
#include "globvrbm.h"
#include "globvrkm.h"
#include "globvrpb.h"
#include "grafdata.h"
#include "graphics.h"
#ifdef DETHRACE_PLATFORM_LAB
#include "harness/lab.h"
#endif
#include "harness/trace.h"
#include "netgame.h"
#include "pd/sys.h"
#include "seat.h"
#include "split.h"
#include "utility.h"
#include <stdlib.h>

// GLOBAL: CARM95 0x00521678
SEAT_VAR int gLast_fancy_index = -1;

// GLOBAL: CARM95 0x0052167c
SEAT_VAR int gLast_credit_headup__displays = -1; // suffix added to avoid duplicate symbol

// GLOBAL: CARM95 0x00521680
SEAT_VAR int gLast_time_credit_headup = -1;

// GLOBAL: CARM95 0x00521684
tDR_font* gCached_font;

// GLOBAL: CARM95 0x00541598
br_font* gBR_fonts[4];

// GLOBAL: CARM95 0x00541160
SEAT_VAR tQueued_headup gQueued_headups[4];

// GLOBAL: CARM95 0x00544e30
SEAT_VAR int gOld_times[10];

// GLOBAL: CARM95 0x00541590
SEAT_VAR int gLast_fancy_headup;

// GLOBAL: CARM95 0x00541594
SEAT_VAR tU32 gLast_time_earn_time;

// GLOBAL: CARM95 0x005415a8
SEAT_VAR tU32 gLast_centre_headup;

// GLOBAL: CARM95 0x005415ac
SEAT_VAR tU32 gLast_fancy_time;

// GLOBAL: CARM95 0x00541158
SEAT_VAR int gQueued_headup_count;

// GLOBAL: CARM95 0x0054114c
SEAT_VAR tU32 gLast_earn_time;

// GLOBAL: CARM95 0x00541154
SEAT_VAR tU32 gLast_time_credit_amount;

// GLOBAL: CARM95 0x00541150
SEAT_VAR int gLast_credit_amount;

// GLOBAL: CARM95 0x0053fdd8
SEAT_VAR tHeadup gHeadups[15];

// GLOBAL: CARM95 0x00544e60
SEAT_VAR int gLaps_headup;

// GLOBAL: CARM95 0x00544e68
SEAT_VAR int gCar_kill_count_headup;

// GLOBAL: CARM95 0x00544e5c
SEAT_VAR int gTimer_headup;

// GLOBAL: CARM95 0x00544e6c
SEAT_VAR int gTime_awarded_headup;

// GLOBAL: CARM95 0x00544e64
SEAT_VAR int gPed_kill_count_headup;

// GLOBAL: CARM95 0x00544eec
int gDim_amount;

// GLOBAL: CARM95 0x00544e70
// gHeadup_images

#ifdef DETHRACE_FIX_BUGS
br_pixelmap* gHeadup_images[32]; // Modified by DethRace for the demo
#else
br_pixelmap* gHeadup_images[31];
#endif

// GLOBAL: CARM95 0x00544e58
SEAT_VAR int gNet_cash_headup;

// GLOBAL: CARM95 0x00544e1c
SEAT_VAR int gNet_ped_headup;

SEAT_VAR int gCredits_lost_headup;

// GLOBAL: CARM95 0x00544e20
SEAT_VAR int gCredits_won_headup;

// IDA: void __usercall GetTimerString(char *pStr@<EAX>, int pFudge_colon@<EDX>)
// FUNCTION: CARM95 0x004c4030
void GetTimerString(char* pStr, int pFudge_colon) {

    TimerString(gTimer, pStr, pFudge_colon, 0);
}

// IDA: void __cdecl InitHeadups()
// FUNCTION: CARM95 0x004c4053
void InitHeadups(void) {
    int i;

    for (i = 0; i < 15; i++) {
        gHeadups[i].type = eHeadup_unused;
    }
    gBR_fonts[0] = BrFontProp4x6;
    gBR_fonts[1] = BrFontProp7x9;
    gBR_fonts[2] = gFont_7;
    gBR_fonts[3] = gHeadup_font;
}

// IDA: void __usercall ClearHeadup(int pIndex@<EAX>)
// FUNCTION: CARM95 0x004c40c1
void ClearHeadup(int pIndex) {

    gHeadups[pIndex].type = eHeadup_unused;
}

// IDA: void __usercall ClearHeadupSlot(int pSlot_index@<EAX>)
// FUNCTION: CARM95 0x004c40e6
void ClearHeadupSlot(int pSlot_index) {
    int i;
    tHeadup* the_headup;

    the_headup = gHeadups;
    for (i = 0; i < COUNT_OF(gHeadups); i++, the_headup++) {
        if (the_headup->type != eHeadup_unused && the_headup->slot_index == pSlot_index) {
            ClearHeadup(i);
            return;
        }
    }
}

// IDA: void __cdecl ClearHeadups()
// FUNCTION: CARM95 0x004c414c
void ClearHeadups(void) {
    int i;

    for (i = 0; i < COUNT_OF(gHeadups); i++) {
        if (gHeadups[i].type) {
            ClearHeadup(i);
        }
    }
    gLast_fancy_index = -1;
    gLast_credit_headup__displays = -1;
    gLast_time_credit_headup = -1;
    gLast_earn_time = 0;
    gLast_fancy_time = 0;
    gLast_time_earn_time = 0;
    for (i = 0; i < COUNT_OF(gOld_times); i++) {
        gOld_times[i] = 0;
    }
    gQueued_headup_count = 0;
    gLast_centre_headup = 0;
}

// IDA: int __usercall HeadupActive@<EAX>(int pIndex@<EAX>)
// FUNCTION: CARM95 0x004c421d
int HeadupActive(int pIndex) {

    return gHeadups[pIndex].type != eHeadup_unused;
}

// dethrace-wide: the number of the picture of a character in the font, or -1. The original took what is in the memory behind the font for one that
// it doesn't have, and in a network game the text can be somebody else's.
static int Letter(const tDR_font* pFont, unsigned char pCh) {
    int chr = pCh - pFont->offset;

#ifdef DETHRACE_FIX_BUGS
    if (chr < 0 || chr >= pFont->num_entries || chr >= COUNT_OF(pFont->width_table) || pFont->images == NULL
        || (chr + 1) * pFont->height > pFont->images->height || pFont->width_table[chr] > pFont->images->width) {
        return -1;
    }
#endif
    return chr;
}

// IDA: void __usercall DRPixelmapText(br_pixelmap *pPixelmap@<EAX>, int pX@<EDX>, int pY@<EBX>, tDR_font *pFont@<ECX>, char *pText, int pRight_edge)
// FUNCTION: CARM95 0x004c4256
void DRPixelmapText(br_pixelmap* pPixelmap, int pX, int pY, tDR_font* pFont, char* pText, int pRight_edge) {
    int i;
    int x;
    int len;
    int chr;
    int ch_width;
    unsigned char* ch;

    x = pX;
    len = strlen(pText);
    if (pX < 0 || pPixelmap->width < pRight_edge || pY < 0 || (pY + pFont->height) > pPixelmap->height) {
        for (i = 0, ch = (unsigned char*)pText; i < len; i++, ch++) {
            chr = Letter(pFont, *ch);
            if (chr < 0) {
                continue;
            }
            ch_width = pFont->width_table[chr];
            DRPixelmapRectangleMaskedCopy(
                gBack_screen,
                x,
                pY,
                pFont->images,
                0,
                pFont->height * chr,
                ch_width,
                pFont->height);

            x += ch_width + pFont->spacing;
        }
    } else {
        for (i = 0, ch = (unsigned char*)pText; i < len; i++, ch++) {
            chr = Letter(pFont, *ch);
            if (chr < 0) {
                continue;
            }
            ch_width = pFont->width_table[chr];
            DRPixelmapRectangleOnscreenCopy(
                gBack_screen,
                x,
                pY,
                pFont->images,
                0,
                pFont->height * chr,
                ch_width,
                pFont->height);

            x += ch_width + pFont->spacing;
        }
    }
}

// IDA: void __usercall DRPixelmapCleverText2(br_pixelmap *pPixelmap@<EAX>, int pX@<EDX>, int pY@<EBX>, tDR_font *pFont@<ECX>, signed char *pText, int pRight_edge)
// FUNCTION: CARM95 0x004c43cf
void DRPixelmapCleverText2(br_pixelmap* pPixelmap, int pX, int pY, tDR_font* pFont, char* pText, int pRight_edge) {
    int i;
    int x;
    int len;
    int chr;
    int ch_width;
    unsigned char* ch;
    tDR_font* new_font;

    x = pX;
    len = strlen(pText);
    if (pX < 0 || pPixelmap->width < pRight_edge || pY < 0 || pY + pFont->height > pPixelmap->height) {
        i = 0;
        ch = (unsigned char*)pText;
        for (; i < len; i++, ch++) {
            if (*ch >= 224) {
#ifdef DETHRACE_FIX_BUGS
                // Fixes -Warray-bounds warning (array index 256 is past the end of the array 'tDR_font[21]')
                new_font = &gFonts[256 - *ch];
#else
                new_font = &gFonts[256] - *ch;
#endif
                pY -= (new_font->height - pFont->height) / 2;
                pFont = new_font;
            } else {
                chr = Letter(pFont, *ch);
                if (chr < 0) {
                    continue;
                }
                ch_width = pFont->width_table[chr];
                DRPixelmapRectangleMaskedCopy(
                    gBack_screen,
                    x,
                    pY,
                    pFont->images,
                    0,
                    chr * pFont->height,
                    ch_width,
                    pFont->height);
                x += ch_width + pFont->spacing;
            }
        }
    } else {
        i = 0;
        ch = (unsigned char*)pText;
        for (; i < len; i++, ch++) {
            if (*ch >= 224) {
#ifdef DETHRACE_FIX_BUGS
                // Fixes -Warray-bounds warning (array index 256 is past the end of the array 'tDR_font[21]')
                new_font = &gFonts[256 - *ch];
#else
                new_font = &gFonts[256] - *ch;
#endif
                pY -= (new_font->height - pFont->height) / 2;
                pFont = new_font;
            } else {
                chr = Letter(pFont, *ch);
                if (chr < 0) {
                    continue;
                }
                ch_width = pFont->width_table[chr];
                DRPixelmapRectangleOnscreenCopy(
                    gBack_screen,
                    x,
                    pY,
                    pFont->images,
                    0,
                    chr * pFont->height,
                    ch_width,
                    pFont->height);
                x += ch_width + pFont->spacing;
            }
        }
    }
}

#ifdef DETHRACE_3DFX_PATCH
// IDA: void __usercall DeviouslyDimRectangle(br_pixelmap *pPixelmap@<EAX>, int pLeft@<EDX>, int pTop@<EBX>, int pRight@<ECX>, int pBottom, int pKnock_out_corners)
void DeviouslyDimRectangle(br_pixelmap* pPixelmap, int pLeft, int pTop, int pRight, int pBottom, int pKnock_out_corners) {

    if (pPixelmap != gBack_screen) {
        FatalError(kFatalError_CanOnlyDimRectanglesOfgBack_screen);
    }

    gDim_model->vertices[1].p.v[0] = pLeft;
    gDim_model->vertices[0].p.v[0] = pLeft;
    gDim_model->vertices[3].p.v[0] = pRight;
    gDim_model->vertices[2].p.v[0] = pRight;
    gDim_model->vertices[3].p.v[1] = -pTop;
    gDim_model->vertices[0].p.v[1] = -pTop;
    gDim_model->vertices[2].p.v[1] = -pBottom;
    gDim_model->vertices[1].p.v[1] = -pBottom;
    BrModelUpdate(gDim_model, BR_MODU_VERTEX_POSITIONS);
    gDim_actor->render_style = BR_RSTYLE_FACES;
    PDUnlockRealBackScreen(1);
    BrZbSceneRender(g2d_camera, g2d_camera, gBack_screen, gDepth_buffer);
    PDLockRealBackScreen(1);
    gDim_actor->render_style = BR_RSTYLE_NONE;
}
#endif

// IDA: void __cdecl DimRectangle(br_pixelmap *pPixelmap, int pLeft, int pTop, int pRight, int pBottom, int pKnock_out_corners)
// FUNCTION: CARM95 0x004c4604
void DimRectangle(br_pixelmap* pPixelmap, int pLeft, int pTop, int pRight, int pBottom, int pKnock_out_corners) {
    tU8* ptr;
    tU8* depth_table_ptr;
    tU8* right_ptr;
    int x;
    int y;
    int line_skip;
    int width;

#ifdef DETHRACE_3DFX_PATCH
    if (gDevious_2d) {
        DeviouslyDimRectangle(pPixelmap, pLeft, pTop, pRight, pBottom, pKnock_out_corners);
        return;
    }
#endif

#ifdef DETHRACE_FIX_BUGS
    // the view of a player with a split screen can be smaller than what the message was made for
    pLeft = MAX(pLeft, 0);
    pTop = MAX(pTop, 0);
    pRight = MIN(pRight, pPixelmap->width);
    pBottom = MIN(pBottom, pPixelmap->height);
    if (pRight - pLeft < 3 || pBottom - pTop < 3) {
        return;
    }
#endif
    ptr = (tU8*)pPixelmap->pixels + pLeft + pPixelmap->row_bytes * pTop;
    line_skip = pPixelmap->row_bytes - pRight + pLeft;
    depth_table_ptr = (tU8*)gDepth_shade_table->pixels + gDepth_shade_table->row_bytes * gDim_amount;
    width = pRight - pLeft;

    if (pKnock_out_corners) {
        ptr++;
        for (right_ptr = ptr + width - 2; ptr < right_ptr; ptr++) {
            *ptr = depth_table_ptr[*ptr];
        }
        ptr += line_skip + 1;
        for (y = pTop + 1; y < (pBottom - 1); y++) {
            for (right_ptr = ptr + width; ptr < right_ptr; ptr++) {
                *ptr = depth_table_ptr[*ptr];
            }
            ptr += line_skip;
        }
        ptr++;
        for (right_ptr = ptr + width - 2; ptr < right_ptr; ptr++) {
            *ptr = depth_table_ptr[*ptr];
        }
    } else {
        for (y = pTop; y < pBottom; y++) {
            for (right_ptr = ptr + width; ptr < right_ptr; ptr++) {
                *ptr = depth_table_ptr[*ptr];
            }
            ptr += line_skip;
        }
    }
}

// IDA: void __cdecl DimAFewBits()
// FUNCTION: CARM95 0x004c479c
void DimAFewBits(void) {
    int i;
    int cockpit_index = gProgram_state.cockpit_on && gProgram_state.cockpit_image_index >= 0 ? 1 : 0;

    for (i = 0; i < gProgram_state.current_car.dim_count[cockpit_index]; i++) {
        int left = gProgram_state.current_car.dim_left[cockpit_index][i];
        int right = gProgram_state.current_car.dim_right[cockpit_index][i];
#ifdef DETHRACE_FIX_BUGS
        {
            int ws_offset = gGraf_specs[gGraf_spec_index].phys_width - gGraf_specs[gGraf_spec_index].total_width;
            if (ws_offset > 0 && left > gGraf_specs[gGraf_spec_index].total_width / 2) {
                left += ws_offset;
                right += ws_offset;
            }
        }
#endif
        DimRectangle(
            gBack_screen,
            left,
            gProgram_state.current_car.dim_top[cockpit_index][i],
            right,
            gProgram_state.current_car.dim_bottom[cockpit_index][i],
            1);
    }
}

// IDA: void __cdecl KillOldestQueuedHeadup()
// FUNCTION: CARM95 0x004c524c
void KillOldestQueuedHeadup(void) {

    gQueued_headup_count--;
#ifdef DETHRACE_FIX_BUGS
    memmove(&gQueued_headups[0], &gQueued_headups[1], gQueued_headup_count * sizeof(tQueued_headup));
#else
    memcpy(&gQueued_headups[0], &gQueued_headups[1], gQueued_headup_count * sizeof(tQueued_headup));
#endif
}

#ifdef DETHRACE_FIX_BUGS
// The bars belong to the right edge, of the screen or of a player's view
static int PowerBarsShift(void) {

    if (Split_On()) {
        return gBack_screen->width - gGraf_specs[gGraf_spec_index].total_width;
    }
    return gCurrent_graf_data->ps_dim_left > gGraf_specs[gGraf_spec_index].total_width / 2 ? gGraf_specs[gGraf_spec_index].phys_width - gGraf_specs[gGraf_spec_index].total_width : 0;
}
#endif

// IDA: void __usercall DubreyBar(int pX_index@<EAX>, int pY@<EDX>, int pColour@<EBX>)
// FUNCTION: CARM95 0x004c5438
void DubreyBar(int pX_index, int pY, int pColour) {
    int x;

    x = gCurrent_graf_data->ps_bar_left - gCurrent_graf_data->ps_x_pitch * pX_index;
#ifdef DETHRACE_FIX_BUGS
    x += PowerBarsShift();
#endif
    BrPixelmapLine(gBack_screen, x, pY, x, gCurrent_graf_data->ps_bar_height + pY, pColour);
}

// IDA: void __usercall DoPSPowerHeadup(int pY@<EAX>, int pLevel@<EDX>, char *pName@<EBX>, int pBar_colour@<ECX>)
// FUNCTION: CARM95 0x004c530b
void DoPSPowerHeadup(int pY, int pLevel, char* pName, int pBar_colour) {
    char s[16];
    int i;

#ifdef DETHRACE_3DFX_PATCH
    if (gBack_screen->type == BR_PMT_RGB_565) {
        pBar_colour = PaletteEntry16Bit(gRender_palette, pBar_colour);
    }
#endif

#ifdef DETHRACE_FIX_BUGS
    {
        int ps_ws_x = PowerBarsShift();
        DimRectangle(gBack_screen, gCurrent_graf_data->ps_dim_left + ps_ws_x, pY, gCurrent_graf_data->ps_dim_right + ps_ws_x, gCurrent_graf_data->ps_dim_height + pY, 1);
        TransDRPixelmapText(gBack_screen, gCurrent_graf_data->ps_name_left + ps_ws_x, gCurrent_graf_data->ps_name_top_border + pY, gFonts + 6, pName, gBack_screen->width);
    }
#else
    DimRectangle(gBack_screen, gCurrent_graf_data->ps_dim_left, pY, gCurrent_graf_data->ps_dim_right, gCurrent_graf_data->ps_dim_height + pY, 1);
    TransDRPixelmapText(gBack_screen, gCurrent_graf_data->ps_name_left, gCurrent_graf_data->ps_name_top_border + pY, gFonts + 6, pName, gBack_screen->width);
#endif

    pLevel = gCurrent_graf_data->ps_bars_per_level * pLevel;
    pY += gCurrent_graf_data->ps_bar_top_border;
    for (i = (6 - gCurrent_graf_data->ps_bars_per_level) * gCurrent_graf_data->ps_bars_per_level + 1; i > pLevel + 1; i--) {
        DubreyBar(i, pY, 0);
    }
    for (i = pLevel + 1; i >= 0; i--) {
        DubreyBar(i, pY, pBar_colour);
    }
}

// IDA: void __cdecl DoPSPowerupHeadups()
// FUNCTION: CARM95 0x004c5288
void DoPSPowerupHeadups(void) {

    DoPSPowerHeadup(gCurrent_graf_data->armour_headup_y[gProgram_state.cockpit_on], gProgram_state.current_car.power_up_levels[0], "A", 45);
    DoPSPowerHeadup(gCurrent_graf_data->power_headup_y[gProgram_state.cockpit_on], gProgram_state.current_car.power_up_levels[1], "P", 99);
    DoPSPowerHeadup(gCurrent_graf_data->offense_headup_y[gProgram_state.cockpit_on], gProgram_state.current_car.power_up_levels[2], "O", 4);
}

#ifdef DETHRACE_FIX_BUGS
// dethrace-wide: messages come, move and go here, once per frame. DoHeadups only draws them.
void UpdateHeadups(tU32 pThe_time) {
    // half a pixel per ms: keep the half that is left, or the big messages come in slower the shorter the frames are
    SEAT_VAR static tU32 fancy_rest;
    int fancy_step;
    int i;
    tHeadup* the_headup;

    fancy_rest += 500 * gFrame_period;
    fancy_step = fancy_rest / 1000;
    fancy_rest %= 1000;

    if (gQueued_headup_count && PDGetTotalTime() - gLast_centre_headup >= 1000) {
        NewTextHeadupSlot(eHeadupSlot_misc, gQueued_headups[0].flash_rate,
            gQueued_headups[0].lifetime,
            gQueued_headups[0].font_index,
            gQueued_headups[0].text);
        KillOldestQueuedHeadup();
    }
    for (i = 0, the_headup = gHeadups; i < COUNT_OF(gHeadups); i++, the_headup++) {
        if (the_headup->type == eHeadup_unused || (gProgram_state.which_view != eView_forward && the_headup->cockpit_anchored)) {
            continue;
        }
        if (the_headup->type != eHeadup_fancy) {
            if (the_headup->end_time != 0 && the_headup->end_time <= pThe_time
                && (the_headup->type == eHeadup_image || the_headup->data.text_info.text[0] != '\0')) {
                ClearHeadup(i);
            }
            continue;
        }
        switch (the_headup->data.fancy_info.fancy_stage) {
        case eFancy_stage_incoming:
            the_headup->data.fancy_info.offset -= fancy_step;
            if (the_headup->data.fancy_info.offset <= the_headup->data.fancy_info.shear_amount) {
                the_headup->data.fancy_info.offset = the_headup->data.fancy_info.shear_amount;
                the_headup->data.fancy_info.fancy_stage = eFancy_stage_halting;
                the_headup->data.fancy_info.start_time = pThe_time;
            }
            break;
        case eFancy_stage_halting:
            if (pThe_time - the_headup->data.fancy_info.start_time > 150) {
                the_headup->data.fancy_info.fancy_stage = eFancy_stage_waiting;
                the_headup->data.fancy_info.start_time = pThe_time;
            }
            break;
        case eFancy_stage_waiting:
            if (pThe_time - the_headup->data.fancy_info.start_time > 1000) {
                the_headup->data.fancy_info.fancy_stage = eFancy_stage_readying;
                the_headup->data.fancy_info.start_time = pThe_time;
            }
            break;
        case eFancy_stage_readying:
            if (pThe_time - the_headup->data.fancy_info.start_time > 100) {
                the_headup->data.fancy_info.fancy_stage = eFancy_stage_leaving;
                the_headup->data.fancy_info.start_time = pThe_time;
                the_headup->data.fancy_info.offset = 0;
            }
            break;
        case eFancy_stage_leaving:
            the_headup->data.fancy_info.offset -= fancy_step;
            if (the_headup->data.fancy_info.offset <= the_headup->data.fancy_info.end_offset) {
                ClearHeadup(i);
            }
            break;
        }
    }
}
#endif

// IDA: void __usercall DoHeadups(tU32 pThe_time@<EAX>)
// FUNCTION: CARM95 0x004c4906
void DoHeadups(tU32 pThe_time) {
    int i;
    int x_offset;
    int y_offset;
    tHeadup* the_headup;
    int time_factor;
#ifndef DETHRACE_FIX_BUGS
    int fancy_step;

    fancy_step = 500 * gFrame_period / 1000;
#endif

    the_headup = &gHeadups[0];
    x_offset = 0;
    y_offset = 0;

#ifdef DETHRACE_FIX_BUGS
    if (Split_On()) {
        Split_DrawScores();
    } else
#endif
    if (gNet_mode) {
        DoNetScores();
    }
#ifndef DETHRACE_FIX_BUGS
    if (gQueued_headup_count && PDGetTotalTime() - gLast_centre_headup >= 1000) {
        NewTextHeadupSlot(eHeadupSlot_misc, gQueued_headups[0].flash_rate,
            gQueued_headups[0].lifetime,
            gQueued_headups[0].font_index,
            gQueued_headups[0].text);
        KillOldestQueuedHeadup();
    }
#endif

    for (i = 0; i < COUNT_OF(gHeadups); i++, the_headup++) {
        if (the_headup->type != eHeadup_unused
            && (gProgram_state.which_view == eView_forward || !the_headup->cockpit_anchored)
            && (the_headup->type == eHeadup_image
                || the_headup->type == eHeadup_fancy
                || (the_headup->type == eHeadup_text && the_headup->data.text_info.text[0] != '\0')
                || ((the_headup->type == eHeadup_coloured_text || the_headup->type == eHeadup_box_text)
                    && the_headup->data.text_info.text[0] != '\0'))) {
#ifndef DETHRACE_FIX_BUGS
            if (the_headup->type != eHeadup_fancy && the_headup->end_time != 0 && the_headup->end_time <= pThe_time) {
                ClearHeadup(i);
            } else
#endif
            {
                if (the_headup->dimmed_background) {
                    DimRectangle(
                        gBack_screen,
                        the_headup->dim_left,
                        the_headup->dim_top,
                        the_headup->dim_right,
                        the_headup->dim_bottom,
                        1);
                }
                if (the_headup->flash_period == 0
                    || Flash(the_headup->flash_period, &the_headup->last_flash, &the_headup->flash_state)) {
                    switch (the_headup->type) {
                    case eHeadup_text:
                        TransBrPixelmapText(
                            gBack_screen,
                            DR_FF(the_headup->x + (the_headup->cockpit_anchored ? gScreen_wobble_x : 0)) + x_offset,
                            the_headup->y + y_offset + (the_headup->cockpit_anchored ? gScreen_wobble_y : 0),
                            the_headup->data.text_info.colour,
                            the_headup->data.text_info.font,
                            the_headup->data.text_info.text);
                        break;
                    case eHeadup_coloured_text:
                        if (the_headup->clever) {
                            TransDRPixelmapCleverText(
                                gBack_screen,
                                DR_FF(the_headup->x + (the_headup->cockpit_anchored ? gScreen_wobble_x : 0)) + x_offset,
                                the_headup->y + y_offset + (the_headup->cockpit_anchored ? gScreen_wobble_y : 0),
                                the_headup->data.coloured_text_info.coloured_font,
                                the_headup->data.coloured_text_info.text,
                                the_headup->right_edge);
                        } else {
                            TransDRPixelmapText(
                                gBack_screen,
                                DR_FF(the_headup->x + (the_headup->cockpit_anchored ? gScreen_wobble_x : 0)) + x_offset,
                                the_headup->y + y_offset + (the_headup->cockpit_anchored ? gScreen_wobble_y : 0),
                                the_headup->data.coloured_text_info.coloured_font,
                                the_headup->data.coloured_text_info.text,
                                the_headup->right_edge);
                        }
                        break;
                    case eHeadup_box_text:
                        OoerrIveGotTextInMeBoxMissus(
                            the_headup->data.coloured_text_info.coloured_font - gFonts,
                            the_headup->data.coloured_text_info.text,
                            gBack_screen,
                            gBack_screen->width / 10,
                            the_headup->y + y_offset + (the_headup->cockpit_anchored ? gScreen_wobble_y : 0),
                            9 * gBack_screen->width / 10,
                            the_headup->y + y_offset + (the_headup->cockpit_anchored ? gScreen_wobble_y : 0) + 60,
                            1);
                        break;
                    case eHeadup_image:
                        DRPixelmapRectangleMaskedCopy(
                            gBack_screen,
                            DR_FF(the_headup->x + (the_headup->cockpit_anchored ? gScreen_wobble_x : 0)) + x_offset,
                            the_headup->y + y_offset + (the_headup->cockpit_anchored ? gScreen_wobble_y : 0),
                            the_headup->data.image_info.image,
                            0,
                            0,
                            the_headup->data.image_info.image->width,
                            the_headup->data.image_info.image->height);
                        break;

                    case eHeadup_fancy:
                        switch (the_headup->data.fancy_info.fancy_stage) {
                        case eFancy_stage_incoming:
#ifndef DETHRACE_FIX_BUGS
                            the_headup->data.fancy_info.offset -= fancy_step;
                            if (the_headup->data.fancy_info.offset <= the_headup->data.fancy_info.shear_amount) {
                                the_headup->data.fancy_info.offset = the_headup->data.fancy_info.shear_amount;
                                the_headup->data.fancy_info.fancy_stage = eFancy_stage_halting;
                                the_headup->data.fancy_info.start_time = GetTotalTime();
                            }
#endif
                            DRPixelmapRectangleShearedCopy(
                                gBack_screen,
                                the_headup->x + the_headup->data.fancy_info.offset + x_offset,
                                the_headup->y + y_offset,
                                the_headup->data.fancy_info.image,
                                0,
                                0,
                                the_headup->data.fancy_info.image->width & 0xffff,
                                the_headup->data.fancy_info.image->height & 0xffff,
                                -BrIntToFixed(1));
                            break;
                        case eFancy_stage_halting:
                            time_factor = 1000 * (pThe_time - the_headup->data.fancy_info.start_time) / 100;
                            if ((time_factor <= 1000)) {
#if DETHRACE_FIX_BUGS
                                time_factor = MAX(time_factor, 0);
#endif
                                DRPixelmapRectangleShearedCopy(
                                    gBack_screen,
                                    the_headup->x - (DR_FF(time_factor) - 500) * the_headup->data.fancy_info.shear_amount / 500 + x_offset,
                                    the_headup->y + y_offset,
                                    the_headup->data.image_info.image,
                                    0,
                                    0,
                                    the_headup->data.image_info.image->width & 0xffff,
                                    the_headup->data.image_info.image->height & 0xffff,
                                    BrIntToFixed((DR_FF(time_factor) - 500) * the_headup->data.fancy_info.shear_amount / 500)
                                        / the_headup->data.image_info.image->height);
                            } else {
                                if (time_factor > 1500) {
                                    time_factor = 1500;
#ifndef DETHRACE_FIX_BUGS
                                    the_headup->data.fancy_info.fancy_stage = eFancy_stage_waiting;
                                    the_headup->data.fancy_info.start_time = GetTotalTime();
#endif
                                }
                                DRPixelmapRectangleShearedCopy(
                                    gBack_screen,
                                    the_headup->x - (1500 - time_factor) * the_headup->data.fancy_info.shear_amount / 500 + x_offset,
                                    the_headup->y + y_offset,
                                    the_headup->data.image_info.image,
                                    0,
                                    0,
                                    the_headup->data.image_info.image->width & 0xffff,
                                    the_headup->data.image_info.image->height & 0xffff,
                                    BrIntToFixed((1500 - time_factor) * the_headup->data.fancy_info.shear_amount / 500)
                                        / the_headup->data.image_info.image->height);
                            }
                            break;
                        case eFancy_stage_waiting:
#ifndef DETHRACE_FIX_BUGS
                            if (pThe_time - the_headup->data.fancy_info.start_time > 1000) {
                                the_headup->data.fancy_info.fancy_stage = eFancy_stage_readying;
                                the_headup->data.fancy_info.start_time = GetTotalTime();
                            }
#endif
                            DRPixelmapRectangleMaskedCopy(
                                gBack_screen,
                                the_headup->x + x_offset,
                                the_headup->y + y_offset,
                                the_headup->data.image_info.image,
                                0,
                                0,
                                the_headup->data.image_info.image->width,
                                the_headup->data.image_info.image->height);
                            break;
                        case eFancy_stage_readying:
                            time_factor = 1000 * (pThe_time - the_headup->data.fancy_info.start_time) / 100;
                            if (time_factor > 1000) {
                                time_factor = 1000;
#ifndef DETHRACE_FIX_BUGS
                                the_headup->data.fancy_info.fancy_stage = eFancy_stage_leaving;
                                the_headup->data.fancy_info.start_time = GetTotalTime();
                                the_headup->data.fancy_info.offset = 0;
#endif
                            }
                            DRPixelmapRectangleShearedCopy(
                                gBack_screen,
                                the_headup->x + x_offset,
                                the_headup->y + y_offset,
                                the_headup->data.image_info.image,
                                0,
                                0,
                                the_headup->data.image_info.image->width & 0xffff,
                                the_headup->data.image_info.image->height & 0xffff,
                                -BrIntToFixed(time_factor * the_headup->data.fancy_info.shear_amount / 1000)
                                    / the_headup->data.image_info.image->height);
                            break;
                        case eFancy_stage_leaving:
#ifndef DETHRACE_FIX_BUGS
                            the_headup->data.fancy_info.offset -= fancy_step;
                            if (the_headup->data.fancy_info.offset <= the_headup->data.fancy_info.end_offset) {
                                ClearHeadup(i);
                            } else
#endif
                            {
                                DRPixelmapRectangleShearedCopy(
                                    gBack_screen,
                                    the_headup->data.fancy_info.offset + the_headup->x + x_offset,
                                    the_headup->y + y_offset,
                                    the_headup->data.image_info.image,
                                    0,
                                    0,
                                    the_headup->data.image_info.image->width & 0xffff,
                                    the_headup->data.image_info.image->height & 0xffff,
                                    -BrIntToFixed(1));
                            }
                            break;
                        }
                        break;

                        DETHRACE_DEFAULT_BREAK;
                    }
                }
            }
        }
    }
    DoPSPowerupHeadups();
}

// IDA: int __usercall FindAHeadupHoleWoofBarkSoundsABitRude@<EAX>(int pSlot_index@<EAX>)
// FUNCTION: CARM95 0x004c5493
int FindAHeadupHoleWoofBarkSoundsABitRude(int pSlot_index) {
    int i;
    int empty_one;
    tHeadup* the_headup;

    the_headup = gHeadups;
    empty_one = -1;
    for (i = 0; i < COUNT_OF(gHeadups); i++, the_headup++) {
        if (pSlot_index >= 0 && the_headup->slot_index == pSlot_index) {
            return i;
        } else if (the_headup->type == eHeadup_unused) {
            empty_one = i;
        }
    }
    return empty_one;
}

// IDA: int __usercall DRTextWidth@<EAX>(tDR_font *pFont@<EAX>, char *pText@<EDX>)
// FUNCTION: CARM95 0x004c5514
int DRTextWidth(tDR_font* pFont, char* pText) {
    int i;
    int len;
    int result;
    char* c;

    result = 0;
    len = strlen(pText);

    for (i = 0, c = pText; i < len; i++, c++) {
        int chr = Letter(pFont, (unsigned char)*c);

        result += chr >= 0 ? pFont->width_table[chr] : 0;
    }
    return result + pFont->spacing * (len - 1);
}

// IDA: int __usercall DRTextCleverWidth@<EAX>(tDR_font *pFont@<EAX>, signed char *pText@<EDX>)
// FUNCTION: CARM95 0x004c5591
int DRTextCleverWidth(tDR_font* pFont, signed char* pText) {
    int i;
    int len;
    int result;
    unsigned char* c;

    result = 0;
    len = strlen((char*)pText);

    for (i = 0, c = (unsigned char*)pText; i < len; i++, c++) {
        if (*c >= 224) {
#ifdef DETHRACE_FIX_BUGS
            // Fixes -Warray-bounds warning (array index 256 is past the end of the array 'tDR_font[21]')
            pFont = &gFonts[256 - *c];
#else
            pFont = &gFonts[256] - *c;
#endif
        } else {
            int chr = Letter(pFont, *c);

            result += (chr >= 0 ? pFont->width_table[chr] : 0) + (i < (len - 1) ? pFont->spacing : 0);
        }
    }
    return result;
}

// IDA: void __usercall DRPixelmapCentredText(br_pixelmap *pPixelmap@<EAX>, int pX@<EDX>, int pY@<EBX>, tDR_font *pFont@<ECX>, char *pText)
// FUNCTION: CARM95 0x004c5665
void DRPixelmapCentredText(br_pixelmap* pPixelmap, int pX, int pY, tDR_font* pFont, char* pText) {
    int width_over_2;

    width_over_2 = DRTextWidth(pFont, pText) / 2;
    TransDRPixelmapText(pPixelmap, pX - width_over_2, pY, pFont, pText, width_over_2 + pX);
}

// IDA: int __usercall IsHeadupTextClever@<EAX>(signed char *pText@<EAX>)
// FUNCTION: CARM95 0x004c5bd4
int IsHeadupTextClever(signed char* pText) {

    while (*pText) {
        if (*pText++ < 0) {
            return 1;
        }
    }
    return 0;
}

// IDA: int __usercall MungeHeadupWidth@<EAX>(tHeadup *pHeadup@<EAX>)
// FUNCTION: CARM95 0x004c5981
int MungeHeadupWidth(tHeadup* pHeadup) {
    int width;

    width = 0;
    if (pHeadup->type == eHeadup_box_text) {
        return 0;
    }
    if (pHeadup->type == eHeadup_coloured_text) {
        pHeadup->clever = IsHeadupTextClever((signed char*)(&pHeadup->data.text_info.text));
        switch (pHeadup->justification) {
        case eJust_left:
            pHeadup->x = pHeadup->original_x;
            break;
        case eJust_centre:
            if (pHeadup->clever) {
                width = DRTextCleverWidth(
                    pHeadup->data.coloured_text_info.coloured_font,
                    (signed char*)(&pHeadup->data.text_info.text));
                pHeadup->x = pHeadup->original_x - width / 2;
            } else {
                width = DRTextWidth(pHeadup->data.coloured_text_info.coloured_font, pHeadup->data.text_info.text);
                pHeadup->x = pHeadup->original_x - width / 2;
            }
            break;
        case eJust_right:
            if (pHeadup->clever) {
                width = DRTextCleverWidth(
                    pHeadup->data.coloured_text_info.coloured_font,
                    (signed char*)(&pHeadup->data.text_info.text));
                pHeadup->x = pHeadup->original_x - width;
            } else {
                width = DRTextWidth(pHeadup->data.coloured_text_info.coloured_font, pHeadup->data.text_info.text);
                pHeadup->x = pHeadup->original_x - width;
            }
            break;
        }
    } else {
        pHeadup->clever = 0;
        switch (pHeadup->justification) {
        case eJust_left:
            pHeadup->x = pHeadup->original_x;
            break;
        case eJust_centre:
            width = BrPixelmapTextWidth(gBack_screen, pHeadup->data.text_info.font, pHeadup->data.text_info.text);
            pHeadup->x = pHeadup->original_x - width / 2;
            break;
        case eJust_right:
            width = BrPixelmapTextWidth(gBack_screen, pHeadup->data.text_info.font, pHeadup->data.text_info.text);
            pHeadup->x = pHeadup->original_x - width;
            break;
        }
    }
    return width;
}

static tHeadup_slot* HeadupSlot(int pSlot_index) {

#ifdef DETHRACE_FIX_BUGS
    if (Split_On()) {
        return Split_HeadupSlot(pSlot_index);
    }
#endif
    return &gProgram_state.current_car.headup_slots[gProgram_state.cockpit_on][pSlot_index];
}

// IDA: int __usercall NewTextHeadupSlot2@<EAX>(int pSlot_index@<EAX>, int pFlash_rate@<EDX>, int pLifetime@<EBX>, int pFont_index@<ECX>, char *pText, int pQueue_it)
// FUNCTION: CARM95 0x004c56b1
int NewTextHeadupSlot2(int pSlot_index, int pFlash_rate, int pLifetime, int pFont_index, char* pText, int pQueue_it) {
    int index;
    tHeadup* the_headup;
    tHeadup_slot* headup_slot;
    tU32 time;

    time = PDGetTotalTime();
    if (pQueue_it && pSlot_index == 4 && time - gLast_centre_headup < 1000) {
        if (gQueued_headup_count == 4) {
            KillOldestQueuedHeadup();
        }
        gQueued_headups[gQueued_headup_count].flash_rate = pFlash_rate;
        gQueued_headups[gQueued_headup_count].lifetime = pLifetime;
        gQueued_headups[gQueued_headup_count].font_index = pFont_index;
        strcpy(gQueued_headups[gQueued_headup_count].text, pText);
        gQueued_headup_count++;
        index = -1;
    } else {
        index = FindAHeadupHoleWoofBarkSoundsABitRude(pSlot_index);
        if (index >= 0) {
            if (pSlot_index == 4) {
                gLast_centre_headup = time;
            }
            headup_slot = HeadupSlot(pSlot_index);
            the_headup = &gHeadups[index];
            the_headup->data.coloured_text_info.coloured_font = gFonts - pFont_index;
            if (pSlot_index == 4) {
                the_headup->type = eHeadup_box_text;
            } else {
                the_headup->type = eHeadup_coloured_text;
            }
            strcpy(the_headup->data.text_info.text, pText);

            the_headup->slot_index = pSlot_index;
            the_headup->justification = headup_slot->justification;
            if (pSlot_index >= 0) {
                the_headup->cockpit_anchored = headup_slot->cockpit_anchored;
            } else {
                the_headup->cockpit_anchored = 0;
            }
            the_headup->dimmed_background = headup_slot->dimmed_background;
            the_headup->dim_left = headup_slot->dim_left;
            the_headup->dim_top = headup_slot->dim_top;
            the_headup->dim_right = headup_slot->dim_right;
            the_headup->dim_bottom = headup_slot->dim_bottom;
            the_headup->original_x = headup_slot->x;
#ifdef DETHRACE_FIX_BUGS
            {
                int ws_offset = Split_On() ? 0 : gGraf_specs[gGraf_spec_index].phys_width - gGraf_specs[gGraf_spec_index].total_width;
                int x_shift = 0;
                if (ws_offset > 0) {
                    if (the_headup->cockpit_anchored) {
                        // sits on the cockpit image, which is centred
                        x_shift = ws_offset / 2;
                    } else if (pSlot_index == eHeadupSlot_timer
                        || pSlot_index == eHeadupSlot_misc
                        || pSlot_index == eHeadupSlot_time_award
                        || pSlot_index == eHeadupSlot_time_bonus
                        || pSlot_index == eHeadupSlot_race_bonus) {
                        x_shift = ws_offset / 2;
                    } else if (the_headup->original_x > gGraf_specs[gGraf_spec_index].total_width / 2
                               || pSlot_index == eHeadupSlot_credits
                               || pSlot_index == eHeadupSlot_ped_kills) {
                        x_shift = ws_offset;
                    }
                }
                the_headup->original_x += x_shift;
                if (the_headup->dimmed_background) {
                    the_headup->dim_left += x_shift;
                    the_headup->dim_right += x_shift;
                }
            }
#endif
            the_headup->right_edge = MungeHeadupWidth(the_headup) + the_headup->x;
            the_headup->y = headup_slot->y;
            if (pFlash_rate) {
                the_headup->flash_period = 1000 / pFlash_rate;
            } else {
                the_headup->flash_period = 0;
            }
            the_headup->last_flash = 0;
            the_headup->flash_state = 0;
            if (pLifetime) {
                the_headup->end_time = GetTotalTime() + pLifetime;
            } else {
                the_headup->end_time = 0;
            }
        }
    }
    return index;
}

// IDA: int __usercall NewTextHeadupSlot@<EAX>(int pSlot_index@<EAX>, int pFlash_rate@<EDX>, int pLifetime@<EBX>, int pFont_index@<ECX>, char *pText)
// FUNCTION: CARM95 0x004c5c1d
int NewTextHeadupSlot(int pSlot_index, int pFlash_rate, int pLifetime, int pFont_index, char* pText) {
#ifdef DETHRACE_PLATFORM_LAB
    Lab_Text(pText);
#endif

    return NewTextHeadupSlot2(pSlot_index, pFlash_rate, pLifetime, pFont_index, pText, 1);
}

// IDA: int __usercall NewImageHeadupSlot@<EAX>(int pSlot_index@<EAX>, int pFlash_rate@<EDX>, int pLifetime@<EBX>, int pImage_index@<ECX>)
// FUNCTION: CARM95 0x004c5c4b
int NewImageHeadupSlot(int pSlot_index, int pFlash_rate, int pLifetime, int pImage_index) {
    int index;
    tHeadup* the_headup;
    tHeadup_slot* headup_slot;

    index = FindAHeadupHoleWoofBarkSoundsABitRude(pSlot_index);
    if (index >= 0) {
        headup_slot = HeadupSlot(pSlot_index);
        the_headup = &gHeadups[index];
        the_headup->type = eHeadup_image;
        the_headup->slot_index = pSlot_index;
        the_headup->justification = headup_slot->justification;
        if (pSlot_index >= 0) {
            the_headup->cockpit_anchored = headup_slot->cockpit_anchored;
        } else {
            the_headup->cockpit_anchored = 0;
        }
        the_headup->dimmed_background = headup_slot->dimmed_background;
        the_headup->dim_left = headup_slot->dim_left;
        the_headup->dim_top = headup_slot->dim_top;
        the_headup->dim_right = headup_slot->dim_right;
        the_headup->dim_bottom = headup_slot->dim_bottom;
        the_headup->original_x = headup_slot->x;
#ifdef DETHRACE_FIX_BUGS
        {
            int ws_offset = Split_On() ? 0 : gGraf_specs[gGraf_spec_index].phys_width - gGraf_specs[gGraf_spec_index].total_width;
            int x_shift = 0;
            if (ws_offset > 0) {
                if (the_headup->cockpit_anchored) {
                    x_shift = ws_offset / 2;
                } else if (pSlot_index == eHeadupSlot_fancies || pSlot_index == eHeadupSlot_countdown) {
                    x_shift = ws_offset / 2;
                } else if (the_headup->original_x > gGraf_specs[gGraf_spec_index].total_width / 2) {
                    x_shift = ws_offset;
                }
            }
            the_headup->original_x += x_shift;
            if (the_headup->dimmed_background) {
                the_headup->dim_left += x_shift;
                the_headup->dim_right += x_shift;
            }
        }
#endif
        switch (headup_slot->justification) {
        case 0:
            the_headup->x = the_headup->original_x;
            break;
        case eJust_centre:
            the_headup->x = the_headup->original_x - gHeadup_images[pImage_index]->width / 2;
            break;
        case eJust_right:
            the_headup->x = the_headup->original_x - gHeadup_images[pImage_index]->width;
        default:
            break;
        }
        the_headup->y = headup_slot->y;
        if (pFlash_rate) {
            the_headup->flash_period = 1000 / pFlash_rate;
        } else {
            the_headup->flash_period = 0;
        }
        the_headup->last_flash = 0;
        the_headup->flash_state = 0;
        if (pLifetime) {
            the_headup->end_time = GetTotalTime() + pLifetime;
        } else {
            the_headup->end_time = 0;
        }
        the_headup->data.image_info.image = gHeadup_images[pImage_index];
    }
    return index;
}

// How wide the screen is that the big messages cross
static int FancyWidth(void) {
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

// IDA: void __usercall DoFancyHeadup(int pIndex@<EAX>)
// FUNCTION: CARM95 0x004c5e50
void DoFancyHeadup(int pIndex) {
    tU32 the_time;
    tHeadup* the_headup;
    int temp_ref;

    the_time = GetTotalTime();
    if (!gMap_mode) {
        if (!(gLast_fancy_index >= 0 && the_time - gLast_fancy_time <= 2000 && gLast_fancy_index > pIndex)) {
            temp_ref = NewImageHeadupSlot(eHeadupSlot_fancies, 0, 2000, pIndex + 10);
            if (temp_ref >= 0) {
                gLast_fancy_headup = temp_ref;
                gLast_fancy_index = pIndex;
                gLast_fancy_time = the_time;
                the_headup = &gHeadups[gLast_fancy_headup];
                the_headup->type = eHeadup_fancy;
                the_headup->data.fancy_info.offset = (the_headup->data.image_info.image->width + FancyWidth()) / 2;
                the_headup->data.fancy_info.end_offset = -the_headup->data.fancy_info.offset;
                the_headup->data.fancy_info.fancy_stage = eFancy_stage_incoming;
                the_headup->data.fancy_info.shear_amount = BrFixedToInt(BrIntToFixed(the_headup->data.image_info.image->height));
            }
        }
    }
}

// IDA: void __cdecl AdjustHeadups()
// FUNCTION: CARM95 0x004c5f58
void AdjustHeadups(void) {
    int i;
    int delta_x;
    int delta_y;
    tHeadup* the_headup;

    for (i = 0, the_headup = gHeadups; i < COUNT_OF(gHeadups); i++, the_headup++) {
        if (the_headup->type != eHeadup_unused) {
            delta_x = gProgram_state.current_car.headup_slots[gProgram_state.cockpit_on && gProgram_state.cockpit_image_index >= 0 ? 1 : 0][the_headup->slot_index].x
                - gProgram_state.current_car.headup_slots[gProgram_state.cockpit_on != 0 && gProgram_state.cockpit_image_index >= 0 ? 0 : 1][the_headup->slot_index].x;
            delta_y = gProgram_state.current_car.headup_slots[gProgram_state.cockpit_on && gProgram_state.cockpit_image_index >= 0 ? 1 : 0][the_headup->slot_index].y
                - gProgram_state.current_car.headup_slots[gProgram_state.cockpit_on != 0 && gProgram_state.cockpit_image_index >= 0 ? 0 : 1][the_headup->slot_index].y;
            the_headup->x += delta_x;
            the_headup->original_x += delta_x;
            the_headup->y += delta_y;
            the_headup->dim_left += delta_x;
            the_headup->dim_top += delta_y;
            the_headup->dim_right += delta_x;
            the_headup->dim_bottom += delta_y;
        }
    }
}

// IDA: void __usercall MoveHeadupTo(int pHeadup_index@<EAX>, int pNew_x@<EDX>, int pNew_y@<EBX>)
// FUNCTION: CARM95 0x004c6107
void MoveHeadupTo(int pHeadup_index, int pNew_x, int pNew_y) {
    int delta_x;
    tHeadup* the_headup;

    if (pHeadup_index < 0) {
    } else {
        the_headup = &gHeadups[pHeadup_index];
        delta_x = the_headup->x - the_headup->original_x;
        the_headup->original_x = pNew_x;
        the_headup->x = pNew_x + delta_x;
        the_headup->y = pNew_y;
    }
}

// IDA: void __usercall ChangeHeadupText(int pHeadup_index@<EAX>, char *pNew_text@<EDX>)
// FUNCTION: CARM95 0x004c6169
void ChangeHeadupText(int pHeadup_index, char* pNew_text) {
    tHeadup* the_headup;

    if (pHeadup_index < 0) {
        return;
    }
    the_headup = &gHeadups[pHeadup_index];
    strcpy(the_headup->data.text_info.text, pNew_text);
    MungeHeadupWidth(the_headup);
}

// IDA: void __usercall ChangeHeadupImage(int pHeadup_index@<EAX>, int pNew_image@<EDX>)
// FUNCTION: CARM95 0x004c61d2
void ChangeHeadupImage(int pHeadup_index, int pNew_image) {
    tHeadup* the_headup;

    if (pHeadup_index < 0) {
    } else {
        the_headup = &gHeadups[pHeadup_index];
        the_headup->data.image_info.image = gHeadup_images[pNew_image];
        switch (the_headup->justification) {
        case eJust_left:
            the_headup->x = the_headup->original_x;
            break;
        case eJust_centre:
            the_headup->x = the_headup->original_x - the_headup->data.image_info.image->width / 2;
            break;
        case eJust_right:
            the_headup->x = the_headup->original_x - the_headup->data.image_info.image->width;
            break;
        }
    }
}

// IDA: void __usercall ChangeHeadupColour(int pHeadup_index@<EAX>, int pNew_colour@<EDX>)
// FUNCTION: CARM95 0x004c629e
void ChangeHeadupColour(int pHeadup_index, int pNew_colour) {

    if (pHeadup_index < 0) {
    } else {
        gHeadups[pHeadup_index].data.text_info.colour = gColours[pNew_colour];
    }
}

#ifdef DETHRACE_FIX_BUGS
// In a player's view: at its right edge, as large as there is room between the armour, power and offence bars and the line with the target
static void DrawSplitDamage(tCar_spec* pPictures, tU32 pThe_time) {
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
#endif

// IDA: void __usercall DoDamageScreen(tU32 pThe_time@<EAX>)
// FUNCTION: CARM95 0x004c62d8
void DoDamageScreen(tU32 pThe_time) {
    int i;
    int y_pitch;
    int the_step;
    int the_wobble_x;
    int the_wobble_y;
    int damage_background_x;
    br_pixelmap* the_image;
    tDamage_unit* the_damage;
    tCar_spec* pictures = &gProgram_state.current_car;
    int level;

    if (&gProgram_state.current_car != gCar_to_view) {
        return;
    }
    if (gProgram_state.current_car_index != gProgram_state.current_car.index) {
        return;
    }
#ifdef DETHRACE_FIX_BUGS
    if (Split_On() && !Split_InCockpit()) {
        // only the first player's car was loaded with these pictures; they show the same parts for every car
        pictures = &gSeat_cars[0];
        if (pictures->damage_units[0].images == NULL) {
            return;
        }
        DrawSplitDamage(pictures, pThe_time);
        return;
    }
#endif
    if (gProgram_state.cockpit_on && gProgram_state.cockpit_image_index >= 0) {
        if (gProgram_state.which_view != eView_forward) {
            return;
        }
        the_wobble_x = gScreen_wobble_x;
        the_wobble_y = gScreen_wobble_y;
        damage_background_x = pictures->damage_background_x;
#ifdef DETHRACE_FIX_BUGS
        {
            // cockpit view: the damage display is part of the centred cockpit
            int ws_offset = gGraf_specs[gGraf_spec_index].phys_width - gGraf_specs[gGraf_spec_index].total_width;
            if (ws_offset > 0) {
                the_wobble_x += ws_offset / 2;
                damage_background_x += ws_offset / 2;
            }
        }
#endif
    } else {
        the_wobble_x = pictures->damage_x_offset;
        the_wobble_y = pictures->damage_y_offset;
        damage_background_x = pictures->damage_background_x;
#ifdef DETHRACE_FIX_BUGS
        {
            int ws_offset = gGraf_specs[gGraf_spec_index].phys_width - gGraf_specs[gGraf_spec_index].total_width;
            if (ws_offset > 0) {
                the_wobble_x += ws_offset;
                if (damage_background_x > gGraf_specs[gGraf_spec_index].total_width / 2) {
                    damage_background_x += ws_offset;
                }
            }
        }
#endif
        if (pictures->damage_background != NULL) {
            DRPixelmapRectangleMaskedCopy(
                gBack_screen,
                damage_background_x,
                pictures->damage_background_y,
                pictures->damage_background,
                0,
                0,
                pictures->damage_background->width,
                pictures->damage_background->height);
        }
    }
    for (i = 0; i < COUNT_OF(pictures->damage_units); i++) {
        if (i != eDamage_driver) {
            the_damage = &pictures->damage_units[i];
            level = gProgram_state.current_car.damage_units[i].damage_level;
            the_image = the_damage->images;
            the_step = 5 * level / 100;
            y_pitch = (the_image->height / 2) / 5;
            DRPixelmapRectangleMaskedCopy(
                gBack_screen,
                the_wobble_x + the_damage->x_coord,
                the_wobble_y + the_damage->y_coord,
                the_image,
                0,
                y_pitch * (2 * the_step + ((pThe_time / the_damage->periods[the_step]) & 1)),
                the_image->width,
                y_pitch);
        }
    }
}

// IDA: void __cdecl PoshDrawLine(float pAngle, br_pixelmap *pDestn, int pX1, int pY1, int pX2, int pY2, int pColour)
// FUNCTION: CARM95 0x004c70fd
void PoshDrawLine(float pAngle, br_pixelmap* pDestn, int pX1, int pY1, int pX2, int pY2, int pColour) {

    if (pColour >= 0) {
        DRDrawLine(pDestn, pX1, pY1, pX2, pY2, pColour);
    } else {
        if (pAngle < 0.785 || pAngle > 5.498 || (pAngle > 2.356 && pAngle < 3.926)) {
            DRDrawLine(pDestn, pX1, pY1 + 1, pX2, pY2 + 1, -pColour - 1);
            DRDrawLine(pDestn, pX1, pY1 - 1, pX2, pY2 - 1, -pColour + 1);
        } else if ((pAngle > 0.785 && pAngle < 1.57) || (pAngle > 3.926 && pAngle < 4.712)) {
            DRDrawLine(pDestn, pX1 - 1, pY1, pX2 - 1, pY2, -pColour + 1);
            DRDrawLine(pDestn, pX1 + 1, pY1, pX2 + 1, pY2, -pColour - 1);
        } else {
            DRDrawLine(pDestn, pX1 - 1, pY1, pX2 - 1, pY2, -pColour - 1);
            DRDrawLine(pDestn, pX1 + 1, pY1, pX2 + 1, pY2, -pColour + 1);
        }
        DRDrawLine(pDestn, pX1, pY1, pX2, pY2, -pColour);
    }
}

// dethrace-wide: the car whose pictures are drawn, NULL = the player's own
static const tCar_spec* gInstruments_of;

// IDA: void __usercall DoInstruments(tU32 pThe_time@<EAX>)
// FUNCTION: CARM95 0x004c6474
void DoInstruments(tU32 pThe_time) {
    br_pixelmap* speedo_image;
    br_pixelmap* tacho_image;
    int the_wobble_x;
    int the_wobble_y;
    int gear;
#ifdef DETHRACE_FIX_BUGS
    int gear_height; /* Added by dethrace. */
#endif
    double the_angle;
    double the_angle2;
    double sin_angle;
    double cos_angle;
    double speed_mph;
    const tCar_spec* pictures = gInstruments_of != NULL ? gInstruments_of : &gProgram_state.current_car;

    if (gProgram_state.current_car_index != gProgram_state.current_car.index) {
        return;
    }
    speed_mph = gCar_to_view->speedo_speed * WORLD_SCALE / 1600.0 * 3600000.0;
        if (speed_mph < 0.0f) {
            speed_mph = 0.0f;
        }
        if (gProgram_state.cockpit_on && gProgram_state.cockpit_image_index >= 0) {
            if (gProgram_state.which_view != eView_forward) {
                return;
            }
            the_wobble_x = gScreen_wobble_x;
            the_wobble_y = gScreen_wobble_y;
#ifdef DETHRACE_FIX_BUGS
            // widescreen: the speedo and tacho are part of the centred cockpit
            the_wobble_x += WsScreenOffsetX();
#endif
    } else {
            the_wobble_x = 0;
            the_wobble_y = 0;
        }
        tacho_image = pictures->tacho_image[gProgram_state.cockpit_on];
        if (pictures->tacho_radius_2[gProgram_state.cockpit_on] < 0) {
            if (tacho_image != NULL) {
#ifdef DETHRACE_3DFX_PATCH
                DRPixelmapRectangleCopy(
#else
                BrPixelmapRectangleCopy(
#endif
                    gBack_screen,
                    the_wobble_x + pictures->tacho_x[gProgram_state.cockpit_on],
                    the_wobble_y + pictures->tacho_y[gProgram_state.cockpit_on],
                    pictures->tacho_image[gProgram_state.cockpit_on],
                    0,
                    0,
                    (((float)(gCar_to_view->revs - 1.0f)) / (double)gCar_to_view->red_line * (double)pictures->tacho_image[gProgram_state.cockpit_on]->width + 1.0f),
                    pictures->tacho_image[gProgram_state.cockpit_on]->height);
            }
        } else {
            if (DR_FF(gCar_to_view->revs) > gCar_to_view->red_line) {
                the_angle = DEG_TO_RAD((double)pictures->tacho_end_angle[gProgram_state.cockpit_on]);
            } else {
                the_angle = DEG_TO_RAD((double)(pictures->tacho_end_angle[gProgram_state.cockpit_on] - pictures->tacho_start_angle[gProgram_state.cockpit_on]) * gCar_to_view->revs / (double)gCar_to_view->red_line + (double)pictures->tacho_start_angle[gProgram_state.cockpit_on]);
            }
            if (the_angle < 0.0) {
                the_angle += TAU;
            } else if (the_angle >= TAU) {
                the_angle -= TAU;
            }
            the_angle2 = DR_PI / 2 - the_angle;
            if (the_angle2 < 0) {
                the_angle2 += TAU;
            }
#if defined(DETHRACE_FIX_BUGS)
            if (the_angle2 > DR_3PI_OVER_2) {
                sin_angle = gCosine_array[(unsigned int)((TAU - the_angle2) / DR_PI * 128.0)];
            } else if (the_angle2 > DR_PI) {
                sin_angle = -gCosine_array[(unsigned int)((the_angle2 - DR_PI) / DR_PI * 128.0)];
#if defined(DETHRACE_FIX_BUGS)
            } else if (the_angle2 >= DR_PI_OVER_2) {
#else
            } else if (the_angle2 > DR_PI_OVER_2) {
#endif
                sin_angle = -gCosine_array[(unsigned int)((DR_PI - the_angle2) / DR_PI * 128.0)];
            } else {
                sin_angle = gCosine_array[(unsigned int)(the_angle2 / DR_PI * 128.0)];
            }
            if (the_angle > DR_3PI_OVER_2) {
                cos_angle = gCosine_array[(unsigned int)((TAU - the_angle) / DR_PI * 128.0)];
            } else if (the_angle > DR_PI) {
                cos_angle = -gCosine_array[(unsigned int)((the_angle - DR_PI) / DR_PI * 128.0)];
#if defined(DETHRACE_FIX_BUGS)
            } else if (the_angle >= DR_PI_OVER_2) {
#else
            } else if (the_angle > DR_PI_OVER_2) {
#endif
                cos_angle = -gCosine_array[(unsigned int)((DR_PI - the_angle) / DR_PI * 128.0)];
            } else {
                cos_angle = gCosine_array[(unsigned int)(the_angle / DR_PI * 128.0)];
            }
#else
            sin_angle = (double)(the_angle2 > DR_3PI_OVER_2
                ? gCosine_array[(unsigned int)((TAU - the_angle2) / DR_PI * 128.0)]
                : (the_angle2 > DR_PI
                    ? -gCosine_array[(unsigned int)((the_angle2 - DR_PI) / DR_PI * 128.0)]
                    : (the_angle2 > DR_PI / 2
                        ? -gCosine_array[(unsigned int)((DR_PI - the_angle2) / DR_PI * 128.0)]
                        : gCosine_array[(unsigned int)(the_angle2 / DR_PI * 128.0)])));
            cos_angle = (double)(the_angle > DR_3PI_OVER_2
                ? gCosine_array[(unsigned int)((TAU - the_angle) / DR_PI * 128.0)]
                : (the_angle > DR_PI
                    ? -gCosine_array[(unsigned int)((the_angle - DR_PI) / DR_PI * 128.0)]
                    : (the_angle > DR_PI / 2
                        ? -gCosine_array[(unsigned int)((DR_PI - the_angle) / DR_PI * 128.0)]
                        : gCosine_array[(unsigned int)(the_angle / DR_PI * 128.0)])));
#endif
            if (tacho_image != NULL) {
                DRPixelmapRectangleMaskedCopy(
                    gBack_screen,
                    the_wobble_x + pictures->tacho_x[gProgram_state.cockpit_on],
                    the_wobble_y + pictures->tacho_y[gProgram_state.cockpit_on],
                    tacho_image,
                    0,
                    0,
                    tacho_image->width,
                    tacho_image->height);
            }

            PoshDrawLine(
                the_angle,
                gBack_screen,
                ((double)pictures->tacho_radius_1[gProgram_state.cockpit_on] * cos_angle
                    + (double)pictures->tacho_centre_x[gProgram_state.cockpit_on]
                    + (double)the_wobble_x),
                ((double)pictures->tacho_centre_y[gProgram_state.cockpit_on]
                    - (double)pictures->tacho_radius_1[gProgram_state.cockpit_on] * sin_angle
                    + (double)the_wobble_y),
                ((double)pictures->tacho_radius_2[gProgram_state.cockpit_on] * cos_angle
                    + (double)pictures->tacho_centre_x[gProgram_state.cockpit_on]
                    + (double)the_wobble_x),
                ((double)pictures->tacho_centre_y[gProgram_state.cockpit_on]
                    - (double)pictures->tacho_radius_2[gProgram_state.cockpit_on] * sin_angle
                    + (double)the_wobble_y),
                pictures->tacho_needle_colour[gProgram_state.cockpit_on]);
        }
        if (!gProgram_state.cockpit_on || gProgram_state.cockpit_image_index < 0 || gProgram_state.which_view == eView_forward) {
            if (gCar_to_view->gear >= 0) {
                gear = gCar_to_view->gear;
            } else {
                gear = -1;
            }
#if defined(DETHRACE_FIX_BUGS)
/*
 * The OG derives gear mask height of 16 or 28 by `gears_image->height / 8`, but
 * this is only valid for HGEARS.PIX, which contains 8 gear images. Hardcoding
 * this number fixes gear rendering for cars using HGEARS4.PIX, which consists
 * of 11 gear images.
 */
#define GEAR_HEIGHT 16
#define GEAR_HEIGHT_HIRES 28
#else
#define GEAR_HEIGHT ((int)pictures->gears_image->height / 8)
#define GEAR_HEIGHT_HIRES GEAR_HEIGHT
#endif
#ifdef DETHRACE_FIX_BUGS
            gear_height = gGraf_spec_index ? GEAR_HEIGHT_HIRES : GEAR_HEIGHT;
#endif
            DRPixelmapRectangleMaskedCopy(
                gBack_screen,
                the_wobble_x + pictures->gear_x[gProgram_state.cockpit_on],
                the_wobble_y + pictures->gear_y[gProgram_state.cockpit_on],
                pictures->gears_image,
                0,
#ifdef DETHRACE_FIX_BUGS
                (gear + 1) * gear_height,
#else
                (gear + 1) * GEAR_HEIGHT,
#endif
                pictures->gears_image->width,
#ifdef DETHRACE_FIX_BUGS
                gear_height);
#else
                GEAR_HEIGHT);
#endif
        }
        speedo_image = pictures->speedo_image[gProgram_state.cockpit_on];
        if (pictures->speedo_radius_2[gProgram_state.cockpit_on] < 0) {
            if (speedo_image != NULL) {
                DrawNumberAt(
                    speedo_image,
                    the_wobble_x + pictures->speedo_x[gProgram_state.cockpit_on],
                    the_wobble_y + pictures->speedo_y[gProgram_state.cockpit_on],
                    pictures->speedo_x_pitch[gProgram_state.cockpit_on],
                    pictures->speedo_y_pitch[gProgram_state.cockpit_on],
                    speed_mph,
                    3,
                    1);
            }
        } else {
            if (speedo_image && (!gProgram_state.cockpit_on || gProgram_state.cockpit_image_index < 0)) {
                DRPixelmapRectangleMaskedCopy(
                    gBack_screen,
                    the_wobble_x + pictures->speedo_x[gProgram_state.cockpit_on],
                    the_wobble_y + pictures->speedo_y[gProgram_state.cockpit_on],
                    speedo_image,
                    0,
                    0,
                    speedo_image->width,
                    speedo_image->height);
            }
            if ((double)gProgram_state.current_car.max_speed < speed_mph) {
                the_angle = DEG_TO_RAD((double)pictures->speedo_end_angle[gProgram_state.cockpit_on]);
            } else {
                the_angle = DEG_TO_RAD((double)(pictures->speedo_end_angle[gProgram_state.cockpit_on] - pictures->speedo_start_angle[gProgram_state.cockpit_on]) * speed_mph / (double)gProgram_state.current_car.max_speed + (double)pictures->speedo_start_angle[gProgram_state.cockpit_on]);
            }

            if (the_angle < 0.0) {
                the_angle = the_angle + TAU;
            } else if (the_angle >= TAU) {
                the_angle -= TAU;
            }
            the_angle2 = DR_PI / 2 - the_angle;
            if (the_angle2 < 0.0) {
                the_angle2 += TAU;
            }
            sin_angle = (double)(the_angle2 > DR_3PI_OVER_2
                ? gCosine_array[(unsigned int)((TAU - the_angle2) / DR_PI * 128.0)]
                : (the_angle2 > DR_PI
                    ? -gCosine_array[(unsigned int)((the_angle2 - DR_PI) / DR_PI * 128.0)]
                    : (the_angle2 > DR_PI / 2
                        ? -gCosine_array[(unsigned int)((DR_PI - the_angle2) / DR_PI * 128.0)]
                        : gCosine_array[(unsigned int)(the_angle2 / DR_PI * 128.0)])));

            cos_angle = (double)(the_angle > DR_3PI_OVER_2
                ? gCosine_array[(unsigned int)((TAU - the_angle) / DR_PI * 128.0)]
                : (the_angle > DR_PI
                    ? -gCosine_array[(unsigned int)((the_angle - DR_PI) / DR_PI * 128.0)]
                    : (the_angle > DR_PI / 2
                        ? -gCosine_array[(unsigned int)((DR_PI - the_angle) / DR_PI * 128.0)]
                        : gCosine_array[(unsigned int)(the_angle / DR_PI * 128.0)])));

            PoshDrawLine(
                the_angle,
                gBack_screen,
                ((double)pictures->speedo_radius_1[gProgram_state.cockpit_on] * cos_angle
                    + (double)pictures->speedo_centre_x[gProgram_state.cockpit_on]
                    + (double)the_wobble_x),
                ((double)pictures->speedo_centre_y[gProgram_state.cockpit_on]
                    - (double)pictures->speedo_radius_1[gProgram_state.cockpit_on] * sin_angle
                    + (double)the_wobble_y),
                ((double)pictures->speedo_radius_2[gProgram_state.cockpit_on] * cos_angle
                    + (double)pictures->speedo_centre_x[gProgram_state.cockpit_on]
                    + (double)the_wobble_x),
                ((double)pictures->speedo_centre_y[gProgram_state.cockpit_on]
                    - (double)pictures->speedo_radius_2[gProgram_state.cockpit_on] * sin_angle
                    + (double)the_wobble_y),
                pictures->speedo_needle_colour[gProgram_state.cockpit_on]);
            if (speedo_image != NULL && gProgram_state.cockpit_on && gProgram_state.cockpit_image_index >= 0) {
                DRPixelmapRectangleMaskedCopy(
                    gBack_screen,
                    the_wobble_x + pictures->speedo_x[gProgram_state.cockpit_on],
                    the_wobble_y + pictures->speedo_y[gProgram_state.cockpit_on],
                    speedo_image,
                    0,
                    0,
                    speedo_image->width,
                    speedo_image->height);
            }
    }
}

#ifdef DETHRACE_FIX_BUGS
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

// IDA: void __usercall DoSteeringWheel(tU32 pThe_time@<EAX>)
// FUNCTION: CARM95 0x004c72e1
void DoSteeringWheel(tU32 pThe_time) {
    br_pixelmap* hands_image;
    int hands_index;
    int hands_ws_x = 0;

    if (gProgram_state.current_car_index != gProgram_state.current_car.index) {
        return;
    }
    if (gProgram_state.cockpit_on && gProgram_state.cockpit_image_index >= 0 && gProgram_state.which_view == eView_forward) {
        hands_index = (int)floor(gProgram_state.current_car.number_of_hands_images * ((-gProgram_state.current_car.steering_angle / 10.f + 1.f) / 2.0));
        if (hands_index < 0) {
            hands_index = 0;
        } else if (hands_index >= gProgram_state.current_car.number_of_hands_images) {
            hands_index = gProgram_state.current_car.number_of_hands_images - 1;
        }
#ifdef DETHRACE_FIX_BUGS
        hands_ws_x = WsScreenOffsetX();
#endif
        hands_image = gProgram_state.current_car.lhands_images[hands_index];
        if (hands_image != NULL) {
            DRPixelmapRectangleMaskedCopy(gBack_screen,
                gProgram_state.current_car.lhands_x[hands_index] + gScreen_wobble_x + hands_ws_x,
                gProgram_state.current_car.lhands_y[hands_index] + gScreen_wobble_y,
                hands_image, 0, 0, hands_image->width, hands_image->height);
        }
        hands_image = gProgram_state.current_car.rhands_images[hands_index];
        if (hands_image != NULL) {
            DRPixelmapRectangleMaskedCopy(gBack_screen,
                gProgram_state.current_car.rhands_x[hands_index] + gScreen_wobble_x + hands_ws_x,
                gProgram_state.current_car.rhands_y[hands_index] + gScreen_wobble_y,
                hands_image, 0, 0, hands_image->width, hands_image->height);
        }
    }
}

// IDA: void __cdecl ChangingView()
// FUNCTION: CARM95 0x004c7455
void ChangingView(void) {
    tU32 the_time;

    the_time = PDGetTotalTime() - gProgram_state.view_change_start;
    if (gProgram_state.new_view != eView_undefined) {
        gScreen_wobble_x = 0;
        gScreen_wobble_y = 0;
        if (the_time > 175 && gProgram_state.which_view == gProgram_state.new_view) {
            if (gProgram_state.pending_view != eView_undefined) {
                switch (gProgram_state.pending_view) {
                case eView_forward:
                    LookForward();
                    break;
                case eView_left:
                    LookLeft();
                    break;
                case eView_right:
                    LookRight();
                    break;

                    DETHRACE_DEFAULT_BREAK;
                }
                return;
            } else if (gProgram_state.which_view == gProgram_state.new_view) {
                gProgram_state.new_view = eView_undefined;
                return;
            }
        }
        if (the_time > 87) {
            gProgram_state.which_view = gProgram_state.new_view;
            switch (gProgram_state.which_view) {
            case eView_forward:
                gProgram_state.cockpit_image_index = 0;
                break;
            case eView_left:
                gProgram_state.cockpit_image_index = 1;
                break;
            case eView_right:
                gProgram_state.cockpit_image_index = 2;
                break;

                DETHRACE_DEFAULT_BREAK;
            }
            AdjustRenderScreenSize();
            if (gProgram_state.old_view < gProgram_state.new_view) {
                gScreen_wobble_x = (175 - the_time) * 2. / 175. * gCurrent_graf_data->cock_margin_x;
            } else {
                gScreen_wobble_x = -((175 - the_time) * 2. / 175. * gCurrent_graf_data->cock_margin_x);
            }
        } else {
            if (gProgram_state.old_view < gProgram_state.new_view) {
                gScreen_wobble_x = -(the_time * 2. / 175. * gCurrent_graf_data->cock_margin_x);
            } else {
                gScreen_wobble_x = the_time * 2. / 175. * gCurrent_graf_data->cock_margin_x;
            }
        }
    }
}

// IDA: void __usercall EarnCredits2(int pAmount@<EAX>, char *pPrefix_text@<EDX>)
// FUNCTION: CARM95 0x004c76d8
void EarnCredits2(int pAmount, char* pPrefix_text) {
    char s[256];
    int original_amount;
    tU32 the_time;

    if (gRace_finished) {
        return;
    }
    the_time = GetTotalTime();
    if (pAmount != 0) {
        if (gNet_mode != eNet_mode_none && gProgram_state.credits_earned - gProgram_state.credits_lost + pAmount < 0) {
            pAmount = gProgram_state.credits_lost - gProgram_state.credits_earned;
        }
        original_amount = pAmount;
        if (gLast_credit_headup__displays >= 0 && the_time - gLast_earn_time < 2000) {
            pAmount += gLast_credit_amount;
        }
        gLast_credit_amount = pAmount;
        if (pAmount > 1) {
            sprintf(s, "%s%d %s", pPrefix_text, pAmount, GetMiscString(kMiscString_Credits));
            gProgram_state.credits_earned += original_amount;
        } else if (pAmount > 0) {
            sprintf(s, "%s1 %s", pPrefix_text, GetMiscString(kMiscString_Credit));
            gProgram_state.credits_earned += original_amount;
        } else if (pAmount < -1) {
            sprintf(s, "%s%s %d %s", GetMiscString(kMiscString_Lost), pPrefix_text, -pAmount, GetMiscString(kMiscString_Credits));
            gProgram_state.credits_lost -= original_amount;
        } else {
            sprintf(s, "%s%s 1 %s", pPrefix_text, GetMiscString(kMiscString_Lost), GetMiscString(kMiscString_Credit));
            gProgram_state.credits_lost -= original_amount;
        }
        gLast_credit_headup__displays = NewTextHeadupSlot(eHeadupSlot_misc, 0, 2000, -kFont_MEDIUMHD, s);
        gLast_earn_time = the_time;
    }
}

// IDA: void __usercall EarnCredits(int pAmount@<EAX>)
// FUNCTION: CARM95 0x004c78a8
void EarnCredits(int pAmount) {

    EarnCredits2(pAmount, "");
}

// IDA: int __usercall SpendCredits@<EAX>(int pAmount@<EAX>)
// FUNCTION: CARM95 0x004c78c4
int SpendCredits(int pAmount) {
    int amount;

    gProgram_state.credits_lost += pAmount;
    if (gNet_mode == eNet_mode_none || (amount = gProgram_state.credits_earned - gProgram_state.credits_lost) >= 0) {
        return 0;
    } else {
        gProgram_state.credits_lost = gProgram_state.credits_earned;
        return amount;
    }
}

// IDA: void __usercall AwardTime(tU32 pTime@<EAX>)
// FUNCTION: CARM95 0x004c791e
void AwardTime(tU32 pTime) {
    char s[256];
    tU32 original_amount;
    tU32 the_time;
    int i;

    if (gRace_finished || gFreeze_timer || gNet_mode != eNet_mode_none) {
        return;
    }

    the_time = GetTotalTime();
    if (pTime != 0) {
        for (i = COUNT_OF(gOld_times) - 1; i > 0; i--) {
            gOld_times[i] = gOld_times[i - 1];
        }
        gOld_times[0] = pTime;
        original_amount = pTime;
        if (gLast_time_credit_headup >= 0 && (the_time - gLast_time_earn_time) < 2000) {
            pTime += gLast_time_credit_amount;
        }
        gLast_time_credit_amount = pTime;
        gTimer += original_amount * 1000;
        s[0] = '+';
        TimerString(1000 * pTime, &s[1], 0, 0);
        gLast_time_credit_headup = NewTextHeadupSlot(eHeadupSlot_time_award, 0, 2000, -kFont_BLUEHEAD, s);
        gLast_time_earn_time = the_time;
    }
}

// IDA: void __usercall DrawRectangle(br_pixelmap *pPixelmap@<EAX>, int pLeft@<EDX>, int pTop@<EBX>, int pRight@<ECX>, int pBottom, int pColour)
// FUNCTION: CARM95 0x004c7a61
void DrawRectangle(br_pixelmap* pPixelmap, int pLeft, int pTop, int pRight, int pBottom, int pColour) {

    BrPixelmapLine(pPixelmap, pLeft, pTop, pRight, pTop, pColour);
    BrPixelmapLine(pPixelmap, pLeft, pBottom, pRight, pBottom, pColour);
    BrPixelmapLine(pPixelmap, pLeft, pTop, pLeft, pBottom, pColour);
    BrPixelmapLine(pPixelmap, pRight, pTop, pRight, pBottom, pColour);
}

// IDA: void __usercall DrawRRectangle(br_pixelmap *pPixelmap@<EAX>, int pLeft@<EDX>, int pTop@<EBX>, int pRight@<ECX>, int pBottom, int pColour)
// FUNCTION: CARM95 0x004c7aec
void DrawRRectangle(br_pixelmap* pPixelmap, int pLeft, int pTop, int pRight, int pBottom, int pColour) {

    BrPixelmapLine(pPixelmap, pLeft + 1, pTop, pRight - 1, pTop, pColour);
    BrPixelmapLine(pPixelmap, pLeft + 1, pBottom, pRight - 1, pBottom, pColour);
    BrPixelmapLine(pPixelmap, pLeft, pTop + 1, pLeft, pBottom - 1, pColour);
    BrPixelmapLine(pPixelmap, pRight, pTop + 1, pRight, pBottom - 1, pColour);
}

// IDA: void __usercall OoerrIveGotTextInMeBoxMissus(int pFont_index@<EAX>, char *pText@<EDX>, br_pixelmap *pPixelmap@<EBX>, int pLeft@<ECX>, int pTop, int pRight, int pBottom, int pCentred)
// FUNCTION: CARM95 0x004c7b7f
void OoerrIveGotTextInMeBoxMissus(int pFont_index, char* pText, br_pixelmap* pPixelmap, int pLeft, int pTop, int pRight, int pBottom, int pCentred) {
    tDR_font* font;
    int width;
    int current_width;
    int i;
    int centre;
    int line_char_index;
    int input_str_index;
    int start_line;
    int current_y;
    int font_needed_loading;
    char line[256];

    current_width = 0;
    current_y = pTop;
    font = &gFonts[pFont_index];
    font_needed_loading = font->images == NULL;
    if (font_needed_loading) {
        LoadFont(pFont_index);
    }
    centre = (pRight + pLeft) / 2;
    line[0] = 0;
    input_str_index = 0;
    line_char_index = 0;
    width = pRight - pLeft;
    start_line = 0;

    while (pText[input_str_index]) {
        line[line_char_index] = pText[input_str_index];
        line[line_char_index + 1] = 0;
        current_width += font->spacing + font->width_table[pText[input_str_index] - font->offset];
        if (current_width > width) {
            for (i = input_str_index; i > start_line; i--) {
                if (pText[i] == ' ') {
                    break;
                }
            }
            if (i == start_line) {
                i = input_str_index;
            }
            line_char_index = i - start_line;
            input_str_index = i;
            line[line_char_index + 1] = 0;
            if (pText[input_str_index] == ' ') {
                input_str_index++;
            }
            line[line_char_index] = 0;
            if (pCentred) {
                DRPixelmapCentredText(gBack_screen, centre, current_y, font, line);
            } else {
                TransDRPixelmapText(gBack_screen, pLeft, current_y, font, line, pRight);
            }
            current_y += 3 * (font->height - (TranslationMode() ? 2 : 0)) / 2;
            start_line = input_str_index;
            line_char_index = 0;
            current_width = 0;
        } else {
            line_char_index++;
            input_str_index++;
        }
    }
    if (line_char_index != 0) {
        if (pCentred) {
            DRPixelmapCentredText(gBack_screen, centre, current_y, font, line);
        } else {
            TransDRPixelmapText(gBack_screen, pLeft, current_y, font, line, pRight);
        }
    }
    if (font_needed_loading) {
        DisposeFont(pFont_index);
    }
}

// IDA: void __usercall TransBrPixelmapText(br_pixelmap *pPixelmap@<EAX>, int pX@<EDX>, int pY@<EBX>, br_uint_32 pColour@<ECX>, br_font *pFont, signed char *pText)
// FUNCTION: CARM95 0x004c7ec5
void TransBrPixelmapText(br_pixelmap* pPixelmap, int pX, int pY, br_uint_32 pColour, br_font* pFont, char* pText) {
    int len[2];

    BrPixelmapText(pPixelmap, pX, pY - (TranslationMode() ? 2 : 0), pColour, pFont, pText);
}

// IDA: void __usercall TransDRPixelmapText(br_pixelmap *pPixelmap@<EAX>, int pX@<EDX>, int pY@<EBX>, tDR_font *pFont@<ECX>, char *pText, int pRight_edge)
// FUNCTION: CARM95 0x004c7f08
void TransDRPixelmapText(br_pixelmap* pPixelmap, int pX, int pY, tDR_font* pFont, char* pText, int pRight_edge) {

    if (gAusterity_mode && FlicsPlayedFromDisk() && pFont != gCached_font) {
        if (gCached_font != NULL && gFonts - gCached_font <= -13) {
            DisposeFont(gCached_font - gFonts);
        }
        gCached_font = pFont;
    }
    LoadFont(pFont - gFonts);
    DRPixelmapText(pPixelmap, pX, pY - (TranslationMode() ? 2 : 0), pFont, pText, pRight_edge);
}

// IDA: void __usercall TransDRPixelmapCleverText(br_pixelmap *pPixelmap@<EAX>, int pX@<EDX>, int pY@<EBX>, tDR_font *pFont@<ECX>, char *pText, int pRight_edge)
// FUNCTION: CARM95 0x004c7fd5
void TransDRPixelmapCleverText(br_pixelmap* pPixelmap, int pX, int pY, tDR_font* pFont, char* pText, int pRight_edge) {

    if (gAusterity_mode) {
        if (FlicsPlayedFromDisk()) {
            if (pFont != gCached_font) {
                if (gCached_font && gFonts - gCached_font <= -13) {
                    DisposeFont(gCached_font - gFonts);
                }
                gCached_font = pFont;
            }
        }
    }
    LoadFont(pFont - gFonts);
    DRPixelmapCleverText2(pPixelmap, pX, pY - (TranslationMode() == 0 ? 0 : 2), pFont, pText, pRight_edge);
}
