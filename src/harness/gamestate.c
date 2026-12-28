// dethrace-wide: the race as JSON for the MCP tools (gamestate.h)

#include "harness/gamestate.h"

#include "harness/camtune.h"
#include "harness/gametools.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

tGame_state gGame_state;
tGame_map gGame_map;
void (*gGame_phase)(tGame_phase* pPhase);
char* (*gGame_tool)(const char* pTool, const tGame_tool_args* pArgs, int* pError);

typedef struct {
    char* d;
    size_t n;
    size_t cap;
} tBuf;

static void Put(tBuf* b, const char* fmt, ...) {
    va_list ap;
    char tmp[512];
    int n;

    va_start(ap, fmt);
    n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n < 0) {
        return;
    }
    if (n >= (int)sizeof(tmp)) {
        n = (int)sizeof(tmp) - 1;
    }
    if (b->n + (size_t)n + 1 > b->cap) {
        size_t cap = (b->n + (size_t)n + 1) * 2 + 256;
        char* d = (char*)realloc(b->d, cap);

        if (d == NULL) {
            return; // no memory: without this piece of the text
        }
        b->d = d;
        b->cap = cap;
    }
    memcpy(b->d + b->n, tmp, (size_t)n);
    b->n += (size_t)n;
    b->d[b->n] = 0;
}

/* A name from the game's files, for between quotes in JSON */
static const char* Escaped(const char* pName, char* pOut, size_t pSize) {
    size_t n = 0;

    for (; *pName != '\0' && n + 3 < pSize; pName++) {
        if (*pName == '"' || *pName == '\\') {
            pOut[n++] = '\\';
        }
        pOut[n++] = (unsigned char)*pName < 0x20 ? ' ' : *pName;
    }
    pOut[n] = '\0';
    return pOut;
}

static int Fresh(tGame_phase* pPhase) {

    memset(pPhase, 0, sizeof(*pPhase));
    if (gGame_phase != NULL) {
        gGame_phase(pPhase);
    }
    if (!gGame_state.valid || !gGame_state.racing) {
        return 0;
    }
    // While the race is paused nothing renews the snapshot, but it is still right
    return (int)(CamTune_Now() - gGame_state.updated_ms) < 500 || (pPhase->race && pPhase->stopped != NULL);
}

/* What the game itself says about the players of a multiplayer game; malloc'd, NULL when there is nothing to say */
static char* Players(const char* pTool, const tGame_phase* pPhase) {
    tGame_tool_args none;
    int error = 0;
    char* text;

    if (gGame_tool == NULL || pPhase->type == NULL) {
        return NULL;
    }
    memset(&none, 0, sizeof(none));
    text = gGame_tool(pTool, &none, &error);
    if (error) {
        free(text);
        return NULL;
    }
    return text;
}

static void PutAll(tBuf* b, const char* pText) {
    size_t left = strlen(pText);

    while (left > 0) {
        int part = left > 400 ? 400 : (int)left;

        Put(b, "%.*s", part, pText);
        pText += part;
        left -= (size_t)part;
    }
}

/* "25R" / "170L" / "0" */
static void Bearing(char* out, size_t size, double b) {
    int v = (int)floor(fabs(b) + 0.5);

    if (v == 0) {
        snprintf(out, size, "ahead");
    } else {
        snprintf(out, size, "%d%c", v, b > 0 ? 'R' : 'L');
    }
}

