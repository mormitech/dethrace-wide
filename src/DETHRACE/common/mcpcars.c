// dethrace-wide, MCP: the attributes of cars: car_get, car_set and car_compare

#include "car.h"
#include "crush.h"
#include "globvrpb.h"
#include "harness/wide_tuning.h"
#include "loading.h"
#include "mcpparts.h"
#include "utility.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FILE_MPH (4.0 / 9.0) // mph to m/s the way ReadMechanicsData does it

#define RED_LINE_REVS 6000.0

typedef enum {
    eAttr_mass,
    eAttr_inertia_pitch,
    eAttr_inertia_yaw,
    eAttr_inertia_roll,
    eAttr_centre_x,
    eAttr_centre_y,
    eAttr_centre_z,
    eAttr_engine_force,
    eAttr_top_speed,
    eAttr_gears,
    eAttr_engine_multiplier,
    eAttr_speedo_max,
    eAttr_brake_initial,
    eAttr_brake_increase,
    eAttr_grip_front,
    eAttr_grip_rear,
    eAttr_grip_countersteer,
    eAttr_grip_multiplier,
    eAttr_friction_ellipse,
    eAttr_skid_friction,
    eAttr_downforce_speed,
    eAttr_rolling_front,
    eAttr_rolling_rear,
    eAttr_turning_radius,
    eAttr_susp_give_front,
    eAttr_susp_give_rear,
    eAttr_susp_damping,
    eAttr_ride_height,
    eAttr_damage_dealt,
    eAttr_collision_mass,
    eAttr_level_armour,
    eAttr_level_power,
    eAttr_level_offensive,
    eAttr_electro_range,
    eAttr_invulnerable,
    eAttr_underwater,
    eAttr_wall_climber,
    eAttr_damage, // the 12 damage units
    eAttr_count = eAttr_damage + 12
} tAttr_id;

typedef enum {
    eAttr_float,
    eAttr_int,
    eAttr_bool
} tAttr_type;

typedef struct {
    const char* name;
    const char* group;
    const char* unit;
    tAttr_type type;
    double lo;
    double hi;
    const char* text;
} tAttr;

