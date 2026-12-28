// dethrace-wide: does every player get their own device, and only that? With made-up keyboards and controllers, so every system can check it
// (part of DETHRACE_SEAT_TEST=1).

#include "cameracontrols.h"
#include "controls.h"
#include "globvars.h"
#include "globvrkm.h"
#include "harness/devices.h"
#include "harness/hooks.h"
#include "harness/keyboards.h"
#include "input.h"
#include "pd/sys.h"
#include "seat.h"
#include "seatinput.h"
#include <stdio.h>
#include <string.h>

#ifdef DETHRACE_FIX_BUGS

extern tU8 gScan_code[123][2];
extern void KeyboardHandler(void);
extern void KeyBegin(void);

typedef struct {
    tHarness_gamepad pad;
    tU32 keys[8];
    int there;
    float shaken;
} tMade_up;

static tMade_up gMade_up[8];
static tU32 gTicks;
static int gInput_failed;

static void Expect(int pOk, const char* pWhat) {
    if (!pOk) {
        gInput_failed = 1;
        printf("seat test: FAIL: input: %s\n", pWhat);
    }
}

static void NoMessages(void) {
}

static void NoHandler(void (*pHandler)(void)) {
}

static tU32 Ticks(void) {
    return gTicks;
}

static int ReadPad(void* pHandle, tHarness_gamepad* pState) {
    tMade_up* m = pHandle;

    *pState = m->pad;
    return m->there;
}

static void Shake(void* pHandle, float pLow, float pHigh, unsigned int pMs) {
    ((tMade_up*)pHandle)->shaken += pLow + pHigh;
}

static void ReadKeys(void* pHandle, br_uint_32* pBuffer) {
    memcpy(pBuffer, ((tMade_up*)pHandle)->keys, 32);
}

static void ReadAllKeys(br_uint_32* pBuffer) {
    int i, k;

    memset(pBuffer, 0, 32);
    for (i = 0; i < COUNT_OF(gMade_up); i++) {
        for (k = 0; k < 8; k++) {
            pBuffer[k] |= gMade_up[i].keys[k];
        }
    }
}

static int Plug(int pWhich, int pKind) {

    memset(&gMade_up[pWhich], 0, sizeof(tMade_up));
    gMade_up[pWhich].there = 1;
    return Devices_Plugged(pKind, &gMade_up[pWhich], "Made up");
}

static void Unplug(int pWhich, int pKind) {

    gMade_up[pWhich].there = 0;
    Devices_Unplugged(pKind, &gMade_up[pWhich]);
}

static void Key(int pWhich, int pKey, int pDown) {
    int code = gScan_code[pKey][0];

    if (pDown) {
        gMade_up[pWhich].keys[code >> 5] |= 1u << (code & 31);
    } else {
        gMade_up[pWhich].keys[code >> 5] &= ~(1u << (code & 31));
    }
}

static void PollAll(void) {
    int i;

    gTicks += 20;
    KeyboardHandler();
    for (i = 0; i < gSeat_count; i++) {
        Seat_Enter(i);
        CyclePollKeys();
        PollKeys();
        Seat_Leave();
    }
}

static int Down(int pSeat, int pAction) {
    int down;

    Seat_Enter(pSeat);
    down = KeyIsDown(pAction);
    Seat_Leave();
    return down;
}

static float Gas(int pSeat) {
    return SEAT_VALUE(float, pSeat, gGamepad_acc);
}

static void Start(int pSeats) {
    int i;

    Devices_Clear();
    memset(gMade_up, 0, sizeof(gMade_up));
    for (i = 0; i < MAX_SEATS; i++) {
        SeatInput_Release(i);
    }
    Expect(Seat_SetCount(1) && Seat_SetCount(pSeats), "seats");
}

static void FourControllers(void) {
    int i, id[4];

    Start(4);
    for (i = 0; i < 4; i++) {
        id[i] = Plug(i, eDevice_gamepad);
        Expect(SeatInput_Give(i, id[i], eKeys_all), "give a controller");
    }
    Expect(!SeatInput_Give(1, id[0], eKeys_all) && SeatInput_Device(1, NULL) == id[1], "a controller belongs to one player");
    Expect(!SeatInput_Give(0, id[0], eKeys_left), "a controller has no halves");
    PollAll();
    for (i = 0; i < 4; i++) {
        gMade_up[i].pad.right_trigger = 0.4f + 0.2f * i;
        gMade_up[i].pad.left_x = i & 1 ? 0.9f : -0.9f;
    }
    gMade_up[2].pad.buttons = eGamepad_a;
    PollAll();
    for (i = 0; i < 4; i++) {
        Expect(i == 0 || Gas(i) > Gas(i - 1) + 0.05f, "own trigger");
        Expect((SEAT_VALUE(float, i, gGamepad_steer) > 0.0f) == (i & 1), "own stick");
        Expect(Down(i, 53) == (i == 2), "own buttons");
    }
    SeatInput_VibrateCrash(&gSeat_cars[3], 60.0);
    Expect(gMade_up[3].shaken > 0.0f && gMade_up[0].shaken == 0.0f && gMade_up[1].shaken == 0.0f && gMade_up[2].shaken == 0.0f,
        "only the player who crashed feels it");
}

