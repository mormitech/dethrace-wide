// dethrace-wide: what goes on in the race, for the MCP tools, the recorded drives and the crash report (harness/gamestate.h)

#include "gamestatus.h"
#include "finteray.h"
#include "globvars.h"
#include "globvrkm.h"
#include "harness/camtune.h"
#include "harness/gamestate.h"
#include "harness/wide_tuning.h"
#include "opponent.h"
#include "pedestrn.h"
#include <stdlib.h>

#ifdef DETHRACE_FIX_BUGS

// dethrace-wide: fills the race snapshot for the MCP tools game_get_state and game_get_map
static double GsHeading(const br_vector3* pForward) {

    return atan2(-pForward->v[0], -pForward->v[2]) * 180.0 / 3.14159265358979;
}

// the bearing of something at (dx, dz) from the car, + = right, - = left, degrees
static double GsBearing(double pDx, double pDz, double pHeading_deg) {
    double b = GsHeading(&(br_vector3){ { (float)pDx, 0.0f, (float)pDz } }) - 0.0;
    double rel = pHeading_deg - b; /* heading grows to the left, so (heading - target) grows to the right */

    while (rel > 180.0) {
        rel -= 360.0;
    }
    while (rel < -180.0) {
        rel += 360.0;
    }
    return rel;
}

