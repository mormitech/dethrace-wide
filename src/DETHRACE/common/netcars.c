// dethrace-wide: puts the news about far cars right (netcars.h): works out where the car is by now with the same physics, and hides small corrections

#include "netcars.h"
#include "brender.h"
#include "car.h"
#include "constants.h"
#include "globvars.h"
#include "globvrpb.h"
#include "netgame.h"
#include "session.h"
#include <math.h>
#include <string.h>

#define STEPS 32       // of 40 ms: older news than 1.2 s is taken as it is
#define EARLY 8        // messages that are for one of the next steps
#define TRACKS 48      // cars and things that move at a time
#define GLIDE_MS 90.0f // the picture is off by a third of the correction after this long
#define JUMP 12.0f     // metres: a bigger difference is not hidden, the car was somewhere else
#define JUMP_TURN 0.6f // cosine of the angle

typedef struct tMoment {
    tU32 time;
    br_matrix34 mat;
    br_vector3 v;
    br_vector3 omega;
} tMoment;

typedef struct tTrack {
    const tCollision_info* car;
    tU32 used; // race time
    tU32 newest;
    tMoment moments[STEPS];
    tNet_message_mechanics_info early[EARLY];
    int early_count;
    br_vector3 off;     // where the picture is, from the car (metres)
    br_matrix34 turned; // and how it is turned
    int gliding;
    tNet_car_stats stats;
} tTrack;

static tTrack gTracks[TRACKS];

extern tU32 gLast_mechanics_time;
extern int gFace_num__car;

void NetCars_Reset(void) {
    memset(gTracks, 0, sizeof(gTracks));
}

static tTrack* TrackOf(const tCollision_info* pCar, int pNew) {
    tTrack* oldest = &gTracks[0];
    int i;

    for (i = 0; i < TRACKS; i++) {
        if (gTracks[i].car == pCar) {
            return &gTracks[i];
        }
        if (oldest->car != NULL && (gTracks[i].car == NULL || gTracks[i].used < oldest->used)) {
            oldest = &gTracks[i];
        }
    }
    if (!pNew) {
        return NULL;
    }
    memset(oldest, 0, sizeof(*oldest));
    oldest->car = pCar;
    return oldest;
}

void NetCars_Forget(tCollision_info* pCar) {
    tTrack* t = TrackOf(pCar, 0);

    if (t != NULL) {
        memset(t->moments, 0, sizeof(t->moments));
        t->gliding = 0;
    }
}

static float Along(const br_matrix34* a, const br_matrix34* b, int i) {
    return a->m[i][0] * b->m[i][0] + a->m[i][1] * b->m[i][1] + a->m[i][2] * b->m[i][2];
}

// pTo = pFrom after what turns and moves pOld into pNew
static void Follow(br_matrix34* pTo, const br_matrix34* pFrom, const br_matrix34* pOld, const br_matrix34* pNew) {
    br_matrix34 back;
    br_matrix34 in_car;

    BrMatrix34LPInverse(&back, (br_matrix34*)pOld);
    BrMatrix34Mul(&in_car, (br_matrix34*)pFrom, &back);
    BrMatrix34Mul(&back, &in_car, (br_matrix34*)pNew);
    BrMatrix34LPNormalise(pTo, &back); // many times in a row, and it has to stay a matrix that only turns
}

// The turn of a matrix without its place
static void TurnOnly(br_matrix34* m) {
    m->m[3][0] = m->m[3][1] = m->m[3][2] = 0.0f;
}

static void Middle(br_vector3* pPlace, const tCollision_info* c, const br_matrix34* m) {
    BrMatrix34ApplyP(pPlace, (br_vector3*)&c->cmpos, (br_matrix34*)m);
}

