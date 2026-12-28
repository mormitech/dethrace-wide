// dethrace-wide: which player uses which keyboard or controller (seatinput.h), and what each of them presses now

#include "seatinput.h"
#include "constants.h"
#include "globvars.h"
#include "harness/devices.h"
#include "harness/trace.h"
#include "harness/vibrate.h"
#include "input.h"
#include "pd/sys.h"
#include "seat.h"
#include <stdio.h>
#include <string.h>

#ifdef DETHRACE_FIX_BUGS

#define KEY_NONE KEY_KP_EQUALS // has no scan code, so it is never down

typedef struct {
    int device; // 0 = none
    int keys;
} tSeat_input;

static tSeat_input gSeat_input[MAX_SEATS];
static tU32 gKeys_own[8]; // while the keys of a seat are read: its own keyboard
static tU32 gKeys_any[8]; // and all of them
static const tU32* gKeys_one_player;
static int gMenu_device; // see SeatInput_MenuDevice

// What was down when SeatInput_Pressed looked last
static struct {
    int id;
    unsigned int buttons;
    tU32 bits[8];
} gSeen[DEVICES_MAX];

typedef struct {
    int action;
    int key;
} tHalf_key;

static const tHalf_key gLeft_keys[] = {
    { 48, KEY_W }, // accelerate
    { 49, KEY_S }, // brake, reverse
    { 46, KEY_A },
    { 47, KEY_D },
    { 53, KEY_SPACE },  // handbrake
    { 58, KEY_LSHIFT }, // horn
    { 55, KEY_LCTRL },  // gear down
    { KEYMAP_REPAIR, KEY_F },
    { KEYMAP_RECOVERY, KEY_G },
    { KEYMAP_COCKPIT, KEY_C },
    { KEYMAP_MAP, KEY_TAB },
    { KEYMAP_LOOK_LEFT, KEY_Q },
    { KEYMAP_LOOK_FORWARD, KEY_R },
    { KEYMAP_LOOK_RIGHT, KEY_E },
    { KEYMAP_MOVE_LEFT, KEY_Z }, // the camera
    { KEYMAP_MOVE_RIGHT, KEY_X },
    { KEYMAP_MOVE_UP, KEY_T },
    { KEYMAP_MOVE_DOWN, KEY_B },
    { KEYMAP_ARROW, KEY_V },
    { KEYMAP_BUY_ARMOUR, KEY_1 },
    { KEYMAP_BUY_POWER, KEY_2 },
    { KEYMAP_BUY_OFFENSE, KEY_3 },
};

static const tHalf_key gRight_keys[] = {
    { 48, KEY_UP },
    { 49, KEY_DOWN },
    { 46, KEY_LEFT },
    { 47, KEY_RIGHT },
    { 53, KEY_RCTRL },
    { 58, KEY_RSHIFT },
    { 55, KEY_SLASH },
    { KEYMAP_REPAIR, KEY_BACKSPACE },
    { KEYMAP_RECOVERY, KEY_RETURN },
    { KEYMAP_COCKPIT, KEY_L },
    { KEYMAP_MAP, KEY_P },
    { KEYMAP_LOOK_LEFT, KEY_COMMA },
    { KEYMAP_LOOK_FORWARD, KEY_M },
    { KEYMAP_LOOK_RIGHT, KEY_PERIOD },
    { KEYMAP_MOVE_LEFT, KEY_LBRACKET },
    { KEYMAP_MOVE_RIGHT, KEY_RBRACKET },
    { KEYMAP_MOVE_UP, KEY_EQUALS },
    { KEYMAP_MOVE_DOWN, KEY_MINUS },
    { KEYMAP_ARROW, KEY_K },
    { KEYMAP_BUY_ARMOUR, KEY_8 },
    { KEYMAP_BUY_POWER, KEY_9 },
    { KEYMAP_BUY_OFFENSE, KEY_0 },
};

