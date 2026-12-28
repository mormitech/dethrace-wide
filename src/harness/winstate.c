// dethrace-wide: remembers the size and the place of the window in window.ini

#include "harness/winstate.h"
#include "harness/os.h"
#include "harness/text.h"

#include <stdio.h>
#include <string.h>

int WinState_Load(tWinState* state) {
    char path[1024];
    char line[128];
    int have_size = 0;
    FILE* f;

    memset(state, 0, sizeof(*state));
    Text_SettingsPath(path, sizeof(path), "window.ini");
    f = fopen(path, "r");
    if (f == NULL) {
        return 0;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        int v;
        if (sscanf(line, "x=%d", &v) == 1) {
            state->x = v;
        } else if (sscanf(line, "y=%d", &v) == 1) {
            state->y = v;
        } else if (sscanf(line, "width=%d", &v) == 1) {
            state->w = v;
            have_size = 1;
        } else if (sscanf(line, "height=%d", &v) == 1) {
            state->h = v;
        } else if (sscanf(line, "maximized=%d", &v) == 1) {
            state->maximized = v != 0;
        } else if (sscanf(line, "fullscreen=%d", &v) == 1) {
            state->fullscreen = v != 0;
        }
    }
    fclose(f);
    // Reject nonsense (a hand-edited or damaged file)
    if (!have_size || state->w < 320 || state->h < 200 || state->w > 16384 || state->h > 16384) {
        return 0;
    }
    return 1;
}

void WinState_Save(const tWinState* state) {
    char path[1024];
    FILE* f;

    if (state->w < 320 || state->h < 200) {
        return;
    }
    Text_SettingsPath(path, sizeof(path), "window.ini");
    f = fopen(path, "w");
    if (f == NULL) {
        return;
    }
    fprintf(f, "x=%d\ny=%d\nwidth=%d\nheight=%d\nmaximized=%d\nfullscreen=%d\n",
        state->x, state->y, state->w, state->h, state->maximized, state->fullscreen);
    fclose(f);
}
