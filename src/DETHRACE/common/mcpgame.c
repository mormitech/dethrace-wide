#include "mcpgame.h"
#include "brender.h"
#include "car.h"
#include "constants.h"
#include "controls.h"
#include "crush.h"
#include "displays.h"
#include "globvars.h"
#include "globvrkm.h"
#include "globvrpb.h"
#include "harness/gamestate.h"
#include "harness/gametools.h"
#include "loading.h"
#include "netcars.h"
#include "netgame.h"
#include "netonline.h"
#include "session.h"
#include "opponent.h"
#include "pedestrn.h"
#include "powerup.h"
#include "netgame.h"
#include "session.h"
#include "structur.h"
#include "utility.h"
#include "weather.h"
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// dethrace-wide: the game's side of the MCP tools for cheats, cars, race, opponents and map. The MCP server runs inside the
// game loop, so everything here is on the game thread. Changes are only made from ServiceGameInRace, the place where the
// game handles its own cheat keys (CheckKevKeys).

#define MPH_FACTOR 15525.0       // speedo_speed to mph
#define FILE_MPH (4.0 / 9.0)     // mph to m/s the way ReadMechanicsData does it
#define RED_LINE_REVS 6000.0
#define MAX_CARS_IN_ANSWER 64

static int gMcp_in_race;

// ---------------------------------------------------------------------------------------------------------------------
// text
// ---------------------------------------------------------------------------------------------------------------------

typedef struct {
    char* d;
    size_t n;
    size_t cap;
} tText;

static void PutBytes(tText* t, const char* s, size_t n) {

    if (t->n + n + 1 > t->cap) {
        t->cap = (t->n + n + 1) * 2 + 1024;
        t->d = (char*)realloc(t->d, t->cap);
        if (t->d == NULL) {
            abort();
        }
    }
    memcpy(t->d + t->n, s, n);
    t->n += n;
    t->d[t->n] = '\0';
}

static void Put(tText* t, const char* pFormat, ...) {
    char s[700];
    int n;
    va_list ap;

    va_start(ap, pFormat);
    n = vsnprintf(s, sizeof(s), pFormat, ap);
    va_end(ap);
    if (n < 0) {
        return;
    }
    PutBytes(t, s, n < (int)sizeof(s) ? (size_t)n : sizeof(s) - 1);
}

// a JSON string; game texts are in the game's own character set, so only plain characters pass
static void PutString(tText* t, const char* s) {

    PutBytes(t, "\"", 1);
    for (; *s != '\0'; s++) {
        unsigned char c = (unsigned char)*s;

        if (c == '"' || c == '\\') {
            PutBytes(t, "\\", 1);
        }
        if (c >= 32 && c < 127) {
            PutBytes(t, s, 1);
        } else {
            PutBytes(t, "?", 1);
        }
    }
    PutBytes(t, "\"", 1);
}

static void PutNumber(tText* t, double v) {

    if (v != v || v > 1e30 || v < -1e30) {
        Put(t, "null");
    } else {
        Put(t, "%.6g", v);
    }
}

static const char* Bool(int b) {

    return b ? "true" : "false";
}

static int SameText(const char* a, const char* b) {

    while (*a != '\0' && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
        a++;
        b++;
    }
    return tolower((unsigned char)*a) == tolower((unsigned char)*b);
}

static int HasText(const char* pText, const char* pPart) {

    for (; *pText != '\0'; pText++) {
        size_t i = 0;

        while (pPart[i] != '\0' && tolower((unsigned char)pText[i]) == tolower((unsigned char)pPart[i])) {
            i++;
        }
        if (pPart[i] == '\0') {
            return 1;
        }
    }
    return 0;
}

// "Pedestrian Electro-bastard Ray" -> "pedestrian_electro_bastard_ray"
static void Slug(char* pOut, size_t pSize, const char* pText) {
    size_t n = 0;

    for (; *pText != '\0' && n + 1 < pSize; pText++) {
        if (isalnum((unsigned char)*pText)) {
            pOut[n++] = (char)tolower((unsigned char)*pText);
        } else if (n > 0 && pOut[n - 1] != '_') {
            pOut[n++] = '_';
        }
    }
    while (n > 0 && pOut[n - 1] == '_') {
        n--;
    }
    pOut[n] = '\0';
}

// ---------------------------------------------------------------------------------------------------------------------
// cars
// ---------------------------------------------------------------------------------------------------------------------

#define ME (&gProgram_state.current_car)

static int RaceRuns(void) {

    return gProgram_state.racing && ME->car_master_actor != NULL;
}

static void Phase(tGame_phase* p) {
    static const char* types[] = { "fight to death", "car crusher", "carnage", "checkpoint stampede", "sudden death", "tag", "foxy", "race", "clean the streets" };

    p->race = RaceRuns();
    p->stopped = gInterface_within_race_mode ? "menu" : gAction_replay_mode ? "action replay" : gHost_has_paused ? "host" : NULL;
    p->goes_on = p->stopped != NULL && gNet_mode == eNet_mode_client && !gHost_has_paused; // only the host stops the others
    p->game = !Session_IsMultiplayer() ? "single player" : Session_IsOnline() ? "network" : "split screen";
    if (Session_IsMultiplayer() && gCurrent_net_game != NULL) {
        int type = (int)gCurrent_net_game->type;

        p->type = type >= 0 && type < COUNT_OF(types) ? types[type] : "?";
        p->players = gNumber_of_net_players;
        p->players_here = gSeat_count;
    }
}

// the cars of the race: 0 = the player, then the opponents, then the cops
static int CarCount(void) {

    return 1 + gProgram_state.AI_vehicles.number_of_opponents + gProgram_state.AI_vehicles.number_of_cops;
}

static tOpponent_spec* CarAi(int pIndex) {
    tIntelligent_vehicles* ai = &gProgram_state.AI_vehicles;

    if (pIndex < 1) {
        return NULL;
    }
    pIndex--;
    return pIndex < ai->number_of_opponents ? &ai->opponents[pIndex] : &ai->cops[pIndex - ai->number_of_opponents];
}

// The cars of a multiplayer game have a number of their own: this plus the number of the player
#define PLAYERS 1000

static int PlayerCount(void) {

    return Session_IsMultiplayer() && gCurrent_net_game != NULL ? gNumber_of_net_players : 0;
}

static tCar_spec* CarAt(int pIndex) {

    if (pIndex >= PLAYERS) {
        return gNet_players[pIndex - PLAYERS].car;
    }
    return pIndex < 1 ? ME : CarAi(pIndex)->car_spec;
}

static void CarLabel(int pIndex, char* pOut, size_t pSize) {
    int opponents = gProgram_state.AI_vehicles.number_of_opponents;

    if (pIndex >= PLAYERS) {
        snprintf(pOut, pSize, "player %d %s", pIndex - PLAYERS, gNet_players[pIndex - PLAYERS].player_name);
    } else if (pIndex == 0) {
        snprintf(pOut, pSize, "me");
    } else if (pIndex <= opponents) {
        snprintf(pOut, pSize, "%s", CarAt(pIndex)->driver_name);
    } else {
        snprintf(pOut, pSize, "cop %d", pIndex - opponents);
    }
}

