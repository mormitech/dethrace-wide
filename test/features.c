#include "harness/features.h"
#include "test.h"

// Which versions count as final, and that the player's choice wins

void Test_Features(void) {

    CHECK(Feature_IsFinalVersion("v1.2.3"));
    CHECK(Feature_IsFinalVersion("1.2.3"));
    CHECK(Feature_IsFinalVersion("v10.20.30"));
    CHECK(!Feature_IsFinalVersion("v1.2.3-beta.4"));
    CHECK(!Feature_IsFinalVersion("v1.2.3-5-gabcdef0"));
    CHECK(!Feature_IsFinalVersion("v1.2"));
    CHECK(!Feature_IsFinalVersion("v1.2."));
    CHECK(!Feature_IsFinalVersion("v1..3"));
    CHECK(!Feature_IsFinalVersion("unknown"));
    CHECK(!Feature_IsFinalVersion(""));

    CHECK(Feature_On(eFeature_new_game_types)); // part of the final versions since 1.2.2
    CHECK(Feature_Set("NewGameTypes", 0));
    CHECK(!Feature_On(eFeature_new_game_types));
    CHECK(Feature_Set("newgametypes", 1)); // big and small letters are the same
    CHECK(Feature_On(eFeature_new_game_types));
    CHECK(!Feature_Set("NoSuchFeature", 1));
}
