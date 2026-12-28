#ifndef DEVPARTS_H
#define DEVPARTS_H

// dethrace-wide: what the parts of the controller's wheel share. The rest of the game uses devroster.h

#include "dr_types.h"

#define ROSTER_PI 3.14159265358979f

// devicons.c
int Dev_NearestColour(int pR, int pG, int pB);
void Dev_PutPixel(int pX, int pY, int pColour);
void Dev_FillBox(int pX, int pY, int pW, int pH, int pColour);
void Dev_DimSpan(int pLeft, int pRight, int pY, int pTimes);
int Dev_FontHeight(int pFont);
int Dev_TextWidth(int pFont, const char* pText);
void Dev_DrawText(int pFont, int pX, int pY, const char* pText);
void Dev_DrawPlate(int pCentre_x, int pY, int pW, int pH, int pFill, int pBorder, int pThickness);
void Dev_DrawSnowflakeIcon(int pCx, int pCy, int pSize, int pThickness, int pColour);
void Dev_DrawRainIcon(int pCx, int pCy, int pSize, int pThickness, int pColour);
void Dev_DrawFpsIcon(int pCx, int pCy, int pSize, int pOn);
void Dev_DrawVsyncIcon(int pCx, int pCy, int pSize, int pOn);
void Dev_DrawDriveIcon(int pCx, int pCy, int pSize);
void Dev_DrawPowerIcon(int pCx, int pCy, int pSize, int pIndex);
void Dev_DrawBadge(int pCx, int pCy, int pRadius, int pThickness, int pFill, int pBorder);

// devhand.c
void Dev_DrawPointer(int pCx, int pCy, int pRadius, int pScale);

// devroster.c
extern int gRoster_selected; // the slot the pointer is at, -1 = no pointer (the stick is not touched): releasing LB then does nothing
extern float gRoster_angle;  // where the pointer is on the ring: 0 = up, clockwise, radians
// 0 for what this player does not get: the weather is only for developers
int Dev_ItemIsThere(int pIndex);

#endif
