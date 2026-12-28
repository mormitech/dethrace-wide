// dethrace-wide: keeps the last minute of the drive and writes it to a file (drivelog.h). A new column needs a line in kFields and in tDrive_row.

#include "drivelog.h"
#include "brender.h"
#include "car.h"
#include "carcamera.h"
#include "globvars.h"
#include "globvrkm.h"
#include "globvrpb.h"
#include "grafdata.h"
#include "harness/camtune.h"
#include "harness/capture.h"
#include "harness/config.h"
#include "harness/drive.h"
#include "harness/gamestate.h"
#include "harness/perf.h"
#include "harness/wide_tuning.h"
#include "input.h"
#include "mainloop.h"
#include "netcars.h"
#include "netonline.h"
#include "opponent.h"
#include "pd/sys.h"
#include "racestrt.h"
#include "session.h"
#include "weather.h"
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The rows are kept in blocks, which are made when they are needed: how many frames DRIVELOG_SECONDS have depends on the computer. The number of blocks
// is enough for 500 frames per second; when it is faster, less time is kept.
#define BLOCK_ROWS 500
#define MOST_BLOCKS (DRIVELOG_SECONDS * 500 / BLOCK_ROWS + 1)

typedef struct {
    const char* name;
    size_t offset;
    int count;
    char type; // i int, f float, d double
} tField;

#define I(F, N) { #F, offsetof(tDrive_row, F), N, 'i' }
#define R(F, N) { #F, offsetof(tDrive_row, F), N, 'f' }

// clang-format off: a table, easier to read like this
static const tField kFields[] = {
    { "real_ms", offsetof(tDrive_row, real_ms), 1, 'd' },
    I(game_ms, 1), I(frame_ms, 1), I(camera_ms, 1), I(ahead_ms, 1), I(cockpit, 1),
    I(pad, 1), I(pad_active, 1), R(pad_axis, 6), I(pad_buttons, 1), I(keys, 8),
    R(mat, 12), R(v, 3), R(old_v, 3), R(omega, 3), R(oldomega, 3), R(velocity_car_space, 3), R(direction, 3),
    R(speed, 1), R(speedo, 1), R(curvature, 1), R(turn_speed, 1), R(oldd, 4), I(material, 4),
    I(gear, 1), I(just_changed_gear, 1), I(traction_control, 1), I(wheel_slip, 1), I(down_force_flag, 1), I(on_ground, 1),
    R(revs, 1), R(target_revs, 1), R(torque, 1), R(acc_force, 1), R(brake_force, 1),
    R(grip, 1), R(power, 1), R(damage_mult, 1), R(mass_mult, 1), I(damage, 12), I(power_up, 3),
    I(collided, 1), I(frame_collided, 1), I(idle, 1), I(car_knackered, 1),
    I(other_id, DRIVELOG_OTHERS), R(other_mat, DRIVELOG_OTHERS * 12), R(other_v, DRIVELOG_OTHERS * 3), R(other_omega, DRIVELOG_OTHERS * 3),
    R(other_curvature, DRIVELOG_OTHERS), R(other_acc, DRIVELOG_OTHERS), R(other_brake, DRIVELOG_OTHERS), R(other_oldd, DRIVELOG_OTHERS * 4),
    R(drawn_axis, 3), R(drawn_pos, 3), R(cam_axis, 3), R(cam_pos, 3),
    I(cam_yaw, 1), I(cam_sign, 1), I(cam_mode, 1), R(cam_height, 1), R(cam_zoom, 1), R(cam_pitch, 1), R(cam_slip, 1), R(view, 3),
    I(steer_left, 1), I(steer_right, 1), I(gas, 1), I(brake, 1), R(gas_pull, 1), I(car_keys, 1), I(mcp_drives, 1),
    R(pos_x, 1), R(pos_y, 1), R(pos_z, 1), R(heading, 1), R(mph, 1), R(map_x, 1), R(map_y, 1),
    I(road_section, 1), I(on_road, 1), R(road_offset, 1), R(road_width, 1),
    I(lap, 1), I(checkpoint, 1), I(credits, 1), I(peds_killed, 1), I(countdown, 1), I(finished, 1), I(collisions, 1),
    R(time_left, 1), R(checkpoint_dist, 1), R(checkpoint_bearing, 1), I(power_ups, 2), I(weather, 1), I(vsync, 1),
    I(peds_near, 1), R(ped_dist, 5), R(ped_bearing, 5),
    I(car_id, DRIVELOG_CARS), R(car_x, DRIVELOG_CARS), R(car_y, DRIVELOG_CARS), R(car_z, DRIVELOG_CARS), R(car_heading, DRIVELOG_CARS),
    R(car_mph, DRIVELOG_CARS), R(car_map_x, DRIVELOG_CARS), R(car_map_y, DRIVELOG_CARS),
    I(car_wasted, DRIVELOG_CARS), I(car_does, DRIVELOG_CARS), I(car_physics, DRIVELOG_CARS),
    R(cam_mat, 12), R(cam_fov, 1), I(cam_collided, 1), I(cam_flags, 1), I(cam_flip_stage, 1), I(map_open, 1),
    R(cam_heading, 1), R(cam_target, 1), R(cam_travel, 1), R(cam_offset, 1),
    R(cam_d_follow, 1), R(cam_d_swing, 1), R(cam_d_flip, 1), R(cam_d_crash, 1), R(cam_d_collision, 1), R(cam_d_external, 1), R(cam_d_stick, 1),
    R(cam_d_correction, 1), R(cam_d_unattributed, 1),
    I(net, 1), I(net_me, 1), I(net_sent, 1), I(net_received, 1), I(net_computer, DRIVELOG_PLAYERS),
    I(net_ping, DRIVELOG_PLAYERS), I(net_jitter, DRIVELOG_PLAYERS), I(net_loss, DRIVELOG_PLAYERS), I(net_silence, DRIVELOG_PLAYERS),
    R(net_x, DRIVELOG_PLAYERS), R(net_y, DRIVELOG_PLAYERS), R(net_z, DRIVELOG_PLAYERS), R(net_heading, DRIVELOG_PLAYERS), R(net_mph, DRIVELOG_PLAYERS),
    I(net_score, DRIVELOG_PLAYERS), I(net_wasted, DRIVELOG_PLAYERS), I(net_news, DRIVELOG_PLAYERS), I(net_age, DRIVELOG_PLAYERS), I(net_jumps, DRIVELOG_PLAYERS),
    R(net_corrected, DRIVELOG_PLAYERS), R(net_offset, DRIVELOG_PLAYERS),
};
// clang-format on

