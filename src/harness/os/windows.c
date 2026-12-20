// Based on https://gist.github.com/jvranish/4441299

#define _WIN32_WINNT 0x0600 // or higher (e.g., 0x0A00 for Windows 10)

#include <winsock2.h>

#include <ws2tcpip.h> // for getaddrinfo, inet_pton, etc.

#include <iphlpapi.h> // for GetAdaptersAddresses

#include <ipifcons.h>

//
#include <windows.h> // only after winsock2.h

#include <dbghelp.h>

#include "harness/config.h"
#include "harness/os.h"
#include "harness/trace.h"

#include <errno.h> /* errno, strerror */
#include <io.h>    /* _access_s, F_OK */
#include <locale.h>
#include <shlobj.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>  /* errno_t, FILE, fgets, fopen_s, fprintf*/
#include <stdlib.h> /* _splitpath */
#include <string.h> /* strcpy, strerror, strlen, strrchr */
#include <wchar.h>

#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "ws2_32.lib")

#ifndef F_OK
#define F_OK 0
#endif

void dr_dprintf(char* fmt_string, ...);

static int stack_nbr = 0;
static char windows_program_name[1024];
static char path_addr2line[1024];

static char dirname_buf[_MAX_DIR];
static char fname_buf[_MAX_FNAME];

static LPTOP_LEVEL_EXCEPTION_FILTER prevUnhandledExceptionFilter;

// Added by dethrace-wide: everything the crash handler prints also goes to dethrace-crash.log
// (next to the program), so a crash leaves a complete report even when stderr is not visible.
static FILE* s_crash_log = NULL;
static char s_exe_dir[MAX_PATH];

static void crash_printf(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    if (s_crash_log != NULL) {
        va_start(ap, fmt);
        vfprintf(s_crash_log, fmt, ap);
        va_end(ap);
        fflush(s_crash_log);
    }
}

HANDLE directory_handle = NULL;
char last_found_file[260];

#if defined(__i386__) || defined(__i486__) || defined(__i586__) || defined(__i686__) || defined(__i386) || defined(_M_IX86)
#define DETHRACE_CPU_X86 1
#elif defined(__amd64__) || defined(__amd64) || defined(__x86_64__) || defined(__x86_64) || defined(_M_X64) || defined(_M_AMD64)
#define DETHRACE_CPU_X64 1
#elif defined(__aarch64__) || defined(_M_ARM64)
#define DETHRACE_CPU_ARM64 1
#elif defined(__arm__) || defined(_M_ARM)
#define DETHRACE_CPU_ARM32 1
#endif

#if !(defined(DETHRACE_CPU_X86) || defined(DETHRACE_CPU_X64) || defined(DETHRACE_CPU_ARM32) || defined(DETHRACE_CPU_ARM64))
#pragma message("Unsupported architecture: don't know how to StackWalk")
#endif

static BOOL print_addr2line_address_location(HANDLE const hProcess, const DWORD64 address) {
    char addr2line_cmd[1024] = { 0 };
    const char* program_name = windows_program_name;
    IMAGEHLP_MODULE64 module_info;

    if (path_addr2line[0] == '\0') {
        return FALSE;
    }

    memset(&module_info, 0, sizeof(module_info));
    module_info.SizeOfStruct = sizeof(module_info);
    if (SymGetModuleInfo64(hProcess, address, &module_info)) {
        program_name = module_info.ImageName;
    }

    sprintf(addr2line_cmd, "\"%.256s\" -f -p -e %.256s %lx", path_addr2line, program_name, (long int)address);

    system(addr2line_cmd);
    return TRUE;
}

static void printf_windows_message(const char* format, ...) {
    va_list ap;
    char win_msg[512];
    FormatMessageA(
        FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL,
        GetLastError(),
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        win_msg, sizeof(win_msg) / sizeof(*win_msg),
        NULL);
    size_t win_msg_len = strlen(win_msg);
    while (win_msg[win_msg_len - 1] == '\r' || win_msg[win_msg_len - 1] == '\n' || win_msg[win_msg_len - 1] == ' ') {
        win_msg[win_msg_len - 1] = '\0';
        win_msg_len--;
    }
    va_start(ap, format);
    vfprintf(stderr, format, ap);
    va_end(ap);
    fprintf(stderr, " (%s)\n", win_msg);
}

