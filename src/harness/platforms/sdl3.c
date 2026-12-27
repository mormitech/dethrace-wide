#include <SDL3/SDL.h>

#include "harness.h"
#include "harness/camtune.h"
#include "harness/config.h"
#include "harness/devices.h"
#include "harness/hooks.h"
#include "harness/perf.h"
#include "harness/wide_tuning.h"
#include "harness/winstate.h"
#include "harness/trace.h"
#include "sdl3_scancode_map.h"
#include "harness/keyboards.h"
#include "sdl3_syms.h"

SDL_COMPILE_TIME_ASSERT(sdl3_platform_requires_SDL3, SDL_MAJOR_VERSION == 3);

static SDL_Window* window;
// What we remember about the window for the next start
static tWinState win_state;
static SDL_Renderer* renderer;
static SDL_Texture* screen_texture;
static uint32_t converted_palette[256];
static br_pixelmap* last_screen_src;

static SDL_GLContext gl_context;

static int render_width, render_height;

static Uint32 last_frame_time;

static void (*gKeyHandler_func)(void);
static SDL_Gamepad* gamepads[DEVICES_MAX];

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
    "SDL3.dll",
};
#elif defined(__APPLE__)
#define SHARED_OBJECT_NAME "libSDL3"
#define SDL3_LIBNAME "libSDL3.dylib"
#define SDL3_FRAMEWORK "SDL3.framework/Versions/A/SDL3"
static const char* const possible_locations[] = {
    "@loader_path/" SDL3_LIBNAME,                     /* MyApp.app/Contents/MacOS/libSDL3_dylib */
    "@loader_path/../Frameworks/" SDL3_FRAMEWORK,     /* MyApp.app/Contents/Frameworks/SDL3_framework */
    "@executable_path/" SDL3_LIBNAME,                 /* MyApp.app/Contents/MacOS/libSDL3_dylib */
    "@executable_path/../Frameworks/" SDL3_FRAMEWORK, /* MyApp.app/Contents/Frameworks/SDL3_framework */
    "/Library/Frameworks/" SDL3_FRAMEWORK,            /* /Library/Frameworks/SDL3_framework */
    SDL3_LIBNAME                                      /* oh well, anywhere the system can see the .dylib (/usr/local/lib or whatever) */
};
#else
#include "elfdlopennote.h"
#ifdef ELF_NOTE_DLOPEN
ELF_NOTE_DLOPEN(
    "SDL3",
    "Platform-specific operations such as creating windows and handling events",
    ELF_NOTE_DLOPEN_PRIORITY_RECOMMENDED,
    "libSDL3.so.0",
    "libSDL3.so");
#endif
static const char* const possible_locations[] = {
    "libSDL3.so.0",
    "libSDL3.so",
};
#endif

static void* sdl3_so;
#endif

#define SDL_NAME "SDL3"
#define OBJECT_NAME sdl3_so
#define SYMBOL_PREFIX SDL3_
#define FOREACH_SDLX_SYM FOREACH_SDL3_SYM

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

static int SDL3_Harness_SetWindowPos(void* hWnd, int x, int y, int nWidth, int nHeight) {
    // SDL_SetWindowPosition(hWnd, x, y);
    if (nWidth == 320 && nHeight == 200) {
        nWidth = 640;
        nHeight = 400;
    }
    SDL3_SetWindowSize(hWnd, nWidth, nHeight);
    return 0;
}

// Keep the remembered window state up to date. The size and place are only taken from a
// normal window, so a maximized or full screen one remembers the normal window under it.
static void track_window_state(void) {
    SDL_WindowFlags flags;

    if (window == NULL) {
        return;
    }
    flags = SDL3_GetWindowFlags(window);
    win_state.fullscreen = (flags & SDL_WINDOW_FULLSCREEN) != 0;
    win_state.maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;
    if (!win_state.fullscreen && !win_state.maximized) {
        SDL3_GetWindowPosition(window, &win_state.x, &win_state.y);
        SDL3_GetWindowSize(window, &win_state.w, &win_state.h);
    }
}