static tDrive_row* gBlocks[MOST_BLOCKS]; // block n is at n % MOST_BLOCKS, NULL: not there
static unsigned gFirst_block;            // the oldest one that is there
static unsigned gRow_total;              // rows ever written; row n is in block n / BLOCK_ROWS
static unsigned gFirst_row;              // the oldest one of this race
static tHarness_gamepad gPad;
static int gPad_there;
static br_uint_32 gKeys_now[8];

extern tU32 gLast_mechanics_time;
extern int gFace_num__car;
extern int gCamera_mode;
extern int gProcessing_opponents;
extern int gNumber_of_cops_before_faffage;
extern br_vector3 gDisabled_vector;
extern br_scalar gCamera_height;
extern float gCamera_pitch;
extern const char* Harness_CrashVersion(void);

void DriveLog_Pad(const tHarness_gamepad* pPad) {

    gPad_there = pPad != NULL;
    if (pPad != NULL) {
        gPad = *pPad;
    } else {
        memset(&gPad, 0, sizeof(gPad));
    }
}

void DriveLog_Keys(const br_uint_32* pBits) {

    memcpy(gKeys_now, pBits, sizeof(gKeys_now));
}

void DriveLog_Clear(void) {

    gFirst_row = gRow_total;
}

static tDrive_row* Row(unsigned pRow) {
    return &gBlocks[pRow / BLOCK_ROWS % MOST_BLOCKS][pRow % BLOCK_ROWS];
}

// The place for the next row. NULL: no memory
static tDrive_row* NewRow(void) {
    unsigned block = gRow_total / BLOCK_ROWS;
    tDrive_row** place = &gBlocks[block % MOST_BLOCKS];
    unsigned after_first = (gFirst_block + 1) * BLOCK_ROWS;
    tDrive_row* rows = NULL;

    if (gRow_total % BLOCK_ROWS == 0) { // a new block begins
        // nobody needs the oldest one any more, or there cannot be more of them: it is used again
        int again = block > gFirst_block && (after_first <= gFirst_row || Perf_NowMs() - Row(after_first - 1)->real_ms > DRIVELOG_SECONDS * 1000.0);

        if (!again && block - gFirst_block < MOST_BLOCKS) {
            rows = malloc(BLOCK_ROWS * sizeof(tDrive_row));
        }
        if (rows == NULL && block == gFirst_block) {
            return NULL;
        }
        Capture_TaskLock(); // the saving in the background may be reading
        if (rows == NULL) {
            rows = gBlocks[gFirst_block % MOST_BLOCKS];
            gBlocks[gFirst_block % MOST_BLOCKS] = NULL;
            gFirst_block++;
            gFirst_row = MAX(gFirst_row, after_first);
        }
        *place = rows;
        Capture_TaskUnlock();
    }
    return &(*place)[gRow_total++ % BLOCK_ROWS];
}

static int OtherId(const tCar_spec* pCar) {
    int i;

    for (i = 0; i < gProgram_state.AI_vehicles.number_of_opponents; i++) {
        if (gProgram_state.AI_vehicles.opponents[i].car_spec == pCar) {
            return 1 + gProgram_state.AI_vehicles.opponents[i].index;
        }
    }
    for (i = 0; i < gNumber_of_cops_before_faffage; i++) {
        if (gProgram_state.AI_vehicles.cops[i].car_spec == pCar) {
            return 101 + i;
        }
    }
    for (i = 0; gNet_mode != eNet_mode_none && i < gNumber_of_net_players; i++) {
        if (gNet_players[i].car == pCar) {
            return 201 + i;
        }
    }
    return 0;
}

static float HeadingOf(const br_matrix34* m) {

    return (float)(atan2(m->m[2][0], m->m[2][2]) * 180.0 / 3.14159265358979);
}

