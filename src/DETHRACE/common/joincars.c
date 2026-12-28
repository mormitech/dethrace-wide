#include "joinparts.h"
#include "flicplay.h"
#include "globvars.h"
#include "globvrpb.h"
#include "graphics.h"
#include "drmem.h"
#include "pd/sys.h"
#include "seatinput.h"
#include "sound.h"
#include "utility.h"
#include "harness/text.h"
#include <stdio.h>
#include <string.h>

// dethrace-wide: the screen where the players at this computer choose their cars. The pictures are the original's little films of a car being stolen

#ifdef DETHRACE_FIX_BUGS

#define PICTURE_WIDTH 256
#define PICTURE_HEIGHT 160

static struct {
    tFlic_descriptor flic;
    br_pixelmap* picture;
    int car;
    tU32 last_frame;
    tU8 colours[256];
} gPictures[MAX_SEATS];

static int CarFree(int pCar) {
    int i;

    if (gCar_details[pCar].ownership != eCar_owner_none) {
        return 0;
    }
    for (i = 0; i < MAX_SEATS; i++) {
        if (gJoin[i].device != 0 && gJoin[i].car == pCar) {
            return 0;
        }
    }
    return 1;
}

static void ChangeOwnCar(tJoin_player* pPlayer, int pStep) {
    int car = pPlayer->car;
    int i;

    for (i = 0; i < gNumber_of_racers; i++) {
        car = (car + pStep + gNumber_of_racers) % gNumber_of_racers;
        if (CarFree(car)) {
            pPlayer->car = car;
            return;
        }
    }
}

static void StopPicture(int pIndex) {

    if (gPictures[pIndex].picture != NULL) {
        EndFlic(&gPictures[pIndex].flic);
        if (gPictures[pIndex].car >= 0) {
            MAMSUnlock((void**)&gOpponents[gPictures[pIndex].car].stolen_car_image_data);
        }
        gPictures[pIndex].car = -1;
    }
}

static void StartPicture(int pIndex) {
    tOpponent* o = &gOpponents[gPictures[pIndex].car];

    StartFlic(o->stolen_car_flic_name, pIndex, &gPictures[pIndex].flic, o->stolen_car_image_data_length, (tS8*)o->stolen_car_image_data, gPictures[pIndex].picture, 0, 0, 0);
}

static void NextPicture(int pIndex) {

    gPictures[pIndex].last_frame = PDGetTotalTime();
    if (PlayNextFlicFrame2(&gPictures[pIndex].flic, 1)) {
        EndFlic(&gPictures[pIndex].flic);
        StartPicture(pIndex);
    }
}

// The film has its own colours: what each is in those of the screen
static void MatchColours(int pIndex) {
    const tU8* data = gOpponents[gPictures[pIndex].car].stolen_car_image_data;
    const tU8* chunk = data + 128 + 16; // after the head of the file and that of the first frame
    const tU8* rgb;
    int chunks = data[128 + 6] | data[128 + 7] << 8;
    int shift, packets, colour, count;

    for (colour = 0; colour < 256; colour++) {
        gPictures[pIndex].colours[colour] = (tU8)colour;
    }
    for (; chunks > 0; chunks--) {
        if (chunk[4] == 4 || chunk[4] == 11) { // 0 to 255, or 0 to 63
            shift = chunk[4] == 11 ? 2 : 0;
            packets = chunk[6] | chunk[7] << 8;
            rgb = chunk + 8;
            for (colour = 0; packets > 0; packets--) {
                colour += rgb[0];
                count = rgb[1] != 0 ? rgb[1] : 256;
                for (rgb += 2; count > 0; count--, colour++, rgb += 3) {
                    if (colour < 256) {
                        gPictures[pIndex].colours[colour] = (tU8)Split_NearestColour(rgb[0] << shift, rgb[1] << shift, rgb[2] << shift, gCurrent_palette);
                    }
                }
            }
            return;
        }
        chunk += chunk[0] | chunk[1] << 8 | chunk[2] << 16;
    }
}

