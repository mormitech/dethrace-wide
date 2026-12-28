// dethrace-wide: the MCP server: a small web server on this computer only, through which a program can ask about the game and steer it.
// It runs in the game's loop, without a thread. The tools are in mcptools.c, reading and writing JSON in mcpjson.c

#include "harness/mcp.h"
#include "mcptools.h"

#include "harness/camtune.h"
#include "harness/capture.h"
#include "harness/config.h"
#include "harness/gamestate.h"
#include "harness/os.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __EMSCRIPTEN__

void Harness_McpPoll(void) {
}

#else

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET mcp_socket;
#define MCP_INVALID INVALID_SOCKET
#define MCP_CLOSE closesocket
#define MCP_WOULD_BLOCK (WSAGetLastError() == WSAEWOULDBLOCK)
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int mcp_socket;
#define MCP_INVALID (-1)
#define MCP_CLOSE close
#define MCP_WOULD_BLOCK (errno == EAGAIN || errno == EWOULDBLOCK)
#endif

#ifdef MSG_NOSIGNAL
#define MCP_SEND_FLAGS MSG_NOSIGNAL /* a client that went away must not kill the game with SIGPIPE */
#else
#define MCP_SEND_FLAGS 0
#endif

#define MAX_CLIENTS 8
#define REQUEST_MAX (256 * 1024)

/* ---------------------------------------------------------------------------------------------------------------- */
/* JSON-RPC                                                                                                           */
/* ---------------------------------------------------------------------------------------------------------------- */

static char gDefer_id[64]; /* the number of the request that is answered later */
static char kDeferredReply[1];

