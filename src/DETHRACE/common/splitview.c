#include "splitview.h"
#include "displays.h"
#include "globvars.h"
#include "grafdata.h"
#include "graphics.h"
#include "harness/camtune.h"
#include "harness/lab.h"
#include "pd/sys.h"
#include "pedestrn.h"
#include "powerup.h"
#include "pratcam.h"
#include "spark.h"
#include "split.h"
#include "trig.h"
#include "view.h"
#include "weather.h"
#include <limits.h>

// dethrace-wide: one picture per player, and the cockpit on a wide screen

// Added by dethrace (widescreen, after TRPB's dethrace-slop-pack)
//
// Where to draw the cockpit image horizontally.
//
// A widened (21:9) cockpit is not symmetric. Only the forward view has new art on
// both sides; a side view has the original 4:3 artwork flush against one edge and
// the invented rest of the cabin extending away from it. So each side view is
// anchored against the edge its original artwork occupies, leaving the reserve the
// original game left there (cock_margin_x). cockpit_pixel_width is 0 for a car
// whose cockpit was not widened, which keeps the plain centred 4:3 placement.
int CockpitDestX(void) {
    int phys_width = gGraf_specs[gGraf_spec_index].phys_width;
    int cock_width = gProgram_state.current_car.cockpit_pixel_width;

    if (cock_width <= 0) {
        return -gCurrent_graf_data->cock_margin_x + WsScreenOffsetX();
    }
    switch (gProgram_state.cockpit_image_index) {
    case 1: // left view: original artwork is flush with the image's right edge
        return phys_width - cock_width + gCurrent_graf_data->cock_margin_x;
    case 2: // right view: flush left, which is the original game's own formula
        return -gCurrent_graf_data->cock_margin_x;
    default: // forward view: new art on both sides, so centre it
        return (phys_width - cock_width) / 2;
    }
}

// Added by dethrace (widescreen, after TRPB's dethrace-slop-pack)
// How far right the game's 4:3 canvas sits on a wider screen. 0 at 4:3.
int WsScreenOffsetX(void) {
    return (gGraf_specs[gGraf_spec_index].phys_width - gGraf_specs[gGraf_spec_index].total_width) / 2;
}

// dethrace-wide: a frame is made in four steps: everything moves once (UpdateForDrawing), then each view (DrawView) and what lies on top
// of it (DrawHud) is drawn, and at last the frame is shown. The original does it all in RenderAFrame.
void UpdateForDrawing(tU32 the_time) {
#ifdef DETHRACE_FIX_BUGS
    int i;
#endif

    if (!gAction_replay_mode) {
        CalculateWobblitude(the_time);
    }
#ifdef DETHRACE_FIX_BUGS
    View_WorldMoved();
    WeatherUpdate(&gCamera_to_world);
    WeatherFall();
    WeatherSeatMoved(&gCamera_to_world);
    // in this order: they take the game's random numbers one after the other
    UpdateSmoke(gFrame_period);
    UpdateSparks(gFrame_period);
    UpdateProximityRays();
    MungeItCars();
    if (!gMap_mode && (!gAction_replay_mode || gAR_fudge_headups)) {
        if (!Split_On()) {
            UpdatePratcam(the_time);
        }
        UpdateHeadups(the_time);
        UpdatePowerupIcons(the_time);
    }
    if (Split_On()) {
        for (i = 1; i < gSeat_count; i++) {
            Seat_Enter(i);
            CalculateWobblitude(the_time);
            WeatherUpdate(&gCamera_to_world);
            WeatherSeatMoved(&gCamera_to_world);
            UpdateHeadups(the_time);
            Seat_Leave();
        }
    }
#endif
}

// Everything that is seen of the race: one view, or one for each player at this computer
void DrawViews(tU32 the_time) {
#ifdef DETHRACE_FIX_BUGS
    int i;

    if (Split_On()) {
        for (i = 0; i < gSeat_count; i++) {
            if (Seat_IsGone(i)) {
                continue;
            }
            Split_Begin(i);
            View_Begin();
            DrawView(the_time);
            View_End();
            DrawHud(the_time);
            Split_End();
        }
        Split_DrawRest(the_time);
        return;
    }
    View_Begin();
#endif
    DrawView(the_time);
#ifdef DETHRACE_FIX_BUGS
    View_End();
#endif
    DrawHud(the_time);
}

#ifdef DETHRACE_FIX_BUGS

// For testing (setting draw_times): the frame's picture is drawn again and again, now and then from somewhere else. Nothing of that may be
// seen: not in the last picture, which is the real one, and not in the speed of anything.
void DrawAgain(tU32 the_time) {
    int i;
    br_matrix34 old_camera;
    br_matrix34 old_camera_to_world;
    float old_angle;

    for (i = (int)gCamTune.draw_times - 1; i > 0; i--) {
        if (Split_On()) {
            DrawViews(the_time);
#ifdef DETHRACE_PLATFORM_LAB
            Lab_Drawn(gBack_screen, 0);
#endif
            continue;
        }
        if (i % 2 != 0) {
            DrawView(the_time);
        } else {
            old_camera = gCamera->t.t.mat;
            old_camera_to_world = gCamera_to_world;
            old_angle = gCamera_to_horiz_angle;
            BrMatrix34PreTranslate(&gCamera->t.t.mat, 0.3f, 0.5f, 0.4f);
            BrMatrix34PreRotateY(&gCamera->t.t.mat, BR_ANGLE_DEG(130));
            BrActorToActorMatrix34(&gCamera_to_world, gCamera, gUniverse_actor);
            gCamera_to_horiz_angle = FastScalarArcTan2(gCamera_to_world.m[2][1], gCamera_to_world.m[1][1]);
            View_Begin();
            DrawView(the_time);
            View_End();
            gCamera->t.t.mat = old_camera;
            gCamera_to_world = old_camera_to_world;
            gCamera_to_horiz_angle = old_angle;
        }
        DrawHud(the_time);
#ifdef DETHRACE_PLATFORM_LAB
        if (i % 2 != 0) {
            Lab_Drawn(gBack_screen, 0);
        }
#endif
    }
}

#endif
