#ifndef HARNESS_SEAT_VAR_H
#define HARNESS_SEAT_VAR_H

// dethrace-wide: SEAT_VAR in front of a variable says "every player at this computer has their own" (docs/MULTIPLAYER.md).
// The linker collects all of them, also the static ones inside functions, in one block of memory. The code uses them as always: they hold the
// values of the active seat. common/seat.c exchanges the block when another player is up; with one player nothing is ever copied.
#if !defined(DETHRACE_FIX_BUGS) || (defined(_MSC_VER) && _MSC_VER < 1900)
#define SEAT_VAR
#elif defined(_MSC_VER)
// $m: the linker sorts by the letters behind the $, see seat.c for the first and the last one
#pragma section("seat$a", read, write)
#pragma section("seat$m", read, write)
#pragma section("seat$z", read, write)
#define SEAT_VAR __declspec(allocate("seat$m"))
#elif defined(_WIN32)
#define SEAT_VAR __attribute__((section("seat$m"), used))
#elif defined(__APPLE__)
#define SEAT_VAR __attribute__((section("__DATA,__seat"), used))
#else
#define SEAT_VAR __attribute__((section("seat_vars"), used))
#endif

#endif