// a car of the race by "me", number, "cop 2", driver or car file name; -1 = none, -2 = several. In a multiplayer game a number
// is that of a player, also as "player 1": names need not be different there
static int FindCar(const char* pName) {
    int i;
    int found = -1;
    char* end;
    long number;
    char label[48];

    if (pName == NULL || pName[0] == '\0' || SameText(pName, "me") || SameText(pName, "player")) {
        return 0;
    }
    number = strtol(HasText(pName, "player ") ? pName + strlen("player ") : pName, &end, 10);
    if (*end == '\0' && PlayerCount() > 0) {
        return number >= 0 && number < PlayerCount() ? PLAYERS + (int)number : -1;
    }
    if (*end == '\0') {
        return number >= 0 && number < CarCount() ? (int)number : -1;
    }
    for (i = 0; i < CarCount(); i++) {
        CarLabel(i, label, sizeof(label));
        if (CarAt(i) != NULL && SameText(label, pName)) {
            return i;
        }
    }
    for (i = 0; i < CarCount(); i++) {
        CarLabel(i, label, sizeof(label));
        if (CarAt(i) != NULL && (HasText(label, pName) || HasText(CarAt(i)->name, pName))) {
            if (found >= 0) {
                return -2;
            }
            found = i;
        }
    }
    for (i = 0; i < PlayerCount(); i++) {
        if (CarAt(PLAYERS + i) != NULL && (HasText(gNet_players[i].player_name, pName) || HasText(CarAt(PLAYERS + i)->name, pName))) {
            if (found >= 0) {
                return -2;
            }
            found = PLAYERS + i;
        }
    }
    return found;
}

static void PutCarError(tText* t, const char* pName, int pFound) {
    int i;
    char label[48];

    Put(t, "%s \"%.40s\". Cars of this race: ", pFound == -2 ? "More than one car matches" : "No car of this race matches", pName);
    for (i = 0; i < CarCount(); i++) {
        CarLabel(i, label, sizeof(label));
        if (PlayerCount() > 0) {
            Put(t, "%s%s (%s)", i ? ", " : "", label, CarAt(i) != NULL ? CarAt(i)->name : "?");
        } else {
            Put(t, "%s%d = %s (%s)", i ? ", " : "", i, label, CarAt(i) != NULL ? CarAt(i)->name : "?");
        }
    }
    for (i = 0; i < PlayerCount(); i++) {
        CarLabel(PLAYERS + i, label, sizeof(label));
        Put(t, ", %d = %s (%s)", i, label, CarAt(PLAYERS + i) != NULL ? CarAt(PLAYERS + i)->name : "?");
    }
    Put(t, ".");
}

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

static double Clamp(double v, double lo, double hi) {

    return v < lo ? lo : (v > hi ? hi : v);
}

