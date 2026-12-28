// dethrace-wide: a screen for typing. A keyboard types; a controller chooses from letters on the screen

#include "flicplay.h"
#include "globvars.h"
#include "graphics.h"
#include "joinparts.h"
#include "pd/sys.h"
#include "seatinput.h"
#include "sound.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#ifdef DETHRACE_FIX_BUGS

// What can be typed into a line: capitals only, and in an address only what one can have
static int AllowedIn(int pAddress, int pChar) {

    return pAddress ? isalnum(pChar) || pChar == '.' || pChar == ':' || pChar == '-' : pChar > ' ' && pChar <= '~';
}

void Join_CleanLine(char* pText, int pAddress) {
    const char* from = pAddress && strstr(pText, "://") != NULL ? strstr(pText, "://") + 3 : pText;
    char* to = pText;

    while (*from == ' ' || *from == '\t' || *from == '\r' || *from == '\n') {
        from++;
    }
    for (; *from != '\0' && AllowedIn(pAddress, (unsigned char)*from); from++) { // the first word
        *to++ = (char)toupper((unsigned char)*from);
    }
    *to = '\0';
}

#define GRID_COLUMNS 13
#define GRID_ROWS 3
#define GRID_LEFT 45
#define GRID_TOP 93
#define GRID_WIDTH 18
#define GRID_HEIGHT 14
#define KEY_COUNT 123

enum {
    eButton_delete,
    eButton_paste,
    eButton_other,
    eButton_done
};