static void LogCar(tDrive_row* r, int pSlot, int pId, const tOpponent_spec* pCar) {
    const tCar_spec* c = pCar->car_spec;
    br_vector3 pos;
    br_vector3 map;

    if (c == NULL || c->car_master_actor == NULL) {
        return;
    }
    pos = c->car_master_actor->t.t.translate.t;
    if (pos.v[0] > 500.0f) {
        BrVector3Sub(&pos, &pos, &gDisabled_vector); // switched off cars are parked outside the world
    }
    BrMatrix34ApplyP(&map, &pos, &gCurrent_race.map_transformation);
    r->car_id[pSlot] = pId;
    r->car_x[pSlot] = pos.v[0];
    r->car_y[pSlot] = pos.v[1];
    r->car_z[pSlot] = pos.v[2];
    r->car_heading[pSlot] = HeadingOf(&c->car_master_actor->t.t.mat);
    r->car_mph[pSlot] = c->speedo_speed * WIDE_MPH_PER_SPEEDO;
    r->car_map_x[pSlot] = map.v[0];
    r->car_map_y[pSlot] = map.v[1];
    r->car_wasted[pSlot] = c->knackered;
    r->car_does[pSlot] = pCar->current_objective;
    r->car_physics[pSlot] = pCar->physics_me;
}

static void LogSurroundings(tDrive_row* r) {
    const tCar_spec* c = &gProgram_state.current_car;
    const br_matrix34* m = &c->car_master_actor->t.t.mat;
    const tGame_state* g = &gGame_state;
    br_vector3 pos = c->car_master_actor->t.t.translate.t;
    br_vector3 map;
    int i;

    r->steer_left = c->joystick.left;
    r->steer_right = c->joystick.right;
    r->gas = c->joystick.acc;
    r->brake = c->joystick.dec;
    r->gas_pull = c->gear < 0 ? gReverse_pull : gGas_pull;
    r->car_keys = c->keys.left | c->keys.right << 1 | c->keys.acc << 2 | c->keys.dec << 3 | c->keys.brake << 4 | c->keys.backwards << 5 | c->keys.change_up << 6
        | c->keys.change_down << 7 | c->keys.horn << 8;
    r->mcp_drives = gDrive_telemetry.command_applied;
    BrMatrix34ApplyP(&map, &pos, &gCurrent_race.map_transformation);
    r->pos_x = pos.v[0];
    r->pos_y = pos.v[1];
    r->pos_z = pos.v[2];
    r->heading = HeadingOf(m);
    r->mph = c->speedo_speed * WIDE_MPH_PER_SPEEDO;
    r->map_x = map.v[0];
    r->map_y = map.v[1];
    r->road_section = g->road_valid ? g->road_section : -1;
    r->on_road = g->road_valid && g->on_road;
    r->road_offset = g->road_valid ? (float)g->road_offset_right : 0.0f;
    r->road_width = g->road_valid ? (float)g->road_width : 0.0f;
    r->lap = gLap;
    r->checkpoint = gCheckpoint;
    r->credits = gProgram_state.credits;
    r->peds_killed = gProgram_state.peds_killed;
    r->countdown = gCountdown;
    r->finished = gRace_finished != 0;
    r->collisions = g->collisions;
    r->time_left = gTimer / 1000.0f;
    r->checkpoint_dist = (float)g->cp_dist;
    r->checkpoint_bearing = (float)g->cp_bearing;
    for (i = 0; i < COUNT_OF(c->powerups) && i < 64; i++) {
        if (c->powerups[i] != 0) {
            r->power_ups[i / 32] |= (int)(1u << (i % 32));
        }
    }
    r->weather = gWeather;
    r->vsync = gCamTune.vsync != 0.0;
    r->peds_near = g->nbpeds;
    for (i = 0; i < 5 && i < g->nbpeds; i++) {
        r->ped_dist[i] = (float)g->peds[i].dist;
        r->ped_bearing[i] = (float)g->peds[i].bearing;
    }
    for (i = 0; i < gProgram_state.AI_vehicles.number_of_opponents && i < 5; i++) {
        LogCar(r, i, 1 + gProgram_state.AI_vehicles.opponents[i].index, &gProgram_state.AI_vehicles.opponents[i]);
    }
    for (i = 0; i < gNumber_of_cops_before_faffage && i < DRIVELOG_CARS - 5; i++) {
        LogCar(r, 5 + i, 101 + i, &gProgram_state.AI_vehicles.cops[i]);
    }
    r->cam_mat = gCamera->t.t.mat;
    r->cam_fov = (float)BrAngleToDegree(((br_camera*)gCamera->type_data)->field_of_view);
    r->cam_collided = gCamera_has_collided;
    r->cam_flags = gCamFrame.flags;
    r->cam_flip_stage = gCamFrame.flip_stage;
    r->map_open = gMap_mode != 0;
    r->cam_heading = HeadingOf(&gCamera->t.t.mat);
    r->cam_target = gCamFrame.target;
    r->cam_travel = gCamFrame.travel;
    r->cam_offset = gCamFrame.offset;
    r->cam_d_follow = gCamFrame.d_follow;
    r->cam_d_swing = gCamFrame.d_swing;
    r->cam_d_flip = gCamFrame.d_flip_swing;
    r->cam_d_crash = gCamFrame.d_crash;
    r->cam_d_collision = gCamFrame.d_collision;
    r->cam_d_external = gCamFrame.d_external;
    r->cam_d_stick = gCamFrame.d_stick;
    r->cam_d_correction = gCamFrame.d_correction;
    r->cam_d_unattributed = gCamFrame.d_unattributed;
}

