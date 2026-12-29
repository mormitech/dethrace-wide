// mormiRace: snow and rain in the 3D world (weather.h)

#include "weather.h"

#include "brender.h"
#include "brucetrk.h"
#include "finteray.h"
#include "globvars.h"
#include "globvrpb.h"
#include "graphics.h"
#include "harness/config.h"
#include "harness/os.h"
#include "network.h"
#include "pd/sys.h"
#include "raycast.h"
#include "spark.h"
#include "split.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// Snow in the 3D world.
//
// Every flake has a fixed place in the world, repeated every "box size" in all three directions. Only the copy inside the box in
// front of the camera is drawn. Driving therefore moves the camera through the flakes: they come towards it, grow and pass by, and
// a flake that leaves the box behind the camera is the one that appears at the far side. The number of flakes is constant, whatever
// the size of the map, and there is nothing to create, delete or keep up to date per flake.
//
// Three boxes lie in each other: a small one with the flakes close to the camera, and two bigger, thinner ones that give the depth.
// 1 world unit is 6.9 metres.

typedef struct {
    int first; // in gFlakes
    int count;
    float size;  // edge of the box
    float ahead; // how far in front of the camera its centre is, as a part of the size
    float flake; // diameter of a flake
    float fall;  // units per second
} tSnow_box;

typedef struct {
    float x, y, z; // place in the box, 0..1
    float phase;
    float reach; // how far away it is still drawn, as a part of the box: makes the snow thin out instead of ending at a wall
    float scale; // of the flake's diameter
} tFlake;

#define SNOW_BOXES 3
#define SNOW_FLAKES (800 + 2400 + 3200)
#define SNOW_FALL_CLASSES 4  // flakes fall at one of this many speeds
#define SNOW_NEAREST 0.22f   // nothing closer to the camera than this: one flake would fill the view
#define SNOW_SHUTTER 0.018f  // seconds a flake is "exposed": at speed it becomes a short streak
#define SNOW_STREAK_LENGTH 3 // at most this many diameters
#define SNOW_MAX_PIXELS 24

static const tSnow_box gSnow_boxes[SNOW_BOXES] = {
    { 0, 800, 2.6f, 0.40f, 0.0055f, 0.30f },
    { 800, 2400, 7.5f, 0.42f, 0.0085f, 0.33f },
    { 3200, 3200, 19.0f, 0.44f, 0.0170f, 0.36f },
};

// Rain uses the same places as the snow, but falls fast and is drawn as streaks: where the drop was a moment ago, seen from the moving
// camera, to where it is now. Driving therefore leans it towards you.
#define RAIN_SHUTTER 0.045f // seconds a drop is "exposed": the length of the streak
#define RAIN_WIDTH 0.0024f  // of a streak; at least one pixel of the original mode, at most three

static const tSnow_box gRain_boxes[SNOW_BOXES] = {
    { 0, 500, 2.6f, 0.40f, RAIN_WIDTH, 1.45f },
    { 800, 2300, 7.5f, 0.42f, RAIN_WIDTH, 1.55f },
    { 3200, 3200, 17.0f, 0.44f, RAIN_WIDTH, 1.65f },
};

// The weather belongs to the race: what falls, how far it has fallen and the wind are the same for all players, who see the same flakes
// from different places. Only what depends on the camera is kept per seat: its speed, for the streaks, and the shelter around it.
int gWeather = eWeather_none;
static int gWeather_count; // changes with every WeatherSet: what a seat knows from before is out of date
SEAT_VAR static int gWeather_count_seen;
static int gWeather_chosen;  // by a developer: it stays for the next races
static int gWeather_falling; // it has moved since WeatherSet
static float gWeather_dt;    // seconds since the frame before

static tFlake gFlakes[SNOW_FLAKES];
static int gFlakes_ready = 0;
static float gSnow_drift[SNOW_BOXES][SNOW_FALL_CLASSES][3]; // how far the snow has fallen and blown, within the box size
static float gSnow_wind[2];
static tU32 gSnow_last_time;
SEAT_VAR static br_vector3 gSnow_last_camera;
SEAT_VAR static float gSnow_camera_speed[3];
SEAT_VAR static int gSnow_have_camera = 0;

