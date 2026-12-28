// dethrace-wide: finds and reads the crash reports on this computer (crashreports.h), and hides the password in them

#include "harness/crashreports.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

/* a, b and c joined into dst, cut off if too long (snprintf with %s trips GCC's format-truncation check, which is an error in this build) */
static void Cat(char* dst, size_t size, const char* a, const char* b, const char* c) {
    const char* parts[3];
    size_t used = 0;
    int i;

    parts[0] = a;
    parts[1] = b;
    parts[2] = c;
    for (i = 0; i < 3; i++) {
        size_t n = strlen(parts[i]);

        if (n > size - 1 - used) {
            n = size - 1 - used;
        }
        memcpy(dst + used, parts[i], n);
        used += n;
    }
    dst[used] = '\0';
}

const char* CrashReports_Dir(void) {
    static char dir[512];
    const char* env = getenv("DETHRACE_CRASH_DIR"); /* for tests */

    if (dir[0] != '\0') {
        return dir;
    }
    if (env != NULL && env[0] != '\0') {
        Cat(dir, sizeof(dir), env, "", "");
        return dir;
    }
#ifdef _WIN32
    {
        const char* pd = getenv("ProgramData");

        Cat(dir, sizeof(dir), (pd != NULL && pd[0] != '\0') ? pd : "C:\\ProgramData", "\\dethrace\\crashes", "");
    }
#endif
    return dir;
}

static int NameOk(const char* n) {
    size_t i;

    if (n == NULL || n[0] == '\0' || n[0] == '.' || strlen(n) >= 96) {
        return 0;
    }
    for (i = 0; n[i] != '\0'; i++) {
        if (!(isalnum((unsigned char)n[i]) || n[i] == '.' || n[i] == '-' || n[i] == '_')) {
            return 0;
        }
    }
    return 1;
}

#ifdef _WIN32
#define SEP "\\"
#else
#define SEP "/"
#endif

typedef struct {
    char name[96];
    long size;
    int is_dir;
} tEntry;

static int ListDir(const char* path, tEntry* out, int max) {
    int n = 0;
#ifdef _WIN32
    char pattern[600];
    WIN32_FIND_DATAA fd;
    HANDLE h;

    Cat(pattern, sizeof(pattern), path, "\\*", "");
    h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    do {
        if (NameOk(fd.cFileName) && n < max) {
            Cat(out[n].name, sizeof(out[n].name), fd.cFileName, "", "");
            out[n].size = (long)fd.nFileSizeLow;
            out[n].is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            n++;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR* d = opendir(path);
    struct dirent* e;

    if (d == NULL) {
        return 0;
    }
    while ((e = readdir(d)) != NULL && n < max) {
        char full[800];
        struct stat st;

        if (!NameOk(e->d_name)) {
            continue;
        }
        Cat(full, sizeof(full), path, "/", e->d_name);
        if (stat(full, &st) != 0) {
            continue;
        }
        Cat(out[n].name, sizeof(out[n].name), e->d_name, "", "");
        out[n].size = (long)st.st_size;
        out[n].is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
        n++;
    }
    closedir(d);
#endif
    return n;
}

int CrashReports_List(tCrash_report* pOut, int pMax) {
    static tEntry dirs[256];
    int nd = ListDir(CrashReports_Dir(), dirs, 256);
    int count = 0;
    int i;
    int j;

    if (CrashReports_Dir()[0] == '\0') {
        return 0;
    }
    /* newest first: the names start with the time */
    for (i = 0; i < nd; i++) {
        for (j = i + 1; j < nd; j++) {
            if (strcmp(dirs[j].name, dirs[i].name) > 0) {
                tEntry t = dirs[i];

                dirs[i] = dirs[j];
                dirs[j] = t;
            }
        }
    }
    for (i = 0; i < nd && count < pMax; i++) {
        char path[800];
        tEntry files[8];
        int nf;

        if (!dirs[i].is_dir) {
            continue;
        }
        Cat(path, sizeof(path), CrashReports_Dir(), SEP, dirs[i].name);
        nf = ListDir(path, files, 8);
        memset(&pOut[count], 0, sizeof(pOut[count]));
        Cat(pOut[count].id, sizeof(pOut[count].id), dirs[i].name, "", "");
        for (j = 0; j < nf; j++) {
            if (!files[j].is_dir) {
                Cat(pOut[count].files[pOut[count].file_count].name, 96, files[j].name, "", "");
                pOut[count].files[pOut[count].file_count].size = files[j].size;
                pOut[count].file_count++;
            }
        }
        count++;
    }
    return count;
}

/* the id and name must be in the listing: nothing else is ever opened */
int CrashReports_Path(const char* pId, const char* pName, char* pPath, size_t pPath_size) {
    static tCrash_report reports[64];
    int n;
    int i;
    int j;

    if (!NameOk(pId) || !NameOk(pName)) {
        return 0;
    }
    n = CrashReports_List(reports, 64);
    for (i = 0; i < n; i++) {
        if (strcmp(reports[i].id, pId) != 0) {
            continue;
        }
        for (j = 0; j < reports[i].file_count; j++) {
            if (strcmp(reports[i].files[j].name, pName) == 0) {
                {
                    char tmp[900];

                    Cat(tmp, sizeof(tmp), CrashReports_Dir(), SEP, pId);
                    Cat(pPath, pPath_size, tmp, SEP, pName);
                }
                return 1;
            }
        }
    }
    return 0;
}

char* CrashReports_LoadText(const char* pId, const char* pName, size_t* pLength) {
    char path[900];
    FILE* f;
    char* buf;
    long size;

    if (!CrashReports_Path(pId, pName, path, sizeof(path)) || (f = fopen(path, "rb")) == NULL) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0 || size > 8L * 1024 * 1024) {
        size = size < 0 ? 0 : 8L * 1024 * 1024;
    }
    buf = (char*)malloc((size_t)size + 1);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }
    size = (long)fread(buf, 1, (size_t)size, f);
    buf[size] = '\0';
    fclose(f);
    *pLength = (size_t)size;
    return buf;
}