char* GameState_Brief(void) {
    const tGame_state* s = &gGame_state;
    tBuf b = { NULL, 0, 0 };
    char bear[24];
    int i;
    int worst = 0;
    int worst_i = 0;
    char alerts[400];
    char* players;
    tGame_phase phase;

    if (!Fresh(&phase)) {
        return NULL;
    }
    alerts[0] = 0;
    for (i = 0; i < GS_DAMAGE_UNITS; i++) {
        if (s->damage[i] > worst) {
            worst = s->damage[i];
            worst_i = i;
        }
    }
    if (phase.stopped != NULL && phase.goes_on) {
        Put(&b, "MENU OPEN: the race goes on for the others; the values are from when it was opened\n");
    } else if (phase.stopped != NULL) {
        Put(&b, "PAUSED (%s): the values are from when it was paused\n", phase.stopped);
    }
    if (phase.game != NULL) {
        Put(&b, "game: %s", phase.game);
        if (phase.type != NULL) {
            Put(&b, ", %s, %d players, %d at this computer", phase.type, phase.players, phase.players_here);
        }
        Put(&b, "\n");
    }
    Put(&b, "race: %s, lap %d/%d, next cp %d/%d", s->finished ? "finished" : phase.stopped != NULL && !phase.goes_on ? "paused"
                                                                                                                     : "running",
        s->lap, s->laps, s->checkpoint, s->checkpoints);
    if (s->checkpoints > 0) {
        Bearing(bear, sizeof(bear), s->cp_bearing);
        Put(&b, ": %.0fu %s", s->cp_dist, bear);
    }
    Put(&b, " | time %d:%02d | credits %d | kills %d\n", (int)s->time_left_s / 60, (int)s->time_left_s % 60, s->credits, s->peds_killed);
    Put(&b, "me: %.0fmph %s, gear %d, yaw %.1f rad/s%s%s", fabs(s->speed_mph), s->speed_mph < -1.0 ? "reverse" : "fwd", s->gear, s->yaw_rate,
        s->upside_down ? ", UPSIDE DOWN" : "", s->wrecked ? ", WRECKED" : "");
    if (worst > 0) {
        Put(&b, ", worst damage %d%% (unit %d)", worst, worst_i);
    }
    Put(&b, "\n");
    if (s->road_valid) {
        Bearing(bear, sizeof(bear), s->road_dir_bearing);
        Put(&b, "road: %s, %.1fu %s of centre, width %.1fu, road runs %s from my heading\n", s->on_road ? "on road" : "OFF ROAD", fabs(s->road_offset_right),
            s->road_offset_right >= 0 ? "right" : "left", s->road_width, bear);
    }
    if (s->walls_valid) {
        static const char* names[8] = { "ahead", "ahead-right", "right", "back-right", "behind", "back-left", "left", "ahead-left" };
        int first = 1;

        Put(&b, "walls: ");
        for (i = 0; i < 8; i++) {
            if (s->wall[i] < 60.0 && (i % 2 == 0 || s->wall[i] < 12.0)) {
                Put(&b, "%s%s %.0fu", first ? "" : ", ", names[i], s->wall[i]);
                first = 0;
            }
        }
        if (first) {
            Put(&b, "clear");
        }
        if (s->drop_ahead) {
            Put(&b, ", DROP-OFF ahead");
        }
        Put(&b, "\n");
    }
    if (s->ncars > 0) {
        Put(&b, "cars: ");
        for (i = 0; i < s->ncars; i++) {
            Bearing(bear, sizeof(bear), s->cars[i].bearing);
            Put(&b, "%s%s %.0fu %s %.0fmph%s", i ? " | " : "", s->cars[i].name, s->cars[i].dist, bear, s->cars[i].speed_mph, s->cars[i].wasted ? " wasted" : "");
        }
        Put(&b, "\n");
    }
    players = Players("players_brief", &phase);
    if (players != NULL) {
        PutAll(&b, players);
        free(players);
    }
    if (s->walls_valid && s->speed_mph > 10.0 && s->wall[0] < s->speed_mph * 0.35) {
        snprintf(alerts + strlen(alerts), sizeof(alerts) - strlen(alerts), "wall ahead within braking distance; ");
    }
    if (s->upside_down) {
        snprintf(alerts + strlen(alerts), sizeof(alerts) - strlen(alerts), "upside down; ");
    }
    if (s->road_valid && !s->on_road) {
        snprintf(alerts + strlen(alerts), sizeof(alerts) - strlen(alerts), "off the road; ");
    }
    if (s->road_valid && s->speed_mph > 5.0 && fabs(s->road_dir_bearing) > 120.0) {
        snprintf(alerts + strlen(alerts), sizeof(alerts) - strlen(alerts), "wrong way; ");
    }
    if (worst >= 70) {
        snprintf(alerts + strlen(alerts), sizeof(alerts) - strlen(alerts), "heavy damage; ");
    }
    if (!s->finished && s->time_left_s < 20.0) {
        snprintf(alerts + strlen(alerts), sizeof(alerts) - strlen(alerts), "low time; ");
    }
    if (alerts[0]) {
        Put(&b, "alerts: %s\n", alerts);
    }
    Put(&b, "(distances in game units; race_info: power-ups, opponents_info: every car, map_info: the map)\n");
    return b.d;
}