static void LogOthers(tDrive_row* r) {
    float d[DRIVELOG_OTHERS];
    const tCar_spec* near_car[DRIVELOG_OTHERS];
    int n = 0;
    int i;
    int k;

    for (i = 0; i < gNum_active_cars; i++) {
        const tCar_spec* c = gActive_car_list[i];
        float x = c->pos.v[0] - gProgram_state.current_car.pos.v[0];
        float z = c->pos.v[2] - gProgram_state.current_car.pos.v[2];
        float dist = x * x + z * z;

        if (c == &gProgram_state.current_car || OtherId(c) == 0) {
            continue;
        }
        for (k = n < DRIVELOG_OTHERS ? n++ : DRIVELOG_OTHERS; k > 0 && (k == DRIVELOG_OTHERS || k == n - 1 || d[k] > dist); k--) {
            if (d[k - 1] <= dist) {
                break;
            }
            if (k < DRIVELOG_OTHERS) {
                d[k] = d[k - 1];
                near_car[k] = near_car[k - 1];
            }
        }
        if (k < DRIVELOG_OTHERS) {
            d[k] = dist;
            near_car[k] = c;
        }
    }
    for (k = 0; k < n; k++) {
        const tCar_spec* c = near_car[k];

        r->other_id[k] = OtherId(c);
        r->other_mat[k] = c->oldmat;
        r->other_v[k] = c->v;
        r->other_omega[k] = c->omega;
        r->other_curvature[k] = c->curvature;
        r->other_acc[k] = c->acc_force;
        r->other_brake[k] = c->brake_force;
        for (i = 0; i < 4; i++) {
            r->other_oldd[k * 4 + i] = c->oldd[i];
        }
    }
}

static void ApplyOther(const tDrive_row* pRow, tOpponent_spec* pOther, int pId) {
    tCar_spec* c = pOther->car_spec;
    int i;
    int k;

    for (k = 0; k < DRIVELOG_OTHERS && pRow->other_id[k] != pId; k++) {
    }
    pOther->physics_me = k < DRIVELOG_OTHERS;
    if (k == DRIVELOG_OTHERS) {
        if (c->car_master_actor->t.t.translate.t.v[0] < 500.0f) {
            BrVector3Accumulate(&c->car_master_actor->t.t.translate.t, &gDisabled_vector);
        }
        return;
    }
    c->oldmat = pRow->other_mat[k];
    c->v = pRow->other_v[k];
    c->omega = pRow->other_omega[k];
    c->curvature = pRow->other_curvature[k];
    c->acc_force = pRow->other_acc[k];
    c->brake_force = pRow->other_brake[k];
    for (i = 0; i < 4; i++) {
        c->oldd[i] = pRow->other_oldd[k * 4 + i];
    }
    c->doing_nothing_flag = 0;
    c->box_face_ref = gFace_num__car - 2;
}

void DriveLog_ApplyOthers(const tDrive_row* pRow) {
    int i;

    gProcessing_opponents = 0;
    for (i = 0; i < gProgram_state.AI_vehicles.number_of_opponents; i++) {
        ApplyOther(pRow, &gProgram_state.AI_vehicles.opponents[i], 1 + gProgram_state.AI_vehicles.opponents[i].index);
    }
    for (i = 0; i < gNumber_of_cops_before_faffage; i++) {
        ApplyOther(pRow, &gProgram_state.AI_vehicles.cops[i], 101 + i);
    }
    ForceRebuildActiveCarList();
}

static void LogNetwork(tDrive_row* r) {
    tNet_online_state here;
    int i;

    for (i = 0; i < DRIVELOG_PLAYERS; i++) {
        r->net_computer[i] = -1;
    }
    if (!Session_IsMultiplayer()) {
        return;
    }
    r->net = !Session_IsOnline() ? 0 : gNet_mode == eNet_mode_host ? 1
                                                                   : 2;
    r->net_me = gThis_net_player_index;
    NetOnline_State(&here);
    for (i = 0; i < gNumber_of_net_players && i < DRIVELOG_PLAYERS; i++) {
        const tNet_game_player_info* p = &gNet_players[i];
        tNet_car_stats car;
        tUdp_stats way;
        br_vector3 pos;

        r->net_computer[i] = Session_SeatOfPlayer(i) < 0 ? NetOnline_ComputerOf(i) : gNet_mode == eNet_mode_host ? 0
                                                                                                                 : here.me;
        r->net_score[i] = p->score;
        if (p->car == NULL || p->car->car_master_actor == NULL) {
            continue;
        }
        pos = p->car->car_master_actor->t.t.translate.t;
        if (pos.v[0] > 500.0f) {
            BrVector3Sub(&pos, &pos, &gDisabled_vector);
        }
        r->net_x[i] = pos.v[0];
        r->net_y[i] = pos.v[1];
        r->net_z[i] = pos.v[2];
        r->net_heading[i] = HeadingOf(&p->car->car_master_actor->t.t.mat);
        r->net_mph[i] = p->car->speedo_speed * WIDE_MPH_PER_SPEEDO;
        r->net_wasted[i] = p->car->knackered;
        NetCars_Stats((const tCollision_info*)p->car, &car);
        r->net_news[i] = car.news;
        r->net_age[i] = car.age;
        r->net_jumps[i] = car.jumps;
        r->net_corrected[i] = car.corrected;
        r->net_offset[i] = car.offset;
        if (Session_SeatOfPlayer(i) < 0 && NetOnline_StatsOf(NetOnline_ComputerOf(i), &way)) {
            r->net_ping[i] = way.ping;
            r->net_jitter[i] = way.jitter;
            r->net_loss[i] = way.loss;
            r->net_silence[i] = way.silence;
            r->net_sent = (int)way.sent;
            r->net_received = (int)way.received;
        }
    }
}