static void init_dbghelp(HANDLE const hProcess) {

    if (!SymInitialize(hProcess, s_exe_dir[0] != '\0' ? s_exe_dir : NULL, TRUE)) {
        printf_windows_message("SymInitialize failed");
    }

    if (!SymRefreshModuleList(hProcess)) {
        printf_windows_message("SymRefreshModuleList failed");
    }
}

static void cleanup_dbghelp(HANDLE const hProcess) {

    SymCleanup(hProcess);
}

static BOOL print_dbghelp_address_location(HANDLE const hProcess, const DWORD64 address) {
    IMAGEHLP_MODULE64 module_info;
    union {
        char buffer[sizeof(SYMBOL_INFO) + MAX_SYM_NAME * sizeof(CHAR)];
        SYMBOL_INFO symbol_info;
    } symbol;
    DWORD64 dwDisplacement;
    DWORD lineColumn = 0;
    IMAGEHLP_LINE64 line;
    const char* image_file_name;
    const char* symbol_name;
    const char* file_name;
    char line_number[16];

    memset(&module_info, 0, sizeof(module_info));
    module_info.SizeOfStruct = sizeof(module_info);
    if (!SymGetModuleInfo64(hProcess, address, &module_info)) {
        return FALSE;
    }
    image_file_name = OS_Basename(module_info.ImageName);

    memset(&symbol, 0, sizeof(symbol));
    symbol.symbol_info.SizeOfStruct = sizeof(symbol.symbol_info);
    symbol.symbol_info.MaxNameLen = MAX_SYM_NAME;
    if (!SymFromAddr(hProcess, address, &dwDisplacement, &symbol.symbol_info)) {
        return FALSE;
    }
    symbol_name = symbol.symbol_info.Name;

    line.SizeOfStruct = sizeof(line);
    if (SymGetLineFromAddr64(hProcess, address, &lineColumn, &line)) {
        file_name = line.FileName;
        snprintf(line_number, sizeof(line_number), "Line %u", (unsigned int)line.LineNumber);
    } else {
        file_name = "";
        line_number[0] = '\0';
    }

    crash_printf("0x%llx %s!%s+0x%llx %s %s (module base 0x%llx, rva 0x%llx)\n", (unsigned long long)address, image_file_name, symbol_name, (unsigned long long)dwDisplacement, file_name, line_number, (unsigned long long)module_info.BaseOfImage, (unsigned long long)(address - module_info.BaseOfImage));
    return TRUE;
}

static void print_address_location(HANDLE hProcess, DWORD64 address) {
    IMAGEHLP_MODULE64 module_info;

    crash_printf("%d: ", stack_nbr++);
    if (print_dbghelp_address_location(hProcess, address)) {
        return;
    }
    if (print_addr2line_address_location(hProcess, address)) {
        return;
    }

    memset(&module_info, 0, sizeof(module_info));
    module_info.SizeOfStruct = sizeof(module_info);
    if (SymGetModuleInfo64(hProcess, address, &module_info)) {
        crash_printf("%s addr 0x%llx (module base 0x%llx, rva 0x%llx)\n", module_info.ImageName, (unsigned long long)address, (unsigned long long)module_info.BaseOfImage, (unsigned long long)(address - module_info.BaseOfImage));
        return;
    }
    crash_printf("0x%llx (no module)\n", (unsigned long long)address);
}

