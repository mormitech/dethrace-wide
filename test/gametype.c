// The rules of the new game types that can be asked without a race

#include "common/gametype.h"
#include "common/globvars.h"
#include "common/globvrpb.h"
#include "common/netgame.h"
#include "harness/features.h"
#include "test.h"

#include <stdlib.h>
#include <string.h>

static tNet_game_details gGame;

static void Play(tNet_game_type pType) {

    gGame.type = pType;
    gCurrent_net_game = &gGame;
    gNet_mode = eNet_mode_host;
}

void Test_GameType(void) {
    int type;
    int left;
    int lives;

    Feature_Set("NewGameTypes", 0);
    CHECK(GameType_Count() == eNet_game_type_race);
    Feature_Set("NewGameTypes", 1);
    CHECK(GameType_Count() == eNet_game_type_count);

    // A new type borrows from one of the original's, which is its own
    for (type = 0; type < eNet_game_type_count; type++) {
        CHECK(GameType_Original(type) < eNet_game_type_race);
        CHECK(GameType_Original(GameType_Original(type)) == GameType_Original(type));
    }
    for (type = eNet_game_type_race; type < eNet_game_type_count; type++) {
        CHECK(GameType_Name(type) != NULL && GameType_Name(type)[0] != '\0');
        CHECK(GameType_Description(type) != NULL && GameType_Description(type)[0] != '\0');
    }

    // Without a game none of them is on
    gNet_mode = eNet_mode_none;
    gCurrent_net_game = NULL;
    CHECK(!GameType_Is(eNet_game_type_race) && !GameType_IsTeam() && !GameType_WithOpponents());
    CHECK(GameType_WithCops() == 0);

    Play(eNet_game_type_race);
    CHECK(GameType_InOrder() && GameType_WithOpponents() && !GameType_IsTeam());
    Play(eNet_game_type_clean_streets);
    CHECK(GameType_IsTeam() && !GameType_ScoreForWrecks() && !GameType_WithOpponents());
    Play(eNet_game_type_wreck_opponents);
    CHECK(GameType_IsTeam() && GameType_WithOpponents() && GameType_ScoreForWrecks() && GameType_WithCops() == 0);
    Play(eNet_game_type_against_cops);
    CHECK(GameType_IsTeam() && GameType_Hunt() && GameType_WithCops() > 0 && !GameType_WithOpponents());
    Play(eNet_game_type_police_king);
    CHECK(GameType_IsTeam() && GameType_Hunt() && GameType_WithCops() > 0);
    CHECK_NEAR(GameType_FriendlyFire(), 0.1, 0.0001);
    Play(eNet_game_type_carnage);
    CHECK(!GameType_IsTeam() && !GameType_InOrder() && !GameType_WithOpponents() && GameType_WithCops() == 0);
    CHECK_NEAR(GameType_FriendlyFire(), 1.0, 0.0001);

    // Laps: the player's number, else the track's, and never less than one
    Play(eNet_game_type_race);
    gCurrent_race.total_laps = 3;
    gGame.options.race_end_target = 5;
    CHECK(GameType_Laps() == 5);
    gGame.options.race_end_target = 0;
    CHECK(GameType_Laps() == 3);
    gCurrent_race.total_laps = 0;
    CHECK(GameType_Laps() == 1);
    GameType_ChooseLaps(-1);
    CHECK(GameType_ChosenLaps() == 0);
    GameType_ChooseLaps(1000);
    CHECK(GameType_ChosenLaps() == 99);
    GameType_ChooseLaps(0);

    // What the other computers are told about the team arrives as it was; -1 lives are any number
    for (left = 0; left <= 600; left += 200) {
        for (lives = -1; lives <= 18; lives++) {
            gTeam_left = left;
            gTeam_lives = lives;
            type = GameType_TeamStatus();
            gTeam_left = gTeam_lives = 1234;
            GameType_SetTeamStatus(type);
            CHECK(gTeam_left == left && gTeam_lives == lives);
        }
    }

    // The king's armour: small hits add up, and none is lost. A part that does not exist is not hit
    gNumber_of_net_players = 1;
    left = 0;
    for (type = 0; type < 100; type++) {
        left += GameType_KingsArmour(0, 4.0f);
    }
    CHECK(left > 180 && left <= 200);
    CHECK(GameType_KingsArmour(-1, 100.0f) == 0);
    CHECK(GameType_KingsArmour(1000, 100.0f) == 0);

    gNumber_of_net_players = 0;
    gNet_mode = eNet_mode_none;
    gCurrent_net_game = NULL;
}
