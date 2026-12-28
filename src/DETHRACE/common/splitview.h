#ifndef SPLITVIEW_H
#define SPLITVIEW_H

// dethrace-wide: the pictures of a split screen, for graphics.c

#include "dr_types.h"

// splitview.c
void UpdateForDrawing(tU32 the_time);
void DrawViews(tU32 the_time);
void DrawAgain(tU32 the_time);

// graphics.c
void DrawView(tU32 the_time);
void DrawHud(tU32 the_time);

#endif
