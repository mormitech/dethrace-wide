#include <SDL.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include "harness.h"
#include "harness/camtune.h"
#include "harness/config.h"
#include "harness/devices.h"
#include "harness/hooks.h"
#include "harness/perf.h"
#include "harness/trace.h"
#include "harness/wide_tuning.h"
#include "harness/winstate.h"
#include "sdl2_scancode_map.h"
#include "sdl2_syms.h"

SDL_COMPILE_TIME_ASSERT(sdl2_platform_requires_SDL2, SDL_MAJOR_VERSION == 2);

static SDL_Window* window;
// What we remember about the window for the next start
static tWinState win_state;
static SDL_Renderer* renderer;
static SDL_Texture* screen_texture;
static br_uint_32 converted_palette[256];
static br_pixelmap* last_screen_src;

static SDL_GLContext* gl_context;

static int render_width, render_height;

static Uint32 last_frame_time;

static void (*gKeyHandler_func)(void);
static SDL_GameController* gamepads[DEVICES_MAX];

// 32 bytes, 1 bit per key. Matches dos executable behavior
static br_uint_32 key_state[8];

static struct {
    int x, y;
    float scale_x, scale_y;
} viewport;

// Callbacks back into original game code
extern void QuitGame(void);
extern br_pixelmap* gBack_screen;

#ifdef DETHRACE_SDL_DYNAMIC
#ifdef _WIN32
static const char* const possible_locations[] = {
    "SDL2.dll",
};
#elif defined(__APPLE__)
#define SHARED_OBJECT_NAME "libSDL2"
#define SDL2_LIBNAME "libSDL2.dylib"
#define SDL2_FRAMEWORK "SDL2.framework/Versions/A/SDL2"
static const char* const possible_locations[] = {
    "@loader_path/" SDL2_LIBNAME,                     /* MyApp.app/Contents/MacOS/libSDL2_dylib */
    "@loader_path/../Frameworks/" SDL2_FRAMEWORK,     /* MyApp.app/Contents/Frameworks/SDL2_framework */
    "@executable_path/" SDL2_LIBNAME,                 /* MyApp.app/Contents/MacOS/libSDL2_dylib */
    "@executable_path/../Frameworks/" SDL2_FRAMEWORK, /* MyApp.app/Contents/Frameworks/SDL2_framework */
    "/Library/Frameworks/" SDL2_FRAMEWORK,            /* /Library/Frameworks/SDL2_framework */
    SDL2_LIBNAME                                      /* oh well, anywhere the system can see the .dylib (/usr/local/lib or whatever) */
};
#else
#include "elfdlopennote.h"
#ifdef ELF_NOTE_DLOPEN
ELF_NOTE_DLOPEN(
    "SDL2",
    "Platform-specific operations such as creating windows and handling events",
    ELF_NOTE_DLOPEN_PRIORITY_SUGGESTED,
    "libSDL2-2.0.so.0",
    "libSDL2-2.0.so");
#endif
static const char* const possible_locations[] = {
    "libSDL2-2.0.so.0",
    "libSDL2-2.0.so",
};
#endif

static void* sdl2_so;
#endif

#define SDL_NAME "SDL2"
#define OBJECT_NAME sdl2_so
#define SYMBOL_PREFIX SDL2_
#define FOREACH_SDLX_SYM FOREACH_SDL2_SYM

#include "sdl_dyn_common.h"

static void calculate_viewport(int window_width, int window_height) {
    int vp_width, vp_height;
    float target_aspect_ratio;
    float aspect_ratio;

    aspect_ratio = (float)window_width / window_height;
    target_aspect_ratio = (float)gBack_screen->width / gBack_screen->height;

    vp_width = window_width;
    vp_height = window_height;
    if (aspect_ratio != target_aspect_ratio) {
        if (aspect_ratio > target_aspect_ratio) {
            vp_width = window_height * target_aspect_ratio + .5f;
        } else {
            vp_height = window_width / target_aspect_ratio + .5f;
        }
    }
    viewport.x = (window_width - vp_width) / 2;
    viewport.y = (window_height - vp_height) / 2;
    viewport.scale_x = (float)vp_width / gBack_screen->width;
    viewport.scale_y = (float)vp_height / gBack_screen->height;
}

