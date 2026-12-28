// dethrace-wide, MCP: what goes on: race_info, opponents_info, network_info, players_info and map_info

#include "controls.h"
#include "globvrpb.h"
#include "mcpparts.h"
#include "netcars.h"
#include "netgame.h"
#include "netonline.h"
#include "pedestrn.h"
#include "powerup.h"
#include "session.h"
#include "structur.h"
#include "utility.h"
#include "weather.h"

int McpToolRaceInfo(tText* t, const tGame_tool_args* a) {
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
    McpGame_Phase(&phase);
    McpGame_Put(t, "{\"paused\":%s,\"stopped_by\":", McpGame_Bool(phase.stopped != NULL && !phase.goes_on));
    if (phase.stopped != NULL) {
        McpGame_PutString(t, phase.stopped);
    } else {
        McpGame_Put(t, "null");
    }
    McpGame_Put(t, ",\"game\":\"%s\",\n\"race\":", phase.game);
    McpGame_PutString(t, r->name);
    McpGame_Put(t, ",\"track_file\":");
    McpGame_PutString(t, r->track_file_name);
    McpGame_Put(t, ",\"race_number\":%d,\"races_in_game\":%d,\"finished\":%s,\n", gProgram_state.current_race_index, gNumber_of_races, McpGame_Bool(gRace_finished != 0));
    McpGame_Put(t, "\"lap\":%d,\"laps\":%d,\"next_checkpoint\":%d,\"checkpoints\":%d,\"seconds_left\":%.1f,\"timer_frozen\":%s,\"seconds_driven\":%.0f,\n", gLap, r->total_laps, gCheckpoint, gCheckpoint_count,
        gTimer / 1000.0, McpGame_Bool(gFreeze_timer), gRace_start != 0 && GetTotalTime() > gRace_start ? (GetTotalTime() - gRace_start) / 1000.0 : 0.0);
    McpGame_Put(t, "\"skill\":\"%s\",\"start_seconds\":%d,\"bonus\":{", skill >= 0 && skill < 3 ? skills[skill] : "?", skill >= 0 && skill < 3 ? r->initial_timer[skill] : 0);
    if (skill >= 0 && skill < 3) {
        McpGame_Put(t, "\"all_laps\":%d,\"all_opponents\":%d,\"all_pedestrians\":%d", r->bonus_score[eRace_over_laps][skill], r->bonus_score[eRace_over_opponents][skill], r->bonus_score[eRace_over_peds][skill]);
    }
    McpGame_Put(t, "},\n\"player\":{\"name\":");
    McpGame_PutString(t, gProgram_state.player_name[gProgram_state.frank_or_anniness]);
    McpGame_Put(t, ",\"rank\":%d,\"rank_required\":%d,\"suggested_rank\":%d,\"credits\":%d,\"credits_earned_in_race\":%d,\"recovery_vouchers\":%d},\n", gProgram_state.rank, r->rank_required, r->suggested_rank,
        (int)gProgram_state.credits, (int)(gProgram_state.credits_earned - gProgram_state.credits_lost), gRecovery_voucher_count);
    McpGame_Put(t, "\"opponents\":%d,\"opponents_left\":%d,\"cops\":%d,\"cops_left\":%d,\"pedestrians\":%d,\"pedestrians_alive\":%d,\"pedestrians_killed_by_you\":%d,\n",
        gProgram_state.AI_vehicles.number_of_opponents, NumberOfOpponentsLeft(), gProgram_state.AI_vehicles.number_of_cops, cops, peds, alive, gProgram_state.peds_killed);
    McpGame_Put(t, "\"weather\":\"%s\",\"gravity\":%.3g,\"opponent_speed_factor\":%.3g,\"cop_speed_factor\":%.3g,\"pinball_factor\":%.3g,\"running_powerups\":",
        gWeather >= 0 && gWeather < 3 ? weathers[gWeather] : "?", gGravity_multiplier, gOpponent_speed_factor, gCop_speed_factor, gPinball_factor);
    McpGame_PutRunningPowerups(t);
    McpGame_Put(t, "}");
    return 0;
}