static const tHalf_key* Half(int pKeys, int* pCount) {

    *pCount = pKeys == eKeys_left ? COUNT_OF(gLeft_keys) : COUNT_OF(gRight_keys);
    return pKeys == eKeys_left ? gLeft_keys : gRight_keys;
}

// The keys that belong to the game, not to a player: the menu and F1 to F12. They work on every keyboard, for seat 0.
static int SystemKey(int pKey) {

    return pKey == KEY_ESCAPE || (pKey >= KEY_F1 && pKey <= KEY_F12);
}

static int InHalf(int pKeys, int pKey) {
    const tHalf_key* half;
    int i, n;

    half = Half(pKeys, &n);
    for (i = 0; i < n; i++) {
        if (half[i].key == pKey) {
            return 1;
        }
    }
    return 0;
}

// Each player has only their own device
static int Separate(void) {

    return gSeat_count > 1 && gProgram_state.racing && !gInterface_within_race_mode && !gAction_replay_mode;
}

// Alone, or with others who have no device yet (nobody was asked, see --local-players): seat 0 has all keyboards and the first controller
static int LikeOnePlayer(void) {
    int i;

    if (gSeat_count == 1) {
        return 1;
    }
    for (i = 0; i < gSeat_count; i++) {
        if (gSeat_input[i].device != 0) {
            return 0;
        }
    }
    return Separate() && gSeat_active == 0;
}

int SeatInput_Owner(int pDevice, int pKeys) {
    int i;

    for (i = 0; i < gSeat_count; i++) {
        if (pDevice != 0 && gSeat_input[i].device == pDevice
            && (pKeys == eKeys_all || gSeat_input[i].keys == eKeys_all || gSeat_input[i].keys == pKeys)) {
            return i;
        }
    }
    return -1;
}

int SeatInput_Give(int pSeat, int pDevice, int pKeys) {
    const tDevice* d = Devices_Get(pDevice);
    tSeat_input before;

    if (pSeat < 0 || pSeat >= gSeat_count || d == NULL || !d->connected || pKeys < eKeys_all || pKeys > eKeys_right
        || (d->kind == eDevice_gamepad && pKeys != eKeys_all)) {
        return 0;
    }
    before = gSeat_input[pSeat];
    SeatInput_Release(pSeat);
    if (SeatInput_Owner(pDevice, pKeys) >= 0) {
        gSeat_input[pSeat] = before;
        return 0;
    }
    gSeat_input[pSeat].device = pDevice;
    gSeat_input[pSeat].keys = pKeys;
    LOG_INFO("player %d uses %s%s", pSeat + 1, d->name, pKeys == eKeys_left ? " (left half)" : pKeys == eKeys_right ? " (right half)"
                                                                                                                    : "");
    return 1;
}

void SeatInput_Release(int pSeat) {

    if (pSeat >= 0 && pSeat < MAX_SEATS) {
        gSeat_input[pSeat].device = 0;
        gSeat_input[pSeat].keys = eKeys_all;
    }
}

int SeatInput_Device(int pSeat, int* pKeys) {

    if (pSeat < 0 || pSeat >= gSeat_count) {
        return 0;
    }
    if (pKeys != NULL) {
        *pKeys = gSeat_input[pSeat].keys;
    }
    return gSeat_input[pSeat].device;
}

int SeatInput_MethodName(int pSeat, char* pName, size_t pSize) {
    int keys;
    int device = SeatInput_Device(pSeat, &keys);
    const tDevice* d = Devices_Get(device);
    char number[12] = "";

    pName[0] = '\0';
    if (gSeat_count == 1 || device == 0) {
        return 1;
    }
    if (d == NULL || !d->connected) {
        return 0;
    }
    if (d->number > 1) {
        snprintf(number, sizeof(number), "%d", d->number);
    }
    snprintf(pName, pSize, "%s%s%s", d->kind == eDevice_gamepad ? "controller" : "keyboard", number,
        keys == eKeys_left ? "_left" : keys == eKeys_right ? "_right"
                                                           : "");
    return 1;
}