static int SDL2_Harness_SetWindowPos(void* hWnd, int x, int y, int nWidth, int nHeight) {
    // SDL_SetWindowPosition(hWnd, x, y);
    if (harness_game_config.screen_width > 0 && harness_game_config.screen_height > 0) {
        // keep the window size that was asked for
        return 0;
    }
    if (nWidth == 320 && nHeight == 200) {
        nWidth = 640;
        nHeight = 400;
    }
    SDL2_SetWindowSize(hWnd, nWidth, nHeight);
    return 0;
}

// Keep the remembered window state up to date. The size and place are only taken from a
// normal window, so a maximized or full screen one remembers the normal window under it.
static void track_window_state(void) {
    Uint32 flags;

    if (window == NULL) {
        return;
    }
    flags = SDL2_GetWindowFlags(window);
    win_state.fullscreen = (flags & SDL_WINDOW_FULLSCREEN) != 0;
    win_state.maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;
    if (!win_state.fullscreen && !win_state.maximized) {
        SDL2_GetWindowPosition(window, &win_state.x, &win_state.y);
        SDL2_GetWindowSize(window, &win_state.w, &win_state.h);
    }
}

static void SDL2_Harness_DestroyWindow(void) {
    // SDL2_GL_DeleteContext(context);
    if (window != NULL) {
        track_window_state();
        WinState_Save(&win_state);
        SDL2_DestroyWindow(window);
    }
    SDL2_Quit();
    window = NULL;
}

// Checks whether the `flag_check` is the only modifier applied.
// e.g. is_only_modifier(event.key.keysym.mod, KMOD_ALT) returns true when only the ALT key was pressed
static int is_only_key_modifier(int modifier_flags, int flag_check) {
    return (modifier_flags & flag_check) && (modifier_flags & (KMOD_CTRL | KMOD_SHIFT | KMOD_ALT | KMOD_GUI)) == (modifier_flags & flag_check);
}


static float pad_axis(Sint16 v) {
    float f = v / 32767.0f;
    if (f > 1.0f) f = 1.0f;
    if (f < -1.0f) f = -1.0f;
    return f;
}

// Opens every controller that is new and lets go of those that are gone
static void find_gamepads(void) {
    int i, k, n;

    for (i = 0; i < DEVICES_MAX; i++) {
        if (gamepads[i] != NULL && !SDL2_GameControllerGetAttached(gamepads[i])) {
            Devices_Unplugged(eDevice_gamepad, gamepads[i]);
            SDL2_GameControllerClose(gamepads[i]);
            gamepads[i] = NULL;
        }
    }
    n = SDL2_NumJoysticks();
    for (i = 0; i < n; i++) {
        int room = -1, known = 0;
        if (!SDL2_IsGameController(i)) {
            continue;
        }
        for (k = 0; k < DEVICES_MAX; k++) {
            if (gamepads[k] == NULL) {
                room = room < 0 ? k : room;
            } else if (SDL2_JoystickInstanceID(SDL2_GameControllerGetJoystick(gamepads[k])) == SDL2_JoystickGetDeviceInstanceID(i)) {
                known = 1;
            }
        }
        if (known || room < 0) {
            continue;
        }
        gamepads[room] = SDL2_GameControllerOpen(i);
        if (gamepads[room] != NULL) {
            Devices_Plugged(eDevice_gamepad, gamepads[room], SDL2_GameControllerName(gamepads[room]));
        }
    }
}

static void SDL2_Harness_VibrateGamepad(void* handle, float low, float high, unsigned int ms) {
    SDL_GameController* gamepad = handle;
    if (SDL2_GameControllerGetAttached(gamepad)) {
        SDL2_GameControllerRumble(gamepad, (Uint16)(low * 65535.0f), (Uint16)(high * 65535.0f), ms);
    }
}

