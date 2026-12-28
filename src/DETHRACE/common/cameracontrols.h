#ifndef CAMERACONTROLS_H
#define CAMERACONTROLS_H

// dethrace-wide: the camera on the controller, for controls.c

#include "dr_types.h"

// cameracontrols.c
void PollStickYaw(tU32 pTime_difference, int pSwirl_mode);
void PollStickPitch(tU32 pTime_difference);
void LoadCameraZoom(void);
void SaveCameraZoom(void);
void LookBackFromCockpit(void);

#endif
