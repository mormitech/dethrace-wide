// dethrace-wide: the list of keyboards and controllers (devices.h)

#include "harness/devices.h"
#include "harness/text.h"

#include "harness/trace.h"
#include <string.h>

static tDevice gDevices[DEVICES_MAX];
static int gDevice_count;
static int gLast_id;

static tDevice* Find(int pKind, void* pHandle) {
    int i;

    for (i = 0; i < gDevice_count; i++) {
        if (gDevices[i].connected && gDevices[i].kind == pKind && gDevices[i].handle == pHandle) {
            return &gDevices[i];
        }
    }
    return NULL;
}

static int NumberTaken(int pKind, int pNumber) {
    int i;

    for (i = 0; i < gDevice_count; i++) {
        if (gDevices[i].connected && gDevices[i].kind == pKind && gDevices[i].number == pNumber) {
            return 1;
        }
    }
    return 0;
}

int Devices_Plugged(int pKind, void* pHandle, const char* pName) {
    tDevice* d = Find(pKind, pHandle);
    int i;
    int number = 1;

    if (d != NULL) {
        return d->id;
    }
    if (gDevice_count == DEVICES_MAX) {
        /* the one that has been gone longest makes room; the order stays */
        for (i = 0; i < gDevice_count && gDevices[i].connected; i++) {
        }
        if (i == gDevice_count) {
            LOG_WARN("no room for %s", pName != NULL ? pName : "a device");
            return 0;
        }
        memmove(&gDevices[i], &gDevices[i + 1], (gDevice_count - i - 1) * sizeof(tDevice));
        gDevice_count--;
    }
    while (NumberTaken(pKind, number)) {
        number++;
    }
    d = &gDevices[gDevice_count++];
    memset(d, 0, sizeof(*d));
    d->number = number;
    d->id = ++gLast_id;
    d->kind = pKind;
    d->connected = 1;
    d->handle = pHandle;
    Text_Copy(d->name, sizeof(d->name), pName != NULL && pName[0] != '\0' ? pName : pKind == eDevice_gamepad ? "Controller"
                                                                                                             : "Keyboard");
    LOG_INFO("%s connected: %s (device %d)", pKind == eDevice_gamepad ? "Game controller" : "Keyboard", d->name, d->id);
    return d->id;
}

int Devices_PluggedByKey(void* pHandle) {
    int id = Devices_Plugged(eDevice_keyboard, pHandle, NULL);
    tDevice* d = Find(eDevice_keyboard, pHandle);

    if (d != NULL) {
        d->by_key = 1;
    }
    return id;
}

void Devices_Unplugged(int pKind, void* pHandle) {
    tDevice* d = Find(pKind, pHandle);

    if (d != NULL) {
        LOG_INFO("%s disconnected (device %d)", d->name, d->id);
        d->connected = 0;
        d->handle = NULL;
    }
}

void Devices_Clear(void) {

    gDevice_count = 0;
    gLast_id = 0;
}

int Devices_Count(void) {

    return gDevice_count;
}

const tDevice* Devices_At(int pIndex) {

    return pIndex >= 0 && pIndex < gDevice_count ? &gDevices[pIndex] : NULL;
}

const tDevice* Devices_Get(int pId) {
    int i;

    for (i = 0; i < gDevice_count; i++) {
        if (gDevices[i].id == pId) {
            return &gDevices[i];
        }
    }
    return NULL;
}

int Devices_FirstGamepad(void) {
    int i;

    for (i = 0; i < gDevice_count; i++) {
        if (gDevices[i].connected && gDevices[i].kind == eDevice_gamepad) {
            return gDevices[i].id;
        }
    }
    return 0;
}

int Devices_ReadGamepad(int pId, tHarness_gamepad* pState) {
    const tDevice* d = Devices_Get(pId);

    if (d == NULL || !d->connected || d->kind != eDevice_gamepad || gHarness_platform.ReadGamepad == NULL) {
        return 0;
    }
    return gHarness_platform.ReadGamepad(d->handle, pState);
}

int Devices_ReadKeyboard(int pId, br_uint_32* pBits) {
    const tDevice* d = Devices_Get(pId);

    memset(pBits, 0, 32);
    if (d == NULL || !d->connected || d->kind != eDevice_keyboard) {
        return 0;
    }
    if (gHarness_platform.ReadKeyboard != NULL) {
        gHarness_platform.ReadKeyboard(d->handle, pBits);
    } else {
        gHarness_platform.GetKeyboardState(pBits);
    }
    return 1;
}

void Devices_Vibrate(int pId, float pLow, float pHigh, unsigned int pMs) {
    const tDevice* d = Devices_Get(pId);

    if (d != NULL && d->connected && d->kind == eDevice_gamepad && gHarness_platform.VibrateGamepad != NULL) {
        gHarness_platform.VibrateGamepad(d->handle, pLow, pHigh, pMs);
    }
}