// The highest surface of the track in the cells around the camera, a floor or a ceiling: snow does not fall below it, so it stays out of tunnels
// and does not fall through bridges. A cell belongs to a fixed place in the world and is looked at once, when it comes near.
#define COVER_CELLS 24
#define COVER_CELL_SIZE 1.0f
#define COVER_RAYS_PER_FRAME 3
#define COVER_HEIGHT 12.0f // rays start this high above the camera
#define COVER_NONE (-1.0e6f)
#define CEILING_SLACK 0.75f

typedef struct {
    int x, z;
    int known;
    float camera_y; // the height the ray started from depends on it
    float top;
} tCover;

SEAT_VAR static tCover gCover[COVER_CELLS][COVER_CELLS];
SEAT_VAR static int gCover_next = 0;

static int WrapIndex(int pI) {
    int r = pI % COVER_CELLS;

    return r < 0 ? r + COVER_CELLS : r;
}

static float WrapFloat(float pV, float pSize) {

    return pV - pSize * floorf(pV / pSize);
}

static void InitFlakes(void) {
    // a private random generator, so the game's own rand() sequence stays untouched
    tU32 seed = 20261224u;
    float v[6];
    int i;
    int k;

    for (i = 0; i < SNOW_FLAKES; i++) {
        for (k = 0; k < 6; k++) {
            seed = seed * 1664525u + 1013904223u;
            v[k] = (float)(seed >> 8) / 16777216.0f;
        }
        gFlakes[i].x = v[0];
        gFlakes[i].y = v[1];
        gFlakes[i].z = v[2];
        gFlakes[i].phase = v[3];
        gFlakes[i].reach = v[4];
        gFlakes[i].scale = v[5];
        gFlakes[i].phase *= 6.2831853f;
        gFlakes[i].reach = 0.62f + 0.38f * gFlakes[i].reach;
        gFlakes[i].scale = 0.7f + 0.7f * gFlakes[i].scale * gFlakes[i].scale;
    }
    gFlakes_ready = 1;
}

// The winter tracks, and how likely snow is there, in percent. On all others it may rain
static const struct {
    const char* file;
    int snow;
} gWinter_tracks[] = {
    { "ICE.TXT", 50 },    // Fridge Racer
    { "NETICE.TXT", 50 }, // the same for several players
    { "ICE2.TXT", 50 },   // Chiller
    { "ICE3.TXT", 100 },  // Slalom Slayfest
};
#define RAIN_CHANCE 20

int WeatherOfTrack(const char* pTrack_file, int pRoll) {
    int i;

    for (i = 0; i < COUNT_OF(gWinter_tracks); i++) {
        if (strcasecmp(pTrack_file, gWinter_tracks[i].file) == 0) {
            return pRoll < gWinter_tracks[i].snow ? eWeather_snow : eWeather_none;
        }
    }
    return pRoll < RAIN_CHANCE ? eWeather_rain : eWeather_none;
}

// 0 to 99. Not with the game's rand(): the rest of the race would be another one
static int Roll(void) {
#ifdef DETHRACE_PLATFORM_LAB
    const char* roll = getenv("LAB_WEATHER");

    return roll != NULL ? atoi(roll) : 100; // dry, or two drives could not be compared
#else
    static tU32 seed;

    if (seed == 0) {
        seed = (tU32)time(NULL) * 2654435761u;
    }
    seed = seed * 1664525u + 1013904223u + PDGetTotalTime();
    return (int)((seed >> 16) % 100);
#endif
}

void WeatherRaceBegins(void) {

    gWeather_count++; // another track: the roofs of the last one are gone
    if (gNet_mode == eNet_mode_client || (gWeather_chosen && harness_game_config.developer)) {
        return;
    }
    gWeather_chosen = 0;
    WeatherIs(WeatherOfTrack(gProgram_state.track_file_name, Roll()));
}