static void LogFrame(tU32 pCamera_period) {
    tCar_spec* c = &gProgram_state.current_car;
    br_matrix34* drawn = &c->car_master_actor->t.t.mat;
    br_matrix34* cam = &gCamera->t.t.mat;
    tDrive_row* r;
    int i;

#ifndef DETHRACE_PLATFORM_LAB
    if (!harness_game_config.developer && !gPad_there) {
        return; // without a controller there is no wheel to save it from
    }
#endif
    if (gAction_replay_mode) {
        return;
    }
    r = NewRow();
    if (r == NULL) {
        return;
    }
    memset(r, 0, sizeof(*r));
    r->real_ms = Perf_NowMs();
    r->game_ms = (int)(gLast_tick_count - gRace_start);
    r->frame_ms = (int)gFrame_period;
    r->camera_ms = (int)pCamera_period;
    r->ahead_ms = (int)(gLast_mechanics_time - (gLast_tick_count - gRace_start) - gFrame_period);
    r->cockpit = gProgram_state.cockpit_on;
    r->pad = gPad_there;
    r->pad_active = gGamepad_connected;
    r->pad_axis[0] = gPad.left_x;
    r->pad_axis[1] = gPad.left_y;
    r->pad_axis[2] = gPad.right_x;
    r->pad_axis[3] = gPad.right_y;
    r->pad_axis[4] = gPad.left_trigger;
    r->pad_axis[5] = gPad.right_trigger;
    r->pad_buttons = (int)gPad.buttons;
    memcpy(r->keys, gKeys_now, sizeof(r->keys));
    r->mat = c->oldmat;
    r->v = c->v;
    r->old_v = c->old_v;
    r->omega = c->omega;
    r->oldomega = c->oldomega;
    r->velocity_car_space = c->velocity_car_space;
    r->direction = c->direction;
    r->speed = c->speed;
    r->speedo = c->speedo_speed;
    r->curvature = c->curvature;
    r->turn_speed = c->turn_speed;
    for (i = 0; i < 4; i++) {
        r->oldd[i] = c->oldd[i];
        r->material[i] = c->material_index[i];
    }
    r->gear = c->gear;
    r->just_changed_gear = c->just_changed_gear;
    r->traction_control = c->traction_control;
    r->wheel_slip = c->wheel_slip;
    r->down_force_flag = c->down_force_flag;
    r->on_ground = c->number_of_wheels_on_ground;
    r->revs = c->revs;
    r->target_revs = c->target_revs;
    r->torque = c->torque;
    r->acc_force = c->acc_force;
    r->brake_force = c->brake_force;
    r->grip = c->grip_multiplier;
    r->power = c->engine_power_multiplier;
    r->damage_mult = c->damage_multiplier;
    r->mass_mult = c->collision_mass_multiplier;
    for (i = 0; i < 12; i++) {
        r->damage[i] = c->damage_units[i].damage_level;
    }
    for (i = 0; i < 3; i++) {
        r->power_up[i] = c->power_up_levels[i];
    }
    r->collided = c->collision_flag;
    r->frame_collided = c->frame_collision_flag;
    r->idle = c->doing_nothing_flag;
    r->car_knackered = c->knackered;
    LogOthers(r);
    memcpy(&r->drawn_axis, drawn->m[2], sizeof(br_vector3));
    memcpy(&r->drawn_pos, drawn->m[3], sizeof(br_vector3));
    memcpy(&r->cam_axis, cam->m[2], sizeof(br_vector3));
    memcpy(&r->cam_pos, cam->m[3], sizeof(br_vector3));
    r->cam_yaw = gCamera_yaw;
    r->cam_sign = gCamera_sign;
    r->cam_mode = gCamera_mode;
    r->cam_height = gCamera_height;
    r->cam_zoom = gCamera_zoom;
    r->cam_pitch = gCamera_pitch;
    r->cam_slip = (float)gCamera_slip;
    r->view = gView_direction;
    LogSurroundings(r);
    LogNetwork(r);
}

void DriveLog_Frame(tU32 pCamera_period) {

    Capture_TaskLock();
    LogFrame(pCamera_period);
    Capture_TaskUnlock();
}