static void SDL3_Harness_DestroyWindow(void) {
    // SDL3_GL_DeleteContext(context);
    if (window != NULL) {
        track_window_state();
        WinState_Save(&win_state);
        SDL3_DestroyWindow(window);
    }
    SDL3_Quit();
    window = NULL;
}

// Checks whether the `flag_check` is the only modifier applied.
// e.g. is_only_modifier(event.key.keysym.mod, KMOD_ALT) returns true when only the ALT key was pressed
static int is_only_key_modifier(SDL_Keymod modifier_flags, SDL_Keymod flag_check) {
    return (modifier_flags & flag_check) && (modifier_flags & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_GUI)) == (modifier_flags & flag_check);
}


static float pad_axis(Sint16 v) {
    float f = v / 32767.0f;
    if (f > 1.0f) f = 1.0f;
    if (f < -1.0f) f = -1.0f;
    return f;
}

// Opens every controller that is new and lets go of those that are gone
static void find_gamepads(void) {
    int n = 0, i, k;
    SDL_JoystickID* ids;

    for (i = 0; i < DEVICES_MAX; i++) {
        if (gamepads[i] != NULL && !SDL3_GamepadConnected(gamepads[i])) {
            Devices_Unplugged(eDevice_gamepad, gamepads[i]);
            SDL3_CloseGamepad(gamepads[i]);
            gamepads[i] = NULL;
        }
    }
    ids = SDL3_GetGamepads(&n);
    if (ids == NULL) {
        return;
    }
    for (i = 0; i < n; i++) {
        int room = -1, known = 0;
        for (k = 0; k < DEVICES_MAX; k++) {
            if (gamepads[k] == NULL) {
                room = room < 0 ? k : room;
            } else if (SDL3_GetGamepadID(gamepads[k]) == ids[i]) {
                known = 1;
            }
        }
        if (known || room < 0) {
            continue;
        }
        gamepads[room] = SDL3_OpenGamepad(ids[i]);
        if (gamepads[room] != NULL) {
            Devices_Plugged(eDevice_gamepad, gamepads[room], SDL3_GetGamepadName(gamepads[room]));
        }
    }
    SDL3_free(ids);
}

static void SDL3_Harness_VibrateGamepad(void* handle, float low, float high, unsigned int ms) {
    SDL_Gamepad* gamepad = handle;
    if (SDL3_GamepadConnected(gamepad)) {
        SDL3_RumbleGamepad(gamepad, (Uint16)(low * 65535.0f), (Uint16)(high * 65535.0f), ms);
    }
}

