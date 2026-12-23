// Based on https://gist.github.com/jvranish/4441299

#define _WIN32_WINNT 0x0600 // or higher (e.g., 0x0A00 for Windows 10)

#include <winsock2.h>

#include <ws2tcpip.h> // for getaddrinfo, inet_pton, etc.

#include <iphlpapi.h> // for GetAdaptersAddresses

#include <ipifcons.h>

//
#include <windows.h> // only after winsock2.h

#include <dbghelp.h>
#include <tlhelp32.h>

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
#pragma comment(lib, "advapi32.lib")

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

// The same report also goes to a folder every local account can read (C:\ProgramData\dethrace\crashes\<time>-<version>-<pid>\), and a copy of the
// first part (what the crash was and where) goes into the Windows Application event log.
static FILE* s_crash_log_shared = NULL;
static char s_report_dir[MAX_PATH + 96]; // with a trailing backslash, empty when the folder could not be made
static char s_report_text[16384];        // the text written so far, for the event log
static size_t s_report_len = 0;

static void crash_printf(const char* fmt, ...) {
    va_list ap;
    static char line[2048]; // static: after a stack overflow there is hardly any stack left
    size_t n;

    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    n = strlen(line);
    if (s_report_len + n < sizeof(s_report_text)) {
        memcpy(s_report_text + s_report_len, line, n + 1);
        s_report_len += n;
    }
    if (s_crash_log != NULL) {
        fputs(line, s_crash_log);
        fflush(s_crash_log);
    }
    if (s_crash_log_shared != NULL) {
        fputs(line, s_crash_log_shared);
        fflush(s_crash_log_shared);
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

static const char* program_data_dir(void) {
    const char* pd = getenv("ProgramData");

    return (pd != NULL && pd[0] != '\0') ? pd : "C:\\ProgramData";
}

// Makes ...\dethrace\crashes\<time>-<version>-<pid>\ (the folders inherit the permissions of ProgramData: every user can read them).
static void make_report_dir(void) {
    char base[MAX_PATH + 32];
    char ver[40];
    const char* v = Harness_CrashVersion();
    size_t i;
    size_t n = 0;
    SYSTEMTIME st;

    s_report_dir[0] = '\0';
    for (i = 0; v != NULL && v[i] != '\0' && n < sizeof(ver) - 1; i++) {
        char c = v[i];
        ver[n++] = ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-') ? c : '_';
    }
    ver[n] = '\0';
    GetLocalTime(&st);
    snprintf(base, sizeof(base), "%s\\dethrace", program_data_dir());
    CreateDirectoryA(base, NULL);
    snprintf(base, sizeof(base), "%s\\dethrace\\crashes", program_data_dir());
    CreateDirectoryA(base, NULL);
    snprintf(s_report_dir, sizeof(s_report_dir), "%s\\%04d%02d%02d-%02d%02d%02d-%s-%lu", base, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, ver,
        (unsigned long)GetCurrentProcessId());
    if (!CreateDirectoryA(s_report_dir, NULL)) {
        s_report_dir[0] = '\0';
        return;
    }
    strcat(s_report_dir, "\\");
}

// Keeps the 10 newest report folders (the names start with the time).
static void prune_reports(void) {
    char pattern[MAX_PATH + 40];
    char names[128][64];
    int count = 0;
    int i;
    int j;
    WIN32_FIND_DATAA fd;
    HANDLE h;

    snprintf(pattern, sizeof(pattern), "%s\\dethrace\\crashes\\*", program_data_dir());
    h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return;
    }
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != '.' && strlen(fd.cFileName) < sizeof(names[0]) && count < 128) {
            strcpy(names[count++], fd.cFileName);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    for (i = 0; i < count; i++) {
        for (j = i + 1; j < count; j++) {
            if (strcmp(names[j], names[i]) < 0) {
                char t[64];
                strcpy(t, names[i]);
                strcpy(names[i], names[j]);
                strcpy(names[j], t);
            }
        }
    }
    for (i = 0; i < count - 10; i++) {
        char dir[MAX_PATH + 120];
        char file[MAX_PATH + 160];

        snprintf(dir, sizeof(dir), "%s\\dethrace\\crashes\\%s", program_data_dir(), names[i]);
        snprintf(file, sizeof(file), "%s\\*", dir);
        h = FindFirstFileA(file, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    snprintf(file, sizeof(file), "%s\\%s", dir, fd.cFileName);
                    DeleteFileA(file);
                }
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
        RemoveDirectoryA(dir);
    }
}

// The bytes at an address, if they can be read: for a look at what the code or a pointer register points to.
static void report_bytes(const char* label, DWORD64 addr, int before, int count) {
    MEMORY_BASIC_INFORMATION mbi;
    DWORD64 start = addr >= (DWORD64)before ? addr - (DWORD64)before : addr;
    int i;

    if (addr < 0x10000 || VirtualQuery((LPCVOID)(ULONG_PTR)start, &mbi, sizeof(mbi)) != sizeof(mbi) || mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) {
        return;
    }
    {
        DWORD64 end = (DWORD64)(ULONG_PTR)mbi.BaseAddress + mbi.RegionSize;

        if (start + (DWORD64)count > end) {
            count = (int)(end - start);
        }
    }
    crash_printf("%s %016llx:", label, (unsigned long long)start);
    for (i = 0; i < count; i++) {
        crash_printf(" %02x", ((const unsigned char*)(ULONG_PTR)start)[i]);
    }
    crash_printf("\n");
}

static void report_modules(void) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetCurrentProcessId());
    MODULEENTRY32 me;

    crash_printf("--- Modules (base, size, path) ---\n");
    if (snap == INVALID_HANDLE_VALUE) {
        crash_printf("(module list not available)\n");
        return;
    }
    memset(&me, 0, sizeof(me));
    me.dwSize = sizeof(me);
    if (Module32First(snap, &me)) {
        do {
            crash_printf("%016llx %8lx %s\n", (unsigned long long)(ULONG_PTR)me.modBaseAddr, (unsigned long)me.modBaseSize, me.szExePath);
        } while (Module32Next(snap, &me));
    }
    CloseHandle(snap);
}