void DriveLog_Apply(const tDrive_row* pRow, int pCamera) {
    tCar_spec* c = &gProgram_state.current_car;
    int i;

    c->oldmat = pRow->mat; // PrepareCars starts from it
    c->v = pRow->v;
    c->old_v = pRow->old_v;
    c->omega = pRow->omega;
    c->oldomega = pRow->oldomega;
    c->velocity_car_space = pRow->velocity_car_space;
    c->direction = pRow->direction;
    c->speed = pRow->speed;
    c->speedo_speed = pRow->speedo;
    c->curvature = pRow->curvature;
    c->turn_speed = pRow->turn_speed;
    for (i = 0; i < 4; i++) {
        c->oldd[i] = pRow->oldd[i];
        c->material_index[i] = pRow->material[i];
    }
    c->gear = pRow->gear;
    c->just_changed_gear = pRow->just_changed_gear;
    c->traction_control = pRow->traction_control;
    c->wheel_slip = pRow->wheel_slip;
    c->down_force_flag = pRow->down_force_flag;
    c->number_of_wheels_on_ground = pRow->on_ground;
    c->revs = pRow->revs;
    c->target_revs = pRow->target_revs;
    c->torque = pRow->torque;
    c->acc_force = pRow->acc_force;
    c->brake_force = pRow->brake_force;
    c->grip_multiplier = pRow->grip;
    c->engine_power_multiplier = pRow->power;
    c->damage_multiplier = pRow->damage_mult;
    c->collision_mass_multiplier = pRow->mass_mult;
    for (i = 0; i < 12; i++) {
        c->damage_units[i].damage_level = pRow->damage[i];
    }
    for (i = 0; i < 3; i++) {
        c->power_up_levels[i] = pRow->power_up[i];
    }
    c->collision_flag = pRow->collided;
    c->frame_collision_flag = pRow->frame_collided;
    c->doing_nothing_flag = pRow->idle;
    c->knackered = pRow->car_knackered;
    c->box_face_ref = gFace_num__car - 2; // look for the ground around it again
    if (pCamera) {
        memcpy(gCamera->t.t.mat.m[2], &pRow->cam_axis, sizeof(br_vector3));
        memcpy(gCamera->t.t.mat.m[3], &pRow->cam_pos, sizeof(br_vector3));
        gCamera_yaw = (br_angle)pRow->cam_yaw;
        gCamera_sign = pRow->cam_sign;
        gCamera_mode = pRow->cam_mode;
        gCamera_height = pRow->cam_height;
        gCamera_zoom = pRow->cam_zoom;
        gCamera_pitch = pRow->cam_pitch;
        gCamera_slip = pRow->cam_slip;
        gView_direction = pRow->view;
    }
}

// A save on its way: the head is made by the game, the rows are copied, turned into text and written in the background
typedef struct {
    char path[400];
    char* head;
    size_t head_length;
    size_t head_size;
    unsigned from; // the rows
    unsigned to;
    int failed;
} tDrive_save;

static void HeadAdd(tDrive_save* s, const char* pFormat, ...) {
    va_list args;
    int n;

    if (s->head_size - s->head_length < 4096) {
        char* more = realloc(s->head, s->head_size + 65536);

        if (more == NULL) {
            s->failed = 1;
            return;
        }
        s->head = more;
        s->head_size += 65536;
    }
    va_start(args, pFormat);
    n = vsnprintf(s->head + s->head_length, s->head_size - s->head_length, pFormat, args);
    va_end(args);
    if (n > 0) {
        s->head_length += MIN((size_t)n, s->head_size - s->head_length - 1);
    }
}

static void FreeSave(tDrive_save* s) {

    free(s->head);
    free(s);
}

