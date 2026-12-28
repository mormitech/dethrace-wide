#include "harness/crashreports.h"
#include "test.h"

#include <string.h>

// What a crash report may say about how the game was started

static int Becomes(const char* pCommand_line, const char* pWanted) {
    char text[256];

    CrashReports_HidePassword(pCommand_line, text, sizeof(text));
    return strcmp(text, pWanted) == 0;
}

void Test_CrashReports(void) {
    char small[20];

    CHECK(Becomes("", ""));
    CHECK(Becomes("\"C:\\My games\\dethrace.exe\" --host", "\"C:\\My games\\dethrace.exe\" --host"));
    CHECK(Becomes("dethrace.exe --password=secret", "dethrace.exe --password=***"));
    CHECK(Becomes("dethrace.exe --password=secret --host", "dethrace.exe --password=*** --host"));
    CHECK(Becomes("dethrace.exe --password= --host", "dethrace.exe --password=*** --host"));
    CHECK(Becomes("dethrace.exe --password=one\t--password=two", "dethrace.exe --password=***\t--password=***"));
    // with a space in it, quoted in both ways; and with a quote that is part of it
    CHECK(Becomes("dethrace.exe --password=\"my secret\" --host", "dethrace.exe --password=*** --host"));
    CHECK(Becomes("dethrace.exe \"--password=my secret\" --host", "dethrace.exe \"--password=*** --host"));
    CHECK(Becomes("dethrace.exe --password=\"my \\\" secret\" --host", "dethrace.exe --password=*** --host"));

    // too long: cut, and nothing is written behind the end
    memset(small, 'x', sizeof(small));
    CrashReports_HidePassword("game --password=secret", small, 19);
    CHECK(strcmp(small, "game --password=**") == 0);
    CHECK(small[19] == 'x');
}
