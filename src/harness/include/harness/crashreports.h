#ifndef HARNESS_CRASHREPORTS_H
#define HARNESS_CRASHREPORTS_H

#include <stddef.h>

/* Added by dethrace-wide: the crash reports the game wrote (Windows: C:\ProgramData\dethrace\crashes\<time>-<version>-<pid>\), for the MCP tools.
 * Read-only. Reports and files are named by id and name from the listing; no free paths are accepted. */

typedef struct {
    char name[96];
    long size;
} tCrash_file;

typedef struct {
    char id[96];
    int file_count;
    tCrash_file files[8];
} tCrash_report;

const char* CrashReports_Dir(void);                   /* the folder the reports are in, "" when this platform has none */
int CrashReports_List(tCrash_report* pOut, int pMax); /* newest first; returns the count */
/* Fills in what the text log says: version, exception, top stack frame, and whether the report was written to its end. */
void CrashReports_Summary(const tCrash_report* pReport, char* pVersion, size_t pVersion_size, char* pError, size_t pError_size, char* pTop, size_t pTop_size, int* pComplete);
/* The command line for a report, with stars in place of a password: players send their reports on */
void CrashReports_HidePassword(const char* pCommand_line, char* pOut, size_t pOut_size);
/* Full path of a file of a report (for a client on the same PC); 0 if there is no such file */
int CrashReports_Path(const char* pId, const char* pName, char* pPath, size_t pPath_size);
/* A piece of a file; 0 with a message when the report or file does not exist */
int CrashReports_Read(const char* pId, const char* pName, long pOffset, long pLength, unsigned char* pBuf, long* pGot, long* pTotal, char* pError, size_t pError_size);
/* The text file as one malloc'd string (at most 8 MB), NULL if it cannot be read */
char* CrashReports_LoadText(const char* pId, const char* pName, size_t* pLength);
/* SHA-256 of a whole file, as 64 hex characters (cached for the last file asked) */
int CrashReports_Sha256(const char* pId, const char* pName, char* pHex65);

#endif