// in the order of tAttr_id
static const tAttr gAttrs[eAttr_count] = {
    { "mass", "body", "t", eAttr_float, 0.05, 1000, "Weight. The inertia and the springs follow; the engine and the brakes keep their force, so a heavier car gets slower." },
    { "inertia_pitch", "body", "", eAttr_float, 0.001, 100000, "Resistance to tipping forwards and backwards." },
    { "inertia_yaw", "body", "", eAttr_float, 0.001, 100000, "Resistance to spinning around." },
    { "inertia_roll", "body", "", eAttr_float, 0.001, 100000, "Resistance to rolling over sideways." },
    { "centre_of_mass_x", "body", "m", eAttr_float, -20, 20, "Centre of mass, sideways. Kept inside the car." },
    { "centre_of_mass_y", "body", "m", eAttr_float, -20, 20, "Centre of mass, height. Lower = harder to roll over; it may be a little below the body." },
    { "centre_of_mass_z", "body", "m", eAttr_float, -20, 20, "Centre of mass, lengthways (the front has the lower z). Kept between the axles." },
    { "engine_force", "engine", "force/mass", eAttr_float, 0.1, 200, "Pull of the engine per tonne, as in the car file. Higher = accelerates harder." },
    { "top_speed_mph", "engine", "mph", eAttr_float, 5, 2000, "Speed at 6000 revs in the top gear (gearing). The controller's trigger aims at speedo_max_mph, so raise both for more speed." },
    { "gears", "engine", "", eAttr_int, 1, 9, "Number of forward gears. Top speed and pull stay the same." },
    { "engine_power_multiplier", "engine", "x", eAttr_float, 0, 100, "What the turbo power-ups change (hot rod = 8). 1 = normal. A running turbo sets it back to 1 when it ends." },
    { "speedo_max_mph", "engine", "mph", eAttr_int, 10, 2000, "End of the speedometer's scale, and the speed at which a fully pulled trigger stops pushing. 0 for cars without a cockpit." },
    { "brake_initial", "brakes", "force/mass", eAttr_float, 0, 50, "Brake force at once, as in the car file (1 = normal)." },
    { "brake_increase", "brakes", "force/mass", eAttr_float, 0, 50, "Brake force added while the brake is held or pulled further." },
    { "grip_front", "tyres", "", eAttr_float, 0, 100, "Grip of the front tyres. Less than the rear = understeer." },
    { "grip_rear", "tyres", "", eAttr_float, 0, 100, "Grip of the rear tyres in normal driving. Less than the front = the tail slides out." },
    { "grip_rear_countersteer", "tyres", "", eAttr_float, 0, 100, "Grip of the rear tyres while the player steers against a slide. Higher than grip_rear = slides are easier to catch." },
    { "grip_multiplier", "tyres", "x", eAttr_float, 0, 100, "What the tyre power-ups change (Grip-o-matic = 3.5, greased = 0.2). 1 = normal." },
    { "friction_ellipse", "tyres", "", eAttr_float, 0.1, 10, "Lengthways grip compared with sideways grip." },
    { "skid_friction", "tyres", "", eAttr_float, 0, 10, "Part of the grip that is left once a tyre skids." },
    { "downforce_speed", "tyres", "", eAttr_float, 1, 1000000, "Lower = the car is pressed harder onto the road at speed." },
    { "rolling_resistance_front", "tyres", "", eAttr_float, 0, 10, "Rolling resistance of the front wheels." },
    { "rolling_resistance_rear", "tyres", "", eAttr_float, 0, 10, "Rolling resistance of the rear wheels." },
    { "turning_radius", "steering", "m", eAttr_float, 0.5, 1000, "Tightest turn at full lock. Lower = sharper steering." },
    { "suspension_give_front", "suspension", "m", eAttr_float, 0.002, 5, "How far the front springs give. Lower = stiffer." },
    { "suspension_give_rear", "suspension", "m", eAttr_float, 0.002, 5, "How far the rear springs give. Lower = stiffer." },
    { "suspension_damping", "suspension", "", eAttr_float, 0, 20, "Damping of the springs. Low = bouncy." },
    { "ride_height", "suspension", "m", eAttr_float, -5, 5, "Height of the body over the wheels." },
    { "damage_dealt_multiplier", "fight", "x", eAttr_float, 0, 100, "Damage this car does to others (Acme Damage Magnifier = 3). 1 = normal." },
    { "collision_mass_multiplier", "fight", "x", eAttr_float, 0.01, 1000, "Weight of the car in crashes with other cars (solid granite car = 50). 1 = normal." },
    { "armour_level", "fight", "level", eAttr_int, 0, 5, "Armour bought in the parts shop." },
    { "power_level", "fight", "level", eAttr_int, 0, 5, "Engine power bought in the parts shop." },
    { "offensive_level", "fight", "level", eAttr_int, 0, 5, "Offensive power bought in the parts shop." },
    { "electro_ray_range", "fight", "game units", eAttr_float, 0, 200, "Pedestrians closer than this are electrocuted (the Electro-bastard Ray = 3.2). 0 = off. Lasts for the race." },
    { "invulnerable", "fight", "", eAttr_bool, 0, 1, "The car takes no damage." },
    { "underwater_ability", "fight", "", eAttr_bool, 0, 1, "Drives normally under water." },
    { "wall_climber", "fight", "", eAttr_bool, 0, 1, "Drives up walls." },
    { "damage_engine", "damage", "%", eAttr_int, 0, 99, "Damage, 99 = broken. An opponent whose engine, transmission or driver breaks is wasted." },
    { "damage_transmission", "damage", "%", eAttr_int, 0, 99, "Damage." },
    { "damage_driver", "damage", "%", eAttr_int, 0, 99, "Damage." },
    { "damage_steering", "damage", "%", eAttr_int, 0, 99, "Damage." },
    { "damage_brake_front_left", "damage", "%", eAttr_int, 0, 99, "Damage." },
    { "damage_brake_front_right", "damage", "%", eAttr_int, 0, 99, "Damage." },
    { "damage_brake_rear_left", "damage", "%", eAttr_int, 0, 99, "Damage." },
    { "damage_brake_rear_right", "damage", "%", eAttr_int, 0, 99, "Damage." },
    { "damage_wheel_front_left", "damage", "%", eAttr_int, 0, 99, "Damage." },
    { "damage_wheel_front_right", "damage", "%", eAttr_int, 0, 99, "Damage." },
    { "damage_wheel_rear_left", "damage", "%", eAttr_int, 0, 99, "Damage." },
    { "damage_wheel_rear_right", "damage", "%", eAttr_int, 0, 99, "Damage." },
};