static void KeyboardAndThree(void) {
    int i, id[4];

    Start(4);
    id[0] = Plug(0, eDevice_keyboard);
    for (i = 1; i < 4; i++) {
        id[i] = Plug(i, eDevice_gamepad);
    }
    // the keyboard to the last player
    for (i = 0; i < 4; i++) {
        Expect(SeatInput_Give(3 - i, id[i], eKeys_all), "give");
    }
    PollAll();
    Key(0, gKey_mapping[48], 1);
    gMade_up[2].pad.right_trigger = 1.0f;
    PollAll();
    for (i = 0; i < 4; i++) {
        Expect(Down(i, 48) == (i == 3), "keyboard of one player");
        Expect((Gas(i) > 0.5f) == (i == 1), "controller of another");
    }
    gProgram_state.racing = 0;
    PollAll();
    Expect(Down(0, 48), "in the menus every keyboard works");
    gProgram_state.racing = 1;
}

static void TwoKeyboardsAndController(void) {
    int a, b, c;

    Start(3);
    a = Plug(0, eDevice_keyboard);
    b = Plug(1, eDevice_keyboard);
    c = Plug(2, eDevice_gamepad);
    Expect(SeatInput_Give(0, a, eKeys_all) && SeatInput_Give(1, b, eKeys_all) && SeatInput_Give(2, c, eKeys_all), "give");
    Key(1, gKey_mapping[46], 1);
    Key(0, gKey_mapping[47], 1);
    PollAll();
    Expect(Down(0, 47) && !Down(0, 46) && Down(1, 46) && !Down(1, 47) && !Down(2, 46) && !Down(2, 47), "two keyboards");
}

static void SharedKeyboard(void) {
    int id, device, keys;

    Start(2);
    id = Plug(0, eDevice_keyboard);
    Expect(SeatInput_Give(0, id, eKeys_right) && !SeatInput_Give(1, id, eKeys_right) && !SeatInput_Give(1, id, eKeys_all) && SeatInput_Give(1, id, eKeys_left),
        "one half each");
    SeatInput_Pressed(&device, &keys);
    Key(0, KEY_W, 1);
    Expect(SeatInput_Pressed(&device, &keys) && device == id && keys == eKeys_left, "left half was used");
    Expect(!SeatInput_Pressed(&device, &keys), "a held key counts once");
    Key(0, KEY_LEFT, 1);
    Expect(SeatInput_Pressed(&device, &keys) && keys == eKeys_right, "right half was used");
    PollAll();
    Expect(!Down(0, 48) && Down(1, 48) && Down(0, 46) && !Down(1, 46), "halves of a keyboard");
    Key(0, KEY_ESCAPE, 1);
    PollAll();
    Expect(Down(0, KEYMAP_ESCAPE) && !Down(1, KEYMAP_ESCAPE), "the menu key belongs to the game");
}

static void PulledOut(void) {
    int a, b, c;

    Start(2);
    a = Plug(0, eDevice_gamepad);
    b = Plug(1, eDevice_gamepad);
    SeatInput_Give(0, a, eKeys_all);
    SeatInput_Give(1, b, eKeys_all);
    PollAll();
    gMade_up[1].pad.right_trigger = 1.0f;
    PollAll();
    Expect(SeatInput_Lost() == -1 && Gas(1) > 0.5f, "both there");
    Unplug(1, eDevice_gamepad);
    PollAll();
    Expect(SeatInput_Lost() == 1 && Gas(1) == 0.0f, "pulled out: the car rolls on without input");
    Expect(SeatInput_Rejoin() == -1, "nobody pressed anything");
    gMade_up[0].pad.buttons = eGamepad_a;
    Expect(SeatInput_Rejoin() == -1 && SeatInput_Lost() == 1, "the other player's controller is not free");
    c = Plug(2, eDevice_gamepad);
    Expect(c != b && SeatInput_Rejoin() == -1, "a new controller waits for a button");
    gMade_up[2].pad.buttons = eGamepad_a;
    Expect(SeatInput_Rejoin() == 1 && SeatInput_Lost() == -1 && SeatInput_Device(1, NULL) == c, "a button brings the player back");
}

