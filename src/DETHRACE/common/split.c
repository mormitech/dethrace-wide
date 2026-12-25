#include "split.h"

#include "globvars.h"

#ifdef DETHRACE_FIX_BUGS

#include "brender.h"
#include "car.h"
#include "constants.h"
#include "controls.h"
#include "displays.h"
#include "globvrkm.h"
#include "globvrpb.h"
#include "grafdata.h"
#include "graphics.h"
#include "harness/camtune.h"
#include "harness/config.h"
#include "harness/lab.h"
#include "mainloop.h"
#include "netgame.h"
#include "network.h"
#include "powerup.h"
#include "seat.h"
#include "session.h"
#include "trig.h"
#include "utility.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINE 2 // black pixels between two views, at least


static br_pixelmap* gSplit_back[MAX_SEATS];   // gBack_screen while a view is drawn
static br_pixelmap* gSplit_render[MAX_SEATS]; // gRender_screen of the seats after the first
static br_actor* gSplit_cameras[MAX_SEATS][3];
static br_pixelmap* gSplit_whole;
static int gFirst_seat_changed;
static tPowerup* gSplit_powerups[MAX_SEATS]; // who has which, and for how long
static struct {
    int cockpit_on;
    int mirror_on;
    int prat_cam_on;
    br_actor* camera;
    float aspect[2];
} gFirst_seat;

int Split_Layout(int pPlayers, int pWidth, int pHeight, int pDirection, tSplit_view* pViews) {
    int columns = 1;
    int rows = 1;
    int i;
    int count;

    if (pPlayers > 2) {
        columns = 2;
        rows = 2;
    } else if (pPlayers == 2) {
        // 21:9 and wider
        if (pDirection == eSplit_side_by_side || (pDirection != eSplit_stacked && pWidth * 10 >= pHeight * 21)) {
            columns = 2;
        } else {
            rows = 2;
        }
    }
    count = columns * rows;
    for (i = 0; i < count; i++) {
        // the first at the left or upper edge, the second at the other one, so what is left over goes into the line between them
        pViews[i].width = columns == 1 ? pWidth : ((pWidth - LINE) / 2) & ~1;
        pViews[i].height = rows == 1 ? pHeight : ((pHeight - LINE) / 2) & ~1;
        pViews[i].x = i % columns == 0 ? 0 : pWidth - pViews[i].width;
        pViews[i].y = i / columns == 0 ? 0 : pHeight - pViews[i].height;
    }
    return count;
}

int Split_On(void) {

    return gSeat_count > 1 && gNet_mode != eNet_mode_none;
}

int Split_SwitchToCar(const void* pCar) {
    int seat = Split_On() ? Seat_OfCar(pCar) : -1;

    return seat >= 0 ? Seat_Switch(seat) : gSeat_active;
}

int Split_IsPlayersCar(const tCar_spec* pCar) {

    return Split_On() && Seat_OfCar(pCar) >= 0;
}

br_matrix34* Split_NearestCamera(const br_vector3* pPlace) {
    br_matrix34* nearest = &gCamera_to_world;
    br_scalar distance;
    br_scalar smallest = 0.0f;
    int i;

    for (i = 0; Split_On() && i < gSeat_count; i++) {
        distance = Vector3DistanceSquared((br_vector3*)pPlace, (br_vector3*)SEAT_VALUE(br_matrix34, i, gCamera_to_world).m[3]);
        if (i == 0 || distance < smallest) {
            smallest = distance;
            nearest = &SEAT_VALUE(br_matrix34, i, gCamera_to_world);
        }
    }
    return nearest;
}

br_scalar Split_NearestCarSquared(const br_vector3* pPlace) {
    br_scalar smallest = Vector3DistanceSquared((br_vector3*)pPlace, &gProgram_state.current_car.pos);
    br_scalar distance;
    int i;

    for (i = 0; Split_On() && i < gSeat_count; i++) {
        distance = Vector3DistanceSquared((br_vector3*)pPlace, &gSeat_cars[i].pos);
        if (distance < smallest) {
            smallest = distance;
        }
    }
    return smallest;
}

static int Layout(tSplit_view* pViews) {
    const br_pixelmap* whole = gSplit_whole != NULL ? gSplit_whole : gBack_screen;

    return Split_Layout(gSeat_count, whole->width, whole->height, harness_game_config.split_direction, pViews);
}

void Split_Size(int* pWidth, int* pHeight) {
    tSplit_view views[SPLIT_VIEWS];

    Layout(views);
    *pWidth = views[gSeat_active].width;
    *pHeight = views[gSeat_active].height;
}

