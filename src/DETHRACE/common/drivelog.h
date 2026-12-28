#ifndef DRIVELOG_H
#define DRIVELOG_H

// dethrace-wide, developer mode: the last DRIVELOG_SECONDS of the drive, every drawn frame with the player's input, the times and the whole state
// of the car and the camera. DriveLog_Save writes it to a text file that the lab can drive again (docs/LAB.md).

#include "dr_types.h"
#include "harness/hooks.h"

#define DRIVELOG_SECONDS 60
#define DRIVELOG_OTHERS 4
#define DRIVELOG_PLAYERS 6
#define DRIVELOG_CARS 15 // 5 opponents and 10 cops

typedef struct {
    // times, ms
    double real_ms; // the computer's precise clock, to see frames that came late
    int game_ms;    // race time at the start of the frame
    int frame_ms;   // gFrame_period
    int camera_ms;  // the period of the camera
    int ahead_ms;   // how far the physics is ahead of the drawn moment
    int cockpit;
    // input as it came from the devices
    int pad;           // a controller is connected
    int pad_active;    // and the player uses it, not the keyboard
    float pad_axis[6]; // left x, y, right x, y, left trigger, right trigger
    int pad_buttons;
    int keys[8]; // the keyboard, one bit per key
    // the car, as the physics left it
    br_matrix34 mat;
    br_vector3 v, old_v, omega, oldomega, velocity_car_space, direction;
    float speed, speedo;
    float curvature, turn_speed;
    float oldd[4];
    int material[4];
    int gear, just_changed_gear, traction_control, wheel_slip, down_force_flag, on_ground;
    float revs, target_revs, torque, acc_force, brake_force;
    float grip, power, damage_mult, mass_mult;
    int damage[12];
    int power_up[3];
    int collided, frame_collided, idle, car_knackered;
    // the nearest other cars that the physics moves
    int other_id[DRIVELOG_OTHERS]; // 1 + number in the game's list of opponents, 101 + number of a cop, 0 = none
    br_matrix34 other_mat[DRIVELOG_OTHERS];
    br_vector3 other_v[DRIVELOG_OTHERS], other_omega[DRIVELOG_OTHERS];
    float other_curvature[DRIVELOG_OTHERS], other_acc[DRIVELOG_OTHERS], other_brake[DRIVELOG_OTHERS];
    float other_oldd[DRIVELOG_OTHERS * 4];
    // what was drawn
    br_vector3 drawn_axis, drawn_pos; // the car's z axis and place
    br_vector3 cam_axis, cam_pos;     // the camera's
    // the camera's own state
    int cam_yaw, cam_sign, cam_mode;
    float cam_height, cam_zoom, cam_pitch, cam_slip;
    br_vector3 view;
    // the rest is not needed to drive it again, but tells what was going on
    // what the game made of the player's input
    int steer_left, steer_right, gas, brake; // 0..65535, -1 = not used (keyboard)
    float gas_pull;                          // the trigger below full power, 0..1
    int car_keys;                            // see "about" in the file
    int mcp_drives;                          // the "drive" tool was in force
    // the place, in game units like the map tools; map_x, map_y on the map picture (320 x 200)
    float pos_x, pos_y, pos_z, heading, mph, map_x, map_y;
    int road_section, on_road;
    float road_offset, road_width;
    // the race
    int lap, checkpoint, credits, peds_killed, countdown, finished, collisions;
    float time_left, checkpoint_dist, checkpoint_bearing;
    int power_ups[2]; // one bit for every power-up that is active
    int weather, vsync;
    int peds_near;
    float ped_dist[5], ped_bearing[5];
    // every opponent (0..4) and cop (5..14)
    int car_id[DRIVELOG_CARS]; // as other_id, 0 = no such car
    float car_x[DRIVELOG_CARS], car_y[DRIVELOG_CARS], car_z[DRIVELOG_CARS], car_heading[DRIVELOG_CARS], car_mph[DRIVELOG_CARS];
    float car_map_x[DRIVELOG_CARS], car_map_y[DRIVELOG_CARS];
    int car_wasted[DRIVELOG_CARS], car_does[DRIVELOG_CARS], car_physics[DRIVELOG_CARS];
    // the camera: its whole matrix, the opening angle, and why it turned in this frame (degrees, as in camera_get_recording)
    br_matrix34 cam_mat;
    float cam_fov;
    int cam_collided, cam_flags, cam_flip_stage, map_open;
    float cam_heading, cam_target, cam_travel, cam_offset;
    float cam_d_follow, cam_d_swing, cam_d_flip, cam_d_crash, cam_d_collision, cam_d_external, cam_d_stick, cam_d_correction, cam_d_unattributed;
    // a game with other computers; the player's number is the place in the row
    int net;                                                                                                                 // 0 = none, 1 = this computer is the host, 2 = connected to one
    int net_me;                                                                                                              // the number of the player whose car the rest of the row is about
    int net_sent, net_received;                                                                                              // bytes since the game was opened, with everything UDP carries but its own 28 bytes per packet
    int net_computer[DRIVELOG_PLAYERS];                                                                                      // where that player sits: 0 = the host, -1 = no such player
    int net_ping[DRIVELOG_PLAYERS], net_jitter[DRIVELOG_PLAYERS], net_loss[DRIVELOG_PLAYERS], net_silence[DRIVELOG_PLAYERS]; // of the way to that computer
    float net_x[DRIVELOG_PLAYERS], net_y[DRIVELOG_PLAYERS], net_z[DRIVELOG_PLAYERS], net_heading[DRIVELOG_PLAYERS], net_mph[DRIVELOG_PLAYERS];
    int net_score[DRIVELOG_PLAYERS], net_wasted[DRIVELOG_PLAYERS];
    int net_news[DRIVELOG_PLAYERS], net_age[DRIVELOG_PLAYERS], net_jumps[DRIVELOG_PLAYERS];
    float net_corrected[DRIVELOG_PLAYERS], net_offset[DRIVELOG_PLAYERS];
} tDrive_row;

// The input of this frame, from the keyboard and controller code
void DriveLog_Pad(const tHarness_gamepad* pPad); // NULL = no controller
void DriveLog_Keys(const br_uint_32* pBits);
void DriveLog_Frame(tU32 pCamera_period);
void DriveLog_Clear(void);
// Saves in the background, so that the game runs on; pMessage says that it began, or what is in the way. The end is a notice (Capture_TakeNotice).
int DriveLog_Save(char* pMessage, int pMessage_size);
// Writes the file at once and returns the number of rows
int DriveLog_SaveTo(const char* pPath);
// Reads a file. pSetting is called for every "name value" of the head. Returns the number of rows, 0 if it is not a drive; *pRows is to be freed.
int DriveLog_Load(const char* pPath, tDrive_row** pRows, void (*pSetting)(const char* pName, const char* pValue));
// Puts the other cars where they were; cars that were not near are taken away
void DriveLog_ApplyOthers(const tDrive_row* pRow);
// Puts the car (and with pCamera the camera) into the state after that frame
void DriveLog_Apply(const tDrive_row* pRow, int pCamera);

#endif
