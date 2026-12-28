// The remote control server, without its connection

#include "harness/mcp.h"
#include "../src/harness/mcpjson.h"
#include "harness/camtune.h"
#include "harness/gamestate.h"
#include "harness/text.h"
#include "test.h"

#include <stdlib.h>
#include <string.h>

static int Answers(const char* pRequest, const char* pPart) {
    char request[256];
    char* answer;
    int ok;

    Text_Copy(request, sizeof(request), pRequest);
    answer = Harness_McpAnswer(request);
    ok = answer != NULL && strstr(answer, pPart) != NULL;
    free(answer);
    return ok;
}

static tJson* Read(const char* pText, int* pRoot) {
    static char text[1024];
    static tJson json;

    Text_Copy(text, sizeof(text), pText);
    memset(&json, 0, sizeof(json));
    json.p = text;
    *pRoot = JValue(&json, 0);
    return &json;
}

static int IsWrong(const char* pText) {
    int root;
    tJson* j = Read(pText, &root);

    return j->error || root < 0;
}

static void Json(void) {
    char deep[1024];
    tSb sb = { 0, 0, 0 };
    tJson* j;
    int root;
    int n;

    j = Read(" { \"a\" : -1.5e2, \"b\":[true,null,\"x\"], \"c\":{\"a\":7}, \"d\":\"q\\\"\\\\\\n\\u0041\" } ", &root);
    CHECK(!j->error && root >= 0 && j->nodes[root].type == J_OBJ);
    CHECK_NEAR(JNumberOr(j, root, "a", 1.0), -150.0, 1e-9);
    CHECK_NEAR(JNumberOr(j, root, "b", 1.0), 1.0, 0.0); // not a number
    CHECK_NEAR(JNumberOr(j, root, "z", 2.0), 2.0, 0.0);
    CHECK_NEAR(JNumberOr(j, JGet(j, root, "c"), "a", 1.0), 7.0, 0.0);
    CHECK(JGet(j, root, "z") == -1);
    n = JGet(j, root, "b");
    CHECK(n >= 0 && j->nodes[n].type == J_ARR);
    n = j->nodes[n].child;
    CHECK(n >= 0 && j->nodes[n].type == J_BOOL && j->nodes[n].num != 0.0);
    n = j->nodes[n].next;
    CHECK(n >= 0 && j->nodes[n].type == J_NULL);
    n = j->nodes[n].next;
    CHECK(n >= 0 && j->nodes[n].type == J_STR && j->nodes[n].next < 0);
    n = JGet(j, root, "d");
    CHECK(n >= 0 && strcmp(j->nodes[n].str, "q\"\\\nA") == 0);

    // broken ones: an answer, and nothing worse
    CHECK(IsWrong(""));
    CHECK(IsWrong("{"));
    CHECK(IsWrong("{\"a\""));
    CHECK(IsWrong("{\"a\":}"));
    CHECK(IsWrong("[1,2"));
    CHECK(IsWrong("\"abc"));
    CHECK(IsWrong("\"abc\\"));
    CHECK(IsWrong("\"\\u12"));
    memset(deep, '[', sizeof(deep) - 1);
    deep[sizeof(deep) - 1] = '\0';
    CHECK(IsWrong(deep));

    SbJsonString(&sb, "a\"\\\n\x01");
    SbPrintf(&sb, " %d ", 5);
    SbBase64(&sb, (const unsigned char*)"abcd", 4);
    CHECK(sb.data != NULL && strcmp(sb.data, "\"a\\\"\\\\\\n\\u0001\" 5 YWJjZA==") == 0);
    free(sb.data);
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
    Text_Copy(gGame_state.track, sizeof(gGame_state.track), "A \"B\" \\ C");
    gGame_state.ncars = 1;
    Text_Copy(gGame_state.cars[0].name, sizeof(gGame_state.cars[0].name), "\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\""); // 31 of them, all there is room for
    json = GameState_Json();
    CHECK(json != NULL && strstr(json, "\"track\":\"A \\\"B\\\" \\\\ C\"") != NULL);
    CHECK(json != NULL && strstr(json, "\\\"\\\"\",\"dist\"") != NULL);
    free(json);
    memset(&gGame_state, 0, sizeof(gGame_state));
}

void Test_Mcp(void) {

    CHECK(Answers("nonsense", "-32700"));
    CHECK(Answers("{\"id\":1,\"method\":\"ping\"}", "\"result\":{}"));
    Json();
    Origins();
    Recording();
    Names();
}