static double AttrGet(const tCar_spec* c, int pId) {

    switch (pId) {
    case eAttr_mass:
        return c->M;
    case eAttr_inertia_pitch:
    case eAttr_inertia_yaw:
    case eAttr_inertia_roll:
        return c->I.v[pId - eAttr_inertia_pitch];
    case eAttr_centre_x:
    case eAttr_centre_y:
    case eAttr_centre_z:
        return c->cmpos.v[pId - eAttr_centre_x];
    case eAttr_engine_force:
        return c->force_torque_ratio / (c->max_gear * (double)c->M);
    case eAttr_top_speed:
        return c->speed_revs_ratio * (double)c->max_gear * RED_LINE_REVS / FILE_MPH;
    case eAttr_gears:
        return c->max_gear;
    case eAttr_engine_multiplier:
        return c->engine_power_multiplier;
    case eAttr_speedo_max:
        return c->max_speed;
    case eAttr_brake_initial:
        return c->initial_brake / (c->M * 12.0);
    case eAttr_brake_increase:
        return c->brake_increase / (c->M * 12.0);
    case eAttr_grip_front:
        return c->mu[1];
    case eAttr_grip_rear:
        return c->mu[2];
    case eAttr_grip_countersteer:
        return c->mu[0];
    case eAttr_grip_multiplier:
        return c->grip_multiplier;
    case eAttr_friction_ellipse:
        return c->friction_elipticity;
    case eAttr_skid_friction:
        return c->freduction;
    case eAttr_downforce_speed:
        return c->down_force_speed;
    case eAttr_rolling_front:
        return c->rolling_r_front;
    case eAttr_rolling_rear:
        return c->rolling_r_back;
    case eAttr_turning_radius:
        return 1.0 / c->maxcurve;
    case eAttr_susp_give_front:
        return c->susp_give[1] * WORLD_SCALE_D;
    case eAttr_susp_give_rear:
        return c->susp_give[0] * WORLD_SCALE_D;
    case eAttr_susp_damping:
        return c->damping;
    case eAttr_ride_height:
        return c->ride_height;
    case eAttr_damage_dealt:
        return c->damage_multiplier;
    case eAttr_collision_mass:
        return c->collision_mass_multiplier;
    case eAttr_level_armour:
    case eAttr_level_power:
    case eAttr_level_offensive:
        return c->power_up_levels[pId - eAttr_level_armour];
    case eAttr_electro_range:
        return sqrt(c->proxy_ray_distance);
    case eAttr_invulnerable:
        return c->invulnerable != 0;
    case eAttr_underwater:
        return c->underwater_ability != 0;
    case eAttr_wall_climber:
        return c->wall_climber_mode != 0;
    default:
        return c->damage_units[pId - eAttr_damage].damage_level;
    }
}

double McpGame_Clamp(double v, double lo, double hi) {

    return v < lo ? lo : (v > hi ? hi : v);
}

