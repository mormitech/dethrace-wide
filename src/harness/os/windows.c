#define _WIN32_WINNT 0x0600 // or higher (e.g., 0x0A00 for Windows 10)

#include <winsock2.h>

#include <ws2tcpip.h> // for getaddrinfo, inet_pton, etc.

#include <iphlpapi.h> // for GetAdaptersAddresses

#include <ipifcons.h>

//
#include <windows.h> // only after winsock2.h

#include "harness/config.h"
#include "harness/os.h"
#include "harness/trace.h"
#include "harness/text.h"

#include <errno.h> /* errno, strerror */
#include <shlobj.h>
#include <stdio.h>  /* errno_t, FILE, fgets, fopen_s, fprintf*/
#include <stdlib.h> /* _splitpath */
#include <string.h> /* strcpy, strerror, strlen, strrchr */

#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "ws2_32.lib")

static char dirname_buf[_MAX_DIR];
static char fname_buf[_MAX_FNAME];
HANDLE directory_handle = NULL;
char last_found_file[260];

char* OS_GetFirstFileInDirectory(char* path) {
    char with_extension[256];
    WIN32_FIND_DATA find_data;

    snprintf(with_extension, sizeof(with_extension), "%s\\*.???", path);
    directory_handle = FindFirstFile(with_extension, &find_data);
    if (directory_handle == INVALID_HANDLE_VALUE) {
        return NULL;
    }
    Text_Copy(last_found_file, sizeof(last_found_file), find_data.cFileName);
    return last_found_file;
}

// Required: continue directory iteration. If no more files, return NULL
char* OS_GetNextFileInDirectory(void) {
    WIN32_FIND_DATA find_data;
    if (directory_handle == NULL) {
        return NULL;
    }

    while (FindNextFile(directory_handle, &find_data)) {
        Text_Copy(last_found_file, sizeof(last_found_file), find_data.cFileName);
        return last_found_file;
    }
    FindClose(directory_handle);
    return NULL;
}

FILE* OS_fopen(const char* pathname, const char* mode) {
    FILE* f;
    errno_t err;

    f = NULL;
    err = fopen_s(&f, pathname, mode);
    if (harness_game_config.verbose) {
        if (err != 0) {
            fprintf(stderr, "Failed to open \"%s\" (%s)\r\n", pathname, strerror(err));
        }
    }

    return f;
}

size_t OS_ConsoleReadPassword(char* pBuffer, size_t pBufferLen) {
    // FIXME: unsafe implementation (echos the password)
    pBuffer[0] = '\0';
    fgets(pBuffer, pBufferLen, stdin);
    return strlen(pBuffer);
}

char* OS_Dirname(const char* path) {
    _splitpath(path, NULL, dirname_buf, NULL, NULL);
    return dirname_buf;
}

char* OS_Basename(const char* path) {
    _splitpath(path, NULL, NULL, fname_buf, NULL);
    return fname_buf;
}

char* OS_GetWorkingDirectory(char* argv0) {
    return OS_Dirname(argv0);
}

int OS_GetPrefPath(char* dest, char* app) {
    const char* base = NULL;
    char path[1024];
    char full[1024];

    static char appdata[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_APPDATA, NULL, 0, appdata))) {
        base = appdata;
    }

    if (base == NULL) {
        return -1;
    }

    snprintf(full, sizeof(full), "%s/%s/", base, app);
    CreateDirectoryA(full, NULL);

    strcpy(dest, full);
    return 0;
}

int OS_GetAdapterAddress(char* name, void* pSockaddr_in) {
    DWORD ret, bufLen = 15000;
    IP_ADAPTER_ADDRESSES* adapter_addrs = (IP_ADAPTER_ADDRESSES*)malloc(bufLen);
    int found = 0;

    if (!adapter_addrs) {
        fprintf(stderr, "Memory allocation failed.\n");
        return 0;
    }

    // Convert input name to wide char
    wchar_t wideName[256] = { 0 };
    if (name && strlen(name) > 0) {
        mbstowcs(wideName, name, sizeof(wideName) / sizeof(wideName[0]) - 1);
    }

    ret = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, NULL, adapter_addrs, &bufLen);
    if (ret == ERROR_BUFFER_OVERFLOW) {
        free(adapter_addrs);
        adapter_addrs = (IP_ADAPTER_ADDRESSES*)malloc(bufLen);
        if (!adapter_addrs)
            return 0;
        ret = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, NULL, adapter_addrs, &bufLen);
    }

    if (ret != NO_ERROR) {
        free(adapter_addrs);
        return 0;
    }

    for (IP_ADAPTER_ADDRESSES* aa = adapter_addrs; aa != NULL; aa = aa->Next) {
        LOG_DEBUG2("name: %s", aa->FriendlyName); // Skip if name is provided and doesn't match FriendlyName
        if (wcslen(wideName) > 0 && wcscmp(aa->FriendlyName, wideName) != 0)
            continue;

        for (IP_ADAPTER_UNICAST_ADDRESS* ua = aa->FirstUnicastAddress; ua != NULL; ua = ua->Next) {
            if (ua->Address.lpSockaddr->sa_family == AF_INET) {
                struct sockaddr_in* sa_in = (struct sockaddr_in*)ua->Address.lpSockaddr;
                *((struct sockaddr_in*)pSockaddr_in) = *sa_in;
                found = 1;
                goto cleanup;
            }
        }
    }

cleanup:
    free(adapter_addrs);
    return found;
}

int OS_InitSockets(void) {
    WSADATA wsadata;
    return WSAStartup(MAKEWORD(2, 2), &wsadata);
}

int OS_GetLastSocketError(void) {
    return WSAGetLastError();
}

void OS_CleanupSockets(void) {
    WSACleanup();
}

int OS_SetSocketNonBlocking(int socket) {
    unsigned long nobio = 1;
    return ioctlsocket(socket, FIONBIO, &nobio);
}

int OS_CloseSocket(int socket) {
    return closesocket(socket);
}
