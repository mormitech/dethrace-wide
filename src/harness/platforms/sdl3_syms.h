#ifndef sdl3_syms_h
#define sdl3_syms_h

#include <SDL3/SDL.h>

#ifdef _WIN32
#define FOREACH_SDL3_WINDOWS_SYM(X) X(SetWindowsMessageHook, void, (SDL_WindowsMessageHook, void*))
#else
#define FOREACH_SDL3_WINDOWS_SYM(X)
#endif

#define FOREACH_SDL3_SYM(X)                                                                             \
    X(free, void, (void *))                                                                             \
    X(GetClipboardText, char*, (void))                                                                  \
    X(Init, bool, (Uint32))                                                                             \
    X(Quit, void, (void))                                                                               \
    X(Delay, void, (Uint32))                                                                            \
    X(GetTicks, Uint64, (void))                                                                         \
    X(GetError, const char*, (void))                                                                    \
    X(GetPointerProperty, void*, (SDL_PropertiesID, const char*, void*))                                \
    X(PollEvent, bool, (SDL_Event*))                                                                    \
    X(ShowSimpleMessageBox, bool, (SDL_MessageBoxFlags flags, const char*, const char *, SDL_Window*))  \
    X(CreateWindow, SDL_Window*, (const char*, int, int, SDL_WindowFlags))                              \
    X(DestroyWindow, void, (SDL_Window*))                                                               \
    X(GetWindowFlags, SDL_WindowFlags, (SDL_Window*))                                                   \
    X(GetPrefPath, char*, (const char *, const char *))                                                 \
    X(GetWindowID, SDL_WindowID, (SDL_Window*))                                                         \
    X(GetWindowSize, bool, (SDL_Window*, int*, int*))                                                   \
    X(HideCursor, bool, (void))                                                                         \
    X(GetWindowPosition, bool, (SDL_Window*, int*, int*))                                               \
    X(SetWindowPosition, bool, (SDL_Window*, int, int))                                                 \
    X(MaximizeWindow, bool, (SDL_Window*))                                                              \
    X(GetDisplayForPoint, SDL_DisplayID, (const SDL_Point*))                                            \
    X(SetWindowFullscreen, bool, (SDL_Window*, bool))                                                   \
    X(SetWindowSize, bool, (SDL_Window*, int, int))                                                     \
    X(CreateRenderer, SDL_Renderer*, (SDL_Window*, const char*))                                        \
    X(RenderClear, bool, (SDL_Renderer*))                                                               \
    X(RenderTexture, bool, (SDL_Renderer*, SDL_Texture*, const SDL_FRect*, const SDL_FRect*))           \
    X(RenderPresent, bool, (SDL_Renderer*))                                                             \
    X(RenderCoordinatesFromWindow, bool, (SDL_Renderer*, float, float, float*, float*))                 \
    X(GetRendererName, const char*, (SDL_Renderer*))                                                    \
    X(GetRendererProperties, SDL_PropertiesID, (SDL_Renderer*))                                         \
    X(SetRenderLogicalPresentation, bool, (SDL_Renderer*, int, int, SDL_RendererLogicalPresentation))   \
    X(SetRenderDrawBlendMode, bool, (SDL_Renderer*, SDL_BlendMode))                                     \
    X(SetRenderVSync, bool, (SDL_Renderer*, int))                                                       \
    X(CreateTexture, SDL_Texture*, (SDL_Renderer*, SDL_PixelFormat, SDL_TextureAccess, int, int))       \
    X(SetTextureScaleMode, bool, (SDL_Texture*, SDL_ScaleMode))                                         \
    X(LockTexture, bool, (SDL_Texture*, const SDL_Rect*, void**, int*))                                 \
    X(UnlockTexture, void, (SDL_Texture*))                                                              \
    X(GetMouseFocus, SDL_Window*, (void))                                                               \
    X(GetMouseState, SDL_MouseButtonFlags, (float*, float*))                                            \
    X(ShowCursor, bool, (void))                                                                         \
    X(GetPixelFormatName, const char*, (SDL_PixelFormat))                                               \
    X(GetScancodeName, const char *, (SDL_Scancode))                                                    \
    X(GL_CreateContext, SDL_GLContext, (SDL_Window*))                                                   \
    X(GL_GetProcAddress, SDL_FunctionPointer, (const char*))                                            \
    X(GL_SetAttribute, bool, (SDL_GLAttr, int))                                                         \
    X(GL_SetSwapInterval, bool, (int))                                                                  \
    X(GL_SwapWindow, bool, (SDL_Window*))                                                               \
    X(GetGamepads, SDL_JoystickID*, (int*))                                                             \
    X(OpenGamepad, SDL_Gamepad*, (SDL_JoystickID))                                                      \
    X(CloseGamepad, void, (SDL_Gamepad*))                                                               \
    X(GetGamepadID, SDL_JoystickID, (SDL_Gamepad*))                                                     \
    X(GetGamepadName, const char*, (SDL_Gamepad*))                                                      \
    X(GamepadConnected, bool, (SDL_Gamepad*))                                                           \
    X(RumbleGamepad, bool, (SDL_Gamepad*, Uint16, Uint16, Uint32))                                      \
    X(GetGamepadButton, bool, (SDL_Gamepad*, SDL_GamepadButton))                                        \
    X(GetWindowProperties, SDL_PropertiesID, (SDL_Window*))                                              \
    X(GetGamepadAxis, Sint16, (SDL_Gamepad*, SDL_GamepadAxis))                                           \
    FOREACH_SDL3_WINDOWS_SYM(X)

#endif /* sdl3_syms_h */