static int Plays(int pSeat, const char* pName) {
    char name[32];

    return SeatInput_MethodName(pSeat, name, sizeof(name)) && strcmp(name, pName) == 0;
}

// The camera distance is kept for what somebody plays with, whichever player they are
static void CameraDistance(void) {
    const char* path = "camera-test.ini"; // in the current folder
    float zoom = 0.0f;
    int a, b, k;

    Start(1);
    Plug(0, eDevice_gamepad);
    Expect(Plays(0, ""), "alone: no name");
    Start(3);
    a = Plug(0, eDevice_gamepad);
    b = Plug(1, eDevice_gamepad);
    k = Plug(2, eDevice_keyboard);
    SeatInput_Give(0, k, eKeys_all);
    SeatInput_Give(1, b, eKeys_all);
    SeatInput_Give(2, a, eKeys_all);
    Expect(Plays(0, "keyboard") && Plays(1, "controller2") && Plays(2, "controller"), "names of what they play with");
    SeatInput_Release(1);
    SeatInput_Give(0, a, eKeys_all);
    SeatInput_Release(2);
    SeatInput_Give(0, a, eKeys_all);
    SeatInput_Give(1, k, eKeys_right);
    SeatInput_Give(2, k, eKeys_left);
    Expect(Plays(0, "controller") && Plays(1, "keyboard_right") && Plays(2, "keyboard_left"), "the same names for other players");
    SeatInput_Give(1, b, eKeys_all);
    Unplug(0, eDevice_gamepad);
    Expect(!Plays(0, "controller") && Plays(1, "controller2"), "the second controller stays the second");
    a = Plug(0, eDevice_gamepad);
    SeatInput_Give(0, a, eKeys_all);
    Expect(Plays(0, "controller"), "the first one comes back as the first");

    remove(path);
    Expect(!CameraZoom_Read(path, "zoom", &zoom), "no file yet");
    CameraZoom_Write(path, "zoom", 0.5f);
    CameraZoom_Write(path, "controller", 1.5f);
    CameraZoom_Write(path, "controller2", 0.25f);
    CameraZoom_Write(path, "controller", 1.75f);
    Expect(CameraZoom_Read(path, "controller", &zoom) && zoom == 1.75f, "distance of the controller");
    Expect(CameraZoom_Read(path, "controller2", &zoom) && zoom == 0.25f, "distance of the second controller");
    Expect(CameraZoom_Read(path, "zoom", &zoom) && zoom == 0.5f, "distance of one player");
    Expect(!CameraZoom_Read(path, "keyboard", &zoom), "nothing for the keyboard");
    remove(path);
}

static void Menu(void) {
    int pad, id;

    Start(2);
    pad = Plug(0, eDevice_gamepad);
    id = Plug(1, eDevice_keyboard);
    Expect(SeatInput_MenuButtons(pad, eKeys_all) == 0 && SeatInput_MenuButtons(id, eKeys_all) == 0, "menu: nothing pressed");
    gMade_up[0].pad.buttons = eGamepad_a | eGamepad_dpad_left;
    Expect(SeatInput_MenuButtons(pad, eKeys_all) == (eMenu_ok | eMenu_left), "menu: A and left");
    gMade_up[0].pad.buttons = eGamepad_b;
    gMade_up[0].pad.left_y = 1.0f;
    Expect(SeatInput_MenuButtons(pad, eKeys_all) == (eMenu_back | eMenu_down), "menu: B and the stick down");
    Key(1, KEY_SPACE, 1);
    Key(1, KEY_LEFT, 1);
    Expect(SeatInput_MenuButtons(id, eKeys_left) == eMenu_ok && SeatInput_MenuButtons(id, eKeys_right) == eMenu_left, "menu: each half has its own keys");
    Expect(SeatInput_MenuButtons(id, eKeys_all) == (eMenu_ok | eMenu_left), "menu: the whole keyboard");
    Unplug(0, eDevice_gamepad);
    Expect(SeatInput_MenuButtons(pad, eKeys_all) == 0, "menu: a controller that is gone presses nothing");
}

static int YesSeparate(void) {
    return 1;
}