// Every region of the address space: base, size, state, protection, type; and where the faulting address falls.
static void report_memory_map(DWORD64 fault) {
    MEMORY_BASIC_INFORMATION mbi;
    ULONG_PTR addr = 0;
    DWORD64 before_end = 0;
    DWORD64 before_start = 0;
    DWORD64 after_start = 0;
    DWORD64 after_end = 0;
    int rows = 0;

    crash_printf("--- Memory map (base, size, state, protect, type) ---\n");
    while (rows < 30000 && VirtualQuery((LPCVOID)addr, &mbi, sizeof(mbi)) == sizeof(mbi)) {
        DWORD64 b = (DWORD64)(ULONG_PTR)mbi.BaseAddress;
        DWORD64 e = b + mbi.RegionSize;

        if (mbi.State != MEM_FREE) {
            crash_printf("%016llx %10llx %s prot=%03lx %s\n", (unsigned long long)b, (unsigned long long)mbi.RegionSize, mbi.State == MEM_COMMIT ? "commit " : "reserve",
                (unsigned long)mbi.Protect, mbi.Type == MEM_IMAGE ? "image" : (mbi.Type == MEM_MAPPED ? "mapped" : "private"));
            if (e <= fault) {
                before_start = b;
                before_end = e;
            } else if (b > fault && after_start == 0) {
                after_start = b;
                after_end = e;
            }
        }
        rows++;
        if (e <= (DWORD64)addr) {
            break;
        }
        addr = (ULONG_PTR)e;
    }
    crash_printf("--- Faulting address 0x%llx ---\n", (unsigned long long)fault);
    if (VirtualQuery((LPCVOID)(ULONG_PTR)fault, &mbi, sizeof(mbi)) == sizeof(mbi)) {
        crash_printf("lies in a region %016llx..%016llx, state %s, protect %03lx\n", (unsigned long long)(ULONG_PTR)mbi.BaseAddress,
            (unsigned long long)((ULONG_PTR)mbi.BaseAddress + mbi.RegionSize), mbi.State == MEM_FREE ? "FREE (not mapped)" : (mbi.State == MEM_COMMIT ? "commit" : "reserve"), (unsigned long)mbi.Protect);
    }
    if (before_end != 0) {
        crash_printf("nearest mapped region below: %016llx..%016llx (%llu bytes before the address)\n", (unsigned long long)before_start, (unsigned long long)before_end,
            (unsigned long long)(fault - before_end));
    }
    if (after_start != 0) {
        crash_printf("nearest mapped region above: %016llx..%016llx (%llu bytes after the address)\n", (unsigned long long)after_start, (unsigned long long)after_end,
            (unsigned long long)(after_start - fault));
    }
}

static void report_to_event_log(DWORD code) {
    HANDLE h = RegisterEventSourceA(NULL, "dethrace");
    static char msg[9000];
    const char* strings[1];

    if (h == NULL) {
        return;
    }
    snprintf(msg, sizeof(msg), "dethrace %s crashed (exception 0x%08lx).\r\nFull report, dump and memory map: %s\r\n\r\n%s", Harness_CrashVersion(), (unsigned long)code,
        s_report_dir[0] ? s_report_dir : "(shared folder could not be created, see dethrace-crash.log next to the program)", s_report_text);
    msg[sizeof(msg) - 1] = '\0';
    strings[0] = msg;
    ReportEventA(h, EVENTLOG_ERROR_TYPE, 0, 1000, NULL, 1, 0, strings, NULL);
    DeregisterEventSource(h);
}

