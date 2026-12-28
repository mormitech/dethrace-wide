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
#include "harness/crashreports.h"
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
#include <signal.h>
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

// Added by dethrace-wide: everything the crash handler prints also goes to dethrace-crash.log (next to the program) and to a copy in a folder every local
// account can read (C:\ProgramData\dethrace\crashes\<time>-<version>-<pid>\); the start of it goes into the Windows Application event log.
// The report is written with static buffers and WriteFile only (no malloc, no stdio): after heap corruption the heap cannot be used.
static HANDLE s_hlog = INVALID_HANDLE_VALUE;
static HANDLE s_hlog_shared = INVALID_HANDLE_VALUE;
static char s_exe_dir[MAX_PATH];
static char s_report_dir[MAX_PATH + 96]; // with a trailing backslash, empty when the folder could not be made
static char s_report_text[65536];        // the text written so far: for the files that are opened later, and its start for the event log
static HANDLE s_hlog_session = INVALID_HANDLE_VALUE; // the marker file of this run, open since the start: gets the text first
static size_t s_report_len = 0;

// The report files always end properly, whatever stops the report: after every piece of text this end is written too, and the next piece goes over it.
// (With a damaged heap Windows may end the program in the middle of the symbols or the dump, without running any more code of it.)
static const char kCutShort[] = "\n(the program ended here, while this report was being written; the rest is missing)\n--- End of report ---\n";

static void crash_write_file(HANDLE h, const char* text, size_t n) {
    DWORD written;

    if (h == INVALID_HANDLE_VALUE) {
        return;
    }
    WriteFile(h, text, (DWORD)n, &written, NULL);
    if (n >= 24 && strstr(text, "--- End of report ---") != NULL) {
        SetEndOfFile(h); // the real end: nothing of the other one is left behind it
    } else if (WriteFile(h, kCutShort, (DWORD)(sizeof(kCutShort) - 1), &written, NULL)) {
        SetFilePointer(h, -(LONG)written, NULL, FILE_CURRENT);
    }
}

static void crash_write(const char* text, size_t n) {
    DWORD written;

    if (s_hlog_session != INVALID_HANDLE_VALUE) {
        WriteFile(s_hlog_session, text, (DWORD)n, &written, NULL);
    }
    crash_write_file(s_hlog, text, n);
    crash_write_file(s_hlog_shared, text, n);
    {
        HANDLE err = GetStdHandle(STD_ERROR_HANDLE);

        if (err != NULL && err != INVALID_HANDLE_VALUE) {
            WriteFile(err, text, (DWORD)n, &written, NULL);
        }
    }
    if (s_report_len + n < sizeof(s_report_text)) {
        memcpy(s_report_text + s_report_len, text, n);
        s_report_len += n;
        s_report_text[s_report_len] = '\0';
    }
}

static void crash_printf(const char* fmt, ...) {
    static char line[2048]; // only the report thread prints
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (n < 0) {
        return;
    }
    if ((size_t)n >= sizeof(line)) {
        n = (int)sizeof(line) - 1;
    }
    crash_write(line, (size_t)n);
}

// Without the game password. Made when the game starts, as a crashed program must do as little as possible
static const char* command_line(void) {
    static char text[1024];

    if (text[0] == '\0') {
        CrashReports_HidePassword(GetCommandLineA(), text, sizeof(text));
    }
    return text;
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

#ifdef DETHRACE_ASAN
void __asan_set_error_report_callback(void (*callback)(const char*));
static void asan_report(const char* text);
void __sanitizer_set_death_callback(void (*callback)(void));
static void asan_death(void);
#endif

static void print_stacktrace(CONTEXT* context, HANDLE hThread) {
    HANDLE hProcess = GetCurrentProcess();

    stack_nbr = 0;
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
        hProcess,
        hThread,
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
static const char* s_dir_suffix = "";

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
    snprintf(s_report_dir, sizeof(s_report_dir), "%s\\%04d%02d%02d-%02d%02d%02d-%s-%lu%s", base, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, ver,
        (unsigned long)GetCurrentProcessId(), s_dir_suffix);
    if (!CreateDirectoryA(s_report_dir, NULL)) {
        s_report_dir[0] = '\0';
        return;
    }
    strcat(s_report_dir, "\\");
}

// Keeps the 10 newest report folders and the 5 newest about lost runs (the names start with the time).
static void prune_reports(void) {
    int real = 0;
    int lost = 0;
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
    // counted from the newest: the small "-lost" ones must not push out real reports with a dump
    for (i = count - 1; i >= 0; i--) {
        char dir[MAX_PATH + 120];
        char file[MAX_PATH + 160];

        if (strstr(names[i], "-lost") != NULL ? ++lost <= 5 : ++real <= 10) {
            continue;
        }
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

// ---- The crash report is written by a thread made in advance (so a stack overflow or a damaged heap does not stop it), the crashing thread waits for it ----

static const char* exception_name(DWORD code) {
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return "EXCEPTION_ACCESS_VIOLATION";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
    case EXCEPTION_BREAKPOINT: return "EXCEPTION_BREAKPOINT";
    case EXCEPTION_DATATYPE_MISALIGNMENT: return "EXCEPTION_DATATYPE_MISALIGNMENT";
    case EXCEPTION_FLT_DENORMAL_OPERAND: return "EXCEPTION_FLT_DENORMAL_OPERAND";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO: return "EXCEPTION_FLT_DIVIDE_BY_ZERO";
    case EXCEPTION_FLT_INEXACT_RESULT: return "EXCEPTION_FLT_INEXACT_RESULT";
    case EXCEPTION_FLT_INVALID_OPERATION: return "EXCEPTION_FLT_INVALID_OPERATION";
    case EXCEPTION_FLT_OVERFLOW: return "EXCEPTION_FLT_OVERFLOW";
    case EXCEPTION_FLT_STACK_CHECK: return "EXCEPTION_FLT_STACK_CHECK";
    case EXCEPTION_FLT_UNDERFLOW: return "EXCEPTION_FLT_UNDERFLOW";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "EXCEPTION_ILLEGAL_INSTRUCTION";
    case EXCEPTION_IN_PAGE_ERROR: return "EXCEPTION_IN_PAGE_ERROR";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "EXCEPTION_INT_DIVIDE_BY_ZERO";
    case EXCEPTION_INT_OVERFLOW: return "EXCEPTION_INT_OVERFLOW";
    case EXCEPTION_INVALID_DISPOSITION: return "EXCEPTION_INVALID_DISPOSITION";
    case EXCEPTION_NONCONTINUABLE_EXCEPTION: return "EXCEPTION_NONCONTINUABLE_EXCEPTION";
    case EXCEPTION_PRIV_INSTRUCTION: return "EXCEPTION_PRIV_INSTRUCTION";
    case EXCEPTION_SINGLE_STEP: return "EXCEPTION_SINGLE_STEP";
    case EXCEPTION_STACK_OVERFLOW: return "EXCEPTION_STACK_OVERFLOW";
    case 0xc0000374: return "STATUS_HEAP_CORRUPTION (the heap was damaged)";
    case 0xc0000409: return "STATUS_STACK_BUFFER_OVERRUN / fail fast";
    case 0x40000015: return "abort() was called";
    case 0xc000000d: return "invalid parameter passed to a C runtime function";
    default: return "Unrecognized exception";
    }
}

#ifdef _MSC_VER
#define CRASH_TRY __try
#define CRASH_EXCEPT(what) __except (EXCEPTION_EXECUTE_HANDLER) { crash_printf("(%s failed: the program crashed while writing this part)\n", what); }
#else
#define CRASH_TRY
#define CRASH_EXCEPT(what)
#endif

#if defined(DETHRACE_CPU_X64)
#define CTX_PC(c) ((c)->Rip)
#define CTX_SP(c) ((c)->Rsp)
#elif defined(DETHRACE_CPU_X86)
#define CTX_PC(c) ((c)->Eip)
#define CTX_SP(c) ((c)->Esp)
#else
#define CTX_PC(c) ((c)->Pc)
#define CTX_SP(c) ((c)->Sp)
#endif

static EXCEPTION_RECORD s_rec;
static CONTEXT s_ctx;
static EXCEPTION_POINTERS s_ptrs;
static DWORD s_crash_tid;
static DWORD s_worker_tid;
static HANDLE s_req_event;
static HANDLE s_text_event; // part one of the report is written
static HANDLE s_done_event;
static HANDLE s_worker;
static volatile LONG s_report_started;
static volatile LONG s_essentials_done; // the text and the dump are on disk
static HANDLE s_session_h = INVALID_HANDLE_VALUE; // the marker file of this run, see below
static void session_end(void);
static void session_end_with_program(void);
static void end_after_report(void);
static void drop_debug_right(void);
static void session_breadcrumb(const EXCEPTION_RECORD* rec, DWORD tid);
static const DWORD kReportTimeoutMs = 60000;
// A part of the report that does not finish in its time (DbgHelp waiting for a heap lock that the crashed code still holds, say) ends the program:
// the player must not sit in front of a black screen for a minute.
static volatile DWORD s_stage_start;
static volatile DWORD s_stage_limit_ms;
static const char* volatile s_stage_name = "";

static void begin_stage(const char* name, DWORD limit_ms) {
    s_stage_name = name;
    s_stage_limit_ms = limit_ms;
    s_stage_start = GetTickCount();
}

// The loaded modules, read while the program is healthy: asking Windows for a module's name takes memory from the heap, and after heap corruption the
// crashed thread still holds the heap's lock (the report of v1.0.28 stopped there)
static struct {
    DWORD64 base;
    DWORD64 size;
    char name[64];
    char path[MAX_PATH];
} s_mods[256];
static volatile LONG s_mod_count = 0;

static void cache_modules(void) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetCurrentProcessId());
    MODULEENTRY32 me;
    LONG n = 0;

    if (snap == INVALID_HANDLE_VALUE) {
        return;
    }
    memset(&me, 0, sizeof(me));
    me.dwSize = sizeof(me);
    if (Module32First(snap, &me)) {
        do {
            s_mods[n].base = (DWORD64)(ULONG_PTR)me.modBaseAddr;
            s_mods[n].size = me.modBaseSize;
            snprintf(s_mods[n].name, sizeof(s_mods[n].name), "%s", me.szModule);
            snprintf(s_mods[n].path, sizeof(s_mods[n].path), "%s", me.szExePath);
            n++;
        } while (n < 256 && Module32Next(snap, &me));
    }
    CloseHandle(snap);
    s_mod_count = n;
}

