// dethrace-wide: which keys are down on each keyboard, for several players with a keyboard each

#include "harness/keyboards.h"

#include "harness/devices.h"
#include "harness/trace.h"
#include <string.h>

#define KEYBOARDS_MAX 8

static struct {
    void* handle; /* NULL = free */
    br_uint_32 keys[8];
} gKeyboards[KEYBOARDS_MAX];

static int gSeparate;

static int Find(void* pHandle) {
    int i;

    for (i = 0; i < KEYBOARDS_MAX; i++) {
        if (gKeyboards[i].handle == pHandle) {
            return i;
        }
    }
    return -1;
}

static void Read(void* pHandle, br_uint_32* pBits) {
    int i = pHandle != NULL ? Find(pHandle) : -1;

    if (i >= 0) {
        memcpy(pBits, gKeyboards[i].keys, sizeof(gKeyboards[i].keys));
    } else {
        memset(pBits, 0, sizeof(gKeyboards[0].keys));
    }
}

int Keyboards_Separate(void) {

    if (!gSeparate && gHarness_platform.SeparateKeyboards != NULL && gHarness_platform.SeparateKeyboards()) {
        gSeparate = 1;
        gHarness_platform.ReadKeyboard = Read;
        Devices_Unplugged(eDevice_keyboard, NULL); /* the one that was all of them */
        LOG_INFO("each keyboard counts for itself");
    }
    return gSeparate;
}

void Keyboards_Key(void* pHandle, int pScan_code, int pDown) {
    int i;

    if (!gSeparate || pHandle == NULL || pScan_code <= 0 || pScan_code > 255) {
        return;
    }
    i = Find(pHandle);
    if (i < 0) {
        if (!pDown) {
            return; /* pressed before we listened */
        }
        i = Find(NULL);
        if (i < 0 || Devices_PluggedByKey(pHandle) == 0) {
            return;
        }
        memset(&gKeyboards[i], 0, sizeof(gKeyboards[i]));
        gKeyboards[i].handle = pHandle;
    }
    if (pDown) {
        gKeyboards[i].keys[pScan_code >> 5] |= 1u << (pScan_code & 31);
    } else {
        gKeyboards[i].keys[pScan_code >> 5] &= ~(1u << (pScan_code & 31));
    }
}

void Keyboards_AllUp(void) {
    int i;

    for (i = 0; i < KEYBOARDS_MAX; i++) {
        memset(gKeyboards[i].keys, 0, sizeof(gKeyboards[i].keys));
    }
}

void Keyboards_Unplugged(void* pHandle) {
    int i = pHandle != NULL ? Find(pHandle) : -1;

    if (i >= 0) {
        Devices_Unplugged(eDevice_keyboard, pHandle);
        memset(&gKeyboards[i], 0, sizeof(gKeyboards[i]));
    }
}
