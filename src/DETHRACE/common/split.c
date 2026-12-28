// dethrace-wide: the split screen (split.h): where each player's picture is, and drawing one after the other. The instruments are in splithud.c,
// the pedestrians in splitpeds.c, the cockpit in splitview.c

#include "split.h"
#include "harness/text.h"

#include "gametype.h"
#include "globvars.h"

#ifdef DETHRACE_FIX_BUGS

#include "brender.h"
#include "car.h"
#include "constants.h"
#include "controls.h"
#include "displays.h"
#include "finteray.h"
#include "globvrkm.h"
#include "globvrpb.h"
#include "grafdata.h"
#include "graphics.h"
#include "harness/camtune.h"
#include "harness/config.h"
#include "harness/lab.h"
#include "init.h"
#include "loading.h"
#include "mainloop.h"
#include "netgame.h"
#include "network.h"
#include "opponent.h"
#include "pd/sys.h"
#include "pedestrn.h"
#include "powerup.h"
#include "seat.h"
#include "session.h"
#include "trig.h"
#include "utility.h"
#include "world.h"
#include <math.h>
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
SEAT_VAR static int gSplit_map;     // this player looks at the map
SEAT_VAR static int gSplit_inside;  // and sat inside the car before
static br_pixelmap* gSplit_cockpit; // where a view from inside is drawn
static int gSplit_mirror_of = -1;   // whose car's mirror the camera and the buffer are made for

#define STRETCH 1.35f   // so much wider or higher than it should be a view from inside may get; the rest is cut off
#define CUT_ABOVE 0.45f // of what is cut off
SEAT_VAR static struct {
    tU32 at;
    int hidden;
} gSplit_sight[6]; // is there a wall between the camera and the car of player n? Asked now and then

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

    return gSeat_count > 1 && gNet_mode != eNet_mode_none && !gAction_replay_mode; // the replay has the whole screen
}

int Split_InCockpit(void) {

    return Split_On() && gProgram_state.cockpit_on && gProgram_state.cockpit_image_index >= 0;
}

int Split_CanSitInside(void) {

    return !gSplit_map && gProgram_state.current_car.cockpit_images[0] != NULL;
}

int Split_NeedsCockpit(const tCar_spec* pCar) {

    return Seat_OfCar(pCar) > 0;
}

// The cameras inside belong to the car, as those of the first player
static void MoveCameras(const tCar_spec* pCar, br_actor* pParent) {
    int seat = Seat_OfCar(pCar);
    int k;

    if (seat <= 0 || gSplit_cameras[seat][0] == NULL || pParent == NULL) {
        return;
    }
    for (k = 0; k <= 2; k += 2) {
        if (gSplit_cameras[seat][k]->parent != pParent) {
            BrActorAdd(pParent, BrActorRemove(gSplit_cameras[seat][k]));
        }
    }
}

void Split_CarComes(tCar_spec* pCar) {

    MoveCameras(pCar, pCar->car_master_actor);
}