static br_actor* NewCamera(const br_actor* pLike) {
    br_actor* camera = BrActorAllocate(BR_ACTOR_CAMERA, NULL);

    *(br_camera*)camera->type_data = *(const br_camera*)pLike->type_data;
    camera->t = pLike->t;
    // Not under the car, whose actor goes when another car is loaded
    return BrActorAdd(gUniverse_actor, camera);
}

void Split_Prepare(void) {
    int i;
    int k;

    if (gRender_screen == NULL || gCamera_list[1] == NULL) {
        return; // the automatic checks run without the screen
    }
    for (i = 0; i < gSeat_count; i++) {
        if (gSplit_back[i] == NULL) {
            gSplit_back[i] = BrPixelmapAllocateSub(gRender_screen, 0, 0, gRender_screen->width, gRender_screen->height);
            gSplit_render[i] = BrPixelmapAllocateSub(gRender_screen, 0, 0, gRender_screen->width, gRender_screen->height);
            gSplit_cameras[i][0] = NewCamera(gCamera_list[0]);
            gSplit_cameras[i][1] = NewCamera(gCamera_list[1]);
            gSplit_cameras[i][2] = NewCamera(gRearview_camera);
            gSplit_powerups[i] = malloc(gNumber_of_powerups * sizeof(tPowerup));
            if (gSplit_powerups[i] == NULL) {
                abort(); // out of memory
            }
            memcpy(gSplit_powerups[i], gPowerup_array, gNumber_of_powerups * sizeof(tPowerup));
        }
    }
    if (!gFirst_seat_changed) {
        gFirst_seat_changed = 1;
        gFirst_seat.cockpit_on = gProgram_state.cockpit_on;
        gFirst_seat.mirror_on = gProgram_state.mirror_on;
        gFirst_seat.prat_cam_on = gProgram_state.prat_cam_on;
        gFirst_seat.camera = gCamera;
        for (k = 0; k < 2; k++) {
            gFirst_seat.aspect[k] = ((br_camera*)gCamera_list[k]->type_data)->aspect;
        }
    }
    for (i = 0; i < gSeat_count; i++) {
        Seat_Enter(i);
        // Views from outside only: the cockpits are pictures as large as the screen
        gProgram_state.cockpit_on = 0;
        gProgram_state.mirror_on = 0;
        gProgram_state.prat_cam_on = 0;
        gMap_mode = 0;
        gNasty_kludgey_cockpit_variable = 1; // no change of the view at the start
        if (i > 0) {
            gRender_screen = gSplit_render[i];
            gCamera_list[0] = gSplit_cameras[i][0];
            gCamera_list[1] = gSplit_cameras[i][1];
            gRearview_camera = gSplit_cameras[i][2];
            gPowerup_array = gSplit_powerups[i];
            gNumber_of_icons = 0;
        }
        gCamera = gCamera_list[1];
        Seat_Leave();
    }
}

void Split_RaceBegins(void) {
    tDepth_effect depth = gProgram_state.current_depth_effect;
    int i;

    for (i = 0; i < gSeat_count; i++) {
        Seat_Enter(i);
        gProgram_state.current_depth_effect = depth;
        gCar_to_view = &gProgram_state.current_car;
        gOur_pos = &gSelf->t.t.translate.t;
        CAM_WHY("start of a race with a split screen");
        InitialiseExternalCamera();
        Seat_Leave();
    }
}

void Split_Finish(void) {
    int k;

    if (!gFirst_seat_changed) {
        return;
    }
    gFirst_seat_changed = 0;
    gProgram_state.cockpit_on = gFirst_seat.cockpit_on;
    gProgram_state.mirror_on = gFirst_seat.mirror_on;
    gProgram_state.prat_cam_on = gFirst_seat.prat_cam_on;
    gCamera = gFirst_seat.camera;
    for (k = 0; k < 2; k++) {
        ((br_camera*)gCamera_list[k]->type_data)->aspect = gFirst_seat.aspect[k];
    }
    AdjustRenderScreenSize();
}