char* GameState_Json(void) {
    const tGame_state* s = &gGame_state;
    tBuf b = { NULL, 0, 0 };
    int i;
    char* players;
    char name[72];
    tGame_phase phase;

    if (!Fresh(&phase)) {
        return NULL;
    }
    Put(&b, "{\"paused\":%s,\"stopped_by\":", phase.stopped != NULL && !phase.goes_on ? "true" : "false");
    Put(&b, phase.stopped != NULL ? "\"%s\"" : "null", phase.stopped);
    Put(&b, ",\"race_goes_on_for_others\":%s,\"values_age_ms\":%u,", phase.goes_on ? "true" : "false", CamTune_Now() - s->updated_ms);
    if (phase.game != NULL) {
        Put(&b, "\"game\":\"%s\",", phase.game);
        if (phase.type != NULL) {
            Put(&b, "\"game_type\":\"%s\",\"players\":%d,\"players_here\":%d,", phase.type, phase.players, phase.players_here);
        }
    }
    Put(&b, "\"t\":%u,\"race\":{\"id\":%d,\"track\":\"%s\",\"finished\":%s,\"lap\":%d,\"laps\":%d,\"cp\":%d,\"cps\":%d,\"cp_dist\":%.1f,\"cp_bearing\":%.1f,\"time_left_s\":%.1f,\"credits\":%d,\"kills\":%d},",
        s->updated_ms, s->race_id, Escaped(s->track, name, sizeof(name)), s->finished ? "true" : "false", s->lap, s->laps, s->checkpoint, s->checkpoints, s->cp_dist, s->cp_bearing, s->time_left_s, s->credits,
        s->peds_killed);
    Put(&b, "\"me\":{\"pos\":[%.2f,%.2f,%.2f],\"heading\":%.1f,\"mph\":%.1f,\"gear\":%d,\"yaw_rate\":%.2f,\"upside_down\":%s,\"wrecked\":%s,\"damage\":[", s->x, s->y, s->z, s->heading_deg,
        s->speed_mph, s->gear, s->yaw_rate, s->upside_down ? "true" : "false", s->wrecked ? "true" : "false");
    for (i = 0; i < GS_DAMAGE_UNITS; i++) {
        Put(&b, "%s%d", i ? "," : "", s->damage[i]);
    }
    Put(&b, "]},");
    if (s->road_valid) {
        Put(&b, "\"road\":{\"section\":%d,\"on_road\":%s,\"offset_right\":%.2f,\"width\":%.2f,\"dir_bearing\":%.1f},", s->road_section, s->on_road ? "true" : "false", s->road_offset_right,
            s->road_width, s->road_dir_bearing);
    } else {
        Put(&b, "\"road\":null,");
    }
    Put(&b, "\"cars\":[");
    for (i = 0; i < s->ncars; i++) {
        Put(&b, "%s{\"name\":\"%s\",\"dist\":%.1f,\"bearing\":%.1f,\"mph\":%.1f,\"pos\":[%.1f,%.1f],\"wasted\":%s}", i ? "," : "", Escaped(s->cars[i].name, name, sizeof(name)), s->cars[i].dist, s->cars[i].bearing,
            s->cars[i].speed_mph, s->cars[i].x, s->cars[i].z, s->cars[i].wasted ? "true" : "false");
    }
    Put(&b, "],");
    if (s->walls_valid) {
        Put(&b, "\"walls\":{\"dirs\":\"ahead, then every 45 deg clockwise\",\"dist\":[");
        for (i = 0; i < 8; i++) {
            Put(&b, "%s%.1f", i ? "," : "", s->wall[i]);
        }
        Put(&b, "],\"drop_ahead\":%s},", s->drop_ahead ? "true" : "false");
    } else {
        Put(&b, "\"walls\":null,");
    }
    Put(&b, "\"peds\":[");
    for (i = 0; i < s->nbpeds; i++) {
        Put(&b, "%s{\"dist\":%.1f,\"bearing\":%.1f}", i ? "," : "", s->peds[i].dist, s->peds[i].bearing);
    }
    Put(&b, "],");
    players = Players("players_info", &phase);
    if (players != NULL) {
        Put(&b, "\"all_players\":");
        PutAll(&b, players);
        Put(&b, ",");
        free(players);
    }
    Put(&b, "\"units\":\"distance in game units, speed mph, heading deg (forward=(-sin h,-cos h)), bearing deg + = right\"}");
    return b.d;
}