void WeatherSet(int pWeather) {
    tNet_message* message;

    if (gNet_mode == eNet_mode_client) { // the host has the weather, and sends it to everybody with its clock
        message = NetBuildMessage(NETMSGID_WEATHER, 0);
        if (message != NULL) {
            message->contents.data.weather.weather = pWeather;
            NetGuaranteedSendMessageToHost(gCurrent_net_game, message, NULL);
        }
        return;
    }
    gWeather_chosen = 1;
    WeatherIs(pWeather);
}

void WeatherIs(int pWeather) {

    if (pWeather == gWeather) {
        return;
    }
#ifdef DETHRACE_PLATFORM_LAB
    printf("weather %d at %.1f s\n", pWeather, (PDGetTotalTime() - gRace_start) / 1000.0);
#endif
    gWeather = pWeather;
    gWeather_falling = 0;
    gWeather_count++;
}

// The faces of the track have one side. The roof of many tunnels is only there from below, so a ray that comes from above goes through it and
// finds the road. This one goes up from there. COVER_NONE if there is nothing.
static float CeilingAbove(const br_vector3* pFloor) {
    tTrack_spec* track = &gProgram_state.track_spec;
    br_vector3 from;
    br_vector3 way;
    tU8 cx;
    tU8 cz;
    int x;
    int z;

    BrVector3Copy(&from, pFloor);
    from.v[1] += 0.1f;
    BrVector3Set(&way, 0.0f, COVER_HEIGHT, 0.0f);
    XZToColumnXZ(&cx, &cz, from.v[0], from.v[2], track);
    gNearest_T = 100.0f;
    for (z = cz - 1; z <= cz + 1; z++) {
        for (x = cx - 1; x <= cx + 1; x++) {
            if (x >= 0 && z >= 0 && x < track->ncolumns_x && z < track->ncolumns_z && track->columns[z][x] != NULL) {
                DRSceneRayPick2D(track->columns[z][x], &from, &way, FindHighestCallBack__finteray);
            }
        }
    }
    return gNearest_T <= 1.0f ? from.v[1] + gNearest_T * COVER_HEIGHT : COVER_NONE;
}

static float CoverAt(float pX, float pCamera_y, float pZ) {
    br_vector3 from;
    float ceiling;

    BrVector3Set(&from, pX, pCamera_y + COVER_HEIGHT, pZ);
    from.v[1] = FindYVerticallyBelow(&from);
    if (from.v[1] < COVER_NONE) {
        return COVER_NONE; // outside the track
    }
    ceiling = CeilingAbove(&from);
    // roofs are not level within a cell, and nobody sees what is right above one that has no upper side
    return ceiling > from.v[1] ? ceiling + CEILING_SLACK : from.v[1];
}

static float CoverOfCell(int pX, int pZ, float pCamera_y) {
    static const float places[5][2] = { { 0.5f, 0.5f }, { 0.1f, 0.1f }, { 0.9f, 0.9f }, { 0.1f, 0.9f }, { 0.9f, 0.1f } };
    float top = COVER_NONE;
    int i;

    // At the wall of a tunnel the middle of the cell can be in the rock, where there is nothing to find
    for (i = 0; i < 5 && top == COVER_NONE; i++) {
        top = CoverAt((pX + places[i][0]) * COVER_CELL_SIZE, pCamera_y, (pZ + places[i][1]) * COVER_CELL_SIZE);
    }
    return top;
}