// Sets an attribute and what depends on it. Returns the value that was really set.
static double AttrSet(tCar_spec* c, int pId, double pValue) {
    double v = McpGame_Clamp(pValue, gAttrs[pId].lo, gAttrs[pId].hi);
    double f;
    int i;

    if (gAttrs[pId].type != eAttr_float) {
        v = floor(v + 0.5);
    }
    switch (pId) {
    case eAttr_mass:
        f = v / c->M;
        c->M = (br_scalar)v;
        for (i = 0; i < 3; i++) {
            c->I.v[i] = (br_scalar)(c->I.v[i] * f);
        }
        for (i = 0; i < 2; i++) {
            c->sk[i] = (br_scalar)(c->sk[i] * f);
            c->sb[i] = (br_scalar)(c->sb[i] * f);
        }
        break;
    case eAttr_inertia_pitch:
    case eAttr_inertia_yaw:
    case eAttr_inertia_roll:
        c->I.v[pId - eAttr_inertia_pitch] = (br_scalar)v;
        break;
    case eAttr_centre_x:
    case eAttr_centre_y:
    case eAttr_centre_z:
        i = pId - eAttr_centre_x;
        if (i == 2) {
            // the springs share the weight by the distance to the axles
            double a = c->wpos[0].v[2];
            double b = c->wpos[2].v[2];

            v = McpGame_Clamp(v, (a < b ? a : b) + 0.1 * fabs(a - b), (a > b ? a : b) - 0.1 * fabs(a - b));
        } else {
            // below the body is allowed: that car does not roll over
            double low = c->max_bounds[1].min.v[i];
            double high = c->max_bounds[1].max.v[i];

            v = McpGame_Clamp(v, i == 1 ? low - (high - low) : low, high);
        }
        c->cmpos.v[i] = (br_scalar)v;
        SetCarSuspGiveAndHeight(c, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f);
        break;
    case eAttr_engine_force:
        c->force_torque_ratio = (br_scalar)(c->max_gear * c->M * v);
        break;
    case eAttr_top_speed:
        c->speed_revs_ratio = (br_scalar)(v * FILE_MPH / c->max_gear / RED_LINE_REVS);
        break;
    case eAttr_gears:
        c->speed_revs_ratio = (br_scalar)(c->speed_revs_ratio * c->max_gear / v);
        c->force_torque_ratio = (br_scalar)(c->force_torque_ratio / c->max_gear * v);
        c->max_gear = (int)v;
        if (c->gear > c->max_gear) {
            c->gear = c->max_gear;
        }
        break;
    case eAttr_engine_multiplier:
        c->engine_power_multiplier = (float)v;
        break;
    case eAttr_speedo_max:
        c->max_speed = (int)v;
        break;
    case eAttr_brake_initial:
        c->initial_brake = (br_scalar)(v * c->M * 12.0);
        break;
    case eAttr_brake_increase:
        c->brake_increase = (br_scalar)(v * c->M * 12.0);
        break;
    case eAttr_grip_front:
        c->mu[1] = (br_scalar)v;
        break;
    case eAttr_grip_rear:
        c->mu[2] = (br_scalar)v;
        break;
    case eAttr_grip_countersteer:
        c->mu[0] = (br_scalar)v;
        break;
    case eAttr_grip_multiplier:
        c->grip_multiplier = (float)v;
        break;
    case eAttr_friction_ellipse:
        c->friction_elipticity = (br_scalar)v;
        break;
    case eAttr_skid_friction:
        c->freduction = (br_scalar)v;
        break;
    case eAttr_downforce_speed:
        c->down_force_speed = (br_scalar)v;
        break;
    case eAttr_rolling_front:
        c->rolling_r_front = (br_scalar)v;
        break;
    case eAttr_rolling_rear:
        c->rolling_r_back = (br_scalar)v;
        break;
    case eAttr_turning_radius:
        c->maxcurve = (br_scalar)(1.0 / v);
        break;
    case eAttr_susp_give_front:
    case eAttr_susp_give_rear:
        c->susp_give[pId == eAttr_susp_give_front] = (br_scalar)(v / WORLD_SCALE_D);
        SetCarSuspGiveAndHeight(c, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f);
        break;
    case eAttr_susp_damping:
        c->damping = (br_scalar)v;
        SetCarSuspGiveAndHeight(c, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f);
        break;
    case eAttr_ride_height:
        c->ride_height = (br_scalar)v;
        SetCarSuspGiveAndHeight(c, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f);
        break;
    case eAttr_damage_dealt:
        c->damage_multiplier = (float)v;
        break;
    case eAttr_collision_mass:
        c->collision_mass_multiplier = (float)v;
        break;
    case eAttr_level_armour:
    case eAttr_level_power:
    case eAttr_level_offensive:
        c->power_up_levels[pId - eAttr_level_armour] = (int)v;
        break;
    case eAttr_electro_range:
        c->proxy_ray_distance = (float)(v * v);
        break;
    case eAttr_invulnerable:
        c->invulnerable = (int)v;
        break;
    case eAttr_underwater:
        c->underwater_ability = (int)v;
        break;
    case eAttr_wall_climber:
        c->wall_climber_mode = (int)v;
        break;
    default:
        c->damage_units[pId - eAttr_damage].damage_level = (int)v;
        if (c != ME) {
            SetKnackeredFlag(c);
        }
        break;
    }
    return AttrGet(c, pId);
}

// The car as it was before the first change, for "original" values and the reset. Kept as long as the car is the same one.
typedef struct {
    tCar_spec* car;
    tCar_spec* copy;
    int race_id;
} tOriginal;

static tOriginal gOriginals[24]; // more than a race has cars

static int InThisRace(const tCar_spec* c) {
    int i;

    for (i = 0; i < McpGame_CarCount(); i++) {
        if (McpGame_CarAt(i) == c) {
            return 1;
        }
    }
    for (i = 0; i < McpGame_PlayerCount(); i++) {
        if (gNet_players[i].car == c) {
            return 1;
        }
    }
    return 0;
}

