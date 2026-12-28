#ifndef HARNESS_TEXT_H
#define HARNESS_TEXT_H

#include <stddef.h>

// dethrace-wide: copying text without writing past the end of its place. What does not fit is cut off, and the text always ends with a zero.
// Our own code uses these and snprintf, never strcpy, strcat or sprintf: tools/check.py makes sure of it.

// pSize is the size of the whole place, as in Text_Copy(name, sizeof(name), other). An empty place (0) is left alone
void Text_Copy(char* pTo, size_t pSize, const char* pFrom);
void Text_Add(char* pTo, size_t pSize, const char* pFrom); // behind what is there

// The path of a file of ours in the folder of the player's settings, or in the current folder if there is none
void Text_SettingsPath(char* pTo, size_t pSize, const char* pFile);

#endif