void GameStateUpdate(tCar_spec* c) {
    static int frame = 0;
    static int race_id = 0;
    static int was_racing = 0;
    tGame_state* g = &gGame_state;
    int i;
    double heading;

    if (gSeat_active != 0) {
        return; // split screen: "me" is the first player
    }
    g->valid = 1;
    g->updated_ms = CamTune_Now();
    g->racing = gProgram_state.racing && c->car_master_actor != NULL;
    if (!g->racing) {
        was_racing = 0;
        return;
    }
    if (!was_racing) {
        was_racing = 1;
        race_id++;
        gGame_map.valid = 0;
    }
    g->race_id = race_id;
    g->finished = gRace_finished != 0;
    snprintf(g->track, sizeof(g->track), "%s", gCurrent_race.name);
    g->lap = gLap;
    g->laps = gCurrent_race.total_laps;
    g->checkpoint = gCheckpoint;
    g->checkpoints = gCheckpoint_count;
    g->time_left_s = gTimer / 1000.0;
    g->credits = gProgram_state.credits;
    g->peds_killed = gProgram_state.peds_killed;
    {
        const br_matrix34* m = &c->car_master_actor->t.t.mat;
        br_vector3 fwd = { { -m->m[2][0], 0.0f, -m->m[2][2] } };

        g->x = m->m[3][0];
        g->y = m->m[3][1];
        g->z = m->m[3][2];
        heading = GsHeading(&fwd);
        g->heading_deg = heading;
        g->upside_down = m->m[1][1] < 0.0f;
    }
    g->speed_mph = c->speedo_speed * (double)WIDE_MPH_PER_SPEEDO;
    g->gear = c->gear;
    g->yaw_rate = BrVector3Length(&c->omega);
    g->wrecked = c->knackered != 0;
    for (i = 0; i < GS_DAMAGE_UNITS; i++) {
        g->damage[i] = c->damage_units[i].damage_level;
    }
    // the map, once per race
    if (!gGame_map.valid && gProgram_state.AI_vehicles.path_nodes != NULL) {
        tGame_map* m = &gGame_map;
        int n = gProgram_state.AI_vehicles.number_of_path_nodes;
        int ns = gProgram_state.AI_vehicles.number_of_path_sections;

        free(m->nodes);
        free(m->sections);
        m->nodes = (double(*)[3])malloc(sizeof(double[3]) * (size_t)(n > 0 ? n : 1));
        m->sections = malloc(sizeof(m->sections[0]) * (size_t)(ns > 0 ? ns : 1));
        if (m->nodes != NULL && m->sections != NULL) {
            m->nnodes = n;
            m->nsections = ns;
            for (i = 0; i < n; i++) {
                m->nodes[i][0] = gProgram_state.AI_vehicles.path_nodes[i].p.v[0];
                m->nodes[i][1] = gProgram_state.AI_vehicles.path_nodes[i].p.v[1];
                m->nodes[i][2] = gProgram_state.AI_vehicles.path_nodes[i].p.v[2];
            }
            for (i = 0; i < ns; i++) {
                const tPath_section* sec = &gProgram_state.AI_vehicles.path_sections[i];

                m->sections[i].a = sec->node_indices[0];
                m->sections[i].b = sec->node_indices[1];
                m->sections[i].width = sec->width;
                m->sections[i].length = sec->length;
                m->sections[i].one_way = sec->one_way;
                m->sections[i].type = sec->type;
                m->sections[i].min_speed[0] = sec->min_speed[0];
                m->sections[i].min_speed[1] = sec->min_speed[1];
                m->sections[i].max_speed[0] = sec->max_speed[0];
                m->sections[i].max_speed[1] = sec->max_speed[1];
            }
            m->ncp = gCurrent_race.check_point_count > 10 ? 10 : gCurrent_race.check_point_count;
            for (i = 0; i < m->ncp; i++) {
                const tCheckpoint* cp = &gCurrent_race.checkpoints[i];
                double sx = 0, sy = 0, sz = 0, size = 0;
                int k;

                for (k = 0; k < 4; k++) {
                    sx += cp->vertices[0][k].v[0];
                    sy += cp->vertices[0][k].v[1];
                    sz += cp->vertices[0][k].v[2];
                }
                m->cp[i][0] = sx / 4;
                m->cp[i][1] = sy / 4;
                m->cp[i][2] = sz / 4;
                for (k = 0; k < 4; k++) {
                    double dx = cp->vertices[0][k].v[0] - m->cp[i][0];
                    double dz = cp->vertices[0][k].v[2] - m->cp[i][2];

                    if (sqrt(dx * dx + dz * dz) > size) {
                        size = sqrt(dx * dx + dz * dz);
                    }
                }
                m->cp[i][3] = size * 2;
            }
            m->race_id = race_id;
            snprintf(m->track, sizeof(m->track), "%s", gCurrent_race.name);
            m->valid = 1;
        }
    }
    // the next checkpoint
    g->cp_dist = 0;
    g->cp_bearing = 0;
    if (gGame_map.valid && g->checkpoint >= 1 && g->checkpoint <= gGame_map.ncp) {
        double dx = gGame_map.cp[g->checkpoint - 1][0] - g->x;
        double dz = gGame_map.cp[g->checkpoint - 1][2] - g->z;

        g->cp_dist = sqrt(dx * dx + dz * dz);
        g->cp_bearing = GsBearing(dx, dz, heading);
    }
    // the road under the car (a search of all sections, so not every frame)
    if ((frame++ & 3) == 0) {
        br_vector3 dir;
        br_vector3 inter;
        br_scalar dist;
        tS16 sec = -1;

        if (gProgram_state.AI_vehicles.number_of_path_sections > 0) {
            br_vector3 pos;

            BrVector3Set(&pos, (float)g->x, (float)g->y, (float)g->z);
            sec = FindNearestPathSection(&pos, &dir, &inter, &dist);
            if (sec >= 0 && sec < gProgram_state.AI_vehicles.number_of_path_sections) {
                const tPath_section* ps = &gProgram_state.AI_vehicles.path_sections[sec];
                double dlen = sqrt(dir.v[0] * dir.v[0] + dir.v[2] * dir.v[2]);
                double dxn = dlen > 0 ? dir.v[0] / dlen : 0;
                double dzn = dlen > 0 ? dir.v[2] / dlen : 1;
                /* + = right of the centre line as seen when driving along the section direction that points the way the car points */
                double ox = g->x - inter.v[0];
                double oz = g->z - inter.v[2];
                double hr = heading * 3.14159265358979 / 180.0;
                double fx = -sin(hr);
                double fz = -cos(hr);
                double along_dot = dxn * fx + dzn * fz;
                double sgn = along_dot >= 0 ? 1.0 : -1.0;
                /* right vector of a direction (x,z) in this heading convention is (z, -x)... for forward (-sin h, -cos h) right = (cos h, -sin h) = (-fz, fx) */
                double rx = -dzn * sgn;
                double rz = dxn * sgn;

                g->road_valid = 1;
                g->road_section = sec;
                g->road_width = ps->width;
                g->road_offset_right = ox * rx + oz * rz;
                g->on_road = fabs(g->road_offset_right) <= ps->width / 2.0 + 0.2;
                g->road_dir_bearing = GsBearing(dxn * sgn, dzn * sgn, heading);
            } else {
                g->road_valid = 0;
            }
        }
    }
    // walls: eight rays around the car (and a look at the ground ahead), every fourth frame
    if ((frame & 3) == 1) {
        int a;
        double hr = heading * 3.14159265358979 / 180.0;
        double fx = -sin(hr);
        double fz = -cos(hr);
        double rx = cos(hr);
        double rz = -sin(hr);

        for (a = 0; a < 8; a++) {
            double ang = a * 3.14159265358979 / 4.0;
            br_vector3 origin;
            br_vector3 dir;
            br_vector3 nor;
            br_scalar t = 0.0f;
            br_material* mat = NULL;

            BrVector3Set(&origin, (float)g->x, (float)g->y + 0.15f, (float)g->z);
            BrVector3Set(&dir, (float)(fx * cos(ang) + rx * sin(ang)), 0.0f, (float)(fz * cos(ang) + rz * sin(ang)));
            t = 100.0f;
            FindFace(&origin, &dir, &nor, &t, &mat);
            g->wall[a] = (mat != NULL && t > 0.0f && t < 99.0f) ? t : 99.0;
        }
        {
            br_vector3 origin;
            br_vector3 down;
            br_vector3 nor;
            br_scalar t = 100.0f;
            br_material* mat = NULL;

            BrVector3Set(&origin, (float)(g->x + fx * 3.0), (float)g->y + 0.3f, (float)(g->z + fz * 3.0));
            BrVector3Set(&down, 0.0f, -1.0f, 0.0f);
            FindFace(&origin, &down, &nor, &t, &mat);
            g->drop_ahead = !(mat != NULL && t > 0.0f && t < 2.0f);
        }
        g->walls_valid = 1;
    }
    {
        static int prev_coll;
        static int prev_race = -1;

        if (g->race_id != prev_race) {
            prev_race = g->race_id;
            g->collisions = 0;
            prev_coll = 0;
        }
        if (c->frame_collision_flag && !prev_coll) {
            g->collisions++;
        }
        prev_coll = c->frame_collision_flag != 0;
        g->cp_serial = g->lap * 1000 + g->checkpoint;
    }
    // the 5 nearest live pedestrians (every fourth frame)
    if ((frame & 3) == 1 && gPedestrian_array != NULL) {
        int pi;

        g->nbpeds = 0;
        for (pi = 0; pi < gTotal_peds; pi++) {
            tPedestrian_data* pd = &gPedestrian_array[pi];
            double dx;
            double dz;
            double dist;
            int k;

            if (pd->actor == NULL || !pd->active || pd->hit_points <= 0) {
                continue;
            }
            dx = pd->pos.v[0] - g->x;
            dz = pd->pos.v[2] - g->z;
            dist = sqrt(dx * dx + dz * dz);
            if (dist > 80.0) {
                continue;
            }
            for (k = g->nbpeds; k > 0 && g->peds[k - 1].dist > dist; k--) {
                if (k < 5) {
                    g->peds[k] = g->peds[k - 1];
                }
            }
            if (k < 5) {
                g->peds[k].dist = dist;
                g->peds[k].bearing = GsBearing(dx, dz, heading);
                if (g->nbpeds < 5) {
                    g->nbpeds++;
                }
            }
        }
    }
    // the nearest other cars
    g->ncars = 0;
    for (i = 0; i < gNum_active_cars; i++) {
        tCar_spec* o = gActive_car_list[i];
        double dx;
        double dz;
        double dist;
        int k;
        tGs_car e;

        if (o == NULL || o == c || o->car_master_actor == NULL) {
            continue;
        }
        dx = o->car_master_actor->t.t.mat.m[3][0] - g->x;
        dz = o->car_master_actor->t.t.mat.m[3][2] - g->z;
        dist = sqrt(dx * dx + dz * dz);
        snprintf(e.name, sizeof(e.name), "%s", o->driver_name[0] ? o->driver_name : "car");
        e.dist = dist;
        e.bearing = GsBearing(dx, dz, heading);
        e.speed_mph = o->speedo_speed * (double)WIDE_MPH_PER_SPEEDO;
        e.x = o->car_master_actor->t.t.mat.m[3][0];
        e.z = o->car_master_actor->t.t.mat.m[3][2];
        e.wasted = o->knackered != 0;
        for (k = g->ncars; k > 0 && g->cars[k - 1].dist > e.dist; k--) {
            if (k < GS_MAX_CARS) {
                g->cars[k] = g->cars[k - 1];
            }
        }
        if (k < GS_MAX_CARS) {
            g->cars[k] = e;
            if (g->ncars < GS_MAX_CARS) {
                g->ncars++;
            }
        }
    }
}

#endif