static void WorkIn(tTrack* t, tCollision_info* c) {
    br_matrix34* mat = &c->car_master_actor->t.t.mat;
    tU32 now = gLast_mechanics_time;
    tU32 then = c->message.time;
    tMoment* was = &t->moments[then / PHYSICS_STEP_TIME % STEPS];
    br_matrix34 here = *mat;
    br_matrix34 told;
    br_matrix34 back;
    br_matrix34 turn;
    br_vector3 v = c->v;
    br_vector3 omega = c->omega;
    br_vector3 told_v = c->message.v;
    br_vector3 told_omega = c->message.omega;
    br_vector3 before;
    br_vector3 after;
    br_vector3 difference;
    br_scalar springs[4];
    tCar_spec* car = c->driver > eDriver_non_car ? (tCar_spec*)c : NULL;
    float far_off;
    int known = was->time == then && then != 0;
    int jump;
    int i;

    if (car != NULL) {
        memcpy(springs, car->oldd, sizeof(springs));
    }
    c->message.type = NETMSGID_MECHANICS;
    c->dt = 0.0f;
    GetNetPos((tCar_spec*)c);
    if (c->dt < 0.0f) {
        c->dt = -1.0f;
        return; // the host knows of a crash that this one was sent before
    }
    c->dt = -1.0f;
    BrMatrix34LPNormalise(&told, mat); // was rounded on the way
    *mat = told;
    Middle(&after, c, &told);
    Middle(&before, c, known ? &was->mat : &here);
    BrVector3Sub(&difference, &after, &before);
    far_off = BrVector3Length(&difference);
    jump = !known || far_off > JUMP || Along(&told, &was->mat, 0) < JUMP_TURN || Along(&told, &was->mat, 1) < JUMP_TURN;
    if (!known) {
        // Nothing to compare it with (it has just appeared): straight on from there, and as if it had always been so
        for (i = 0; i < STEPS && (tU32)(i * PHYSICS_STEP_TIME) <= now; i++) {
            tU32 time = now - i * PHYSICS_STEP_TIME;
            tMoment* m = &t->moments[time / PHYSICS_STEP_TIME % STEPS];

            m->time = time;
            m->mat = told;
            m->v = told_v;
            m->omega = told_omega;
            BrVector3Scale(&difference, &told_v, (float)(tS32)(time - then) / 1000.0f);
            BrVector3Accumulate((br_vector3*)m->mat.m[3], &difference);
        }
        *mat = t->moments[now / PHYSICS_STEP_TIME % STEPS].mat;
        t->gliding = 0;
        t->stats.jumps += far_off > 1.0f;
    } else {
        Follow(mat, &here, &was->mat, &told);
        BrVector3Sub(&difference, &told_v, &was->v);
        BrVector3Add(&c->v, &v, &difference);
        BrVector3Sub(&difference, &told_omega, &was->omega);
        BrVector3Add(&c->omega, &omega, &difference);
        if (car != NULL) {
            memcpy(car->oldd, springs, sizeof(springs)); // they have gone on since
        }
        // What was remembered since then is put right too, or the next message would correct the same thing again
        for (i = 0; i < STEPS; i++) {
            tMoment* m = &t->moments[i];

            if (m->time > then && m->time <= now) {
                Follow(&m->mat, &m->mat, &was->mat, &told);
                BrVector3Sub(&difference, &told_v, &was->v);
                BrVector3Accumulate(&m->v, &difference);
                BrVector3Sub(&difference, &told_omega, &was->omega);
                BrVector3Accumulate(&m->omega, &difference);
            }
        }
        was->mat = told;
        was->v = told_v;
        was->omega = told_omega;
        t->stats.jumps += jump;
        t->gliding &= !jump;
        // The picture stays where it was, and glides from there
        Middle(&before, c, &here);
        Middle(&after, c, mat);
        BrVector3Sub(&difference, &before, &after);
        BrMatrix34LPInverse(&back, mat);
        BrMatrix34Mul(&turn, &back, &here);
        TurnOnly(&turn);
        if (t->gliding) {
            BrVector3Accumulate(&t->off, &difference);
            BrMatrix34Post(&turn, &t->turned);
        } else {
            t->off = difference;
        }
        t->turned = turn;
        t->gliding = !jump && BrVector3Length(&t->off) < JUMP;
    }
    c->oldmat = *mat;
    c->box_face_ref = gFace_num__car - 2;
    t->stats.news++;
    t->stats.age = now - then;
    t->stats.corrected = far_off;
    t->stats.average += (far_off - t->stats.average) * 0.05f;
    if (far_off > t->stats.worst && !jump) {
        t->stats.worst = far_off;
    }
}

