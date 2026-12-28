// The list of keyboards and controllers. Who plays with which is tested in the game itself (seatinputtest.c)

#include "harness/devices.h"
#include "test.h"

#include <string.h>

void Test_Devices(void) {
    static char handles[DEVICES_MAX + 2]; // only their addresses count
    char long_name[200];
    int first;
    int second;
    int again;
    int i;

    Devices_Clear();
    CHECK(Devices_Count() == 0);
    CHECK(Devices_FirstGamepad() == 0);
    CHECK(Devices_At(0) == NULL && Devices_At(-1) == NULL);

    first = Devices_Plugged(eDevice_gamepad, &handles[0], "Pad");
    second = Devices_Plugged(eDevice_gamepad, &handles[1], NULL);
    CHECK(first != 0 && second != 0 && first != second);
    CHECK(Devices_Plugged(eDevice_gamepad, &handles[0], "Pad") == first); // known already
    CHECK(Devices_Count() == 2);
    CHECK(strcmp(Devices_Get(first)->name, "Pad") == 0);
    CHECK(strcmp(Devices_Get(second)->name, "Controller") == 0);
    CHECK(Devices_FirstGamepad() == first);

    // One that comes back is a new device
    Devices_Unplugged(eDevice_gamepad, &handles[0]);
    CHECK(!Devices_Get(first)->connected);
    CHECK(Devices_FirstGamepad() == second);
    again = Devices_Plugged(eDevice_gamepad, &handles[0], "Pad");
    CHECK(again != first && again != second);
    CHECK(Devices_FirstGamepad() == second);

    // A name that is too long is cut
    memset(long_name, 'x', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';
    i = Devices_Plugged(eDevice_keyboard, &handles[2], long_name);
    CHECK(strlen(Devices_Get(i)->name) == sizeof(Devices_Get(i)->name) - 1);

    // Full: only one that is gone makes room
    Devices_Clear();
    for (i = 0; i < DEVICES_MAX; i++) {
        CHECK(Devices_Plugged(eDevice_gamepad, &handles[i], "Pad") != 0);
    }
    CHECK(Devices_Plugged(eDevice_gamepad, &handles[DEVICES_MAX], "Pad") == 0);
    first = Devices_At(3)->id;
    second = Devices_At(4)->id;
    Devices_Unplugged(eDevice_gamepad, &handles[3]);
    again = Devices_Plugged(eDevice_gamepad, &handles[DEVICES_MAX], "New");
    CHECK(again != 0);
    CHECK(Devices_Count() == DEVICES_MAX);
    CHECK(Devices_Get(first) == NULL);
    CHECK(Devices_At(3)->id == second); // the others keep their order
    CHECK(Devices_At(DEVICES_MAX - 1)->id == again);
    Devices_Clear();
}
