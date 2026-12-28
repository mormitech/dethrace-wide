#include "harness/udp.h"
#include "harness/perf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// dethrace-wide: six ends in one program, one of them the host, over a bad connection: DETHRACE_NET_TEST=1, also in CI. Everything guaranteed has to
// arrive once and in order, also when it goes from one client through the host to all others; nothing fast may arrive twice.

#define CLIENTS 5
#define MESSAGES 100
#define EVERY 25.0 // ms

static int gFailed;

static void Expect(int pOk, const char* pWhat) {
    if (!pOk) {
        gFailed = 1;
        printf("net test: FAIL: udp: %s\n", pWhat);
    }
}

static void Put(unsigned char* p, int pFrom, int pNumber) {

    p[0] = (unsigned char)pFrom;
    p[1] = (unsigned char)(pNumber >> 8);
    p[2] = (unsigned char)pNumber;
}

static int Round(int pLag, int pJitter, double pLoss, double pMax_ms) {
    static int next[CLIENTS + 1][CLIENTS + 1];     // [who got it][from whom]: the guaranteed number expected next
    static unsigned char fast[CLIENTS + 1][CLIENTS + 1][MESSAGES];
    tUdp* host;
    tUdp* client[CLIENTS] = { NULL };
    int up[CLIENTS] = { 0 }; // the client's peer
    int in_order = 1;
    int once = 1;
    int fast_got = 0;
    int sent = 0;
    int connected = 0;
    int done = 0;
    int gone = 0;
    int ping = 0;
    int i, k;
    double start, next_send = 0.0;
    tUdp_event e;
    tUdp_error error;
    unsigned char m[300];
    char address[UDP_ADDRESS_TEXT];

    memset(next, 0, sizeof(next));
    memset(fast, 0, sizeof(fast));
    memset(m, 0, sizeof(m));
    Udp_Worsen(pLag, pJitter, pLoss);
    host = Udp_Open(0, 16, &error);
    Expect(host != NULL, "open the host");
    if (host == NULL) {
        return 0;
    }
    Expect(Udp_Port(host) != 0, "the host knows its port");
    snprintf(address, sizeof(address), "127.0.0.1:%d", Udp_Port(host));
    for (i = 0; i < CLIENTS; i++) {
        client[i] = Udp_Open(0, 1, &error);
        up[i] = client[i] != NULL ? Udp_Connect(client[i], address, 1) : -1;
        Expect(up[i] >= 0, "a client begins to connect");
        if (up[i] < 0) {
            return 0;
        }
    }
    start = Perf_NowMs();
    while (!done && Perf_NowMs() - start < pMax_ms) {
        while (Udp_Next(host, &e)) {
            connected += e.type == eUdp_connected;
            if (e.type == eUdp_packet && e.size >= 3) {
                int from = e.data[0];
                int n = e.data[1] << 8 | e.data[2];

                if (e.guaranteed) {
                    in_order &= next[0][from]++ == n;
                } else {
                    once &= !fast[0][from][n]++;
                }
                for (i = 0; i < 16; i++) { // on to the others
                    if (i != e.peer && Udp_Connected(host, i)) {
                        Udp_Send(host, i, e.data, e.size, e.guaranteed);
                    }
                }
            }
        }
        for (k = 0; k < CLIENTS; k++) {
            while (Udp_Next(client[k], &e)) {
                if (e.type == eUdp_packet && e.size >= 3) {
                    int from = e.data[0];
                    int n = e.data[1] << 8 | e.data[2];

                    if (e.guaranteed) {
                        in_order &= next[k + 1][from]++ == n;
                    } else {
                        once &= !fast[k + 1][from][n]++;
                        fast_got++;
                    }
                }
                if (e.type == eUdp_disconnected) {
                    Expect(0, "nobody loses the connection");
                    pMax_ms = 0.0;
                }
            }
        }
        if (connected == CLIENTS && sent < MESSAGES && Perf_NowMs() >= next_send) {
            next_send = Perf_NowMs() + EVERY;
            for (k = 0; k < CLIENTS; k++) {
                Put(m, k + 1, sent);
                Udp_Send(client[k], up[k], m, 3 + sent % 250, 1);
                Udp_Send(client[k], up[k], m, 100, 0);
            }
            sent++;
        }
        done = sent == MESSAGES;
        for (i = 0; i <= CLIENTS; i++) {
            for (k = 1; k <= CLIENTS; k++) {
                done &= i == k || next[i][k] == MESSAGES;
            }
        }
        Udp_Wait(host, 1);
    }
    for (k = 0; k < CLIENTS; k++) {
        tUdp_stats s;

        Udp_Stats(client[k], up[k], &s);
        ping += s.ping / CLIENTS;
    }
    Expect(connected == CLIENTS, "all five connect");
    Expect(done, "all guaranteed messages arrive in time");
    Expect(in_order, "guaranteed messages arrive once and in order");
    Expect(once, "no fast message twice");
    Expect(pLoss > 0.0 || pJitter > 0 || fast_got > CLIENTS * (CLIENTS - 1) * MESSAGES * 9 / 10, "without loss nearly all fast ones arrive");
    Expect(fast_got > CLIENTS * (CLIENTS - 1) * MESSAGES * 2 / 5, "some fast ones arrive on a bad connection too");
    printf("net test: lag %d jitter %d loss %.0f%%: all there after %.1f s, ping %d, fast ones that arrived %d%%\n", pLag, pJitter, pLoss, (Perf_NowMs() - start) / 1000.0,
        ping, fast_got * 100 / (CLIENTS * (CLIENTS - 1) * MESSAGES));
    // saying goodbye: the reason arrives
    for (k = 0; k < CLIENTS; k++) {
        Udp_Disconnect(client[k], up[k], 7 + k);
    }
    start = Perf_NowMs();
    while (gone < CLIENTS && Perf_NowMs() - start < 15000.0) {
        for (k = 0; k < CLIENTS; k++) {
            while (Udp_Next(client[k], &e)) {
            }
        }
        while (Udp_Next(host, &e)) {
            if (e.type == eUdp_disconnected) {
                gone++;
                Expect(pLoss > 0.0 || e.reason >= 7, "the reason of a disconnect arrives");
            }
        }
        Udp_Wait(host, 1);
    }
    Expect(gone == CLIENTS, "the host hears that they left");
    for (k = 0; k < CLIENTS; k++) {
        Udp_Close(client[k]);
    }
    Udp_Close(host);
    Udp_Worsen(0, 0, 0.0);
    return done;
}

