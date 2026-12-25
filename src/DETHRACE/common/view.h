#ifndef VIEW_H
#define VIEW_H

#include "dr_types.h"

// dethrace-wide: drawing the world from several cameras in one frame (docs/MULTIPLAYER.md, "Moving and drawing").
// The world is moved once per frame, with everything that depends on the camera done for the camera of seat 0. Between View_Begin and View_End
// these things are as the active seat's camera sees them: what is turned towards the camera, which cars are visible and in how much detail.
// Nothing may move the world in between.

// Seat 0 has the camera it had when the world was moved. Call it once per frame, before the first view.
void View_WorldMoved(void);
void View_Begin(void);
void View_End(void);

// Between the two: remember these bytes, View_End puts them back
void View_Keep(void* pWhere, size_t pSize);

#endif
