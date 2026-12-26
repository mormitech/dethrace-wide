#ifndef HARNESS_FEATURES_H
#define HARNESS_FEATURES_H

// Features that are in the code of every version, but not finished: on in a beta, off in a final version (see features.c)
typedef enum tFeature {
    eFeature_network_play, // games with other computers
    eFeature_new_game_types, // the ones the original does not have (gametype.h)
    eFeature_count
} tFeature;

int Feature_On(tFeature pFeature);

// A final version is one built from a tag like v1.2.0; everything else (v1.2.0-beta.8, builds between two versions) counts as a beta
int Feature_IsFinalVersion(const char* pVersion);

const char* Feature_Name(tFeature pFeature);

// dethrace.ini ([Features] NetworkPlay = 1) and the command line (--feature=NetworkPlay, --no-feature=NetworkPlay). Returns 0 for an unknown name
int Feature_Set(const char* pName, int pOn);

#endif