int McpToolOpponents(tText* t, const tGame_tool_args* a) {
    static const char* objectives[11] = { "none", "driving the race", "hunting", "running away", "getting near you", "levitating", "wasted, rolling", "frozen", "waiting for someone",
        "coming back", "returning to the start" };
    int i;
    int k;
    int first = 1;
    int only = -1;
    int opponents = gProgram_state.AI_vehicles.number_of_opponents;

    if (a->car != NULL && a->car[0] != '\0') {
        only = McpGame_FindCar(a->car);
        if (only >= PLAYERS) {
            McpGame_Put(t, "That is a player, no opponent: see players_info.");
            return 1;
        }
        if (only < 1) {
            McpGame_PutCarError(t, a->car, only == 0 ? -1 : only);
            return 1;
        }
    }
    McpGame_Put(t, "{\"cars\":[");
    for (i = 1; i < McpGame_CarCount(); i++) {
        const tOpponent_spec* o = McpGame_CarAi(i);
        const tCar_spec* c = o->car_spec;
        const tOpponent* info = NULL;
        char label[48];

        if (c == NULL || c->car_master_actor == NULL || (only >= 0 && i != only)) {
            continue;
        }
        McpGame_CarLabel(i, label, sizeof(label));
        McpGame_Put(t, "%s\n{\"number\":%d,\"name\":", first ? "" : ",", i);
        first = 0;
        McpGame_PutString(t, label);
        McpGame_Put(t, ",\"cop\":%s,\"car\":", McpGame_Bool(i > opponents));
        McpGame_PutString(t, c->name);
        McpGame_Put(t, ",");
        McpGame_PutCarState(t, i);
        if (o->index >= 0 && o->index < gNumber_of_racers) {
            info = &gOpponents[o->index];
        }
        if (info != NULL && i <= opponents) {
            McpGame_Put(t, ",\"car_number\":%d,\"strength\":%d,\"grudge_against_you\":%d", info->car_number, info->strength_rating, info->psyche.grudge_against_player);
        }
        k = (int)o->current_objective;
        McpGame_Put(t, ",\"aggression\":%.2f,\"doing\":\"%s\",\"finished_race\":%s,\"moved_by_physics\":%s,\"sees_you\":%s,\"damage\":[", o->nastiness, k >= 0 && k < 11 ? objectives[k] : "?",
            McpGame_Bool(o->finished_for_this_race), McpGame_Bool(o->physics_me), McpGame_Bool(o->player_in_view_now));
        for (k = 0; k < 12; k++) {
            McpGame_Put(t, "%s%d", k ? "," : "", c->damage_units[k].damage_level);
        }
        McpGame_Put(t, "]}");
    }
    McpGame_Put(t, "],\n\"damage_order\":\"engine, transmission, driver, steering, brakes (front left, front right, rear left, rear right), wheels (same order); percent\","
                   "\"units\":\"distance in game units, bearing in degrees from your car's nose, + = right\"}");
    return 0;
}

