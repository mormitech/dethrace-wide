#ifndef CAMERACONTROLS_H
#define CAMERACONTROLS_H

// dethrace-wide: the camera on the controller, for controls.c

#include "dr_types.h"

// cameracontrols.c
void PollStickYaw(tU32 pTime_difference, int pSwirl_mode);
void PollStickPitch(tU32 pTime_difference);
// Every frame, for the active seat. pOwn_change: the player has just changed the distance. pMay_load: not while the camera circles or in a replay
void RememberCameraZoom(tU32 pTime_difference, int pOwn_change, int pMay_load);
// One line of the file: name=distance. The other lines stay. 0 = there is none
int CameraZoom_Read(const char* pPath, const char* pName, float* pZoom);
void CameraZoom_Write(const char* pPath, const char* pName, float pZoom);
void LookBackFromCockpit(void);

#endif