// What the system tells about each keyboard, see harness/keyboards.h
static void SeparateKeyboards(void) {
    int up = gScan_code[gKey_mapping[48]][0];
    int one, two; // only their addresses count
    int device, keys, a, b;

    Start(2);
    gHarness_platform.SeparateKeyboards = NULL;
    Devices_Plugged(eDevice_keyboard, NULL, "Keyboard");
    Expect(!Keyboards_Separate() && Devices_At(0)->connected, "one keyboard, if the system does not tell them apart");
    gHarness_platform.SeparateKeyboards = YesSeparate;
    Expect(Keyboards_Separate() && !Devices_At(0)->connected, "each keyboard for itself");
    Expect(!SeatInput_Pressed(&device, &keys) && Devices_Count() == 1, "a keyboard is there from its first key on");
    Keyboards_Key(&one, up, 1);
    Expect(SeatInput_Pressed(&a, &keys), "the first key counts");
    Keyboards_Key(&two, up, 1);
    Expect(SeatInput_Pressed(&b, &keys) && a != b, "also on the second keyboard");
    Expect(!SeatInput_Pressed(&device, &keys), "and only once");
    Expect(SeatInput_Give(0, a, eKeys_all) && SeatInput_Give(1, b, eKeys_all), "give");
    PollAll();
    Expect(Down(0, 48) && Down(1, 48), "both hold the same key");
    Keyboards_Key(&one, up, 0);
    PollAll();
    Expect(!Down(0, 48) && Down(1, 48), "one lets go");
    Keyboards_Key(&two, up, 0);
    PollAll();
    Expect(!Down(0, 48) && !Down(1, 48), "the other lets go");
    Keyboards_Key(&two, up, 1);
    Keyboards_AllUp();
    PollAll();
    Expect(!Down(1, 48), "another window in front: nothing is held");
    Keyboards_Key(&two, up, 1);
    Keyboards_Unplugged(&two);
    PollAll();
    Expect(!Down(1, 48) && SeatInput_Lost() == 1 && SeatInput_Rejoin() == -1, "a keyboard is pulled out");
    Keyboards_Key(&two, up, 1);
    Expect(SeatInput_Rejoin() == 1, "and comes back with its first key");
}

static void OnePlayer(void) {

    Start(1);
    Plug(0, eDevice_keyboard);
    Plug(1, eDevice_keyboard);
    Plug(2, eDevice_gamepad);
    Plug(3, eDevice_gamepad);
    PollAll();
    Key(1, gKey_mapping[48], 1);
    PollAll();
    Expect(Down(0, 48), "one player: any keyboard");
    gMade_up[2].pad.right_trigger = 1.0f;
    PollAll();
    Expect(Gas(0) > 0.5f, "one player: the first controller, without giving it");
    gMade_up[3].pad.left_x = 1.0f;
    PollAll();
    Expect(gGamepad_steer == 0.0f, "one player: not the second controller");
    Unplug(2, eDevice_gamepad);
    PollAll();
    gMade_up[3].pad.left_x = -1.0f;
    PollAll();
    Expect(gGamepad_steer < 0.0f, "one player: the next controller takes over");
    Expect(SeatInput_Lost() == -1, "one player: nothing to pause for");
}

int SeatInput_Test(void) {
    static const int actions[] = { 0, 46, 47, 48, 49, 53 };
    static const int keys[] = { KEY_ESCAPE, KEY_KP_4, KEY_KP_6, KEY_KP_8, KEY_KP_2, KEY_SPACE };
    tHarness_platform before = gHarness_platform;
    int i;

    gInput_failed = 0;
    gHarness_platform.ProcessWindowMessages = NoMessages;
    gHarness_platform.SetKeyHandler = NoHandler;
    gHarness_platform.GetTicks = Ticks;
    gHarness_platform.GetKeyboardState = ReadAllKeys;
    gHarness_platform.ReadKeyboard = ReadKeys;
    gHarness_platform.ReadGamepad = ReadPad;
    gHarness_platform.VibrateGamepad = Shake;
    KeyBegin();
    for (i = 0; i < COUNT_OF(actions); i++) {
        gKey_mapping[actions[i]] = keys[i];
    }
    gProgram_state.racing = 1;
    FourControllers();
    KeyboardAndThree();
    TwoKeyboardsAndController();
    SharedKeyboard();
    PulledOut();
    CameraDistance();
    Menu();
    OnePlayer();
    SeparateKeyboards(); // the last one: it stays so
    Start(1);
    gProgram_state.racing = 0;
    gHarness_platform = before;
    return !gInput_failed;
}

#endif
