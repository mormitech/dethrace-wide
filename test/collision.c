#include "common/car.h"
#include "test.h"

#include <string.h>

// Two cars touch. The error of 1.2.2: with 8 points already found, there was one more written behind the end of both lists

#define ROOM 4 // pairs of points in the list
#define UNTOUCHED 12345.0f

static tCollision_info gCars[2];
static br_vector3 gPoints[2 * ROOM + 4]; // the last ones are behind the end, for this test
static br_vector3 gNormals[2 * ROOM + 4];

static void Box(tCollision_info* pCar) {

    memset(pCar, 0, sizeof(*pCar));
    BrVector3Set(&pCar->bounds[1].min, -1.0f, -1.0f, -1.0f);
    BrVector3Set(&pCar->bounds[1].max, 1.0f, 1.0f, 1.0f);
    BrMatrix34Identity(&pCar->oldmat);
}

static void Fill(void) {
    int i;

    for (i = 0; i < 2 * ROOM + 4; i++) {
        BrVector3Set(&gPoints[i], UNTOUCHED, UNTOUCHED, UNTOUCHED);
        BrVector3Set(&gNormals[i], UNTOUCHED, UNTOUCHED, UNTOUCHED);
    }
}

// How many of the entries from pFrom on were written
static int Written(int pFrom) {
    int count = 0;
    int i;

    for (i = pFrom; i < 2 * ROOM + 4; i++) {
        count += gPoints[i].v[0] != UNTOUCHED || gNormals[i].v[0] != UNTOUCHED;
    }
    return count;
}

void Test_Collision(void) {
    br_matrix34 now;
    br_matrix34 before;
    br_matrix34 same;
    int found;
    int room;

    // The second car came from the right, and one side of it is now inside the first one
    Box(&gCars[0]);
    Box(&gCars[1]);
    BrMatrix34Translate(&now, 1.5f, 0.1f, 0.1f);
    BrMatrix34Translate(&before, 3.0f, 0.1f, 0.1f);
    BrMatrix34Identity(&same);
    BrMatrix34Copy(&gCars[1].oldmat, &before);

    Fill();
    found = FacePointCarCarCollide(&gCars[0], &gCars[1], &now, &before, &same, gPoints, gNormals, ROOM, 0);
    CHECK(found > 0 && found <= ROOM); // they do touch: without this, the checks below would say nothing
    CHECK(Written(0) == 2 * found);
    for (room = found; room >= 0; room--) {
        Fill();
        CHECK(FacePointCarCarCollide(&gCars[0], &gCars[1], &now, &before, &same, gPoints, gNormals, room, 0) == room);
        CHECK(Written(2 * room) == 0);
    }
    Fill();
    CHECK(GetEdgeEdgeCollisions(&gCars[0].bounds[1], &gCars[1].bounds[1], &now, &now, &before, &before, &same, gPoints, gNormals, 0) == 0);
    CHECK(Written(0) == 0);
}
