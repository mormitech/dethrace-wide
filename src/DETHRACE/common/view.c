// dethrace-wide: one world, several cameras (view.h). Everything that is changed for a camera is written down here and put back afterwards

#include "view.h"

#ifdef DETHRACE_FIX_BUGS

#include "brender.h"
#include "car.h"
#include "globvars.h"
#include "oil.h"
#include "pedestrn.h"
#include "skidmark.h"
#include "spark.h"
#include "world.h"

#include <stdlib.h>
#include <string.h>

static br_matrix34 gWorld_camera; // the one everything is turned to outside View_Begin and View_End
static int gView_changed;

// What was changed for the view: the address, the size, and the bytes that were there, one after the other
typedef struct {
    void* where;
    size_t size;
    size_t at; // in gKept_bytes
} tKept;

static tKept* gKept;
static int gKept_count;
static int gKept_room;
static char* gKept_bytes;
static size_t gKept_used;
static size_t gKept_size;

void View_WorldMoved(void) {
    gWorld_camera = gCamera_to_world;
}

void View_Keep(void* pWhere, size_t pSize) {
    void* p;

    if (gKept_count == gKept_room) {
        p = realloc(gKept, (gKept_room * 2 + 256) * sizeof(tKept));
        if (p == NULL) {
            abort(); // out of memory
        }
        gKept = p;
        gKept_room = gKept_room * 2 + 256;
    }
    if (gKept_used + pSize > gKept_size) {
        p = realloc(gKept_bytes, gKept_size * 2 + pSize + 65536);
        if (p == NULL) {
            abort(); // out of memory
        }
        gKept_bytes = p;
        gKept_size = gKept_size * 2 + pSize + 65536;
    }
    gKept[gKept_count].where = pWhere;
    gKept[gKept_count].size = pSize;
    gKept[gKept_count].at = gKept_used;
    memcpy(gKept_bytes + gKept_used, pWhere, pSize);
    gKept_used += pSize;
    gKept_count++;
}

void View_Begin(void) {
    gView_changed = memcmp(&gWorld_camera, &gCamera_to_world, sizeof(gWorld_camera)) != 0;
    if (!gView_changed) {
        return; // everything is right already: always so with one player
    }
    gKept_count = 0;
    gKept_used = 0;
    TurnGroovesToView();
    TurnPedestriansToView();
    TurnEffectsToView();
    ChooseCarsForView();
    MoveOilToView();
    MoveSkidsToView();
}

void View_End(void) {
    if (!gView_changed) {
        return;
    }
    // backwards, so that something kept twice gets its first value
    while (gKept_count > 0) {
        gKept_count--;
        memcpy(gKept[gKept_count].where, gKept_bytes + gKept[gKept_count].at, gKept[gKept_count].size);
    }
    gView_changed = 0;
}

#endif
