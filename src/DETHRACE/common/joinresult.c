// dethrace-wide: the screen after a race with several players: the points, and what comes next

#include "displays.h"
#include "gametype.h"
#include "globvars.h"
#include "globvrpb.h"
#include "graphics.h"
#include "harness/text.h"
#include "joinparts.h"
#include "netgame.h"
#include "seatinput.h"
#include "session.h"
#include "sound.h"
#include "structur.h"
#include <stdio.h>
#include <string.h>

#ifdef DETHRACE_FIX_BUGS

enum { eEnd_next,
    eEnd_same,
    eEnd_other_game,
    eEnd_leave,
    eEnd_count };

// The players by their points, the best first
static void SortPlayers(int* pOrder) {
    int i, k, p;

    for (i = 0; i < gNumber_of_net_players; i++) {
        p = i;
        for (k = i; k > 0 && gNet_players[pOrder[k - 1]].games_score < gNet_players[p].games_score; k--) {
            pOrder[k] = pOrder[k - 1];
        }
        pOrder[k] = p;
    }
}

static void RightText(int pRight, int pY, int pColour, const char* pText) {

    Join_Text(pRight - Join_TextWidth(pText), pY, pColour, pText);
}

static void DrawTable(const int* pOrder) {
    const tNet_game_player_info* p;
    char s[64];
    int i, y, colour, seat;

    y = INSIDE_TOP + 8;
    Join_Text(INSIDE_LEFT + 22, y, GREY, "PLAYER");
    RightText(INSIDE_LEFT + 152, y, GREY, "THIS RACE");
    RightText(INSIDE_LEFT + 196, y, GREY, "POINTS");
    RightText(INSIDE_LEFT + 242, y, GREY, "WON");
    for (i = 0; i < gNumber_of_net_players; i++) {
        p = &gNet_players[pOrder[i]];
        seat = Session_SeatOfPlayer(pOrder[i]);
        colour = seat < 0 ? GREY : Split_PlayersColour(seat, gCurrent_palette);
        y = INSIDE_TOP + 20 + i * 13;
        BrPixelmapRectangleFill(gBack_screen, INSIDE_LEFT + 7, y - 2, 11, 11, colour);
        snprintf(s, sizeof(s), "%d", seat + 1);
        TransBrPixelmapText(gBack_screen, INSIDE_LEFT + 7 + (11 - Join_TextWidth(s)) / 2, y, 0, gFont_7, s);
        snprintf(s, sizeof(s), "%.12s", p->player_name);
        Join_Text(INSIDE_LEFT + 22, y, pOrder[i] == Net_RaceWinner() || Net_RaceWinner() == eRace_everybody_won ? GREEN : WHITE, s);
        if (Seat_IsGone(seat)) {
            RightText(INSIDE_LEFT + 152, y, GREY, "LEFT");
        } else {
            snprintf(s, sizeof(s), "+%d", Net_RacePoints(pOrder[i]));
            RightText(INSIDE_LEFT + 152, y, WHITE, s);
        }
        snprintf(s, sizeof(s), "%d", p->games_score);
        RightText(INSIDE_LEFT + 196, y, WHITE, s);
        snprintf(s, sizeof(s), "%d OF %d", p->won, p->played);
        RightText(INSIDE_LEFT + 242, y, WHITE, s);
    }
}

static void DrawEndChoices(int pFirst, int pChoice, int pNext) {
    char s[eEnd_count][64];
    int i, y;

    snprintf(s[eEnd_next], sizeof(s[0]), "NEXT TRACK: %s", gRace_list[pNext].name);
    snprintf(s[eEnd_same], sizeof(s[0]), "AGAIN: %s", gRace_list[gJoin_played].name);
    Text_Copy(s[eEnd_other_game], sizeof(s[eEnd_other_game]), "OTHER GAME OR CARS");
    Text_Copy(s[eEnd_leave], sizeof(s[eEnd_leave]), "MAIN MENU");
    for (i = pFirst; i < eEnd_count; i++) {
        y = INSIDE_TOP + 80 + i * 13;
        while (Join_TextWidth(s[i]) > INSIDE_RIGHT - INSIDE_LEFT - 34) {
            s[i][strlen(s[i]) - 1] = '\0';
        }
        if (i == pChoice) {
            Join_Frame(INSIDE_LEFT + 6, y - 3, INSIDE_RIGHT - 6, y + 10, GREEN);
        }
        Join_Text(INSIDE_LEFT + 22, y, i == pChoice ? WHITE : GREY, s[i]);
    }
}

// Those who have left are no longer among the players
static void ForgetGone(void) {
    int i;

    for (i = 0; i < gSeat_count; i++) {
        if (Seat_IsGone(i) && gJoin[i].device != 0) {
            Join_Leave(i);
        }
    }
    Join_CloseGaps();
}