static tCar_spec* Original(tCar_spec* c, int pMake) {
    tOriginal* o = NULL;
    int i;

    for (i = 0; i < COUNT_OF(gOriginals); i++) {
        if (gOriginals[i].car == c) {
            if (strcmp(gOriginals[i].copy->name, c->name) == 0) {
                if (gOriginals[i].race_id != gGame_state.race_id) {
                    // a new race: upgrades may have been bought since
                    gOriginals[i].race_id = gGame_state.race_id;
                    memcpy(gOriginals[i].copy->power_up_levels, c->power_up_levels, sizeof(c->power_up_levels));
                }
                return gOriginals[i].copy;
            }
            o = &gOriginals[i]; // another car lives there now
            o->car = NULL;
        } else if (o == NULL && (gOriginals[i].car == NULL || !InThisRace(gOriginals[i].car))) {
            o = &gOriginals[i];
        }
    }
    if (!pMake) {
        return NULL;
    }
    if (o == NULL) {
        return NULL;
    }
    if (o->copy == NULL) {
        o->copy = (tCar_spec*)malloc(sizeof(tCar_spec));
        if (o->copy == NULL) {
            return NULL;
        }
    }
    o->car = c;
    o->race_id = gGame_state.race_id;
    *o->copy = *c;
    // a power-up may be running: the normal state is without it
    o->copy->engine_power_multiplier = 1.0f;
    o->copy->grip_multiplier = 1.0f;
    o->copy->damage_multiplier = 1.0f;
    o->copy->collision_mass_multiplier = 1.0f;
    o->copy->invulnerable = 0;
    o->copy->underwater_ability = 0;
    o->copy->wall_climber_mode = 0;
    return o->copy;
}

static int AttrChanged(const tCar_spec* c, const tCar_spec* pOriginal, int pId) {
    double a = AttrGet(c, pId);
    double b = AttrGet(pOriginal, pId);

    return pId < eAttr_damage && fabs(a - b) > 1e-5 * (fabs(a) + fabs(b));
}

static void ResetCar(tCar_spec* c, const tCar_spec* o) {
    int i;

    c->M = o->M;
    c->I = o->I;
    c->cmpos = o->cmpos;
    c->force_torque_ratio = o->force_torque_ratio;
    c->speed_revs_ratio = o->speed_revs_ratio;
    c->max_gear = o->max_gear;
    if (c->gear > c->max_gear) {
        c->gear = c->max_gear;
    }
    c->max_speed = o->max_speed;
    c->initial_brake = o->initial_brake;
    c->brake_increase = o->brake_increase;
    c->friction_elipticity = o->friction_elipticity;
    c->freduction = o->freduction;
    c->down_force_speed = o->down_force_speed;
    c->rolling_r_front = o->rolling_r_front;
    c->rolling_r_back = o->rolling_r_back;
    c->maxcurve = o->maxcurve;
    c->damping = o->damping;
    c->ride_height = o->ride_height;
    for (i = 0; i < 3; i++) {
        c->mu[i] = o->mu[i];
        c->power_up_levels[i] = o->power_up_levels[i];
    }
    c->susp_give[0] = o->susp_give[0];
    c->susp_give[1] = o->susp_give[1];
    c->engine_power_multiplier = o->engine_power_multiplier;
    c->grip_multiplier = o->grip_multiplier;
    c->damage_multiplier = o->damage_multiplier;
    c->collision_mass_multiplier = o->collision_mass_multiplier;
    c->invulnerable = o->invulnerable;
    c->underwater_ability = o->underwater_ability;
    c->wall_climber_mode = o->wall_climber_mode;
    c->proxy_ray_distance = o->proxy_ray_distance;
    SetCarSuspGiveAndHeight(c, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f);
}

static void PutAttr(tText* t, const tCar_spec* c, int pId) {

    if (gAttrs[pId].type == eAttr_bool) {
        McpGame_Put(t, "%s", McpGame_Bool(AttrGet(c, pId) != 0.0));
    } else {
        McpGame_PutNumber(t, AttrGet(c, pId));
    }
}

static void CarPosition(const tCar_spec* c, br_vector3* pPos) {

    BrVector3Copy(pPos, &c->car_master_actor->t.t.translate.t);
    if (pPos->v[0] > 500.0f) {
        // a car that is switched off is parked outside the world
        BrVector3Sub(pPos, pPos, &gDisabled_vector);
    }
}

static double Heading(const br_matrix34* m) {

    return atan2(m->m[2][0], m->m[2][2]) * 180.0 / 3.14159265358979;
}

// distance and bearing (+ = right) from the player's car
static void FromMe(const br_vector3* pPos, double* pDist, double* pBearing) {
    const br_matrix34* m = &ME->car_master_actor->t.t.mat;
    double dx = pPos->v[0] - m->m[3][0];
    double dy = pPos->v[1] - m->m[3][1];
    double dz = pPos->v[2] - m->m[3][2];
    double b = Heading(m) - atan2(-dx, -dz) * 180.0 / 3.14159265358979;

    while (b > 180.0) {
        b -= 360.0;
    }
    while (b <= -180.0) {
        b += 360.0;
    }
    *pDist = sqrt(dx * dx + dy * dy + dz * dz);
    *pBearing = *pDist > 0.001 ? b : 0.0;
}