void NetCars_BeforeStep(tCollision_info* c) {
    tTrack* t = TrackOf(c, 1);
    tU32 now = gLast_mechanics_time;
    tMoment* m = &t->moments[now / PHYSICS_STEP_TIME % STEPS];
    tNet_message_mechanics_info last;
    int due;

    if (t->used > now) { // the clock was put back, or it is another race
        memset(t->moments, 0, sizeof(t->moments));
        t->early_count = 0;
    }
    t->used = now;
    m->time = now;
    m->mat = c->car_master_actor->t.t.mat;
    m->v = c->v;
    m->omega = c->omega;
    c->dt = -1.0f;
    // With a short way a message can be ahead of the physics here. It waits for its step, and the next one must not take its place
    if (c->message.type == NETMSGID_MECHANICS || c->message.type == NETMSGID_NONCAR_INFO) {
        if (c->message.time <= now) {
            t->early_count = 0;
            WorkIn(t, c);
        } else if (c->message.time <= now + 1000) { // else the clocks are not together yet
            if (t->early_count == EARLY) {
                memmove(&t->early[0], &t->early[1], sizeof(t->early[0]) * --t->early_count);
            }
            t->early[t->early_count++] = c->message;
        }
        c->message.type = NETMSGID_NONE;
    }
    for (due = 0; due < t->early_count && t->early[due].time <= now; due++) {
    }
    if (due > 0) {
        last = c->message;
        c->message = t->early[due - 1];
        t->early_count -= due;
        memmove(&t->early[0], &t->early[due], sizeof(t->early[0]) * t->early_count);
        WorkIn(t, c);
        last.type = NETMSGID_NONE;
        c->message = last; // the newest one says what is too old to be read, and which keys are down
    }
}

void NetCars_Draw(tCollision_info* c, tU32 pTime) {
    tTrack* t = TrackOf(c, 0);
    br_matrix34* mat = &c->car_master_actor->t.t.mat;
    br_matrix34 m;
    br_matrix34 part;
    br_vector3 middle;
    br_vector3 now;
    float keep;
    int i;

    if (t == NULL || !t->gliding) {
        return;
    }
    keep = expf(-(float)pTime / GLIDE_MS);
    BrVector3Scale(&t->off, &t->off, keep);
    // for the small angles that these are, mixing the axes is as good as turning
    BrMatrix34Identity(&m);
    for (i = 0; i < 9; i++) {
        m.m[i / 3][i % 3] += (t->turned.m[i / 3][i % 3] - m.m[i / 3][i % 3]) * keep;
    }
    BrMatrix34LPNormalise(&t->turned, &m);
    TurnOnly(&t->turned);
    if (BrVector3Length(&t->off) < 0.002f && t->turned.m[0][0] + t->turned.m[1][1] + t->turned.m[2][2] > 2.99999f) {
        t->gliding = 0;
        return;
    }
    // around the middle of the car
    Middle(&middle, c, mat);
    BrMatrix34Mul(&part, mat, &t->turned);
    *mat = part;
    Middle(&now, c, mat);
    for (i = 0; i < 3; i++) {
        mat->m[3][i] += middle.v[i] - now.v[i] + t->off.v[i];
    }
}

void NetCars_Stats(const tCollision_info* pCar, tNet_car_stats* pStats) {
    tTrack* t = TrackOf(pCar, 0);

    memset(pStats, 0, sizeof(*pStats));
    if (t != NULL) {
        *pStats = t->stats;
        pStats->offset = t->gliding ? BrVector3Length(&t->off) : 0.0f;
    }
}