static int SDL3_Harness_ReadGamepad(void* handle, tHarness_gamepad* out) {
    SDL_Gamepad* gamepad = handle;
    unsigned int b = 0;
    if (!SDL3_GamepadConnected(gamepad)) {
        return 0;
    }
#define PAD_BTN(sdl, bit) \
    if (SDL3_GetGamepadButton(gamepad, sdl)) b |= bit
    PAD_BTN(SDL_GAMEPAD_BUTTON_SOUTH, eGamepad_a);
    PAD_BTN(SDL_GAMEPAD_BUTTON_EAST, eGamepad_b);
    PAD_BTN(SDL_GAMEPAD_BUTTON_WEST, eGamepad_x);
    PAD_BTN(SDL_GAMEPAD_BUTTON_NORTH, eGamepad_y);
    PAD_BTN(SDL_GAMEPAD_BUTTON_BACK, eGamepad_back);
    PAD_BTN(SDL_GAMEPAD_BUTTON_START, eGamepad_start);
    PAD_BTN(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, eGamepad_left_shoulder);
    PAD_BTN(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, eGamepad_right_shoulder);
    PAD_BTN(SDL_GAMEPAD_BUTTON_LEFT_STICK, eGamepad_left_stick);
    PAD_BTN(SDL_GAMEPAD_BUTTON_RIGHT_STICK, eGamepad_right_stick);
    PAD_BTN(SDL_GAMEPAD_BUTTON_DPAD_UP, eGamepad_dpad_up);
    PAD_BTN(SDL_GAMEPAD_BUTTON_DPAD_DOWN, eGamepad_dpad_down);
    PAD_BTN(SDL_GAMEPAD_BUTTON_DPAD_LEFT, eGamepad_dpad_left);
    PAD_BTN(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, eGamepad_dpad_right);
#undef PAD_BTN
    out->buttons = b;
    out->left_x = pad_axis(SDL3_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX));
    out->left_y = pad_axis(SDL3_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY));
    out->right_x = pad_axis(SDL3_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTX));
    out->right_y = pad_axis(SDL3_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTY));
    out->left_trigger = pad_axis(SDL3_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
    out->right_trigger = pad_axis(SDL3_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
    return 1;
}

static int SDL3_Harness_GetClipboard(char* text, int size) {
    char* copied = SDL3_GetClipboardText();

    snprintf(text, size, "%s", copied != NULL ? copied : "");
    if (copied != NULL) {
        SDL3_free(copied);
    }
    return text[0] != '\0';
}

static void SDL3_Harness_ProcessWindowMessages(void) {
    SDL_Event event;

    while (SDL3_PollEvent(&event)) {
        switch (event.type) {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if (event.key.windowID != SDL3_GetWindowID(window)) {
                continue;
            }
            if (event.key.key == SDLK_RETURN) {
                if (event.key.type == SDL_EVENT_KEY_DOWN) {
                    if ((event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
                        // Ignore keydown of RETURN when used together with some modifier
                        return;
                    }
                } else if (event.key.type == SDL_EVENT_KEY_UP) {
                    if (is_only_key_modifier(event.key.mod, SDL_KMOD_ALT)) {
                        SDL3_SetWindowFullscreen(window, (SDL3_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) ? 0 : SDL_WINDOW_FULLSCREEN);
                    }
                }
            }

            if (gHarness_typing && event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_V && (event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI))) {
                gHarness_paste = 1;
                continue;
            }

            // Map incoming SDL scancode to PC scan code as used by game code
            int dethrace_scancode = sdl_scancode_map[event.key.scancode];
            if (dethrace_scancode == 0) {
                LOG_WARN3("unexpected scan code %s (%d)", SDL3_GetScancodeName(event.key.scancode), event.key.scancode);
                return;
            }

            if (event.type == SDL_EVENT_KEY_DOWN) {
                key_state[dethrace_scancode >> 5] |= (1 << (dethrace_scancode & 0x1F));
            } else {
                key_state[dethrace_scancode >> 5] &= ~(1 << (dethrace_scancode & 0x1F));
            }
            gKeyHandler_func();
            break;

        case SDL_EVENT_WINDOW_RESIZED:
            calculate_viewport(event.window.data1, event.window.data2);
            track_window_state();
            break;

        case SDL_EVENT_WINDOW_MOVED:
        case SDL_EVENT_WINDOW_MAXIMIZED:
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
        case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
            track_window_state();
            break;

        case SDL_EVENT_GAMEPAD_ADDED:
        case SDL_EVENT_GAMEPAD_REMOVED:
            find_gamepads();
            break;

        case SDL_EVENT_WINDOW_FOCUS_LOST:
            Keyboards_AllUp();
            break;

        case SDL_EVENT_QUIT:
            QuitGame();
        }
    }
}

#ifdef _WIN32
static bool SDLCALL see_message(void* userdata, MSG* msg) {
    (void)userdata;
    RawKeyboards_Message(msg);
    return true; // SDL goes on with it
}
#endif

static int SDL3_Harness_SeparateKeyboards(void) {
#ifdef _WIN32
    if (RawKeyboards_Begin(SDL3_GetPointerProperty(SDL3_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL))) {
        SDL3_SetWindowsMessageHook(see_message, NULL);
        return 1;
    }
#endif
    return 0;
}

static void SDL3_Harness_SetKeyHandler(void (*handler_func)(void)) {
    gKeyHandler_func = handler_func;
}

static void SDL3_Harness_GetKeyboardState(br_uint_32* buffer) {
    memcpy(buffer, key_state, sizeof(key_state));
}

static int SDL3_Harness_GetMouseButtons(int* pButton1, int* pButton2) {
    if (SDL3_GetMouseFocus() != window) {
        *pButton1 = 0;
        *pButton2 = 0;
        return 0;
    }
    int state = SDL3_GetMouseState(NULL, NULL);
    *pButton1 = state & SDL_BUTTON_LMASK;
    *pButton2 = state & SDL_BUTTON_RMASK;
    return 0;
}

static int SDL3_Harness_GetMousePosition(int* pX, int* pY) {
    int window_width, window_height;
    float fWX, fWY;
    float fX, fY;

    if (SDL3_GetMouseFocus() != window) {
        return 0;
    }
    SDL3_GetWindowSize(window, &window_width, &window_height);

    SDL3_GetMouseState(&fWX, &fWY);
    if (renderer != NULL) {
        // software renderer
        SDL3_RenderCoordinatesFromWindow(renderer, fWX, fWY, &fX, &fY);
    } else {
        // hardware renderer
        // handle case where window is stretched larger than the pixel size
        fX = fWX * (640.0f / window_width);
        fY = fWY * (480.0f / window_height);
    }
    *pX = (int)fX;
    *pY = (int)fY;
    return 0;
}

static int vsync_applied = -1;

// Vsync can be changed while the game runs (MCP parameter vsync). Only called from the thread that draws.
static void apply_vsync(void) {
    int want = gCamTune.vsync >= 0.5;
    bool ok;

    if (want == vsync_applied) {
        return;
    }
    vsync_applied = want;
    ok = gl_context != NULL ? SDL3_GL_SetSwapInterval(want) : SDL3_SetRenderVSync(renderer, want);
    if (!ok) {
        LOG_WARN2("Could not change vsync: %s", SDL3_GetError());
    }
}

// Without vsync: never faster than the game's clock can follow, see WIDE_NO_VSYNC_MIN_FRAME_MS
static void limit_unsynced(void) {
    static Uint32 last;

    while ((Uint32)SDL3_GetTicks() - last < WIDE_NO_VSYNC_MIN_FRAME_MS) {
    }
    last = (Uint32)SDL3_GetTicks();
}

static void limit_fps(void) {
    Uint32 now = SDL3_GetTicks();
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
    last_frame_time = SDL3_GetTicks();
}

static int SDL3_Harness_ShowErrorMessage(char* title, char* message) {
    fprintf(stderr, "%s", message);
    SDL3_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, message, window);
    return 0;
}

