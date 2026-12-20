#ifndef HARNESS_WINSTATE_H
#define HARNESS_WINSTATE_H

// dethrace-wide: the window remembers where it was, how big it was, and whether it was
// maximized or full screen, and comes back the same way on the next start.
typedef struct tWinState {
    int x, y, w, h; // the normal (not maximized, not full screen) window
    int maximized;
    int fullscreen;
} tWinState;

// Returns 1 if a saved state was read
int WinState_Load(tWinState* state);
void WinState_Save(const tWinState* state);

#endif
