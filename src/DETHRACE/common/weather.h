#ifndef _WEATHER_H_
#define _WEATHER_H_

#include "dr_types.h"

// Weather added by dethrace-wide. Particles live in the 3D world, in boxes that travel with the camera, see weather.c.

enum { eWeather_none,
    eWeather_snow,
    eWeather_rain };

extern int gWeather; // what falls now

// Changes the weather, for the whole race: every player sees the same.
void WeatherSet(int pWeather);

// From the host: this is the weather
void WeatherIs(int pWeather);

// Looks for roofs, bridges and tunnels around the camera, a few rays per frame. Call it once per frame and
// player, outside the scene rendering.
void WeatherUpdate(br_matrix34* pCamera_to_world);

// Lets the flakes and drops fall on. Once per frame, however many players there are.
void WeatherFall(void);

// Notes how fast the active seat's camera moves. Once per frame and player, after WeatherFall. WeatherRender only draws.
void WeatherSeatMoved(br_matrix34* pCamera_to_world);

// Draws the weather into the 3D view, tested against the depth buffer. Call it after RenderSparks (it uses gCameraToScreen).
void WeatherRender(br_pixelmap* pRender_screen, br_pixelmap* pDepth_buffer, br_actor* pCamera, br_matrix34* pCamera_to_world);

#ifdef DETHRACE_PLATFORM_LAB
void WeatherCoverReport(void); // LAB_DO=1:cover_0
#endif

#endif