static void SDL3_Harness_CreateWindow(const char* title, int width, int height, tHarness_window_type window_type) {
    int window_width, window_height;
    int restore_position = 0;
    SDL_WindowFlags extra_window_flags;

    render_width = width;
    render_height = height;

    window_width = width;
    window_height = height;

    // special case lores and make a bigger window
    if (width == 320 && height == 200) {
        window_width = 640;
        window_height = 480;
    }

    if (!SDL3_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        LOG_PANIC2("SDL_INIT_VIDEO error: %s", SDL3_GetError());
    }

    extra_window_flags = SDL_WINDOW_RESIZABLE;

    if (harness_game_config.start_full_screen) {
        extra_window_flags |= SDL_WINDOW_FULLSCREEN;
    }

    // dethrace-wide: come back the way the window was left (--window / --full-screen win)
    if (!harness_game_config.window_mode_forced && WinState_Load(&win_state)) {
        window_width = win_state.w;
        window_height = win_state.h;
        extra_window_flags &= ~SDL_WINDOW_FULLSCREEN;
        if (win_state.fullscreen) {
            extra_window_flags |= SDL_WINDOW_FULLSCREEN;
        } else if (win_state.maximized) {
            extra_window_flags |= SDL_WINDOW_MAXIMIZED;
        }
        restore_position = 1;
    }

    if (window_type == eWindow_type_opengl) {
        SDL3_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL3_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL3_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);

        window = SDL3_CreateWindow(title,
            window_width, window_height,
            extra_window_flags | SDL_WINDOW_OPENGL);

        if (window == NULL) {
            LOG_PANIC2("Failed to create window: %s", SDL3_GetError());
        }
        gl_context = SDL3_GL_CreateContext(window);

        if (gl_context == NULL) {
            // FIXME: recreate window (perhaps first create a hidden window)
            LOG_WARN2("Failed to create OpenGL core profile: %s. Trying OpenGLES...", SDL3_GetError());
            SDL3_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
            SDL3_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
            SDL3_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
            gl_context = SDL3_GL_CreateContext(window);
        }
        if (gl_context == NULL) {
            LOG_PANIC2("Failed to create OpenGL context: %s", SDL3_GetError());
        }
        vsync_applied = -1;
        apply_vsync();

    } else {
        window = SDL3_CreateWindow(title,
            window_width, window_height,
            extra_window_flags);
        if (window == NULL) {
            LOG_PANIC2("Failed to create window: %s", SDL3_GetError());
        }

        renderer = SDL3_CreateRenderer(window, NULL);
        if (renderer == NULL) {
            LOG_PANIC2("Failed to create renderer: %s", SDL3_GetError());
        }
        vsync_applied = -1;
        apply_vsync();
        SDL3_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
        SDL3_SetRenderLogicalPresentation(renderer, render_width, render_height, SDL_LOGICAL_PRESENTATION_LETTERBOX);

        screen_texture = SDL3_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, height);
        if (screen_texture == NULL) {
            const SDL_PixelFormat* renderer_formats = NULL;
            SDL_PropertiesID renderer_props = SDL3_GetRendererProperties(renderer);
            if (renderer_props) {
                renderer_formats = SDL3_GetPointerProperty(renderer_props, SDL_PROP_RENDERER_TEXTURE_FORMATS_POINTER, NULL);
                if (renderer_formats) {
                    for (Uint32 i = 0; renderer_formats[i] != SDL_PIXELFORMAT_UNKNOWN; i++) {
                        LOG_INFO2("%s\n", SDL3_GetPixelFormatName(renderer_formats[i]));
                    }
                }
            }
            LOG_PANIC2("Failed to create renderer texture (%s)", SDL3_GetError());
        }
        if (!SDL3_SetTextureScaleMode(screen_texture, SDL_SCALEMODE_NEAREST)) {
            LOG_PANIC2("Failed to set texture scale mode: %s", SDL3_GetError());
        }
    }

    if (restore_position && !win_state.fullscreen && !win_state.maximized) {
        SDL_Point title_bar = { win_state.x + win_state.w / 2, win_state.y + 20 };

        // Only if that place is still on a screen (a monitor may be gone since)
        if (SDL3_GetDisplayForPoint(&title_bar) != 0) {
            SDL3_SetWindowPosition(window, win_state.x, win_state.y);
        }
    }
    track_window_state();
    SDL3_HideCursor();

    viewport.x = 0;
    viewport.y = 0;
    viewport.scale_x = 1;
    viewport.scale_y = 1;
}

