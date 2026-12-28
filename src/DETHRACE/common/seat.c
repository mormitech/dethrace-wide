// dethrace-wide: exchanges the variables of the players (seat.h). All SEAT_VARs lie in one block of memory; every player has a copy of it, and
// Seat_Enter puts theirs in place

#include "seat.h"
#include "globvars.h"
#include "globvrkm.h"
#include "harness/trace.h"
#include "seatinput.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int gSeat_count = 1;
int gSeat_active = 0;

#ifdef DETHRACE_FIX_BUGS

// The first and the last byte of the block with all SEAT_VARs
#if defined(_MSC_VER)
__declspec(allocate("seat$a")) __declspec(align(16)) char gSeat_block_first[16] = { 0 };
__declspec(allocate("seat$z")) __declspec(align(16)) char gSeat_block_last[16] = { 0 };
#define BLOCK (gSeat_block_first + 16)
#define BLOCK_END gSeat_block_last
#elif defined(_WIN32)
__attribute__((section("seat$a"), used, aligned(16))) char gSeat_block_first[16] = { 0 };
__attribute__((section("seat$z"), used, aligned(16))) char gSeat_block_last[16] = { 0 };
#define BLOCK (gSeat_block_first + 16)
#define BLOCK_END gSeat_block_last
#elif defined(__APPLE__)
extern char gSeat_block_first[] __asm("section$start$__DATA$__seat");
extern char gSeat_block_last[] __asm("section$end$__DATA$__seat");
#define BLOCK gSeat_block_first
#define BLOCK_END gSeat_block_last
#else
extern char __start_seat_vars[];
extern char __stop_seat_vars[];
#define BLOCK __start_seat_vars
#define BLOCK_END __stop_seat_vars
#endif

static char* gStored[MAX_SEATS]; // the blocks of the seats that are not active
static int gInside;
static int gGone[MAX_SEATS]; // left during the race

static size_t BlockSize(void) {
    return (size_t)((uintptr_t)BLOCK_END - (uintptr_t)BLOCK);
}

// AddressSanitizer puts guard bytes between variables; copying the block as a whole goes over them on purpose
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define SEAT_ASAN
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) && !defined(SEAT_ASAN)
#define SEAT_ASAN
#endif

#ifdef SEAT_ASAN
#if defined(_MSC_VER) && !defined(__clang__)
__declspec(no_sanitize_address)
#else
__attribute__((no_sanitize("address")))
#endif
static void
CopyBlock(char* pTo, const char* pFrom, size_t pSize) {
    volatile char* to = pTo; // volatile: else the compiler makes a memcpy of it, which is checked
    size_t i;

    for (i = 0; i < pSize; i++) {
        to[i] = pFrom[i];
    }
}
#else
static void CopyBlock(char* pTo, const char* pFrom, size_t pSize) {
    memcpy(pTo, pFrom, pSize);
}
#endif

// gProgram_state is mixed. These fields belong to a player, the others to the game: they stay when the seat changes.
static void TakeSeatFields(tProgram_state* pTo, const tProgram_state* pFrom) {
#define FIELD(name) memcpy(&pTo->name, &pFrom->name, sizeof(pTo->name))
    FIELD(credits);
    FIELD(credits_earned);
    FIELD(credits_lost);
    FIELD(view_change_start);
    FIELD(pratcam_move_start);
    FIELD(peds_killed);
    FIELD(rank);
    FIELD(mirror_on);
    FIELD(prat_cam_on);
    FIELD(cockpit_on);
    FIELD(cockpit_image_index);
    FIELD(current_render_left);
    FIELD(current_render_top);
    FIELD(current_render_right);
    FIELD(current_render_bottom);
    FIELD(revs);
    FIELD(number_of_cars);
    FIELD(current_car_index);
    FIELD(which_view);
    FIELD(new_view);
    FIELD(pending_view);
    FIELD(old_view);
    FIELD(frank_or_anniness);
    FIELD(own_car);
    FIELD(player_name);
    FIELD(car_name);
    FIELD(cars_available);
    FIELD(initial_position);
    FIELD(initial_yaw);
    FIELD(current_depth_effect);
#undef FIELD
}

