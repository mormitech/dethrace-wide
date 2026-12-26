#ifndef HARNESS_GAMESTATE_H
#define HARNESS_GAMESTATE_H

#include <stddef.h>

/*
 * dethrace-wide: a snapshot of the race for the MCP tools game_get_state and game_get_map. The game fills it once per frame
 * (PollCarControls); the MCP server only formats it. Distances are in game units; speeds in mph. Heading convention: forward is
 * (-sin h, -cos h) in x/z, so turning left raises h and turning right lowers it. Bearings are relative to the car: 0 = ahead,
 * positive = to the right, negative = to the left.
 */

#define GS_MAX_CARS 3
#define GS_DAMAGE_UNITS 12

typedef struct {
    char name[32];
    double dist;
    double bearing;
    double speed_mph;
    double x, z;
    int wasted;
} tGs_car;

typedef struct {
    int valid;
    unsigned updated_ms;
    int racing;
    int finished;
    int race_id;
    char track[32];
    int lap, laps;
    int checkpoint, checkpoints; /* the next checkpoint (1-based) of so many */
    double cp_dist, cp_bearing;
    double time_left_s;
    int credits, peds_killed;
    double x, y, z, heading_deg, speed_mph;
    int gear;
    double yaw_rate;
    int upside_down;
    int wrecked;
    int damage[GS_DAMAGE_UNITS];
    int road_valid, on_road;
    int road_section;
    double road_offset_right; /* signed, + = the car is right of the section's centre line (seen in the car's direction of travel) */
    double road_width;
    double road_dir_bearing; /* direction of the road relative to the car's heading, + = to the right */
    int walls_valid;
    double wall[8]; /* distance to the nearest obstacle in 8 directions: 0 = ahead, then every 45 degrees clockwise (2 = right, 4 = behind, 6 = left); 99 = nothing within range */
    int drop_ahead; /* the ground ends a few units ahead of the car */
    int collisions;     /* counted since the race started */
    int cp_serial;      /* changes every time a checkpoint is passed */
    int nbpeds;
    struct { double dist, bearing; } peds[5];
    int ncars;
    tGs_car cars[GS_MAX_CARS];
} tGame_state;

typedef struct {
    int valid;
    int race_id;
    char track[32];
    int nnodes;
    double (*nodes)[3];
    int nsections;
    struct {
        int a, b;
        double width, length;
        int one_way, type;
        int min_speed[2], max_speed[2];
    } * sections;
    int ncp;
    double cp[10][5]; /* x, y, z of the centre, then the size */
} tGame_map;

/* What is going on, also while the race stands still and the snapshot above is not renewed */
typedef struct {
    int race;              /* there is a race, running or not */
    const char* stopped;   /* "menu", "action replay", "host" (a client waits for the host); NULL = it runs */
    int goes_on;           /* the menu is open here, but the race goes on for the others */
    const char* game;      /* "single player", "split screen" or "network" */
    const char* type;      /* of a multiplayer game, else NULL */
    int players_here, players;
} tGame_phase;

/* The game fills it in; NULL until a race has run */
extern void (*gGame_phase)(tGame_phase* pPhase);

extern tGame_state gGame_state;
extern tGame_map gGame_map;

/* malloc'd text, or NULL when there is no race. A paused race is one: the text says so, and has the values of the moment it was paused */
char* GameState_Brief(void);
char* GameState_Json(void);
char* GameState_MapJson(int pFirst_node, int pMax_nodes);

#endif
