#ifndef HARNESS_SECRET_H
#define HARNESS_SECRET_H

/* dethrace-wide: numbers nobody can guess, and the proof that somebody knows a password without saying it. */

#define SECRET_SALT 16
#define SECRET_SIZE 32

/* From the system, not from the clock and not from the game's random numbers. 0 = it has none */
int Secret_Random(void* pData, int pSize);

/* Takes some milliseconds on purpose: whoever has listened to a proof and tries passwords pays them for every try */
void Secret_Key(const char* pPassword, const unsigned char* pSalt, unsigned char* pKey);

/* Of the key and the question (SECRET_SALT bytes, new every time) */
void Secret_Proof(const unsigned char* pKey, const unsigned char* pQuestion, unsigned char* pProof);
int Secret_Same(const unsigned char* pProof, const unsigned char* pOther);

/* Part of DETHRACE_NET_TEST=1. 1 = everything is right */
int Secret_Test(void);

#endif
