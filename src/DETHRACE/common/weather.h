#ifndef _WEATHER_H_
#define _WEATHER_H_

// Weather added by mormiRace. Particles live in the 3D world, in boxes that travel with the camera, see weather.c.

#include "dr_types.h"

enum { eWeather_none,
    eWeather_snow,
    eWeather_rain };

extern int gWeather; // what falls now

// What falls on this track. pRoll: 0 to 99, by chance
int WeatherOfTrack(const char* pTrack_file, int pRoll);

// A new race has its own weather, by chance. In a network game the host's counts
void WeatherRaceBegins(void);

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