void McpGame_PutCarState(tText* t, int pIndex) {
    const tCar_spec* c = McpGame_CarAt(pIndex);
    br_vector3 pos;
    double dist;
    double bearing;

    CarPosition(c, &pos);
    FromMe(&pos, &dist, &bearing);
    McpGame_Put(t, "\"speed_mph\":%.1f,\"pos\":[%.2f,%.2f,%.2f],\"heading\":%.1f,\"wasted\":%s", c->speedo_speed * (double)WIDE_MPH_PER_SPEEDO, pos.v[0], pos.v[1], pos.v[2],
        Heading(&c->car_master_actor->t.t.mat), McpGame_Bool(c->knackered));
    if (pIndex > 0) {
        McpGame_Put(t, ",\"distance\":%.1f,\"bearing\":%.0f", dist, bearing);
    }
}

int McpToolCarGet(tText* t, const tGame_tool_args* a) {
    int index = McpGame_FindCar(a->car);
    tCar_spec* c;
    tCar_spec* o;
    char label[48];
    const char* group = NULL;
    int i;
    int first = 1;

    if (index < 0 || McpGame_CarAt(index) == NULL) {
        McpGame_PutCarError(t, a->car, index);
        return 1;
    }
    c = McpGame_CarAt(index);
    o = Original(c, 0);
    McpGame_CarLabel(index, label, sizeof(label));
    McpGame_Put(t, "{\"car\":");
    McpGame_PutString(t, label);
    McpGame_Put(t, ",\"driver\":");
    McpGame_PutString(t, index >= PLAYERS ? gNet_players[index - PLAYERS].player_name : index == 0 ? gProgram_state.player_name[gProgram_state.frank_or_anniness]
                                                                                                   : c->driver_name);
    McpGame_Put(t, ",\"file\":");
    McpGame_PutString(t, c->name);
    McpGame_Put(t, ",\n\"state\":{");
    McpGame_PutCarState(t, index);
    McpGame_Put(t, ",\"gear\":%d,\"revs\":%.0f,\"wheels_on_ground\":%d,\"steering_deg\":%.1f,\"skidding\":%s,\"in_water\":%s,\"size_m\":[%.2f,%.2f,%.2f]}", c->gear, c->revs, c->number_of_wheels_on_ground,
        c->steering_angle, McpGame_Bool(c->wheel_slip), McpGame_Bool(c->water_depth_factor != 1.0f && c->water_d != 10000.0f), c->max_bounds[1].max.v[0] - c->max_bounds[1].min.v[0],
        c->max_bounds[1].max.v[1] - c->max_bounds[1].min.v[1], c->max_bounds[1].max.v[2] - c->max_bounds[1].min.v[2]);
    if (a->describe) {
        McpGame_Put(t, ",\n\"attributes\":[");
        for (i = 0; i < eAttr_count; i++) {
            const tAttr* p = &gAttrs[i];

            if (a->group != NULL && !McpGame_SameText(a->group, p->group)) {
                continue;
            }
            McpGame_Put(t, "%s\n{\"name\":\"%s\",\"group\":\"%s\",\"value\":", first ? "" : ",", p->name, p->group);
            first = 0;
            PutAttr(t, c, i);
            if (o != NULL && AttrChanged(c, o, i)) {
                McpGame_Put(t, ",\"original\":");
                PutAttr(t, o, i);
            }
            if (p->unit[0] != '\0') {
                McpGame_Put(t, ",\"unit\":\"%s\"", p->unit);
            }
            if (p->type != eAttr_bool) {
                McpGame_Put(t, ",\"min\":%.6g,\"max\":%.6g", p->lo, p->hi);
            }
            McpGame_Put(t, ",\"about\":");
            McpGame_PutString(t, p->text);
            McpGame_Put(t, "}");
        }
        McpGame_Put(t, "]");
    } else {
        for (i = 0; i < eAttr_count; i++) {
            if (a->group != NULL && !McpGame_SameText(a->group, gAttrs[i].group)) {
                continue;
            }
            if (group == NULL || strcmp(group, gAttrs[i].group) != 0) {
                McpGame_Put(t, "%s,\n\"%s\":{", group == NULL ? "" : "}", gAttrs[i].group);
                group = gAttrs[i].group;
            } else {
                McpGame_Put(t, ",");
            }
            McpGame_Put(t, "\"%s\":", gAttrs[i].name);
            PutAttr(t, c, i);
        }
        if (group != NULL) {
            McpGame_Put(t, "}");
        }
        McpGame_Put(t, ",\n\"changed_from\":{");
        for (i = 0; o != NULL && i < eAttr_count; i++) {
            if (AttrChanged(c, o, i)) {
                McpGame_Put(t, "%s\"%s\":", first ? "" : ",", gAttrs[i].name);
                first = 0;
                PutAttr(t, o, i);
            }
        }
        McpGame_Put(t, "}");
    }
    McpGame_Put(t, "}");
    return 0;
}