static tDrive_save* BeginSave(const char* pPath) {
    tDrive_save* s;
    double newest;
    int i;
    int j;
    int k;

    if (gRow_total - gFirst_row < 2) {
        return NULL;
    }
    s = calloc(1, sizeof(tDrive_save));
    if (s == NULL) {
        return NULL;
    }
    snprintf(s->path, sizeof(s->path), "%s", pPath);
    s->to = gRow_total;
    s->from = gFirst_row;
    newest = Row(gRow_total - 1)->real_ms;
    while (newest - Row(s->from)->real_ms > DRIVELOG_SECONDS * 1000.0) {
        s->from++;
    }
    HeadAdd(s, "# dethrace-drive 1\n# version %s\n# race %d\n# track %s\n# car %d\n# car_file %s\n# physics_per_frame %d\n# hires %d\n# width %d\n# height %d\n# fps_limit %d\n",
        Harness_CrashVersion(), gProgram_state.current_race_index, gProgram_state.track_file_name, gProgram_state.current_car.index, gProgram_state.current_car.name,
        harness_game_config.physics_per_frame, gGraf_data_index, harness_game_config.screen_width, harness_game_config.screen_height, (int)harness_game_config.fps);
    for (k = 0; k < gProgram_state.AI_vehicles.number_of_opponents; k++) {
        const tOpponent* o = &gOpponents[gProgram_state.AI_vehicles.opponents[k].index];

        HeadAdd(s, "# opponent %d %s, %s\n", gProgram_state.AI_vehicles.opponents[k].index, o->name, o->car_file_name);
    }
    HeadAdd(s, "# race_name %s\n# laps %d\n# checkpoints %d\n# cops %d\n", gCurrent_race.name, gCurrent_race.total_laps, gCheckpoint_count, gNumber_of_cops_before_faffage);
    for (k = 0; gGame_map.valid && k < gGame_map.ncp; k++) {
        HeadAdd(s, "# checkpoint_%d %.3f %.3f %.3f\n", k + 1, gGame_map.cp[k][0], gGame_map.cp[k][1], gGame_map.cp[k][2]);
    }
    HeadAdd(s, "# about pad_axis: left x, left y, right x, right y, left trigger, right trigger. pad_buttons: one bit each, in the order A, B, X, Y, back, start, LB, RB, d-pad up, down, left, right, left stick, right stick\n");
    HeadAdd(s, "# about keys: the keyboard, one bit for each scan code: key n is bit n %% 32 of keys.(n / 32)\n");
    HeadAdd(s, "# about car_keys: 1 left, 2 right, 4 gas, 8 brake, 16 handbrake, 32 reversing, 64 gear up, 128 gear down, 256 horn\n");
    HeadAdd(s, "# about car_: every opponent (0-4) and cop (5-14). car_id: 1 + number of the opponent, 101 + number of the cop, 0 = no such car. car_does: 1 races, 2 hunts the player, "
               "3 runs away, 4 comes to the player, 5 flies away, 6 wrecked, 7 frozen, 8 waits, 9 comes back, 10 returns to its start\n");
    HeadAdd(s, "# about positions: pos_ and car_x, y, z in game units, map_x and map_y on the map picture (320 x 200). mat, v and other_ are the physics' own, 6.9 times as large\n");
    if (Session_IsMultiplayer()) {
        HeadAdd(s, "# game_type %d\n# players %d\n", (int)gCurrent_net_game->type, gNumber_of_net_players);
        for (k = 0; k < gNumber_of_net_players; k++) {
            HeadAdd(s, "# player_%d %s, %s, %s\n", k, gNet_players[k].player_name, gNet_players[k].car != NULL ? gNet_players[k].car->name : "?",
                Session_SeatOfPlayer(k) >= 0 ? "here" : "at another computer");
        }
        HeadAdd(s, "# about net: 0 everybody at this computer, 1 this computer is the host, 2 it is connected to one. The columns net_name.0 to .5 are about player 0 to 5; net_me is the "
                   "player whose car mat, v, pos_ and so on are about, other_id 201 + number is a player\n");
        HeadAdd(s, "# about net_ping: ms there and back to the computer of that player (everything goes through the host, so at a client all have the way to the host), net_jitter ms, "
                   "net_loss percent, net_silence ms since anything came from there, net_sent and net_received bytes since the game was opened\n");
        HeadAdd(s, "# about net_news: messages about that car worked in so far, net_age how old the last one was in ms, net_corrected how far it moved the car in metres, net_offset how far the "
                   "picture still is from the car in metres (it glides), net_jumps how often the difference was too big to hide\n");
        HeadAdd(s, "# about net_x: net_x, net_y, net_z, net_heading, net_mph where the car of that player is drawn here\n");
    }
    // what the camera and the wheel reported, with the race time
    for (k = CamTune_EventCount() - 1; k >= 0; k--) {
        const char* text;
        unsigned at;

        CamTune_EventAt(k, &at, &text);
        if (CamTune_Now() - at <= DRIVELOG_SECONDS * 1000u) {
            HeadAdd(s, "# event %d %s\n", (int)(gLast_tick_count - gRace_start) - (int)(CamTune_Now() - at), text);
        }
    }
    for (k = 0; k < CamTune_Count(); k++) {
        const tCam_param* p = CamTune_At(k);

        if (*p->value != p->def) {
            HeadAdd(s, "# set:%s %.9g\n", p->name, *p->value);
        }
    }
    for (i = 0; i < COUNT_OF(kFields); i++) {
        for (j = 0; j < kFields[i].count; j++) {
            HeadAdd(s, kFields[i].count > 1 ? "%s%s.%d" : "%s%s", i + j ? "," : "", kFields[i].name, j);
        }
    }
    HeadAdd(s, "\n");
    if (s->failed) {
        FreeSave(s);
        return NULL;
    }
    return s;
}

// The shortest and most frequent numbers without the slow printf; the text is the same
static char* AddNumber(char* p, const char* at, int pType, int pIndex) {

    if (pType == 'i') {
        int v = ((const int*)at)[pIndex];

        if (v >= 0 && v < 10) {
            *p++ = (char)('0' + v);
            return p;
        }
        return p + snprintf(p, 16, "%d", v);
    }
    if (pType == 'f') {
        float v = ((const float*)at)[pIndex];

        if (v == 0.0f && !signbit(v)) {
            *p++ = '0';
            return p;
        }
        return p + snprintf(p, 32, "%.9g", v);
    }
    return p + snprintf(p, 64, "%.3f", ((const double*)at)[pIndex]); // milliseconds: never near 64 characters
}

