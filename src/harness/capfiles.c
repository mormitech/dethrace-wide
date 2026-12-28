// dethrace-wide: where screenshots, recordings and telemetry go, and finding ffmpeg

#include "capfiles.h"

#include "harness/capture.h"
#include "harness/os.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef __EMSCRIPTEN__

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static const char* CapFiles_Dir(void) {
    static char dir[256];

    if (dir[0] == 0) {
        const char* base = getenv("TMPDIR");

        if (base == NULL || base[0] == 0) {
            base = getenv("TEMP");
        }
        if (base == NULL || base[0] == 0) {
            base = "/tmp";
        }
        snprintf(dir, sizeof(dir), "%.200s%sdethrace-captures", base, (base[strlen(base) - 1] == '/' || base[strlen(base) - 1] == '\\') ? "" : "/");
#ifdef _WIN32
        _mkdir(dir);
#else
        mkdir(dir, 0755);
#endif
    }
    return dir;
}

/* Telemetry (csv) is to be kept: it goes to the folder of the settings and saved games, which nobody empties, not to the temp folder */
static const char* TelemetryDir(void) {
    static char dir[400];

    if (dir[0] == 0) {
        char base[1024] = "";
        size_t n;

        if (OS_GetPrefPath(base, "dethrace") != 0 || base[0] == 0 || (n = strlen(base)) > 300) {
            return CapFiles_Dir();
        }
        snprintf(dir, sizeof(dir), "%.300s%stelemetry", base, (base[n - 1] == '/' || base[n - 1] == '\\') ? "" : "/");
#ifdef _WIN32
        _mkdir(dir);
#else
        mkdir(dir, 0755);
#endif
    }
    return dir;
}

void Capture_NewPath(char* out, size_t size, const char* ext) {
    time_t t = time(NULL);
    struct tm* tm = localtime(&t);
    char stamp[32] = "00000000-000000";
    static unsigned counter;

    if (tm != NULL) {
        strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", tm);
    }
    if (strcmp(ext, "csv") == 0) {
        snprintf(out, size, "%s/carma-telemetry-%s-%u.%s", TelemetryDir(), stamp, ++counter, ext);
    } else {
        snprintf(out, size, "%s/carma-%s-%u.%s", CapFiles_Dir(), stamp, ++counter, ext);
    }
}

/* ffmpeg: the usual places, then the PATH (looked at without starting anything) */
static int CapFiles_Exists(const char* p) {
#ifdef _WIN32
    DWORD a = GetFileAttributesA(p);

    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
#else
    return access(p, X_OK) == 0;
#endif
}

const char* CapFiles_Ffmpeg(void) {
    static char found[400];
    static int searched = 0;

    if (!searched) {
        const char* path = getenv("PATH");
#ifdef _WIN32
        const char sep = ';';
        const char* exe = "ffmpeg.exe";
#else
        static const char* places[] = { "/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg", "/usr/bin/ffmpeg", NULL };
        const char sep = ':';
        const char* exe = "ffmpeg";
        int i;

        for (i = 0; places[i] && !found[0]; i++) {
            if (CapFiles_Exists(places[i])) {
                snprintf(found, sizeof(found), "%s", places[i]);
            }
        }
#endif
        while (path != NULL && *path && !found[0]) {
            const char* end = strchr(path, sep);
            size_t n = end ? (size_t)(end - path) : strlen(path);
            char cand[400];

            if (n > 0 && n < 300) {
                snprintf(cand, sizeof(cand), "%.*s/%s", (int)n, path, exe);
                if (CapFiles_Exists(cand)) {
                    snprintf(found, sizeof(found), "%s", cand);
                }
            }
            path = end ? end + 1 : NULL;
        }
        searched = 1;
    }
    return found[0] ? found : NULL;
}

/* Only a plain name of the kind this module makes: carma-<stamp>[-n].png|gif|mp4, carma-telemetry-<stamp>-n.csv. Nothing with a path, "..", a drive or a stream. */
static int ValidCaptureName(const char* n) {
    size_t len = strlen(n);
    size_t i;

    if (len < 10 || len >= 96 || strncmp(n, "carma-", 6) != 0) {
        return 0;
    }
    for (i = 0; i < len; i++) {
        char c = n[i];

        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.')) {
            return 0;
        }
    }
    if (strstr(n, "..") != NULL) {
        return 0;
    }
    return strcmp(n + len - 4, ".png") == 0 || strcmp(n + len - 4, ".gif") == 0 || strcmp(n + len - 4, ".mp4") == 0 || strcmp(n + len - 4, ".csv") == 0;
}

