#ifndef NETCODEC_H
#define NETCODEC_H

// dethrace-wide: how the messages of the game look on the way to another computer. The structures in dr_types.h differ between compilers and systems, so
// nothing is copied out of or into the memory as it lies: every value is written on its own, lowest byte first, and checked when it is read. A message that
// does not fit is refused as a whole; nothing in it reaches the game.

#include "dr_types.h"

#define NET_PROTOCOL 5 // counts up whenever what is written here changes

typedef struct tCodec {
    tU8* data;
    int size;
    int at;
    int writing;
    int bad; // there was no room, not enough data, or a value that cannot be
} tCodec;

// Into pData. What does not fit sets c->bad, nothing is written past pSize
void Codec_StartWriting(tCodec* c, void* pData, int pSize);
// The same calls then read. pData is not changed
void Codec_StartReading(tCodec* c, const void* pData, int pSize);
int Codec_Done(const tCodec* c); // reading: everything was read and nothing was wrong

// Each writes the value or reads it, whichever the codec was started for
void Codec_U8(tCodec* c, tU8* p);
void Codec_U16(tCodec* c, tU16* p);
void Codec_U32(tCodec* c, tU32* p);
void Codec_Int(tCodec* c, int* p, int pLowest, int pHighest); // as many bytes as the range needs
void Codec_Float(tCodec* c, float* p);
void Codec_Text(tCodec* c, char* p, int pSize); // pSize: of the buffer. Reading leaves only characters that can be drawn

// One message content. Writing: pSize is the room it takes in the message (contents_size), or 0 for all of it. Reading: pContents has room for any.
void Codec_Contents(tCodec* c, tNet_contents* pContents, int pSize);

// What a computer that is not the host may say. pWho: the player it is about, 0 if it is the sender or nobody
int Codec_ClientMaySay(const tNet_contents* pContents, tPlayer_ID* pWho);
// Must arrive; otherwise the next one of its kind says it anew
int Codec_NeedsGuarantee(tNet_message_type pType);

// Part of DETHRACE_NET_TEST=1. 1 = everything is right
int NetCodec_Test(void);
tU32 NetCodec_RandomContents(tNet_contents* pContents); // for the attack test in netonline.c

#endif