static void report_modules(void) {
    LONG i;

    crash_printf("--- Modules (base, size, path; read when the program was healthy) ---\n");
    for (i = 0; i < s_mod_count; i++) {
        crash_printf("%016llx %8llx %s\n", (unsigned long long)s_mods[i].base, (unsigned long long)s_mods[i].size, s_mods[i].path);
    }
}

// "module+0x123" without using the heap or the loader; 0 when the address is not in a module
static int describe_code_address(DWORD64 addr, char* out, size_t size) {
    MEMORY_BASIC_INFORMATION mbi;
    LONG i;

    if (addr < 0x10000) {
        return 0;
    }
    for (i = 0; i < s_mod_count; i++) {
        if (addr >= s_mods[i].base && addr - s_mods[i].base < s_mods[i].size) {
            snprintf(out, size, "%s+0x%llx", s_mods[i].name, (unsigned long long)(addr - s_mods[i].base));
            return 1;
        }
    }
    // loaded after the list was read
    if (VirtualQuery((LPCVOID)(ULONG_PTR)addr, &mbi, sizeof(mbi)) == sizeof(mbi) && mbi.State == MEM_COMMIT && mbi.Type == MEM_IMAGE) {
        snprintf(out, size, "(module at %016llx)+0x%llx", (unsigned long long)(ULONG_PTR)mbi.AllocationBase, (unsigned long long)(addr - (DWORD64)(ULONG_PTR)mbi.AllocationBase));
        return 1;
    }
    return 0;
}

// The stack of the crashing thread without symbols and without allocating: unwind data from the program itself, then module and offset
static void report_unwind(void) {
    int i;
    CONTEXT c = s_ctx;

    crash_printf("--- Call stack (unwound without symbols; module and offset) ---\n");
    for (i = 0; i < 64; i++) {
        DWORD64 pc = (DWORD64)CTX_PC(&c);
        char where[120];

        if (pc == 0) {
            break;
        }
        if (describe_code_address(pc, where, sizeof(where))) {
            crash_printf("%d: %016llx %s\n", i, (unsigned long long)pc, where);
        } else {
            crash_printf("%d: %016llx (no module)\n", i, (unsigned long long)pc);
        }
#if defined(DETHRACE_CPU_X64)
        {
            DWORD64 image_base = 0;
            PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(c.Rip, &image_base, NULL);

            if (fn == NULL) {
                // a leaf function: the return address is on top of the stack
                if (c.Rsp < 0x10000 || IsBadReadPtr((const void*)(ULONG_PTR)c.Rsp, 8)) {
                    break;
                }
                c.Rip = *(const DWORD64*)(ULONG_PTR)c.Rsp;
                c.Rsp += 8;
            } else {
                PVOID handler_data = NULL;
                DWORD64 establisher = 0;

                RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, c.Rip, fn, &c, &handler_data, &establisher, NULL);
            }
        }
#elif defined(DETHRACE_CPU_X86)
        {
            const DWORD* frame = (const DWORD*)(ULONG_PTR)c.Ebp;

            if (frame == NULL || ((ULONG_PTR)frame & 3) != 0 || IsBadReadPtr(frame, 8)) {
                break;
            }
            c.Eip = frame[1];
            c.Ebp = frame[0];
        }
#else
        break;
#endif
    }
}

// Stack values that point into a loaded module, with module and offset: needs no symbols, so it works whatever state the program is in
static void report_raw_stack(DWORD64 sp) {
    int hits = 0;
    int i;
    MEMORY_BASIC_INFORMATION mbi;

    crash_printf("--- Raw stack: values that point into a module ---\n");
    if (sp < 0x10000 || VirtualQuery((LPCVOID)(ULONG_PTR)sp, &mbi, sizeof(mbi)) != sizeof(mbi) || mbi.State != MEM_COMMIT) {
        crash_printf("(the stack pointer does not point to readable memory)\n");
        return;
    }
    {
        DWORD64 end = (DWORD64)(ULONG_PTR)mbi.BaseAddress + mbi.RegionSize;
        int words = (int)((end - sp) / sizeof(ULONG_PTR));

        if (words > 2048) {
            words = 2048;
        }
        for (i = 0; i < words && hits < 40; i++) {
            ULONG_PTR v = ((const ULONG_PTR*)(ULONG_PTR)sp)[i];
            char where[120];

            if (describe_code_address((DWORD64)v, where, sizeof(where))) {
                crash_printf("rsp+0x%x: %016llx %s\n", (unsigned)(i * sizeof(ULONG_PTR)), (unsigned long long)v, where);
                hits++;
            }
        }
    }
}