int McpToolCarSet(tText* t, const tGame_tool_args* a) {
    int index = McpGame_FindCar(a->car);
    tCar_spec* c;
    char label[48];
    double before;
    double now;
    int i;

    if (index < 0 || McpGame_CarAt(index) == NULL) {
        McpGame_PutCarError(t, a->car, index);
        return 1;
    }
    c = McpGame_CarAt(index);
    McpGame_CarLabel(index, label, sizeof(label));
    if (a->name != NULL && McpGame_SameText(a->name, "reset")) {
        const tCar_spec* o = Original(c, 0);

        if (o == NULL) {
            McpGame_Put(t, "%s: nothing was changed.\n", label);
        } else {
            ResetCar(c, o);
            McpGame_Put(t, "%s: every attribute is back to its original value (damage is left as it is).\n", label);
        }
        return 0;
    }
    for (i = 0; i < eAttr_count; i++) {
        if (a->name != NULL && McpGame_SameText(a->name, gAttrs[i].name)) {
            break;
        }
    }
    if (i == eAttr_count) {
        McpGame_Put(t, "Unknown attribute \"%.60s\". car_get lists them.\n", a->name != NULL ? a->name : "");
        return 1;
    }
    if (!a->has_value || a->value != a->value) {
        McpGame_Put(t, "%s: give a number.\n", gAttrs[i].name);
        return 1;
    }
    if (Original(c, 1) == NULL) {
        McpGame_Put(t, "Out of memory.\n");
        return 1;
    }
    before = AttrGet(c, i);
    now = AttrSet(c, i, a->value);
    McpGame_Put(t, "%s: %s %.6g -> %.6g%s", label, gAttrs[i].name, before, now, gAttrs[i].unit[0] ? " " : "");
    McpGame_Put(t, "%s%s\n", gAttrs[i].unit, fabs(now - a->value) > 1e-4 * (1.0 + fabs(a->value)) ? " (limited to what is allowed)" : "");
    return 0;
}

// Reads the driving values of a car that is not in the race from its file. The caller frees it.
static tCar_spec* ReadCarFile(const char* pFile) {
    tPath_name path;
    char s[256];
    FILE* f;
    tCar_spec* c;
    static br_actor actor; // stays at zero: only shifts the bounds
    int lines = 0;
    int found = 0;
    int i;

    PathCat(path, gApplication_path, "CARS");
    PathCat(path, path, (char*)pFile);
    AllowOpenToFail();
    f = DRfopen(path, "rt");
    DoNotAllowOpenToFail();
    if (f == NULL) {
        return NULL;
    }
    while (GetALineAndDontArgue(f, s) != NULL) {
        if (McpGame_HasText(s, "MECHANICS")) {
            found = 1;
            break;
        }
        lines++;
    }
    fclose(f);
    if (!found) {
        return NULL;
    }
    f = DRfopen(path, "rt");
    if (f == NULL) {
        return NULL;
    }
    c = (tCar_spec*)calloc(1, sizeof(tCar_spec));
    if (c != NULL) {
        // ReadMechanicsData wants to read the headline itself
        for (i = 0; i < lines; i++) {
            GetALineAndDontArgue(f, s);
        }
        c->car_model_actors[0].actor = &actor;
        snprintf(c->name, sizeof(c->name), "%s", pFile);
        ReadMechanicsData(f, c);
        c->engine_power_multiplier = 1.0f;
        c->grip_multiplier = 1.0f;
        c->damage_multiplier = 1.0f;
        c->collision_mass_multiplier = 1.0f;
    }
    fclose(f);
    return c;
}

typedef struct {
    char label[64];
    const tCar_spec* car;
    tCar_spec* owned; // read from a file
} tCompared;

static int AddFromFile(tCompared* pList, int pCount, const char* pLabel, const char* pFile) {
    tCar_spec* c;

    if (pCount >= MAX_CARS_IN_ANSWER) {
        return pCount;
    }
    c = ReadCarFile(pFile);
    if (c == NULL) {
        return pCount;
    }
    snprintf(pList[pCount].label, sizeof(pList[pCount].label), "%s", pLabel);
    pList[pCount].car = c;
    pList[pCount].owned = c;
    return pCount + 1;
}

