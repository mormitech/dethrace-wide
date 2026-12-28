#include "harness/camtune.h"
#include "harness/gamestate.h"
#include "harness/mcp.h"
#include "test.h"

#include <stdlib.h>
#include <string.h>

// The remote control server, without its connection

static int Answers(const char* pRequest, const char* pPart) {
    char request[256];
    char* answer;
    int ok;

    strcpy(request, pRequest);
    answer = Harness_McpAnswer(request);
    ok = answer != NULL && strstr(answer, pPart) != NULL;
    free(answer);
    return ok;
}

static void Origins(void) {

    CHECK(Harness_McpOriginAllowed("http://localhost"));
    CHECK(Harness_McpOriginAllowed("http://localhost:7777"));
    CHECK(Harness_McpOriginAllowed("HTTP://LocalHost:80"));
    CHECK(Harness_McpOriginAllowed("http://127.0.0.1:5173"));
    CHECK(Harness_McpOriginAllowed("http://[::1]:7777"));
    // these only look like it
    CHECK(!Harness_McpOriginAllowed("http://localhost.example.com"));
    CHECK(!Harness_McpOriginAllowed("http://localhostile"));
    CHECK(!Harness_McpOriginAllowed("http://127.0.0.1.example.com"));
    CHECK(!Harness_McpOriginAllowed("http://127.0.0.10"));
    CHECK(!Harness_McpOriginAllowed("http://localhost:7777.example.com"));
    CHECK(!Harness_McpOriginAllowed("http://localhost:"));
    CHECK(!Harness_McpOriginAllowed("http://example.com"));
    CHECK(!Harness_McpOriginAllowed("null"));
    CHECK(!Harness_McpOriginAllowed(""));
}

#define RECORDING(arguments) "{\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"camera_get_recording\",\"arguments\":" arguments "}}"

static void Recording(void) {

    CamTune_RecordStart(10.0);
    CamTune_EndFrame();
    CamTune_EndFrame();
    CHECK(CamTune_RecordCount() == 2);
    CHECK(Answers(RECORDING("{}"), "rows 2, from 0"));
    CHECK(Answers(RECORDING("{\"offset\":1}"), "rows 2, from 1"));
    CHECK(Answers(RECORDING("{\"offset\":-5}"), "rows 2, from 0")); // ended the game up to 1.2.3
    CHECK(Answers(RECORDING("{\"offset\":99}"), "rows 2, from 2"));
    CamTune_RecordStop();
}

static void Names(void) {
    char* json;

    memset(&gGame_state, 0, sizeof(gGame_state));
    gGame_state.valid = 1;
    gGame_state.racing = 1;
    gGame_state.updated_ms = CamTune_Now();
    strcpy(gGame_state.track, "A \"B\" \\ C");
    gGame_state.ncars = 1;
    strcpy(gGame_state.cars[0].name, "\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\""); // 31 of them, all there is room for
    json = GameState_Json();
    CHECK(json != NULL && strstr(json, "\"track\":\"A \\\"B\\\" \\\\ C\"") != NULL);
    CHECK(json != NULL && strstr(json, "\\\"\\\"\",\"dist\"") != NULL);
    free(json);
    memset(&gGame_state, 0, sizeof(gGame_state));
}

void Test_Mcp(void) {

    CHECK(Answers("nonsense", "-32700"));
    CHECK(Answers("{\"id\":1,\"method\":\"ping\"}", "\"result\":{}"));
    Origins();
    Recording();
    Names();
}
