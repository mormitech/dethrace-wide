#ifndef HARNESS_OS_H
#define HARNESS_OS_H

#include <stdio.h>

#if defined(_WIN32) || defined(_WIN64)
#include <direct.h>
#include <io.h>
#define getcwd _getcwd
#define chdir _chdir
#define access _access
#define F_OK 0
#define strcasecmp _stricmp
#define strncasecmp _strnicmp

#if _MSC_VER < 1900
#define snprintf _snprintf
#define vsnprintf _vsnprintf
#endif

#else
#include <unistd.h>
#endif

// Optional: install a handler to print stack trace during a crash
extern void OS_InstallSignalHandler(char* program_name);

// Crash reports: the game sets this to add its own state (screen, view, buffers) to the report,
// and Harness_CrashVersion() is the build's version text
extern void (*OS_crash_context_hook)(void (*print)(const char* fmt, ...));
extern const char* Harness_CrashVersion(void);

extern void OS_RemoveSignalHandler(void);

// Added by dethrace-wide: a report that is not a crash (the heap guard found a block that was written outside). Windows: its own folder next to the crash
// reports; elsewhere it goes to stderr.
// Called every frame: keeps the last-sign-of-life marker of the running program up to date (Windows; nothing elsewhere)
void OS_Heartbeat(void);

void OS_ReportNote(const char* pTitle, const char* pText);
// The return addresses of the calling code (0 where this is not supported), and "module+0xoffset" for an address
int OS_CaptureStack(void** pFrames, int pMax);
void OS_DescribeAddress(void* pAddress, char* pOut, size_t pOut_size);

char* OS_GetFirstFileInDirectory(char* path);

char* OS_GetNextFileInDirectory(void);

FILE* OS_fopen(const char* pathname, const char* mode);

size_t OS_ConsoleReadPassword(char* pBuffer, size_t pBufferLen);

char* OS_Dirname(const char* path);

char* OS_Basename(const char* path);

char* OS_GetWorkingDirectory(char* argv0);

int OS_GetPrefPath(char* dest, char* name);

int OS_GetAdapterAddress(char* name, void* pSockaddr_in);

int OS_InitSockets(void);

void OS_CleanupSockets(void);

int OS_GetLastSocketError(void);

int OS_SetSocketNonBlocking(int socket);

int OS_CloseSocket(int socket);

#endif