static void report_other_threads(void) {
    typedef struct {
        DWORD tid;
        CONTEXT ctx;
    } tThread_ctx;
    static tThread_ctx threads[32];
    int count = 0;
    int i;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te;

    crash_printf("--- Other threads ---\n");
    if (snap == INVALID_HANDLE_VALUE) {
        crash_printf("(thread list not available)\n");
        return;
    }
    memset(&te, 0, sizeof(te));
    te.dwSize = sizeof(te);
    if (Thread32First(snap, &te)) {
        do {
            if (te.th32OwnerProcessID == GetCurrentProcessId() && te.th32ThreadID != s_crash_tid && te.th32ThreadID != s_worker_tid && count < 32) {
                HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);

                if (th != NULL) {
                    // held only long enough to read the registers: a stopped thread could hold a lock that the symbol code below needs
                    if (SuspendThread(th) != (DWORD)-1) {
                        memset(&threads[count].ctx, 0, sizeof(CONTEXT));
                        threads[count].ctx.ContextFlags = CONTEXT_FULL;
                        if (GetThreadContext(th, &threads[count].ctx)) {
                            threads[count].tid = te.th32ThreadID;
                            count++;
                        }
                        ResumeThread(th);
                    }
                    CloseHandle(th);
                }
            }
        } while (Thread32Next(snap, &te));
    }
    CloseHandle(snap);
    for (i = 0; i < count; i++) {
        HANDLE th = OpenThread(THREAD_QUERY_INFORMATION | THREAD_GET_CONTEXT, FALSE, threads[i].tid);

        crash_printf("Thread %lu: pc=%016llx sp=%016llx\n", (unsigned long)threads[i].tid, (unsigned long long)CTX_PC(&threads[i].ctx), (unsigned long long)CTX_SP(&threads[i].ctx));
        CRASH_TRY {
            print_stacktrace(&threads[i].ctx, th != NULL ? th : GetCurrentThread());
        }
        CRASH_EXCEPT("thread stack")
        if (th != NULL) {
            CloseHandle(th);
        }
    }
    if (count == 0) {
        crash_printf("(no other threads)\n");
    }
}

// While Windows writes the dump it stops every other thread of the program: also the one that keeps the time (watch_stages). When a stopped thread holds a lock
// that the dump needs, nothing moves any more and nobody ends the program (seen once in the tests, v1.0.38). Two things against that:
// 1. the locks are taken here first, while the other threads still run and can give them back; so no stopped thread has them.
// 2. guard_thread, a thread that cannot be stopped from outside, ends the program when the dump still does not come back.
typedef LONG(NTAPI* tLdrLockLoaderLock)(ULONG flags, ULONG* state, ULONG_PTR* cookie);
typedef LONG(NTAPI* tLdrUnlockLoaderLock)(ULONG flags, ULONG_PTR cookie);
static tLdrLockLoaderLock s_lock_loader; // found at the start: looking them up needs the loader's lock itself
static tLdrUnlockLoaderLock s_unlock_loader;
static HANDLE s_heaps[64];
static DWORD s_heap_count;
static ULONG_PTR s_loader_cookie;
static int s_loader_locked;
static HANDLE s_guard_event; // the dump starts
static HANDLE s_guard_done;  // the dump is written
static int s_dump_written;
static int s_test_no_locks; // only for the test of the guard

static void lock_for_dump(void) {
    DWORD i;

    // the loader's lock comes first, as in Windows itself (it takes memory while it holds that one). Only tried: without it the dump is made all the same
    if (s_lock_loader != NULL && s_unlock_loader != NULL) {
        for (i = 0; i < 100 && !s_loader_locked; i++) {
            ULONG state = 0;

            if (s_lock_loader(2 /* do not wait */, &state, &s_loader_cookie) == 0 && state == 1) {
                s_loader_locked = 1;
            } else {
                Sleep(10);
            }
        }
    }
    s_heap_count = GetProcessHeaps(64, s_heaps);
    if (s_heap_count > 64) {
        s_heap_count = 64;
    }
    for (i = 0; i < s_heap_count; i++) {
        if (!HeapLock(s_heaps[i])) {
            s_heaps[i] = NULL;
        }
    }
}

static void unlock_after_dump(void) {
    while (s_heap_count > 0) {
        s_heap_count--;
        if (s_heaps[s_heap_count] != NULL) {
            HeapUnlock(s_heaps[s_heap_count]);
        }
    }
    if (s_loader_locked) {
        s_loader_locked = 0;
        s_unlock_loader(0, s_loader_cookie);
    }
}

static DWORD WINAPI guard_thread(LPVOID unused) {
    (void)unused;
    WaitForSingleObject(s_guard_event, INFINITE);
    // a little more time than watch_stages gives: that one ends the program when it still can
    if (WaitForSingleObject(s_guard_done, s_stage_limit_ms + 2000) == WAIT_TIMEOUT) {
        static const char msg[] = "\n--- The dump did not finish in time and the other threads were stopped; the program is ended here ---\n--- End of report ---\n";

        crash_write(msg, sizeof(msg) - 1);
        end_after_report();
    }
    return 0;
}

static void start_guard(void) {
    static ACL nobody;
    static SECURITY_DESCRIPTOR sd;
    SECURITY_ATTRIBUTES sa;
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    HANDLE h;

    if (ntdll != NULL) {
        s_lock_loader = (tLdrLockLoaderLock)(void*)GetProcAddress(ntdll, "LdrLockLoaderLock");
        s_unlock_loader = (tLdrUnlockLoaderLock)(void*)GetProcAddress(ntdll, "LdrUnlockLoaderLock");
    }
    s_guard_event = CreateEventA(NULL, TRUE, FALSE, NULL);
    s_guard_done = CreateEventA(NULL, TRUE, FALSE, NULL);
    if (s_guard_event == NULL || s_guard_done == NULL) {
        return;
    }
    // an empty access list: nobody may open this thread, so the dump writer cannot stop it
    memset(&sa, 0, sizeof(sa));
    sa.nLength = sizeof(sa);
    if (InitializeAcl(&nobody, sizeof(nobody), ACL_REVISION) && InitializeSecurityDescriptor(&sd, SECURITY_DESCRIPTOR_REVISION)
        && SetSecurityDescriptorDacl(&sd, TRUE, &nobody, FALSE)) {
        sa.lpSecurityDescriptor = &sd;
    }
    drop_debug_right();
    h = CreateThread(&sa, 256 * 1024, guard_thread, NULL, 0, NULL);
    if (h != NULL) {
        CloseHandle(h);
    }
}

// The dump writer opens the threads by their number to stop them. With the right to debug programs, which Windows gives to some administrators, the empty access list
// of the guard would not count: this program does not need that right.
static void drop_debug_right(void) {
    HANDLE token;

    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) {
        TOKEN_PRIVILEGES tp;

        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = 0;
        if (LookupPrivilegeValueA(NULL, "SeDebugPrivilege", &tp.Privileges[0].Luid)) {
            AdjustTokenPrivileges(token, FALSE, &tp, 0, NULL, NULL);
        }
        CloseHandle(token);
    }
}

static void write_dump(void) {
    char dump_path[MAX_PATH + 160];
    HANDLE dump_file;

    if (s_report_dir[0] != '\0') {
        snprintf(dump_path, sizeof(dump_path), "%sdethrace-crash.dmp", s_report_dir);
    } else {
        snprintf(dump_path, sizeof(dump_path), "%sdethrace-crash.dmp", s_exe_dir);
    }
    dump_file = CreateFileA(dump_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (dump_file == INVALID_HANDLE_VALUE) {
        crash_printf("Could not create %s\n", dump_path);
        return;
    }
    {
        MINIDUMP_EXCEPTION_INFORMATION mei;
        BOOL ok;

        mei.ThreadId = s_crash_tid;
        mei.ExceptionPointers = &s_ptrs;
        mei.ClientPointers = FALSE;
        if (!s_test_no_locks) {
            lock_for_dump();
        }
        if (s_guard_event != NULL) {
            SetEvent(s_guard_event);
        }
        ok = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dump_file,
            (MINIDUMP_TYPE)(MiniDumpWithDataSegs | MiniDumpWithFullMemoryInfo | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules | MiniDumpWithIndirectlyReferencedMemory), &mei,
            NULL, NULL);
        if (s_guard_done != NULL) {
            SetEvent(s_guard_done);
        }
        unlock_after_dump();
        s_dump_written = ok;
        CloseHandle(dump_file);
        crash_printf(ok ? "Wrote %s\n" : "MiniDumpWriteDump failed, partial file %s\n", dump_path);
    }
}

