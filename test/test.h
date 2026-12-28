#ifndef TEST_H
#define TEST_H

// dethrace-wide: the unit tests. They need no files of the game and no window. How to run them and add one: docs/TESTING.md

#include <stddef.h>

// Counts a failure and says where it was; the test goes on
#define CHECK(pOk) Test_Check((pOk) != 0, #pOk, __FILE__, __LINE__)
// For numbers with a fraction: the same, or closer than pBy
#define CHECK_NEAR(pValue, pWanted, pBy) Test_Near((pValue), (pWanted), (pBy), #pValue, __FILE__, __LINE__)

void Test_Check(int pOk, const char* pWhat, const char* pFile, int pLine);
void Test_Near(double pValue, double pWanted, double pBy, const char* pWhat, const char* pFile, int pLine);

// One for each group; the list is in main.c
void Test_CamFlip(void);
void Test_CamStick(void);
void Test_CamTune(void);
void Test_Collision(void);
void Test_CrashReports(void);
void Test_Devices(void);
void Test_Features(void);
void Test_GameType(void);
void Test_Mcp(void);
void Test_Memory(void);
void Test_NetOpponents(void);
void Test_Text(void);

#endif
