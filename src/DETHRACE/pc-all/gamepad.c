// dethrace-wide: the controller: its sticks, triggers and buttons become the keys and the steering of the game

#include "gamepad.h"
#include "devroster.h"
#include "drivelog.h"
#include "globvars.h"
#include "globvrkm.h"
#include "harness/camstick.h"
#include "harness/camtune.h"
#include "harness/wide_tuning.h"
#include "input.h"
#include "netchat.h"
#include "replay.h"
#include "seatinput.h"
#include <errno.h>
#include <sys/stat.h>

#ifdef DETHRACE_FIX_BUGS

// Added by dethrace-wide: game controller, used like in GTA. Sticks and triggers are turned
// into the game's own key actions, so it follows the player's key mapping and works in menus too.
static void PressAction(int* pKeys, int pMark, int pKeymap_index) {
    int key = gKey_mapping[pKeymap_index];
    if (key >= 0 && key < 115) {
        pKeys[key] = pMark;
    }
}

static void PressKey(int* pKeys, int pMark, int pKey) {
    pKeys[pKey] = pMark;
}

// Dead zone: ignore small movements, then spread the rest over 0..1 so the control stays smooth
static float PadDeadZone(float v, float dead) {
    float a = v < 0.0f ? -v : v;
    if (a <= dead) {
        return 0.0f;
    }
    a = (a - dead) / (1.0f - dead);
    if (a > 1.0f) {
        a = 1.0f;
    }
    return v < 0.0f ? -a : a;
}