void Split_Begin(int pSeat) {
    tSplit_view views[SPLIT_VIEWS];
    const tSplit_view* v = &views[pSeat];
    br_camera first = *(br_camera*)gCamera_list[1]->type_data; // the settings and the track change the first seat's
    br_pixelmap* screen = gSplit_back[pSeat];

    Layout(views);
    Seat_Enter(pSeat);
    gSplit_whole = gBack_screen;
    screen->type = gBack_screen->type;
    screen->row_bytes = gBack_screen->row_bytes;
    screen->width = v->width;
    screen->height = v->height;
    // Much of the game's own drawing code knows no base_x: the pixels start at the view
    screen->pixels = (tU8*)gBack_screen->pixels + v->y * gBack_screen->row_bytes + v->x;
    screen->base_x = 0;
    screen->base_y = 0;
    screen->origin_x = 0;
    screen->origin_y = 0;
    screen->flags &= ~(BR_PMF_LINEAR | BR_PMF_ROW_WHOLEPIXELS);
    gBack_screen = screen;
    if (gRender_screen->width != v->width || gRender_screen->height != v->height || gRender_screen->base_x != 0 || gRender_screen->base_y != 0) {
        AdjustRenderScreenSize();
    }
    gRender_screen->pixels = screen->pixels;
    gRender_screen->row_bytes = screen->row_bytes;
    gRender_screen->flags &= ~(BR_PMF_LINEAR | BR_PMF_ROW_WHOLEPIXELS);
    ((br_camera*)gCamera->type_data)->aspect = (float)v->width / (float)v->height;
    ((br_camera*)gCamera->type_data)->yon_z = first.yon_z;
    ((br_camera*)gCamera->type_data)->hither_z = first.hither_z;
    ((br_camera*)gCamera->type_data)->field_of_view = first.field_of_view;
#ifdef DETHRACE_PLATFORM_LAB
    Lab_View(gSplit_whole, v->x, v->y, v->width, v->height, 1);
#endif
}

void Split_End(void) {

#ifdef DETHRACE_PLATFORM_LAB
    Lab_View(gSplit_whole, 0, 0, 0, 0, 0);
#endif
    gRender_screen->pixels = gSplit_whole->pixels;
    gBack_screen = gSplit_whole;
    gSplit_whole = NULL;
    Seat_Leave();
}

int Split_NearestColour(int pRed, int pGreen, int pBlue, const br_pixelmap* pPalette) {
    const br_uint_32* palette = pPalette->pixels;
    int best = 0;
    int smallest = 0x7fffffff;
    int distance;
    int i;

    for (i = 0; i < 256; i++) {
        int r = (int)((palette[i] >> 16) & 0xff) - pRed;
        int g = (int)((palette[i] >> 8) & 0xff) - pGreen;
        int b = (int)(palette[i] & 0xff) - pBlue;

        distance = r * r + g * g + b * b;
        if (distance < smallest) {
            smallest = distance;
            best = i;
        }
    }
    return best;
}

int Split_PlayersColour(int pPlayer, const br_pixelmap* pPalette) {
    static const br_uint_8 colours[6][3] = { { 240, 40, 30 }, { 60, 110, 255 }, { 250, 220, 30 }, { 50, 210, 60 }, { 240, 240, 240 }, { 230, 80, 220 } };
    const br_uint_8* wanted = colours[pPlayer % 6];

    return Split_NearestColour(wanted[0], wanted[1], wanted[2], pPalette);
}

// The picture of the track with the cars on it, as large as it fits
static void DrawMap(const tSplit_view* pView) {
    const br_pixelmap* map = gCurrent_race.map_image;
    const tU8* from;
    tU8* to;
    br_vector3 at;
    tCar_spec* car;
    int width;
    int height;
    int left;
    int top;
    int size;
    int x;
    int y;
    int i;

    BrPixelmapRectangleFill(gBack_screen, pView->x, pView->y, pView->width, pView->height, 0);
    if (map == NULL || map->type != gBack_screen->type || map->width == 0 || map->height == 0) {
        return;
    }
    width = pView->width;
    height = width * map->height / map->width;
    if (height > pView->height) {
        height = pView->height;
        width = height * map->width / map->height;
    }
    left = pView->x + (pView->width - width) / 2;
    top = pView->y + (pView->height - height) / 2;
    for (y = 0; y < height; y++) {
        from = (const tU8*)map->pixels + (map->base_y + y * map->height / height) * map->row_bytes + map->base_x;
        to = (tU8*)gBack_screen->pixels + (top + y) * gBack_screen->row_bytes + left;
        for (x = 0; x < width; x++) {
            to[x] = from[x * map->width / width];
        }
    }
    size = height > 150 ? 5 : 3;
    for (i = 0; i < gNumber_of_net_players; i++) {
        car = gNet_players[i].car;
        if (car == NULL || car->knackered || gNet_players[i].wasted || car->car_master_actor->t.t.translate.t.v[0] > 500.0f) {
            continue;
        }
        BrMatrix34ApplyP(&at, &car->car_master_actor->t.t.translate.t, &gCurrent_race.map_transformation);
        x = left + (int)(at.v[0] * width / map->width);
        y = top + (int)(at.v[1] * height / map->height);
        if (x < left + size || x >= left + width - size || y < top + size || y >= top + height - size) {
            continue;
        }
        BrPixelmapRectangleFill(gBack_screen, x - size / 2 - 1, y - size / 2 - 1, size + 2, size + 2, 0);
        BrPixelmapRectangleFill(gBack_screen, x - size / 2, y - size / 2, size, size, Split_PlayersColour(Session_SeatOfPlayer(i) >= 0 ? Session_SeatOfPlayer(i) : i, gRender_palette));
    }
}

