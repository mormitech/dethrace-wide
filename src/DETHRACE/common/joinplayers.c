#include "joinparts.h"
#include "displays.h"
#include "globvars.h"
#include "graphics.h"
#include "harness/config.h"
#include "harness/keyboards.h"
#include "harness/os.h"
#include "pd/sys.h"
#include "seatinput.h"
#include "sound.h"
#include "harness/text.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

// dethrace-wide: who plays at this computer, and with which device: the screen for it, and the file with the names

#ifdef DETHRACE_FIX_BUGS

tJoin_player gJoin[MAX_SEATS];

static int gJoin_loaded;

char gJoin_address[UDP_ADDRESS_TEXT]; // of a game on the internet, as it was typed

// Names, and which way the screen is split. The file is for people too: any name can be written there

void Join_LoadPlayers(void) {
    char path[1024];
    char line[128];
    char name[32];
    FILE* f;
    int i, k;

    if (gJoin_loaded) {
        return;
    }
    gJoin_loaded = 1;
    for (i = 0; i < MAX_SEATS; i++) {
        gJoin[i].car = -1;
        if (i == 0 && gProgram_state.player_name[0][0] != '\0') {
            snprintf(gJoin[i].name, sizeof(gJoin[i].name), "%.12s", gProgram_state.player_name[0]);
        } else {
            snprintf(gJoin[i].name, sizeof(gJoin[i].name), "PLAYER %d", i + 1);
        }
    }
    Text_SettingsPath(path, sizeof(path), "splitscreen.ini");
    f = fopen(path, "r");
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        if (sscanf(line, "name%d=%12[^\r\n]", &i, name) == 2 && i >= 1 && i <= MAX_SEATS) {
            for (k = 0; name[k] != '\0'; k++) {
                name[k] = name[k] >= ' ' && name[k] <= '~' ? (char)toupper((unsigned char)name[k]) : ' ';
            }
            Text_Copy(gJoin[i - 1].name, sizeof(gJoin[i - 1].name), name);
        } else if (sscanf(line, "address=%63[^\r\n]", gJoin_address) == 1) {
            Join_CleanLine(gJoin_address, 1);
        } else if (sscanf(line, "split=%d", &i) == 1 && i >= 0 && i <= 2 && harness_game_config.split_direction == 0) {
            harness_game_config.split_direction = i;
        }
    }
    fclose(f);
}

void Join_SavePlayers(void) {
    char path[1024];
    FILE* f;
    int i;

    Text_SettingsPath(path, sizeof(path), "splitscreen.ini");
    f = fopen(path, "w");
    if (f == NULL) {
        return;
    }
    for (i = 0; i < MAX_SEATS; i++) {
        fprintf(f, "name%d=%.12s\n", i + 1, gJoin[i].name);
    }
    fprintf(f, "split=%d\n", harness_game_config.split_direction);
    if (gJoin_address[0] != '\0') {
        fprintf(f, "address=%s\n", gJoin_address);
    }
    fclose(f);
}

static const char* const gOK_keys[] = { "", "SPACE", "ENTER" };

int Join_PlayerOf(int pDevice, int pHalf) {
    int i;

    for (i = 0; i < MAX_SEATS; i++) {
        if (gJoin[i].device != 0 && gJoin[i].device == pDevice && (gJoin[i].keys == eKeys_all || gJoin[i].keys == pHalf)) {
            return i;
        }
    }
    return -1;
}

static void DeviceName(const tJoin_player* pPlayer, char* pText, size_t pSize) {
    const tDevice* d = Devices_Get(pPlayer->device);
    int number = 0;
    int same = 0;
    int i;

    if (d == NULL) {
        snprintf(pText, pSize, "NO DEVICE");
        return;
    }
    for (i = 0; i < Devices_Count(); i++) {
        if (Devices_At(i)->kind == d->kind && Devices_At(i)->connected) {
            same++;
            if (Devices_At(i)->id <= d->id) {
                number++;
            }
        }
    }
    snprintf(pText, pSize, "%s", d->kind == eDevice_gamepad ? "CONTROLLER" : "KEYBOARD");
    if (same > 1) {
        snprintf(pText + strlen(pText), pSize - strlen(pText), " %d", number);
    }
    if (pPlayer->keys != eKeys_all) {
        snprintf(pText + strlen(pText), pSize - strlen(pText), "%s", pPlayer->keys == eKeys_left ? ", LEFT HALF" : ", RIGHT HALF");
    }
}

const char* Join_OKKey(const tJoin_player* pPlayer) {
    const tDevice* d = Devices_Get(pPlayer->device);

    return d != NULL && d->kind == eDevice_gamepad ? "A" : gOK_keys[pPlayer->keys == eKeys_all ? pPlayer->home : pPlayer->keys];
}

void Join_Signal(tJoin_player* pPlayer) {

    pPlayer->flash = PDGetTotalTime();
    Devices_Vibrate(pPlayer->device, 0.4f, 0.4f, 120);
}