int SeatInput_Lost(void) {
    const tDevice* d;
    int i;

    for (i = 0; i < gSeat_count && gSeat_count > 1; i++) {
        d = Devices_Get(gSeat_input[i].device);
        if (gSeat_input[i].device != 0 && (d == NULL || !d->connected)) {
            return i;
        }
    }
    return -1;
}

int SeatInput_Rejoin(void) {
    int seat = SeatInput_Lost();
    int device, keys;

    // look at the devices also when nobody waits: a button that was held before does not count later
    if (!SeatInput_Pressed(&device, &keys) || seat < 0) {
        return -1;
    }
    return SeatInput_Give(seat, device, eKeys_all) || SeatInput_Give(seat, device, keys) ? seat : -1;
}

static int BitsDown(const tU32* pBits, const tU8* pScan_codes) {
    int a = pScan_codes[0], b = pScan_codes[1];

    return ((pBits[a >> 5] >> (a & 31)) | (pBits[b >> 5] >> (b & 31))) & 1;
}

int SeatInput_Pressed(int* pDevice, int* pKeys) {
    extern tU8 gScan_code[123][2];
    const tDevice* d;
    tHarness_gamepad pad;
    tU32 bits[8];
    unsigned int buttons;
    int i, k, slot, new_one, found = 0;

    for (i = 0; i < Devices_Count(); i++) {
        d = Devices_At(i);
        if (!d->connected) {
            continue;
        }
        slot = -1;
        for (k = 0; k < DEVICES_MAX && slot < 0; k++) {
            if (gSeen[k].id == d->id) {
                slot = k;
            }
        }
        new_one = slot < 0;
        for (k = 0; k < DEVICES_MAX && slot < 0; k++) {
            const tDevice* old = Devices_Get(gSeen[k].id);
            if (old == NULL || !old->connected) {
                slot = k;
            }
        }
        if (slot < 0) {
            continue;
        }
        if (new_one && d->by_key) {
            memset(&gSeen[slot], 0, sizeof(gSeen[slot]));
            new_one = 0;
        }
        gSeen[slot].id = d->id;
        if (d->kind == eDevice_gamepad) {
            buttons = 0;
            if (Devices_ReadGamepad(d->id, &pad)) {
                buttons = pad.buttons | (pad.left_trigger > 0.5f ? 1u << 30 : 0) | (pad.right_trigger > 0.5f ? 1u << 31 : 0);
            }
            if (!new_one && !found && (buttons & ~gSeen[slot].buttons)) {
                found = 1;
                *pDevice = d->id;
                *pKeys = eKeys_all;
            }
            gSeen[slot].buttons = buttons;
        } else {
            Devices_ReadKeyboard(d->id, bits);
            for (k = 0; k < COUNT_OF(gScan_code) && !new_one && !found; k++) {
                if (!SystemKey(k) && BitsDown(bits, gScan_code[k]) && !BitsDown(gSeen[slot].bits, gScan_code[k])) {
                    found = 1;
                    *pDevice = d->id;
                    // "any shift" comes before "left shift" in the list
                    *pKeys = k <= KEY_CTRL_ANY_2 ? (BitsDown(bits, gScan_code[KEY_LSHIFT]) || BitsDown(bits, gScan_code[KEY_LCTRL]) ? eKeys_left : eKeys_right)
                        : InHalf(eKeys_left, k)  ? eKeys_left
                        : InHalf(eKeys_right, k) ? eKeys_right
                                                 : eKeys_all;
                }
            }
            memcpy(gSeen[slot].bits, bits, sizeof(bits));
        }
    }
    return found;
}

static float Farther(float a, float b) {

    return (a < 0.0f ? -a : a) >= (b < 0.0f ? -b : b) ? a : b;
}

