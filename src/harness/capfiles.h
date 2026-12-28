#ifndef CAPFILES_H
#define CAPFILES_H

/* dethrace-wide, for the recording only: where the files go, finding ffmpeg, and reading saved files for the MCP client. */

#ifdef _WIN32
#define CAP_POPEN _popen
#define CAP_PCLOSE _pclose
#define CAP_POPEN_WRITE "wb"
#define CAP_POPEN_READ "r"
#else
#define CAP_POPEN popen
#define CAP_PCLOSE pclose
#define CAP_POPEN_WRITE "w"
#define CAP_POPEN_READ "r"
#endif

/* The path of ffmpeg, NULL when there is none. Looks for it once */
const char* CapFiles_Ffmpeg(void);

int Capture_IsWriting(const char* pName); /* capture.c: is this file still being recorded or saved? */

#endif