void Split_CarGoes(tCar_spec* pCar) {

    MoveCameras(pCar, gUniverse_actor);
    gSplit_mirror_of = -1;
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
    int found = 0;
    int i;

    for (i = 0; Split_On() && i < gSeat_count; i++) {
        if (Seat_IsGone(i)) {
            continue;
        }
        distance = Vector3DistanceSquared((br_vector3*)pPlace, (br_vector3*)SEAT_VALUE(br_matrix34, i, gCamera_to_world).m[3]);
        if (!found || distance < smallest) {
            found = 1;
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
        distance = Vector3DistanceSquared((br_vector3*)pPlace, &gSeat_cars[i].pos); // of somebody who has left: far away
        if (distance < smallest) {
            smallest = distance;
        }
    }
    return smallest;
}

// The views of the seats, in their order; whoever has left has none
static int Layout(tSplit_view* pViews) {
    const br_pixelmap* whole = gSplit_whole != NULL ? gSplit_whole : gBack_screen;

    return Split_Layout(Seat_CountHere(), whole->width, whole->height, harness_game_config.split_direction, pViews);
}

// Which of them is this seat's
static int ViewOf(int pSeat) {
    int view = 0;
    int i;

    for (i = 0; i < pSeat; i++) {
        view += !Seat_IsGone(i);
    }
    return Seat_IsGone(pSeat) ? 0 : view;
}

float Split_Side(int pSeat) {
    const br_pixelmap* whole = gSplit_whole != NULL ? gSplit_whole : gBack_screen;
    tSplit_view views[SPLIT_VIEWS];

    if (!Split_On()) {
        return 0.0f;
    }
    Layout(views);
    // a view of half the width has its middle at a quarter
    pSeat = ViewOf(pSeat);
    return (4.0f * views[pSeat].x + 2.0f * views[pSeat].width) / whole->width - 2.0f;
}

void Split_Size(int* pWidth, int* pHeight) {
    tSplit_view views[SPLIT_VIEWS];

    Layout(views);
    *pWidth = views[ViewOf(gSeat_active)].width;
    *pHeight = views[ViewOf(gSeat_active)].height;
}

// The original does not let the fox look at the map, nor those who run away from "it"
static int MapForbidden(void) {

    return (gCurrent_net_game->type == eNet_game_type_foxy && gThis_net_player_index == gIt_or_fox)
        || (gCurrent_net_game->type == eNet_game_type_tag && gThis_net_player_index != gIt_or_fox);
}

static int MapOpen(void) {

    return gSplit_map && !MapForbidden();
}

void Split_ToggleMap(void) {

    if (gSplit_map) {
        gSplit_map = 0;
        if (gSplit_inside) {
            ToggleCockpit();
        }
    } else if (gAction_replay_mode) {
        return;
    } else if (MapForbidden()) {
        NewTextHeadupSlot(eHeadupSlot_misc, 0, 1000, -kFont_MEDIUMHD,
            GetMiscString(gCurrent_net_game->type == eNet_game_type_foxy ? kMiscString_THE_FOX_CANNOT_DO_THAT : kMiscString_ONLY_IT_CAN_DO_THAT));
    } else {
        gSplit_inside = Split_InCockpit();
        if (gSplit_inside) {
            ToggleCockpit();
        }
        gSplit_map = 1;
    }
}

// Where the picture of the track is in a view: as large as it fits
static int MapPlace(const tSplit_view* pView, tSplit_view* pMap) {
    const br_pixelmap* map = gCurrent_race.map_image;

    if (map == NULL || map->type != gBack_screen->type || map->width == 0 || map->height == 0) {
        return 0;
    }
    pMap->width = pView->width;
    pMap->height = pMap->width * map->height / map->width;
    if (pMap->height > pView->height) {
        pMap->height = pView->height;
        pMap->width = pMap->height * map->width / map->height;
    }
    pMap->x = pView->x + (pView->width - pMap->width) / 2;
    pMap->y = pView->y + (pView->height - pMap->height) / 2;
    return 1;
}

// The world, seen while the map is open: a small picture in the upper left corner, as in the original, larger if there is room beside the map
static void Window(const tSplit_view* pView, tSplit_view* pWindow) {
    tSplit_view map;
    int margin = 4;

    pWindow->width = pView->width * 3 / 10;
    if (MapPlace(pView, &map) && map.x - pView->x - 2 * margin > pWindow->width) {
        pWindow->width = map.x - pView->x - 2 * margin;
    }
    pWindow->height = pWindow->width * 10 / 16;
    if (pWindow->height > pView->height / 2) {
        pWindow->height = pView->height / 2;
    }
    pWindow->width &= ~3;
    pWindow->height &= ~1;
    pWindow->x = pView->x + margin;
    pWindow->y = pView->y + margin;
}

void Split_RenderSize(int* pWidth, int* pHeight) {
    tSplit_view views[SPLIT_VIEWS];
    tSplit_view window;

    Layout(views);
    window = views[ViewOf(gSeat_active)];
    if (MapOpen()) {
        Window(&views[ViewOf(gSeat_active)], &window);
    }
    *pWidth = window.width;
    *pHeight = window.height;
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
        gProgram_state.cockpit_on = 0;
        gProgram_state.cockpit_image_index = 0;
        gProgram_state.which_view = gProgram_state.pending_view = eView_forward;
        gProgram_state.mirror_on = gFirst_seat.mirror_on;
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
        gSplit_map = 0;
        gSplit_inside = 0;
        MoveCameras(&gSeat_cars[i], gSeat_cars[i].car_master_actor);
        memset(gSplit_sight, 0, sizeof(gSplit_sight));
        gProgram_state.cockpit_on = 0;
        gCamera = gCamera_list[1];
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
    gSplit_mirror_of = -1;
    gProgram_state.cockpit_on = gFirst_seat.cockpit_on;
    gProgram_state.mirror_on = gFirst_seat.mirror_on;
    gProgram_state.prat_cam_on = gFirst_seat.prat_cam_on;
    gCamera = gFirst_seat.camera;
    for (k = 0; k < 2; k++) {
        ((br_camera*)gCamera_list[k]->type_data)->aspect = gFirst_seat.aspect[k];
    }
    AdjustRenderScreenSize();
}

void Split_ReplayBegins(void) {

    if (gSeat_count < 2) {
        return;
    }
    AdjustRenderScreenSize();
    gRender_screen->row_bytes = gBack_screen->row_bytes;
    gRender_screen->flags &= ~(BR_PMF_LINEAR | BR_PMF_ROW_WHOLEPIXELS);
    ((br_camera*)gCamera->type_data)->aspect = (float)gRender_screen->width / (float)gRender_screen->height;
}

// The picture of the track
static void DrawMap(const tSplit_view* pMap) {
    const br_pixelmap* map = gCurrent_race.map_image;
    const tU8* from;
    tU8* to;
    int x;
    int y;

    for (y = 0; y < pMap->height; y++) {
        from = (const tU8*)map->pixels + (map->base_y + y * map->height / pMap->height) * map->row_bytes + map->base_x;
        to = (tU8*)gBack_screen->pixels + (pMap->y + y) * gBack_screen->row_bytes + pMap->x;
        for (x = 0; x < pMap->width; x++) {
            to[x] = from[x * map->width / pMap->width];
        }
    }
}

// Where something is on it. 0 = too near to the edge, or beyond
static int OnMap(const tSplit_view* pMap, const br_vector3* pPlace, int pMargin, int* pX, int* pY) {
    const br_pixelmap* map = gCurrent_race.map_image;
    br_vector3 at;

    BrMatrix34ApplyP(&at, (br_vector3*)pPlace, &gCurrent_race.map_transformation);
    *pX = pMap->x + (int)(at.v[0] * pMap->width / map->width);
    *pY = pMap->y + (int)(at.v[1] * pMap->height / map->height);
    return *pX >= pMap->x + pMargin && *pX < pMap->x + pMap->width - pMargin && *pY >= pMap->y + pMargin && *pY < pMap->y + pMap->height - pMargin;
}

// A checkpoint blinks. The race file has its place in the picture
static void MarkCheckpoint(const tSplit_view* pMap, int pIndex, tU32 pTime) {
    const br_pixelmap* map = gCurrent_race.map_image;
    const tCheckpoint* cp;

    if (pIndex < 0 || pIndex >= gCurrent_race.check_point_count || gRace_file_version <= 0 || (pTime & 0x100) != 0) {
        return;
    }
    cp = &gCurrent_race.checkpoints[pIndex];
    DimRectangle(gBack_screen, pMap->x + MAX(cp->map_left[0], 0) * pMap->width / map->width, pMap->y + MAX(cp->map_top[0], 0) * pMap->height / map->height,
        pMap->x + MIN(cp->map_right[0], map->width) * pMap->width / map->width, pMap->y + MIN(cp->map_bottom[0], map->height) * pMap->height / map->height, 0);
}

// The computer's cars, where they are to be found
static void MarkOpponents(const tSplit_view* pMap) {
    int size = pMap->height > 150 ? 4 : 2;
    int cat;
    int i;
    int x;
    int y;

    for (cat = eVehicle_opponent; cat <= eVehicle_rozzer; cat++) {
        for (i = 0; i < GetCarCount(cat); i++) {
            const tCar_spec* car = GetCarSpec(cat, i);

            if (!car->knackered && OnMap(pMap, &car->car_master_actor->t.t.translate.t, size, &x, &y)) {
                if (GameType_IsKing(car)) {
                    BrPixelmapRectangleFill(gBack_screen, x - size, y - size, 2 * size, 2 * size, 0);
                }
                BrPixelmapRectangleFill(gBack_screen, x - size / 2, y - size / 2, size, size, cat == eVehicle_rozzer ? 132 : 52);
            }
        }
    }
}

// The cars, each with a line in the direction it points to. pOwn: the player who looks (theirs blinks, and what only they may know is there too), or -1
static void MarkMap(const tSplit_view* pMap, int pOwn, tU32 pTime) {
    br_matrix34* car_to_world;
    br_vector3 place;
    br_vector3 ahead;
    float length;
    tCar_spec* car;
    int size = pMap->height > 150 ? 5 : 3;
    int colour;
    int flags;
    int x;
    int y;
    int i;
    int k;

    if (pOwn >= 0 && gCurrent_net_game->type == eNet_game_type_checkpoint) {
        flags = gNet_players[pOwn].score;
        for (i = 0; i < gCurrent_race.check_point_count; i++) {
            if (flags & (1 << i)) {
                MarkCheckpoint(pMap, i, pTime);
            }
        }
    } else if (pOwn >= 0 && GameType_InOrder() && gNet_players[pOwn].score >= 0 && gCurrent_race.check_point_count > 0) {
        MarkCheckpoint(pMap, gNet_players[pOwn].score % gCurrent_race.check_point_count, pTime);
    }
    if ((gCurrent_net_game->options.show_powerups_on_map || gShow_peds_on_map) && (pTime & 0x100) == 0) {
        for (i = 0; i < GetPedCount(); i++) {
            k = GetPedPosition(i, &place);
            if (k != 0 && (k < 0 ? gCurrent_net_game->options.show_powerups_on_map : gShow_peds_on_map) && OnMap(pMap, &place, 2, &x, &y)) {
                BrPixelmapRectangleFill(gBack_screen, x, y, size > 3 ? 2 : 1, size > 3 ? 2 : 1, k < 0 ? 4 : 52);
            }
        }
    }
    MarkOpponents(pMap);
    for (i = 0; i < gNumber_of_net_players; i++) {
        car = gNet_players[i].car;
        if (car == NULL || car->knackered || gNet_players[i].wasted || car->car_master_actor->t.t.translate.t.v[0] > 500.0f) {
            continue;
        }
        if (!OnMap(pMap, &car->car_master_actor->t.t.translate.t, size * 2, &x, &y)) {
            continue;
        }
        colour = Split_PlayersColour(Session_SeatOfPlayer(i) >= 0 ? Session_SeatOfPlayer(i) : i, gRender_palette);
        // a car looks along -z
        car_to_world = &car->car_master_actor->t.t.mat;
        ahead.v[0] = -(car_to_world->m[2][0] * gCurrent_race.map_transformation.m[0][0] + car_to_world->m[2][1] * gCurrent_race.map_transformation.m[1][0] + car_to_world->m[2][2] * gCurrent_race.map_transformation.m[2][0]);
        ahead.v[1] = -(car_to_world->m[2][0] * gCurrent_race.map_transformation.m[0][1] + car_to_world->m[2][1] * gCurrent_race.map_transformation.m[1][1] + car_to_world->m[2][2] * gCurrent_race.map_transformation.m[2][1]);
        length = sqrtf(ahead.v[0] * ahead.v[0] + ahead.v[1] * ahead.v[1]);
        for (k = 0; length > 0.0f && k <= size + 1; k++) {
            BrPixelmapRectangleFill(gBack_screen, x + (int)floorf(ahead.v[0] / length * k + 0.5f), y + (int)floorf(ahead.v[1] / length * k + 0.5f), size > 3 ? 2 : 1, size > 3 ? 2 : 1, colour);
        }
        BrPixelmapRectangleFill(gBack_screen, x - size / 2 - 1, y - size / 2 - 1, size + 2, size + 2, 0);
        if (i != pOwn || (pTime & 0x100) != 0) {
            BrPixelmapRectangleFill(gBack_screen, x - size / 2, y - size / 2, size, size, colour);
        }
    }
}

// gBack_screen is this part of the whole screen from here on
static void DrawIn(const tSplit_view* pPlace) {
    br_pixelmap* screen = gSplit_back[gSeat_active];

    screen->type = gSplit_whole->type;
    screen->row_bytes = gSplit_whole->row_bytes;
    screen->width = pPlace->width;
    screen->height = pPlace->height;
    // Much of the game's own drawing code knows no base_x: the pixels start at the view
    screen->pixels = (tU8*)gSplit_whole->pixels + pPlace->y * gSplit_whole->row_bytes + pPlace->x;
    screen->base_x = 0;
    screen->base_y = 0;
    screen->origin_x = 0;
    screen->origin_y = 0;
    screen->flags &= ~(BR_PMF_LINEAR | BR_PMF_ROW_WHOLEPIXELS);
    gBack_screen = screen;
}

static void Enter(int pSeat) {
    tSplit_view views[SPLIT_VIEWS];
    const tSplit_view* v = &views[ViewOf(pSeat)];

    Layout(views);
    Seat_Enter(pSeat);
    gSplit_whole = gBack_screen;
#ifdef DETHRACE_PLATFORM_LAB
    Lab_View(gSplit_whole, v->x, v->y, v->width, v->height, 1);
#endif
    DrawIn(v);
}

void Split_BeginOver(int pSeat) {

    Enter(pSeat);
}

// gBack_screen is the picture for the view from inside, with all that DrawView needs
static void DrawInside(int pSeat) {
    br_pixelmap* screen;

    if (gSplit_cockpit != NULL && (gSplit_cockpit->width != gSplit_whole->width || gSplit_cockpit->height != gSplit_whole->height)) {
        BrPixelmapFree(gSplit_cockpit);
        gSplit_cockpit = NULL;
    }
    if (gSplit_cockpit == NULL) {
        gSplit_cockpit = BrPixelmapAllocate(gSplit_whole->type, gSplit_whole->width, gSplit_whole->height, NULL, BR_PMAF_NORMAL);
    }
    screen = gSplit_back[pSeat];
    screen->row_bytes = gSplit_cockpit->row_bytes;
    screen->width = gSplit_cockpit->width;
    screen->height = gSplit_cockpit->height;
    screen->pixels = gSplit_cockpit->pixels;
#ifdef DETHRACE_PLATFORM_LAB
    Lab_View(gSplit_whole, 0, 0, 0, 0, 0);
#endif
    AdjustRenderScreenSize();
    gRender_screen->pixels = screen->pixels;
    gRender_screen->row_bytes = screen->row_bytes;
    gRender_screen->flags &= ~(BR_PMF_LINEAR | BR_PMF_ROW_WHOLEPIXELS);
    if (gProgram_state.mirror_on && gSplit_mirror_of != pSeat) {
        ReinitialiseRearviewCamera(); // there is one buffer, as large as this car's mirror
        gSplit_mirror_of = pSeat;
    }
    SwitchCarActor(&gProgram_state.current_car, gProgram_state.current_car.car_actor_count - 1);
}

// It is complete: into the view
static void ShowInside(void) {
    tSplit_view views[SPLIT_VIEWS];
    const tSplit_view* v = &views[ViewOf(gSeat_active)];
    const br_pixelmap* from = gSplit_cockpit;
    float width = from->width;
    float height = from->height;
    int left;
    int top;
    int x;
    int y;

    Layout(views);
    DrawIn(v);
#ifdef DETHRACE_PLATFORM_LAB
    Lab_View(gSplit_whole, v->x, v->y, v->width, v->height, 1);
#endif
    if (v->width * height > v->height * width) {
        height = MIN(height, v->height * width / v->width * STRETCH);
    } else {
        width = MIN(width, v->width * height / v->height * STRETCH);
    }
    left = (int)((from->width - width) / 2.0f);
    top = (int)((from->height - height) * CUT_ABOVE);
    for (y = 0; y < v->height; y++) {
        const tU8* line = (const tU8*)from->pixels + (top + (int)((y + 0.5f) * height / v->height)) * from->row_bytes + left;
        tU8* to = (tU8*)gBack_screen->pixels + y * gBack_screen->row_bytes;
        tU32 step = (tU32)(width * 65536.0f / v->width);
        tU32 at = step / 2;

        for (x = 0; x < v->width; x++, at += step) {
            to[x] = line[at >> 16];
        }
    }
    SwitchCarActor(&gProgram_state.current_car, gProgram_state.current_car.car_actor_count - 2);
}

void Split_Begin(int pSeat) {
    tSplit_view views[SPLIT_VIEWS];
    tSplit_view window;
    tSplit_view map;
    const tSplit_view* v = &views[ViewOf(pSeat)];
    br_camera first = *(br_camera*)gCamera_list[1]->type_data; // the settings and the track change the first seat's
    br_pixelmap* screen;

    Layout(views);
    Enter(pSeat);
    if (Split_InCockpit()) {
        DrawInside(pSeat);
        return;
    }
    if (MapOpen()) {
        // the map now, the world in a corner of it, and then the marks (Split_DrawHud)
        window.x = window.y = 0;
        window.width = v->width;
        window.height = v->height;
        BrPixelmapRectangleFill(gBack_screen, 0, 0, v->width, v->height, 0);
        if (MapPlace(&window, &map)) {
            DrawMap(&map);
        }
        Window(v, &window);
        BrPixelmapRectangleFill(gBack_screen, window.x - v->x - 1, window.y - v->y - 1, window.width + 2, window.height + 2, 0);
        DrawIn(&window);
        v = &window;
    }
    screen = gBack_screen;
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

void Split_DrawRest(tU32 pTime) {
    tSplit_view views[SPLIT_VIEWS];
    int count = Layout(views);
    const tSplit_view* last = &views[count - 1];
    tSplit_view map;
    int width = gBack_screen->width;
    int height = gBack_screen->height;

    if (last->x > 0) {
        BrPixelmapRectangleFill(gBack_screen, views[0].width, 0, last->x - views[0].width, height, 0);
    }
    if (last->y > 0) {
        BrPixelmapRectangleFill(gBack_screen, 0, views[0].height, width, last->y - views[0].height, 0);
    }
    if (count > Seat_CountHere()) {
        BrPixelmapRectangleFill(gBack_screen, last->x, last->y, last->width, last->height, 0);
        if (MapPlace(last, &map)) {
            DrawMap(&map);
            MarkMap(&map, -1, pTime);
        }
    }
}

// Is the way from the camera to this player's car free? Not asked in every frame: that is a search through the track
static int InSight(int pPlayer, const br_vector3* pPlace, tU32 pTime) {
    br_vector3 from;
    br_vector3 way;
    br_vector3 normal;
    br_scalar t;
    br_material* material;

    if (gSplit_sight[pPlayer].at == 0 || pTime - gSplit_sight[pPlayer].at > 150) {
        BrVector3Copy(&from, (br_vector3*)gCamera_to_world.m[3]);
        BrVector3Sub(&way, pPlace, &from);
        FindFace(&from, &way, &normal, &t, &material);
        gSplit_sight[pPlayer].at = pTime;
        gSplit_sight[pPlayer].hidden = t < 1.0f;
    }
    return !gSplit_sight[pPlayer].hidden;
}

// A triangle that points to where the player should look, up = straight on
static void DrawArrow(float pX, float pZ, int pColour) {
    float length = sqrtf(pX * pX + pZ * pZ);
    float along;
    float across;
    int size = gBack_screen->height / 30 + 3;
    int cx = gBack_screen->width / 2;
    int cy = size + gFonts[kFont_NEWHITE].height / 2;
    int border;
    int x;
    int y;

    if (length < 0.01f) {
        return;
    }
    pX /= length;
    pZ /= length;
    for (border = 1; border >= 0; border--) {
        for (y = -size - 2; y <= size + 2; y++) {
            for (x = -size - 2; x <= size + 2; x++) {
                along = x * pX + y * pZ;
                across = fabsf(x * pZ - y * pX);
                if (along >= -size * 0.7f - border && along + across * 1.9f <= size + border * 2.2f) {
                    BrPixelmapPixelSet(gBack_screen, cx + x, cy + y, border ? 0 : pColour);
                }
            }
        }
    }
}

// The others' names over their cars, and in tag and fox games an arrow to the one to be caught
static void DrawOthers(tU32 pTime) {
    const br_camera* camera = gCamera->type_data;
    tDR_font* font = &gFonts[kFont_NEWHITE];
    float up = tanf(BrAngleToRadian(camera->field_of_view) / 2.0f);
    float nearest = 0.0f;
    float distance;
    float x;
    float y;
    float z;
    br_vector3 place;
    br_vector3 way;
    br_vector3 to = { { 0.0f, 0.0f, 0.0f } };
    tCar_spec* car;
    char name[32];
    int target = -1;
    int width;
    int left;
    int top;
    int order[COUNT_OF(gNet_players)];
    float far_off[COUNT_OF(gNet_players)];
    int i;
    int k;
    int n;

    // the far ones first, so the name of the nearest lies on top
    for (n = 0; n < gNumber_of_net_players; n++) {
        car = gNet_players[n].car;
        far_off[n] = car != NULL ? Vector3DistanceSquared(&car->car_master_actor->t.t.translate.t, (br_vector3*)gCamera_to_world.m[3]) : 0.0f;
        for (k = n; k > 0 && far_off[order[k - 1]] < far_off[n]; k--) {
            order[k] = order[k - 1];
        }
        order[k] = n;
    }
    for (n = 0; n < gNumber_of_net_players; n++) {
        i = order[n];
        car = gNet_players[i].car;
        if (i == gThis_net_player_index || car == NULL || car->knackered || gNet_players[i].wasted || car->car_master_actor->t.t.translate.t.v[0] > 500.0f) {
            continue;
        }
        BrVector3Copy(&place, &car->car_master_actor->t.t.translate.t);
        BrVector3Sub(&way, &place, (br_vector3*)gCamera_to_world.m[3]);
        distance = BrVector3LengthSquared(&way);
        if ((gCurrent_net_game->type == eNet_game_type_foxy && i == gIt_or_fox)
            || (gCurrent_net_game->type == eNet_game_type_tag && gThis_net_player_index == gIt_or_fox && (target < 0 || distance < nearest))) {
            target = i;
            nearest = distance;
            to = way;
        }
        if (distance > 60.0f * 60.0f || Split_InCockpit()) { // from inside the picture is cut and stretched
            continue;
        }
        way.v[1] += car->bounds[1].max.v[1] / WORLD_SCALE + 0.15f;
        place.v[1] += 0.1f;
        x = BrVector3Dot(&way, (br_vector3*)gCamera_to_world.m[0]);
        y = BrVector3Dot(&way, (br_vector3*)gCamera_to_world.m[1]);
        z = -BrVector3Dot(&way, (br_vector3*)gCamera_to_world.m[2]);
        if (z < 0.5f) {
            continue;
        }
        snprintf(name, sizeof(name), "%s", gNet_players[i].player_name);
        width = DRTextWidth(font, name);
        left = (int)(gBack_screen->width * 0.5f * (1.0f + x / (z * up * camera->aspect))) - width / 2;
        top = (int)(gBack_screen->height * 0.5f * (1.0f - y / (z * up))) - font->height - 2;
        if (left < 0 || left + width + 2 > gBack_screen->width || top < 3 || top + font->height + 3 > gBack_screen->height || !InSight(i, &place, pTime)) {
            continue;
        }
        DimRectangle(gBack_screen, left - 2, top - 1, left + width + 2, top + font->height + 1, 0);
        BrPixelmapRectangleFill(gBack_screen, left - 2, top + font->height + 1, width + 4, 1 + font->height / 8,
            Split_PlayersColour(Session_SeatOfPlayer(i) >= 0 ? Session_SeatOfPlayer(i) : i, gRender_palette));
        TransDRPixelmapText(gBack_screen, left, top, font, name, gBack_screen->width);
    }
    if (target >= 0 && !gNet_players[gThis_net_player_index].wasted && !gProgram_state.current_car.knackered) {
        // along the ground: the camera looks down a little
        x = gCamera_to_world.m[0][0];
        z = gCamera_to_world.m[0][2];
        distance = sqrtf(x * x + z * z);
        if (distance > 0.01f) {
            x /= distance;
            z /= distance;
            // to the right, and towards the camera
            DrawArrow(to.v[0] * x + to.v[2] * z, -to.v[0] * z + to.v[2] * x, Split_PlayersColour(Session_SeatOfPlayer(target) >= 0 ? Session_SeatOfPlayer(target) : target, gRender_palette));
        }
    }
}

void Split_DrawHud(tU32 pTime) {
    int since = GetRaceTime() - gPalette_fade_time;
    tSplit_view views[SPLIT_VIEWS];
    tSplit_view view;
    tSplit_view map;
    int map_open = MapOpen();
    int inside = Split_InCockpit();

    if (inside) {
        DoDamageScreen(pTime);
        DoInstruments(pTime);
        DoSteeringWheel(pTime);
        ShowInside();
    }
    if (map_open) {
        Layout(views);
        DrawIn(&views[ViewOf(gSeat_active)]);
        view.x = view.y = 0;
        view.width = gBack_screen->width;
        view.height = gBack_screen->height;
        if (MapPlace(&view, &map)) {
            MarkMap(&map, gThis_net_player_index, pTime);
        }
    }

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
    if (!map_open) {
        DrawOthers(pTime);
        if (!inside) {
            DoSplitInstruments(pTime);
            DoDamageScreen(pTime);
        }
        DrawPowerups(pTime);
    }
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
    int width = gBack_screen->width / 4;
    int most = 0;
    int place;
    int i;
    static tU32 last_flash;
    static int flash;
    char text[256];
    char name[32];

    if (MapOpen()) {
        return; // the world is where they would be
    }
    // as wide as the names need
    for (i = 0; i < gNumber_of_net_players; i++) {
        most = MAX(most, DRTextWidth(font, gNet_players[i].player_name));
    }
    width = MAX(width, most + font->height + DRTextWidth(font, "00:00"));
    width = MIN(width, gBack_screen->width / 2 - 2 * margin);
    DoNetScores2(1); // puts them in order
    Flash(200, &last_flash, &flash);
    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gNet_players[i].player_status < ePlayer_status_racing) {
            continue;
        }
        place = gNet_players[i].last_score_index;
        if (Seat_IsGone(Session_SeatOfPlayer(i))) {
            Text_Copy(text, sizeof(text), "LEFT");
        } else {
            NetScoreText(i, flash, text, sizeof(text));
        }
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

float Split_Side(int pSeat) {
    return 0.0f;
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

void Split_ReplayBegins(void) {
}

int Split_InCockpit(void) {
    return 0;
}

int Split_CanSitInside(void) {
    return 0;
}

int Split_NeedsCockpit(const tCar_spec* pCar) {
    return 0;
}

void Split_CarComes(tCar_spec* pCar) {
}

void Split_CarGoes(tCar_spec* pCar) {
}

#endif