static LONG WINAPI windows_exception_handler(EXCEPTION_POINTERS* ExceptionInfo) {
    HANDLE hProcess;
    char log_path[MAX_PATH + 32];
    snprintf(log_path, sizeof(log_path), "%sdethrace-crash.log", s_exe_dir);
    s_crash_log = fopen(log_path, "w");
    make_report_dir();
    if (s_report_dir[0] != '\0') {
        char shared_log[MAX_PATH + 160];

        snprintf(shared_log, sizeof(shared_log), "%sdethrace-crash.log", s_report_dir);
        s_crash_log_shared = fopen(shared_log, "w");
    }
    crash_printf("dethrace crash report\n");
    if (s_report_dir[0] != '\0') {
        crash_printf("Report folder: %s\n", s_report_dir);
    }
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

    report_to_event_log(ExceptionInfo->ExceptionRecord->ExceptionCode);
    {
        // more for whoever reads the report: bytes around the code and the registers, the modules, the whole memory map
        DWORD64 fault = ExceptionInfo->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && ExceptionInfo->ExceptionRecord->NumberParameters >= 2
            ? (DWORD64)ExceptionInfo->ExceptionRecord->ExceptionInformation[1]
            : (DWORD64)(ULONG_PTR)ExceptionInfo->ExceptionRecord->ExceptionAddress;

        crash_printf("--- Memory around the code and the registers ---\n");
#if defined(DETHRACE_CPU_X64)
        {
            const CONTEXT* c = ExceptionInfo->ContextRecord;
            int k;

            report_bytes("code ", c->Rip, 16, 48);
            report_bytes("rsp  ", c->Rsp, 0, 128);
            report_bytes("rax  ", c->Rax, 0, 32);
            report_bytes("rbx  ", c->Rbx, 0, 32);
            report_bytes("rcx  ", c->Rcx, 0, 32);
            report_bytes("rdx  ", c->Rdx, 0, 32);
            report_bytes("rsi  ", c->Rsi, 0, 32);
            report_bytes("rdi  ", c->Rdi, 0, 32);
            report_bytes("rbp  ", c->Rbp, 0, 32);
            crash_printf("r8=%016llx r9=%016llx r10=%016llx r11=%016llx\nr12=%016llx r13=%016llx r14=%016llx r15=%016llx eflags=%08lx\n", (unsigned long long)c->R8,
                (unsigned long long)c->R9, (unsigned long long)c->R10, (unsigned long long)c->R11, (unsigned long long)c->R12, (unsigned long long)c->R13, (unsigned long long)c->R14,
                (unsigned long long)c->R15, (unsigned long)c->EFlags);
            for (k = 0; k < 16; k++) {
                crash_printf("xmm%d=%016llx%016llx\n", k, (unsigned long long)c->FltSave.XmmRegisters[k].High, (unsigned long long)c->FltSave.XmmRegisters[k].Low);
            }
        }
#elif defined(DETHRACE_CPU_X86)
        report_bytes("code ", (DWORD64)ExceptionInfo->ContextRecord->Eip, 16, 48);
        report_bytes("esp  ", (DWORD64)ExceptionInfo->ContextRecord->Esp, 0, 128);
#endif
        report_modules();
        report_memory_map(fault);
    }

    // A minidump (threads and their stacks, registers, modules, memory regions, the data of the program), in the shared folder and next to the log
    {
        char dump_path[MAX_PATH + 160];
        char dump_copy[MAX_PATH + 32];
        HANDLE dump_file;
        snprintf(dump_copy, sizeof(dump_copy), "%sdethrace-crash.dmp", s_exe_dir);
        if (s_report_dir[0] != '\0') {
            snprintf(dump_path, sizeof(dump_path), "%sdethrace-crash.dmp", s_report_dir);
        } else {
            snprintf(dump_path, sizeof(dump_path), "%s", dump_copy);
        }
        dump_file = CreateFileA(dump_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (dump_file != INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION mei;
            mei.ThreadId = GetCurrentThreadId();
            mei.ExceptionPointers = ExceptionInfo;
            mei.ClientPointers = FALSE;
            MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dump_file, (MINIDUMP_TYPE)(MiniDumpWithDataSegs | MiniDumpWithFullMemoryInfo | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules | MiniDumpWithIndirectlyReferencedMemory), &mei, NULL, NULL);
            CloseHandle(dump_file);
            crash_printf("Wrote %s\n", dump_path);
            if (strcmp(dump_path, dump_copy) != 0) {
                CopyFileA(dump_path, dump_copy, FALSE);
            }
        }
    }
    if (s_crash_log_shared != NULL) {
        fclose(s_crash_log_shared);
        s_crash_log_shared = NULL;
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
    prune_reports();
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
