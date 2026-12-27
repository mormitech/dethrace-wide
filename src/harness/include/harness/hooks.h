#ifndef HARNESS_HOOKS_H
#define HARNESS_HOOKS_H

#include "brender.h"
#include <stdio.h>

typedef enum tHarness_window_type {
    eWindow_type_software = 0,
    eWindow_type_opengl = 1,
} tHarness_window_type;

// Platform implementation functions
// Game controller state (added by dethrace-wide). Sticks -1..1 (up and left are negative),
// triggers 0..1, buttons as the bits below.
enum {
    eGamepad_a = 1 << 0,
    eGamepad_b = 1 << 1,
    eGamepad_x = 1 << 2,
    eGamepad_y = 1 << 3,
    eGamepad_back = 1 << 4,
    eGamepad_start = 1 << 5,
    eGamepad_left_shoulder = 1 << 6,
    eGamepad_right_shoulder = 1 << 7,
    eGamepad_dpad_up = 1 << 8,
    eGamepad_dpad_down = 1 << 9,
    eGamepad_dpad_left = 1 << 10,
    eGamepad_dpad_right = 1 << 11,
    eGamepad_left_stick = 1 << 12, // the sticks pressed in
    eGamepad_right_stick = 1 << 13,
};
typedef struct tHarness_gamepad {
    float left_x, left_y, right_x, right_y;
    float left_trigger, right_trigger;
    unsigned int buttons;
} tHarness_gamepad;

typedef struct tHarness_platform {
    // Render a fullscreen quad using the specified pixel data
    void (*Renderer_Present)(br_pixelmap* src);
    // Set the 256 color palette to use (BGRA format)
    void (*Renderer_SetPalette)(br_colour* palette);
    // Get mouse button state
    int (*GetMouseButtons)(int* button_1, int* button_2);
    // Get mouse position
    int (*GetMousePosition)(int* pX, int* pY);
    // Close specified window
    void (*DestroyWindow)(void);
    // Process window messages, return any WM_QUIT message
    void (*ProcessWindowMessages)(void);
    // Set position of a window
    int (*SetWindowPos)(void* hWnd, int x, int y, int nWidth, int nHeight);
    // Show/hide the cursor
    int (*ShowCursor)(int show);
    // invoked when key is set up or down
    void (*SetKeyHandler)(void (*handler_func)(void));
    // Get keyboard state. Argument expected to point to 32 byte buffer - 1 bit per key
    void (*GetKeyboardState)(br_uint_32* buffer);

    // Sleep
    void (*Sleep)(br_uint_32 dwMilliseconds);
    // Get ticks
    br_uint_32 (*GetTicks)(void);
    // Show error message
    int (*ShowErrorMessage)(char* title, char* message);

    // Create a window. Uses an underscore to avoid name collisions with windows.h `CreateWindow` macro
    void (*CreateWindow_)(const char* title, int nWidth, int nHeight, tHarness_window_type window_type);
    void (*Swap)(br_pixelmap* back_buffer);
    void (*PaletteChanged)(br_colour entries[256]);
    // If this platform supports OpenGL
    void* (*GL_GetProcAddress)(const char* name);
    void (*GetViewport)(int* x, int* y, float* width_multiplier, float* height_multiplier);
    // The next three are for harness/devices.h; handle is what the platform gave to Devices_Plugged
    // Fills in the state of a controller and returns 1, or returns 0 when it is gone. May be NULL.
    int (*ReadGamepad)(void* handle, tHarness_gamepad* state);
    // Vibrates a controller: heavy (low) and light (high) motor, 0..1, for some milliseconds. Does nothing if it cannot. May be NULL.
    void (*VibrateGamepad)(void* handle, float low, float high, unsigned int ms);
    // The keys of one keyboard. NULL if the platform cannot tell keyboards apart: then it has one keyboard device, and GetKeyboardState is used.
    void (*ReadKeyboard)(void* handle, br_uint_32* buffer);
    // From now on the platform calls Keyboards_Key (harness/keyboards.h) for every keyboard. Returns 0 if it cannot. May be NULL.
    int (*SeparateKeyboards)(void);
    // The text that was copied somewhere, 1 if there is one. May be NULL.
    int (*GetClipboard)(char* text, int size);

} tHarness_platform;

enum {
    ePlatform_cap_software = 0x1,
    ePlatform_cap_opengl = 0x2,
    ePlatform_cap_video_mask = ePlatform_cap_software | ePlatform_cap_opengl,
};

typedef struct tPlatform_bootstrap {
    const char* name;
    const char* description;
    int capabilities;
    int (*init)(tHarness_platform* platform);
} tPlatform_bootstrap;

extern tHarness_platform gHarness_platform;

// 1 while the player types into a field: Ctrl+V (or Command+V) then sets gHarness_paste, and is no V
extern int gHarness_typing;
extern int gHarness_paste;

extern int Harness_Init(int* argc, char* argv[]);

extern void Harness_Quit(void);

// Hooks are called from original game code.

// Filesystem hooks
FILE* Harness_Hook_fopen(const char* pathname, const char* mode);

// Localization
int Harness_Hook_isalnum(int c);

// Scale things based on frame time, allowing us to run physics every frame
int Harness_Hook_ScaleProbabilityWithDt(int min_inclusive, int max_inclusive, float dt_seconds);
int Harness_Hook_ScaleEmissionCountWithDt(float count, float dt_seconds);

#endif