static void Activate(int pSeat) {
    static tProgram_state state;

    if (pSeat == gSeat_active) {
        return;
    }
    state = gProgram_state;
    CopyBlock(gStored[gSeat_active], BLOCK, BlockSize());
    CopyBlock(BLOCK, gStored[pSeat], BlockSize());
    TakeSeatFields(&state, &gProgram_state);
    gProgram_state = state;
    gSeat_active = pSeat;
}

int Seat_SetCount(int pCount) {
    int i;

    if (pCount < 1 || pCount > MAX_SEATS || gInside) {
        LOG_WARN("%d seats: not possible%s", pCount, gInside ? " between Seat_Enter and Seat_Leave" : "");
        return 0;
    }
    if (pCount > 1) {
        for (i = 0; i < pCount; i++) {
            if (gStored[i] == NULL) {
                gStored[i] = malloc(BlockSize());
            }
            if (gStored[i] == NULL) {
                LOG_WARN("no memory for %d seats", pCount);
                pCount = 0;
                break;
            }
        }
    }
    for (i = pCount > 1 ? pCount : 0; i < MAX_SEATS; i++) {
        free(gStored[i]);
        gStored[i] = NULL;
    }
    if (pCount == 0) {
        gSeat_count = 1;
        return 0;
    }
    for (i = gSeat_count; i < pCount; i++) {
        CopyBlock(gStored[i], BLOCK, BlockSize());
        ((tProgram_state*)(gStored[i] + ((char*)&gProgram_state - BLOCK)))->own_car = &gSeat_cars[i];
        *(tCar_spec**)(gStored[i] + ((char*)&gCar_to_view - BLOCK)) = &gSeat_cars[i];
    }
    for (i = pCount; i < MAX_SEATS; i++) {
        SeatInput_Release(i);
    }
    memset(gGone, 0, sizeof(gGone));
    gSeat_count = pCount;
    return 1;
}

int Seat_Enter(int pSeat) {
    if (gInside || pSeat < 0 || pSeat >= gSeat_count) {
        LOG_WARN("seat %d of %d refused%s", pSeat, gSeat_count, gInside ? ": another one was not left" : "");
        return 0;
    }
    gInside = 1;
    Activate(pSeat);
    return 1;
}

void Seat_Leave(void) {
    if (!gInside) {
        LOG_WARN("%s", "no seat was entered");
        return;
    }
    gInside = 0;
    Activate(0);
}

int Seat_Switch(int pSeat) {
    int before = gSeat_active;

    if (pSeat >= 0 && pSeat < gSeat_count) {
        Activate(pSeat);
    }
    return before;
}

void* Seat_Var(int pSeat, void* pVariable) {
    uintptr_t at = (uintptr_t)pVariable;

    if (at < (uintptr_t)BLOCK || at >= (uintptr_t)BLOCK_END) {
        LOG_PANIC("%s", "not a SEAT_VAR");
    }
    if (pSeat == gSeat_active || pSeat < 0 || pSeat >= gSeat_count) {
        return pVariable;
    }
    return gStored[pSeat] + (at - (uintptr_t)BLOCK);
}

int Seat_OfCar(const void* pCar) {
    int i;

    for (i = 0; i < gSeat_count; i++) {
        if (pCar == &gSeat_cars[i] && gSeat_count > 1) {
            return i;
        }
    }
    return gSeat_count == 1 && pCar == &gProgram_state.current_car ? 0 : -1;
}

void Seat_SetGone(int pSeat) {

    if (pSeat >= 0 && pSeat < gSeat_count) {
        gGone[pSeat] = 1;
        SeatInput_Release(pSeat);
    }
}

int Seat_IsGone(int pSeat) {

    return pSeat >= 0 && pSeat < MAX_SEATS && gGone[pSeat];
}

int Seat_CountHere(void) {
    int count = 0;
    int i;

    for (i = 0; i < gSeat_count; i++) {
        count += !gGone[i];
    }
    return count;
}

int RaceIsOver(void) {
    int i;

    if (gSeat_count == 1) {
        return gRace_finished != 0;
    }
    for (i = 0; i < gSeat_count; i++) {
        if (!gGone[i] && SEAT_VALUE(tU32, i, gRace_finished) == 0) {
            return 0;
        }
    }
    return 1;
}

#else

int RaceIsOver(void) {
    return gRace_finished != 0;
}

#endif
