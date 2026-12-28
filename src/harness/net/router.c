// dethrace-wide: asks the router to let other players in from the internet (UPnP), and to stop that at the end

#include "harness/router.h"
#include "harness/perf.h"
#include "harness/text.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * 1. a question to everybody in the local network: is there a router (SSDP)?  2. the router's description, over HTTP: where does it take orders?
 * 3. the order to pass our port on (SOAP), and the question for its own address in the internet.  At the end: the order to stop.
 * What answers is not trusted: only an address of the local network, only the one that has answered, and never more than fits.
 */

#ifdef DETHRACE_NET

#include <enet/enet.h>
#if !defined(_WIN32)
#include <sys/socket.h>
#endif

#define LEASE 7200       /* seconds; asked for again after half of it */
#define SEARCH_TIME 3000 /* ms */
#define REQUEST_TIME 4000
#define CLOSE_TIME 1500
#define MOST_ROUTERS 4

typedef enum tStep {
    eStep_idle,
    eStep_search,
    eStep_description,
    eStep_map,
    eStep_address,
    eStep_unmap
} tStep;

static tRouter_state gState;
static tStep gStep;
static int gPort;
static int gUsers; /* of ENet */
static double gSince, gRenew;
static int gLease;
static int gMapped;
static char gAddress[40];
static ENetSocket gSearch = ENET_SOCKET_NULL;
static ENetSocket gHttp = ENET_SOCKET_NULL;
static struct {
    ENetAddress address;
    char path[200];
} gRouters[MOST_ROUTERS]; /* who has answered; tried one after the other */
static int gRouter_count, gRouter;
static char gControl[200]; /* path for the orders */
static char gService[80];  /* the type of the service */
static char gRequest[1600];
static int gRequest_size, gRequest_sent;
static char gAnswer[65536];
static int gAnswer_size;

static void CloseSocket(ENetSocket* pSocket) {

    if (*pSocket != ENET_SOCKET_NULL) {
        enet_socket_destroy(*pSocket);
        *pSocket = ENET_SOCKET_NULL;
    }
}

static unsigned Number(const ENetAddress* p) {
    return ENET_NET_TO_HOST_32(p->host);
}

/* 10/8, 172.16/12, 192.168/16, 169.254/16; also 100.64/10, which providers use between them and the homes, and 127/8 for the tests */
static int IsPrivate(unsigned a) {
    return a >> 24 == 10 || a >> 20 == 0xac1 || a >> 16 == 0xc0a8 || a >> 16 == 0xa9fe || a >> 22 == 0x191 || a >> 24 == 127 || a >> 24 == 0;
}

static const char* TextIn(const char* pText, const char* pWord) { /* upper and lower case are the same */
    size_t n = strlen(pWord), i;

    for (; *pText != '\0'; pText++) {
        for (i = 0; i < n && tolower((unsigned char)pText[i]) == tolower((unsigned char)pWord[i]); i++) {
        }
        if (i == n) {
            return pText;
        }
    }
    return NULL;
}

/* What is between <pTag> and the next <, before pEnd */
static int Inside(const char* pText, const char* pEnd, const char* pTag, char* pTo, int pSize) {
    char tag[64];
    const char *p, *q;

    snprintf(tag, sizeof(tag), "<%s>", pTag);
    p = TextIn(pText, tag);
    if (p == NULL || (pEnd != NULL && p >= pEnd)) {
        return 0;
    }
    p += strlen(tag);
    while (isspace((unsigned char)*p)) {
        p++;
    }
    for (q = p; *q != '\0' && *q != '<' && !isspace((unsigned char)*q); q++) {
        if (*q < '!' || *q > '~' || *q == '"') {
            return 0;
        }
    }
    if (q == p || q - p >= pSize) {
        return 0;
    }
    memcpy(pTo, p, q - p);
    pTo[q - p] = '\0';
    return 1;
}

/* "http://192.168.1.1:5000/path" with numbers only */
static int ReadUrl(const char* pUrl, ENetAddress* pAddress, char* pPath, int pSize) {
    unsigned a, b, c, d, port = 80;
    int n = 0, i;

    if (sscanf(pUrl, "http://%3u.%3u.%3u.%3u%n", &a, &b, &c, &d, &n) != 4 || n == 0 || a > 255 || b > 255 || c > 255 || d > 255) {
        return 0;
    }
    pUrl += n;
    if (*pUrl == ':') {
        n = 0;
        if (sscanf(pUrl, ":%5u%n", &port, &n) != 1 || port < 1 || port > 65535) {
            return 0;
        }
        pUrl += n;
    }
    for (i = 0; pUrl[i] > ' ' && pUrl[i] <= '~' && i < pSize - 2; i++) {
        pPath[i + (pUrl[0] != '/')] = pUrl[i];
    }
    if (pUrl[i] > ' ') {
        return 0; /* too long */
    }
    pPath[i + (pUrl[0] != '/')] = '\0';
    pPath[0] = '/';
    pAddress->host = ENET_HOST_TO_NET_32(a << 24 | b << 16 | c << 8 | d);
    pAddress->port = (enet_uint16)port;
    return 1;
}

