#ifndef HARNESS_PERF_H
#define HARNESS_PERF_H

// Frame time recorder (added by dethrace-wide). While the game's info display (the I key) is on, every
// frame is timed in memory. A frame that takes more than 10% longer than usual is kept as a "hitch", together
// with what the game and the computer were doing: files opened, disk reads, CPU use, page faults and how long
// the frame waited in the display. Nothing is written to disk while recording: the report is written when
// the info display is turned off, or when the game quits.

// Turns recording on or off. Turning it off writes dethrace-perf.txt
void Perf_SetEnabled(int enabled);
int Perf_IsEnabled(void);

// Around the platform's buffer swap, once per frame
void Perf_SwapBegin(void);
void Perf_SwapEnd(void);

// A named event, with how long it took in milliseconds (for example a file opened)
void Perf_Event(const char* what, double duration_ms);

// Current time in milliseconds, from a clock that only goes forward
double Perf_NowMs(void);

// Set by the game: writes a short description of what the game is doing now
extern void (*Perf_context_hook)(char* buffer, int size);

// Writes the report if there is anything to report
void Perf_WriteReport(void);

#endif