static const char gGrid[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.:-";

static void AddTo(tLine* pLine, int pChar) {
    size_t n = strlen(pLine->text);

    pChar = toupper(pChar);
    if (AllowedIn(pLine->address, pChar) && (int)n < pLine->size - 1) {
        pLine->text[n] = (char)pChar;
        pLine->text[n + 1] = '\0';
        DRS3StartSound(gEffects_outlet, 3000);
    } else {
        DRS3StartSound(gEffects_outlet, 3100);
    }
}

static void DeleteFrom(tLine* pLine) {
    size_t n = strlen(pLine->text);

    if (n > 0) {
        pLine->text[n - 1] = '\0';
        DRS3StartSound(gEffects_outlet, 3000);
    }
}

// Takes the place of what is there
static void PasteInto(tLine* pLine) {
    char text[256];

    if (gHarness_platform.GetClipboard == NULL || !gHarness_platform.GetClipboard(text, sizeof(text))) {
        DRS3StartSound(gEffects_outlet, 3100);
        return;
    }
    Join_CleanLine(text, pLine->address);
    if (text[0] != '\0') {
        snprintf(pLine->text, pLine->size, "%s", text);
        DRS3StartSound(gEffects_outlet, 3000);
    }
}

static int KeyChar(int pKey, int pShift, int pAddress) {
    extern int gASCII_table[128];
    extern int gASCII_shift_table[128];

    if (pKey >= KEY_KP_0 && pKey <= KEY_KP_9) {
        return '0' + pKey - KEY_KP_0;
    }
    if (pKey == KEY_KP_PERIOD) {
        return '.';
    }
    if (pAddress) { // the game knows the American keyboard. These keys mean nothing in an address there, but something on others
        switch (pKey) {
        case KEY_GRAVE:
            return '0';
        case KEY_SEMICOLON:
            return ':';
        case KEY_COMMA:
            return pShift ? ':' : '.';
        case KEY_PERIOD:
            return pShift ? ':' : '.';
        case KEY_SLASH:
            return '-';
        }
    }
    return pShift ? gASCII_shift_table[pKey] : gASCII_table[pKey];
}

// The key that was pressed in this frame, or is held long enough to repeat; -1 = none. A controller is no keyboard here, as it is in the original's menus
static int TypedKey(int* pShift) {
    extern tU8 gScan_code[123][2];
    static tU8 before[KEY_COUNT];
    static int held;
    static tU32 repeat;
    const tDevice* d;
    tU32 bits[8], all[8];
    int i, k, down;
    int pressed = -1;

    memset(all, 0, sizeof(all));
    for (i = 0; i < Devices_Count(); i++) {
        d = Devices_At(i);
        if (d->kind == eDevice_keyboard && d->connected) {
            Devices_ReadKeyboard(d->id, bits);
            for (k = 0; k < COUNT_OF(all); k++) {
                all[k] |= bits[k];
            }
        }
    }
    if (gJoin_frame == 0) {
        held = -1;
    }
    for (i = 0; i < KEY_COUNT; i++) {
        down = 0;
        for (k = 0; k < 2; k++) {
            down |= gScan_code[i][k] != 0 && (all[gScan_code[i][k] >> 5] >> (gScan_code[i][k] & 31) & 1);
        }
        if (i == KEY_SHIFT_ANY) {
            *pShift = down;
        } else if (i > KEY_CTRL_ANY_2 && down && !before[i] && gJoin_frame > 0) { // the first ones are Shift, Alt and Ctrl
            pressed = i;
            held = i;
            repeat = PDGetTotalTime() + 500;
        } else if (i == held && !down) {
            held = -1;
        }
        before[i] = (tU8)down;
    }
    if (pressed < 0 && held >= 0 && held != KEY_RETURN && held != KEY_KP_ENTER && held != KEY_ESCAPE && held != KEY_TAB && (tU32)PDGetTotalTime() >= repeat) {
        pressed = held;
        repeat = PDGetTotalTime() + 80;
    }
    return pressed;
}

static void DrawLine(const tLine* pLine, int pY, int pChosen) {
    const char* s = pLine->text;
    int width = INSIDE_RIGHT - INSIDE_LEFT - 26;
    int colour = pChosen ? Split_PlayersColour(0, gCurrent_palette) : GREY;

    Join_Text(INSIDE_LEFT + 9, pY, pChosen ? WHITE : GREY, pLine->label);
    Join_Frame(INSIDE_LEFT + 7, pY + 9, INSIDE_RIGHT - 7, pY + 23, colour);
    while (Join_TextWidth(s) > width) { // the end is what one is typing
        s++;
    }
    if (s[0] != '\0') {
        Join_Text(INSIDE_LEFT + 11, pY + 13, WHITE, s);
    }
    if (pChosen && PDGetTotalTime() % 800 < 450) {
        BrPixelmapRectangleFill(gBack_screen, INSIDE_LEFT + 12 + Join_TextWidth(s), pY + 12, 1, 8, WHITE);
    }
}

// 1 = done, 0 = back. pCheck may refuse: it returns what to tell the player, or NULL
int Join_TypingScreen(const char* pTitle, tLine* pLines, int pCount, const char* pWhy, const char* (*pCheck)(tLine*)) {
    static const char* const names[] = { "DELETE", "PASTE", "OTHER LINE", "DONE" };
    const char* why = pWhy;
    unsigned pressed;
    int buttons[COUNT_OF(names)];
    int button_count = 0;
    int column = 0, row = 0;
    int line = 0;
    int shift = 0;
    int pads, key, act, i, n, x, y, width;
    int result = -1;
    char s[2] = "";

    for (i = 0; i < COUNT_OF(names); i++) {
        if ((i != eButton_paste || gHarness_platform.GetClipboard != NULL) && (i != eButton_other || pCount > 1)) {
            buttons[button_count++] = i;
        }
    }
    SuspendPendingFlic(); // the end of the screen before would play in this one, with its own colours
    FadePaletteDown();
    Join_OpenScreen();
    gHarness_typing = 1;
    gHarness_paste = 0;
    while (result < 0) {
        Join_CheckDevices();
        Join_ReadSources();
        act = -1;
        key = TypedKey(&shift);
        if (gHarness_paste) {
            gHarness_paste = 0;
            act = eButton_paste;
        } else if (key == KEY_RETURN || key == KEY_KP_ENTER) {
            act = eButton_done;
        } else if (key == KEY_BACKSPACE || key == KEY_DELETE) {
            act = eButton_delete;
        } else if (key == KEY_TAB || key == KEY_UP || key == KEY_DOWN) {
            act = eButton_other;
        } else if (key == KEY_ESCAPE) {
            result = 0;
        } else if (key >= 0 && KeyChar(key, shift, pLines[line].address) > ' ') {
            AddTo(&pLines[line], KeyChar(key, shift, pLines[line].address));
            why = NULL;
        }
        pads = 0;
        for (n = 0; n < COUNT_OF(gSources); n++) {
            if (gSources[n].device == 0 || gSources[n].half != eKeys_all) {
                continue; // a keyboard
            }
            pads += Devices_Get(gSources[n].device) != NULL && Devices_Get(gSources[n].device)->connected;
            pressed = Join_Pressed(n);
            if (pressed & eMenu_start) {
                act = eButton_done;
            } else if (pressed & eMenu_back) {
                result = 0;
            } else if (pressed & eMenu_other) {
                act = eButton_delete;
            } else if (pressed & eMenu_ok) {
                if (row == GRID_ROWS) {
                    act = buttons[column * button_count / GRID_COLUMNS];
                } else {
                    AddTo(&pLines[line], gGrid[row * GRID_COLUMNS + column]);
                    why = NULL;
                }
            } else if (pressed & (eMenu_up | eMenu_down)) {
                row = (row + (pressed & eMenu_down ? 1 : GRID_ROWS)) % (GRID_ROWS + 1);
                DRS3StartSound(gEffects_outlet, 3000);
            } else if (pressed & (eMenu_left | eMenu_right)) {
                if (row == GRID_ROWS) { // to the middle of the next button
                    i = column * button_count / GRID_COLUMNS;
                    i = (i + (pressed & eMenu_right ? 1 : button_count - 1)) % button_count;
                    column = (2 * i + 1) * GRID_COLUMNS / (2 * button_count);
                } else {
                    column = (column + (pressed & eMenu_right ? 1 : GRID_COLUMNS - 1)) % GRID_COLUMNS;
                }
                DRS3StartSound(gEffects_outlet, 3000);
            }
        }
        if (act == eButton_delete) {
            DeleteFrom(&pLines[line]);
            why = NULL;
        } else if (act == eButton_paste) {
            PasteInto(&pLines[line]);
            why = NULL;
        } else if (act == eButton_other && pCount > 1) {
            line = (line + 1) % pCount;
            DRS3StartSound(gEffects_outlet, 3000);
        } else if (act == eButton_done && result < 0) {
            why = pCheck(pLines);
            DRS3StartSound(gEffects_outlet, why == NULL ? 3004 : 3100);
            if (why == NULL) {
                result = 1;
            }
        }
        Join_DrawBackground(pTitle);
        for (i = 0; i < pCount; i++) {
            DrawLine(&pLines[i], INSIDE_TOP + 6 + i * 28, i == line);
        }
        for (i = 0; pads > 0 && i < GRID_COLUMNS * GRID_ROWS; i++) {
            x = GRID_LEFT + i % GRID_COLUMNS * GRID_WIDTH;
            y = GRID_TOP + i / GRID_COLUMNS * GRID_HEIGHT;
            n = i == row * GRID_COLUMNS + column;
            s[0] = gGrid[i];
            Join_Centred(x, x + GRID_WIDTH, y + 4, n ? WHITE : GREY, s);
            if (n) {
                Join_Frame(x + 1, y, x + GRID_WIDTH - 1, y + GRID_HEIGHT, Split_PlayersColour(0, gCurrent_palette));
            }
        }
        for (i = 0; pads > 0 && i < button_count; i++) {
            width = GRID_COLUMNS * GRID_WIDTH / button_count;
            x = GRID_LEFT + i * width;
            y = GRID_TOP + GRID_ROWS * GRID_HEIGHT + 3;
            n = row == GRID_ROWS && column * button_count / GRID_COLUMNS == i;
            Join_Frame(x + 2, y, x + width - 2, y + GRID_HEIGHT, n ? Split_PlayersColour(0, gCurrent_palette) : GREY);
            Join_Centred(x, x + width, y + 4, n ? WHITE : GREY, names[buttons[i]]);
        }
        if (why != NULL) {
            Join_Centred(INSIDE_LEFT, INSIDE_RIGHT, 174, WHITE, why);
        } else {
            Join_Centred(INSIDE_LEFT, INSIDE_RIGHT, 174, GREY, pCount > 1 ? "ENTER: DONE   TAB: OTHER LINE   ESC: BACK" : "ENTER: DONE   ESC: BACK");
        }
        if (pads > 0) {
            Join_Centred(INSIDE_LEFT, INSIDE_RIGHT, 184, GREY, "START: DONE   A: TYPE   X: DELETE   B: BACK");
        } else if (gHarness_platform.GetClipboard != NULL) {
            Join_Centred(INSIDE_LEFT, INSIDE_RIGHT, 184, GREY, "CTRL+V: PASTE");
        }
        Join_ShowFrame();
        if (gProgram_state.prog_status == eProg_quit) {
            result = 0;
        }
    }
    if (result == 0) {
        DRS3StartSound(gEffects_outlet, 3005);
    }
    gHarness_typing = 0;
    Join_CloseScreen();
    FadePaletteDown();
    return result;
}

#endif