static void End(tRouter_state pState) {

    CloseSocket(&gSearch);
    CloseSocket(&gHttp);
    gStep = eStep_idle;
    gState = pState;
    gRenew = Perf_NowMs() + LEASE * 500.0;
}

static int Ask(tStep pStep) { /* gRequest is complete */
    const ENetAddress* a = &gRouters[gRouter].address;

    CloseSocket(&gHttp);
    gHttp = enet_socket_create(ENET_SOCKET_TYPE_STREAM);
    if (gHttp == ENET_SOCKET_NULL) {
        return 0;
    }
    enet_socket_set_option(gHttp, ENET_SOCKOPT_NONBLOCK, 1);
#ifdef SO_NOSIGPIPE
    {
        int one = 1;

        setsockopt(gHttp, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
    }
#endif
    enet_socket_connect(gHttp, a); /* goes on in the background */
    gRequest_size = (int)strlen(gRequest);
    gRequest_sent = 0;
    gAnswer_size = 0;
    gAnswer[0] = '\0';
    gStep = pStep;
    gSince = Perf_NowMs();
    return 1;
}

static void HostText(char* pText, int pSize) {
    unsigned a = Number(&gRouters[gRouter].address);

    snprintf(pText, pSize, "%u.%u.%u.%u:%d", a >> 24, a >> 16 & 255, a >> 8 & 255, a & 255, gRouters[gRouter].address.port);
}

static int Order(tStep pStep, const char* pAction, const char* pArguments) {
    char body[900], host[32];

    HostText(host, sizeof(host));
    snprintf(body, sizeof(body),
        "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">"
        "<s:Body><u:%s xmlns:u=\"%s\">%s</u:%s></s:Body></s:Envelope>\r\n",
        pAction, gService, pArguments, pAction);
    snprintf(gRequest, sizeof(gRequest),
        "POST %s HTTP/1.1\r\nHost: %s\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"%s#%s\"\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s",
        gControl, host, gService, pAction, (int)strlen(body), body);
    return Ask(pStep);
}

static int AskToOpen(void) {
    char arguments[500];

    snprintf(arguments, sizeof(arguments),
        "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>UDP</NewProtocol><NewInternalPort>%d</NewInternalPort>"
        "<NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>Dethrace</NewPortMappingDescription><NewLeaseDuration>%d</NewLeaseDuration>",
        gPort, gPort, Router_LocalAddress(), gLease);
    return Order(eStep_map, "AddPortMapping", arguments);
}

static int AskToClose(void) {
    char arguments[200];

    snprintf(arguments, sizeof(arguments), "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>UDP</NewProtocol>", gPort);
    return Order(eStep_unmap, "DeletePortMapping", arguments);
}

static void NextRouter(tRouter_state pWhy) {
    char host[32];

    if (gState != eRouter_asking) { /* asked for more time only: the opening may still be there */
        End(gState);
        return;
    }
    if (++gRouter >= gRouter_count) {
        End(gRouter_count == 0 ? eRouter_none : pWhy);
        return;
    }
    HostText(host, sizeof(host));
    snprintf(gRequest, sizeof(gRequest), "GET %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n", gRouters[gRouter].path, host);
    if (!Ask(eStep_description)) {
        End(eRouter_none);
    }
}

static void ReadSearch(void) {
    char text[1500];
    char path[200];
    ENetAddress from, at;
    ENetBuffer b;
    const char* p;
    int size, i;

    for (;;) {
        b.data = text;
        b.dataLength = sizeof(text) - 1;
        size = enet_socket_receive(gSearch, &from, &b, 1);
        if (size <= 0) {
            break;
        }
        text[size] = '\0';
        p = TextIn(text, "\nLocation:");
        if (p == NULL || !IsPrivate(Number(&from))) {
            continue;
        }
        for (p += 10; *p == ' '; p++) {
        }
        if (!ReadUrl(p, &at, path, sizeof(path)) || at.host != from.host) {
            continue;
        }
        for (i = 0; i < gRouter_count && (gRouters[i].address.host != at.host || gRouters[i].address.port != at.port || strcmp(gRouters[i].path, path) != 0); i++) {
        }
        if (i == gRouter_count && i < MOST_ROUTERS) {
            gRouters[i].address = at;
            Text_Copy(gRouters[i].path, sizeof(gRouters[i].path), path);
            gRouter_count++;
        }
    }
    if (Perf_NowMs() - gSince > (gRouter_count > 0 ? SEARCH_TIME / 3 : SEARCH_TIME)) {
        CloseSocket(&gSearch);
        gRouter = -1;
        NextRouter(eRouter_none);
    }
}

static int FindService(void) {
    static const char* const kinds[] = { "WANIPConnection:2", "WANIPConnection:1", "WANPPPConnection:1" };
    char url[sizeof(gControl) - 1];
    const char *p, *end;
    ENetAddress at;
    int i;

    for (i = 0; i < 3; i++) {
        snprintf(gService, sizeof(gService), "urn:schemas-upnp-org:service:%s", kinds[i]);
        p = TextIn(gAnswer, gService);
        if (p == NULL) {
            continue;
        }
        end = TextIn(p, "</service>");
        if (end == NULL || !Inside(p, end, "controlURL", url, sizeof(url))) {
            continue;
        }
        if (strncmp(url, "http://", 7) == 0) {
            if (!ReadUrl(url, &at, gControl, sizeof(gControl)) || at.host != gRouters[gRouter].address.host) {
                continue;
            }
            gRouters[gRouter].address.port = at.port;
        } else {
            snprintf(gControl, sizeof(gControl), "%s%s", url[0] == '/' ? "" : "/", url);
        }
        return 1;
    }
    return 0;
}

static void Answered(void) {
    char text[40];
    unsigned a, b, c, d;
    int status = 0;

    sscanf(gAnswer, "HTTP/%*d.%*d %d", &status);
    CloseSocket(&gHttp);
    switch (gStep) {
    case eStep_description:
        if (status != 200 || !FindService() || !AskToOpen()) {
            NextRouter(eRouter_none);
        }
        return;
    case eStep_map:
        if (status == 200) {
            gMapped = 1;
            if (!Order(eStep_address, "GetExternalIPAddress", "")) {
                End(eRouter_open);
            }
        } else if (Inside(gAnswer, NULL, "errorCode", text, sizeof(text)) && atoi(text) == 725 && gLease != 0) {
            gLease = 0; /* this one only knows openings without an end */
            if (!AskToOpen()) {
                NextRouter(eRouter_refused);
            }
        } else if (atoi(Inside(gAnswer, NULL, "errorCode", text, sizeof(text)) ? text : "0") == 718) {
            NextRouter(eRouter_taken);
        } else {
            NextRouter(eRouter_refused);
        }
        return;
    case eStep_address:
        gAddress[0] = '\0';
        if (status == 200 && Inside(gAnswer, NULL, "NewExternalIPAddress", text, sizeof(text))
            && sscanf(text, "%3u.%3u.%3u.%3u", &a, &b, &c, &d) == 4 && a < 256 && b < 256 && c < 256 && d < 256) {
            if (IsPrivate(a << 24 | b << 16 | c << 8 | d)) {
                End(eRouter_open_inside);
                return;
            }
            snprintf(gAddress, sizeof(gAddress), "%u.%u.%u.%u:%d", a, b, c, d, gPort);
        }
        End(eRouter_open);
        return;
    default:
        gMapped = 0;
        gStep = eStep_idle;
        return;
    }
}

/* The answer is complete: as long as it says, or its last tag is there (it need not say). The end of a connection looks like silence here */
static int Complete(void) {
    const char* p = strstr(gAnswer, "\r\n\r\n");
    const char* length;

    if (p == NULL) {
        return 0;
    }
    length = TextIn(gAnswer, "\nContent-Length:");
    if (length != NULL && length < p) {
        return gAnswer + gAnswer_size - (p + 4) >= atoi(length + 16);
    }
    return TextIn(p, "</root>") != NULL || TextIn(p, "Envelope>\r") != NULL || TextIn(p, ":Envelope>") != NULL;
}

static void ServiceHttp(void) {
    enet_uint32 wait = ENET_SOCKET_WAIT_SEND;
    ENetBuffer b;
    int size;

    if (gRequest_sent < gRequest_size) {
        if (enet_socket_wait(gHttp, &wait, 0) == 0 && (wait & ENET_SOCKET_WAIT_SEND)) {
            b.data = gRequest + gRequest_sent;
            b.dataLength = gRequest_size - gRequest_sent;
            size = enet_socket_send(gHttp, NULL, &b, 1);
            gRequest_sent += size > 0 ? size : 0;
        }
    } else {
        while (gAnswer_size < (int)sizeof(gAnswer) - 1) {
            b.data = gAnswer + gAnswer_size;
            b.dataLength = sizeof(gAnswer) - 1 - gAnswer_size;
            size = enet_socket_receive(gHttp, NULL, &b, 1);
            if (size <= 0) {
                break;
            }
            gAnswer_size += size;
            gAnswer[gAnswer_size] = '\0';
        }
        if (Complete()) {
            Answered();
            return;
        }
    }
    if (Perf_NowMs() - gSince > REQUEST_TIME || gAnswer_size >= (int)sizeof(gAnswer) - 1) {
        CloseSocket(&gHttp);
        if (gStep == eStep_unmap) {
            gStep = eStep_idle;
        } else if (gStep == eStep_address) {
            End(eRouter_open);
        } else {
            NextRouter(gStep == eStep_map ? eRouter_refused : eRouter_none);
        }
    }
}

void Router_Open(int pPort) {
    static int at_exit;

    if (!at_exit) { // also when the window is closed in the middle of a game
        at_exit = 1;
        atexit(Router_Close);
    }
    static const char* const types[] = { "device:InternetGatewayDevice:1", "device:InternetGatewayDevice:2", "service:WANIPConnection:1" };
    char text[300];
    const char* test = getenv("DETHRACE_ROUTER"); /* for the tests: "127.0.0.1:1900" */
    ENetAddress all;
    ENetBuffer b;
    unsigned h[4] = { 239, 255, 255, 250 }, port = 1900;
    int i;

    Router_Close();
    if (enet_initialize() != 0) {
        gState = eRouter_none;
        return;
    }
    gUsers = 1;
    gPort = pPort;
    gLease = LEASE;
    gAddress[0] = '\0';
    gRouter_count = 0;
    gState = eRouter_asking;
    gStep = eStep_search;
    gSince = Perf_NowMs();
    gSearch = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    if (gSearch == ENET_SOCKET_NULL) {
        End(eRouter_none);
        return;
    }
    enet_socket_set_option(gSearch, ENET_SOCKOPT_NONBLOCK, 1);
    if (test != NULL) {
        sscanf(test, "%u.%u.%u.%u:%u", &h[0], &h[1], &h[2], &h[3], &port);
    }
    all.host = ENET_HOST_TO_NET_32(h[0] << 24 | h[1] << 16 | h[2] << 8 | h[3]);
    all.port = (enet_uint16)port;
    for (i = 0; i < 6; i++) { /* twice: they can get lost */
        snprintf(text, sizeof(text), "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: urn:schemas-upnp-org:%s\r\n\r\n", types[i % 3]);
        b.data = text;
        b.dataLength = strlen(text);
        enet_socket_send(gSearch, &all, &b, 1);
    }
}

void Router_Service(void) {

    if (gStep == eStep_search) {
        ReadSearch();
    } else if (gStep != eStep_idle) {
        ServiceHttp();
    } else if (gMapped && gLease != 0 && Perf_NowMs() > gRenew) {
        if (!AskToOpen()) {
            gRenew = Perf_NowMs() + 60000.0;
        }
    }
}

void Router_Close(void) {
    enet_uint32 wait;
    double start = Perf_NowMs();

    CloseSocket(&gSearch);
    /* An order that is on its way may still open it */
    if ((gMapped || gStep == eStep_map) && AskToClose()) {
        while (gStep == eStep_unmap && Perf_NowMs() - start < CLOSE_TIME) {
            wait = gRequest_sent < gRequest_size ? ENET_SOCKET_WAIT_SEND : ENET_SOCKET_WAIT_RECEIVE;
            enet_socket_wait(gHttp, &wait, 20);
            ServiceHttp();
        }
    }
    CloseSocket(&gHttp);
    gMapped = 0;
    gStep = eStep_idle;
    gState = eRouter_off;
    if (gUsers) {
        gUsers = 0;
        enet_deinitialize();
    }
}

const char* Router_LocalAddress(void) {
    static char text[24];
    ENetAddress a;
    ENetSocket s;
    unsigned n = 0;

    text[0] = '\0';
    if (enet_initialize() != 0) {
        return text;
    }
    s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    if (s != ENET_SOCKET_NULL) {
        /* "Connecting" such a socket sends nothing; the system only chooses the way, and with it our address. 192.0.2.1 belongs to nobody (RFC 5737) */
        a.host = gRouter_count > 0 && gRouter >= 0 && gRouter < gRouter_count ? gRouters[gRouter].address.host : ENET_HOST_TO_NET_32(0xc0000201u);
        a.port = 9;
        if (enet_socket_connect(s, &a) == 0 && enet_socket_get_address(s, &a) == 0) {
            n = Number(&a);
        }
        enet_socket_destroy(s);
    }
    enet_deinitialize();
    if (n != 0) {
        snprintf(text, sizeof(text), "%u.%u.%u.%u", n >> 24, n >> 16 & 255, n >> 8 & 255, n & 255);
    }
    return text;
}

#else

void Router_Open(int pPort) {
    (void)pPort;
}

void Router_Service(void) {
}

void Router_Close(void) {
}

const char* Router_LocalAddress(void) {
    return "";
}

static tRouter_state gState;
static char gAddress[1];

#endif

tRouter_state Router_State(void) {
    return gState;
}

const char* Router_Address(void) {
    return gAddress;
}
