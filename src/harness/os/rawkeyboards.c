// dethrace-wide: tells several keyboards apart on Windows, which SDL2 cannot

#include "harness/keyboards.h"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

/* What no device is behind: remote desktop, the keyboard on the screen, programs that press keys */
#define NO_DEVICE ((void*)(INT_PTR) - 1)

#ifndef RIDEV_DEVNOTIFY
#define RIDEV_DEVNOTIFY 0x00002000
#endif
#ifndef WM_INPUT_DEVICE_CHANGE
#define WM_INPUT_DEVICE_CHANGE 0x00FE
#endif
#define DEVICE_REMOVED 2 /* GIDC_REMOVAL */

int RawKeyboards_Begin(void* pWindow) {
    RAWINPUTDEVICE keyboard;

    keyboard.usUsagePage = 1;
    keyboard.usUsage = 6;
    keyboard.dwFlags = RIDEV_DEVNOTIFY; /* without RIDEV_NOLEGACY: all normal messages come as before */
    keyboard.hwndTarget = (HWND)pWindow;
    return pWindow != NULL && RegisterRawInputDevices(&keyboard, 1, sizeof(keyboard));
}

void RawKeyboards_Message(const void* pMessage) {
    const MSG* message = pMessage;
    RAWINPUT input;
    const RAWKEYBOARD* key = &input.data.keyboard;
    UINT size = sizeof(input);

    if (message->message == WM_INPUT_DEVICE_CHANGE) {
        if (message->wParam == DEVICE_REMOVED) {
            Keyboards_Unplugged((void*)message->lParam);
        }
        return;
    }
    if (message->message != WM_INPUT
        || GetRawInputData((HRAWINPUT)message->lParam, RID_INPUT, &input, &size, sizeof(RAWINPUTHEADER)) == (UINT)-1
        || input.header.dwType != RIM_TYPEKEYBOARD) {
        return;
    }
    /* 0xff: too many keys at once, or the shift that the arrow keys send along. E1: Pause */
    if (key->MakeCode == 0 || key->MakeCode >= 0x80 || key->VKey == 0xff || (key->Flags & RI_KEY_E1)) {
        return;
    }
    Keyboards_Key(input.header.hDevice != NULL ? (void*)input.header.hDevice : NO_DEVICE,
        key->MakeCode | (key->Flags & RI_KEY_E0 ? 0x80 : 0), !(key->Flags & RI_KEY_BREAK));
}

#else

int RawKeyboards_Begin(void* pWindow) {
    (void)pWindow;
    return 0;
}

void RawKeyboards_Message(const void* pMessage) {
    (void)pMessage;
}

#endif