static void LineAfter(const char* text, const char* key, char* out, size_t out_size) {
    const char* p = strstr(text, key);
    size_t n;

    out[0] = '\0';
    if (p == NULL) {
        return;
    }
    p += strlen(key);
    n = strcspn(p, "\r\n");
    if (n >= out_size) {
        n = out_size - 1;
    }
    memcpy(out, p, n);
    out[n] = '\0';
}

void CrashReports_Summary(const tCrash_report* pReport, char* pVersion, size_t pVersion_size, char* pError, size_t pError_size, char* pTop, size_t pTop_size, int* pComplete) {
    size_t len = 0;
    char* text = CrashReports_LoadText(pReport->id, "dethrace-crash.log", &len);

    pVersion[0] = pError[0] = pTop[0] = '\0';
    *pComplete = 0;
    if (text == NULL) {
        return;
    }
    LineAfter(text, "Version: ", pVersion, pVersion_size);
    LineAfter(text, "Error: ", pError, pError_size);
    {
        const char* cs = strstr(text, "--- Call stack ---\n");

        if (cs != NULL) {
            LineAfter(cs, "--- Call stack ---\n", pTop, pTop_size);
        }
    }
    *pComplete = strstr(text, "--- End of report ---") != NULL;
    free(text);
}

int CrashReports_Read(const char* pId, const char* pName, long pOffset, long pLength, unsigned char* pBuf, long* pGot, long* pTotal, char* pError, size_t pError_size) {
    char path[900];
    FILE* f;

    if (!CrashReports_Path(pId, pName, path, sizeof(path))) {
        snprintf(pError, pError_size, "No such crash report file. Use crash_reports to list the report ids and their files.");
        return 0;
    }
    f = fopen(path, "rb");
    if (f == NULL) {
        snprintf(pError, pError_size, "The file could not be opened (it may still be written).");
        return 0;
    }
    fseek(f, 0, SEEK_END);
    *pTotal = ftell(f);
    if (pOffset < 0 || pOffset > *pTotal) {
        pOffset = *pTotal;
    }
    fseek(f, pOffset, SEEK_SET);
    *pGot = (long)fread(pBuf, 1, (size_t)pLength, f);
    fclose(f);
    return 1;
}

/* ---- SHA-256 ---- */
typedef struct {
    uint32_t h[8];
    uint64_t bytes;
    unsigned char block[64];
    size_t fill;
} tSha;