// The next race without them is a new game of the same kind
static void GoOnWithoutGone(void) {
    const tNet_game_player_info* p;
    int i, n = 0;

    gJoin_game.type = gCurrent_net_game->type;
    gJoin_game.options = gCurrent_net_game->options;
    gJoin_game.race = gProgram_state.current_race_index;
    for (i = 0; i < gSeat_count; i++) {
        if (Seat_IsGone(i)) {
            continue;
        }
        p = &gNet_players[Session_PlayerOfSeat(i)];
        snprintf(gJoin_game.names[n], sizeof(gJoin_game.names[n]), "%s", p->player_name);
        gJoin_game.keys[n] = eKeys_all;
        gJoin_game.device[n] = SeatInput_Device(i, &gJoin_game.keys[n]);
        gJoin_game.cars[n] = Session_CarOfSeat(i);
        gJoin_game.points[n] = p->games_score;
        gJoin_game.won[n] = p->won;
        gJoin_game.played[n] = p->played;
        n++;
    }
    gJoin_game.count = n;
    gJoin_game.carry = 1;
    gJoin_game.pending = 1;
    gProgram_state.prog_status = eProg_idling;
}

int JoinScreen_EndOfRace(void) {
    int order[COUNT_OF(gNet_players)];
    int winner = Net_RaceWinner();
    int first = Seat_CountHere() < 2 ? eEnd_other_game : eEnd_next; // alone there is no next race
    int choice = first;
    int next = gProgram_state.current_race_index;
    int done = 0;
    unsigned pressed;
    char title[64];
    int n;

    if (gSeat_count < 2 || gNet_mode == eNet_mode_none || Session_IsOnline() || gProgram_state.prog_status != eProg_game_ongoing) {
        return 0;
    }
    if (next < 0 || next >= gNumber_of_races) {
        next = PickNetRace(gJoin_played, gCurrent_net_game->options.race_sequence_type);
    }
    SortPlayers(order);
    if (winner >= 0) {
        snprintf(title, sizeof(title), "%.12s WINS", gNet_players[winner].player_name);
    } else {
        Text_Copy(title, sizeof(title), winner == eRace_everybody_won ? "YOU HAVE WON" : winner == eRace_nobody_won ? GameType_IsTeam() ? "YOU HAVE LOST" : "NOBODY WINS"
                                                                                                                    : "RACE ENDED");
    }
    Join_OpenScreen();
    while (!done) {
        Join_ReadSources();
        for (n = 0; n < COUNT_OF(gSources) && !done; n++) { // everybody can choose
            pressed = Join_Pressed(n);
            if (pressed & eMenu_ok) {
                DRS3StartSound(gEffects_outlet, 3004);
                done = 1;
            } else if (pressed & (eMenu_up | eMenu_down)) {
                DRS3StartSound(gEffects_outlet, 3000);
                choice += pressed & eMenu_down ? 1 : -1;
                choice = choice < first ? eEnd_count - 1 : choice >= eEnd_count ? first
                                                                                : choice;
            } else if ((pressed & (eMenu_left | eMenu_right)) && first == eEnd_next) {
                DRS3StartSound(gEffects_outlet, 3000);
                choice = eEnd_next;
                next = (next + (pressed & eMenu_right ? 1 : gNumber_of_races - 1)) % gNumber_of_races;
            } else if (pressed & (eMenu_back | eMenu_escape)) {
                DRS3StartSound(gEffects_outlet, 3005);
                choice = eEnd_leave;
            }
        }
        Join_DrawBackground(title);
        DrawTable(order);
        DrawEndChoices(first, choice, next);
        Join_DrawHelp(first == eEnd_next ? "UP, DOWN: CHOOSE   LEFT, RIGHT: OTHER TRACK" : "UP, DOWN: CHOOSE", "A, SPACE OR ENTER: GO ON");
        Join_ShowFrame();
        if (gProgram_state.prog_status == eProg_quit) {
            done = 1;
        }
    }
    Join_CloseScreen();
    FadePaletteDown();
    if (gProgram_state.prog_status == eProg_quit) {
        return 1;
    }
    switch (choice) {
    case eEnd_next:
    case eEnd_same:
        gProgram_state.current_race_index = choice == eEnd_next ? next : gJoin_played;
        gCurrent_net_game->start_race = gProgram_state.current_race_index;
        if (Seat_CountHere() < gSeat_count) {
            GoOnWithoutGone();
            ForgetGone();
        }
        break;
    case eEnd_other_game:
        ForgetGone();
        gJoin_again = 1;
        // fallthrough
    default:
        gProgram_state.prog_status = eProg_idling;
        break;
    }
    return 1;
}

#endif