char* GameState_MapJson(int pFirst_node, int pMax_nodes) {
    const tGame_map* m = &gGame_map;
    tBuf b = { NULL, 0, 0 };
    int i;
    int end;
    char name[72];
    tGame_phase phase;

    if (!m->valid || !Fresh(&phase)) {
        return NULL;
    }
    if (pFirst_node < 0) {
        pFirst_node = 0;
    }
    if (pMax_nodes < 1 || pMax_nodes > 400) {
        pMax_nodes = 400;
    }
    end = pFirst_node + pMax_nodes < m->nnodes ? pFirst_node + pMax_nodes : m->nnodes;
    Put(&b, "{\"race_id\":%d,\"track\":\"%s\",\"nodes_total\":%d,\"sections_total\":%d,\"node_columns\":[\"i\",\"x\",\"y\",\"z\"],\"nodes_first\":%d,\"nodes\":[", m->race_id, Escaped(m->track, name, sizeof(name)), m->nnodes,
        m->nsections, pFirst_node);
    for (i = pFirst_node; i < end; i++) {
        Put(&b, "%s[%d,%.1f,%.1f,%.1f]", i > pFirst_node ? "," : "", i, m->nodes[i][0], m->nodes[i][1], m->nodes[i][2]);
    }
    Put(&b, "],\"next_node\":%d,", end < m->nnodes ? end : -1);
    if (pFirst_node == 0) {
        Put(&b, "\"section_columns\":[\"a\",\"b\",\"width\",\"length\",\"one_way\",\"type\",\"min_speed_ab\",\"max_speed_ab\",\"min_speed_ba\",\"max_speed_ba\"],\"speed_note\":\"min/max speed are the game's own opponent path values (raw units, 0 = none given), a to b and b to a\",\"sections\":[");
        for (i = 0; i < m->nsections; i++) {
            Put(&b, "%s[%d,%d,%.1f,%.1f,%d,%d,%d,%d,%d,%d]", i ? "," : "", m->sections[i].a, m->sections[i].b, m->sections[i].width, m->sections[i].length, m->sections[i].one_way, m->sections[i].type,
                m->sections[i].min_speed[0], m->sections[i].max_speed[0], m->sections[i].min_speed[1], m->sections[i].max_speed[1]);
        }
        Put(&b, "],\"checkpoint_columns\":[\"x\",\"y\",\"z\",\"size\"],\"checkpoints\":[");
        for (i = 0; i < m->ncp; i++) {
            Put(&b, "%s[%.1f,%.1f,%.1f,%.1f]", i ? "," : "", m->cp[i][0], m->cp[i][1], m->cp[i][2], m->cp[i][3]);
        }
        Put(&b, "],");
    }
    Put(&b, "\"units\":\"game units; x/z is the ground plane, y up\"}");
    return b.d;
}