static int AddFromRace(tCompared* pList, int pCount, int pIndex) {

    if (pCount >= MAX_CARS_IN_ANSWER || McpGame_CarAt(pIndex) == NULL) {
        return pCount;
    }
    McpGame_CarLabel(pIndex, pList[pCount].label, sizeof(pList[pCount].label));
    pList[pCount].car = McpGame_CarAt(pIndex);
    pList[pCount].owned = NULL;
    return pCount + 1;
}

int McpToolCarCompare(tText* t, const tGame_tool_args* a) {
    static tCompared list[MAX_CARS_IN_ANSWER];
    int count = 0;
    int i;
    int k = 0;
    int first = 1;
    int error = 0;

    if (a->cars != NULL && a->cars[0] != '\0') {
        const char* p = a->cars;

        while (*p != '\0' && !error) {
            char name[64];
            size_t n = 0;
            int index;

            while (*p == ' ' || *p == ',') {
                p++;
            }
            while (*p != '\0' && *p != ',') {
                if (n + 1 < sizeof(name)) {
                    name[n++] = *p;
                }
                p++;
            }
            while (n > 0 && name[n - 1] == ' ') {
                n--;
            }
            name[n] = '\0';
            if (n == 0) {
                continue;
            }
            index = McpGame_FindCar(name);
            if (index >= 0) {
                count = AddFromRace(list, count, index);
                continue;
            }
            // not in the race: any car of the game, by driver or file
            for (i = 0; index == -1 && i < gNumber_of_racers; i++) {
                if (McpGame_HasText(gOpponents[i].name, name) || McpGame_HasText(gOpponents[i].car_file_name, name)) {
                    k = AddFromFile(list, count, gOpponents[i].name, gOpponents[i].car_file_name);
                    if (k > count) {
                        break;
                    }
                }
            }
            if (index == -2 || i >= gNumber_of_racers) {
                McpGame_PutCarError(t, name, index);
                McpGame_Put(t, " Other cars of the game can be named by driver or car file.");
                error = 1;
            } else {
                count = k;
            }
        }
    } else if (a->all) {
        count = AddFromRace(list, count, 0);
        for (i = 0; i < gNumber_of_racers; i++) {
            count = AddFromFile(list, count, gOpponents[i].name, gOpponents[i].car_file_name);
        }
    } else {
        for (i = McpGame_PlayerCount() > 0; i <= gProgram_state.AI_vehicles.number_of_opponents; i++) {
            count = AddFromRace(list, count, i);
        }
        for (i = 0; i < McpGame_PlayerCount(); i++) {
            count = AddFromRace(list, count, PLAYERS + i);
        }
    }
    if (!error) {
        McpGame_Put(t, "{\"cars\":[");
        for (k = 0; k < count; k++) {
            McpGame_Put(t, "%s", k ? "," : "");
            McpGame_PutString(t, list[k].label);
        }
        McpGame_Put(t, "],\n\"files\":[");
        for (k = 0; k < count; k++) {
            McpGame_Put(t, "%s", k ? "," : "");
            McpGame_PutString(t, list[k].car->name);
        }
        McpGame_Put(t, "],\n\"in_race\":[");
        for (k = 0; k < count; k++) {
            McpGame_Put(t, "%s%s", k ? "," : "", McpGame_Bool(list[k].owned == NULL));
        }
        McpGame_Put(t, "],\n\"attributes\":{");
        for (i = 0; i < eAttr_count; i++) {
            // damage only when asked for
            if (a->group != NULL ? !McpGame_SameText(a->group, gAttrs[i].group) : i >= eAttr_damage) {
                continue;
            }
            McpGame_Put(t, "%s\n\"%s\":[", first ? "" : ",", gAttrs[i].name);
            first = 0;
            for (k = 0; k < count; k++) {
                McpGame_Put(t, "%s", k ? "," : "");
                if ((i == eAttr_speedo_max && list[k].car->max_speed == 0) || (list[k].owned != NULL && (i >= eAttr_level_armour))) {
                    McpGame_Put(t, "null"); // only known for cars that are loaded
                } else {
                    PutAttr(t, list[k].car, i);
                }
            }
            McpGame_Put(t, "]");
        }
        McpGame_Put(t, "},\n\"note\":\"One value per car, in the order of cars. in_race false: read from the car's file, so without upgrades and changes. "
                       "Opponents far from you, or following their path, do not use the engine values: the computer moves them.\"}");
    }
    for (k = 0; k < count; k++) {
        free(list[k].owned);
        list[k].owned = NULL;
    }
    return error;
}
