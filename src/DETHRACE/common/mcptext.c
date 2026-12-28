#include "mcpparts.h"
#include "globvrpb.h"
#include "session.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// dethrace-wide: what the tools for the game over MCP are made of: building the answer, and finding a car by its name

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

void McpGame_Put(tText* t, const char* pFormat, ...) {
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
void McpGame_PutString(tText* t, const char* s) {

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

void McpGame_PutNumber(tText* t, double v) {

    if (v != v || v > 1e30 || v < -1e30) {
        McpGame_Put(t, "null");
    } else {
        McpGame_Put(t, "%.6g", v);
    }
}

const char* McpGame_Bool(int b) {

    return b ? "true" : "false";
}

int McpGame_SameText(const char* a, const char* b) {

    while (*a != '\0' && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
        a++;
        b++;
    }
    return tolower((unsigned char)*a) == tolower((unsigned char)*b);
}

int McpGame_HasText(const char* pText, const char* pPart) {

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
void McpGame_Slug(char* pOut, size_t pSize, const char* pText) {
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

int McpGame_CarCount(void) {

    return 1 + gProgram_state.AI_vehicles.number_of_opponents + gProgram_state.AI_vehicles.number_of_cops;
}

tOpponent_spec* McpGame_CarAi(int pIndex) {
    tIntelligent_vehicles* ai = &gProgram_state.AI_vehicles;

    if (pIndex < 1) {
        return NULL;
    }
    pIndex--;
    return pIndex < ai->number_of_opponents ? &ai->opponents[pIndex] : &ai->cops[pIndex - ai->number_of_opponents];
}

int McpGame_PlayerCount(void) {

    return Session_IsMultiplayer() && gCurrent_net_game != NULL ? gNumber_of_net_players : 0;
}

tCar_spec* McpGame_CarAt(int pIndex) {

    if (pIndex >= PLAYERS) {
        return gNet_players[pIndex - PLAYERS].car;
    }
    return pIndex < 1 ? ME : McpGame_CarAi(pIndex)->car_spec;
}

void McpGame_CarLabel(int pIndex, char* pOut, size_t pSize) {
    int opponents = gProgram_state.AI_vehicles.number_of_opponents;

    if (pIndex >= PLAYERS) {
        snprintf(pOut, pSize, "player %d %s", pIndex - PLAYERS, gNet_players[pIndex - PLAYERS].player_name);
    } else if (pIndex == 0) {
        snprintf(pOut, pSize, "me");
    } else if (pIndex <= opponents) {
        snprintf(pOut, pSize, "%s", McpGame_CarAt(pIndex)->driver_name);
    } else {
        snprintf(pOut, pSize, "cop %d", pIndex - opponents);
    }
}

// a car of the race by "me", number, "cop 2", driver or car file name; -1 = none, -2 = several. In a multiplayer game a number
// is that of a player, also as "player 1": names need not be different there
int McpGame_FindCar(const char* pName) {
    int i;
    int found = -1;
    char* end;
    long number;
    char label[48];

    if (pName == NULL || pName[0] == '\0' || McpGame_SameText(pName, "me") || McpGame_SameText(pName, "player")) {
        return 0;
    }
    number = strtol(McpGame_HasText(pName, "player ") ? pName + strlen("player ") : pName, &end, 10);
    if (*end == '\0' && McpGame_PlayerCount() > 0) {
        return number >= 0 && number < McpGame_PlayerCount() ? PLAYERS + (int)number : -1;
    }
    if (*end == '\0') {
        return number >= 0 && number < McpGame_CarCount() ? (int)number : -1;
    }
    for (i = 0; i < McpGame_CarCount(); i++) {
        McpGame_CarLabel(i, label, sizeof(label));
        if (McpGame_CarAt(i) != NULL && McpGame_SameText(label, pName)) {
            return i;
        }
    }
    for (i = 0; i < McpGame_CarCount(); i++) {
        McpGame_CarLabel(i, label, sizeof(label));
        if (McpGame_CarAt(i) != NULL && (McpGame_HasText(label, pName) || McpGame_HasText(McpGame_CarAt(i)->name, pName))) {
            if (found >= 0) {
                return -2;
            }
            found = i;
        }
    }
    for (i = 0; i < McpGame_PlayerCount(); i++) {
        if (McpGame_CarAt(PLAYERS + i) != NULL && (McpGame_HasText(gNet_players[i].player_name, pName) || McpGame_HasText(McpGame_CarAt(PLAYERS + i)->name, pName))) {
            if (found >= 0) {
                return -2;
            }
            found = PLAYERS + i;
        }
    }
    return found;
}

void McpGame_PutCarError(tText* t, const char* pName, int pFound) {
    int i;
    char label[48];

    McpGame_Put(t, "%s \"%.40s\". Cars of this race: ", pFound == -2 ? "More than one car matches" : "No car of this race matches", pName);
    for (i = 0; i < McpGame_CarCount(); i++) {
        McpGame_CarLabel(i, label, sizeof(label));
        if (McpGame_PlayerCount() > 0) {
            McpGame_Put(t, "%s%s (%s)", i ? ", " : "", label, McpGame_CarAt(i) != NULL ? McpGame_CarAt(i)->name : "?");
        } else {
            McpGame_Put(t, "%s%d = %s (%s)", i ? ", " : "", i, label, McpGame_CarAt(i) != NULL ? McpGame_CarAt(i)->name : "?");
        }
    }
    for (i = 0; i < McpGame_PlayerCount(); i++) {
        McpGame_CarLabel(PLAYERS + i, label, sizeof(label));
        McpGame_Put(t, ", %d = %s (%s)", i, label, McpGame_CarAt(PLAYERS + i) != NULL ? McpGame_CarAt(PLAYERS + i)->name : "?");
    }
    McpGame_Put(t, ".");
}