void PollGamepad(int* pKeys, int pMark) {
    tHarness_gamepad pad;
    unsigned int b;
    const float stick = 0.35f;
    const float trigger = 0.2f;

    // The controller only acts while it is the device the player last used. Touching a stick, trigger or button
    // makes it the active device; pressing a key hands control back to the keyboard, with all the original
    // keyboard rules, even if the controller stays connected. gGamepad_connected means "the controller is active".
    SEAT_VAR static unsigned int prev_buttons;
    SEAT_VAR static float prev_axis[6];
    SEAT_VAR static tU32 prev_keys;
    SEAT_VAR static int pad_active;
    SEAT_VAR static int go_ahead_ready;
    SEAT_VAR static int repair_ready;
    float axis[6];
    int pad_moved = 0;
    int key_pressed;

    int wheel; // the developer wheel is on this player's screen

    DevRosterClose();
    gGamepad_connected = 0;
    gGamepad_camera_tilt = 0.0f;
    gGamepad_steer = 0.0f;
    gGamepad_acc = 0.0f;
    gGamepad_dec = 0.0f;
    gGamepad_raw_rt = 0.0f;
    gGamepad_raw_lt = 0.0f;
    gGamepad_camera_yaw = 0.0f;
    gGamepad_look_back = 0;
    gGamepad_go_ahead = 0;
    key_pressed = gKeys_pressed != 0 && (tU32)gKeys_pressed != prev_keys;
    prev_keys = (tU32)gKeys_pressed;
    if (!SeatInput_ReadPad(&pad)) {
        if (gProgram_state.racing) {
            Chat_Close();
        }
        pad_active = 0;
        if (gSeat_active == 0) {
            DriveLog_Pad(NULL);
        }
        return;
    }
    if (gSeat_active == 0) {
        DriveLog_Pad(&pad);
    }
    gGamepad_raw_rt = pad.right_trigger;
    gGamepad_raw_lt = pad.left_trigger;
    axis[0] = pad.left_x;
    axis[1] = pad.left_y;
    axis[2] = pad.right_x;
    axis[3] = pad.right_y;
    axis[4] = pad.left_trigger;
    axis[5] = pad.right_trigger;
    if (pad.buttons & ~prev_buttons) {
        pad_moved = 1;
    }
    for (int i = 0; i < 6; i++) {
        float d = axis[i] - prev_axis[i];
        float a = axis[i] < 0.0f ? -axis[i] : axis[i];
        if ((d > WIDE_PAD_ACTIVE_AXIS_DELTA || d < -WIDE_PAD_ACTIVE_AXIS_DELTA) && a > WIDE_PAD_ACTIVE_AXIS_MIN) {
            pad_moved = 1;
        }
        prev_axis[i] = axis[i];
    }
    prev_buttons = pad.buttons;
    if (key_pressed) {
        pad_active = 0;
    } else if (pad_moved) {
        pad_active = 1;
    }
    // A skips the bonus count after the race. It is also the handbrake and the menus' "OK", so an A that is still held
    // from before does not count: it must be let go first.
    if (!gRace_finished || !gProgram_state.racing || gInterface_within_race_mode || gAction_replay_mode) {
        go_ahead_ready = 0;
    } else if (!(pad.buttons & eGamepad_a)) {
        go_ahead_ready = 1;
    }
    // B repairs the car, which costs credits. In the menus it is "back": a B that is still held from there does not count.
    if (!gProgram_state.racing || gInterface_within_race_mode || gAction_replay_mode) {
        repair_ready = 0;
    } else if (!(pad.buttons & eGamepad_b)) {
        repair_ready = 1;
    }
    if (!pad_active) {
        if (gProgram_state.racing) {
            Chat_Close();
        }
        return;
    }
    gGamepad_connected = 1;
    b = pad.buttons;
    if (gProgram_state.racing && !gInterface_within_race_mode) {
        if (gAction_replay_mode) {
            if (b & eGamepad_a) {
                PressKey(pKeys, pMark, KEY_SPACE); // stop, go on
            } else if (b & eGamepad_x) {
                PressKey(pKeys, pMark, KEY_KP_MULTIPLY); // the next kind of camera
            } else if (b & eGamepad_y) {
                PressKey(pKeys, pMark, KEY_RETURN); // the next player
            } else if (b & (eGamepad_b | eGamepad_start)) {
                PressAction(pKeys, pMark, KEYMAP_ESCAPE);
            } else if (b & eGamepad_left_shoulder) {
                PressKey(pKeys, pMark, KEY_HOME);
            } else if (b & eGamepad_right_shoulder) {
                PressKey(pKeys, pMark, KEY_END);
            } else if (pad.left_trigger > 0.3f) {
                PressKey(pKeys, pMark, KEY_PAGEUP); // back, forward
            } else if (pad.right_trigger > 0.3f) {
                PressKey(pKeys, pMark, KEY_PAGEDOWN);
            }
            CamStick_Filter(pad.right_x, pad.right_y, &gGamepad_camera_yaw, &gGamepad_camera_tilt);
            return;
        }
        // Holding LB opens the developer roster (devroster.c). While it is open, LB, A and the right stick belong to it.
        DevRosterInput((b & eGamepad_left_shoulder) != 0, (b & eGamepad_right_shoulder) != 0, pad.right_x, pad.right_y);
        wheel = gDev_roster_seat == gSeat_active && gDev_roster_open;
        // Holding RB opens the list of messages (netchat.c)
        wheel |= Chat_Input((b & eGamepad_right_shoulder) && !(b & eGamepad_left_shoulder), pad.right_y, (b & eGamepad_dpad_up) != 0, (b & eGamepad_dpad_down) != 0);
        // The left stick, triggers and right stick are analog (see PollCarControls and PollCameraControls)
        gGamepad_steer = PadDeadZone(pad.left_x, WIDE_PAD_DEADZONE_STEER);
        gGamepad_acc = PadDeadZone(pad.right_trigger, WIDE_PAD_DEADZONE_TRIGGER);
        gGamepad_dec = PadDeadZone(pad.left_trigger, WIDE_PAD_DEADZONE_TRIGGER);
        if (wheel) {
            go_ahead_ready = 0;
        }
        gGamepad_go_ahead = (b & eGamepad_a) && go_ahead_ready;
        if ((b & eGamepad_a) && !wheel) {
            PressAction(pKeys, pMark, 53); // handbrake
        }
        if (b & eGamepad_left_stick) {
            PressAction(pKeys, pMark, 58); // horn
        }
        gGamepad_look_back = (b & eGamepad_right_stick) && !wheel && !gAction_replay_mode && !gMap_mode;
        if ((b & eGamepad_x) && !gGamepad_look_back) {
            PressAction(pKeys, pMark, KEYMAP_COCKPIT); // outside / cockpit view
        }
        if ((b & eGamepad_b) && repair_ready) {
            PressAction(pKeys, pMark, KEYMAP_REPAIR); // held = repairs while held, two quick presses = repairs everything
        }
        if (b & eGamepad_y) {
            PressAction(pKeys, pMark, Replay_AfterRace() ? KEYMAP_REPLAYMODE : KEYMAP_RECOVERY);
        }
        if (b & eGamepad_back) {
            PressAction(pKeys, pMark, KEYMAP_MAP);
        }
        if (b & eGamepad_start) {
            PressAction(pKeys, pMark, KEYMAP_ESCAPE); // menu, like Esc
        }
        if (!gProgram_state.cockpit_on && !wheel) {
            // outside view: the right stick swings the camera around the car (it eases back behind the car by itself)
            // D-pad up/down: camera closer to / further from the car
            if (b & eGamepad_dpad_up) {
                PressAction(pKeys, pMark, KEYMAP_MOVE_UP);
            }
            if (b & eGamepad_dpad_down) {
                PressAction(pKeys, pMark, KEYMAP_MOVE_DOWN);
            }
            if (gGamepad_look_back) {
                pad.right_x = pad.right_y = 0.0f; // pressing the stick always moves it a little: that is not a wish to turn the camera
            }
            CamStick_ApplyCommand(&pad.right_x, &pad.right_y); // the camera_stick tool of the MCP server, unless the player moves the stick
            CamStick_Filter(pad.right_x, pad.right_y, &gGamepad_camera_yaw, &gGamepad_camera_tilt);
        }
        // LB opens the developer roster now, so only the right stick looks left
        if (gProgram_state.cockpit_on && !wheel && pad.right_x < -gCamTune.stick_cockpit_look_at) {
            PressAction(pKeys, pMark, KEYMAP_LOOK_LEFT);
        }
        if (gProgram_state.cockpit_on && !wheel && pad.right_x > gCamTune.stick_cockpit_look_at) {
            PressAction(pKeys, pMark, KEYMAP_LOOK_RIGHT);
        }
    } else {
        // One direction at a time. Pushing the stick diagonally would press two arrow keys at once, and the
        // menus then repeat far too fast.
        {
            int up = (b & eGamepad_dpad_up) != 0, down = (b & eGamepad_dpad_down) != 0;
            int left = (b & eGamepad_dpad_left) != 0, right = (b & eGamepad_dpad_right) != 0;
            float ax = pad.left_x < 0.0f ? -pad.left_x : pad.left_x;
            float ay = pad.left_y < 0.0f ? -pad.left_y : pad.left_y;
            if (!(up || down || left || right)) {
                if (ax >= ay) {
                    left = pad.left_x < -stick;
                    right = pad.left_x > stick;
                } else {
                    up = pad.left_y < -stick;
                    down = pad.left_y > stick;
                }
            }
            if (up) {
                PressKey(pKeys, pMark, KEY_UP);
            } else if (down) {
                PressKey(pKeys, pMark, KEY_DOWN);
            } else if (left) {
                PressKey(pKeys, pMark, KEY_LEFT);
            } else if (right) {
                PressKey(pKeys, pMark, KEY_RIGHT);
            }
        }
        if (b & eGamepad_a) {
            PressKey(pKeys, pMark, KEY_RETURN);
        }
        if ((b & eGamepad_b) || (b & eGamepad_start)) {
            PressKey(pKeys, pMark, KEY_ESCAPE);
        }
    }
}

#endif