static void print_stacktrace(CONTEXT* context) {
    HANDLE hProcess = GetCurrentProcess();

    init_dbghelp(hProcess);

    STACKFRAME frame = { 0 };

    /* setup initial stack frame */
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrStack.Mode = AddrModeFlat;
    frame.AddrFrame.Mode = AddrModeFlat;
#if defined(DETHRACE_CPU_X86)
    DWORD machine_type = IMAGE_FILE_MACHINE_I386;
    frame.AddrFrame.Offset = context->Ebp;
    frame.AddrStack.Offset = context->Esp;
    frame.AddrPC.Offset = context->Eip;
#elif defined(DETHRACE_CPU_X64)
    DWORD machine_type = IMAGE_FILE_MACHINE_AMD64;
    frame.AddrFrame.Offset = context->Rbp;
    frame.AddrStack.Offset = context->Rsp;
    frame.AddrPC.Offset = context->Rip;
#elif defined(DETHRACE_CPU_ARM32)
    DWORD machine_type = IMAGE_FILE_MACHINE_ARM;
    frame.AddrFrame.Offset = context->Lr;
    frame.AddrStack.Offset = context->Sp;
    frame.AddrPC.Offset = context->Pc;
#elif defined(DETHRACE_CPU_ARM64)
    DWORD machine_type = IMAGE_FILE_MACHINE_ARM64;
    frame.AddrFrame.Offset = context->Fp;
    frame.AddrStack.Offset = context->Sp;
    frame.AddrPC.Offset = context->Pc;
#else
    crash_printf("Unsupported architecture: cannot produce a stacktrace\n");
#endif

    while (StackWalk(machine_type,
        GetCurrentProcess(),
        GetCurrentThread(),
        &frame,
        context,
        0,
        SymFunctionTableAccess,
        SymGetModuleBase,
        0)) {

        if (frame.AddrPC.Offset == frame.AddrReturn.Offset) {
            crash_printf("PC == Return Address => Possible endless callstack\n");
            break;
        }

        print_address_location(hProcess, frame.AddrPC.Offset);
    }
}

