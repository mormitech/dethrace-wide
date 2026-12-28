
#include "harness/capture.h"
#include "harness/secret.h"
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#include <stdio.h>
#include <windows.h>
#endif

#include "brender.h"
#include "harness/udp.h"

extern int Harness_Init(int* argc, char* argv[]);
extern void Harness_Quit(void); // dethrace-wide: was int, and in the web version a call with the wrong type stops the program
extern int original_main(int pArgc, char* pArgv[]);
extern int Seat_Test(void);
extern int NetCodec_Test(void);

void BR_CALLBACK _BrBeginHook(void) {
    struct br_device* BR_EXPORT BrDrv1SoftPrimBegin(char* arguments);
    struct br_device* BR_EXPORT BrDrv1SoftRendBegin(char* arguments);
    struct br_device* BR_EXPORT BrDrv1VirtualFramebufferBegin(char* arguments);
    struct br_device* BR_EXPORT BrDrv1GLBegin(char* arguments);

#if _MSC_VER != 1020
    BrDevAddStatic(NULL, BrDrv1SoftPrimBegin, NULL);
    BrDevAddStatic(NULL, BrDrv1SoftRendBegin, NULL);
    BrDevAddStatic(NULL, BrDrv1VirtualFramebufferBegin, NULL);
    BrDevAddStatic(NULL, BrDrv1GLBegin, NULL);
#endif
}

void BR_CALLBACK _BrEndHook(void) {
}

int main(int argc, char* argv[]) {
    int result;

#ifdef _WIN32
#if _MSC_VER != 1020
    /* Attach to the console that started us if any */
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        /* We attached successfully, lets redirect IO to the consoles handles if not already redirected */
        if (_fileno(stdout) == -2 || _get_osfhandle(_fileno(stdout)) == -2) {
            freopen("CONOUT$", "w", stdout);
        }

        if (_fileno(stderr) == -2 || _get_osfhandle(_fileno(stderr)) == -2) {
            freopen("CONOUT$", "w", stderr);
        }

        if (_fileno(stdin) == -2 || _get_osfhandle(_fileno(stdin)) == -2) {
            freopen("CONIN$", "r", stdin);
        }
    }
#endif
#endif

#if defined(DETHRACE_FIX_BUGS) && defined(DETHRACE_NET)
    if (getenv("DETHRACE_NET_TEST") != NULL) {
        if (strcmp(getenv("DETHRACE_NET_TEST"), "codec") == 0) {
            return NetCodec_Test() & Secret_Test() ? 0 : 1;
        }
        return NetCodec_Test() & Secret_Test() & Udp_Test() ? 0 : 1; // the same for the network
    }
#endif
#ifdef DETHRACE_FIX_BUGS
    if (getenv("DETHRACE_SEAT_TEST") != NULL) {
        return Seat_Test() ? 0 : 1; // for the automatic checks
    }
    if (getenv("DETHRACE_CAPTURE_TEST") != NULL) {
        return Capture_Test(); // a video with sound
    }
#endif

    result = Harness_Init(&argc, argv);
    if (result != 0) {
        return result;
    }

    result = original_main(argc, argv);

    Harness_Quit();

    return result;
}