#ifdef DETHRACE_PLATFORM_LAB
// For all points of the opponents' paths of this track: is there a roof, seen from above only, and with the ceilings
void WeatherCoverReport(void) {
    int i;
    int above = 0;
    int both = 0;
    int n = gProgram_state.AI_vehicles.number_of_path_nodes;

    for (i = 0; i < n; i++) {
        const br_vector3* p = &gProgram_state.AI_vehicles.path_nodes[i].p;
        br_vector3 from;
        float top;
        float cover;

        BrVector3Set(&from, p->v[0], p->v[1] + 0.5f + COVER_HEIGHT, p->v[2]);
        top = FindYVerticallyBelow(&from);
        cover = CoverAt(p->v[0], p->v[1] + 0.5f, p->v[2]);
        above += top > p->v[1] + 0.75f;
        both += cover > p->v[1] + 0.75f;
        if (cover > p->v[1] + 0.75f && top <= p->v[1] + 0.75f) {
            printf("cover: only a ceiling %.1f above %.1f, %.1f, %.1f\n", cover - p->v[1], p->v[0], p->v[1], p->v[2]);
        }
    }
    printf("cover: %s: %d points, roof from above %d, with ceilings %d\n", gCurrent_race.track_file_name, n, above, both);
    for (i = 0; i < gProgram_state.special_volume_count; i++) {
        const tSpecial_volume* v = &gProgram_state.special_volumes[i];

        if (v->engine_noise_index == 1 && !v->no_mat) {
            br_vector3 from;

            BrVector3Set(&from, v->mat.m[3][0], v->mat.m[3][1] + COVER_HEIGHT, v->mat.m[3][2]);
            printf("cover: volume at %.1f, %.1f, %.1f: from above %.1f, with ceilings %.1f\n", v->mat.m[3][0], v->mat.m[3][1], v->mat.m[3][2], FindYVerticallyBelow(&from),
                CoverAt(v->mat.m[3][0], v->mat.m[3][1], v->mat.m[3][2]));
        }
    }
    printf("cover: at -84.06, -14.57, 20.47: %.2f\n", CoverAt(-84.06f, -14.57f, 20.47f));
}
#endif

void WeatherUpdate(br_matrix34* pCamera_to_world) {
    SEAT_VAR static void* last_columns = NULL;
    int rays = COVER_RAYS_PER_FRAME;
    int cx;
    int cz;
    int i;

    if (gWeather == eWeather_none || gProgram_state.track_spec.columns == NULL) {
        return;
    }
    if (gWeather_count_seen != gWeather_count || last_columns != (void*)gProgram_state.track_spec.columns) {
        if (gWeather_count_seen != gWeather_count) {
            gSnow_have_camera = 0;
        }
        gWeather_count_seen = gWeather_count;
        last_columns = (void*)gProgram_state.track_spec.columns;
        memset(gCover, 0, sizeof(gCover));
    }
    cx = (int)floorf(pCamera_to_world->m[3][0] / COVER_CELL_SIZE);
    cz = (int)floorf(pCamera_to_world->m[3][2] / COVER_CELL_SIZE);
    // the camera's own cell first, then the others in turn
    for (i = -1; i < COVER_CELLS * COVER_CELLS && rays > 0; i++) {
        int x = cx;
        int z = cz;
        tCover* c;

        if (i >= 0) {
            x += gCover_next % COVER_CELLS - COVER_CELLS / 2;
            z += gCover_next / COVER_CELLS - COVER_CELLS / 2;
            gCover_next = (gCover_next + 1) % (COVER_CELLS * COVER_CELLS);
        }
        c = &gCover[WrapIndex(z)][WrapIndex(x)];
        if (!c->known || c->x != x || c->z != z || fabsf(c->camera_y - pCamera_to_world->m[3][1]) > COVER_HEIGHT * 0.5f) {
            c->x = x;
            c->z = z;
            c->known = 1;
            c->camera_y = pCamera_to_world->m[3][1];
            c->top = CoverOfCell(x, z, c->camera_y);
            rays--;
        }
    }
}

static int IsCovered(float pX, float pY, float pZ) {
    int x = (int)floorf(pX / COVER_CELL_SIZE);
    int z = (int)floorf(pZ / COVER_CELL_SIZE);
    const tCover* c = &gCover[WrapIndex(z)][WrapIndex(x)];

    // a little slack: the ground is not level within a cell
    return c->known && c->x == x && c->z == z && pY < c->top - 0.25f;
}

static tU8 NearestColour(int pR, int pG, int pB) {

    return (tU8)Split_NearestColour(pR, pG, pB, gCurrent_palette);
}