static int SDL2_Harness_ReadGamepad(void* handle, tHarness_gamepad* out) {
    SDL_GameController* gamepad = handle;
    unsigned int b = 0;
    if (!SDL2_GameControllerGetAttached(gamepad)) {
        return 0;
    }
#define PAD_BTN(sdl, bit) \
    if (SDL2_GameControllerGetButton(gamepad, sdl)) b |= bit
    PAD_BTN(SDL_CONTROLLER_BUTTON_A, eGamepad_a);
    PAD_BTN(SDL_CONTROLLER_BUTTON_B, eGamepad_b);
    PAD_BTN(SDL_CONTROLLER_BUTTON_X, eGamepad_x);
    PAD_BTN(SDL_CONTROLLER_BUTTON_Y, eGamepad_y);
    PAD_BTN(SDL_CONTROLLER_BUTTON_BACK, eGamepad_back);
    PAD_BTN(SDL_CONTROLLER_BUTTON_START, eGamepad_start);
    PAD_BTN(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, eGamepad_left_shoulder);
    PAD_BTN(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, eGamepad_right_shoulder);
    PAD_BTN(SDL_CONTROLLER_BUTTON_LEFTSTICK, eGamepad_left_stick);
    PAD_BTN(SDL_CONTROLLER_BUTTON_RIGHTSTICK, eGamepad_right_stick);
    PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_UP, eGamepad_dpad_up);
    PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_DOWN, eGamepad_dpad_down);
    PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_LEFT, eGamepad_dpad_left);
    PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, eGamepad_dpad_right);