static void SDL3_Harness_Swap(br_pixelmap* back_buffer) {
    Perf_SwapBegin();

    SDL3_Harness_ProcessWindowMessages();

    apply_vsync();
    if (gl_context != NULL) {
        Perf_SwapPresent();
        SDL3_GL_SwapWindow(window);
    } else {
        uint8_t* src_pixels = back_buffer->pixels;
        uint32_t* dest_pixels;
        int dest_pitch;

        SDL3_LockTexture(screen_texture, NULL, (void**)&dest_pixels, &dest_pitch);
        // The texture's rows may be padded (Windows/Direct3D), and so may the back buffer's:
        // copy row by row instead of assuming both are tightly packed
        for (int y = 0; y < back_buffer->height; y++) {
            uint8_t* src_row = src_pixels + (size_t)y * back_buffer->row_bytes;
            br_uint_32* dest_row = (br_uint_32*)((uint8_t*)dest_pixels + (size_t)y * dest_pitch);
            for (int x = 0; x < back_buffer->width; x++) {
                dest_row[x] = converted_palette[src_row[x]];
            }
        }
        SDL3_UnlockTexture(screen_texture);
        Perf_SwapPresent();
        SDL3_RenderClear(renderer);
        SDL3_RenderTexture(renderer, screen_texture, NULL, NULL);
        SDL3_RenderPresent(renderer);
        last_screen_src = back_buffer;
    }

    if (harness_game_config.fps != 0) {
        limit_fps();
    }
    if (gCamTune.vsync < 0.5) {
        limit_unsynced();
    }
    Perf_SwapEnd();
}