typedef struct {
    tU8* pixels;
    int row;
    tU16* depth;
    int depth_row;
    int width;
    int height;
} tView;

// A round flake of pSize pixels around pX, pY, only where nothing nearer has been drawn
static void DrawFlake(const tView* pV, int pX, int pY, int pSize, tU16 pDepth, tU8 pColour, tU8 pEdge) {
    int x0 = pX - pSize / 2;
    int y0 = pY - pSize / 2;
    int y;

    if (x0 >= pV->width || y0 >= pV->height || x0 + pSize <= 0 || y0 + pSize <= 0) {
        return;
    }
    for (y = 0; y < pSize; y++) {
        int sy = y0 + y;
        int dy = 2 * y + 1 - pSize;
        int in = 0;
        int x;
        int from;
        int to;
        tU8* scr;
        const tU16* dep;

        if (sy < 0 || sy >= pV->height) {
            continue;
        }
        if (pSize > 3) {
            // cut the corners off: the circle's edge in this row
            while (in < pSize / 2 && (2 * in + 1 - pSize) * (2 * in + 1 - pSize) + dy * dy > pSize * pSize) {
                in++;
            }
        }
        from = x0 + in < 0 ? 0 : x0 + in;
        to = x0 + pSize - in > pV->width ? pV->width : x0 + pSize - in;
        scr = pV->pixels + (size_t)sy * pV->row;
        dep = pV->depth + (size_t)sy * pV->depth_row;
        for (x = from; x < to; x++) {
            if (dep[x] > pDepth) {
                int edge = pSize > 5 && (x < x0 + in + pSize / 5 || x >= x0 + pSize - in - pSize / 5 || y < pSize / 6 || y >= pSize - pSize / 6);

                scr[x] = edge ? pEdge : pColour;
            }
        }
    }
}

// A streak of rain from pX, pY (where the drop is) back to pTx, pTy (where it was), at most pMax pixels long. The older half is darker and
// lets every other pixel through, so it looks thin although the palette knows no transparency.
static void DrawStreak(const tView* pV, int pX, int pY, int pTx, int pTy, int pWidth, int pMax, tU16 pDepth, tU8 pColour, tU8 pTail) {
    int dx = pTx - pX;
    int dy = pTy - pY;
    int length = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    int steps = length > pMax ? pMax : length;
    int s;

    for (s = 0; s <= steps; s++) {
        int x = length > 0 ? pX + (int)((long long)dx * s / length) : pX;
        int y = length > 0 ? pY + (int)((long long)dy * s / length) : pY;
        int tail = 2 * s > steps;
        int w;

        if (y < 0 || y >= pV->height) {
            continue;
        }
        for (w = 0; w < pWidth; w++) {
            int px = x + w;

            if (px < 0 || px >= pV->width || (tail && ((px + y) & 1)) || pV->depth[(size_t)y * pV->depth_row + px] <= pDepth) {
                continue;
            }
            pV->pixels[(size_t)y * pV->row + px] = tail ? pTail : pColour;
        }
    }
}

void WeatherFall(void) {
    const tSnow_box* pBoxes = gWeather == eWeather_rain ? gRain_boxes : gSnow_boxes;
    tU32 now;
    float dt;
    int b;
    int k;

    if (gWeather == eWeather_none) {
        return;
    }
    now = PDGetTotalTime();
    dt = (float)(now - gSnow_last_time) / 1000.0f;
    gSnow_last_time = now;
    if (dt > 0.1f || !gWeather_falling) {
        dt = gWeather_falling ? 0.1f : 0.0f;
    }
    gWeather_falling = 1;
    gWeather_dt = dt;
    // a gentle gust that comes and goes and turns
    gSnow_wind[0] = 0.16f * sinf(now * 0.00031f) + 0.09f * sinf(now * 0.00083f + 1.3f);
    gSnow_wind[1] = 0.14f * sinf(now * 0.00023f + 2.1f) + 0.08f * sinf(now * 0.00071f);
    for (b = 0; b < SNOW_BOXES; b++) {
        for (k = 0; k < SNOW_FALL_CLASSES; k++) {
            float* d = gSnow_drift[b][k];
            float speed = 0.8f + 0.13f * k;

            d[0] = WrapFloat(d[0] + gSnow_wind[0] * (1.6f - speed * 0.6f) * dt, pBoxes[b].size);
            d[1] = WrapFloat(d[1] - pBoxes[b].fall * speed * dt, pBoxes[b].size);
            d[2] = WrapFloat(d[2] + gSnow_wind[1] * (1.6f - speed * 0.6f) * dt, pBoxes[b].size);
        }
    }
}

