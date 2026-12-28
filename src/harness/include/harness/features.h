#ifndef HARNESS_FEATURES_H
#define HARNESS_FEATURES_H

// Features that can be switched on and off. A new one that is not finished is on in a beta and off in a final version (see features.c)
typedef enum tFeature {
    eFeature_network_play,   // games with other computers
    eFeature_new_game_types, // the ones the original does not have (gametype.h)
    eFeature_count
} tFeature;

// Is it on in this version, with the player's settings?
int Feature_On(tFeature pFeature);

// A final version is one built from a tag like v1.2.0; everything else (v1.2.0-beta.8, builds between two versions) counts as a beta
int Feature_IsFinalVersion(const char* pVersion);

// As it is called in dethrace.ini
const char* Feature_Name(tFeature pFeature);

// dethrace.ini ([Features] NetworkPlay = 1) and the command line (--feature=NetworkPlay, --no-feature=NetworkPlay). Returns 0 for an unknown name
int Feature_Set(const char* pName, int pOn);

#endif