static void Loose(void) {
    tUdp_error error;
    tUdp* a = Udp_Open(0, 4, &error);
    tUdp* b = Udp_Open(0, 1, &error);
    tUdp* c;
    tUdp_event e;
    char address[UDP_ADDRESS_TEXT];
    static const unsigned char question[] = { 0xff, 'q' };
    static const unsigned char answer[] = { 0xff, 'a', 1, 2, 3 };
    static const unsigned char junk[] = { 0x00, 0x01, 0x80, 0x12, 0x99, 0x01, 0x02 };
    int got = 0;
    int i;

    Expect(a != NULL && b != NULL, "open two ends");
    if (a == NULL || b == NULL) {
        return;
    }
    c = Udp_Open(Udp_Port(a), 4, &error);
    Expect(c == NULL && error == eUdp_error_port_taken, "a port that is taken is reported");
    snprintf(address, sizeof(address), "127.0.0.1:%d", Udp_Port(a));
    Expect(!Udp_SendLoose(b, "nonsense:99999999", 1, question, sizeof(question)) && !Udp_SendLoose(b, "127.0.0.1:", 1, question, sizeof(question))
            && Udp_Connect(b, "", 1) < 0,
        "a wrong address is refused");
    Udp_SendLoose(b, address, 1, junk, sizeof(junk));
    Udp_SendLoose(b, address, 1, question, sizeof(question));
    for (i = 0; i < 500 && !got; i++) {
        while (Udp_Next(a, &e)) {
            Expect(e.type == eUdp_loose && e.size == 2 && e.data[1] == 'q', "the question arrives as it was sent");
            Udp_SendLoose(a, e.address, 1, answer, sizeof(answer));
        }
        while (Udp_Next(b, &e)) {
            got = e.type == eUdp_loose && e.size == 5 && memcmp(e.data, answer, 5) == 0 && strcmp(e.address, address) == 0;
        }
        Udp_Wait(b, 1);
    }
    Expect(got, "the answer comes back, without a connection");
    Udp_Close(a);
    Udp_Close(b);
}

int Udp_Test(void) {
    int lag, jitter, loss;

    setvbuf(stdout, NULL, _IONBF, 0);
    if (sscanf(getenv("DETHRACE_NET_TEST"), "%d,%d,%d", &lag, &jitter, &loss) == 3) { // one connection of your own choice
        Round(lag, jitter, loss, 120000.0);
        return !gFailed;
    }
    Loose();
    Round(0, 0, 0.0, 10000.0);
    Round(50, 15, 1.0, 20000.0);
    Round(150, 50, 3.0, 30000.0);
    Round(250, 100, 5.0, 40000.0);
    Round(100, 50, 15.0, 60000.0);
    printf("net test: udp %s\n", gFailed ? "FAILED" : "ok");
    return !gFailed;
}