// Sets an attribute and what depends on it. Returns the value that was really set.
static double AttrSet(tCar_spec* c, int pId, double pValue) {
    double v = Clamp(pValue, gAttrs[pId].lo, gAttrs[pId].hi);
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

            v = Clamp(v, (a < b ? a : b) + 0.1 * fabs(a - b), (a > b ? a : b) - 0.1 * fabs(a - b));
        } else {
            // below the body is allowed: that car does not roll over
            double low = c->max_bounds[1].min.v[i];
            double high = c->max_bounds[1].max.v[i];

            v = Clamp(v, i == 1 ? low - (high - low) : low, high);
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

    for (i = 0; i < CarCount(); i++) {
        if (CarAt(i) == c) {
            return 1;
        }
    }
    for (i = 0; i < PlayerCount(); i++) {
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
        Put(t, "%s", Bool(AttrGet(c, pId) != 0.0));
    } else {
        PutNumber(t, AttrGet(c, pId));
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

static void PutCarState(tText* t, int pIndex) {
    const tCar_spec* c = CarAt(pIndex);
    br_vector3 pos;
    double dist;
    double bearing;

    CarPosition(c, &pos);
    FromMe(&pos, &dist, &bearing);
    Put(t, "\"speed_mph\":%.1f,\"pos\":[%.2f,%.2f,%.2f],\"heading\":%.1f,\"wasted\":%s", c->speedo_speed * MPH_FACTOR, pos.v[0], pos.v[1], pos.v[2],
        Heading(&c->car_master_actor->t.t.mat), Bool(c->knackered));
    if (pIndex > 0) {
        Put(t, ",\"distance\":%.1f,\"bearing\":%.0f", dist, bearing);
    }
}

static int ToolCarGet(tText* t, const tGame_tool_args* a) {
    int index = FindCar(a->car);
    tCar_spec* c;
    tCar_spec* o;
    char label[48];
    const char* group = NULL;
    int i;
    int first = 1;

    if (index < 0 || CarAt(index) == NULL) {
        PutCarError(t, a->car, index);
        return 1;
    }
    c = CarAt(index);
    o = Original(c, 0);
    CarLabel(index, label, sizeof(label));
    Put(t, "{\"car\":");
    PutString(t, label);
    Put(t, ",\"driver\":");
    PutString(t, index >= PLAYERS ? gNet_players[index - PLAYERS].player_name : index == 0 ? gProgram_state.player_name[gProgram_state.frank_or_anniness] : c->driver_name);
    Put(t, ",\"file\":");
    PutString(t, c->name);
    Put(t, ",\n\"state\":{");
    PutCarState(t, index);
    Put(t, ",\"gear\":%d,\"revs\":%.0f,\"wheels_on_ground\":%d,\"steering_deg\":%.1f,\"skidding\":%s,\"in_water\":%s,\"size_m\":[%.2f,%.2f,%.2f]}", c->gear, c->revs, c->number_of_wheels_on_ground,
        c->steering_angle, Bool(c->wheel_slip), Bool(c->water_depth_factor != 1.0f && c->water_d != 10000.0f), c->max_bounds[1].max.v[0] - c->max_bounds[1].min.v[0],
        c->max_bounds[1].max.v[1] - c->max_bounds[1].min.v[1], c->max_bounds[1].max.v[2] - c->max_bounds[1].min.v[2]);
    if (a->describe) {
        Put(t, ",\n\"attributes\":[");
        for (i = 0; i < eAttr_count; i++) {
            const tAttr* p = &gAttrs[i];

            if (a->group != NULL && !SameText(a->group, p->group)) {
                continue;
            }
            Put(t, "%s\n{\"name\":\"%s\",\"group\":\"%s\",\"value\":", first ? "" : ",", p->name, p->group);
            first = 0;
            PutAttr(t, c, i);
            if (o != NULL && AttrChanged(c, o, i)) {
                Put(t, ",\"original\":");
                PutAttr(t, o, i);
            }
            if (p->unit[0] != '\0') {
                Put(t, ",\"unit\":\"%s\"", p->unit);
            }
            if (p->type != eAttr_bool) {
                Put(t, ",\"min\":%.6g,\"max\":%.6g", p->lo, p->hi);
            }
            Put(t, ",\"about\":");
            PutString(t, p->text);
            Put(t, "}");
        }
        Put(t, "]");
    } else {
        for (i = 0; i < eAttr_count; i++) {
            if (a->group != NULL && !SameText(a->group, gAttrs[i].group)) {
                continue;
            }
            if (group == NULL || strcmp(group, gAttrs[i].group) != 0) {
                Put(t, "%s,\n\"%s\":{", group == NULL ? "" : "}", gAttrs[i].group);
                group = gAttrs[i].group;
            } else {
                Put(t, ",");
            }
            Put(t, "\"%s\":", gAttrs[i].name);
            PutAttr(t, c, i);
        }
        if (group != NULL) {
            Put(t, "}");
        }
        Put(t, ",\n\"changed_from\":{");
        for (i = 0; o != NULL && i < eAttr_count; i++) {
            if (AttrChanged(c, o, i)) {
                Put(t, "%s\"%s\":", first ? "" : ",", gAttrs[i].name);
                first = 0;
                PutAttr(t, o, i);
            }
        }
        Put(t, "}");
    }
    Put(t, "}");
    return 0;
}

static int ToolCarSet(tText* t, const tGame_tool_args* a) {
    int index = FindCar(a->car);
    tCar_spec* c;
    char label[48];
    double before;
    double now;
    int i;

    if (index < 0 || CarAt(index) == NULL) {
        PutCarError(t, a->car, index);
        return 1;
    }
    c = CarAt(index);
    CarLabel(index, label, sizeof(label));
    if (a->name != NULL && SameText(a->name, "reset")) {
        const tCar_spec* o = Original(c, 0);

        if (o == NULL) {
            Put(t, "%s: nothing was changed.\n", label);
        } else {
            ResetCar(c, o);
            Put(t, "%s: every attribute is back to its original value (damage is left as it is).\n", label);
        }
        return 0;
    }
    for (i = 0; i < eAttr_count; i++) {
        if (a->name != NULL && SameText(a->name, gAttrs[i].name)) {
            break;
        }
    }
    if (i == eAttr_count) {
        Put(t, "Unknown attribute \"%.60s\". car_get lists them.\n", a->name != NULL ? a->name : "");
        return 1;
    }
    if (!a->has_value || a->value != a->value) {
        Put(t, "%s: give a number.\n", gAttrs[i].name);
        return 1;
    }
    if (Original(c, 1) == NULL) {
        Put(t, "Out of memory.\n");
        return 1;
    }
    before = AttrGet(c, i);
    now = AttrSet(c, i, a->value);
    Put(t, "%s: %s %.6g -> %.6g%s", label, gAttrs[i].name, before, now, gAttrs[i].unit[0] ? " " : "");
    Put(t, "%s%s\n", gAttrs[i].unit, fabs(now - a->value) > 1e-4 * (1.0 + fabs(a->value)) ? " (limited to what is allowed)" : "");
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
        if (HasText(s, "MECHANICS")) {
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

    if (pCount >= MAX_CARS_IN_ANSWER || CarAt(pIndex) == NULL) {
        return pCount;
    }
    CarLabel(pIndex, pList[pCount].label, sizeof(pList[pCount].label));
    pList[pCount].car = CarAt(pIndex);
    pList[pCount].owned = NULL;
    return pCount + 1;
}

static int ToolCarCompare(tText* t, const tGame_tool_args* a) {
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
            index = FindCar(name);
            if (index >= 0) {
                count = AddFromRace(list, count, index);
                continue;
            }
            // not in the race: any car of the game, by driver or file
            for (i = 0; index == -1 && i < gNumber_of_racers; i++) {
                if (HasText(gOpponents[i].name, name) || HasText(gOpponents[i].car_file_name, name)) {
                    k = AddFromFile(list, count, gOpponents[i].name, gOpponents[i].car_file_name);
                    if (k > count) {
                        break;
                    }
                }
            }
            if (index == -2 || i >= gNumber_of_racers) {
                PutCarError(t, name, index);
                Put(t, " Other cars of the game can be named by driver or car file.");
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
        for (i = PlayerCount() > 0; i <= gProgram_state.AI_vehicles.number_of_opponents; i++) {
            count = AddFromRace(list, count, i);
        }
        for (i = 0; i < PlayerCount(); i++) {
            count = AddFromRace(list, count, PLAYERS + i);
        }
    }
    if (!error) {
        Put(t, "{\"cars\":[");
        for (k = 0; k < count; k++) {
            Put(t, "%s", k ? "," : "");
            PutString(t, list[k].label);
        }
        Put(t, "],\n\"files\":[");
        for (k = 0; k < count; k++) {
            Put(t, "%s", k ? "," : "");
            PutString(t, list[k].car->name);
        }
        Put(t, "],\n\"in_race\":[");
        for (k = 0; k < count; k++) {
            Put(t, "%s%s", k ? "," : "", Bool(list[k].owned == NULL));
        }
        Put(t, "],\n\"attributes\":{");
        for (i = 0; i < eAttr_count; i++) {
            // damage only when asked for
            if (a->group != NULL ? !SameText(a->group, gAttrs[i].group) : i >= eAttr_damage) {
                continue;
            }
            Put(t, "%s\n\"%s\":[", first ? "" : ",", gAttrs[i].name);
            first = 0;
            for (k = 0; k < count; k++) {
                Put(t, "%s", k ? "," : "");
                if ((i == eAttr_speedo_max && list[k].car->max_speed == 0) || (list[k].owned != NULL && (i >= eAttr_level_armour))) {
                    Put(t, "null"); // only known for cars that are loaded
                } else {
                    PutAttr(t, list[k].car, i);
                }
            }
            Put(t, "]");
        }
        Put(t, "},\n\"note\":\"One value per car, in the order of cars. in_race false: read from the car's file, so without upgrades and changes. "
               "Opponents far from you, or following their path, do not use the engine values: the computer moves them.\"}");
    }
    for (k = 0; k < count; k++) {
        free(list[k].owned);
        list[k].owned = NULL;
    }
    return error;
}

// ---------------------------------------------------------------------------------------------------------------------
// cheats
// ---------------------------------------------------------------------------------------------------------------------

typedef enum {
    eCheat_credits,
    eCheat_time,
    eCheat_freeze_timer,
    eCheat_repair,
    eCheat_god_mode,
    eCheat_fly,
    eCheat_next_checkpoint,
    eCheat_finish_lap,
    eCheat_waste,
    eCheat_waste_opponents,
    eCheat_waste_cops,
    eCheat_all_off,
    eCheat_count
} tCheat_id;

static const struct {
    const char* name;
    const char* text;
} gCheats[eCheat_count] = {
    { "credits", "Adds value credits (negative takes them away; default 5000)." },
    { "time", "Adds value seconds to the timer (negative takes them away; default 60)." },
    { "freeze_timer", "Stops the timer; on=false lets it run." },
    { "repair", "Repairs your car completely." },
    { "god_mode", "Invulnerable until on=false or the end of the race." },
    { "fly", "The flying car; on=false brings it back down." },
    { "next_checkpoint", "Counts the next checkpoint as passed." },
    { "finish_lap", "Counts the rest of the lap as driven. In the last lap this wins the race." },
    { "waste", "Wastes one car: car = driver name, number or 'cop 1'." },
    { "waste_opponents", "Wastes every opponent, which wins the race." },
    { "waste_cops", "Wastes every cop car." },
    { "all_off", "Ends every running power-up." },
};

static void PowerupSlug(int pIndex, char* pOut, size_t pSize) {
    const tPowerup* p = &gPowerup_array[pIndex];

    if (p->got_proc == FreezeTimer) {
        snprintf(pOut, pSize, "toggle_timer");
    } else if (p->message[0] != '\0') {
        Slug(pOut, pSize, p->message);
    } else if (p->got_proc == GotCredits) {
        snprintf(pOut, pSize, "random_credits");
    } else if (p->got_proc == PickAtRandom) {
        snprintf(pOut, pSize, "random_powerup");
    } else if (p->got_proc == HitMine) {
        snprintf(pOut, pSize, "mine");
    } else {
        snprintf(pOut, pSize, "powerup_%d", pIndex);
    }
}

static int PowerupUsable(int pIndex) {

    return gPowerup_array[pIndex].type != ePowerup_dummy && gPowerup_array[pIndex].got_proc != NULL;
}

static int PowerupRuns(const tPowerup* p) {

    return p->type != ePowerup_dummy && p->got_time != 0;
}

static void PutRunningPowerups(tText* t) {
    int i;
    int first = 1;
    char slug[80];

    Put(t, "[");
    for (i = 0; i < gNumber_of_powerups; i++) {
        const tPowerup* p = &gPowerup_array[i];

        if (!PowerupRuns(p)) {
            continue;
        }
        PowerupSlug(i, slug, sizeof(slug));
        Put(t, "%s{\"name\":\"%s\",\"seconds_left\":", first ? "" : ",", slug);
        first = 0;
        if (p->type == ePowerup_timed) {
            Put(t, "%.0f}", (int)(p->lose_time - GetTotalTime()) / 1000.0);
        } else {
            Put(t, "null}");
        }
    }
    Put(t, "]");
}

static int ToolCheatList(tText* t, const tGame_tool_args* a) {
    int i;
    int first = 1;
    char slug[80];

    (void)a;
    Put(t, "{\"cheats\":[");
    for (i = 0; i < eCheat_count; i++) {
        Put(t, "%s\n{\"name\":\"%s\",\"about\":", i ? "," : "", gCheats[i].name);
        PutString(t, gCheats[i].text);
        Put(t, "}");
    }
    Put(t, "],\n\"powerups\":[");
    for (i = 0; i < gNumber_of_powerups; i++) {
        const tPowerup* p = &gPowerup_array[i];

        if (!PowerupUsable(i)) {
            continue;
        }
        PowerupSlug(i, slug, sizeof(slug));
        Put(t, "%s\n{\"number\":%d,\"name\":\"%s\",\"text\":", first ? "" : ",", i, slug);
        first = 0;
        PutString(t, p->message);
        if (p->type == ePowerup_timed) {
            Put(t, ",\"seconds\":%u", (unsigned)(p->duration / 1000));
        } else {
            Put(t, ",\"lasts\":\"%s\"", p->type == ePowerup_whole_race ? "race" : "at once");
        }
        if (PowerupRuns(p)) {
            Put(t, ",\"running\":true");
        }
        Put(t, "}");
    }
    Put(t, "],\n\"running\":");
    PutRunningPowerups(t);
    Put(t, ",\"timer_frozen\":%s,\"flying\":%s,\"invulnerable\":%s}", Bool(gFreeze_timer), Bool(gCar_flying), Bool(ME->invulnerable));
    return 0;
}

// -1 = none, -2 = several (listed in t)
static int FindPowerup(tText* t, const char* pName) {
    int i;
    int found = -1;
    int several = 0;
    char* end;
    long number = strtol(pName, &end, 10);
    char want[80];
    char slug[80];

    if (*pName != '\0' && *end == '\0') {
        return number >= 0 && number < gNumber_of_powerups && PowerupUsable((int)number) ? (int)number : -1;
    }
    Slug(want, sizeof(want), pName);
    if (want[0] == '\0') {
        return -1;
    }
    for (i = 0; i < gNumber_of_powerups; i++) {
        PowerupSlug(i, slug, sizeof(slug));
        if (PowerupUsable(i) && strcmp(slug, want) == 0) {
            return i;
        }
    }
    // every word of the request must be in the name: "electro ray"
    for (i = 0; i < gNumber_of_powerups; i++) {
        char words[80];
        char* w;
        int hit = 1;

        if (!PowerupUsable(i)) {
            continue;
        }
        PowerupSlug(i, slug, sizeof(slug));
        strcpy(words, want);
        for (w = strtok(words, "_"); w != NULL; w = strtok(NULL, "_")) {
            hit = hit && strstr(slug, w) != NULL;
        }
        if (hit) {
            several = found >= 0;
            if (several) {
                break;
            }
            found = i;
        }
    }
    if (!several) {
        return found;
    }
    Put(t, "\"%.60s\" fits more than one: ", pName);
    PowerupSlug(found, slug, sizeof(slug));
    Put(t, "%s, ", slug);
    PowerupSlug(i, slug, sizeof(slug));
    Put(t, "%s ... Use the full name or the number from cheat_list.", slug);
    return -2;
}

static int Waste(tText* t, int pIndex) {
    tCar_spec* c = CarAt(pIndex);

    if (pIndex < 1 || c == NULL || c->knackered) {
        return 0;
    }
    (void)t;
    c->damage_units[eDamage_engine].damage_level = 99;
    SetKnackeredFlag(c);
    return c->knackered != 0;
}

static int RunCheat(tText* t, int pId, const tGame_tool_args* a) {
    int i;
    int n;
    char label[48];

    switch (pId) {
    case eCheat_credits:
        if (gRace_finished) {
            Put(t, "The race is over, credits cannot be added now.");
            return 1;
        }
        n = (int)Clamp(a->has_value ? a->value : 5000.0, -1000000.0, 1000000.0);
        EarnCredits(n);
        Put(t, "%+d credits.", n);
        break;
    case eCheat_time:
        if (gRace_finished) {
            Put(t, "The race is over.");
            return 1;
        }
        n = (int)Clamp(a->has_value ? a->value : 60.0, -36000.0, 36000.0);
        if (gTimer / 1000 + n > 36000) {
            n = 36000 - gTimer / 1000;
        }
        if (n > 0 && !gFreeze_timer) {
            AwardTime((tU32)n);
        } else {
            gTimer = gTimer + n * 1000 < 1000 ? 1000 : gTimer + n * 1000;
        }
        Put(t, "%+d seconds, the timer is at %d:%02d.", n, gTimer / 60000, gTimer / 1000 % 60);
        break;
    case eCheat_freeze_timer:
        gFreeze_timer = a->on;
        Put(t, "The timer %s.", a->on ? "is frozen" : "runs");
        break;
    case eCheat_repair:
        TotallyRepairCar();
        Put(t, "Your car is repaired.");
        break;
    case eCheat_god_mode:
        ME->invulnerable = a->on;
        Put(t, "Your car is %s.", a->on ? "invulnerable" : "vulnerable again");
        break;
    case eCheat_fly:
        gAllow_car_flying = 1;
        if ((gCar_flying != 0) != a->on) {
            ToggleFlying();
        }
        gAllow_car_flying = gCar_flying;
        Put(t, "Flying is %s.", gCar_flying ? "on" : "off");
        break;
    case eCheat_next_checkpoint:
    case eCheat_finish_lap:
        if (gRace_finished) {
            Put(t, "The race is over.");
            return 1;
        }
        if (pId == eCheat_finish_lap) {
            IncrementLap();
        } else {
            IncrementCheckpoint();
        }
        Put(t, "Lap %d, next checkpoint %d%s.", gLap, gCheckpoint, gRace_finished ? ", the race is won" : "");
        break;
    case eCheat_waste:
        i = a->car != NULL ? FindCar(a->car) : -1;
        if (i < 1) {
            PutCarError(t, a->car != NULL ? a->car : "", i == 0 ? -1 : i);
            return 1;
        }
        CarLabel(i, label, sizeof(label));
        Put(t, "%s %s.", label, Waste(t, i) ? "is wasted" : "was wasted already");
        break;
    case eCheat_waste_opponents:
    case eCheat_waste_cops:
        n = 0;
        for (i = 1; i < CarCount(); i++) {
            if ((i <= gProgram_state.AI_vehicles.number_of_opponents) == (pId == eCheat_waste_opponents)) {
                n += Waste(t, i);
            }
        }
        Put(t, "%d cars wasted.", n);
        break;
    default:
        n = 0;
        for (i = 0; i < gNumber_of_powerups; i++) {
            if (PowerupRuns(&gPowerup_array[i])) {
                LosePowerup(&gPowerup_array[i]);
                n++;
            }
        }
        Put(t, "%d power-ups ended.", n);
        break;
    }
    return 0;
}

static int ToolCheat(tText* t, const tGame_tool_args* a) {
    int i;
    int got;
    tPowerup* p;
    tU32 duration;
    char want[80];
    char slug[80];

    if (a->name == NULL || a->name[0] == '\0') {
        Put(t, "Give the name of a cheat or power-up, cheat_list shows them.");
        return 1;
    }
    Slug(want, sizeof(want), a->name);
    for (i = 0; i < eCheat_count; i++) {
        if (strcmp(want, gCheats[i].name) == 0) {
            return RunCheat(t, i, a);
        }
    }
    i = FindPowerup(t, a->name);
    if (i < 0) {
        if (i == -1) {
            Put(t, "No cheat or power-up is called \"%.60s\", cheat_list shows them.", a->name);
        }
        return 1;
    }
    p = &gPowerup_array[i];
    PowerupSlug(i, slug, sizeof(slug));
    if (!a->on) {
        if (!PowerupRuns(p)) {
            Put(t, "%s is not running.", slug);
        } else {
            LosePowerup(p);
            Put(t, "%s ended.", slug);
        }
        return 0;
    }
    duration = p->duration;
    if (a->has_seconds && p->type == ePowerup_timed) {
        p->duration = (tU32)(Clamp(a->seconds, 1.0, 86400.0) * 1000.0);
    }
    got = GotPowerupX(ME, i, 1, 1, 0);
    p->duration = duration;
    if (got < 0 || got >= gNumber_of_powerups) {
        Put(t, "The game refused %s.", slug);
        return 1;
    }
    if (got != i) {
        // the random ones, and pedestrian power-ups in a race without pedestrians
        PowerupSlug(got, slug, sizeof(slug));
        p = &gPowerup_array[got];
    }
    Put(t, "%s: ", slug);
    if (p->type == ePowerup_timed && p->got_time != 0) {
        Put(t, "on for %.0f seconds.", (p->lose_time - p->got_time) / 1000.0);
    } else {
        Put(t, "%s.", p->type == ePowerup_whole_race ? "on for the race" : "done");
    }
    return 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// race, opponents, map
// ---------------------------------------------------------------------------------------------------------------------

static int ToolRaceInfo(tText* t, const tGame_tool_args* a) {
    static const char* skills[3] = { "easy", "normal", "hard" };
    static const char* weathers[3] = { "none", "snow", "rain" };
    int skill = gProgram_state.skill_level;
    int alive = 0;
    int peds = 0;
    int cops = 0;
    int i;
    const tRace_info* r = &gCurrent_race;
    tGame_phase phase = { 0 };

    (void)a;
    for (i = 0; i < gTotal_peds && gPedestrian_array != NULL; i++) {
        if (gPedestrian_array[i].ref_number < 100) {
            peds++;
            alive += gPedestrian_array[i].hit_points > 0;
        }
    }
    for (i = 0; i < gProgram_state.AI_vehicles.number_of_cops; i++) {
        tCar_spec* c = gProgram_state.AI_vehicles.cops[i].car_spec;

        cops += c != NULL && !c->knackered;
    }
    Phase(&phase);
    Put(t, "{\"paused\":%s,\"stopped_by\":", Bool(phase.stopped != NULL && !phase.goes_on));
    if (phase.stopped != NULL) {
        PutString(t, phase.stopped);
    } else {
        Put(t, "null");
    }
    Put(t, ",\"game\":\"%s\",\n\"race\":", phase.game);
    PutString(t, r->name);
    Put(t, ",\"track_file\":");
    PutString(t, r->track_file_name);
    Put(t, ",\"race_number\":%d,\"races_in_game\":%d,\"finished\":%s,\n", gProgram_state.current_race_index, gNumber_of_races, Bool(gRace_finished != 0));
    Put(t, "\"lap\":%d,\"laps\":%d,\"next_checkpoint\":%d,\"checkpoints\":%d,\"seconds_left\":%.1f,\"timer_frozen\":%s,\"seconds_driven\":%.0f,\n", gLap, r->total_laps, gCheckpoint, gCheckpoint_count,
        gTimer / 1000.0, Bool(gFreeze_timer), gRace_start != 0 && GetTotalTime() > gRace_start ? (GetTotalTime() - gRace_start) / 1000.0 : 0.0);
    Put(t, "\"skill\":\"%s\",\"start_seconds\":%d,\"bonus\":{", skill >= 0 && skill < 3 ? skills[skill] : "?", skill >= 0 && skill < 3 ? r->initial_timer[skill] : 0);
    if (skill >= 0 && skill < 3) {
        Put(t, "\"all_laps\":%d,\"all_opponents\":%d,\"all_pedestrians\":%d", r->bonus_score[eRace_over_laps][skill], r->bonus_score[eRace_over_opponents][skill], r->bonus_score[eRace_over_peds][skill]);
    }
    Put(t, "},\n\"player\":{\"name\":");
    PutString(t, gProgram_state.player_name[gProgram_state.frank_or_anniness]);
    Put(t, ",\"rank\":%d,\"rank_required\":%d,\"suggested_rank\":%d,\"credits\":%d,\"credits_earned_in_race\":%d,\"recovery_vouchers\":%d},\n", gProgram_state.rank, r->rank_required, r->suggested_rank,
        (int)gProgram_state.credits, (int)(gProgram_state.credits_earned - gProgram_state.credits_lost), gRecovery_voucher_count);
    Put(t, "\"opponents\":%d,\"opponents_left\":%d,\"cops\":%d,\"cops_left\":%d,\"pedestrians\":%d,\"pedestrians_alive\":%d,\"pedestrians_killed_by_you\":%d,\n",
        gProgram_state.AI_vehicles.number_of_opponents, NumberOfOpponentsLeft(), gProgram_state.AI_vehicles.number_of_cops, cops, peds, alive, gProgram_state.peds_killed);
    Put(t, "\"weather\":\"%s\",\"gravity\":%.3g,\"opponent_speed_factor\":%.3g,\"cop_speed_factor\":%.3g,\"pinball_factor\":%.3g,\"running_powerups\":",
        gWeather >= 0 && gWeather < 3 ? weathers[gWeather] : "?", gGravity_multiplier, gOpponent_speed_factor, gCop_speed_factor, gPinball_factor);
    PutRunningPowerups(t);
    Put(t, "}");
    return 0;
}

static int ToolOpponents(tText* t, const tGame_tool_args* a) {
    static const char* objectives[11] = { "none", "driving the race", "hunting", "running away", "getting near you", "levitating", "wasted, rolling", "frozen", "waiting for someone",
        "coming back", "returning to the start" };
    int i;
    int k;
    int first = 1;
    int only = -1;
    int opponents = gProgram_state.AI_vehicles.number_of_opponents;

    if (a->car != NULL && a->car[0] != '\0') {
        only = FindCar(a->car);
        if (only >= PLAYERS) {
            Put(t, "That is a player, no opponent: see players_info.");
            return 1;
        }
        if (only < 1) {
            PutCarError(t, a->car, only == 0 ? -1 : only);
            return 1;
        }
    }
    Put(t, "{\"cars\":[");
    for (i = 1; i < CarCount(); i++) {
        const tOpponent_spec* o = CarAi(i);
        const tCar_spec* c = o->car_spec;
        const tOpponent* info = NULL;
        char label[48];

        if (c == NULL || c->car_master_actor == NULL || (only >= 0 && i != only)) {
            continue;
        }
        CarLabel(i, label, sizeof(label));
        Put(t, "%s\n{\"number\":%d,\"name\":", first ? "" : ",", i);
        first = 0;
        PutString(t, label);
        Put(t, ",\"cop\":%s,\"car\":", Bool(i > opponents));
        PutString(t, c->name);
        Put(t, ",");
        PutCarState(t, i);
        if (o->index >= 0 && o->index < gNumber_of_racers) {
            info = &gOpponents[o->index];
        }
        if (info != NULL && i <= opponents) {
            Put(t, ",\"car_number\":%d,\"strength\":%d,\"grudge_against_you\":%d", info->car_number, info->strength_rating, info->psyche.grudge_against_player);
        }
        k = (int)o->current_objective;
        Put(t, ",\"aggression\":%.2f,\"doing\":\"%s\",\"finished_race\":%s,\"moved_by_physics\":%s,\"sees_you\":%s,\"damage\":[", o->nastiness, k >= 0 && k < 11 ? objectives[k] : "?",
            Bool(o->finished_for_this_race), Bool(o->physics_me), Bool(o->player_in_view_now));
        for (k = 0; k < 12; k++) {
            Put(t, "%s%d", k ? "," : "", c->damage_units[k].damage_level);
        }
        Put(t, "]}");
    }
    Put(t, "],\n\"damage_order\":\"engine, transmission, driver, steering, brakes (front left, front right, rear left, rear right), wheels (same order); percent\","
           "\"units\":\"distance in game units, bearing in degrees from your car's nose, + = right\"}");
    return 0;
}

static int ToolNetwork(tText* t, const tGame_tool_args* a) {
    static const char* kinds[] = { "fight to death", "car crusher", "carnage", "checkpoint stampede", "sudden death", "tag", "foxy", "race", "clean the streets" };
    tNet_online_state s;
    tUdp_stats way;
    tNet_car_stats car;
    const char* note;
    int ago;
    int i;

    (void)a;
    if (!Session_IsMultiplayer()) {
        Put(t, "{\"game\":\"one player\"}");
        return 0;
    }
    NetOnline_State(&s);
    i = (int)gCurrent_net_game->type;
    Put(t, "{\"game\":\"%s\",\"type\":\"%s\",\"players_here\":%d,\"computers_connected\":%d,\"port\":%d,\"messages_refused\":%d,\n\"players\":[",
        !Session_IsOnline() ? "everybody at this computer" : gNet_mode == eNet_mode_host ? "host" : "connected to a host", i >= 0 && i < COUNT_OF(kinds) ? kinds[i] : "?", gSeat_count,
        s.computers, s.hosting ? s.port : 0, s.refused);
    for (i = 0; i < gNumber_of_net_players; i++) {
        const tNet_game_player_info* p = &gNet_players[i];
        int here = Session_SeatOfPlayer(i) >= 0;

        Put(t, "%s\n{\"number\":%d,\"name\":", i ? "," : "", i);
        PutString(t, p->player_name);
        Put(t, ",\"here\":%s,\"score\":%d,\"left\":%s", Bool(here), p->score, Bool(Net_IsGone(i)));
        if (!here && NetOnline_StatsOf(NetOnline_ComputerOf(i), &way)) {
            NetCars_Stats((const tCollision_info*)p->car, &car);
            Put(t, ",\"computer\":%d,\"ping_ms\":%d,\"jitter_ms\":%d,\"loss_percent\":%d,\"silent_ms\":%d,\"messages\":%d,\"last_message_age_ms\":%d,\"correction_m\":%.2f,\"average_correction_m\":%.2f,\"jumps\":%d",
                NetOnline_ComputerOf(i), way.ping, way.jitter, way.loss, way.silence, car.news, car.age, car.corrected, car.average, car.jumps);
            Put(t, ",\"bytes_sent\":%llu,\"bytes_received\":%llu", way.sent, way.received);
        }
        Put(t, "}");
    }
    Put(t, "],\n\"events\":[");
    for (i = 0; (note = NetOnline_Note(i, &ago)) != NULL; i++) {
        Put(t, "%s{\"seconds_ago\":%d,\"what\":\"%s\"}", i ? "," : "", ago, note);
    }
    Put(t, "],\"about\":\"everything goes through the host (computer 0); at a client ping and loss are those of the way to the host; bytes are of all connections together\"}");
    return 0;
}

// When each player's car was last being repaired. The repair time of a car counts up while it is, also at the other computers.
static struct {
    const tCar_spec* car;
    tU32 repair_time;
    tU32 at;
    int seen;
} gRepairs[COUNT_OF(gNet_players)];

static void WatchRepairs(void) {
    int i;

    for (i = 0; i < PlayerCount(); i++) {
        const tCar_spec* c = gNet_players[i].car;

        if (c == NULL) {
            continue;
        }
        if (gRepairs[i].car != c || c->repair_time < gRepairs[i].repair_time) {
            gRepairs[i].seen = 0; // another car or another race
        } else if (c->repair_time > gRepairs[i].repair_time) {
            gRepairs[i].at = GetTotalTime();
            gRepairs[i].seen = 1;
        }
        gRepairs[i].car = c;
        gRepairs[i].repair_time = c->repair_time;
    }
}

static int Repairing(int pPlayer) {

    return gRepairs[pPlayer].seen && gRepairs[pPlayer].car == gNet_players[pPlayer].car && GetTotalTime() - gRepairs[pPlayer].at < 700;
}

static const char* PlayerStatus(int pPlayer) {
    static const char* names[] = { "not ready", "ready", "loading", "wrecks gallery", "summary", "not responding", "racing", "menu", "recovering", "action replay" };
    const tNet_game_player_info* p = &gNet_players[pPlayer];

    if (Net_IsGone(pPlayer)) {
        return "left";
    }
    if (p->car != NULL && p->car->knackered) {
        return "wasted";
    }
    if (p->car != NULL && p->car->time_to_recover != 0) {
        return "recovering";
    }
    return p->player_status >= 0 && p->player_status < COUNT_OF(names) ? names[p->player_status] : "unknown";
}

static int IsIt(int pPlayer) {

    return (gCurrent_net_game->type == eNet_game_type_tag || gCurrent_net_game->type == eNet_game_type_foxy) && gIt_or_fox == pPlayer;
}

static int ToolPlayers(tText* t, const tGame_tool_args* a) {
    int only = -1;
    int first = 1;
    int i;
    int k;

    if (PlayerCount() == 0) {
        Put(t, "{\"players\":[],\"note\":\"a game of one player: see opponents_info\"}");
        return 0;
    }
    if (a->car != NULL && a->car[0] != '\0') {
        only = FindCar(a->car);
        if (only == 0) {
            only = PLAYERS + gThis_net_player_index;
        }
        if (only < PLAYERS) {
            PutCarError(t, a->car, only > 0 ? -1 : only);
            return 1;
        }
    }
    Put(t, "{\"players\":[");
    for (i = 0; i < PlayerCount(); i++) {
        const tNet_game_player_info* p = &gNet_players[i];
        const tCar_spec* c = p->car;
        int seat = Session_SeatOfPlayer(i);
        int first_powerup = 1;

        if (only >= 0 && only != PLAYERS + i) {
            continue;
        }
        Put(t, "%s\n{\"number\":%d,\"name\":", first ? "" : ",", i);
        first = 0;
        PutString(t, p->player_name);
        Put(t, ",\"me\":%s,\"here\":%s,\"host\":%s,\"status\":\"%s\",\"score\":%d,\"points_of_all_races\":%d,\"races_won\":%d,\"races_played\":%d,\"it_or_fox\":%s", Bool(i == gThis_net_player_index),
            Bool(seat >= 0), Bool(p->host), PlayerStatus(i), p->score, p->games_score, p->won, p->played, Bool(IsIt(i)));
        if (c == NULL || c->car_master_actor == NULL) {
            Put(t, ",\"car\":null}");
            continue;
        }
        Put(t, ",\"car\":");
        PutString(t, c->name);
        Put(t, ",");
        PutCarState(t, i == gThis_net_player_index ? 0 : PLAYERS + i);
        Put(t, ",\"repairing\":%s,\"invulnerable\":%s,\"levels\":{\"armour\":%d,\"power\":%d,\"offensive\":%d},\"damage\":[", Bool(Repairing(i)), Bool(c->invulnerable), c->power_up_levels[0],
            c->power_up_levels[1], c->power_up_levels[2]);
        for (k = 0; k < COUNT_OF(c->damage_units); k++) {
            Put(t, "%s%d", k ? "," : "", c->damage_units[k].damage_level);
        }
        Put(t, "],\"powerups\":[");
        for (k = 0; k < gNumber_of_powerups && k < COUNT_OF(c->powerups); k++) {
            char slug[80];

            if (c->powerups[k] == 0 || !PowerupUsable(k)) {
                continue;
            }
            PowerupSlug(k, slug, sizeof(slug));
            Put(t, "%s{\"name\":\"%s\",\"seconds_left\":", first_powerup ? "" : ",", slug);
            first_powerup = 0;
            if (c->powerups[k] > 0) {
                Put(t, "%.0f}", (int)(c->powerups[k] - GetTotalTime()) / 1000.0);
            } else {
                Put(t, "null}");
            }
        }
        Put(t, "]}");
    }
    Put(t, "],\n\"damage_order\":\"engine, transmission, driver, steering, brakes (front left, front right, rear left, rear right), wheels (same order); percent\","
           "\"units\":\"distance in game units, bearing in degrees from your car's nose, + = right\"}");
    return 0;
}

// for the text of game_get_state
static int ToolPlayersBrief(tText* t, const tGame_tool_args* a) {
    static const char* units[] = { "engine", "transmission", "driver", "steering", "brake FL", "brake FR", "brake RL", "brake RR", "wheel FL", "wheel FR", "wheel RL", "wheel RR" };
    int i;
    int k;

    (void)a;
    for (i = 0; i < PlayerCount(); i++) {
        const tCar_spec* c = gNet_players[i].car;
        int hurt = 0;

        Put(t, "player %d %s%s: %s, score %d", i, gNet_players[i].player_name, i == gThis_net_player_index ? " (me)" : "", PlayerStatus(i), gNet_players[i].score);
        if (IsIt(i)) {
            Put(t, ", %s", gCurrent_net_game->type == eNet_game_type_tag ? "is it" : "is the fox");
        }
        if (c != NULL) {
            Put(t, ", %s, armour %d power %d offensive %d%s%s, damage:", c->name, c->power_up_levels[0], c->power_up_levels[1], c->power_up_levels[2], c->invulnerable ? ", INVULNERABLE" : "",
                Repairing(i) ? ", repairing" : "");
            for (k = 0; k < COUNT_OF(units) && k < COUNT_OF(c->damage_units); k++) {
                if (c->damage_units[k].damage_level > 0) {
                    Put(t, "%s %s %d%%", hurt ? "," : "", units[k], c->damage_units[k].damage_level);
                    hurt = 1;
                }
            }
            Put(t, "%s", hurt ? "" : " none");
        }
        Put(t, "\n");
    }
    return 0;
}

static int ToolMapInfo(tText* t, const tGame_tool_args* a) {
    const tIntelligent_vehicles* ai = &gProgram_state.AI_vehicles;
    const tTrack_spec* track = &gProgram_state.track_spec;
    const tRace_info* r = &gCurrent_race;
    double lo[3] = { 0, 0, 0 };
    double hi[3] = { 0, 0, 0 };
    double length = 0;
    int one_way = 0;
    int left = 0;
    int i;
    int k;
    int count;
    int first = 1;

    (void)a;
    for (i = 0; i < ai->number_of_path_nodes && ai->path_nodes != NULL; i++) {
        for (k = 0; k < 3; k++) {
            double v = ai->path_nodes[i].p.v[k];

            lo[k] = i == 0 || v < lo[k] ? v : lo[k];
            hi[k] = i == 0 || v > hi[k] ? v : hi[k];
        }
    }
    for (i = 0; i < ai->number_of_path_sections && ai->path_sections != NULL; i++) {
        length += ai->path_sections[i].length;
        one_way += ai->path_sections[i].one_way != 0;
    }
    Put(t, "{\"map\":");
    PutString(t, r->name);
    Put(t, ",\"file\":");
    PutString(t, r->track_file_name);
    Put(t, ",\"size\":{\"x\":[%.1f,%.1f],\"z\":[%.1f,%.1f]},\n", track->origin_x, track->origin_x + track->ncolumns_x * track->column_size_x, track->origin_z,
        track->origin_z + track->ncolumns_z * track->column_size_z);
    Put(t, "\"roads\":{\"nodes\":%d,\"sections\":%d,\"one_way_sections\":%d,\"total_length\":%.0f,\"x\":[%.1f,%.1f],\"y\":[%.1f,%.1f],\"z\":[%.1f,%.1f]},\n", ai->number_of_path_nodes,
        ai->number_of_path_sections, one_way, length, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]);
    Put(t, "\"start\":{\"pos\":[%.1f,%.1f,%.1f],\"yaw\":%.1f},\n\"checkpoints\":[", r->initial_position.v[0], r->initial_position.v[1], r->initial_position.v[2], r->initial_yaw);
    for (i = 0; i < r->check_point_count && i < COUNT_OF(r->checkpoints); i++) {
        const tCheckpoint* cp = &r->checkpoints[i];
        double c[3] = { 0, 0, 0 };

        for (k = 0; k < 12; k++) {
            c[k % 3] += cp->vertices[0][k / 3].v[k % 3] / 4.0;
        }
        Put(t, "%s{\"pos\":[%.1f,%.1f,%.1f],\"bonus_seconds\":%d}", i ? "," : "", c[0], c[1], c[2],
            gProgram_state.skill_level >= 0 && gProgram_state.skill_level < 3 ? cp->time_value[gProgram_state.skill_level] : 0);
    }
    Put(t, "],\n\"cop_start_points\":[");
    for (i = 0; i < ai->number_of_cops && i < COUNT_OF(ai->cop_start_points); i++) {
        Put(t, "%s[%.1f,%.1f,%.1f]", i ? "," : "", ai->cop_start_points[i].v[0], ai->cop_start_points[i].v[1], ai->cop_start_points[i].v[2]);
    }
    // water, space, acid and the like
    count = gProgram_state.special_volumes != NULL ? gProgram_state.special_volume_count : 0;
    Put(t, "],\n\"special_areas_total\":%d,\"special_areas\":[", count);
    for (i = 0; i < count && i < 60; i++) {
        const tSpecial_volume* v = &gProgram_state.special_volumes[i];

        Put(t, "%s{\"centre\":[%.1f,%.1f,%.1f],\"gravity\":%.3g,\"viscosity\":%.3g,\"car_damage\":%.3g,\"pedestrian_damage\":%.3g}", i ? "," : "", (v->bounds.min.v[0] + v->bounds.max.v[0]) / 2.0,
            (v->bounds.min.v[1] + v->bounds.max.v[1]) / 2.0, (v->bounds.min.v[2] + v->bounds.max.v[2]) / 2.0, v->gravity_multiplier, v->viscosity_multiplier, v->car_damage_per_ms,
            v->ped_damage_per_ms);
    }
    // the barrels are pedestrians with a number from 100
    Put(t, "],\n\"powerups\":[");
    count = 0;
    for (i = 0; i < gTotal_peds && gPedestrian_array != NULL; i++) {
        const tPedestrian_data* p = &gPedestrian_array[i];
        char slug[80];

        if (p->ref_number < 100 || p->hit_points <= 0) {
            continue;
        }
        left++;
        k = p->ref_number - 100;
        if (count >= 150 || k >= gNumber_of_powerups || gPowerup_array[k].type == ePowerup_dummy) {
            continue;
        }
        PowerupSlug(k, slug, sizeof(slug));
        Put(t, "%s[\"%s\",%.1f,%.1f,%.1f]", first ? "" : ",", slug, p->pos.v[0], p->pos.v[1], p->pos.v[2]);
        first = 0;
        count++;
    }
    Put(t, "],\"powerups_left\":%d,\n\"units\":\"game units (1 = 6.9 m); x/z is the ground plane, y up. game_get_map has every road.\"}", left);
    return 0;
}

// ---------------------------------------------------------------------------------------------------------------------

static const struct {
    const char* name;
    int (*run)(tText* t, const tGame_tool_args* a);
    int changes;
} gTools[] = {
    { "cheat_list", ToolCheatList, 0 },
    { "cheat", ToolCheat, 1 },
    { "car_get", ToolCarGet, 0 },
    { "car_set", ToolCarSet, 1 },
    { "car_compare", ToolCarCompare, 0 },
    { "race_info", ToolRaceInfo, 0 },
    { "opponents_info", ToolOpponents, 0 },
    { "map_info", ToolMapInfo, 0 },
    { "network_info", ToolNetwork, 0 },
    { "players_info", ToolPlayers, 0 },
    { "players_brief", ToolPlayersBrief, 0 }, // only for game_get_state
};

static char* RunTool(const char* pTool, const tGame_tool_args* pArgs, int* pError) {
    tText t = { NULL, 0, 0 };
    int i;

    Put(&t, "%s", "");
    *pError = 1;
    for (i = 0; i < COUNT_OF(gTools); i++) {
        if (strcmp(gTools[i].name, pTool) == 0) {
            break;
        }
    }
    if (i == COUNT_OF(gTools)) {
        Put(&t, "Unknown tool.");
    } else if (!RaceRuns()) {
        Put(&t, "No race is running.");
    } else if (gTools[i].changes && gNet_mode != eNet_mode_none) {
        Put(&t, "Not in a network game.");
    } else if (gTools[i].changes && (!gMcp_in_race || gAction_replay_mode)) {
        Put(&t, "Not now: the game is in a menu or in the action replay. Try again when the race goes on.");
    } else {
        *pError = gTools[i].run(&t, pArgs);
        if (gTools[i].run == ToolCarSet && !*pError) {
            // cheats show the game's own texts
            NewTextHeadupSlot(eHeadupSlot_misc, 0, 2000, -kFont_ORANGHED, "MCP changed a car");
        }
    }
    return t.d;
}

void McpGameEnter(void) {

    gGame_tool = RunTool;
    gGame_phase = Phase;
    gMcp_in_race = 1;
    WatchRepairs();
}

void McpGameLeave(void) {

    gMcp_in_race = 0;
}
