#ifndef S3_S3_BRENDER_H
#define S3_S3_BRENDER_H

#include "s3.h"

#include "brender.h"

tS3_sound_source_ptr S3CreateSoundSourceBR(br_vector3* pPosition, br_vector3* pVelocity, tS3_outlet_ptr pBound_outlet);

void S3BindListenerPositionBRender(br_vector3* pos);
void S3BindListenerVelocityBRender(br_vector3* vel);
void S3BindListenerLeftBRender(br_vector3* left);

// dethrace-wide: several players with one pair of speakers. Every sound is played once, as the listener nearest to it hears it, and where it is to the
// left or the right of them counts half. With 0 listeners it is the one bound above, as in the original.
#define S3_LISTENERS 4
typedef struct tS3_listener {
    br_vector3 position;
    br_vector3 velocity;
    br_vector3 left;
    float side; // where their view is on the screen: -1 left, 0 middle, 1 right. Their sounds come a little from there
} tS3_listener;
void S3SetListeners(int pCount, const tS3_listener* pListeners);
// Only this listener hears the source (from 0); -1: the nearest
void S3SetSourceListener(tS3_sound_source_ptr pSource, int pListener);

#endif /* S3_S3_BRENDER_H */