void WeatherSeatMoved(br_matrix34* pCamera_to_world) {
    float dt = gSnow_have_camera ? gWeather_dt : 0.0f;
    int i;

    if (gWeather == eWeather_none) {
        return;
    }
    // the camera's speed, for the streaks; a cut to another camera is not a movement
    if (dt > 0.0005f) {
        float v[3];
        float sq = 0.0f;
        float keep = powf(0.6f, dt * 120.0f); // smoothed over the same time at every frame rate

        for (i = 0; i < 3; i++) {
            v[i] = (pCamera_to_world->m[3][i] - gSnow_last_camera.v[i]) / dt;
            sq += v[i] * v[i];
        }
        for (i = 0; i < 3; i++) {
            gSnow_camera_speed[i] = sq < 40.0f * 40.0f ? gSnow_camera_speed[i] * keep + v[i] * (1.0f - keep) : 0.0f;
        }
    } else if (!gSnow_have_camera) {
        memset(gSnow_camera_speed, 0, sizeof(gSnow_camera_speed));
    }
    if (dt > 0.0005f || !gSnow_have_camera) {
        for (i = 0; i < 3; i++) {
            gSnow_last_camera.v[i] = pCamera_to_world->m[3][i];
        }
    }
    gSnow_have_camera = 1;
}

// What the flakes and drops of one picture have in common
typedef struct {
    tView view;
    const br_scalar (*m)[3]; // the camera
    float focal_x;
    float focal_y;
    int half_w;
    int half_h;
    int unit; // screen pixels per pixel of the original 640x480 mode
} tScene;

// One flake or drop that is in the picture
typedef struct {
    float x; // seen from the camera
    float y;
    float dist;
    int sx; // on the screen
    int sy;
    int size;
    tU16 depth;
    tU8 colour;
    tU8 edge;
} tSeen;

// Palette colours only, like everything else in the game: the further away, the darker
static void WeatherColours(int pRain, tU8* pColours) {

    if (pRain) { // grey water, not white: it must not look like snow
        pColours[0] = NearestColour(178, 186, 200);
        pColours[1] = NearestColour(136, 144, 158);
        pColours[2] = NearestColour(104, 111, 124);
    } else {
        pColours[0] = NearestColour(255, 255, 255);
        pColours[1] = NearestColour(205, 210, 222);
        pColours[2] = NearestColour(150, 156, 170);
    }
}

static tU16 DepthAt(float pDist) {
    float ndc = (gCameraToScreen.m[3][2] - gCameraToScreen.m[2][2] * pDist) / pDist;

    ndc = (1.0f - ndc) * 32768.0f;
    return ndc <= 0.0f ? 0 : (ndc >= 65535.0f ? 65535 : (tU16)ndc);
}

