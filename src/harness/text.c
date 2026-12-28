// dethrace-wide: copying text without writing past the end of its place, and where the files with the player's settings are

#include "harness/text.h"
#include "harness/os.h"

#include <string.h>

void Text_Copy(char* pTo, size_t pSize, const char* pFrom) {
    size_t length;

    if (pSize == 0) {
        return;
    }
    for (length = 0; length < pSize - 1 && pFrom[length] != '\0'; length++) {
    }
    memmove(pTo, pFrom, length); // the two may be the same place
    pTo[length] = '\0';
}

void Text_Add(char* pTo, size_t pSize, const char* pFrom) {
    size_t used;

    for (used = 0; used < pSize && pTo[used] != '\0'; used++) {
    }
    Text_Copy(pTo + used, pSize - used, pFrom);
}

void Text_SettingsPath(char* pTo, size_t pSize, const char* pFile) {
    char folder[4096]; // the longest that OS_GetPrefPath writes

    if (OS_GetPrefPath(folder, "dethrace") != 0) {
        Text_Copy(folder, sizeof(folder), "./");
    }
    Text_Copy(pTo, pSize, folder);
    Text_Add(pTo, pSize, pFile);
}
