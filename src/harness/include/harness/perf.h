#ifndef HARNESS_PERF_H
#define HARNESS_PERF_H

// Frame time recorder (added by dethrace-wide). While the game's info display (the I key) is on, every
// frame is timed in memory. A frame that takes more than 10% longer than usual is kept as a "hitch", together
// with what the game and the computer were doing: files opened, disk reads, CPU use, page faults and how long
// the frame waited in the display. Nothing is written to disk while recording: the report is written when
// the info display is turned off, or when the game quits.

#include <stdio.h>

// Turns recording on or off. Turning it off writes dethrace-perf.txt
void Perf_SetEnabled(int enabled);
int Perf_IsEnabled(void);

// What the time of a frame goes to. The part that is being timed gets all the time until the next call
// of Perf_Part, which returns the part before it.
typedef enum tPerf_part {
    ePerf_game,       // driving, physics, opponents, pedestrians, sound: all that is not drawing
    ePerf_background, // sky, map, and clearing the depth buffer
    ePerf_world,      // the 3D view: track, buildings, cars, pedestrians
    ePerf_depth,      // darkness and fog
    ePerf_effects,    // smoke, sparks, splashes, weather
    ePerf_mirror,     // the whole rear view mirror
    ePerf_hud,        // cockpit, instruments, messages
    ePerf_convert,    // the finished picture to the window's colours
    ePerf_display,    // showing it, and waiting for the display
    ePerf_part_count
} tPerf_part;

// From here on the time counts for this part of the frame. Returns the part before, to go back to it
tPerf_part Perf_Part(tPerf_part part);

// Around the platform's buffer swap, once per frame
void Perf_SwapBegin(void);
// When the picture is ready, and only the display is left
void Perf_SwapPresent(void);
void Perf_SwapEnd(void);

// A named event, with how long it took in milliseconds (for example a file opened)
void Perf_Event(const char* what, double duration_ms);

// Current time in milliseconds, from a clock that only goes forward
double Perf_NowMs(void);

// Set by the game: writes a short description of what the game is doing now
extern void (*Perf_context_hook)(char* buffer, int size);

// Where the time of an average frame went so far
void Perf_WriteParts(FILE* f);

// Writes the report if there is anything to report
void Perf_WriteReport(void);

#endif
