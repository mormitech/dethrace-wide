#ifndef HARNESS_LAB_H
#define HARNESS_LAB_H

// dethrace-wide, only with DETHRACE_PLATFORM_LAB: the number in an environment variable (LAB_CAR, LAB_RACE) in place of quickstart's random pick
int Lab_Pick(const char* pName, int pCount);
// The opponents of a replayed drive
int Lab_Opponent(int pIndex, int pChosen);
// Every frame, when its time is known and before anything moves
void Lab_BeforeFrame(void);

#endif
