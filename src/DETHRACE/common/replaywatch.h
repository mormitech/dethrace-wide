#ifndef REPLAYWATCH_H
#define REPLAYWATCH_H

// dethrace-wide: whose car the replay shows, for replay.c

#include "dr_types.h"

#define HERE_ONLY 1 // nobody else has to wait

// replaywatch.c
void WatchNext(void);
void WatchBegins(void);
void WatchEnds(void);

// replay.c
extern int gWatched; // whose car, index in gNet_players; -1 = not in a game with several players
extern int gWanted;  // by which seat

#endif
