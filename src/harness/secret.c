// dethrace-wide: the password of a network game: it is never sent, only the proof of knowing it (SHA-256, HMAC)

#ifdef _WIN32
#define _CRT_RAND_S
#endif
#include "harness/secret.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned int u32; /* 32 bits everywhere we run */

#define ROUNDS 20000

int Secret_Random(void* pData, int pSize) {
#ifdef _WIN32
    unsigned char* p = pData;
    unsigned int value;
    int i;

    for (i = 0; i < pSize; i++) {
        if (rand_s(&value) != 0) {
            return 0;
        }
        p[i] = (unsigned char)(value >> 11);
    }
    return 1;
#else
    FILE* f = fopen("/dev/urandom", "rb");
    int ok = 0;

    if (f != NULL) {
        setvbuf(f, NULL, _IONBF, 0);
        ok = fread(pData, 1, pSize, f) == (size_t)pSize;
        fclose(f);
    }
    return ok;
#endif
}

/* SHA-256 (FIPS 180-4), for short things */

static const u32 K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

#define TURN(x, n) ((x) >> (n) | (x) << (32 - (n)))

static void Block(u32* h, const unsigned char* p) {
    u32 w[64], s[8], a, b;
    int i;

    for (i = 0; i < 16; i++) {
        w[i] = (u32)p[4 * i] << 24 | (u32)p[4 * i + 1] << 16 | (u32)p[4 * i + 2] << 8 | p[4 * i + 3];
    }
    for (; i < 64; i++) {
        a = w[i - 15];
        b = w[i - 2];
        w[i] = w[i - 16] + (TURN(a, 7) ^ TURN(a, 18) ^ a >> 3) + w[i - 7] + (TURN(b, 17) ^ TURN(b, 19) ^ b >> 10);
    }
    memcpy(s, h, sizeof(s));
    for (i = 0; i < 64; i++) {
        a = s[7] + (TURN(s[4], 6) ^ TURN(s[4], 11) ^ TURN(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + K[i] + w[i];
        b = (TURN(s[0], 2) ^ TURN(s[0], 13) ^ TURN(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        memmove(s + 1, s, 7 * sizeof(u32));
        s[4] += a;
        s[0] = a + b;
    }
    for (i = 0; i < 8; i++) {
        h[i] += s[i];
    }
}

static void Hash(const unsigned char* pData, int pSize, unsigned char* pHash) {
    u32 h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    unsigned char end[128];
    int rest, i;

    for (rest = pSize; rest >= 64; rest -= 64, pData += 64) {
        Block(h, pData);
    }
    memset(end, 0, sizeof(end));
    memcpy(end, pData, rest);
    end[rest] = 0x80;
    i = rest < 56 ? 64 : 128;
    end[i - 1] = (unsigned char)(pSize << 3);
    end[i - 2] = (unsigned char)(pSize >> 5);
    end[i - 3] = (unsigned char)(pSize >> 13);
    Block(h, end);
    if (i == 128) {
        Block(h, end + 64);
    }
    for (i = 0; i < SECRET_SIZE; i++) {
        pHash[i] = (unsigned char)(h[i >> 2] >> (24 - 8 * (i & 3)));
    }
}

/* HMAC (RFC 2104). The key has SECRET_SIZE bytes, the data at most 64 */
static void Signed(const unsigned char* pKey, const unsigned char* pData, int pSize, unsigned char* pHash) {
    unsigned char inner[128], outer[64 + SECRET_SIZE];
    int i;

    for (i = 0; i < 64; i++) {
        inner[i] = (unsigned char)((i < SECRET_SIZE ? pKey[i] : 0) ^ 0x36);
        outer[i] = (unsigned char)((i < SECRET_SIZE ? pKey[i] : 0) ^ 0x5c);
    }
    memcpy(inner + 64, pData, pSize);
    Hash(inner, 64 + pSize, outer + 64);
    Hash(outer, sizeof(outer), pHash);
}

void Secret_Key(const char* pPassword, const unsigned char* pSalt, unsigned char* pKey) {
    unsigned char password[SECRET_SIZE], step[SECRET_SIZE];
    int i, k;

    Hash((const unsigned char*)pPassword, (int)strlen(pPassword), password);
    Signed(password, pSalt, SECRET_SALT, step);
    memcpy(pKey, step, SECRET_SIZE);
    for (i = 1; i < ROUNDS; i++) {
        Signed(password, step, SECRET_SIZE, step);
        for (k = 0; k < SECRET_SIZE; k++) {
            pKey[k] ^= step[k];
        }
    }
}

void Secret_Proof(const unsigned char* pKey, const unsigned char* pQuestion, unsigned char* pProof) {
    Signed(pKey, pQuestion, SECRET_SALT, pProof);
}

int Secret_Same(const unsigned char* pProof, const unsigned char* pOther) {
    int i, different = 0;

    for (i = 0; i < SECRET_SIZE; i++) { /* always all: how long it takes says nothing */
        different |= pProof[i] ^ pOther[i];
    }
    return different == 0;
}

int Secret_Test(void) {
    static const char* const text[] = { "", "abc", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq" };
    static const unsigned char begin[][4] = { { 0xe3, 0xb0, 0xc4, 0x42 }, { 0xba, 0x78, 0x16, 0xbf }, { 0x24, 0x8d, 0x6a, 0x61 } };
    static const unsigned char end[] = { 0x55, 0xad, 0xc1 };
    /* RFC 4231 has no key of 32 bytes; this one was made with Python's hmac: key 00 01 .. 1f, data "what do ya want" + 0 */
    static const unsigned char hmac[] = { 0x15, 0x54, 0xd9, 0x34, 0x7e, 0x0f, 0x62, 0x30 };
    unsigned char salt[SECRET_SALT], other[SECRET_SALT], a[SECRET_SIZE], b[SECRET_SIZE], key[SECRET_SIZE];
    int i, ok = 1;

    for (i = 0; i < 3; i++) {
        Hash((const unsigned char*)text[i], (int)strlen(text[i]), a);
        ok &= memcmp(a, begin[i], 4) == 0 && a[SECRET_SIZE - 1] == end[i];
    }
    for (i = 0; i < SECRET_SIZE; i++) {
        key[i] = (unsigned char)i;
    }
    Secret_Proof(key, (const unsigned char*)"what do ya want", a);
    ok &= memcmp(a, hmac, sizeof(hmac)) == 0;
    ok &= Secret_Random(salt, sizeof(salt)) && Secret_Random(other, sizeof(other)) && memcmp(salt, other, sizeof(salt)) != 0;
    Secret_Key("password", salt, key);
    Secret_Proof(key, other, a);
    Secret_Proof(key, other, b);
    ok &= Secret_Same(a, b);
    Secret_Key("passwore", salt, key);
    Secret_Proof(key, other, b);
    ok &= !Secret_Same(a, b);
    printf("net test: password %s\n", ok ? "ok" : "FAILED");
    return ok;
}