void Join_Leave(int pIndex) {
    int i;

    for (i = 0; i < MAX_SEATS; i++) { // the other half of the keyboard is free again
        if (i != pIndex && gJoin[i].device == gJoin[pIndex].device && gJoin[i].keys != eKeys_all) {
            gJoin[i].home = gJoin[i].keys;
            gJoin[i].keys = eKeys_all;
        }
    }
    gJoin[pIndex].device = 0;
    gJoin[pIndex].ready = 0;
}

// 1 if a device was pulled out whose player was here
int Join_CheckDevices(void) {
    const tDevice* d;
    int i, gone = 0;

    for (i = 0; i < MAX_SEATS; i++) {
        d = Devices_Get(gJoin[i].device);
        if (gJoin[i].device != 0 && (d == NULL || !d->connected)) {
            Join_Leave(i);
            gone = 1;
        }
    }
    return gone;
}

static int JoinWith(int pDevice, int pHalf) {
    int whole = pHalf != eKeys_all; // a free keyboard is given out as a whole
    int i;

    for (i = 0; i < MAX_SEATS; i++) {
        if (gJoin[i].device == pDevice) {
            whole = 0;
            if (gJoin[i].keys == eKeys_all) {
                gJoin[i].keys = gJoin[i].home;
            }
        }
    }
    for (i = 0; i < MAX_SEATS; i++) {
        if (gJoin[i].device == 0) {
            gJoin[i].device = pDevice;
            gJoin[i].keys = whole ? eKeys_all : pHalf;
            gJoin[i].home = pHalf;
            gJoin[i].ready = 0;
            Join_Signal(&gJoin[i]);
            return 1;
        }
    }
    return 0;
}

static int FirstPlayer(void) {
    int i;

    for (i = 0; i < MAX_SEATS && gJoin[i].device == 0; i++) {
    }
    return i;
}

int Join_CountPlayers(int* pReady) {
    int i, n = 0;

    *pReady = 0;
    for (i = 0; i < MAX_SEATS; i++) {
        if (gJoin[i].device != 0) {
            n++;
            *pReady += gJoin[i].ready;
        }
    }
    return n;
}

static const char* NameChoice(int pIndex) {
    static char name[16];

    if (pIndex < MAX_SEATS) {
        snprintf(name, sizeof(name), "PLAYER %d", pIndex + 1);
        return name;
    }
    return gOpponents[pIndex - MAX_SEATS].abbrev_name;
}

// The next name nobody has: PLAYER 1 to 4, and the drivers of the game
static void ChangeName(int pIndex, int pStep) {
    tJoin_player* p = &gJoin[pIndex];
    int count = MAX_SEATS + gNumber_of_racers;
    int at = pStep > 0 ? -1 : count;
    int i, k, taken;

    for (i = 0; i < count; i++) {
        if (strncmp(NameChoice(i), p->name, 12) == 0) {
            at = i;
        }
    }
    for (i = 0; i < count; i++) {
        at = (at + pStep + count) % count;
        taken = NameChoice(at)[0] == '\0';
        for (k = 0; k < MAX_SEATS; k++) {
            taken |= k != pIndex && strncmp(NameChoice(at), gJoin[k].name, 12) == 0;
        }
        if (!taken) {
            snprintf(p->name, sizeof(p->name), "%.12s", NameChoice(at));
            return;
        }
    }
}

// Places change with everything that belongs to the player
static void SwapPlaces(int pIndex, int pStep) {
    int other = (pIndex + pStep + MAX_SEATS) % MAX_SEATS;
    tJoin_player p = gJoin[pIndex];

    gJoin[pIndex] = gJoin[other];
    gJoin[other] = p;
}

// The boxes are the places in the race from here on
void Join_CloseGaps(void) {
    int i, n;

    for (n = 0; n < MAX_SEATS - 1; n++) {
        for (i = MAX_SEATS - 2; i >= n; i--) {
            if (gJoin[i].device == 0 && gJoin[i + 1].device != 0) {
                SwapPlaces(i, 1);
            }
        }
    }
}

void Join_BoxPlace(int pIndex, int* pX, int* pY) {

    *pX = INSIDE_LEFT + (pIndex & 1) * (BOX_WIDTH + 2);
    *pY = INSIDE_TOP + 1 + (pIndex >> 1) * (BOX_HEIGHT + 1);
}