// A line from where the drop is to where it was
static void DrawDrop(const tScene* pScene, const tSeen* p, float pFall) {
    const br_scalar(*m)[3] = pScene->m;
    float v[3]; // the drop's own speed minus the camera's
    float was;
    int tx;
    int ty;

    v[0] = (gSnow_wind[0] - gSnow_camera_speed[0]) * RAIN_SHUTTER;
    v[1] = (-pFall - gSnow_camera_speed[1]) * RAIN_SHUTTER;
    v[2] = (gSnow_wind[1] - gSnow_camera_speed[2]) * RAIN_SHUTTER;
    was = p->dist + (v[0] * m[2][0] + v[1] * m[2][1] + v[2] * m[2][2]);
    if (was < SNOW_NEAREST) {
        return; // it came from beside the camera: it would be a line across the whole view
    }
    tx = pScene->half_w + (int)floorf(pScene->focal_x * (p->x - (v[0] * m[0][0] + v[1] * m[0][1] + v[2] * m[0][2])) / was);
    ty = pScene->half_h - (int)floorf(pScene->focal_y * (p->y - (v[0] * m[1][0] + v[1] * m[1][1] + v[2] * m[1][2])) / was);
    DrawStreak(&pScene->view, p->sx, p->sy, tx, ty, p->size > 3 * pScene->unit ? 3 * pScene->unit : p->size, pScene->view.height / 5, p->depth, p->colour, p->edge);
}

// Round, or at speed a streak from where the flake was when the "shutter" opened
static void DrawSnowflake(const tScene* pScene, const tSeen* p, int pStreaks) {
    const br_scalar(*m)[3] = pScene->m;
    int tx = p->sx;
    int ty = p->sy;
    int stamps = 1;
    int s;

    if (pStreaks) {
        float v[3];
        float vx;
        float vy;
        float vz;

        // only the camera's own movement: standing still, the flakes are round
        v[0] = gSnow_camera_speed[0] * SNOW_SHUTTER;
        v[1] = gSnow_camera_speed[1] * SNOW_SHUTTER;
        v[2] = gSnow_camera_speed[2] * SNOW_SHUTTER;
        vz = p->dist - (v[0] * m[2][0] + v[1] * m[2][1] + v[2] * m[2][2]);
        if (vz > SNOW_NEAREST) {
            int most = SNOW_STREAK_LENGTH * p->size;
            int length;

            vx = p->x + v[0] * m[0][0] + v[1] * m[0][1] + v[2] * m[0][2];
            vy = p->y + v[0] * m[1][0] + v[1] * m[1][1] + v[2] * m[1][2];
            tx = pScene->half_w + (int)floorf(pScene->focal_x * vx / vz);
            ty = pScene->half_h - (int)floorf(pScene->focal_y * vy / vz);
            length = abs(tx - p->sx) > abs(ty - p->sy) ? abs(tx - p->sx) : abs(ty - p->sy);
            if (length > most) {
                tx = p->sx + (int)((float)(tx - p->sx) * most / length);
                ty = p->sy + (int)((float)(ty - p->sy) * most / length);
                length = most;
            }
            stamps = length * 2 < p->size ? 1 : 1 + (3 * length + p->size - 1) / p->size;
        }
    }
    for (s = stamps - 1; s >= 0; s--) {
        int x = stamps > 1 ? p->sx + (tx - p->sx) * s / (stamps - 1) : p->sx;
        int y = stamps > 1 ? p->sy + (ty - p->sy) * s / (stamps - 1) : p->sy;

        DrawFlake(&pScene->view, x, y, p->size, p->depth, s == 0 ? p->colour : p->edge, p->edge);
    }
}

