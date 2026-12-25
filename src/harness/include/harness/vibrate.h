#ifndef HARNESS_VIBRATE_H
#define HARNESS_VIBRATE_H

/* dethrace-wide: controller vibration. The strengths and times are live settings (gCamTune, group vibration). Call these only while the
   controller is the active device. A weaker vibration never cuts off a stronger one that is still running.
   pSeat: the player (0..3), pDevice: their controller (harness/devices.h). The game calls these through common/seatinput.c. */

/* the player's own car hit a pedestrian: light and short */
void Vibrate_Pedestrian(int pSeat, int pDevice);
/* the player's own car crashed into a wall, another car or an object. pMph = how much the crash changed the car's speed */
void Vibrate_Crash(int pSeat, int pDevice, double pMph);

#endif