// Returns the number of rows, 0 if it went wrong. Runs in the background; of the game's data it only touches gBlocks, under the lock.
static int WriteSave(tDrive_save* s) {
    char part[410];
    unsigned row = s->from;
    int count = 0;
    int written = 0;
    int ok;
    int i;
    int j;
    int k;
    FILE* f;
    tDrive_row* rows = malloc((size_t)(s->to - s->from) * sizeof(tDrive_row));
    char* line = malloc(65536);

    if (rows == NULL || line == NULL) {
        free(rows);
        free(line);
        return 0;
    }
    // first a copy, a few rows at a time so that the game never waits; it goes on writing over the oldest ones
    while (row != s->to) {
        Capture_TaskLock();
        for (k = 0; k < 32 && row != s->to; k++, row++) {
            if (row / BLOCK_ROWS >= gFirst_block) {
                rows[count++] = *Row(row);
            }
        }
        Capture_TaskUnlock();
    }
    // under another name until it is complete, so that nobody reads half a file
    snprintf(part, sizeof(part), "%s.part", s->path);
    f = fopen(part, "w");
    if (f == NULL) {
        free(rows);
        free(line);
        return 0;
    }
    fwrite(s->head, 1, s->head_length, f);
    for (k = 0; k < count; k++) {
        char* p = line;

        for (i = 0; i < COUNT_OF(kFields); i++) {
            const char* at = (const char*)&rows[k] + kFields[i].offset;

            for (j = 0; j < kFields[i].count; j++) {
                if (i + j) {
                    *p++ = ',';
                }
                p = AddNumber(p, at, kFields[i].type, j);
            }
        }
        *p++ = '\n';
        fwrite(line, 1, p - line, f);
        written++;
    }
    free(rows);
    free(line);
    ok = !ferror(f);
    ok = fclose(f) == 0 && ok;
    if (ok) {
        remove(s->path); // Windows does not rename over a file
        ok = rename(part, s->path) == 0;
    }
    if (!ok) {
        remove(part);
    }
    return ok ? written : 0;
}

int DriveLog_SaveTo(const char* pPath) {
    tDrive_save* s = BeginSave(pPath);
    int n;

    if (s == NULL) {
        return 0;
    }
    n = WriteSave(s);
    FreeSave(s);
    return n;
}

static void SaveWork(void* pSave) {
    int n = WriteSave(pSave);

    Capture_SetNotice(n ? "Telemetry saved" : "Could not write the telemetry");
    FreeSave(pSave);
}

int DriveLog_Save(char* pMessage, int pMessage_size) {
    char path[400];
    tDrive_save* s;

    if (gRow_total - gFirst_row < 2) {
        snprintf(pMessage, pMessage_size, "Nothing driven yet");
        return 0;
    }
    Capture_NewPath(path, sizeof(path), "csv");
    if (path[0] == 0) {
        snprintf(pMessage, pMessage_size, "Not in the web version");
        return 0;
    }
    s = BeginSave(path);
    if (s == NULL) {
        snprintf(pMessage, pMessage_size, "Not enough memory");
        return 0;
    }
    if (!Capture_Task(SaveWork, s)) {
        FreeSave(s);
        snprintf(pMessage, pMessage_size, "Still saving");
        return 0;
    }
    snprintf(pMessage, pMessage_size, "Saving telemetry");
    return 1;
}

int DriveLog_Load(const char* pPath, tDrive_row** pRows, void (*pSetting)(const char* pName, const char* pValue)) {
    static char line[32768];
    FILE* f = fopen(pPath, "r");
    int column_field[1024];
    int column_index[1024];
    int columns = 0;
    int count = 0;
    int room = 0;
    int known = 0;
    tDrive_row* rows = NULL;

    if (f == NULL) {
        return 0;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '#') {
            char name[64];
            char value[128] = "";

            if (sscanf(line, "# %63s %127[^\n]", name, value) >= 1) {
                known |= strcmp(name, "dethrace-drive") == 0;
                pSetting(name, value);
            }
        } else if (!known) {
            break;
        } else if (columns == 0) {
            char* s;

            for (s = strtok(line, ","); s != NULL && columns < 1024; s = strtok(NULL, ",")) {
                char* dot = strchr(s, '.');
                int i;

                column_index[columns] = dot != NULL ? atoi(dot + 1) : 0;
                if (dot != NULL) {
                    *dot = 0;
                }
                column_field[columns] = -1; // written by another version: left out
                for (i = 0; i < COUNT_OF(kFields); i++) {
                    if (strcmp(kFields[i].name, s) == 0 && column_index[columns] >= 0 && column_index[columns] < kFields[i].count) {
                        column_field[columns] = i;
                    }
                }
                columns++;
            }
        } else {
            char* s = line;
            int k;

            if (count == room) {
                tDrive_row* more = realloc(rows, (room + 4096) * sizeof(tDrive_row));

                if (more == NULL) {
                    break;
                }
                rows = more;
                room += 4096;
            }
            memset(&rows[count], 0, sizeof(tDrive_row));
            for (k = 0; k < columns && *s != 0; k++) {
                double v = strtod(s, &s);

                if (column_field[k] >= 0) {
                    const tField* d = &kFields[column_field[k]];
                    char* at = (char*)&rows[count] + d->offset;

                    if (d->type == 'i') {
                        ((int*)at)[column_index[k]] = (int)v;
                    } else if (d->type == 'f') {
                        ((float*)at)[column_index[k]] = (float)v;
                    } else {
                        ((double*)at)[column_index[k]] = v;
                    }
                }
                if (*s == ',') {
                    s++;
                }
            }
            if (k == columns) {
                count++; // the last line of a file that was cut off is dropped
            }
        }
    }
    fclose(f);
    *pRows = rows;
    return count;
}
