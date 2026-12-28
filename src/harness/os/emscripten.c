// Operating system layer for the web build (Emscripten).
// No crash handler with a stack trace, no console password input and no sockets here.

#include "harness/config.h"
#include "harness/os.h"
#include "harness/text.h"
#include <dirent.h>
#include <errno.h>
#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

static char name_buf[4096];
static DIR* directory_iterator;

void OS_InstallSignalHandler(char* program_name) {
    (void)program_name;
}

void OS_RemoveSignalHandler(void) {
}

char* OS_GetNextFileInDirectory(void) {
    struct dirent* entry;

    if (directory_iterator == NULL) {
        return NULL;
    }
    while ((entry = readdir(directory_iterator)) != NULL) {
        if (entry->d_type == DT_REG) {
            return entry->d_name;
        }
    }
    closedir(directory_iterator);
    directory_iterator = NULL;
    return NULL;
}

char* OS_GetFirstFileInDirectory(char* path) {
    directory_iterator = opendir(path);
    if (directory_iterator == NULL) {
        return NULL;
    }
    return OS_GetNextFileInDirectory();
}

// The game's file names are DOS style (any case): find the file ignoring case when the exact name is not there
FILE* OS_fopen(const char* pathname, const char* mode) {
    FILE* f = fopen(pathname, mode);
    if (f != NULL) {
        return f;
    }
    char buffer[512];
    char buffer2[512];
    Text_Copy(buffer, sizeof(buffer), pathname);
    Text_Copy(buffer2, sizeof(buffer2), pathname);
    char* pDirName = dirname(buffer);
    char* pBaseName = basename(buffer2);
    DIR* pDir = opendir(pDirName);
    if (pDir == NULL) {
        return NULL;
    }
    for (struct dirent* pDirent = readdir(pDir); pDirent != NULL; pDirent = readdir(pDir)) {
        if (strcasecmp(pBaseName, pDirent->d_name) == 0) {
            char found[1024];

            snprintf(found, sizeof(found), "%s/%s", pDirName, pDirent->d_name);
            f = fopen(found, mode);
            break;
        }
    }
    closedir(pDir);
    if (harness_game_config.verbose && f == NULL) {
        fprintf(stderr, "Failed to open \"%s\" (%s)\n", pathname, strerror(errno));
    }
    return f;
}

size_t OS_ConsoleReadPassword(char* pBuffer, size_t pBufferLen) {
    if (pBufferLen > 0) {
        pBuffer[0] = '\0';
    }
    return 0;
}

char* OS_Dirname(const char* path) {
    Text_Copy(name_buf, sizeof(name_buf), path);
    return dirname(name_buf);
}

char* OS_Basename(const char* path) {
    Text_Copy(name_buf, sizeof(name_buf), path);
    return basename(name_buf);
}

char* OS_GetWorkingDirectory(char* argv0) {
    return OS_Dirname(argv0);
}

// Saved games and settings live in /pref, which the page keeps in IndexedDB
int OS_GetPrefPath(char* dest, char* app) {
    (void)app;
    mkdir("/pref", 0755);
    Text_Copy(dest, sizeof("/pref/"), "/pref/");
    return 0;
}

int OS_GetAdapterAddress(char* name, void* pSockaddr_in) {
    (void)name;
    (void)pSockaddr_in;
    return 0;
}

int OS_InitSockets(void) {
    return 0;
}

int OS_GetLastSocketError(void) {
    return errno;
}

void OS_CleanupSockets(void) {
}

int OS_SetSocketNonBlocking(int socket) {
    (void)socket;
    return -1;
}

int OS_CloseSocket(int socket) {
    return close(socket);
}

void OS_ReportNote(const char* pTitle, const char* pText) {
    fprintf(stderr, "%s\n%s\n", pTitle, pText);
}

int OS_CaptureStack(void** pFrames, int pMax) {
    (void)pFrames;
    (void)pMax;
    return 0;
}

void OS_DescribeAddress(void* pAddress, char* pOut, size_t pOut_size) {
    (void)pAddress;
    if (pOut_size > 0) {
        pOut[0] = '\0';
    }
}

void OS_Heartbeat(void) {
}
