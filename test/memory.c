#include "brender.h"
#include "common/network.h"
#include "common/piping.h"
#include "test.h"

#include <stddef.h>

// The other two errors of 1.2.2: a table that was too short, and a pointer to memory that was given back

void Test_Memory(void) {
    int type;

    // Every message is in the table. With AddressSanitizer a too short one is found here by itself
    CHECK(sizeof(gRace_only_flags) / sizeof(gRace_only_flags[0]) > NETMSGID_WEATHER);
    for (type = 0; type <= NETMSGID_NONE; type++) {
        CHECK(gRace_only_flags[type] == 0 || gRace_only_flags[type] == 1);
    }
    CHECK(gRace_only_flags[NETMSGID_MECHANICS] == 1);
    CHECK(gRace_only_flags[NETMSGID_CHAT] == 0);
    CHECK(gRace_only_flags[NETMSGID_WEATHER] == 0);

    // After a race: both point to the same memory, and it is gone
    BrBegin();
    gModel_geometry_space = BrMemAllocate(1000, BR_MEMORY_APPLICATION);
    gSmudge_space = (tPipe_smudge_data*)gModel_geometry_space;
    CHECK(gModel_geometry_space != NULL);
    DisposePiping();
    CHECK(gModel_geometry_space == NULL);
    CHECK(gSmudge_space == NULL);
    DisposePiping(); // twice does no harm
    BrEnd();
}