static const uint32_t K[64] = { 0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74,
    0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
    0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70,
    0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f,
    0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void ShaBlock(tSha* s, const unsigned char* p) {
    uint32_t w[64];
    uint32_t a, b, c, d, e, f, g, h;
    int i;

    for (i = 0; i < 16; i++) {
        w[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) | ((uint32_t)p[i * 4 + 2] << 8) | p[i * 4 + 3];
    }
    for (i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);

        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    // clang-format off: as the standard has it, easier to compare
    a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4]; f = s->h[5]; g = s->h[6]; h = s->h[7];
    for (i = 0; i < 64; i++) {
        uint32_t t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
        uint32_t t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));

        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
    // clang-format on
}

static void ShaAdd(tSha* s, const unsigned char* d, size_t n) {
    s->bytes += n;
    while (n > 0) {
        size_t take = 64 - s->fill;

        if (take > n) {
            take = n;
        }
        memcpy(s->block + s->fill, d, take);
        s->fill += take;
        d += take;
        n -= take;
        if (s->fill == 64) {
            ShaBlock(s, s->block);
            s->fill = 0;
        }
    }
}

int CrashReports_Sha256(const char* pId, const char* pName, char* pHex65) {
    static char cache_key[300];
    static long cache_size = -1;
    static char cache_hex[65];
    char path[900];
    char key[300];
    FILE* f;
    tSha s;
    static unsigned char buf[65536];
    size_t n;
    unsigned char pad[72];
    uint64_t bits;
    size_t padlen;
    int i;
    long size;

    if (!CrashReports_Path(pId, pName, path, sizeof(path)) || (f = fopen(path, "rb")) == NULL) {
        return 0;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    Cat(key, sizeof(key), pId, "/", pName);
    if (cache_size == size && strcmp(cache_key, key) == 0) {
        fclose(f);
        memcpy(pHex65, cache_hex, 65);
        return 1;
    }
    memset(&s, 0, sizeof(s));
    s.h[0] = 0x6a09e667;
    s.h[1] = 0xbb67ae85;
    s.h[2] = 0x3c6ef372;
    s.h[3] = 0xa54ff53a;
    s.h[4] = 0x510e527f;
    s.h[5] = 0x9b05688c;
    s.h[6] = 0x1f83d9ab;
    s.h[7] = 0x5be0cd19;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        ShaAdd(&s, buf, n);
    }
    fclose(f);
    bits = s.bytes * 8;
    padlen = (s.fill < 56) ? 56 - s.fill : 120 - s.fill;
    memset(pad, 0, sizeof(pad));
    pad[0] = 0x80;
    ShaAdd(&s, pad, padlen);
    for (i = 0; i < 8; i++) {
        pad[i] = (unsigned char)(bits >> (56 - 8 * i));
    }
    ShaAdd(&s, pad, 8);
    for (i = 0; i < 8; i++) {
        snprintf(pHex65 + i * 8, 9, "%08x", (unsigned)s.h[i]);
    }
    memcpy(cache_hex, pHex65, 65);
    Cat(cache_key, sizeof(cache_key), key, "", "");
    cache_size = size;
    return 1;
}

void CrashReports_HidePassword(const char* pCommand_line, char* pOut, size_t pOut_size) {
    static const char option[] = "--password=";
    const char* p = pCommand_line;
    size_t n = 0;
    int in_quotes = 0;
    int hiding = 0;
    int backslashes = 0;

    if (pOut_size == 0) {
        return;
    }
    for (; *p != '\0' && n + 1 < pOut_size; p++) {
        if (!hiding && strncmp(p, option, sizeof(option) - 1) == 0) {
            n += (size_t)snprintf(pOut + n, pOut_size - n, "%s***", option);
            if (n >= pOut_size) {
                n = pOut_size - 1;
            }
            p += sizeof(option) - 2; // the loop goes one further
            hiding = 1;
            backslashes = 0;
            continue;
        }
        if (*p == '"' && backslashes % 2 == 0) { // Windows: a quote after an odd number of backslashes is part of the text
            in_quotes = !in_quotes;
        }
        backslashes = *p == '\\' ? backslashes + 1 : 0;
        if (hiding && !in_quotes && (*p == ' ' || *p == '\t')) {
            hiding = 0;
        }
        if (!hiding) {
            pOut[n++] = *p;
        }
    }
    pOut[n] = '\0';
}