static void SDL3_Harness_PaletteChanged(br_colour entries[256]) {
    for (int i = 0; i < 256; i++) {
        converted_palette[i] = (0xffu << 24 | BR_RED(entries[i]) << 16 | BR_GRN(entries[i]) << 8 | BR_BLU(entries[i]));
    }
    if (last_screen_src != NULL) {
        SDL3_Harness_Swap(last_screen_src);
    }
}

static void SDL3_Harness_GetViewport(int* x, int* y, float* width_multipler, float* height_multiplier) {
    *x = viewport.x;
    *y = viewport.y;
    *width_multipler = viewport.scale_x;
    *height_multiplier = viewport.scale_y;
}

static uint32_t SDL3_Harness_GetTicks(void) {
    return SDL3_GetTicks();
}

static int SDL3_Harness_ShowCursor(int show) {
    if (show) {
        SDL3_ShowCursor();
    } else {
        SDL3_HideCursor();
    }
    return 0;
}

static void* SDL3_Harness_GL_GetProcAddress(const char* name) {
    return SDL3_GL_GetProcAddress(name);
}

static int SDL3_Harness_Platform_Init(tHarness_platform* platform) {
    if (SDL3_LoadSymbols() != 0) {
        return 1;
    }
    platform->ProcessWindowMessages = SDL3_Harness_ProcessWindowMessages;
    platform->GetClipboard = SDL3_Harness_GetClipboard;
    platform->Sleep = SDL3_Delay;
    platform->GetTicks = SDL3_Harness_GetTicks;
    platform->ShowCursor = SDL3_Harness_ShowCursor;
    platform->SetWindowPos = SDL3_Harness_SetWindowPos;
    platform->DestroyWindow = SDL3_Harness_DestroyWindow;
    platform->SetKeyHandler = SDL3_Harness_SetKeyHandler;
    platform->GetKeyboardState = SDL3_Harness_GetKeyboardState;
    platform->SeparateKeyboards = SDL3_Harness_SeparateKeyboards;
    platform->ReadGamepad = SDL3_Harness_ReadGamepad;
    platform->VibrateGamepad = SDL3_Harness_VibrateGamepad;
    platform->GetMousePosition = SDL3_Harness_GetMousePosition;
    platform->GetMouseButtons = SDL3_Harness_GetMouseButtons;
    platform->ShowErrorMessage = SDL3_Harness_ShowErrorMessage;

    platform->CreateWindow_ = SDL3_Harness_CreateWindow;
    platform->Swap = SDL3_Harness_Swap;
    platform->PaletteChanged = SDL3_Harness_PaletteChanged;
    platform->GL_GetProcAddress = SDL3_Harness_GL_GetProcAddress;
    platform->GetViewport = SDL3_Harness_GetViewport;
    return 0;
};

const tPlatform_bootstrap SDL3_bootstrap = {
    "sdl3",
    "SDL3 video backend (libsdl.org)",
    ePlatform_cap_software | ePlatform_cap_opengl,
    SDL3_Harness_Platform_Init,
};
