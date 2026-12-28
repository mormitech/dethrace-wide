// dethrace-wide: part of DETHRACE_NET_TEST=1. Every message goes there and back, and rubbish does no harm.

#include "globvars.h"
#include "harness/text.h"
#include "netcodec.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static int gCodec_failed;
static tU32 gCodec_random = 88172645u;

static void Expect(int pOk, const char* pWhat, int pType) {
    if (!pOk) {
        gCodec_failed = 1;
        printf("net test: FAIL: message %d: %s\n", pType, pWhat);
    }
}

static tU32 Random(void) {

    gCodec_random ^= gCodec_random << 13;
    gCodec_random ^= gCodec_random >> 17;
    gCodec_random ^= gCodec_random << 5;
    return gCodec_random;
}

// Something the codec lets through, of any type
tU32 NetCodec_RandomContents(tNet_contents* pContents) {
    static tU8 bytes[4096];
    tCodec c;
    int k;

    do {
        for (k = 0; k < 400; k++) {
            bytes[k] = (tU8)(Random() % 4 == 0 ? Random() : Random() % 4 == 0);
        }
        memset(bytes + 400, 0, sizeof(bytes) - 400);
        bytes[0] = (tU8)(Random() % 34);
        Codec_StartReading(&c, bytes, sizeof(bytes));
        Codec_Contents(&c, pContents, 0);
        for (k = 0; c.bad && k < 200; k++) {
            if (c.at > 1) {
                bytes[c.at - 1] = (tU8)(k % 3 == 0 ? Random() % 8 : 32 + Random() % 95);
            }
            Codec_StartReading(&c, bytes, sizeof(bytes));
            Codec_Contents(&c, pContents, 0);
        }
    } while (c.bad);
    return Random();
}