int McpToolNetwork(tText* t, const tGame_tool_args* a) {
    static const char* kinds[] = { "fight to death", "car crusher", "carnage", "checkpoint stampede", "sudden death", "tag", "foxy", "race", "clean the streets" };
    tNet_online_state s;
    tUdp_stats way;
    tNet_car_stats car;
    const char* note;
    int ago;
    int i;

    (void)a;
    if (!Session_IsMultiplayer()) {
        McpGame_Put(t, "{\"game\":\"one player\"}");
        return 0;
    }
    NetOnline_State(&s);
    i = (int)gCurrent_net_game->type;
    McpGame_Put(t, "{\"game\":\"%s\",\"type\":\"%s\",\"players_here\":%d,\"computers_connected\":%d,\"port\":%d,\"messages_refused\":%d,\n\"players\":[",
        !Session_IsOnline() ? "everybody at this computer" : gNet_mode == eNet_mode_host ? "host"
                                                                                         : "connected to a host",
        i >= 0 && i < COUNT_OF(kinds) ? kinds[i] : "?", gSeat_count,
        s.computers, s.hosting ? s.port : 0, s.refused);
    for (i = 0; i < gNumber_of_net_players; i++) {
        const tNet_game_player_info* p = &gNet_players[i];
        int here = Session_SeatOfPlayer(i) >= 0;

        McpGame_Put(t, "%s\n{\"number\":%d,\"name\":", i ? "," : "", i);
        McpGame_PutString(t, p->player_name);
        McpGame_Put(t, ",\"here\":%s,\"score\":%d,\"left\":%s", McpGame_Bool(here), p->score, McpGame_Bool(Net_IsGone(i)));
        if (!here && NetOnline_StatsOf(NetOnline_ComputerOf(i), &way)) {
            NetCars_Stats((const tCollision_info*)p->car, &car);
            McpGame_Put(t, ",\"computer\":%d,\"ping_ms\":%d,\"jitter_ms\":%d,\"loss_percent\":%d,\"silent_ms\":%d,\"messages\":%d,\"last_message_age_ms\":%d,\"correction_m\":%.2f,\"average_correction_m\":%.2f,\"jumps\":%d",
                NetOnline_ComputerOf(i), way.ping, way.jitter, way.loss, way.silence, car.news, car.age, car.corrected, car.average, car.jumps);
            McpGame_Put(t, ",\"bytes_sent\":%llu,\"bytes_received\":%llu", way.sent, way.received);
        }
        McpGame_Put(t, "}");
    }
    McpGame_Put(t, "],\n\"events\":[");
    for (i = 0; (note = NetOnline_Note(i, &ago)) != NULL; i++) {
        McpGame_Put(t, "%s{\"seconds_ago\":%d,\"what\":\"%s\"}", i ? "," : "", ago, note);
    }
    McpGame_Put(t, "],\"about\":\"everything goes through the host (computer 0); at a client ping and loss are those of the way to the host; bytes are of all connections together\"}");
    return 0;
}

// When each player's car was last being repaired. The repair time of a car counts up while it is, also at the other computers.
static struct {
    const tCar_spec* car;
    tU32 repair_time;
    tU32 at;
    int seen;
} gRepairs[COUNT_OF(gNet_players)];