static LONG WINAPI windows_exception_handler(EXCEPTION_POINTERS* ExceptionInfo) {
    HANDLE hProcess;
    char log_path[MAX_PATH + 32];
    snprintf(log_path, sizeof(log_path), "%sdethrace-crash.log", s_exe_dir);
    s_crash_log = fopen(log_path, "w");
    crash_printf("dethrace crash report\n");
    crash_printf("Version: %s\n", Harness_CrashVersion());
    crash_printf("Command line: %s\n", GetCommandLineA());
    {
        MEMORYSTATUSEX mem;
        memset(&mem, 0, sizeof(mem));
        mem.dwLength = sizeof(mem);
        if (GlobalMemoryStatusEx(&mem)) {
            crash_printf("Memory: %llu MB free of %llu MB, %lu%% in use\n", (unsigned long long)(mem.ullAvailPhys >> 20), (unsigned long long)(mem.ullTotalPhys >> 20), (unsigned long)mem.dwMemoryLoad);
        }
    }
    {
        typedef LONG(WINAPI * rtl_get_version_fn)(OSVERSIONINFOW*);
        HMODULE ntdll = GetModuleHandleA("ntdll.dll");
        rtl_get_version_fn rtl_get_version = ntdll != NULL ? (rtl_get_version_fn)GetProcAddress(ntdll, "RtlGetVersion") : NULL;
        OSVERSIONINFOW os_version;
        memset(&os_version, 0, sizeof(os_version));
        os_version.dwOSVersionInfoSize = sizeof(os_version);
        if (rtl_get_version != NULL && rtl_get_version(&os_version) == 0) {
            crash_printf("Windows %lu.%lu build %lu\n", os_version.dwMajorVersion, os_version.dwMinorVersion, os_version.dwBuildNumber);
        }
    }
    crash_printf("Exception code 0x%08lx at 0x%llx\n", (unsigned long)ExceptionInfo->ExceptionRecord->ExceptionCode, (unsigned long long)(ULONG_PTR)ExceptionInfo->ExceptionRecord->ExceptionAddress);
    if (ExceptionInfo->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && ExceptionInfo->ExceptionRecord->NumberParameters >= 2) {
        crash_printf("Access violation: %s address 0x%llx\n",
            ExceptionInfo->ExceptionRecord->ExceptionInformation[0] == 0 ? "reading" : (ExceptionInfo->ExceptionRecord->ExceptionInformation[0] == 1 ? "writing" : "executing"),
            (unsigned long long)ExceptionInfo->ExceptionRecord->ExceptionInformation[1]);
    }
#if defined(DETHRACE_CPU_X64)
    crash_printf("rip=%016llx rsp=%016llx rbp=%016llx\nrax=%016llx rbx=%016llx rcx=%016llx rdx=%016llx\nrsi=%016llx rdi=%016llx\n",
        (unsigned long long)ExceptionInfo->ContextRecord->Rip, (unsigned long long)ExceptionInfo->ContextRecord->Rsp, (unsigned long long)ExceptionInfo->ContextRecord->Rbp,
        (unsigned long long)ExceptionInfo->ContextRecord->Rax, (unsigned long long)ExceptionInfo->ContextRecord->Rbx, (unsigned long long)ExceptionInfo->ContextRecord->Rcx,
        (unsigned long long)ExceptionInfo->ContextRecord->Rdx, (unsigned long long)ExceptionInfo->ContextRecord->Rsi, (unsigned long long)ExceptionInfo->ContextRecord->Rdi);
#elif defined(DETHRACE_CPU_X86)
    crash_printf("eip=%08lx esp=%08lx ebp=%08lx\neax=%08lx ebx=%08lx ecx=%08lx edx=%08lx\nesi=%08lx edi=%08lx\n",
        (unsigned long)ExceptionInfo->ContextRecord->Eip, (unsigned long)ExceptionInfo->ContextRecord->Esp, (unsigned long)ExceptionInfo->ContextRecord->Ebp,
        (unsigned long)ExceptionInfo->ContextRecord->Eax, (unsigned long)ExceptionInfo->ContextRecord->Ebx, (unsigned long)ExceptionInfo->ContextRecord->Ecx,
        (unsigned long)ExceptionInfo->ContextRecord->Edx, (unsigned long)ExceptionInfo->ContextRecord->Esi, (unsigned long)ExceptionInfo->ContextRecord->Edi);
#endif
    switch (ExceptionInfo->ExceptionRecord->ExceptionCode) {
    case EXCEPTION_ACCESS_VIOLATION:
        crash_printf("Error: EXCEPTION_ACCESS_VIOLATION\n");
        break;
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
        crash_printf("Error: EXCEPTION_ARRAY_BOUNDS_EXCEEDED\n");
        break;
    case EXCEPTION_BREAKPOINT:
        crash_printf("Error: EXCEPTION_BREAKPOINT\n");
        break;
    case EXCEPTION_DATATYPE_MISALIGNMENT:
        crash_printf("Error: EXCEPTION_DATATYPE_MISALIGNMENT\n");
        break;
    case EXCEPTION_FLT_DENORMAL_OPERAND:
        crash_printf("Error: EXCEPTION_FLT_DENORMAL_OPERAND\n");
        break;
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:
        crash_printf("Error: EXCEPTION_FLT_DIVIDE_BY_ZERO\n");
        break;
    case EXCEPTION_FLT_INEXACT_RESULT:
        crash_printf("Error: EXCEPTION_FLT_INEXACT_RESULT\n");
        break;
    case EXCEPTION_FLT_INVALID_OPERATION:
        crash_printf("Error: EXCEPTION_FLT_INVALID_OPERATION\n");
        break;
    case EXCEPTION_FLT_OVERFLOW:
        crash_printf("Error: EXCEPTION_FLT_OVERFLOW\n");
        break;
    case EXCEPTION_FLT_STACK_CHECK:
        crash_printf("Error: EXCEPTION_FLT_STACK_CHECK\n");
        break;
    case EXCEPTION_FLT_UNDERFLOW:
        crash_printf("Error: EXCEPTION_FLT_UNDERFLOW\n");
        break;
    case EXCEPTION_ILLEGAL_INSTRUCTION:
        crash_printf("Error: EXCEPTION_ILLEGAL_INSTRUCTION\n");
        break;
    case EXCEPTION_IN_PAGE_ERROR:
        crash_printf("Error: EXCEPTION_IN_PAGE_ERROR\n");
        break;
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
        crash_printf("Error: EXCEPTION_INT_DIVIDE_BY_ZERO\n");
        break;
    case EXCEPTION_INT_OVERFLOW:
        crash_printf("Error: EXCEPTION_INT_OVERFLOW\n");
        break;
    case EXCEPTION_INVALID_DISPOSITION:
        crash_printf("Error: EXCEPTION_INVALID_DISPOSITION\n");
        break;
    case EXCEPTION_NONCONTINUABLE_EXCEPTION:
        crash_printf("Error: EXCEPTION_NONCONTINUABLE_EXCEPTION\n");
        break;
    case EXCEPTION_PRIV_INSTRUCTION:
        crash_printf("Error: EXCEPTION_PRIV_INSTRUCTION\n");
        break;
    case EXCEPTION_SINGLE_STEP:
        crash_printf("Error: EXCEPTION_SINGLE_STEP\n");
        break;
    case EXCEPTION_STACK_OVERFLOW:
        crash_printf("Error: EXCEPTION_STACK_OVERFLOW\n");
        break;
    default:
        crash_printf("Error: Unrecognized Exception\n");
        break;
    }
    if (OS_crash_context_hook != NULL) {
        crash_printf("--- Game state ---\n");
        OS_crash_context_hook(crash_printf);
    }
    {
        const char* line;
        int i;
        crash_printf("--- Last log lines (oldest first) ---\n");
        for (i = 0; (line = Harness_RecentLogLine(i)) != NULL; i++) {
            crash_printf("%s\n", line);
        }
        crash_printf("--- Call stack ---\n");
    }
    fflush(stderr);
    hProcess = GetCurrentProcess();
    init_dbghelp(hProcess);
    /* If this is a stack overflow then we can't walk the stack, so just show
      where the error happened */
    if (EXCEPTION_STACK_OVERFLOW != ExceptionInfo->ExceptionRecord->ExceptionCode) {
        print_stacktrace(ExceptionInfo->ContextRecord);
    } else {
#if defined(DETHRACE_CPU_X86)
        DWORD64 addr = (DWORD64)ExceptionInfo->ContextRecord->Eip;
#elif defined(DETHRACE_CPU_X64)
        DWORD64 addr = (DWORD64)ExceptionInfo->ContextRecord->Rip;
#elif defined(DETHRACE_CPU_ARM32) || defined(DETHRACE_CPU_ARM64)
        DWORD64 addr = (DWORD64)ExceptionInfo->ContextRecord->Pc;
#endif
        print_address_location(hProcess, addr);
    }
    cleanup_dbghelp(hProcess);

    // A minidump next to the log (threads, stacks, registers, modules), for a debugger
    {
        char dump_path[MAX_PATH + 32];
        HANDLE dump_file;
        snprintf(dump_path, sizeof(dump_path), "%sdethrace-crash.dmp", s_exe_dir);
        dump_file = CreateFileA(dump_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (dump_file != INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION mei;
            mei.ThreadId = GetCurrentThreadId();
            mei.ExceptionPointers = ExceptionInfo;
            mei.ClientPointers = FALSE;
            MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dump_file, MiniDumpNormal, &mei, NULL, NULL);
            CloseHandle(dump_file);
            crash_printf("Wrote %s\n", dump_path);
        }
    }
    if (s_crash_log != NULL) {
        fclose(s_crash_log);
        s_crash_log = NULL;
    }

    return EXCEPTION_EXECUTE_HANDLER;
}

