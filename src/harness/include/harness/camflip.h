#ifndef HARNESS_CAMFLIP_H
#define HARNESS_CAMFLIP_H

/*
 * dethrace-wide: the camera's way to the other side of the car when the car starts to reverse, or to go forwards again, in two stages
 * (game controller only). Stage 1 brings the camera quickly through most of the way, there it waits until the car has gone further, then
 * stage 2 does the rest. The speed always changes softly, also when the car stops half way.
 * All angles in degrees, all numbers are live settings (group 'flip', see harness/camtune.c). The steps do not depend on the frame rate.
 */

typedef enum {
    eCamFlip_off = 0,
    eCamFlip_stage1 = 1,
    eCamFlip_waiting = 2,
    eCamFlip_stage2 = 3
} tCam_flip_stage;

typedef struct tCam_flip {
    int stage;
    int side;          /* +1 or -1: the way round */
    int forward;       /* 1 = back behind the car (flip_forward_ settings), 0 = to the front (flip_reverse_ settings) */
    int paused;        /* the car stopped: the camera stops softly and waits */
    double left;       /* what is left to the new side, in the direction of side */
    double velocity;   /* degrees per ms, + = to a larger heading */
    double metres;     /* how far the car has gone since the camera reached the end of stage 1 */
    double waited_ms;  /* how long the car has driven on since then */
} tCam_flip;

extern tCam_flip gCamFlip;

/* pForward: 1 = the car goes forwards again. pGap: from where the camera looks to where it shall look in the end, -180..180 */
void CamFlip_Start(int pForward, double pGap);
/* One frame. pGap as above, measured again; pMetres = the way of the car in this frame, pSpeed its speed (speedo units). Returns the turn of the camera in degrees.
   When the camera has arrived the stage is eCamFlip_off. */
double CamFlip_Step(double pGap, double pMs, double pMetres, double pSpeed, int pPaused);
void CamFlip_Cancel(void);

#endif