// A copy of the dump next to the program. Last of all: it needs the heap, and with a damaged one it may not come back
static void copy_dump(void) {
    char from[MAX_PATH + 160];
    char to[MAX_PATH + 32];

    if (!s_dump_written || s_report_dir[0] == '\0') {
        return; // no dump, or it was written there
    }
    snprintf(from, sizeof(from), "%sdethrace-crash.dmp", s_report_dir);
    snprintf(to, sizeof(to), "%sdethrace-crash.dmp", s_exe_dir);
    CopyFileA(from, to, FALSE);
}

static DWORD64 fault_address(const EXCEPTION_RECORD* rec) {
    if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && rec->NumberParameters >= 2) {
        return (DWORD64)rec->ExceptionInformation[1];
    }
    return (DWORD64)(ULONG_PTR)rec->ExceptionAddress;
}

// Part one, by the report thread: only what needs no heap, no symbols and no new file (the text goes to the marker file, which is already open)
static void write_report_text(void) {
    const EXCEPTION_RECORD* rec = &s_rec;
    const CONTEXT* c = &s_ctx;

    // 1. what happened, from the registers only: needs no heap and no symbols
    crash_printf("dethrace crash report\n");
    crash_printf("Version: %s\n", Harness_CrashVersion());
    crash_printf("Process %lu, crashing thread %lu\n", (unsigned long)GetCurrentProcessId(), (unsigned long)s_crash_tid);
    crash_printf("Command line: %s\n", command_line());
    crash_printf("Exception code 0x%08lx at 0x%llx\n", (unsigned long)rec->ExceptionCode, (unsigned long long)(ULONG_PTR)rec->ExceptionAddress);
    crash_printf("Error: %s\n", exception_name(rec->ExceptionCode));
    if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && rec->NumberParameters >= 2) {
        crash_printf("Access violation: %s address 0x%llx\n", rec->ExceptionInformation[0] == 0 ? "reading" : (rec->ExceptionInformation[0] == 1 ? "writing" : "executing"),
            (unsigned long long)fault_address(rec));
    }
#if defined(DETHRACE_CPU_X64)
    crash_printf("rip=%016llx rsp=%016llx rbp=%016llx\nrax=%016llx rbx=%016llx rcx=%016llx rdx=%016llx\nrsi=%016llx rdi=%016llx\n", (unsigned long long)c->Rip,
        (unsigned long long)c->Rsp, (unsigned long long)c->Rbp, (unsigned long long)c->Rax, (unsigned long long)c->Rbx, (unsigned long long)c->Rcx, (unsigned long long)c->Rdx,
        (unsigned long long)c->Rsi, (unsigned long long)c->Rdi);
    crash_printf("r8=%016llx r9=%016llx r10=%016llx r11=%016llx\nr12=%016llx r13=%016llx r14=%016llx r15=%016llx eflags=%08lx\n", (unsigned long long)c->R8, (unsigned long long)c->R9,
        (unsigned long long)c->R10, (unsigned long long)c->R11, (unsigned long long)c->R12, (unsigned long long)c->R13, (unsigned long long)c->R14, (unsigned long long)c->R15,
        (unsigned long)c->EFlags);
    {
        int k;

        for (k = 0; k < 16; k++) {
            crash_printf("xmm%d=%016llx%016llx\n", k, (unsigned long long)c->FltSave.XmmRegisters[k].High, (unsigned long long)c->FltSave.XmmRegisters[k].Low);
        }
    }
#elif defined(DETHRACE_CPU_X86)
    crash_printf("eip=%08lx esp=%08lx ebp=%08lx\neax=%08lx ebx=%08lx ecx=%08lx edx=%08lx\nesi=%08lx edi=%08lx eflags=%08lx\n", (unsigned long)c->Eip, (unsigned long)c->Esp,
        (unsigned long)c->Ebp, (unsigned long)c->Eax, (unsigned long)c->Ebx, (unsigned long)c->Ecx, (unsigned long)c->Edx, (unsigned long)c->Esi, (unsigned long)c->Edi,
        (unsigned long)c->EFlags);
#endif
    CRASH_TRY {
        report_raw_stack((DWORD64)CTX_SP(c));
    }
    CRASH_EXCEPT("raw stack")
    CRASH_TRY {
        crash_printf("--- Memory around the code and the registers ---\n");
        report_bytes("code ", (DWORD64)CTX_PC(c), 16, 48);
        report_bytes("sp   ", (DWORD64)CTX_SP(c), 0, 128);
#if defined(DETHRACE_CPU_X64)
        report_bytes("rax  ", c->Rax, 0, 32);
        report_bytes("rbx  ", c->Rbx, 0, 32);
        report_bytes("rcx  ", c->Rcx, 0, 32);
        report_bytes("rdx  ", c->Rdx, 0, 32);
        report_bytes("rsi  ", c->Rsi, 0, 32);
        report_bytes("rdi  ", c->Rdi, 0, 32);
        report_bytes("rbp  ", c->Rbp, 0, 32);
#endif
    }
    CRASH_EXCEPT("memory around the registers")

    begin_stage("stack without symbols", 3000);
    CRASH_TRY {
        report_unwind();
    }
    CRASH_EXCEPT("unwound stack")

    // 2. what the game was doing
    begin_stage("game state", 3000);
    CRASH_TRY {
        if (OS_crash_context_hook != NULL) {
            crash_printf("--- Game state ---\n");
            OS_crash_context_hook(crash_printf);
        }
    }
    CRASH_EXCEPT("game state")
    CRASH_TRY {
        const char* line;
        int i;

        crash_printf("--- Last log lines (oldest first) ---\n");
        for (i = 0; (line = Harness_RecentLogLine(i)) != NULL; i++) {
            crash_printf("%s\n", line);
        }
    }
    CRASH_EXCEPT("log lines")

}

