#ifndef HARNESS_DRIVE_H
#define HARNESS_DRIVE_H

/*
 * dethrace-wide: car controls for the MCP "drive" tool. The MCP server (harness library) writes the command here, the game's
 * pad poll (PollCarControls) applies it and fills in the telemetry.
 */

typedef struct {
    double throttle;   /* 0..1 */
    double brake;      /* 0..1: the brake pedal, which reverses once the car stands */
    double steer;      /* -1 (left) .. 1 (right) */
    int recover;       /* 1 = press the recover button once */
    unsigned until_ms; /* the command lapses at this game-clock time */
    int active;
} tDrive_command;

typedef struct {
    int valid;
    unsigned updated_ms;
    int racing; /* the car can be driven now (not finished, not wrecked, not waiting for the start) */
    int race_finished;
    int wrecked;
    int waiting_for_start;
    double speed_mph; /* signed: negative = going backwards */
    int gear;
    double x, y, z;      /* world position, game units */
    double heading_deg;  /* 0 = +z axis, clockwise seen from above */
    int command_applied; /* the drive command was in force during the last poll */
    int player_override; /* the player's own input took the place of part of the command */
} tDrive_telemetry;

/* These belong to the active player; the functions below take any */
extern tDrive_command gDrive_command;
extern tDrive_telemetry gDrive_telemetry;

/* How many players sit at this computer; the first one is 0 */
int Drive_Players(void);
const tDrive_telemetry* Drive_Telemetry(int pSeat);
/* Sets a command that lasts pSeconds (the current one is replaced) */
void Drive_Set(int pSeat, double pThrottle, double pBrake, double pSteer, int pRecover, double pSeconds);
/* Stops the command */
void Drive_Clear(void);
/* 1 if a command is in force; lapses it when its time is up */
int Drive_Active(void);
int Drive_ActiveFor(int pSeat);
/* 1 once after a recover request, then 0 */
int Drive_TakeRecover(void);

#endif