void SeatInput_MenuDevice(int pDevice) {
    const tDevice* d = Devices_Get(pDevice);

    gMenu_device = d != NULL && d->kind == eDevice_gamepad ? pDevice : 0;
}

unsigned SeatInput_MenuButtons(int pDevice, int pKeys) {
    extern tU8 gScan_code[123][2];
    static const struct {
        int key;
        int half;
        unsigned button;
    } keys[] = {
        { KEY_W, eKeys_left, eMenu_up },
        { KEY_S, eKeys_left, eMenu_down },
        { KEY_A, eKeys_left, eMenu_left },
        { KEY_D, eKeys_left, eMenu_right },
        { KEY_SPACE, eKeys_left, eMenu_ok },
        { KEY_Q, eKeys_left, eMenu_back },
        { KEY_TAB, eKeys_left, eMenu_other },
        { KEY_ESCAPE, eKeys_left, eMenu_escape },
        { KEY_UP, eKeys_right, eMenu_up },
        { KEY_DOWN, eKeys_right, eMenu_down },
        { KEY_LEFT, eKeys_right, eMenu_left },
        { KEY_RIGHT, eKeys_right, eMenu_right },
        { KEY_RETURN, eKeys_right, eMenu_ok },
        { KEY_KP_ENTER, eKeys_right, eMenu_ok },
        { KEY_BACKSPACE, eKeys_right, eMenu_back },
    };
    const tDevice* d = Devices_Get(pDevice);
    tHarness_gamepad pad;
    tU32 bits[8];
    unsigned down = 0;
    int i;

    if (d == NULL || !d->connected) {
        return 0;
    }
    if (d->kind == eDevice_gamepad) {
        if (!Devices_ReadGamepad(pDevice, &pad)) {
            return 0;
        }
        down |= (pad.buttons & eGamepad_dpad_up) || pad.left_y < -0.6f ? eMenu_up : 0;
        down |= (pad.buttons & eGamepad_dpad_down) || pad.left_y > 0.6f ? eMenu_down : 0;
        down |= (pad.buttons & eGamepad_dpad_left) || pad.left_x < -0.6f ? eMenu_left : 0;
        down |= (pad.buttons & eGamepad_dpad_right) || pad.left_x > 0.6f ? eMenu_right : 0;
        down |= pad.buttons & (eGamepad_a | eGamepad_start) ? eMenu_ok : 0;
        down |= pad.buttons & eGamepad_b ? eMenu_back : 0;
        down |= pad.buttons & eGamepad_x ? eMenu_other : 0;
        down |= pad.buttons & eGamepad_start ? eMenu_start : 0;
        return down;
    }
    Devices_ReadKeyboard(pDevice, bits);
    for (i = 0; i < COUNT_OF(keys); i++) {
        if ((pKeys == eKeys_all || keys[i].half == pKeys) && BitsDown(bits, gScan_code[keys[i].key])) {
            down |= keys[i].button;
        }
    }
    return down;
}

int SeatInput_ReadPad(tHarness_gamepad* pPad) {
    const tDevice* d;
    tHarness_gamepad pad;
    int i, found = 0;

    if (gMenu_device != 0 && !Separate()) {
        return Devices_ReadGamepad(gMenu_device, pPad);
    }
    if (LikeOnePlayer()) {
        return Devices_ReadGamepad(Devices_FirstGamepad(), pPad);
    }
    if (Separate()) {
        return Devices_ReadGamepad(gSeat_input[gSeat_active].device, pPad);
    }
    memset(pPad, 0, sizeof(*pPad));
    for (i = 0; i < Devices_Count(); i++) {
        d = Devices_At(i);
        if (d->kind == eDevice_gamepad && Devices_ReadGamepad(d->id, &pad)) {
            found = 1;
            pPad->buttons |= pad.buttons;
            pPad->left_x = Farther(pPad->left_x, pad.left_x);
            pPad->left_y = Farther(pPad->left_y, pad.left_y);
            pPad->right_x = Farther(pPad->right_x, pad.right_x);
            pPad->right_y = Farther(pPad->right_y, pad.right_y);
            pPad->left_trigger = Farther(pPad->left_trigger, pad.left_trigger);
            pPad->right_trigger = Farther(pPad->right_trigger, pad.right_trigger);
        }
    }
    return found;
}

