#include "mcpparts.h"
#include "controls.h"
#include "crush.h"
#include "displays.h"
#include "globvrkm.h"
#include "powerup.h"
#include "structur.h"
#include "utility.h"
#include "harness/text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// dethrace-wide, MCP: the game's cheats and power-ups: cheat_list and cheat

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

void McpGame_PowerupSlug(int pIndex, char* pOut, size_t pSize) {
    const tPowerup* p = &gPowerup_array[pIndex];

    if (p->got_proc == FreezeTimer) {
        snprintf(pOut, pSize, "toggle_timer");
    } else if (p->message[0] != '\0') {
        McpGame_Slug(pOut, pSize, p->message);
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

int McpGame_PowerupUsable(int pIndex) {

    return gPowerup_array[pIndex].type != ePowerup_dummy && gPowerup_array[pIndex].got_proc != NULL;
}

static int PowerupRuns(const tPowerup* p) {

    return p->type != ePowerup_dummy && p->got_time != 0;
}

void McpGame_PutRunningPowerups(tText* t) {
    int i;
    int first = 1;
    char slug[80];

    McpGame_Put(t, "[");
    for (i = 0; i < gNumber_of_powerups; i++) {
        const tPowerup* p = &gPowerup_array[i];

        if (!PowerupRuns(p)) {
            continue;
        }
        McpGame_PowerupSlug(i, slug, sizeof(slug));
        McpGame_Put(t, "%s{\"name\":\"%s\",\"seconds_left\":", first ? "" : ",", slug);
        first = 0;
        if (p->type == ePowerup_timed) {
            McpGame_Put(t, "%.0f}", (int)(p->lose_time - GetTotalTime()) / 1000.0);
        } else {
            McpGame_Put(t, "null}");
        }
    }
    McpGame_Put(t, "]");
}

int McpToolCheatList(tText* t, const tGame_tool_args* a) {
    int i;
    int first = 1;
    char slug[80];

    (void)a;
    McpGame_Put(t, "{\"cheats\":[");
    for (i = 0; i < eCheat_count; i++) {
        McpGame_Put(t, "%s\n{\"name\":\"%s\",\"about\":", i ? "," : "", gCheats[i].name);
        McpGame_PutString(t, gCheats[i].text);
        McpGame_Put(t, "}");
    }
    McpGame_Put(t, "],\n\"powerups\":[");
    for (i = 0; i < gNumber_of_powerups; i++) {
        const tPowerup* p = &gPowerup_array[i];

        if (!McpGame_PowerupUsable(i)) {
            continue;
        }
        McpGame_PowerupSlug(i, slug, sizeof(slug));
        McpGame_Put(t, "%s\n{\"number\":%d,\"name\":\"%s\",\"text\":", first ? "" : ",", i, slug);
        first = 0;
        McpGame_PutString(t, p->message);
        if (p->type == ePowerup_timed) {
            McpGame_Put(t, ",\"seconds\":%u", (unsigned)(p->duration / 1000));
        } else {
            McpGame_Put(t, ",\"lasts\":\"%s\"", p->type == ePowerup_whole_race ? "race" : "at once");
        }
        if (PowerupRuns(p)) {
            McpGame_Put(t, ",\"running\":true");
        }
        McpGame_Put(t, "}");
    }
    McpGame_Put(t, "],\n\"running\":");
    McpGame_PutRunningPowerups(t);
    McpGame_Put(t, ",\"timer_frozen\":%s,\"flying\":%s,\"invulnerable\":%s}", McpGame_Bool(gFreeze_timer), McpGame_Bool(gCar_flying), McpGame_Bool(ME->invulnerable));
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
        return number >= 0 && number < gNumber_of_powerups && McpGame_PowerupUsable((int)number) ? (int)number : -1;
    }
    McpGame_Slug(want, sizeof(want), pName);
    if (want[0] == '\0') {
        return -1;
    }
    for (i = 0; i < gNumber_of_powerups; i++) {
        McpGame_PowerupSlug(i, slug, sizeof(slug));
        if (McpGame_PowerupUsable(i) && strcmp(slug, want) == 0) {
            return i;
        }
    }
    // every word of the request must be in the name: "electro ray"
    for (i = 0; i < gNumber_of_powerups; i++) {
        char words[80];
        char* w;
        int hit = 1;

        if (!McpGame_PowerupUsable(i)) {
            continue;
        }
        McpGame_PowerupSlug(i, slug, sizeof(slug));
        Text_Copy(words, sizeof(words), want);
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
    McpGame_Put(t, "\"%.60s\" fits more than one: ", pName);
    McpGame_PowerupSlug(found, slug, sizeof(slug));
    McpGame_Put(t, "%s, ", slug);
    McpGame_PowerupSlug(i, slug, sizeof(slug));
    McpGame_Put(t, "%s ... Use the full name or the number from cheat_list.", slug);
    return -2;
}

static int Waste(tText* t, int pIndex) {
    tCar_spec* c = McpGame_CarAt(pIndex);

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
            McpGame_Put(t, "The race is over, credits cannot be added now.");
            return 1;
        }
        n = (int)McpGame_Clamp(a->has_value ? a->value : 5000.0, -1000000.0, 1000000.0);
        EarnCredits(n);
        McpGame_Put(t, "%+d credits.", n);
        break;
    case eCheat_time:
        if (gRace_finished) {
            McpGame_Put(t, "The race is over.");
            return 1;
        }
        n = (int)McpGame_Clamp(a->has_value ? a->value : 60.0, -36000.0, 36000.0);
        if (gTimer / 1000 + n > 36000) {
            n = 36000 - gTimer / 1000;
        }
        if (n > 0 && !gFreeze_timer) {
            AwardTime((tU32)n);
        } else {
            gTimer = gTimer + n * 1000 < 1000 ? 1000 : gTimer + n * 1000;
        }
        McpGame_Put(t, "%+d seconds, the timer is at %d:%02d.", n, gTimer / 60000, gTimer / 1000 % 60);
        break;
    case eCheat_freeze_timer:
        gFreeze_timer = a->on;
        McpGame_Put(t, "The timer %s.", a->on ? "is frozen" : "runs");
        break;
    case eCheat_repair:
        TotallyRepairCar();
        McpGame_Put(t, "Your car is repaired.");
        break;
    case eCheat_god_mode:
        ME->invulnerable = a->on;
        McpGame_Put(t, "Your car is %s.", a->on ? "invulnerable" : "vulnerable again");
        break;
    case eCheat_fly:
        gAllow_car_flying = 1;
        if ((gCar_flying != 0) != a->on) {
            ToggleFlying();
        }
        gAllow_car_flying = gCar_flying;
        McpGame_Put(t, "Flying is %s.", gCar_flying ? "on" : "off");
        break;
    case eCheat_next_checkpoint:
    case eCheat_finish_lap:
        if (gRace_finished) {
            McpGame_Put(t, "The race is over.");
            return 1;
        }
        if (pId == eCheat_finish_lap) {
            IncrementLap();
        } else {
            IncrementCheckpoint();
        }
        McpGame_Put(t, "Lap %d, next checkpoint %d%s.", gLap, gCheckpoint, gRace_finished ? ", the race is won" : "");
        break;
    case eCheat_waste:
        i = a->car != NULL ? McpGame_FindCar(a->car) : -1;
        if (i < 1) {
            McpGame_PutCarError(t, a->car != NULL ? a->car : "", i == 0 ? -1 : i);
            return 1;
        }
        McpGame_CarLabel(i, label, sizeof(label));
        McpGame_Put(t, "%s %s.", label, Waste(t, i) ? "is wasted" : "was wasted already");
        break;
    case eCheat_waste_opponents:
    case eCheat_waste_cops:
        n = 0;
        for (i = 1; i < McpGame_CarCount(); i++) {
            if ((i <= gProgram_state.AI_vehicles.number_of_opponents) == (pId == eCheat_waste_opponents)) {
                n += Waste(t, i);
            }
        }
        McpGame_Put(t, "%d cars wasted.", n);
        break;
    default:
        n = 0;
        for (i = 0; i < gNumber_of_powerups; i++) {
            if (PowerupRuns(&gPowerup_array[i])) {
                LosePowerup(&gPowerup_array[i]);
                n++;
            }
        }
        McpGame_Put(t, "%d power-ups ended.", n);
        break;
    }
    return 0;
}

