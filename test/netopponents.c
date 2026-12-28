// The computer's cars in a network game: in messages they have a player ID of their own

#include "common/netopponents.h"
#include "common/globvars.h"
#include "common/globvrpb.h"
#include "common/opponent.h"
#include "test.h"

void Test_NetOpponents(void) {
    static tCar_spec opponents[2];
    static tCar_spec cop;
    int cops_before = gNumber_of_cops_before_faffage;
    int i;

    gNumber_of_net_players = 0;
    gProgram_state.AI_vehicles.number_of_opponents = 2;
    for (i = 0; i < 2; i++) {
        opponents[i].car_ID = eVehicle_opponent << 8 | i;
        gProgram_state.AI_vehicles.opponents[i].car_spec = &opponents[i];
    }
    gNumber_of_cops_before_faffage = 1;
    cop.car_ID = eVehicle_rozzer << 8;
    gProgram_state.AI_vehicles.cops[0].car_spec = &cop;

    // there and back; up to 1.2.3 none was ever found
    CHECK(NetOpponents_CarFromID(NetOpponents_IDOfCar(&opponents[0])) == &opponents[0]);
    CHECK(NetOpponents_CarFromID(NetOpponents_IDOfCar(&opponents[1])) == &opponents[1]);
    CHECK(NetOpponents_CarFromID(NetOpponents_IDOfCar(&cop)) == &cop);

    // IDs that are none of them, as nonsense from the network can have
    CHECK(NetOpponents_CarFromID(0) == NULL);
    CHECK(NetOpponents_CarFromID((tPlayer_ID)-1) == NULL);
    CHECK(NetOpponents_CarFromID((tPlayer_ID) - (eVehicle_opponent << 8 | 2)) == NULL);
    CHECK(NetOpponents_CarFromID((tPlayer_ID) - (eVehicle_rozzer << 8 | 1)) == NULL);
    CHECK(NetOpponents_CarFromID((tPlayer_ID)-0x10000) == NULL);
    CHECK(NetOpponents_CarFromID(0x40000000u) == NULL); // a player
    CHECK(NetOpponents_CarFromID(0x80000000u) == NULL);

    gProgram_state.AI_vehicles.number_of_opponents = 0;
    gNumber_of_cops_before_faffage = cops_before;
}
