// From the right stick to degrees. The settings are set here, so that a new default does not break the test

#include "harness/camstick.h"
#include "harness/camtune.h"
#include "test.h"

static double Turn(double pInput, double pMs, double pFrame_ms) {
    double moved = 0.0;
    double t;

    for (t = 0.0; t < pMs - 0.001; t += pFrame_ms) {
        moved += CamStick_Step(eCamStick_yaw, pInput, pFrame_ms);
    }
    return moved;
}

void Test_CamStick(void) {
    float yaw;
    float pitch;
    double slow;
    double fast;

    gCamTune.stick_deadzone_shape = 0;
    gCamTune.stick_axis_lock = 0;
    gCamTune.stick_yaw_deadzone = gCamTune.stick_pitch_deadzone = 0.2;
    gCamTune.stick_yaw_full_at = gCamTune.stick_pitch_full_at = 0.8;

    CamStick_Filter(0.1, -0.2, &yaw, &pitch); // inside the dead zone
    CHECK(yaw == 0.0f && pitch == 0.0f);
    CamStick_Filter(0.5, -0.5, &yaw, &pitch);
    CHECK_NEAR(yaw, 0.5, 0.0001);
    CHECK_NEAR(pitch, -0.5, 0.0001);
    CamStick_Filter(-0.9, 1.0, &yaw, &pitch);
    CHECK_NEAR(yaw, -1.0, 0.0001);
    CHECK_NEAR(pitch, 1.0, 0.0001);

    gCamTune.stick_axis_lock = 0.5; // a push that is mostly sideways stays sideways
    CamStick_Filter(0.8, 0.3, &yaw, &pitch);
    CHECK_NEAR(yaw, 1.0, 0.0001);
    CHECK(pitch == 0.0f);

    gCamTune.stick_axis_lock = 0;
    gCamTune.stick_deadzone_shape = 1; // round: the middle of the stick gives nothing, and no division by 0
    CamStick_Filter(0.0, 0.0, &yaw, &pitch);
    CHECK(yaw == 0.0f && pitch == 0.0f);

    // Without easing: speed times time
    gCamTune.stick_yaw_curve = 0;
    gCamTune.stick_yaw_min_speed = 0;
    gCamTune.stick_yaw_speed = 100;
    gCamTune.stick_yaw_ease_in = gCamTune.stick_yaw_ease_out = 0;
    gCamTune.stick_yaw_max_accel = 0;
    gCamTune.stick_yaw_invert = 0;
    CamStick_Stop();
    CHECK_NEAR(Turn(0.5, 1000, 10), 50.0, 0.01);
    CHECK(CamStick_Moving(eCamStick_yaw));
    CHECK_NEAR(Turn(0.0, 100, 10), 0.0, 0.0001);
    CHECK(!CamStick_Moving(eCamStick_yaw));
    gCamTune.stick_yaw_invert = 1;
    CHECK_NEAR(Turn(0.5, 1000, 10), -50.0, 0.01);
    gCamTune.stick_yaw_invert = 0;

    // With easing: the same movement at 20 and at 250 frames per second
    gCamTune.stick_yaw_ease_in = 5;
    gCamTune.stick_yaw_ease_in_ms = 200;
    gCamTune.stick_yaw_ease_out = 5;
    gCamTune.stick_yaw_ease_out_ms = 300;
    CamStick_Stop();
    slow = Turn(1.0, 500, 50) + Turn(0.0, 500, 50);
    CHECK(!CamStick_Moving(eCamStick_yaw));
    CamStick_Stop();
    fast = Turn(1.0, 500, 4) + Turn(0.0, 500, 4);
    CHECK_NEAR(slow, fast, 0.01);
    CHECK(fast > 30.0 && fast < 65.0);

    CamStick_Stop();
    CamTune_Reset(NULL);
}