int McpToolCheat(tText* t, const tGame_tool_args* a) {
    int i;
    int got;
    tPowerup* p;
    tU32 duration;
    char want[80];
    char slug[80];

    if (a->name == NULL || a->name[0] == '\0') {
        McpGame_Put(t, "Give the name of a cheat or power-up, cheat_list shows them.");
        return 1;
    }
    McpGame_Slug(want, sizeof(want), a->name);
    for (i = 0; i < eCheat_count; i++) {
        if (strcmp(want, gCheats[i].name) == 0) {
            return RunCheat(t, i, a);
        }
    }
    i = FindPowerup(t, a->name);
    if (i < 0) {
        if (i == -1) {
            McpGame_Put(t, "No cheat or power-up is called \"%.60s\", cheat_list shows them.", a->name);
        }
        return 1;
    }
    p = &gPowerup_array[i];
    McpGame_PowerupSlug(i, slug, sizeof(slug));
    if (!a->on) {
        if (!PowerupRuns(p)) {
            McpGame_Put(t, "%s is not running.", slug);
        } else {
            LosePowerup(p);
            McpGame_Put(t, "%s ended.", slug);
        }
        return 0;
    }
    duration = p->duration;
    if (a->has_seconds && p->type == ePowerup_timed) {
        p->duration = (tU32)(McpGame_Clamp(a->seconds, 1.0, 86400.0) * 1000.0);
    }
    got = GotPowerupX(ME, i, 1, 1, 0);
    p->duration = duration;
    if (got < 0 || got >= gNumber_of_powerups) {
        McpGame_Put(t, "The game refused %s.", slug);
        return 1;
    }
    if (got != i) {
        // the random ones, and pedestrian power-ups in a race without pedestrians
        McpGame_PowerupSlug(got, slug, sizeof(slug));
        p = &gPowerup_array[got];
    }
    McpGame_Put(t, "%s: ", slug);
    if (p->type == ePowerup_timed && p->got_time != 0) {
        McpGame_Put(t, "on for %.0f seconds.", (p->lose_time - p->got_time) / 1000.0);
    } else {
        McpGame_Put(t, "%s.", p->type == ePowerup_whole_race ? "on for the race" : "done");
    }
    return 0;
}
