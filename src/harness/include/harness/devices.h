#ifndef HARNESS_DEVICES_H
#define HARNESS_DEVICES_H

/* dethrace-wide: every keyboard and controller at this computer. The platform layer (SDL) says what is plugged in and out; the game asks here.
   Which player uses which device is decided in common/seatinput.c. */

#include "harness/hooks.h"

#define DEVICES_MAX 16

enum {
    eDevice_keyboard = 1,
    eDevice_gamepad = 2,
};

typedef struct {
    int id; /* 1, 2, 3 ... in the order of plugging in; never used again, also not when the same thing comes back */
    int kind;
    int connected;
    int number; /* controller 1, 2 ... and keyboard 1, 2 ...: the lowest that was free when it was plugged in. One that comes back gets its number again */
    int by_key; /* a keyboard that is known since its first key press: that press counts */
    char name[64];
    void* handle; /* what the platform layer knows it by */
} tDevice;

/* For the platform layer. A handle that is known already gives its id again. 0 = no room */
int Devices_Plugged(int pKind, void* pHandle, const char* pName);
int Devices_PluggedByKey(void* pHandle); /* a keyboard, see keyboards.h */
void Devices_Unplugged(int pKind, void* pHandle);
/* For tests: forgets everything */
void Devices_Clear(void);

/* pIndex 0 .. Devices_Count() - 1, in the order of plugging in; also those that are gone, until their room is needed */
int Devices_Count(void);
const tDevice* Devices_At(int pIndex);
/* NULL if there is no such device any more */
const tDevice* Devices_Get(int pId);
/* The controller that was plugged in first and is still there, 0 = none */
int Devices_FirstGamepad(void);

/* The state of a controller; 0 if it is gone or is none */
int Devices_ReadGamepad(int pId, tHarness_gamepad* pState);
/* The keys of a keyboard, one bit per key (32 bytes). A platform that cannot tell keyboards apart has one device for all of them. */
int Devices_ReadKeyboard(int pId, br_uint_32* pBits);
/* Heavy (low) and light (high) motor, 0..1, for some milliseconds. Does nothing if the controller cannot. */
void Devices_Vibrate(int pId, float pLow, float pHigh, unsigned int pMs);

#endif