void Split_DrawRest(tU32 pTime) {
    tSplit_view views[SPLIT_VIEWS];
    int count = Layout(views);
    const tSplit_view* last = &views[count - 1];
    int width = gBack_screen->width;
    int height = gBack_screen->height;

    if (last->x > 0) {
        BrPixelmapRectangleFill(gBack_screen, views[0].width, 0, last->x - views[0].width, height, 0);
    }
    if (last->y > 0) {
        BrPixelmapRectangleFill(gBack_screen, 0, views[0].height, width, last->y - views[0].height, 0);
    }
    if (count > gSeat_count) {
        DrawMap(last);
    }
}

void Split_DrawHud(tU32 pTime) {
    int since = GetRaceTime() - gPalette_fade_time;

    // While a car is put back on its wheels the original fades the whole window. Here only this player's view goes dark.
    if (gPalette_fade_time) {
        since = since > 500 ? 1000 - since : since;
        if (since > 330) {
            BrPixelmapRectangleFill(gBack_screen, 0, 0, gBack_screen->width, gBack_screen->height, 0);
        } else if (since > 0) {
            DimRectangle(gBack_screen, 0, 0, gBack_screen->width, gBack_screen->height, 0);
            if (since > 165) {
                DimRectangle(gBack_screen, 0, 0, gBack_screen->width, gBack_screen->height, 0);
            }
        }
    }
    DrawPowerups(pTime);
    DoHeadups(pTime);
}

tHeadup_slot* Split_HeadupSlot(int pSlot) {
    static tHeadup_slot slot;
    int text = gFonts[kFont_NEWHITE].height;
    int margin = 2 + text / 4;
    int width;
    int height;

    Split_Size(&width, &height);
    memset(&slot, 0, sizeof(slot));
    slot.justification = eJust_centre;
    slot.x = width / 2;
    slot.y = height / 3;
    switch (pSlot) {
    case eHeadupSlot_cash_network:
    case eHeadupSlot_credits:
        slot.justification = eJust_left;
        slot.x = margin;
        slot.y = height - text - margin;
        break;
    case eHeadupSlot_ped_network:
    case eHeadupSlot_ped_kills:
        slot.justification = eJust_right;
        slot.x = width - margin;
        slot.y = height - text - margin;
        break;
    case eHeadupSlot_misc:
        slot.y = height / 2;
        break;
    case eHeadupSlot_fancies:
        slot.y = height / 4;
        break;
    case eHeadupSlot_timer:
    case eHeadupSlot_time_award:
        slot.y = margin;
        break;
    }
    return &slot;
}

// One line for each player, the best first. The player's own has a mark
void Split_DrawScores(void) {
    tDR_font* font = &gFonts[kFont_NEWHITE];
    int margin = 2 + font->height / 4;
    int line = font->height + 1;
    int width = gBack_screen->width / 3;
    int place;
    int i;
    static tU32 last_flash;
    static int flash;
    char text[256];
    char name[32];

    if (width < font->height * 9) {
        width = font->height * 9;
    }
    DoNetScores2(1); // puts them in order
    Flash(200, &last_flash, &flash);
    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gNet_players[i].player_status < ePlayer_status_racing) {
            continue;
        }
        place = gNet_players[i].last_score_index;
        NetScoreText(i, flash, text);
        snprintf(name, sizeof(name), "%s", gNet_players[i].player_name);
        ClipName(name, font, width - margin - DRTextWidth(font, text));
        DimRectangle(gBack_screen, 0, margin + place * line - 1, margin + width + margin, margin + place * line + line - 1, 0);
        if (i == gThis_net_player_index) {
            BrPixelmapRectangleFill(gBack_screen, 0, margin + place * line, margin - 1, font->height, Split_PlayersColour(gSeat_active, gRender_palette));
        }
        TransDRPixelmapText(gBack_screen, margin, margin + place * line, font, name, margin + width);
        TransDRPixelmapText(gBack_screen, margin + width - DRTextWidth(font, text), margin + place * line, font, text, margin + width);
    }
}

#else

int Split_On(void) {
    return 0;
}

int Split_IsPlayersCar(const tCar_spec* pCar) {
    return 0;
}

int Split_SwitchToCar(const void* pCar) {
    return 0;
}

br_matrix34* Split_NearestCamera(const br_vector3* pPlace) {
    return &gCamera_to_world;
}

void Split_Prepare(void) {
}

void Split_RaceBegins(void) {
}

void Split_Finish(void) {
}

#endif