int NetCodec_Test(void) {
    static tU8 bytes[4096];
    static tU8 again[4096];
    static int seen[256];
    tNet_contents contents;
    tNet_contents back;
    tCodec c;
    tPlayer_ID who;
    int type;
    int i;
    int k;
    int size;
    int accepted = 0;
    int biggest = 0;

    // Random bytes: what is accepted must be the same after another trip, and must not be cut short
    for (i = 0; i < 3000000; i++) {
        size = 1 + Random() % (i % 8 == 0 ? 600 : 100);
        for (k = 0; k < size; k++) {
            bytes[k] = (tU8)(Random() % 4 == 0 ? Random() : Random() % 4 == 0); // many small ones, so that something passes the checks
        }
        bytes[0] = (tU8)(Random() % 34);
        Codec_StartReading(&c, bytes, size);
        Codec_Contents(&c, &contents, 0);
        // The long ones hardly ever come up by chance: another byte where it went wrong, until it fits
        for (k = 0; i % 100 == 0 && c.bad && k < 2000; k++) {
            if (c.at > 1) {
                bytes[c.at - 1] = (tU8)(k % 3 == 0 ? Random() % 8 : 32 + Random() % 95);
            }
            Codec_StartReading(&c, bytes, sizeof(bytes));
            Codec_Contents(&c, &contents, 0);
        }
        if (c.bad) {
            continue;
        }
        accepted++;
        type = contents.header.type;
        seen[type]++;
        size = c.at;
        biggest = size > biggest ? size : biggest;
        Codec_StartWriting(&c, again, sizeof(again));
        Codec_Contents(&c, &contents, type == NETMSGID_MECHANICS ? contents.header.contents_size : 0);
        Expect(!c.bad, "can be written again", type);
        Codec_StartReading(&c, again, c.at);
        Codec_Contents(&c, &back, 0);
        Expect(Codec_Done(&c), "is read as long as it was written", type);
        Codec_ClientMaySay(&back, &who);
        if (type != NETMSGID_PEDESTRIAN) {
            Expect(memcmp(&back, &contents, sizeof(back)) == 0, "comes back as it was", type);
        }
        if (gCodec_failed) {
            break;
        }
        if (i % 16 == 0) {
            size = c.at;
            for (k = 0; k < size; k++) {
                Codec_StartReading(&c, again, k);
                Codec_Contents(&c, &back, 0);
                Expect(c.bad, "too short is noticed", type);
            }
        }
    }
    Expect(biggest > 300, "long ones were tried", 0);
    for (type = 0; type < NETMSGID_NONE; type++) {
        Expect(type == NETMSGID_GUARANTEEREPLY ? seen[type] == 0 : seen[type] > 0, "was tried", type);
    }

    // A car as the game sends it: small, and exact enough
    memset(&contents, 0, sizeof(contents));
    contents.header.type = NETMSGID_MECHANICS;
    contents.data.mech.ID = 0x40000001;
    contents.data.mech.time = 123456;
    contents.data.mech.mat.row1.v[0] = 0.6f;
    contents.data.mech.mat.row1.v[2] = -0.8f;
    contents.data.mech.mat.row2.v[1] = 1.0f;
    contents.data.mech.mat.translation.v[0] = -512.123f;
    contents.data.mech.v.v[2] = -43.21f;
    contents.data.mech.omega.v[1] = 0.0123f;
    contents.data.mech.curvature = -1234;
    contents.data.mech.keys.joystick_acc = -1;
    contents.data.mech.keys.horn = 1;
    contents.data.mech.front = -2.5f;
    contents.data.mech.damage[11] = 99;
    Codec_StartWriting(&c, bytes, sizeof(bytes));
    Codec_Contents(&c, &contents, offsetof(tNet_message_mechanics_info, wheel_dam_offset));
    size = c.at;
    Codec_StartReading(&c, bytes, size);
    Codec_Contents(&c, &back, 0);
    type = NETMSGID_MECHANICS;
    Expect(Codec_Done(&c) && size < 90, "a car is small", type);
    Expect(back.header.contents_size == offsetof(tNet_message_mechanics_info, wheel_dam_offset), "without wheels", type);
#define NEAR(what, by) (back.data.mech.what - contents.data.mech.what < (by) && contents.data.mech.what - back.data.mech.what < (by))
    Expect(NEAR(mat.row1.v[0], 0.0001f) && NEAR(mat.row1.v[2], 0.0001f) && NEAR(mat.translation.v[0], 0.00001f), "place and heading", type);
    Expect(NEAR(v.v[2], 0.03f) && NEAR(omega.v[1], 0.00001f) && NEAR(front, 0.002f), "speeds", type);
    Expect(back.data.mech.curvature == -1234 && back.data.mech.keys.joystick_acc == -1 && back.data.mech.keys.horn && back.data.mech.damage[11] == 99, "the rest", type);

    // What cannot be must not get out either
    contents.data.mech.v.v[0] = contents.data.mech.v.v[1] / contents.data.mech.v.v[0];
    Codec_StartWriting(&c, bytes, sizeof(bytes));
    Codec_Contents(&c, &contents, 0);
    Expect(c.bad, "not a number is refused", type);

    memset(&contents, 0, sizeof(contents));
    contents.header.type = NETMSGID_HEADUP;
    Text_Copy(contents.data.headup.text, sizeof(contents.data.headup.text), "A\001B\377\370C%s");
    Codec_StartWriting(&c, bytes, sizeof(bytes));
    Codec_Contents(&c, &contents, 0);
    Codec_StartReading(&c, bytes, c.at);
    Codec_Contents(&c, &back, 0);
    Expect(Codec_Done(&c) && strcmp(back.data.headup.text, "A?BC%s") == 0, "text can be drawn", NETMSGID_HEADUP);

    printf("net test: codec %s: %d of 3000000 random messages were possible ones, a car takes %d bytes, the longest had %d\n", gCodec_failed ? "FAILED" : "ok", accepted, size, biggest);
    return !gCodec_failed;
}