void WeatherRender(br_pixelmap* pRender_screen, br_pixelmap* pDepth_buffer, br_actor* pCamera, br_matrix34* pCamera_to_world) {
    const br_scalar(*m)[3] = (const br_scalar(*)[3])pCamera_to_world->m;
    const br_camera* camera = pCamera->type_data;
    tScene scene;
    float yon = camera->yon_z * 0.98f;
    float time;
    tU8 colours[3];
    int rain = gWeather == eWeather_rain;
    const tSnow_box* boxes = rain ? gRain_boxes : gSnow_boxes;
    int margin = rain ? pRender_screen->height / 4 : SNOW_MAX_PIXELS; // how far outside the view one can still reach into it
    int b;

    if (gWeather == eWeather_none || pRender_screen->type != BR_PMT_INDEX_8 || pDepth_buffer == NULL || pDepth_buffer->type != BR_PMT_DEPTH_16) {
        return;
    }
    if (!gFlakes_ready) {
        InitFlakes();
    }
    time = (float)(gSnow_last_time % 6283185u) / 1000.0f;
    scene.m = m;
    scene.focal_x = gCameraToScreen.m[0][0]; // SetWorldToScreen has put the size of the view in
    scene.focal_y = gCameraToScreen.m[1][1];
    scene.half_w = pRender_screen->width / 2;
    scene.half_h = pRender_screen->height / 2;
    scene.unit = (gBack_screen->height + 240) / 480;
    if (scene.unit < 1) {
        scene.unit = 1;
    }
    scene.view.pixels = (tU8*)pRender_screen->pixels + pRender_screen->base_x + pRender_screen->base_y * pRender_screen->row_bytes;
    scene.view.row = pRender_screen->row_bytes;
    scene.view.depth = (tU16*)pDepth_buffer->pixels;
    scene.view.depth_row = pDepth_buffer->row_bytes / 2;
    scene.view.width = pRender_screen->width;
    scene.view.height = pRender_screen->height;
    WeatherColours(rain, colours);

    // the far box first, so that near flakes lie over far ones
    for (b = SNOW_BOXES - 1; b >= 0; b--) {
        const tSnow_box* box = &boxes[b];
        float size = box->size;
        float centre[3];
        int i;
        int a;

        // the camera looks along its negative z axis
        for (a = 0; a < 3; a++) {
            centre[a] = m[3][a] - m[2][a] * size * box->ahead;
        }
        for (i = box->first; i < box->first + box->count; i++) {
            const tFlake* f = &gFlakes[i];
            const float* drift = gSnow_drift[b][i & (SNOW_FALL_CLASSES - 1)];
            float sway = rain ? 0.0f : 0.035f;
            float world[3];
            float rel[3];
            tSeen seen;

            world[0] = f->x * size + drift[0] + sway * sinf(time * 1.3f + f->phase);
            world[1] = f->y * size + drift[1];
            world[2] = f->z * size + drift[2] + sway * cosf(time * 1.1f + f->phase);
            for (a = 0; a < 3; a++) {
                // the copy of the flake that is in the box
                world[a] = centre[a] + WrapFloat(world[a] - centre[a] + size * 0.5f, size) - size * 0.5f;
                rel[a] = world[a] - m[3][a];
            }
            seen.dist = -(rel[0] * m[2][0] + rel[1] * m[2][1] + rel[2] * m[2][2]);
            if (seen.dist < SNOW_NEAREST || seen.dist < camera->hither_z || seen.dist > yon || seen.dist > size * (0.5f + box->ahead) * f->reach) {
                continue;
            }
            seen.x = rel[0] * m[0][0] + rel[1] * m[0][1] + rel[2] * m[0][2];
            seen.y = rel[0] * m[1][0] + rel[1] * m[1][1] + rel[2] * m[1][2];
            seen.sx = scene.half_w + (int)floorf(scene.focal_x * seen.x / seen.dist);
            seen.sy = scene.half_h - (int)floorf(scene.focal_y * seen.y / seen.dist);
            if (seen.sx < -margin || seen.sy < -margin || seen.sx >= scene.view.width + margin || seen.sy >= scene.view.height + margin) {
                continue;
            }
            if (IsCovered(world[0], world[1], world[2])) {
                continue;
            }
            seen.depth = DepthAt(seen.dist);
            seen.size = (int)(scene.focal_y * box->flake * f->scale / seen.dist + 0.5f);
            if (seen.size < scene.unit) {
                seen.size = scene.unit;
            } else if (seen.size > SNOW_MAX_PIXELS) {
                seen.size = SNOW_MAX_PIXELS;
            }
            a = seen.dist < 2.2f ? 0 : (seen.dist < 6.5f ? 1 : 2);
            seen.colour = colours[a];
            seen.edge = colours[a < 2 ? a + 1 : 2];
            if (rain) {
                DrawDrop(&scene, &seen, box->fall * (0.8f + 0.13f * (i & (SNOW_FALL_CLASSES - 1))));
            } else {
                DrawSnowflake(&scene, &seen, b < 2);
            }
        }
    }
}