void SeatInput_BeginKeys(const tU32* pOne_player) {
    const tDevice* d;
    tU32 bits[8];
    int i, k;

    gKeys_one_player = pOne_player;
    if (LikeOnePlayer()) {
        return;
    }
    memset(gKeys_any, 0, sizeof(gKeys_any));
    memset(gKeys_own, 0, sizeof(gKeys_own));
    for (i = 0; i < Devices_Count(); i++) {
        d = Devices_At(i);
        if (d->kind != eDevice_keyboard || !Devices_ReadKeyboard(d->id, bits)) {
            continue;
        }
        for (k = 0; k < 8; k++) {
            gKeys_any[k] |= bits[k];
        }
        if (d->id == gSeat_input[gSeat_active].device) {
            memcpy(gKeys_own, bits, sizeof(bits));
        }
    }
}

int SeatInput_KeyDown(int pKey, const tU8* pScan_codes) {
    int keys;

    if (LikeOnePlayer()) {
        return BitsDown(gKeys_one_player, pScan_codes);
    }
    if (!Separate()) {
        return BitsDown(gKeys_any, pScan_codes);
    }
    if (SystemKey(pKey)) {
        return gSeat_active == 0 && BitsDown(gKeys_any, pScan_codes);
    }
    keys = gSeat_input[gSeat_active].keys;
    return BitsDown(gKeys_own, pScan_codes) && (keys == eKeys_all || InHalf(keys, pKey));
}

int SeatInput_HasHalf(void) {

    return !LikeOnePlayer() && gSeat_input[gSeat_active].keys != eKeys_all;
}

int SeatInput_GameKeyDown(int pKey) {
    extern tU8 gScan_code[123][2];
    int i;

    for (i = 0; i < gSeat_count; i++) {
        if (gSeat_input[i].device != 0 && gSeat_input[i].keys != eKeys_all) {
            return 0;
        }
    }
    return BitsDown(LikeOnePlayer() ? gKeys_one_player : gKeys_any, gScan_code[pKey]);
}

int SeatInput_KeyFor(int pAction) {
    const tHalf_key* half;
    int i, n;

    if (LikeOnePlayer() || gSeat_input[gSeat_active].keys == eKeys_all || !Separate() || SystemKey(gKey_mapping[pAction])) {
        return gKey_mapping[pAction];
    }
    half = Half(gSeat_input[gSeat_active].keys, &n);
    for (i = 0; i < n; i++) {
        if (half[i].action == pAction) {
            return half[i].key;
        }
    }
    return KEY_NONE;
}

// The controller of the player in this car, 0 = nobody here, or they use the keyboard
static int PadOfCar(const void* pCar, int* pSeat) {

    *pSeat = Seat_OfCar(pCar);
    if (*pSeat < 0 || !SEAT_VALUE(int, *pSeat, gGamepad_connected)) {
        return 0;
    }
    return LikeOnePlayer() && *pSeat == 0 ? Devices_FirstGamepad() : gSeat_input[*pSeat].device;
}

void SeatInput_VibrateCrash(const void* pCar, double pMph) {
    int seat;
    int pad = PadOfCar(pCar, &seat);

    if (pad != 0) {
        Vibrate_Crash(seat, pad, pMph);
    }
}

void SeatInput_VibratePedestrian(const void* pCar) {
    int seat;
    int pad = PadOfCar(pCar, &seat);

    if (pad != 0) {
        Vibrate_Pedestrian(seat, pad);
    }
}

#endif