// Part two: files, memory map, event log entry, dump, symbols. These use the heap. After heap corruption the crashed thread still holds the heap's lock and
// any other thread would wait for it for ever, so this runs on the crashed thread itself (only after a stack overflow the report thread does it).
static void write_report_rest(void) {
    char log_path[MAX_PATH + 32];
    HANDLE hProcess = GetCurrentProcess();
    HANDLE hCrashThread;
    const EXCEPTION_RECORD* rec = &s_rec;
    const CONTEXT* c = &s_ctx;

    begin_stage("report files", 5000);
    snprintf(log_path, sizeof(log_path), "%sdethrace-crash.log", s_exe_dir);
    s_hlog = CreateFileA(log_path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    make_report_dir();
    if (s_report_dir[0] != '\0') {
        char shared_log[MAX_PATH + 160];

        snprintf(shared_log, sizeof(shared_log), "%sdethrace-crash.log", s_report_dir);
        s_hlog_shared = CreateFileA(shared_log, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    // the files get what has been written so far
    crash_write_file(s_hlog, s_report_text, s_report_len);
    crash_write_file(s_hlog_shared, s_report_text, s_report_len);
    if (s_report_dir[0] != '\0') {
        crash_printf("Report folder: %s\n", s_report_dir);
    }
    begin_stage("memory map", 8000);
    CRASH_TRY {
        report_memory_map(fault_address(rec));
    }
    CRASH_EXCEPT("memory map")

    begin_stage("module list", 4000);
    CRASH_TRY {
        report_modules();
    }
    CRASH_EXCEPT("module list")

    // 3. the dump, the event log entry, then the call stack with function names and lines. These allocate memory and may start threads that do; when one of them
    // never comes back (heap corruption with the heap's lock held) watch_stages closes the report properly: everything above is already on disk
    begin_stage("dump", rec->ExceptionCode == 0xc0000374 ? 12000 : 30000);
    CRASH_TRY {
        write_dump();
    }
    CRASH_EXCEPT("dump")
    s_essentials_done = 1;
    session_end_with_program(); // from here on the report is good enough, even if Windows ends the program before its end
    begin_stage("event log entry", 4000);
    CRASH_TRY {
        report_to_event_log(rec->ExceptionCode);
    }
    CRASH_EXCEPT("event log entry")
    begin_stage("call stack with symbols", rec->ExceptionCode == 0xc0000374 ? 4000 : 8000);
    crash_printf("--- Call stack ---\n");
    CRASH_TRY {
        CONTEXT copy = s_ctx;

        init_dbghelp(hProcess);
        {
            // which PDB goes with this program: the GUID and age (the PDB is in every release zip next to dethrace.exe)
            IMAGEHLP_MODULE64 mi;
            memset(&mi, 0, sizeof(mi));
            mi.SizeOfStruct = sizeof(mi);
            if (SymGetModuleInfo64(hProcess, (DWORD64)(ULONG_PTR)GetModuleHandleA(NULL), &mi)) {
                const GUID* g = &mi.PdbSig70;
                crash_printf("Program: %s, PDB %s, PDB GUID %08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X age %lu\n", mi.ImageName, mi.LoadedPdbName[0] ? mi.LoadedPdbName : "(not found)",
                    (unsigned long)g->Data1, g->Data2, g->Data3, g->Data4[0], g->Data4[1], g->Data4[2], g->Data4[3], g->Data4[4], g->Data4[5], g->Data4[6], g->Data4[7],
                    (unsigned long)mi.PdbAge);
            }
        }
        hCrashThread = OpenThread(THREAD_QUERY_INFORMATION | THREAD_GET_CONTEXT, FALSE, s_crash_tid);
        if (rec->ExceptionCode != EXCEPTION_STACK_OVERFLOW) {
            print_stacktrace(&copy, hCrashThread != NULL ? hCrashThread : GetCurrentThread());
        } else {
            print_address_location(hProcess, (DWORD64)CTX_PC(c));
        }
        if (hCrashThread != NULL) {
            CloseHandle(hCrashThread);
        }
    }
    CRASH_EXCEPT("call stack")

    // 4. the other threads
    begin_stage("other threads", 8000);
    CRASH_TRY {
        report_other_threads();
    }
    CRASH_EXCEPT("other threads")
    CRASH_TRY {
        cleanup_dbghelp(hProcess);
    }
    CRASH_EXCEPT("symbol cleanup")
    begin_stage("copy of the dump", 4000);
    CRASH_TRY {
        copy_dump();
    }
    CRASH_EXCEPT("copy of the dump")
    crash_printf("--- End of report ---\n");
    session_end(); /* the report exists: no marker of a lost run */
    if (s_hlog_shared != INVALID_HANDLE_VALUE) {
        CloseHandle(s_hlog_shared);
        s_hlog_shared = INVALID_HANDLE_VALUE;
    }
    if (s_hlog != INVALID_HANDLE_VALUE) {
        CloseHandle(s_hlog);
        s_hlog = INVALID_HANDLE_VALUE;
    }
}

// The report exists, so no marker of a lost run: deleted by handle when the program ends (DeleteFile needs the heap).
static void session_end_with_program(void) {
    if (s_session_h != INVALID_HANDLE_VALUE) {
        FILE_DISPOSITION_INFO del;
        del.DeleteFile = TRUE;
        SetFileInformationByHandle(s_session_h, FileDispositionInfo, &del, sizeof(del));
    }
}

// Ends the program without the C runtime's and the heap's help.
static void end_after_report(void) {
    if (s_essentials_done) {
        session_end_with_program();
    }
    TerminateProcess(GetCurrentProcess(), s_rec.ExceptionCode);
}

// Waits for an event; ends the program when a part of the report takes longer than its limit. Returns when the event is set.
static void watch_stages(HANDLE done) {
    DWORD start = GetTickCount();

    while (WaitForSingleObject(done, 200) == WAIT_TIMEOUT) {
        if (GetTickCount() - s_stage_start > s_stage_limit_ms || GetTickCount() - start > kReportTimeoutMs) {
            static char msg[300];
            int n;

            if (s_essentials_done) {
                n = snprintf(msg, sizeof(msg), "\n(the part '%s' gave no answer in %lu ms: it and what follows it are left out)\n--- End of report ---\n", s_stage_name,
                    (unsigned long)s_stage_limit_ms);
            } else {
                n = snprintf(msg, sizeof(msg), "\n--- The part '%s' did not finish in %lu ms; the program is ended here ---\n", s_stage_name, (unsigned long)s_stage_limit_ms);
            }
            crash_write(msg, n > 0 ? (size_t)n : 0);
            end_after_report();
        }
    }
}

static DWORD WINAPI report_thread(LPVOID ready) {
    s_worker_tid = GetCurrentThreadId();
    {
        // the C runtime takes memory for a thread the first time it formats text there: now, not when the heap may be locked for ever
        char warm[64];
        snprintf(warm, sizeof(warm), "%s %d %g %llx", "x", 1, 0.5, 1ull);
    }
    SetEvent((HANDLE)ready);
    WaitForSingleObject(s_req_event, INFINITE);
    write_report_text();
    if (s_rec.ExceptionCode == EXCEPTION_STACK_OVERFLOW) {
        write_report_rest(); // no stack left on the crashed thread; that thread keeps the time
        SetEvent(s_done_event);
    } else {
        SetEvent(s_text_event);
        watch_stages(s_done_event); // the crashed thread goes on, this one keeps the time
    }
    return 0;
}

// Called on the crashing thread: hands the exception to the report thread and waits for the report (once per run)
static void report_crash(const EXCEPTION_RECORD* rec, const CONTEXT* ctx) {
    DWORD tid = GetCurrentThreadId();

    if (s_worker == NULL || tid == s_worker_tid) {
        return;
    }
    if (InterlockedCompareExchange(&s_report_started, 1, 0) != 0) {
        // another report is being written (or this thread crashed again): do not write a second one
        if (tid != s_crash_tid) {
            WaitForSingleObject(s_done_event, kReportTimeoutMs);
        } else if (rec->ExceptionCode == 0xc0000374 && s_essentials_done) {
            // the report itself ran into the damaged heap (the symbols need memory). Windows ends the program after this, so close the report now.
            static const char msg[] = "\n(the damaged heap was hit again here: the rest is left out)\n--- End of report ---\n";

            crash_write(msg, sizeof(msg) - 1);
            end_after_report();
        }
        return;
    }
    s_crash_tid = tid;
    session_breadcrumb(rec, tid);
    s_rec = *rec;
    s_ctx = *ctx;
    s_ptrs.ExceptionRecord = &s_rec;
    s_ptrs.ContextRecord = &s_ctx;
    begin_stage("start", 8000);
    SetEvent(s_req_event);
    if (rec->ExceptionCode == EXCEPTION_STACK_OVERFLOW) {
        watch_stages(s_done_event);
    } else {
        watch_stages(s_text_event);
        write_report_rest();
        SetEvent(s_done_event);
    }
}

static LONG WINAPI windows_exception_handler(EXCEPTION_POINTERS* ExceptionInfo) {
    report_crash(ExceptionInfo->ExceptionRecord, ExceptionInfo->ContextRecord);
    return EXCEPTION_EXECUTE_HANDLER;
}

// A damaged heap (0xc0000374) does not always reach the unhandled exception filter, but a vectored handler sees it first. Only that code is reported here.
#ifdef DETHRACE_ASAN
__attribute__((no_sanitize("address")))
#endif
static LONG CALLBACK heap_corruption_handler(EXCEPTION_POINTERS* ExceptionInfo) {
    if (ExceptionInfo->ExceptionRecord->ExceptionCode == 0xc0000374) {
        report_crash(ExceptionInfo->ExceptionRecord, ExceptionInfo->ContextRecord);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

// abort() and the C runtime's own failure checks end the program without an exception: make the report from here
static void report_here(DWORD code) {
    EXCEPTION_RECORD rec;
    CONTEXT ctx;

    memset(&rec, 0, sizeof(rec));
    memset(&ctx, 0, sizeof(ctx));
    RtlCaptureContext(&ctx);
    rec.ExceptionCode = code;
    rec.ExceptionAddress = (PVOID)(ULONG_PTR)CTX_PC(&ctx);
    report_crash(&rec, &ctx);
}

static void abort_signal_handler(int sig) {
    (void)sig;
    report_here(0x40000015);
    TerminateProcess(GetCurrentProcess(), 3);
}

static void invalid_parameter_handler(const wchar_t* expr, const wchar_t* func, const wchar_t* file, unsigned int line, uintptr_t reserved) {
    (void)expr;
    (void)func;
    (void)file;
    (void)line;
    (void)reserved;
    report_here(0xc000000d);
    TerminateProcess(GetCurrentProcess(), 0xc000000d);
}


// ---- A marker of the running program: the last sign of life, for a run that ends without any report ----
// At start a small file C:\ProgramData\dethrace\sessions\<pid>.txt is made and rewritten every 5 seconds with the game state and the last log lines. A normal exit (and a finished
// crash report) deletes it. The next start finds the markers of runs that are gone and turns each into a report folder (-lost), so a crash that Windows ended without any report
// (fail fast, killed, a report that could not run) is not silent.
static char s_session_path[MAX_PATH + 96];
static DWORD s_session_len = 0;
static DWORD s_session_beat = 0;
static DWORD s_session_start_tick = 0;
static FILETIME s_session_start_time;
static char s_beat_text[16384];
static size_t s_beat_len = 0;

static void beat_printf(const char* fmt, ...) {
    va_list ap;
    int n;

    if (s_beat_len >= sizeof(s_beat_text) - 1) {
        return;
    }
    va_start(ap, fmt);
    n = vsnprintf(s_beat_text + s_beat_len, sizeof(s_beat_text) - s_beat_len, fmt, ap);
    va_end(ap);
    if (n > 0) {
        s_beat_len += (size_t)n < sizeof(s_beat_text) - s_beat_len ? (size_t)n : sizeof(s_beat_text) - s_beat_len - 1;
    }
}

static void session_dir(char* out, size_t size) {
    snprintf(out, size, "%s\\dethrace\\sessions", program_data_dir());
}

static void session_end(void) {
    if (s_session_h != INVALID_HANDLE_VALUE) {
        s_hlog_session = INVALID_HANDLE_VALUE;
        CloseHandle(s_session_h);
        s_session_h = INVALID_HANDLE_VALUE;
        DeleteFileA(s_session_path);
    }
}

static void session_write(void) {
    SYSTEMTIME st;
    DWORD written;

    if (s_session_h == INVALID_HANDLE_VALUE) {
        return;
    }
    GetLocalTime(&st);
    s_beat_len = 0;
    s_beat_text[0] = '\0';
    beat_printf("Version: %s\nProcess: %lu\nStarted filetime: %08lx%08lx\nCommand line: %s\n", Harness_CrashVersion(), (unsigned long)GetCurrentProcessId(),
        (unsigned long)s_session_start_time.dwHighDateTime, (unsigned long)s_session_start_time.dwLowDateTime, command_line());
    beat_printf("--- Last sign of life ---\nTime: %04d-%02d-%02d %02d:%02d:%02d, %lu s after the start\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
        (unsigned long)((GetTickCount() - s_session_start_tick) / 1000));
    if (OS_crash_context_hook != NULL) {
        beat_printf("--- Game state ---\n");
        OS_crash_context_hook(beat_printf);
    }
    {
        const char* line;
        int i;

        beat_printf("--- Last log lines (oldest first) ---\n");
        for (i = 0; (line = Harness_RecentLogLine(i)) != NULL; i++) {
            beat_printf("%s\n", line);
        }
    }
    SetFilePointer(s_session_h, 0, NULL, FILE_BEGIN);
    WriteFile(s_session_h, s_beat_text, (DWORD)s_beat_len, &written, NULL);
    SetEndOfFile(s_session_h);
    s_session_len = (DWORD)s_beat_len;
}

// Called every frame by the game: rewrites the marker every 5 seconds
void OS_Heartbeat(void) {
    DWORD now = GetTickCount();

    if (s_session_h == INVALID_HANDLE_VALUE || s_report_started || now - s_session_beat < 5000) {
        return;
    }
    s_session_beat = now;
    session_write();
    {
        // modules that come later (drivers, controllers): read the list again a few times early on
        static int beats = 0;

        if (++beats <= 3) {
            cache_modules();
        }
    }
}

// What the crashing thread itself writes first, before the report thread is even started: only WriteFile
static void session_breadcrumb(const EXCEPTION_RECORD* rec, DWORD tid) {
    static char text[300];
    DWORD written;
    int n;

    if (s_session_h == INVALID_HANDLE_VALUE) {
        return;
    }
    n = snprintf(text, sizeof(text), "--- CRASH (written first, by the crashing thread) ---\nException code 0x%08lx at 0x%llx, thread %lu\n", (unsigned long)rec->ExceptionCode,
        (unsigned long long)(ULONG_PTR)rec->ExceptionAddress, (unsigned long)tid);
    if (n > 0) {
        SetFilePointer(s_session_h, (LONG)s_session_len, NULL, FILE_BEGIN);
        WriteFile(s_session_h, text, (DWORD)n, &written, NULL);
    }
    s_hlog_session = s_session_h; // the text of the report follows there
}

static void session_start(void) {
    char dir[MAX_PATH + 64];
    FILETIME unused1, unused2, unused3;

    GetProcessTimes(GetCurrentProcess(), &s_session_start_time, &unused1, &unused2, &unused3);
    s_session_start_tick = GetTickCount();
    snprintf(dir, sizeof(dir), "%s\\dethrace", program_data_dir());
    CreateDirectoryA(dir, NULL);
    session_dir(dir, sizeof(dir));
    CreateDirectoryA(dir, NULL);
    snprintf(s_session_path, sizeof(s_session_path), "%s\\%lu.txt", dir, (unsigned long)GetCurrentProcessId());
    s_session_h = CreateFileA(s_session_path, GENERIC_READ | GENERIC_WRITE | DELETE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (s_session_h != INVALID_HANDLE_VALUE) {
        session_write();
        atexit(session_end);
    }
}

// Markers of runs that are gone: each becomes a report folder
static void recover_sessions(void) {
    char dir[MAX_PATH + 64];
    char pattern[MAX_PATH + 80];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int made = 0;

    session_dir(dir, sizeof(dir));
    snprintf(pattern, sizeof(pattern), "%s\\*.txt", dir);
    h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return;
    }
    do {
        char path[MAX_PATH + 160];
        static char text[131072];
        DWORD got = 0;
        HANDLE f;
        unsigned long pid = (unsigned long)strtoul(fd.cFileName, NULL, 10);
        HANDLE proc;
        int alive = 0;
        const char* sf;

        if (pid == 0 || pid == GetCurrentProcessId() || made >= 5) {
            continue;
        }
        snprintf(path, sizeof(path), "%s\\%s", dir, fd.cFileName);
        f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f == INVALID_HANDLE_VALUE) {
            continue;
        }
        ReadFile(f, text, sizeof(text) - 1, &got, NULL);
        CloseHandle(f);
        text[got] = '\0';
        proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
        if (proc != NULL) {
            FILETIME created, a, b, c;
            unsigned long hi = 0, lo = 0;

            sf = strstr(text, "Started filetime: ");
            if (sf != NULL && sscanf(sf + 18, "%8lx%8lx", &hi, &lo) == 2 && GetProcessTimes(proc, &created, &a, &b, &c)) {
                alive = created.dwHighDateTime == hi && created.dwLowDateTime == lo;
            }
            CloseHandle(proc);
        } else if (GetLastError() == ERROR_ACCESS_DENIED) {
            alive = 1; /* a program of another user: cannot tell */
        }
        if (alive || got == 0) {
            continue;
        }
        s_dir_suffix = "-lost";
        make_report_dir();
        s_dir_suffix = "";
        if (s_report_dir[0] != '\0') {
            char log[MAX_PATH + 200];
            static char head[600];
            HANDLE out;
            DWORD written;
            int n;
            const char* footer = "--- End of report ---\n";

            snprintf(log, sizeof(log), "%sdethrace-crash.log", s_report_dir);
            out = CreateFileA(log, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            if (out != INVALID_HANDLE_VALUE) {
                n = snprintf(head, sizeof(head),
                    "dethrace report: a previous run (process %lu) ended without a crash report\nError: the program ended without a report (killed, a crash that Windows ends without running any code of the program, or a report that could not be written); this is its last sign of life\n",
                    pid);
                WriteFile(out, head, (DWORD)(n > 0 ? n : 0), &written, NULL);
                WriteFile(out, text, got, &written, NULL);
                WriteFile(out, "\n", 1, &written, NULL);
                WriteFile(out, footer, (DWORD)strlen(footer), &written, NULL);
                CloseHandle(out);
                made++;
            }
            s_report_dir[0] = '\0';
        }
        DeleteFileA(path);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

// Deliberate crashes for testing the report (set DETHRACE_CRASH_TEST to read, heap, abort, stack, param or exit)
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4717)
#endif
static int crash_test_recurse(int depth, char* sink) {
    char buf[1024];

    memset(buf, depth, sizeof(buf));
    sink[0] = buf[depth & 1023];
    return crash_test_recurse(depth + 1, buf) + buf[3];
}
#ifdef _MSC_VER
#pragma warning(pop)
#endif

static DWORD WINAPI crash_test_heap_user(LPVOID unused) {
    unsigned n = 1;
    (void)unused;
    for (;;) {
        void* p;
        n = n * 1103515245u + 12345u;
        p = malloc(8 + (n >> 16) % 300);
        free(p);
    }
}

// holds the heap's lock most of the time, so it nearly always has it when the dump writer stops the threads
static DWORD WINAPI crash_test_heap_holder(LPVOID unused) {
    (void)unused;
    for (;;) {
        HeapLock(GetProcessHeap());
        Sleep(100);
        HeapUnlock(GetProcessHeap());
        Sleep(1);
    }
}

static DWORD WINAPI crash_test_new_memory(LPVOID unused) {
    volatile char* a = (volatile char*)VirtualAlloc(NULL, 512 * 1024 * 1024, MEM_RESERVE, PAGE_READWRITE);
    size_t i;

    (void)unused;
    for (i = 0; a != NULL && i < 512; i++) {
        VirtualAlloc((LPVOID)(a + i * 1024 * 1024), 4096, MEM_COMMIT, PAGE_READWRITE);
        a[i * 1024 * 1024] = 1;
    }
    return 0;
}

static void run_crash_test(void) {
    const char* kind = getenv("DETHRACE_CRASH_TEST");

    if (kind == NULL || kind[0] == '\0') {
        return;
    }
    if (strcmp(kind, "read") == 0) {
        volatile int* bad = (volatile int*)(ULONG_PTR)0x1738655fe42ull;
        volatile int v = *bad;
        (void)v;
    } else if (strcmp(kind, "heap") == 0) {
        // frees a block twice and overruns another, which makes the heap report corruption
        char* a = (char*)HeapAlloc(GetProcessHeap(), 0, 64);
        int i;
        HeapFree(GetProcessHeap(), 0, a);
        HeapFree(GetProcessHeap(), 0, a);
        a = (char*)HeapAlloc(GetProcessHeap(), 0, 64);
        for (i = 0; i < 4096; i++) {
            a[i] = (char)0xcd;
        }
        HeapFree(GetProcessHeap(), 0, a);
        a = (char*)HeapAlloc(GetProcessHeap(), 0, 64);
        HeapFree(GetProcessHeap(), 0, a);
    } else if (strcmp(kind, "heapfree") == 0) {
        // overruns a block into the header of the next one, then frees the next one: the damage is found inside free, with the heap locked
        char* blocks[8];
        int i;
        for (i = 0; i < 8; i++) {
            blocks[i] = (char*)HeapAlloc(GetProcessHeap(), 0, 64);
        }
        for (i = 0; i < 400; i++) {
            blocks[0][i] = (char)0xcd;
        }
        for (i = 7; i >= 1; i--) {
            HeapFree(GetProcessHeap(), 0, blocks[i]);
        }
        HeapFree(GetProcessHeap(), 0, blocks[0]);
        // if the heap did not notice, a double free does
        HeapFree(GetProcessHeap(), 0, blocks[0]);
        HeapFree(GetProcessHeap(), 0, blocks[0]);
    } else if (strcmp(kind, "heaplock") == 0) {
        // heap corruption found while this thread holds the heap's lock, as in the reports that stalled on a player's machine
        HeapLock(GetProcessHeap());
        RaiseException(0xc0000374, EXCEPTION_NONCONTINUABLE, 0, NULL);
    } else if (strcmp(kind, "heapthreads") == 0) {
        // other threads keep using the heap while the damage is found
        int t;
        char* a;
        for (t = 0; t < 3; t++) {
            CreateThread(NULL, 0, crash_test_heap_user, NULL, 0, NULL);
        }
        Sleep(300);
        a = (char*)malloc(64);
        free(a);
        free(a);
        Sleep(2000);
    } else if (strcmp(kind, "dumplock") == 0) {
        // another thread has the heap's lock when the dump writer stops it
        CreateThread(NULL, 0, crash_test_heap_holder, NULL, 0, NULL);
        Sleep(150);
        RaiseException(0xc0000374, EXCEPTION_NONCONTINUABLE, 0, NULL);
    } else if (strcmp(kind, "dumpfreeze") == 0) {
        // the same without taking the locks first: the dump freezes with all other threads stopped, and the guard must end the program
        s_test_no_locks = 1;
        CreateThread(NULL, 0, crash_test_heap_holder, NULL, 0, NULL);
        Sleep(150);
        RaiseException(0xc0000374, EXCEPTION_NONCONTINUABLE, 0, NULL);
    } else if (strcmp(kind, "abort") == 0) {
        abort();
    } else if (strcmp(kind, "stack") == 0) {
        char sink[8];
        crash_test_recurse(0, sink);
    } else if (strcmp(kind, "param") == 0) {
        const char* nothing = getenv("DETHRACE_NO_SUCH_VARIABLE");
        printf(nothing);
    } else if (strcmp(kind, "failfast") == 0) {
        // ends the program at once, no handler of the program runs (like the heap corruption that left no report): only the marker of the run is left
        session_write();
        __fastfail(7);
    } else if (strcmp(kind, "asan") == 0) {
        // two bad writes just past a block, then a normal exit: only the AddressSanitizer version sees them
        volatile char* a = (volatile char*)malloc(1000);
        a[1000 + (GetTickCount() & 1)] = 1;
        a[1002 + (GetTickCount() & 1)] = 2;
        exit(0);
    } else if (strcmp(kind, "asanfatal") == 0) {
        // a read of memory that does not exist: AddressSanitizer reports it and ends the program; the next start must not call this run lost
        volatile char* a = (volatile char*)VirtualAlloc(NULL, 65536, MEM_RESERVE, PAGE_NOACCESS);
        session_write();
        exit(a[GetTickCount() & 1]);
    } else if (strcmp(kind, "newmemory") == 0) {
        // a lot of memory used for the first time, by this thread and others: nothing is wrong, so there must be no crash and no report
        HANDLE t[4];
        int i;
        for (i = 0; i < 4; i++) {
            t[i] = CreateThread(NULL, 4 * 1024 * 1024, crash_test_new_memory, NULL, 0, NULL);
        }
        crash_test_new_memory(NULL);
        WaitForMultipleObjects(4, t, TRUE, 30000);
        exit(0);
    } else if (strcmp(kind, "exit") == 0) {
        exit(0);
    }
}

void OS_InstallSignalHandler(char* program_name) {
    const char* env_addr2line;
    static int installed = 0;

    if (installed) {
        return;
    }
    installed = 1;
    command_line();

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
    recover_sessions();
    session_start();
    s_req_event = CreateEventA(NULL, TRUE, FALSE, NULL);
    s_done_event = CreateEventA(NULL, TRUE, FALSE, NULL);
    s_text_event = CreateEventA(NULL, TRUE, FALSE, NULL);
    cache_modules();
    start_guard();
    if (s_req_event != NULL && s_text_event != NULL && s_done_event != NULL) {
        HANDLE ready = CreateEventA(NULL, TRUE, FALSE, NULL);

        s_worker = CreateThread(NULL, 1024 * 1024, report_thread, ready, 0, NULL);
        // a crash from here on must find the thread warmed up: a damaged heap may be locked, and its first steps need the heap
        if (s_worker != NULL && ready != NULL) {
            WaitForSingleObject(ready, 5000); // the event stays open: the thread may still set it after a time-out
        }
    }
    {
        // room for the handler to run after a stack overflow
        ULONG guarantee = 64 * 1024;
        SetThreadStackGuarantee(&guarantee);
    }
#ifdef DETHRACE_ASAN
    __asan_set_error_report_callback(asan_report);
    __sanitizer_set_death_callback(asan_death);
#endif
    prevUnhandledExceptionFilter = SetUnhandledExceptionFilter(windows_exception_handler);
#ifdef DETHRACE_ASAN
    // AddressSanitizer gets the memory for its own bookkeeping on demand, by an access violation that its vectored handler puts right.
    // This handler must come after that one: it is checked code too, so running first it could cause the same fault again, for ever.
    AddVectoredExceptionHandler(0, heap_corruption_handler);
#else
    AddVectoredExceptionHandler(1, heap_corruption_handler);
#endif
    signal(SIGABRT, abort_signal_handler);
    _set_invalid_parameter_handler(invalid_parameter_handler);
    run_crash_test();
}

void OS_ReportNote(const char* title, const char* text) {
    static int notes = 0;
    char path[MAX_PATH + 160];
    HANDLE h;
    char head[400];
    int n;
    DWORD written;
    const char* footer = "--- End of report ---\n";

    if (notes >= 3 || s_report_started) {
        return;
    }
    notes++;
    s_dir_suffix = "-heapguard";
    make_report_dir();
    s_dir_suffix = "";
    if (s_report_dir[0] == '\0') {
        return;
    }
    snprintf(path, sizeof(path), "%sdethrace-crash.log", s_report_dir);
    s_report_dir[0] = '\0';
    h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return;
    }
    n = snprintf(head, sizeof(head), "dethrace heap guard report (the game goes on; this is not a crash)\nVersion: %s\nError: %s\nProcess %lu\nCommand line: %s\n", Harness_CrashVersion(), title,
        (unsigned long)GetCurrentProcessId(), command_line());
    if (n > 0) {
        WriteFile(h, head, (DWORD)((size_t)n < sizeof(head) ? n : sizeof(head) - 1), &written, NULL);
    }
    WriteFile(h, text, (DWORD)strlen(text), &written, NULL);
    WriteFile(h, footer, (DWORD)strlen(footer), &written, NULL);
    CloseHandle(h);
}

#ifdef DETHRACE_ASAN
// ---- The AddressSanitizer version (dethrace-asan.exe): the same code, every memory access checked ----
// Each bad access is written, at the moment it happens, to one report per run: ...\\crashes\\<time>-<version>-<pid>-asan\\dethrace-crash.log. The game goes on after it.
__declspec(dllexport) __attribute__((no_sanitize("address"))) const char* __asan_default_options(void) {
    // no other program is started to look up names (external_symbolizer_path): dbghelp does it, with the pdb next to the program.
    // the game mixes its own allocators and the C runtime's; the same bad line of code is reported once
    return "halt_on_error=0:suppress_equal_pcs=1:alloc_dealloc_mismatch=0:detect_stack_use_after_return=0:malloc_context_size=16:external_symbolizer_path=";
}

static HANDLE s_asan_h = INVALID_HANDLE_VALUE;
static int s_asan_count = 0;

static void asan_printf(const char* fmt, ...) {
    static char line[2048];
    DWORD written;
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (n > 0 && s_asan_h != INVALID_HANDLE_VALUE) {
        WriteFile(s_asan_h, line, (DWORD)((size_t)n < sizeof(line) ? n : sizeof(line) - 1), &written, NULL);
    }
}

static void asan_report(const char* text) {
    DWORD written;
    const char* line;
    int i;

    if (++s_asan_count > 100) {
        return;
    }
    if (s_asan_h == INVALID_HANDLE_VALUE) {
        char path[MAX_PATH + 160];
        char keep[sizeof(s_report_dir)];

        strcpy(keep, s_report_dir);
        s_dir_suffix = "-asan";
        make_report_dir();
        s_dir_suffix = "";
        snprintf(path, sizeof(path), "%sdethrace-crash.log", s_report_dir[0] ? s_report_dir : s_exe_dir);
        strcpy(s_report_dir, keep);
        s_asan_h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        asan_printf("dethrace AddressSanitizer report (bad memory accesses, each written when it happened; the game goes on)\nVersion: %s\nError: AddressSanitizer found a bad memory access\nProcess %lu\nCommand line: %s\n",
            Harness_CrashVersion(), (unsigned long)GetCurrentProcessId(), command_line());
    }
    if (s_asan_h == INVALID_HANDLE_VALUE) {
        return;
    }
    asan_printf("\n--- Bad access %d, %lu s after the start ---\n", s_asan_count, (unsigned long)((GetTickCount() - s_session_start_tick) / 1000));
    WriteFile(s_asan_h, text, (DWORD)strlen(text), &written, NULL);
    if (OS_crash_context_hook != NULL) {
        asan_printf("--- Game state ---\n");
        OS_crash_context_hook(asan_printf);
    }
    asan_printf("--- Last log lines (oldest first) ---\n");
    for (i = 0; (line = Harness_RecentLogLine(i)) != NULL; i++) {
        asan_printf("%s\n", line);
    }
    asan_printf("--- End of report ---\n");
}

// AddressSanitizer ends the program itself after an access that cannot go on; its report is written by then
static void asan_death(void) {
    if (s_asan_h != INVALID_HANDLE_VALUE) {
        session_end_with_program();
    }
}
#endif

int OS_CaptureStack(void** frames, int max) {
    return (int)RtlCaptureStackBackTrace(1, (DWORD)max, frames, NULL);
}

void OS_DescribeAddress(void* address, char* out, size_t out_size) {
    HMODULE mod = NULL;

    out[0] = '\0';
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)address, &mod) && mod != NULL) {
        char name[MAX_PATH];

        if (GetModuleFileNameA(mod, name, sizeof(name)) == 0) {
            strcpy(name, "?");
        }
        snprintf(out, out_size, "%s+0x%llx", OS_Basename(name), (unsigned long long)((ULONG_PTR)address - (ULONG_PTR)mod));
    } else {
        snprintf(out, out_size, "%p", address);
    }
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
