#include "harness/camtune.h"
#include "test.h"

#include <stddef.h>

// The camera's settings, by name

void Test_CamTune(void) {
    const tCam_param* p;
    double applied;
    int i;

    CamTune_Reset(NULL);
    CHECK(CamTune_Changed() == 0);
    CHECK(CamTune_At(0) != NULL);
    // Every default is allowed, and every name finds its own setting
    for (i = 0; (p = CamTune_At(i)) != NULL; i++) {
        CHECK(p->def >= p->min && p->def <= p->max);
        CHECK(CamTune_Find(p->name) == p);
    }
    CHECK(CamTune_Find("no_such_setting") == NULL);
    CHECK(!CamTune_Set("no_such_setting", 1.0, &applied));

    p = CamTune_Find("stick_yaw_speed");
    CHECK(p != NULL);
    CHECK(CamTune_Set("stick_yaw_speed", p->max + 1000.0, &applied)); // too much: as much as is allowed
    CHECK_NEAR(applied, p->max, 0.0001);
    CHECK_NEAR(gCamTune.stick_yaw_speed, p->max, 0.0001);
    CHECK(CamTune_Changed() == 1);
    CamTune_Reset("stick_yaw_speed");
    CHECK(CamTune_Changed() == 0);
}
