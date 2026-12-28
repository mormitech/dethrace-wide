// dethrace-wide: which unfinished features are on (features.h). To put one into the final versions, change its stage here

#include "harness/features.h"
#include "version.h"

#include <ctype.h>
#include <stddef.h>
#include <string.h>

#ifdef _WIN32
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif

typedef enum tStage {
    eStage_beta, // in beta versions only
    eStage_final // in every version
} tStage;

// To put a feature into the final versions, change its stage here (both of these are in since 1.2.2)
static const struct {
    const char* name;
    tStage stage;
} gFeatures[eFeature_count] = {
    { "NetworkPlay", eStage_final },
    { "NewGameTypes", eStage_final },
};

static signed char gFeature_wanted[eFeature_count]; // by the player: 1 on, -1 off, 0 as the version has it

int Feature_IsFinalVersion(const char* pVersion) {
    int part;

    if (*pVersion == 'v') {
        pVersion++;
    }
    for (part = 0; part < 3; part++) {
        if (part > 0 && *pVersion++ != '.') {
            return 0;
        }
        if (!isdigit((unsigned char)*pVersion)) {
            return 0;
        }
        while (isdigit((unsigned char)*pVersion)) {
            pVersion++;
        }
    }
    return *pVersion == '\0';
}

int Feature_On(tFeature pFeature) {
#ifndef DETHRACE_NET
    if (pFeature == eFeature_network_play) {
        return 0; // not in this build at all, as in the browser
    }
#endif
    if (gFeature_wanted[pFeature] != 0) {
        return gFeature_wanted[pFeature] > 0;
    }
    return gFeatures[pFeature].stage == eStage_final || !Feature_IsFinalVersion(DETHRACE_VERSION);
}

const char* Feature_Name(tFeature pFeature) {
    return gFeatures[pFeature].name;
}

int Feature_Set(const char* pName, int pOn) {
    int i;

    for (i = 0; i < eFeature_count; i++) {
        if (strcasecmp(pName, gFeatures[i].name) == 0) {
            gFeature_wanted[i] = pOn ? 1 : -1;
            return 1;
        }
    }
    return 0;
}