static void DrawCarPicture(int pIndex) {
    const tFlic_descriptor* f = &gPictures[pIndex].flic;
    const br_pixelmap* from;
    int car = gJoin[pIndex].car;
    int from_disk = FlicsPlayedFromDisk();
    int x, y, px, py, width, height, step;

    if (gPictures[pIndex].picture == NULL) {
        gPictures[pIndex].picture = BrPixelmapAllocate(BR_PMT_INDEX_8, PICTURE_WIDTH, PICTURE_HEIGHT, NULL, 0);
        gPictures[pIndex].car = -1;
    }
    DontLetFlicFuckWithPalettes();
    TurnFlicTransparencyOff();
    PlayFlicsFromMemory();
    if (gPictures[pIndex].car != car) {
        StopPicture(pIndex);
        BrPixelmapFill(gPictures[pIndex].picture, 0);
        if (gOpponents[car].stolen_car_image_data == NULL) {
            LoadFlicData(gOpponents[car].stolen_car_flic_name, &gOpponents[car].stolen_car_image_data, &gOpponents[car].stolen_car_image_data_length);
        } else {
            MAMSLock((void**)&gOpponents[car].stolen_car_image_data);
        }
        gPictures[pIndex].car = car;
        if (gOpponents[car].stolen_car_image_data != NULL) {
            MatchColours(pIndex);
            StartPicture(pIndex);
            NextPicture(pIndex);
        }
    } else if (gOpponents[car].stolen_car_image_data != NULL && PDGetTotalTime() - gPictures[pIndex].last_frame >= f->frame_period) {
        NextPicture(pIndex);
    }
    if (from_disk) {
        PlayFlicsFromDisk();
    }
    LetFlicFuckWithPalettes();
    // the original's picture has more room: every second point is enough here
    Join_BoxPlace(pIndex, &x, &y);
    step = f->width > BOX_WIDTH - 8 || f->height > BOX_HEIGHT - 6 ? 2 : 1;
    width = f->width / step < BOX_WIDTH - 8 ? f->width / step : BOX_WIDTH - 8;
    height = f->height / step < BOX_HEIGHT - 6 ? f->height / step : BOX_HEIGHT - 6;
    x += (BOX_WIDTH - width) / 2 + WsScreenOffsetX();
    y += (BOX_HEIGHT - height) / 2;
    from = gPictures[pIndex].picture;
    for (py = 0; py < height; py++) {
        const tU8* source = (const tU8*)from->pixels + py * step * from->row_bytes;
        tU8* to = (tU8*)gBack_screen->pixels + (y + py) * gBack_screen->row_bytes + x;

        for (px = 0; px < width; px++) {
            to[px] = gPictures[pIndex].colours[source[px * step]];
        }
    }
}

// 1 = everybody has one, 0 = back, -1 = somebody is gone
int Join_CarsScreen(void) {
    unsigned pressed;
    char s[64];
    int i, n, x, y, seat, players, ready, result = -2;

    for (i = 0; i < MAX_SEATS; i++) {
        gJoin[i].ready = 0;
        if (gJoin[i].car >= 0) { // from the last game: still allowed, and only one of each?
            int car = gJoin[i].car;

            gJoin[i].car = -1;
            if (car < gNumber_of_racers && CarFree(car)) {
                gJoin[i].car = car;
            }
        }
    }
    for (i = 0; i < MAX_SEATS; i++) {
        if (gJoin[i].device != 0 && gJoin[i].car < 0) {
            ChangeOwnCar(&gJoin[i], 1);
            if (gJoin[i].car < 0) {
                return 0; // fewer cars than players
            }
        }
    }
    Join_OpenScreen();
    while (result == -2) {
        Join_ReadSources();
        for (n = 0; n < COUNT_OF(gSources) && result == -2; n++) {
            pressed = Join_Pressed(n);
            if (pressed == 0) {
                continue;
            }
            seat = Join_PlayerOf(gSources[n].device, gSources[n].half);
            if (pressed & eMenu_escape) {
                DRS3StartSound(gEffects_outlet, 3005);
                result = 0;
            } else if (seat < 0) {
                continue;
            } else if (pressed & eMenu_ok) {
                gJoin[seat].ready = 1;
                Join_Signal(&gJoin[seat]);
                DRS3StartSound(gEffects_outlet, 3004);
            } else if (pressed & eMenu_back) {
                DRS3StartSound(gEffects_outlet, 3005);
                if (gJoin[seat].ready) {
                    gJoin[seat].ready = 0;
                } else {
                    result = 0;
                }
            } else if (!gJoin[seat].ready && (pressed & eMenu_other)) {
                DRS3StartSound(gEffects_outlet, 3000);
                for (i = IRandomBetween(1, gNumber_of_racers); i > 0; i--) {
                    ChangeOwnCar(&gJoin[seat], 1);
                }
            } else if (!gJoin[seat].ready && (pressed & (eMenu_up | eMenu_down | eMenu_left | eMenu_right))) {
                DRS3StartSound(gEffects_outlet, 3000);
                ChangeOwnCar(&gJoin[seat], pressed & (eMenu_down | eMenu_right) ? 1 : -1);
            }
        }
        Join_DrawBackground("CHOOSE YOUR CAR");
        for (i = 0; i < MAX_SEATS; i++) {
            if (gJoin[i].device == 0) {
                continue;
            }
            DrawCarPicture(i);
            Join_DrawBox(i);
            Join_BoxPlace(i, &x, &y);
            if (gJoin[i].ready) {
                Text_Copy(s, sizeof(s), "READY");
            } else {
                snprintf(s, sizeof(s), "%s WHEN READY", Join_OKKey(&gJoin[i]));
            }
            Join_Text(x + 7, y + 55, gJoin[i].ready ? GREEN : WHITE, s);
        }
        Join_DrawHelp("LEFT, RIGHT: ANOTHER CAR", "X OR TAB: ANY CAR");
        Join_ShowFrame();
        if (gProgram_state.prog_status == eProg_quit) {
            result = 0;
        }
        players = Join_CountPlayers(&ready);
        if (ready == players) {
            result = 1;
        }
        if (Join_CheckDevices()) {
            result = -1;
        }
    }
    for (i = 0; i < MAX_SEATS; i++) {
        StopPicture(i);
        if (gPictures[i].picture != NULL) {
            BrPixelmapFree(gPictures[i].picture);
            gPictures[i].picture = NULL;
        }
    }
    Join_CloseScreen();
    FadePaletteDown();
    return result;
}

#endif