/* Size and age of a regular file that is not a link; 0 if it is anything else */
static int StatCaptureFile(const char* path, long* size, long* age_s) {
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA d;
    FILETIME now_ft;
    ULARGE_INTEGER a;
    ULARGE_INTEGER b;

    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &d) || (d.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) {
        return 0;
    }
    GetSystemTimeAsFileTime(&now_ft);
    a.LowPart = now_ft.dwLowDateTime;
    a.HighPart = now_ft.dwHighDateTime;
    b.LowPart = d.ftLastWriteTime.dwLowDateTime;
    b.HighPart = d.ftLastWriteTime.dwHighDateTime;
    *size = (long)d.nFileSizeLow;
    *age_s = a.QuadPart > b.QuadPart ? (long)((a.QuadPart - b.QuadPart) / 10000000ULL) : 0;
    return 1;
#else
    struct stat st;

    if (lstat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        return 0;
    }
    *size = (long)st.st_size;
    *age_s = (long)(time(NULL) - st.st_mtime);
    if (*age_s < 0) {
        *age_s = 0;
    }
    return 1;
#endif
}

/* Adds the files of one folder to the list, newest first; returns the new count */
static int ListDir(const char* pDir, tCapture_file* pOut, int pMax, int count) {
    char path[600];
    char name[96];
    int i;
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    HANDLE h;

    snprintf(path, sizeof(path), "%s\\*", pDir);
    h = FindFirstFileA(path, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return count;
    }
    do {
        snprintf(name, sizeof(name), "%s", fd.cFileName);
#else
    DIR* d = opendir(pDir);
    struct dirent* e;

    if (d == NULL) {
        return count;
    }
    while ((e = readdir(d)) != NULL) {
        size_t n = strlen(e->d_name);

        if (n >= sizeof(name)) {
            continue;
        }
        memcpy(name, e->d_name, n + 1);
#endif
        if (ValidCaptureName(name)) {
            long size;
            long age;

            snprintf(path, sizeof(path), "%s/%s", pDir, name);
            if (StatCaptureFile(path, &size, &age)) {
                tCapture_file f;

                snprintf(f.name, sizeof(f.name), "%s", name);
                f.size = size;
                f.age_s = age;
                /* newest first (insertion sort); the list stays at pMax entries */
                for (i = count; i > 0 && pOut[i - 1].age_s > f.age_s; i--) {
                    if (i < pMax) {
                        pOut[i] = pOut[i - 1];
                    }
                }
                if (i < pMax) {
                    pOut[i] = f;
                    if (count < pMax) {
                        count++;
                    }
                }
            }
        }
#ifdef _WIN32
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    }
    closedir(d);
#endif
    return count;
}

int Capture_ListFiles(tCapture_file* pOut, int pMax) {
    int count = ListDir(CapFiles_Dir(), pOut, pMax, 0);

    /* the same folder when there is no settings folder */
    return strcmp(TelemetryDir(), CapFiles_Dir()) == 0 ? count : ListDir(TelemetryDir(), pOut, pMax, count);
}

int Capture_FindFile(const char* pName, char* pPath, size_t pSize) {
    long size;
    long age;

    if (!ValidCaptureName(pName)) {
        return 0;
    }
    snprintf(pPath, pSize, "%s/%s", TelemetryDir(), pName);
    if (StatCaptureFile(pPath, &size, &age)) {
        return 1;
    }
    snprintf(pPath, pSize, "%s/%s", CapFiles_Dir(), pName);
    return StatCaptureFile(pPath, &size, &age);
}

int Capture_ReadFile(const char* pName, long pOffset, long pLength, unsigned char* pBuf, long* pGot, long* pTotal, char* pError, size_t pError_size) {
    char path[600];
    long size;
    long age;
    FILE* f;

    if (!ValidCaptureName(pName)) {
        snprintf(pError, pError_size, "Not a capture file name. Use a name from the list (carma-....png, .gif, .mp4 or .csv), no folders.");
        return 0;
    }
    if (!Capture_FindFile(pName, path, sizeof(path)) || !StatCaptureFile(path, &size, &age)) {
        snprintf(pError, pError_size, "No such capture file.");
        return 0;
    }
    if (Capture_IsWriting(pName)) {
        snprintf(pError, pError_size, "That file is still being written (the recording runs or is being saved). Try again in a moment.");
        return 0;
    }
    if (age < 1) {
        snprintf(pError, pError_size, "That file was written a moment ago and may still be in progress. Try again in a second.");
        return 0;
    }
    if (pOffset < 0 || pOffset > size) {
        snprintf(pError, pError_size, "offset %ld is outside the file (size %ld).", pOffset, size);
        return 0;
    }
    f = fopen(path, "rb");
    if (f == NULL) {
        snprintf(pError, pError_size, "The file could not be opened.");
        return 0;
    }
    fseek(f, pOffset, SEEK_SET);
    *pGot = (long)fread(pBuf, 1, (size_t)pLength, f);
    fclose(f);
    *pTotal = size;
    return 1;
}

#endif