void Join_DrawBox(int pIndex) {
    const tJoin_player* p = &gJoin[pIndex];
    int colour = Split_PlayersColour(pIndex, gCurrent_palette);
    int x, y;
    char s[64];

    Join_BoxPlace(pIndex, &x, &y);
    if (p->device == 0) {
        Join_Frame(x + 2, y + 1, x + BOX_WIDTH - 2, y + BOX_HEIGHT - 1, GREY);
        Join_Centred(x, x + BOX_WIDTH, y + 16, GREY, "PRESS TO JOIN:");
        Join_Centred(x, x + BOX_WIDTH, y + 28, GREY, "A ON A CONTROLLER");
        Join_Centred(x, x + BOX_WIDTH, y + 40, GREY, "SPACE OR ENTER");
        return;
    }
    Join_Frame(x + 2, y + 1, x + BOX_WIDTH - 2, y + BOX_HEIGHT - 1, colour);
    if (p->ready || PDGetTotalTime() - p->flash < 250) {
        Join_Frame(x + 3, y + 2, x + BOX_WIDTH - 3, y + BOX_HEIGHT - 2, colour);
    }
    BrPixelmapRectangleFill(gBack_screen, x + 6, y + 6, 11, 11, colour);
    snprintf(s, sizeof(s), "%d", pIndex + 1);
    TransBrPixelmapText(gBack_screen, x + 6 + (11 - Join_TextWidth(s)) / 2, y + 8, 0, gFont_7, s);
    Join_Text(x + 21, y + 8, WHITE, p->name);
}

// 1 = go on, 0 = back
int Join_PlayersScreen(void) {
    static const char* const directions[] = { "AUTOMATIC", "SIDE BY SIDE", "ONE ABOVE THE OTHER" };
    unsigned pressed;
    char s[96];
    int i, n, x, y, seat, players, ready, result = -1;

    for (i = 0; i < MAX_SEATS; i++) {
        gJoin[i].ready = 0;
    }
    Keyboards_Separate(); // if that is possible
    Join_OpenScreen();
    while (result < 0) {
        Join_CheckDevices();
        Join_ReadSources();
        for (n = 0; n < COUNT_OF(gSources) && result < 0; n++) {
            pressed = Join_Pressed(n);
            if (pressed == 0) {
                continue;
            }
            seat = Join_PlayerOf(gSources[n].device, gSources[n].half);
            if (pressed & eMenu_escape) {
                DRS3StartSound(gEffects_outlet, 3005);
                result = 0;
            } else if ((pressed & eMenu_ok) && (seat < 0 || (gJoin[seat].keys == eKeys_all && gJoin[seat].home != gSources[n].half))) {
                DRS3StartSound(gEffects_outlet, JoinWith(gSources[n].device, gSources[n].half) ? 3004 : 3100);
            } else if ((pressed & eMenu_back) && (seat < 0 || (seat == FirstPlayer() && !gJoin[seat].ready))) {
                DRS3StartSound(gEffects_outlet, 3005);
                result = 0;
            } else if (seat < 0) {
                continue;
            } else if (pressed & eMenu_ok) {
                gJoin[seat].ready = !gJoin[seat].ready;
                Join_Signal(&gJoin[seat]);
                DRS3StartSound(gEffects_outlet, 3004);
            } else if (pressed & eMenu_back) {
                DRS3StartSound(gEffects_outlet, 3005);
                if (gJoin[seat].ready) {
                    gJoin[seat].ready = 0;
                } else {
                    Join_Leave(seat);
                }
            } else if (pressed & eMenu_other) {
                harness_game_config.split_direction = (harness_game_config.split_direction + 1) % 3;
                DRS3StartSound(gEffects_outlet, 3000);
            } else if (!gJoin[seat].ready) {
                DRS3StartSound(gEffects_outlet, 3000);
                if (pressed & (eMenu_up | eMenu_down)) {
                    ChangeName(seat, pressed & eMenu_down ? 1 : -1);
                } else {
                    SwapPlaces(seat, pressed & eMenu_right ? 1 : -1);
                }
            }
        }
        Join_DrawBackground("WHO PLAYS?");
        for (i = 0; i < MAX_SEATS; i++) {
            Join_DrawBox(i);
            if (gJoin[i].device != 0) {
                Join_BoxPlace(i, &x, &y);
                DeviceName(&gJoin[i], s, sizeof(s));
                Join_Text(x + 7, y + 23, GREY, s);
                if (gJoin[i].ready) {
                    Join_Text(x + 7, y + 53, GREEN, "READY");
                } else {
                    snprintf(s, sizeof(s), "%s WHEN READY", Join_OKKey(&gJoin[i]));
                    Join_Text(x + 7, y + 53, WHITE, s);
                }
            }
        }
        players = Join_CountPlayers(&ready);
        if (players == 2) {
            snprintf(s, sizeof(s), "X OR TAB: SCREEN %s", directions[harness_game_config.split_direction]);
        } else {
            Text_Copy(s, sizeof(s), players < 2 ? "AT LEAST TWO PLAYERS" : "ON WE GO WHEN ALL ARE READY");
        }
        Join_DrawHelp("UP, DOWN: NAME   LEFT, RIGHT: PLACE   B: BACK", s);
        Join_ShowFrame();
        if (gProgram_state.prog_status == eProg_quit) {
            result = 0;
        }
        if (players >= 2 && ready == players) {
            result = 1;
        }
    }
    Join_CloseScreen();
    FadePaletteDown();
    Join_SavePlayers();
    if (result == 0) { // gone back: who comes here again starts afresh, maybe with another device
        for (i = 0; i < MAX_SEATS; i++) {
            gJoin[i].device = 0;
        }
        return 0;
    }
    Join_CloseGaps();
    return result;
}

#endif