#undef PAD_BTN
    out->buttons = b;
    out->left_x = pad_axis(SDL2_GameControllerGetAxis(gamepad, SDL_CONTROLLER_AXIS_LEFTX));
    out->left_y = pad_axis(SDL2_GameControllerGetAxis(gamepad, SDL_CONTROLLER_AXIS_LEFTY));
    out->right_x = pad_axis(SDL2_GameControllerGetAxis(gamepad, SDL_CONTROLLER_AXIS_RIGHTX));
    out->right_y = pad_axis(SDL2_GameControllerGetAxis(gamepad, SDL_CONTROLLER_AXIS_RIGHTY));
    out->left_trigger = pad_axis(SDL2_GameControllerGetAxis(gamepad, SDL_CONTROLLER_AXIS_TRIGGERLEFT));
    out->right_trigger = pad_axis(SDL2_GameControllerGetAxis(gamepad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
    return 1;
}

static int SDL2_Harness_GetClipboard(char* text, int size) {
    char* copied = SDL2_GetClipboardText();

    snprintf(text, size, "%s", copied != NULL ? copied : "");
    if (copied != NULL) {
        SDL2_free(copied);
    }
    return text[0] != '\0';
}

static void SDL2_Harness_ProcessWindowMessages(void) {
    SDL_Event event;

#ifdef __EMSCRIPTEN__
    // Some game loops (e.g. "wait until no key is pressed") poll the input without ever drawing a frame.
    // The browser delivers key events only when it gets control back, so give it control now and then.
    {
        static double last_yield;
        double now = emscripten_get_now();
        if (now - last_yield > 8.0) {
            emscripten_sleep(0);
            last_yield = emscripten_get_now();
        }
    }
#endif

    while (SDL2_PollEvent(&event)) {
        switch (event.type) {
        case SDL_KEYDOWN:
        case SDL_KEYUP:
            if (event.key.windowID != SDL2_GetWindowID(window)) {
                continue;
            }
            if (event.key.keysym.sym == SDLK_RETURN) {
                if (event.key.type == SDL_KEYDOWN) {
                    if ((event.key.keysym.mod & (KMOD_CTRL | KMOD_SHIFT | KMOD_ALT | KMOD_GUI))) {
                        // Ignore keydown of RETURN when used together with some modifier
                        return;
                    }
                } else if (event.key.type == SDL_KEYUP) {
                    if (is_only_key_modifier(event.key.keysym.mod, KMOD_ALT)) {
                        SDL2_SetWindowFullscreen(window, (SDL2_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                    }
                }
            }

            if (gHarness_typing && event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_v && (event.key.keysym.mod & (KMOD_CTRL | KMOD_GUI))) {
                gHarness_paste = 1;
                continue;
            }

            // Map incoming SDL scancode to PC scan code as used by game code
            int dethrace_scancode = sdl_scancode_map[event.key.keysym.scancode];
            if (dethrace_scancode == 0) {
                LOG_WARN3("unexpected scan code %s (%d)", SDL2_GetScancodeName(event.key.keysym.scancode), event.key.keysym.scancode);
                return;
            }

            if (event.type == SDL_KEYDOWN) {
                key_state[dethrace_scancode >> 5] |= (1 << (dethrace_scancode & 0x1F));
            } else {
                key_state[dethrace_scancode >> 5] &= ~(1 << (dethrace_scancode & 0x1F));
            }
            gKeyHandler_func();
            break;

        case SDL_WINDOWEVENT:
            if (event.window.event == SDL_WINDOWEVENT_RESIZED) {
                calculate_viewport(event.window.data1, event.window.data2);
            }
            track_window_state();
            break;

        case SDL_CONTROLLERDEVICEADDED:
        case SDL_CONTROLLERDEVICEREMOVED:
            find_gamepads();
            break;

        case SDL_QUIT:
            QuitGame();
        }
    }
}

static void SDL2_Harness_SetKeyHandler(void (*handler_func)(void)) {
    gKeyHandler_func = handler_func;
}

static void SDL2_Harness_GetKeyboardState(br_uint_32* buffer) {
    memcpy(buffer, key_state, sizeof(key_state));
}

static int SDL2_Harness_GetMouseButtons(int* pButton1, int* pButton2) {
    if (SDL2_GetMouseFocus() != window) {
        *pButton1 = 0;
        *pButton2 = 0;
        return 0;
    }
    int state = SDL2_GetMouseState(NULL, NULL);
    *pButton1 = state & SDL_BUTTON_LMASK;
    *pButton2 = state & SDL_BUTTON_RMASK;
    return 0;
}

static int SDL2_Harness_GetMousePosition(int* pX, int* pY) {
    int window_width, window_height;
    float lX, lY;

    if (SDL2_GetMouseFocus() != window) {
        return 0;
    }
    SDL2_GetWindowSize(window, &window_width, &window_height);

    SDL2_GetMouseState(pX, pY);
    if (renderer != NULL) {
        // software renderer
        SDL2_RenderWindowToLogical(renderer, *pX, *pY, &lX, &lY);
    } else {
        // hardware renderer
        // handle case where window is stretched larger than the pixel size
        lX = *pX * (640.0f / window_width);
        lY = *pY * (480.0f / window_height);
    }
    *pX = (int)lX;
    *pY = (int)lY;
    return 0;
}

static int vsync_applied = -1;
#if SDL_VERSION_ATLEAST(2, 0, 18)
// Not in the list of required functions: SDL 2 before 2.0.18 does not have it, vsync is then only chosen at the start
static int(SDLCALL* render_set_vsync)(SDL_Renderer*, int);
#endif

// Vsync can be changed while the game runs (MCP parameter vsync). Only called from the thread that draws.
static void apply_vsync(void) {
#ifndef __EMSCRIPTEN__ // the browser paces the web version
    int want = gCamTune.vsync >= 0.5;
    int result = -1;

    if (want == vsync_applied) {
        return;
    }
    vsync_applied = want;
    if (gl_context != NULL) {
        result = SDL2_GL_SetSwapInterval(want);
    } else {
#if SDL_VERSION_ATLEAST(2, 0, 18)
        if (render_set_vsync != NULL) {
            result = render_set_vsync(renderer, want);
        }
#endif
    }
    if (result != 0) {
        LOG_WARN2("Could not change vsync: %s", SDL2_GetError());
    }
#endif
}

#ifndef __EMSCRIPTEN__
// Without vsync: never faster than the game's clock can follow, see WIDE_NO_VSYNC_MIN_FRAME_MS
static void limit_unsynced(void) {
    static Uint32 last;

    while ((Uint32)SDL2_GetTicks() - last < WIDE_NO_VSYNC_MIN_FRAME_MS) {
    }
    last = (Uint32)SDL2_GetTicks();
}
#endif

static void limit_fps(void) {
    Uint32 now = SDL2_GetTicks();
    if (last_frame_time != 0) {
        unsigned int frame_time = now - last_frame_time;
        last_frame_time = now;
        if (frame_time < 100) {
            int sleep_time = (1000 / harness_game_config.fps) - frame_time;
            if (sleep_time > 5) {
                gHarness_platform.Sleep(sleep_time);
            }
        }
    }
    last_frame_time = SDL2_GetTicks();
}

static int SDL2_Harness_ShowErrorMessage(char* title, char* message) {
    fprintf(stderr, "%s", message);
    SDL2_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, message, window);
    return 0;
}

static void SDL2_Harness_CreateWindow(const char* title, int width, int height, tHarness_window_type window_type) {
    int window_width, window_height, window_x, window_y;
    Uint32 extra_window_flags;

    render_width = width;
    render_height = height;

    window_width = width;
    window_height = height;

    if (harness_game_config.screen_width > 0 && harness_game_config.screen_height > 0) {
        // Widescreen / custom size: the window gets the size asked for, and the
        // game's picture is scaled up to fill it
        window_width = harness_game_config.screen_width;
        window_height = harness_game_config.screen_height;
    } else if (width == 320 && height == 200) {
        // special case lores and make a bigger window
        window_width = 640;
        window_height = 480;
    }

    if (SDL2_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        LOG_PANIC2("SDL_INIT_VIDEO error: %s", SDL2_GetError());
    }

    extra_window_flags = SDL_WINDOW_RESIZABLE;
    if (harness_game_config.start_full_screen) {
        extra_window_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }

    // dethrace-wide: come back the way the window was left (--window / --full-screen win)
    window_x = SDL_WINDOWPOS_CENTERED;
    window_y = SDL_WINDOWPOS_CENTERED;
    if (!harness_game_config.window_mode_forced && WinState_Load(&win_state)) {
        SDL_Point title_bar = { win_state.x + win_state.w / 2, win_state.y + 20 };

        window_width = win_state.w;
        window_height = win_state.h;
        if (SDL2_GetPointDisplayIndex(&title_bar) >= 0) {
            window_x = win_state.x;
            window_y = win_state.y;
        }
        extra_window_flags &= ~SDL_WINDOW_FULLSCREEN_DESKTOP;
        if (win_state.fullscreen) {
            extra_window_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
        } else if (win_state.maximized) {
            extra_window_flags |= SDL_WINDOW_MAXIMIZED;
        }
    }

    if (window_type == eWindow_type_opengl) {

        window = SDL2_CreateWindow(title,
            window_x,
            window_y,
            window_width, window_height,
            extra_window_flags | SDL_WINDOW_OPENGL);

        if (window == NULL) {
            LOG_PANIC2("Failed to create window: %s", SDL2_GetError());
        }

        SDL2_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL2_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL2_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
        gl_context = SDL2_GL_CreateContext(window);

        if (gl_context == NULL) {
            LOG_WARN2("Failed to create OpenGL core profile: %s. Trying OpenGLES...", SDL2_GetError());
            SDL2_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
            SDL2_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
            SDL2_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
            gl_context = SDL2_GL_CreateContext(window);
        }
        if (gl_context == NULL) {
            LOG_PANIC2("Failed to create OpenGL context: %s", SDL2_GetError());
        }
        vsync_applied = -1;
        apply_vsync();

    } else {
        window = SDL2_CreateWindow(title,
            window_x,
            window_y,
            window_width, window_height,
            extra_window_flags);
        if (window == NULL) {
            LOG_PANIC2("Failed to create window: %s", SDL2_GetError());
        }

#ifdef __EMSCRIPTEN__
        vsync_applied = 1;
#else
        vsync_applied = gCamTune.vsync >= 0.5;
#endif
        renderer = SDL2_CreateRenderer(window, -1, vsync_applied ? SDL_RENDERER_PRESENTVSYNC : 0);
        if (renderer == NULL) {
            LOG_PANIC2("Failed to create renderer: %s", SDL2_GetError());
        }
        SDL2_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
        SDL2_RenderSetLogicalSize(renderer, render_width, render_height);

        screen_texture = SDL2_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, height);
        if (screen_texture == NULL) {
            SDL_RendererInfo info;
            SDL2_GetRendererInfo(renderer, &info);
            for (Uint32 i = 0; i < info.num_texture_formats; i++) {
                LOG_INFO2("%s\n", SDL2_GetPixelFormatName(info.texture_formats[i]));
            }
            LOG_PANIC2("Failed to create screen_texture: %s", SDL2_GetError());
        }
    }

    SDL2_ShowCursor(SDL_DISABLE);
    track_window_state();

    viewport.x = 0;
    viewport.y = 0;
    viewport.scale_x = 1;
    viewport.scale_y = 1;
}

static void SDL2_Harness_Swap(br_pixelmap* back_buffer) {
    Perf_SwapBegin();
    int dest_pitch;
    uint8_t* src_pixels;
    br_uint_32* dest_pixels;

    SDL2_Harness_ProcessWindowMessages();

    apply_vsync();
    if (gl_context != NULL) {
        Perf_SwapPresent();
        SDL2_GL_SwapWindow(window);
    } else {
        src_pixels = back_buffer->pixels;

        SDL2_LockTexture(screen_texture, NULL, (void**)&dest_pixels, &dest_pitch);
        // The texture's rows may be padded (Windows/Direct3D), and so may the back buffer's:
        // copy row by row instead of assuming both are tightly packed
        for (int y = 0; y < back_buffer->height; y++) {
            uint8_t* src_row = src_pixels + (size_t)y * back_buffer->row_bytes;
            br_uint_32* dest_row = (br_uint_32*)((uint8_t*)dest_pixels + (size_t)y * dest_pitch);
            for (int x = 0; x < back_buffer->width; x++) {
                dest_row[x] = converted_palette[src_row[x]];
            }
        }
        SDL2_UnlockTexture(screen_texture);
        Perf_SwapPresent();
        SDL2_RenderClear(renderer);
        SDL2_RenderCopy(renderer, screen_texture, NULL, NULL);
        SDL2_RenderPresent(renderer);
        last_screen_src = back_buffer;
    }

    if (harness_game_config.fps != 0) {
        limit_fps();
    }
#ifndef __EMSCRIPTEN__
    if (gCamTune.vsync < 0.5) {
        limit_unsynced();
    }
#endif
#ifdef __EMSCRIPTEN__
    // web build: give the control back to the browser once a frame, so it can show the picture and deliver input
    emscripten_sleep(0);
#endif
    Perf_SwapEnd();
}

static void SDL2_Harness_PaletteChanged(br_colour entries[256]) {
    int i;
    for (i = 0; i < 256; i++) {
        converted_palette[i] = (0xffu << 24 | BR_RED(entries[i]) << 16 | BR_GRN(entries[i]) << 8 | BR_BLU(entries[i]));
    }
    if (last_screen_src != NULL) {
        SDL2_Harness_Swap(last_screen_src);
    }
}

static void SDL2_Harness_GetViewport(int* x, int* y, float* width_multipler, float* height_multiplier) {
    *x = viewport.x;
    *y = viewport.y;
    *width_multipler = viewport.scale_x;
    *height_multiplier = viewport.scale_y;
}

static int SDL2_Harness_Platform_Init(tHarness_platform* platform) {
    if (SDL2_LoadSymbols() != 0) {
        return 1;
    }
#if SDL_VERSION_ATLEAST(2, 0, 18)
#ifdef DETHRACE_SDL_DYNAMIC
    render_set_vsync = Harness_LoadFunction(OBJECT_NAME, "SDL_RenderSetVSync");
#else
    render_set_vsync = SDL_RenderSetVSync;
#endif
#endif
    platform->ProcessWindowMessages = SDL2_Harness_ProcessWindowMessages;
    platform->GetClipboard = SDL2_Harness_GetClipboard;
    platform->Sleep = SDL2_Delay;
    platform->GetTicks = SDL2_GetTicks;
    platform->ShowCursor = SDL2_ShowCursor;
    platform->SetWindowPos = SDL2_Harness_SetWindowPos;
    platform->DestroyWindow = SDL2_Harness_DestroyWindow;
    platform->SetKeyHandler = SDL2_Harness_SetKeyHandler;
    platform->GetKeyboardState = SDL2_Harness_GetKeyboardState;
    platform->GetMousePosition = SDL2_Harness_GetMousePosition;
    platform->GetMouseButtons = SDL2_Harness_GetMouseButtons;
    platform->ReadGamepad = SDL2_Harness_ReadGamepad;
    platform->VibrateGamepad = SDL2_Harness_VibrateGamepad;
    platform->ShowErrorMessage = SDL2_Harness_ShowErrorMessage;

    platform->CreateWindow_ = SDL2_Harness_CreateWindow;
    platform->Swap = SDL2_Harness_Swap;
    platform->PaletteChanged = SDL2_Harness_PaletteChanged;
    platform->GL_GetProcAddress = SDL2_GL_GetProcAddress;
    platform->GetViewport = SDL2_Harness_GetViewport;
    return 0;
};

const tPlatform_bootstrap SDL2_bootstrap = {
    "sdl2",
    "SDL2 video backend (libsdl.org)",
    ePlatform_cap_software | ePlatform_cap_opengl,
    SDL2_Harness_Platform_Init,
};