void McpGame_WatchRepairs(void) {
    int i;

    for (i = 0; i < McpGame_PlayerCount(); i++) {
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

int McpToolPlayers(tText* t, const tGame_tool_args* a) {
    int only = -1;
    int first = 1;
    int i;
    int k;

    if (McpGame_PlayerCount() == 0) {
        McpGame_Put(t, "{\"players\":[],\"note\":\"a game of one player: see opponents_info\"}");
        return 0;
    }
    if (a->car != NULL && a->car[0] != '\0') {
        only = McpGame_FindCar(a->car);
        if (only == 0) {
            only = PLAYERS + gThis_net_player_index;
        }
        if (only < PLAYERS) {
            McpGame_PutCarError(t, a->car, only > 0 ? -1 : only);
            return 1;
        }
    }
    McpGame_Put(t, "{\"players\":[");
    for (i = 0; i < McpGame_PlayerCount(); i++) {
        const tNet_game_player_info* p = &gNet_players[i];
        const tCar_spec* c = p->car;
        int seat = Session_SeatOfPlayer(i);
        int first_powerup = 1;

        if (only >= 0 && only != PLAYERS + i) {
            continue;
        }
        McpGame_Put(t, "%s\n{\"number\":%d,\"name\":", first ? "" : ",", i);
        first = 0;
        McpGame_PutString(t, p->player_name);
        McpGame_Put(t, ",\"me\":%s,\"here\":%s,\"host\":%s,\"status\":\"%s\",\"score\":%d,\"points_of_all_races\":%d,\"races_won\":%d,\"races_played\":%d,\"it_or_fox\":%s", McpGame_Bool(i == gThis_net_player_index),
            McpGame_Bool(seat >= 0), McpGame_Bool(p->host), PlayerStatus(i), p->score, p->games_score, p->won, p->played, McpGame_Bool(IsIt(i)));
        if (c == NULL || c->car_master_actor == NULL) {
            McpGame_Put(t, ",\"car\":null}");
            continue;
        }
        McpGame_Put(t, ",\"car\":");
        McpGame_PutString(t, c->name);
        McpGame_Put(t, ",");
        McpGame_PutCarState(t, i == gThis_net_player_index ? 0 : PLAYERS + i);
        McpGame_Put(t, ",\"repairing\":%s,\"invulnerable\":%s,\"levels\":{\"armour\":%d,\"power\":%d,\"offensive\":%d},\"damage\":[", McpGame_Bool(Repairing(i)), McpGame_Bool(c->invulnerable), c->power_up_levels[0],
            c->power_up_levels[1], c->power_up_levels[2]);
        for (k = 0; k < COUNT_OF(c->damage_units); k++) {
            McpGame_Put(t, "%s%d", k ? "," : "", c->damage_units[k].damage_level);
        }
        McpGame_Put(t, "],\"powerups\":[");
        for (k = 0; k < gNumber_of_powerups && k < COUNT_OF(c->powerups); k++) {
            char slug[80];

            if (c->powerups[k] == 0 || !McpGame_PowerupUsable(k)) {
                continue;
            }
            McpGame_PowerupSlug(k, slug, sizeof(slug));
            McpGame_Put(t, "%s{\"name\":\"%s\",\"seconds_left\":", first_powerup ? "" : ",", slug);
            first_powerup = 0;
            if (c->powerups[k] > 0) {
                McpGame_Put(t, "%.0f}", (int)(c->powerups[k] - GetTotalTime()) / 1000.0);
            } else {
                McpGame_Put(t, "null}");
            }
        }
        McpGame_Put(t, "]}");
    }
    McpGame_Put(t, "],\n\"damage_order\":\"engine, transmission, driver, steering, brakes (front left, front right, rear left, rear right), wheels (same order); percent\","
                   "\"units\":\"distance in game units, bearing in degrees from your car's nose, + = right\"}");
    return 0;
}

// for the text of game_get_state
int McpToolPlayersBrief(tText* t, const tGame_tool_args* a) {
    static const char* units[] = { "engine", "transmission", "driver", "steering", "brake FL", "brake FR", "brake RL", "brake RR", "wheel FL", "wheel FR", "wheel RL", "wheel RR" };
    int i;
    int k;

    (void)a;
    for (i = 0; i < McpGame_PlayerCount(); i++) {
        const tCar_spec* c = gNet_players[i].car;
        int hurt = 0;

        McpGame_Put(t, "player %d %s%s: %s, score %d", i, gNet_players[i].player_name, i == gThis_net_player_index ? " (me)" : "", PlayerStatus(i), gNet_players[i].score);
        if (IsIt(i)) {
            McpGame_Put(t, ", %s", gCurrent_net_game->type == eNet_game_type_tag ? "is it" : "is the fox");
        }
        if (c != NULL) {
            McpGame_Put(t, ", %s, armour %d power %d offensive %d%s%s, damage:", c->name, c->power_up_levels[0], c->power_up_levels[1], c->power_up_levels[2], c->invulnerable ? ", INVULNERABLE" : "",
                Repairing(i) ? ", repairing" : "");
            for (k = 0; k < COUNT_OF(units) && k < COUNT_OF(c->damage_units); k++) {
                if (c->damage_units[k].damage_level > 0) {
                    McpGame_Put(t, "%s %s %d%%", hurt ? "," : "", units[k], c->damage_units[k].damage_level);
                    hurt = 1;
                }
            }
            McpGame_Put(t, "%s", hurt ? "" : " none");
        }
        McpGame_Put(t, "\n");
    }
    return 0;
}

int McpToolMapInfo(tText* t, const tGame_tool_args* a) {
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
    McpGame_Put(t, "{\"map\":");
    McpGame_PutString(t, r->name);
    McpGame_Put(t, ",\"file\":");
    McpGame_PutString(t, r->track_file_name);
    McpGame_Put(t, ",\"size\":{\"x\":[%.1f,%.1f],\"z\":[%.1f,%.1f]},\n", track->origin_x, track->origin_x + track->ncolumns_x * track->column_size_x, track->origin_z,
        track->origin_z + track->ncolumns_z * track->column_size_z);
    McpGame_Put(t, "\"roads\":{\"nodes\":%d,\"sections\":%d,\"one_way_sections\":%d,\"total_length\":%.0f,\"x\":[%.1f,%.1f],\"y\":[%.1f,%.1f],\"z\":[%.1f,%.1f]},\n", ai->number_of_path_nodes,
        ai->number_of_path_sections, one_way, length, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]);
    McpGame_Put(t, "\"start\":{\"pos\":[%.1f,%.1f,%.1f],\"yaw\":%.1f},\n\"checkpoints\":[", r->initial_position.v[0], r->initial_position.v[1], r->initial_position.v[2], r->initial_yaw);
    for (i = 0; i < r->check_point_count && i < COUNT_OF(r->checkpoints); i++) {
        const tCheckpoint* cp = &r->checkpoints[i];
        double c[3] = { 0, 0, 0 };

        for (k = 0; k < 12; k++) {
            c[k % 3] += cp->vertices[0][k / 3].v[k % 3] / 4.0;
        }
        McpGame_Put(t, "%s{\"pos\":[%.1f,%.1f,%.1f],\"bonus_seconds\":%d}", i ? "," : "", c[0], c[1], c[2],
            gProgram_state.skill_level >= 0 && gProgram_state.skill_level < 3 ? cp->time_value[gProgram_state.skill_level] : 0);
    }
    McpGame_Put(t, "],\n\"cop_start_points\":[");
    for (i = 0; i < ai->number_of_cops && i < COUNT_OF(ai->cop_start_points); i++) {
        McpGame_Put(t, "%s[%.1f,%.1f,%.1f]", i ? "," : "", ai->cop_start_points[i].v[0], ai->cop_start_points[i].v[1], ai->cop_start_points[i].v[2]);
    }
    // water, space, acid and the like
    count = gProgram_state.special_volumes != NULL ? gProgram_state.special_volume_count : 0;
    McpGame_Put(t, "],\n\"special_areas_total\":%d,\"special_areas\":[", count);
    for (i = 0; i < count && i < 60; i++) {
        const tSpecial_volume* v = &gProgram_state.special_volumes[i];

        McpGame_Put(t, "%s{\"centre\":[%.1f,%.1f,%.1f],\"gravity\":%.3g,\"viscosity\":%.3g,\"car_damage\":%.3g,\"pedestrian_damage\":%.3g}", i ? "," : "", (v->bounds.min.v[0] + v->bounds.max.v[0]) / 2.0,
            (v->bounds.min.v[1] + v->bounds.max.v[1]) / 2.0, (v->bounds.min.v[2] + v->bounds.max.v[2]) / 2.0, v->gravity_multiplier, v->viscosity_multiplier, v->car_damage_per_ms,
            v->ped_damage_per_ms);
    }
    // the barrels are pedestrians with a number from 100
    McpGame_Put(t, "],\n\"powerups\":[");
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
        McpGame_PowerupSlug(k, slug, sizeof(slug));
        McpGame_Put(t, "%s[\"%s\",%.1f,%.1f,%.1f]", first ? "" : ",", slug, p->pos.v[0], p->pos.v[1], p->pos.v[2]);
        first = 0;
        count++;
    }
    McpGame_Put(t, "],\"powerups_left\":%d,\n\"units\":\"game units (1 = 6.9 m); x/z is the ground plane, y up. game_get_map has every road.\"}", left);
    return 0;
}
