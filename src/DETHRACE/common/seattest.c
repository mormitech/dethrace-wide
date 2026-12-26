#include "globvars.h"
#include "globvrkm.h"
#include "seat.h"
#include "harness/features.h"
#include "seatinput.h"
#include "session.h"
#include <stdio.h>

// dethrace-wide: does the exchange of the seats work in this build? It hangs on the compiler and the linker, so every system has to prove it.
// This is a file of its own: the compiler must not see that Seat_Enter changes variables that nobody else can reach.

#ifdef DETHRACE_FIX_BUGS

SEAT_VAR static int gHidden = 7;    // with a value from the start, and nobody takes its address
SEAT_VAR static float gHidden_zero; // without one
static int gShared = 1;             // not a variable of a seat

static int Count(void) {
    SEAT_VAR static int calls;

    return ++calls;
}

static int gFailed;

static void Expect(int pOk, const char* pWhat) {
    if (!pOk) {
        gFailed = 1;
        printf("seat test: FAIL: %s\n", pWhat);
    }
}

int Seat_Test(void) {
    int i, round;

    gFailed = 0;
    gProgram_state.skill_level = 5;
    gProgram_state.credits = 100;
    gLap = 1;
    gHidden_zero = 0.5f;
    Expect(Seat_SetCount(MAX_SEATS), "four seats");
    for (i = 0; i < MAX_SEATS; i++) {
        Expect(Seat_Enter(i), "enter");
        Expect(gHidden == 7 && gHidden_zero == 0.5f && gLap == 1 && gProgram_state.credits == 100, "a new seat is a copy of seat 0");
        Expect(gProgram_state.own_car == &gSeat_cars[i] && gCar_to_view == &gSeat_cars[i], "each seat has its car");
        gHidden = 10 + i;
        gHidden_zero = i * 2.0f;
        gLap = 20 + i;
        gProgram_state.credits = 30 + i;
        gProgram_state.current_car.damage_units[0].damage_level = 40 + i;
        gProgram_state.skill_level++;
        gShared++;
        Seat_Leave();
    }
    for (round = 0; round < 3; round++) {
        for (i = MAX_SEATS - 1; i >= 0; i--) {
            Expect(*(int*)Seat_Var(i, &gLap) == 20 + i, "read from outside");
            Expect(Seat_Enter(i), "enter again");
            Expect(gHidden == 10 + i && gHidden_zero == i * 2.0f && gLap == 20 + i, "own values");
            Expect(gProgram_state.credits == 30 + i && gProgram_state.current_car.damage_units[0].damage_level == 40 + i, "own state and car");
            Expect(gProgram_state.skill_level == 5 + MAX_SEATS && gShared == 1 + MAX_SEATS, "the game's own values stay");
            Expect(Count() == round + 1, "a static variable in a function");
            Expect(Seat_OfCar(&gProgram_state.current_car) == i, "seat of a car");
            gRace_finished = round == 2 && i != 0;
            Expect(!RaceIsOver(), "not over before all are done");
            Expect(!Seat_Enter(0), "one inside the other is refused");
            Seat_Leave();
            Expect(gHidden == 10 && gLap == 20, "back in seat 0");
        }
    }
    gRace_finished = 1;
    Expect(RaceIsOver(), "over when all are done");
    gRace_finished = 0;
    Expect(Seat_SetCount(1) && gLap == 20 && !RaceIsOver() && !Seat_Enter(1), "one seat again");
    Expect(Feature_IsFinalVersion("v1.2.0") && Feature_IsFinalVersion("v1.10.12"), "final versions");
    Expect(!Feature_IsFinalVersion("v1.2.0-beta.8") && !Feature_IsFinalVersion("v1.2.0-3-gabc1234") && !Feature_IsFinalVersion("unknown")
            && !Feature_IsFinalVersion("v1.2") && !Feature_IsFinalVersion("") && !Feature_IsFinalVersion("v1.2.0+dirty"),
        "everything else is a beta");
    Expect(SeatInput_Test(), "each player has their own device");
    Expect(Session_Test(), "several players without a network");
    printf("seat test: %s\n", gFailed ? "FAILED" : "ok");
    return !gFailed;
}

#endif