/* Returns a malloc'd reply body, or NULL when the message needs none (a notification). */
char* Harness_McpAnswer(char* body) {
    tJson* j = (tJson*)calloc(1, sizeof(tJson));
    tSb out = { 0, 0, 0 };
    int root;
    int id;
    int method;
    const char* m;
    char id_text[64] = "null";

    if (j == NULL) {
        return NULL;
    }
    j->p = body;
    root = JValue(j, 0);
    if (j->error || root < 0 || j->nodes[root].type != J_OBJ) {
        SbAppend(&out, "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32700,\"message\":\"parse error or not a single JSON-RPC object\"}}");
        free(j);
        return out.data;
    }
    id = JGet(j, root, "id");
    method = JGet(j, root, "method");
    if (id >= 0) {
        if (j->nodes[id].type == J_NUM) {
            snprintf(id_text, sizeof(id_text), "%.0f", j->nodes[id].num);
        } else if (j->nodes[id].type == J_STR) {
            tSb t = { 0, 0, 0 };
            SbJsonString(&t, j->nodes[id].str);
            snprintf(id_text, sizeof(id_text), "%s", t.data ? t.data : "null");
            free(t.data);
        }
    }
    if (method < 0 || j->nodes[method].type != J_STR) {
        /* a response from the client, nothing to answer */
        free(j);
        return NULL;
    }
    m = j->nodes[method].str;
    if (id < 0) {
        /* notification (initialized, cancelled, ...) */
        free(j);
        return NULL;
    }
    SbPrintf(&out, "{\"jsonrpc\":\"2.0\",\"id\":%s,", id_text);
    if (strcmp(m, "initialize") == 0) {
        int params = JGet(j, root, "params");
        int pv = JGet(j, params, "protocolVersion");
        const char* version = (pv >= 0 && j->nodes[pv].type == J_STR) ? j->nodes[pv].str : "2025-06-18";

        SbAppend(&out, "\"result\":{\"protocolVersion\":");
        SbJsonString(&out, version);
        SbAppend(&out, ",\"capabilities\":{\"tools\":{\"listChanged\":false}},\"serverInfo\":{\"name\":\"carma1-camera\",\"version\":");
        SbJsonString(&out, Harness_CrashVersion());
        SbAppend(&out,
            "},"
            "\"instructions\":\"Live tuning of the automatic outside camera in Carmageddon (dethrace-wide). Start with camera_help, then camera_list_params. "
            "Change values with camera_set_params while the player drives; use camera_get_recent to see what the camera just did. The drive tool steers the car for a few seconds at a time. game_get_state and game_get_map give the race as data (road, cars, checkpoints); race_info, opponents_info and map_info tell about the race, cheat_list and cheat turn on cheats and power-ups, car_get, car_set and car_compare read, change and compare cars; game_info tells the game version; game_files hands out saved screenshots, gifs and videos; telemetry_get reads the telemetry of a drive that the player saved from the developer wheel. "
            "When the feel is right, camera_export_changes gives the lines for wide_tuning.h.\"}}");
    } else if (strcmp(m, "ping") == 0) {
        SbAppend(&out, "\"result\":{}}");
    } else if (strcmp(m, "tools/list") == 0) {
        SbAppend(&out, "\"result\":{\"tools\":");
        Mcp_ListTools(&out);
        SbAppend(&out, "}}");
    } else if (strcmp(m, "tools/call") == 0) {
        int params = JGet(j, root, "params");
        int name = JGet(j, params, "name");
        int args = JGet(j, params, "arguments");

        if (name < 0 || j->nodes[name].type != J_STR) {
            SbAppend(&out, "\"error\":{\"code\":-32602,\"message\":\"tools/call needs params.name\"}}");
        } else {
            SbAppend(&out, "\"result\":");
            Mcp_CallTool(j, args, j->nodes[name].str, &out);
            if (gMcp_later.requested) {
                snprintf(gDefer_id, sizeof(gDefer_id), "%s", id_text);
                free(out.data);
                free(j);
                return kDeferredReply;
            }
            SbAppend(&out, "}");
        }
    } else {
        SbAppend(&out, "\"error\":{\"code\":-32601,\"message\":\"method not found\"}}");
    }
    free(j);
    return out.data;
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* HTTP                                                                                                               */
/* ---------------------------------------------------------------------------------------------------------------- */

typedef struct {
    mcp_socket fd;
    char* buf;
    size_t len;
    int pending; /* waiting for a screenshot (1) or for game_wait (2) */
    unsigned wait_mask;
    double wait_speed_above, wait_speed_below, wait_wall;
    unsigned wait_timeout_ms;
    int wait_cp, wait_coll;
    unsigned pending_need;
    unsigned pending_since;
    char pending_id[64];
} tClient;

static mcp_socket gListen = MCP_INVALID;
static tClient gClients[MAX_CLIENTS];
static int gStarted;
static int gPort;

static void SendAll(mcp_socket fd, const char* data, size_t n) {
    size_t sent = 0;
    unsigned moved = CamTune_Now();

    while (sent < n) {
        int r = (int)send(fd, data + sent, (int)(n - sent), MCP_SEND_FLAGS);

        if (r > 0) {
            sent += (size_t)r;
            moved = CamTune_Now();
        } else if (r < 0 && MCP_WOULD_BLOCK) {
            /* the buffer is full (a screenshot is big): wait a moment for the reader, but the game stands still meanwhile */
            if (CamTune_Now() - moved > 500) {
                shutdown(fd, 2); /* half an answer is of no use: the connection ends */
                return;
            }
#ifdef _WIN32
            Sleep(1);
#else
            usleep(1000);
#endif
        } else {
            return;
        }
    }
}

static void Reply(mcp_socket fd, const char* status, const char* type, const char* body, size_t body_len) {
    char head[256];
    int n = snprintf(head, sizeof(head), "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: keep-alive\r\n\r\n", status,
        type, body_len);

    SendAll(fd, head, (size_t)n);
    if (body_len) {
        SendAll(fd, body, body_len);
    }
}

static int HeaderValue(const char* headers, const char* name, char* out, size_t out_size) {
    size_t nl = strlen(name);
    const char* p = headers;

    while (p && *p) {
        const char* eol = strstr(p, "\r\n");
        size_t line = eol ? (size_t)(eol - p) : strlen(p);

        if (line > nl && p[nl] == ':') {
            size_t i;
            int same = 1;
            for (i = 0; i < nl; i++) {
                if (tolower((unsigned char)p[i]) != tolower((unsigned char)name[i])) {
                    same = 0;
                    break;
                }
            }
            if (same) {
                const char* v = p + nl + 1;
                size_t n;

                while (*v == ' ' || *v == '\t') {
                    v++;
                }
                n = (size_t)(p + line - v);
                if (n >= out_size) {
                    n = out_size - 1;
                }
                memcpy(out, v, n);
                out[n] = 0;
                return 1;
            }
        }
        p = eol ? eol + 2 : NULL;
    }
    return 0;
}

static int StartsWithNoCase(const char* s, const char* prefix) {

    for (; *prefix; s++, prefix++) {
        if (tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) {
            return 0;
        }
    }
    return 1;
}

/* A page of this computer, on any port. The whole name counts: "http://localhost.somewhere.com" is another computer */
int Harness_McpOriginAllowed(const char* pOrigin) {
    static const char* const ours[] = { "http://127.0.0.1", "http://localhost", "http://[::1]" };
    int i;

    for (i = 0; i < (int)(sizeof(ours) / sizeof(ours[0])); i++) {
        if (StartsWithNoCase(pOrigin, ours[i])) {
            const char* rest = pOrigin + strlen(ours[i]);

            return *rest == '\0' || (*rest == ':' && rest[1] != '\0' && strspn(rest + 1, "0123456789") == strlen(rest + 1));
        }
    }
    return 0;
}

/* Only requests meant for this very server: a web page in the player's browser must not be able to reach it (DNS rebinding, cross-site posts) */
static int RequestAllowed(const char* headers) {
    char host[128];
    char origin[256];
    char want1[64];
    char want2[64];
    char want3[64];

    snprintf(want1, sizeof(want1), "127.0.0.1:%d", gPort);
    snprintf(want2, sizeof(want2), "localhost:%d", gPort);
    snprintf(want3, sizeof(want3), "[::1]:%d", gPort);
    if (!HeaderValue(headers, "Host", host, sizeof(host))) {
        return 0;
    }
    if (!(StartsWithNoCase(host, want1) && strlen(host) == strlen(want1)) && !(StartsWithNoCase(host, want2) && strlen(host) == strlen(want2))
        && !(StartsWithNoCase(host, want3) && strlen(host) == strlen(want3))) {
        return 0;
    }
    if (HeaderValue(headers, "Origin", origin, sizeof(origin))) {
        return Harness_McpOriginAllowed(origin);
    }
    return 1;
}

static void CloseClient(tClient* c) {

    if (c->fd != MCP_INVALID) {
        MCP_CLOSE(c->fd);
    }
    free(c->buf);
    c->fd = MCP_INVALID;
    c->buf = NULL;
    c->len = 0;
    c->pending = 0;
}

/* The screenshot a client waits for: answer it as soon as the frame has been taken (or give up) */
static void AnswerPending(tClient* c) {
    unsigned now = CamTune_Now();
    tSb out = { 0, 0, 0 };

    if (c->pending == 2) {
        const tGame_state* g = &gGame_state;
        const char* why = NULL;
        double front = 99.0;

        if (g->walls_valid) {
            front = g->wall[0] < g->wall[1] ? g->wall[0] : g->wall[1];
            front = front < g->wall[7] ? front : g->wall[7];
        }
        if (!g->valid) {
            why = "no race is running any more";
        } else if ((c->wait_mask & 1u) && g->cp_serial != c->wait_cp) {
            why = "checkpoint passed";
        } else if ((c->wait_mask & 2u) && g->collisions != c->wait_coll) {
            why = "collision";
        } else if ((c->wait_mask & 4u) && g->speed_mph < 1.0) {
            why = "stopped";
        } else if ((c->wait_mask & 8u) && g->finished) {
            why = "race finished";
        } else if ((c->wait_mask & 16u) && g->speed_mph > c->wait_speed_above) {
            why = "speed above the value";
        } else if ((c->wait_mask & 32u) && g->speed_mph < c->wait_speed_below) {
            why = "speed below the value";
        } else if ((c->wait_mask & 64u) && front < c->wait_wall) {
            why = "wall closer than the value";
        } else if (now - c->pending_since > c->wait_timeout_ms) {
            why = "timeout";
        }
        if (why == NULL) {
            return;
        }
        {
            tSb text = { 0, 0, 0 };
            char* brief = GameState_Brief();

            SbPrintf(&text, "reason: %s\n%s", why, brief ? brief : "No race is running.");
            free(brief);
            SbPrintf(&out, "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":{\"content\":[{\"type\":\"text\",\"text\":", c->pending_id);
            SbJsonString(&out, text.data ? text.data : "");
            SbAppend(&out, "}],\"isError\":false}}");
            free(text.data);
        }
        Reply(c->fd, "200 OK", "application/json", out.data, out.len);
        free(out.data);
        c->pending = 0;
        return;
    }

    if (Capture_ShotSerial() >= c->pending_need) {
        size_t len = 0;
        const char* path = NULL;
        int w = 0;
        int h = 0;
        const unsigned char* png = Capture_ShotPng(&len, &path, &w, &h);

        SbPrintf(&out, "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":{\"content\":[", c->pending_id);
        if (png != NULL) {
            char note[700];

            SbAppend(&out, "{\"type\":\"image\",\"data\":\"");
            SbBase64(&out, png, len);
            SbAppend(&out, "\",\"mimeType\":\"image/png\"},{\"type\":\"text\",\"text\":");
            snprintf(note, sizeof(note), "Screenshot %dx%d, saved to %s", w, h, path && path[0] ? path : "(could not be saved)");
            SbJsonString(&out, note);
            SbAppend(&out, "}],\"isError\":false}}");
        } else {
            SbAppend(&out, "{\"type\":\"text\",\"text\":\"The screenshot could not be made.\"}],\"isError\":true}}");
        }
    } else if (now - c->pending_since > 4000) {
        SbPrintf(&out,
            "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"No frame was shown within 4 seconds (is the game running?).\"}],\"isError\":true}}",
            c->pending_id);
    } else {
        return;
    }
    Reply(c->fd, "200 OK", "application/json", out.data, out.len);
    free(out.data);
    c->pending = 0;
}

/* Handles every complete request in the client's buffer. Returns 0 if the connection must be closed. */
static int ServeClient(tClient* c) {
    for (;;) {
        char* header_end = NULL;
        size_t header_len;
        size_t content_len = 0;
        char value[64];
        char method[8] = { 0 };
        char path[64] = { 0 };
        char* headers;
        size_t total;

        if (c->len == 0 || c->pending) {
            return 1;
        }
        c->buf[c->len] = 0;
        header_end = strstr(c->buf, "\r\n\r\n");
        if (header_end == NULL) {
            return c->len < 16384;
        }
        header_len = (size_t)(header_end - c->buf) + 4;
        headers = c->buf;
        if (sscanf(c->buf, "%7s %63s", method, path) != 2) {
            return 0;
        }
        if (HeaderValue(headers, "Content-Length", value, sizeof(value))) {
            content_len = (size_t)strtoul(value, NULL, 10);
        }
        if (content_len > REQUEST_MAX) {
            Reply(c->fd, "413 Payload Too Large", "text/plain", "too large", 9);
            return 0;
        }
        total = header_len + content_len;
        if (c->len < total) {
            return 1;
        }
        {
            char saved = c->buf[header_len - 2];

            c->buf[header_len - 2] = 0; /* headers end after the last line */
            if (!RequestAllowed(headers)) {
                Reply(c->fd, "403 Forbidden", "text/plain", "forbidden", 9);
                return 0;
            }
            c->buf[header_len - 2] = saved;
        }
        if (strcmp(method, "POST") == 0 && (strcmp(path, "/mcp") == 0 || strcmp(path, "/") == 0)) {
            char* body = (char*)malloc(content_len + 1);
            char* reply;

            if (body == NULL) {
                return 0;
            }
            memcpy(body, c->buf + header_len, content_len);
            body[content_len] = 0;
            reply = Harness_McpAnswer(body);
            free(body);
            if (reply == kDeferredReply) {
                c->pending = gMcp_later.wait ? 2 : 1;
                c->wait_mask = gMcp_later.mask;
                c->wait_speed_above = gMcp_later.speed_above;
                c->wait_speed_below = gMcp_later.speed_below;
                c->wait_wall = gMcp_later.wall;
                c->wait_timeout_ms = gMcp_later.timeout_ms;
                c->wait_cp = gGame_state.cp_serial;
                c->wait_coll = gGame_state.collisions;
                c->pending_need = gMcp_later.shot;
                c->pending_since = CamTune_Now();
                snprintf(c->pending_id, sizeof(c->pending_id), "%s", gDefer_id);
            } else if (reply == NULL) {
                Reply(c->fd, "202 Accepted", "text/plain", "", 0);
            } else {
                Reply(c->fd, "200 OK", "application/json", reply, strlen(reply));
                free(reply);
            }
        } else if (strcmp(method, "GET") == 0 && strcmp(path, "/health") == 0) {
            Reply(c->fd, "200 OK", "text/plain", "carma1 camera MCP server\n", 25);
        } else {
            /* GET on the MCP endpoint would be an event stream; this server has none */
            Reply(c->fd, "405 Method Not Allowed", "text/plain", "POST JSON-RPC to /mcp", 21);
        }
        memmove(c->buf, c->buf + total, c->len - total);
        c->len -= total;
    }
}

static void SetNonBlocking(mcp_socket fd) {
#ifdef _WIN32
    u_long mode = 1;
    ioctlsocket(fd, FIONBIO, &mode);
#else
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
#endif
}

static void StartServer(void) {
    struct sockaddr_in addr;
    int yes = 1;
    int i;

    gStarted = 1;
    gPort = harness_game_config.mcp_port;
    if (gPort <= 0) {
        return;
    }
    for (i = 0; i < MAX_CLIENTS; i++) {
        gClients[i].fd = MCP_INVALID;
    }
#ifdef _WIN32
    {
        WSADATA wsadata;
        if (WSAStartup(MAKEWORD(2, 2), &wsadata) != 0) {
            fprintf(stderr, "MCP: WSAStartup failed\n");
            return;
        }
    }
#endif
    gListen = socket(AF_INET, SOCK_STREAM, 0);
    if (gListen == MCP_INVALID) {
        fprintf(stderr, "MCP: could not create a socket\n");
        return;
    }
#ifndef _WIN32
    setsockopt(gListen, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
#else
    (void)yes;
#endif
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); /* this machine only */
    addr.sin_port = htons((unsigned short)gPort);
    if (bind(gListen, (struct sockaddr*)&addr, sizeof(addr)) != 0 || listen(gListen, 4) != 0) {
        fprintf(stderr, "MCP: could not listen on 127.0.0.1:%d (port in use?)\n", gPort);
        MCP_CLOSE(gListen);
        gListen = MCP_INVALID;
        return;
    }
    SetNonBlocking(gListen);
    fprintf(stderr, "MCP: camera tuning server at http://127.0.0.1:%d/mcp (this machine only)\n", gPort);
}

void Harness_McpPoll(void) {
    int i;

    if (!gStarted) {
        StartServer();
    }
    if (gListen == MCP_INVALID) {
        return;
    }
    for (;;) {
        mcp_socket fd = accept(gListen, NULL, NULL);

        if (fd == MCP_INVALID) {
            break;
        }
        SetNonBlocking(fd);
#ifdef SO_NOSIGPIPE
        {
            int one = 1;
            setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, (const char*)&one, sizeof(one));
        }
#endif
        for (i = 0; i < MAX_CLIENTS; i++) {
            if (gClients[i].fd == MCP_INVALID) {
                gClients[i].buf = (char*)malloc(REQUEST_MAX + 20000);
                if (gClients[i].buf == NULL) {
                    MCP_CLOSE(fd);
                    break;
                }
                gClients[i].fd = fd;
                gClients[i].len = 0;
                break;
            }
        }
        if (i == MAX_CLIENTS) {
            MCP_CLOSE(fd);
        }
    }
    for (i = 0; i < MAX_CLIENTS; i++) {
        tClient* c = &gClients[i];

        if (c->fd == MCP_INVALID) {
            continue;
        }
        if (c->pending) {
            AnswerPending(c);
            if (c->pending) {
                continue;
            }
            if (!ServeClient(c)) {
                CloseClient(c);
                continue;
            }
        }
        for (;;) {
            int room = (int)(REQUEST_MAX + 20000 - 1 - c->len);
            int r;

            if (room <= 0) {
                CloseClient(c);
                break;
            }
            r = (int)recv(c->fd, c->buf + c->len, room, 0);
            if (r > 0) {
                c->len += (size_t)r;
                if (!ServeClient(c)) {
                    CloseClient(c);
                    break;
                }
            } else if (r == 0) {
                CloseClient(c);
                break;
            } else {
                if (!MCP_WOULD_BLOCK) {
                    CloseClient(c);
                }
                break;
            }
        }
    }
}

#endif /* __EMSCRIPTEN__ */
