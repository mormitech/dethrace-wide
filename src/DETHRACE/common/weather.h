#ifndef _WEATHER_H_
#define _WEATHER_H_

#include "dr_types.h"

// Weather added by dethrace-wide. Particles live in the 3D world, in boxes that travel with the camera, see weather.c.

enum { eWeather_none,
    eWeather_snow,
    eWeather_rain };

extern int gWeather; // what falls now

// Changes the weather.
void WeatherSet(int pWeather);

// Looks for roofs, bridges and tunnels around the camera, a few rays per frame. Call it once per frame, outside the scene rendering.
void WeatherUpdate(br_matrix34* pCamera_to_world);

// Draws the weather into the 3D view, tested against the depth buffer. Call it after RenderSparks (it uses gCameraToScreen).
void WeatherRender(br_pixelmap* pRender_screen, br_pixelmap* pDepth_buffer, br_actor* pCamera, br_matrix34* pCamera_to_world);

#endif