void OS_InstallSignalHandler(char* program_name) {
    const char* env_addr2line;

    path_addr2line[0] = '\0';
    env_addr2line = getenv("ADDR2LINE");
    if (env_addr2line != NULL) {
        errno_t e = _access_s(env_addr2line, F_OK);
        if (e == 0) {
            strcpy(path_addr2line, env_addr2line);
        } else {
            fprintf(stderr, "ADDR2LINE does not exist (%s)\n", path_addr2line);
        }
    }
    strcpy(windows_program_name, program_name);
    {
        char* slash;
        DWORD n = GetModuleFileNameA(NULL, s_exe_dir, sizeof(s_exe_dir));
        if (n == 0 || n >= sizeof(s_exe_dir)) {
            s_exe_dir[0] = '\0';
        } else if ((slash = strrchr(s_exe_dir, '\\')) != NULL) {
            slash[1] = '\0';
        }
    }
    prevUnhandledExceptionFilter = SetUnhandledExceptionFilter(windows_exception_handler);
}

void OS_RemoveSignalHandler(void) {
    SetUnhandledExceptionFilter(prevUnhandledExceptionFilter);
    prevUnhandledExceptionFilter = NULL;
}

char* OS_GetFirstFileInDirectory(char* path) {
    char with_extension[256];
    WIN32_FIND_DATA find_data;

    strcpy(with_extension, path);
    strcat(with_extension, "\\*.???");
    directory_handle = FindFirstFile(with_extension, &find_data);
    if (directory_handle == INVALID_HANDLE_VALUE) {
        return NULL;
    }
    strcpy(last_found_file, find_data.cFileName);
    return last_found_file;
}

// Required: continue directory iteration. If no more files, return NULL
char* OS_GetNextFileInDirectory(void) {
    WIN32_FIND_DATA find_data;
    if (directory_handle == NULL) {
        return NULL;
    }

    while (FindNextFile(directory_handle, &find_data)) {
        strcpy(last_found_file, find_data.cFileName);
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
