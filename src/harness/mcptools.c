/* dethrace-wide: the tools of the MCP server, except those that the game itself answers (gametools.h) */

#include "mcptools.h"
#include "harness/text.h"

#include "harness/camstick.h"
#include "harness/camtune.h"
#include "harness/capture.h"
#include "harness/config.h"
#include "harness/crashreports.h"
#include "harness/drive.h"
#include "harness/features.h"
#include "harness/gamestate.h"
#include "harness/gametools.h"
#include "harness/os.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef __EMSCRIPTEN__

tMcp_later gMcp_later;

static const char* kToolsJson = "["
                                "{\"name\":\"camera_help\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"Explains how the automatic camera alignment works (reverse flip, swing, follow, spin guard, player override) "
                                "and which parameters to try for typical complaints. Read this first.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
                                "{\"name\":\"camera_list_params\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"Lists every tunable camera parameter with its current value, factory default, allowed range, unit, group and a description. "
                                "Optionally only one group: flip, swing, follow, spin, override, correct, or for the manual camera (right stick) stick_yaw, stick_pitch, or stick (all of the stick); vibration (controller, on pedestrian hits and crashes); roster (the developer wheel); display (vsync on or off, and draw_times, a test).\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"group\":{\"type\":\"string\"}}}},"
                                "{\"name\":\"camera_set_params\",\"description\":\"Changes camera parameters while the game runs. The change is felt at once. Values outside the allowed range are clamped. "
                                "Example: {\\\"values\\\":{\\\"flip_delay_reverse_ms\\\":2000,\\\"flip_swing_scale\\\":0.6}}\","
                                "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"values\":{\"type\":\"object\",\"additionalProperties\":{\"type\":\"number\"}}},\"required\":[\"values\"]}},"
                                "{\"name\":\"camera_reset_params\",\"description\":\"Puts parameters back to their factory defaults: the listed names, or all of them when no names are given.\","
                                "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"names\":{\"type\":\"array\",\"items\":{\"type\":\"string\"}}}}},"
                                "{\"name\":\"camera_get_state\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"Live telemetry of the camera in this very frame: car speed, align (+1 forwards, -1 backwards, 0 sideways), which side the camera is on, "
                                "whether a flip is pending (and for how long), a swing is under way, the spin guard is holding, the player's own camera offset, the angle between where the camera looks and "
                                "where it wants to look.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
                                "{\"name\":\"camera_get_recent\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"What the camera did in the last seconds: events (flips, swings, spin guard on/off, swings stopped by the player) and a "
                                "trace of samples (about 30 a second) with the same fields as camera_get_state. Use this to understand a problem the player just had.\","
                                "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"seconds\":{\"type\":\"number\",\"description\":\"1 to 20, default 5\"},\"events_only\":{\"type\":\"boolean\"}}}},"
                                "{\"name\":\"drive\",\"description\":\"Drives the player's car for a short time, and reports the car. throttle 0..1 (accelerator), brake 0..1 "
                                "(the brake pedal, which also reverses once the car stands), steer -1..1 (negative = left), recover true = press the recover button once (it costs credits), "
                                "seconds = how long the command lasts (default 1, at most 10; each call replaces the previous one, and it lapses by itself). With no arguments it only reports. "
                                "The player's own input always wins over the command. Works only while a race runs and the car can be driven.\","
                                "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"throttle\":{\"type\":\"number\"},\"brake\":{\"type\":\"number\"},\"steer\":{\"type\":\"number\"},"
                                "\"recover\":{\"type\":\"boolean\"},\"seconds\":{\"type\":\"number\"},\"seat\":{\"type\":\"number\",\"description\":\"which player at this computer, default 0 = the first\"}}}},"
                                "{\"name\":\"camera_stick\",\"description\":\"Holds the right stick for a moment, to try the manual camera settings with exactly the same push every time. x -1..1 (sideways, + = right), y -1..1 (+ = down, as the "
                                "controller reports it, so up is negative), seconds = how long (default 1, at most 10; each call replaces the previous one). Goes through the dead zones, curve and easing like a real push. The player's own stick "
                                "always wins. Works only in the outside view with the controller as the active device. With no arguments it only reports the stick at every stage.\","
                                "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"x\":{\"type\":\"number\"},\"y\":{\"type\":\"number\"},\"seconds\":{\"type\":\"number\"}}}},"
                                "{\"name\":\"camera_record\",\"description\":\"Records EVERY rendered frame of the outside camera (no thinning): view, target, base and travel headings, how many degrees each cause turned the view "
                                "(follow, swing, flip swing, crash camera, wall/car push, external jumps) and the player's OFFSET changes (d_stick, d_correction: offset degrees, sign reversed when the camera is in front of the car). d_follow is the view turn while the view follows the target directly; d_follow_auto, d_follow_stick and d_follow_corr split it in VIEW degrees (same sign as the view, they add up to d_follow). d_follow_jump is the part of the offset change that was neither stick nor correction (a flip, view kept, ...). d_unattributed is the sum of offset and base changes that no code branch named (a shadow check of the offset, the side and the base at fixed points; events named UNATTRIBUTED offset, side or base, with the place where it was found); it should stay 0. d_follow, d_swing, d_flip_swing, d_crash, d_collision and d_external add up to the change in the final view heading. Also the camera state. action=start with seconds (1 to 60), "
                                "stop, or status. Fetch the rows with camera_get_recording afterwards.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"action\":{\"type\":\"string\",\"enum\":[\"start\",\"stop\",\"status\"]},\"seconds\":{\"type\":\"number\"}}}},"
                                "{\"name\":\"camera_get_recording\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"The rows of the last camera_record as CSV (column names once; seq and t_ms in every row, so a missing frame shows as a gap in seq). "
                                "Headings are world degrees, forward = (-sin h, -cos h). rt and lt are the raw triggers, gas the pull the engine works with (1 = full power), push_ms2 what the driven wheels push the car with. offset and first row with limit (default 500, at most 2000).\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"offset\":{\"type\":\"integer\"},\"limit\":{\"type\":\"integer\"}}}},"
                                "{\"name\":\"game_get_state\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"The state of the race as data, instead of a screenshot. format=brief (default): a few short text lines for you to read "
                                "(race, my car, road, nearest cars, alerts), everything relative to my car: distance in game units, then the angle with R (right) or L (left). format=json: the same as full numbers "
                                "for a script (absolute and relative values; heading convention forward = (-sin h, -cos h), bearings + = right). "
                                "While the race is paused (menu, action replay, or the host of a network game paused it) it says so and gives the values of that moment. Also says whether it is a single player, split screen or network game, and in a multiplayer game every player's status, score, car, levels and damage. "
                                "Says so when there is no race.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"format\":{\"type\":\"string\",\"enum\":[\"brief\",\"json\"]}}}},"
                                "{\"name\":\"game_wait\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"Returns when a condition becomes true, or after timeout seconds (default 10, at most 60); the game keeps running while it waits. Conditions (any of them ends the wait): "
                                "checkpoint_passed, collision (a new crash), stopped (speed below 1 mph), race_finished, speed_above (mph), speed_below (mph), wall_closer_than (game units, in the cone ahead, ahead-left and ahead-right). "
                                "Answers with the reason (or timeout) and the brief state.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"checkpoint_passed\":{\"type\":\"boolean\"},\"collision\":{\"type\":\"boolean\"},\"stopped\":{\"type\":\"boolean\"},"
                                "\"race_finished\":{\"type\":\"boolean\"},\"speed_above\":{\"type\":\"number\"},\"speed_below\":{\"type\":\"number\"},\"wall_closer_than\":{\"type\":\"number\"},\"timeout\":{\"type\":\"number\"}}}},"
                                "{\"name\":\"game_get_map\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"The road network and checkpoints of the current race (fetch once per race; race_id changes with each race): path nodes "
                                "(x, y, z), path sections (node a, node b, width, length, one_way, type) and the checkpoints in order (centre and size), as compact JSON with header rows. Large maps come in pages: "
                                "first_node and max_nodes (default 400); sections and checkpoints are in the first page.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"first_node\":{\"type\":\"integer\"},\"max_nodes\":{\"type\":\"integer\"}}}},"
                                "{\"name\":\"game_files\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"Hands out the screenshots, gifs, videos and telemetry (csv, from Save telemetry on the developer wheel; telemetry_get reads those as text) that the game saved (the game may run as another user, so the client cannot read the folder). "
                                "list=true: the recent files, newest first (name, size, age). name=<file> (default: the newest): one chunk of that file as base64 in a text answer, with offset (default 0) and length "
                                "(default 262144, at most 393216); call again with next_offset until eof is true. A file that is still being written is refused. Only files the game saved itself are served.\","
                                "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"list\":{\"type\":\"boolean\"},\"name\":{\"type\":\"string\"},\"offset\":{\"type\":\"integer\"},\"length\":{\"type\":\"integer\"}}}},"
                                "{\"name\":\"crash_reports\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"Lists the crash reports the game wrote (newest first): id, time, version, exception, top stack frame, whether the report is complete, "
                                "and every file of it (name, type, size, full path; a client on the same PC can read the path directly). The game writes them itself, also without developer mode; this tool only answers while the game is running, so the files are the main route. "
                                "A memory dump holds the game's memory: anyone who reaches this server can read it.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
                                "{\"name\":\"crash_report_file\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"Reads a file of a crash report by id (from crash_reports; default: the newest) and name (default dethrace-crash.log). "
                                "The text log (registers, call stack with function names and lines, other threads, modules, memory map, game state, recent log lines) comes as text in parts: section=<part of a '--- header ---' line, e.g. 'Call stack', 'Memory map', 'Modules'> returns only that section; "
                                "without section the answer lists the sections; offset and length (default 60000) page through it. Other files (the .dmp memory dump) come as base64 chunks with offset and length (default 262144, at most 393216), total size and SHA-256; "
                                "call again with next_offset until eof is true. The dump is large: a client on the same PC should read the path from crash_reports instead. Only files in the report folders are served.\","
                                "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"id\":{\"type\":\"string\"},\"name\":{\"type\":\"string\"},\"section\":{\"type\":\"string\"},\"offset\":{\"type\":\"integer\"},\"length\":{\"type\":\"integer\"}}}},"
                                "{\"name\":\"game_info\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"The running game: version, platform, build date, developer mode, MCP port, and which features are on.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
                                "{\"name\":\"game_capture\",\"description\":\"Screenshot or screen recording of the running game. media=image (default): the current frame as a PNG, returned as an image. "
                                "media=gif or media=video (mp4 with the sound of the game; needs ffmpeg, except on Windows): action=start begins a recording; give seconds for a fixed length, or leave it out and call again with action=stop "
                                "(a guard ends an open recording after 2 minutes for gif, 15 for video, or when the game ends). action=status tells what runs or the last result. "
                                "scale 1 to 4 shrinks the picture (default 1; gif default 2). The files are also saved, the answer says where (game_files fetches them). save=false (image only): no file is written and no message is shown on the game screen.\","
                                "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"media\":{\"type\":\"string\",\"enum\":[\"image\",\"gif\",\"video\"]},"
                                "\"action\":{\"type\":\"string\",\"enum\":[\"start\",\"stop\",\"status\"]},\"seconds\":{\"type\":\"number\"},\"scale\":{\"type\":\"integer\"},\"save\":{\"type\":\"boolean\"}}}},"
                                "{\"name\":\"camera_export_changes\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"Lists the parameters that differ from the factory default, and the lines to put into harness/wide_tuning.h: the old "
                                "#define commented out, the new value on a new line below.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}";

/* the tools of the game itself (gametools.h); their own text because compilers limit the length of one */
static const char kGameToolsJson[] = ",{\"name\":\"telemetry_get\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"Reads telemetry that the player saved with Save telemetry on the "
                                     "developer wheel: the last 60 seconds of a drive, one row per drawn frame, with input, car, place, opponents, race and camera. The files are kept, also afte"
                                     "r the game closes. list=true: the files, newest first. Without columns: the head of a file (race, map, cars, settings, what the columns mean, events) with t"
                                     "he names of its columns, its number of rows and its times; read that first. columns = names separated by commas, for example game_ms,pad_axis.5,mph,map_x,ma"
                                     "p_y,car_mph: those columns as CSV text; a name without its number gives all of that name. from_ms, to_ms: only that part of the race time (game_ms). every=n"
                                     ": only every n-th row. offset and limit (default 500, at most 5000) count the rows that are left. name: default the newest file.\",\"inputSchema\":{\"type\""
                                     ":\"object\",\"properties\":{\"list\":{\"type\":\"boolean\"},\"name\":{\"type\":\"string\"},\"columns\":{\"type\":\"string\"},\"from_ms\":{\"type\":\"number\"},\"to_ms"
                                     "\":{\"type\":\"number\"},\"every\":{\"type\":\"integer\"},\"offset\":{\"type\":\"integer\"},\"limit\":{\"type\":\"integer\"}}}}"
                                     ",{\"name\":\"cheat_list\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"Lists every cheat and power-up of the game with its name, number a"
                                     "nd how long it lasts, and what runs now. For the cheat tool.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}"
                                     ",{\"name\":\"cheat\",\"description\":\"Turns on a cheat or power-up in the running race, for example electro ray, invulnerability, hot_rod, credits, t"
                                     "ime, freeze_timer, god_mode, fly, repair, waste_opponents. name = a name or number from cheat_list; part of a name is enough when only one fits. on=fa"
                                     "lse ends it. seconds = how long a timed power-up lasts (default: as in the game, usually 30). value = amount for credits and time. car = which car for"
                                     " waste. Not in network games.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"},\"on\":{\"type\":\"boolean\"},\"se"
                                     "conds\":{\"type\":\"number\"},\"value\":{\"type\":\"number\"},\"car\":{\"type\":\"string\"}},\"required\":[\"name\"]}}"
                                     ",{\"name\":\"car_get\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"Every detail of a car: engine, brakes, tyres, steering, suspension, b"
                                     "ody, fighting values, damage and what it does now (speed, position, gear). car: default the player's car; else a driver's name, a number from opponent"
                                     "s_info (in a multiplayer game: from players_info) or 'cop 1'. group: only body, engine, brakes, tyres, steering, suspension, fight or damage. describe=true adds units, allowed ranges and explan"
                                     "ations: read that once before changing values. changed_from shows the original value of what was changed.\",\"inputSchema\":{\"type\":\"object\",\"pro"
                                     "perties\":{\"car\":{\"type\":\"string\"},\"group\":{\"type\":\"string\"},\"describe\":{\"type\":\"boolean\"}}}}"
                                     ",{\"name\":\"car_set\",\"description\":\"Changes attributes of a car while the race runs, felt at once. One: name and value. Several: values, an objec"
                                     "t of attribute name to number, applied in that order. Yes/no attributes take 1 and 0. Values outside the allowed range are limited. reset=true puts ba"
                                     "ck the original values (not the damage). car: default the player's car. Changes to the car itself last until another car is loaded or the game closes;"
                                     " multipliers, invulnerable, electro_ray_range and the like last for the race at most. Not in network games.\",\"inputSchema\":{\"type\":\"object\",\"p"
                                     "roperties\":{\"name\":{\"type\":\"string\"},\"value\":{\"type\":\"number\"},\"values\":{\"type\":\"object\",\"additionalProperties\":{\"type\":\"numbe"
                                     "r\"}},\"reset\":{\"type\":\"boolean\"},\"car\":{\"type\":\"string\"}}}}"
                                     ",{\"name\":\"car_compare\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"Compares the attributes of cars side by side. Default: the player"
                                     "'s car and every opponent of this race. cars: an array of names instead (me, drivers, car files; cars that are not in the race are read from the game'"
                                     "s files). all=true: the player's car and every car of the game. group: only one group, see car_get.\",\"inputSchema\":{\"type\":\"object\",\"propertie"
                                     "s\":{\"cars\":{\"type\":\"array\",\"items\":{\"type\":\"string\"}},\"all\":{\"type\":\"boolean\"},\"group\":{\"type\":\"string\"}}}}"
                                     ",{\"name\":\"race_info\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"The current race: name, lap, checkpoint, time left, skill, bonuses,"
                                     " the player's rank and credits, opponents, cops and pedestrians left, weather, gravity and the running power-ups.\",\"inputSchema\":{\"type\":\"object"
                                     "\",\"properties\":{}}}"
                                     ",{\"name\":\"opponents_info\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"Every opponent and cop of the race: name, car, position, dista"
                                     "nce and direction from the player, speed, damage, strength, aggression, what it is doing now, wasted or not. car: only this one.\",\"inputSchema\":{\""
                                     "type\":\"object\",\"properties\":{\"car\":{\"type\":\"string\"}}}}"
                                     ",{\"name\":\"map_info\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"The current map: size, road totals, start, checkpoints, cop start po"
                                     "ints, special areas (water and the like) and where the power-ups still are. game_get_map has the road network itself.\",\"inputSchema\":{\"type\":\"ob"
                                     "ject\",\"properties\":{}}}"
                                     ",{\"name\":\"network_info\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"The multiplayer game: who plays and at which computer, ping, jitter, l"
                                     "ost packets, bytes sent and received, how old the last message about each car was, how far it had to be corrected, and what happened to the connections.\","
                                     "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}"
                                     ",{\"name\":\"players_info\",\"annotations\":{\"readOnlyHint\":true},\"description\":\"Every player of a multiplayer game (split screen or network), also those at other computers: "
                                     "status (racing, recovering, wasted, left, menu, loading, ...), score, car, position, speed, all 12 damage values, armour/power/offensive levels, invulnerable, repairing now or not, and running power-ups. "
                                     "number tells players with the same name apart; car_get and car_compare take it too, as car. car: only this player (number or name).\","
                                     "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"car\":{\"type\":\"string\"}}}}"
                                     "]";

static void ToolText(tSb* out, const char* text, int is_error) {

    SbAppend(out, "{\"content\":[{\"type\":\"text\",\"text\":");
    SbJsonString(out, text);
    SbPrintf(out, "}],\"isError\":%s}", is_error ? "true" : "false");
}

static void ParamJson(tSb* sb, const tCam_param* p) {

    SbAppend(sb, "{\"name\":");
    SbJsonString(sb, p->name);
    SbAppend(sb, ",\"group\":");
    SbJsonString(sb, p->group);
    SbAppend(sb, ",\"value\":");
    SbNumber(sb, *p->value);
    SbAppend(sb, ",\"default\":");
    SbNumber(sb, p->def);
    SbAppend(sb, ",\"min\":");
    SbNumber(sb, p->min);
    SbAppend(sb, ",\"max\":");
    SbNumber(sb, p->max);
    SbAppend(sb, ",\"unit\":");
    SbJsonString(sb, p->unit);
    SbAppend(sb, ",\"description\":");
    SbJsonString(sb, p->description);
    SbAppend(sb, "}");
}

/* the right stick at every stage, [sideways, up/down] */
static void StickJson(tSb* sb) {
    static const char* names[] = { "stick_raw", "after_dead_zone", "wanted_deg_per_s", "speed_deg_per_s" };
    const double* v[4];
    int i;

    v[0] = gCamStick.raw;
    v[1] = gCamStick.input;
    v[2] = gCamStick.wanted;
    v[3] = gCamStick.speed;
    SbAppend(sb, "{");
    for (i = 0; i < 4; i++) {
        SbPrintf(sb, "\"%s\":[", names[i]);
        SbNumber(sb, v[i][eCamStick_yaw]);
        SbAppend(sb, ",");
        SbNumber(sb, v[i][eCamStick_pitch]);
        SbAppend(sb, "],");
    }
    SbPrintf(sb, "\"command_in_force\":%s}", CamStick_CommandActive() ? "true" : "false");
}

static void TelemetryJson(tSb* sb) {
    const tCam_telemetry* t = &gCamTelemetry;
    unsigned now = CamTune_Now();
    int active = t->valid && now - t->updated_ms < 500;

    SbPrintf(sb, "{\"camera_active\":%s,", active ? "true" : "false");
    SbPrintf(sb, "\"gamepad_is_active_device\":%s,", t->gamepad_connected ? "true" : "false");
    SbPrintf(sb, "\"camera_side\":\"%s\",", t->camera_sign ? "in front of the car (reversing)" : "behind the car (forwards)");
    SbPrintf(sb, "\"camera_mode\":%d,", t->camera_mode);
    SbPrintf(sb, "\"car_flying\":%s,\"spin_guard_holding\":%s,\"swing_under_way\":%s,", t->flying ? "true" : "false", t->spinning ? "true" : "false",
        t->swinging ? "true" : "false");
    SbPrintf(sb, "\"flip_pending\":%s,\"flip_wait_ms\":", t->flip_pending ? "true" : "false");
    SbNumber(sb, t->flip_wait_ms);
    SbAppend(sb, ",\"flip_delay_ms\":");
    SbNumber(sb, t->flip_delay_ms);
    SbAppend(sb, ",\"speedo_speed\":");
    SbNumber(sb, t->speedo_speed);
    SbAppend(sb, ",\"speed\":");
    SbNumber(sb, t->speed);
    SbAppend(sb, ",\"align\":");
    SbNumber(sb, t->align);
    SbAppend(sb, ",\"car_yaw_rate_rad_s\":");
    SbNumber(sb, t->car_yaw_rate);
    SbAppend(sb, ",\"camera_yaw_offset_deg\":");
    SbNumber(sb, t->camera_yaw_deg);
    SbPrintf(sb, ",\"flip_stage\":%d,\"flip_stage_name\":\"%s\"", t->flip_stage,
        t->flip_stage == 1 ? "first stage" : t->flip_stage == 2 ? "waiting for the car to go further"
            : t->flip_stage == 3                                ? "second stage"
                                                                : "none");
    SbAppend(sb, ",\"swing_deg_per_frame\":");
    SbNumber(sb, t->swing_deg_per_frame);
    SbAppend(sb, ",\"camera_live\":");
    SbAppend(sb, gCamTune_idle_why == NULL ? "true" : "false");
    if (gCamTune_idle_why != NULL) {
        SbAppend(sb, ",\"camera_not_live_reason\":");
        SbJsonString(sb, gCamTune_idle_why);
    }
    SbAppend(sb, ",\"target_heading_deg\":");
    SbNumber(sb, t->target_heading_deg);
    SbAppend(sb, ",\"view_heading_deg\":");
    SbNumber(sb, t->view_heading_deg);
    SbAppend(sb, ",\"base_heading_deg\":");
    SbNumber(sb, t->base_heading_deg);
    SbAppend(sb, ",\"heading_error_deg\":");
    SbNumber(sb, t->heading_error_deg);
    SbAppend(sb, ",\"right_stick\":[");
    SbNumber(sb, t->stick_x);
    SbAppend(sb, ",");
    SbNumber(sb, t->stick_y);
    SbAppend(sb, "],\"camera_pitch_offset_deg\":");
    SbNumber(sb, t->camera_pitch_deg);
    SbAppend(sb, ",\"manual_camera\":");
    StickJson(sb);
    SbAppend(sb, ",\"frame_ms\":");
    SbNumber(sb, t->frame_ms);
    SbPrintf(sb, ",\"parameters_changed_from_default\":%d}", CamTune_Changed());
}

static const char* ArgText(tJson* j, int args, const char* key, char* number, size_t size) {
    int n = JGet(j, args, key);

    if (n >= 0 && j->nodes[n].type == J_STR) {
        return j->nodes[n].str;
    }
    if (n >= 0 && j->nodes[n].type == J_NUM) {
        snprintf(number, size, "%.0f", j->nodes[n].num);
        return number;
    }
    return NULL;
}

static int ArgFlag(tJson* j, int args, const char* key, int def) {
    int n = JGet(j, args, key);

    return n >= 0 && (j->nodes[n].type == J_BOOL || j->nodes[n].type == J_NUM) ? j->nodes[n].num != 0.0 : def;
}

static int ArgNumber(tJson* j, int args, const char* key, double* value) {
    int n = JGet(j, args, key);

    if (n < 0 || (j->nodes[n].type != J_NUM && j->nodes[n].type != J_BOOL)) {
        return 0;
    }
    *value = j->nodes[n].num;
    return 1;
}

static int IsGameTool(const char* name) {
    static const char* names[] = { "cheat_list", "cheat", "car_get", "car_set", "car_compare", "race_info", "opponents_info", "map_info", "network_info", "players_info" };
    size_t i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (strcmp(names[i], name) == 0) {
            return 1;
        }
    }
    return 0;
}

static int GameTool(const char* name, const tGame_tool_args* a, tSb* text) {
    int error = 1;
    char* r;

    if (gGame_tool == NULL) {
        SbAppend(text, "No race is running.");
        return 1;
    }
    r = gGame_tool(name, a, &error);
    if (r != NULL) {
        SbAppend(text, r);
        free(r);
    }
    return error;
}

/* the tools that the game itself answers, see gametools.h */
static int CallGameTool(tJson* j, int args, const char* name, tSb* text) {
    tGame_tool_args a;
    tSb cars = { 0, 0, 0 };
    char name_number[32];
    char car_number[32];
    char cars_number[32];
    int n;
    int c;
    int error = 0;
    int done = 0;

    memset(&a, 0, sizeof(a));
    a.name = ArgText(j, args, "name", name_number, sizeof(name_number));
    a.car = ArgText(j, args, "car", car_number, sizeof(car_number));
    a.cars = ArgText(j, args, "cars", cars_number, sizeof(cars_number));
    a.group = ArgText(j, args, "group", cars_number, sizeof(cars_number));
    a.has_value = ArgNumber(j, args, "value", &a.value);
    a.has_seconds = ArgNumber(j, args, "seconds", &a.seconds);
    a.on = ArgFlag(j, args, "on", 1);
    a.all = ArgFlag(j, args, "all", 0);
    a.describe = ArgFlag(j, args, "describe", 0);
    n = JGet(j, args, "cars");
    if (n >= 0 && j->nodes[n].type == J_ARR) {
        for (c = j->nodes[n].child; c >= 0; c = j->nodes[c].next) {
            if (j->nodes[c].type == J_STR) {
                SbAppend(&cars, j->nodes[c].str);
                SbAppend(&cars, ",");
            } else if (j->nodes[c].type == J_NUM) {
                SbPrintf(&cars, "%.0f,", j->nodes[c].num);
            }
        }
        a.cars = cars.data;
    }
    if (strcmp(name, "car_set") == 0) {
        if (ArgFlag(j, args, "reset", 0)) {
            tGame_tool_args reset = a;

            reset.name = "reset";
            error = GameTool(name, &reset, text);
            done = 1;
        }
        if (!error && a.name != NULL) {
            error = GameTool(name, &a, text);
            done = 1;
        }
        n = JGet(j, args, "values");
        if (!error && n >= 0 && j->nodes[n].type == J_OBJ) {
            for (c = j->nodes[n].child; c >= 0; c = j->nodes[c].next) {
                a.name = j->nodes[c].key;
                a.has_value = j->nodes[c].type == J_NUM || j->nodes[c].type == J_BOOL;
                a.value = j->nodes[c].num;
                error |= GameTool(name, &a, text);
                done = 1;
            }
        }
        if (!done) {
            SbAppend(text, "Give name and value, values, or reset=true.");
            error = 1;
        }
    } else {
        error = GameTool(name, &a, text);
    }
    free(cars.data);
    return error;
}

static int CameraHelp(tJson* j, int args, tSb* text) {

    SbAppend(text, CamTune_Algorithm());
    return 0;
}

static int CameraListParams(tJson* j, int args, tSb* text) {
    int i;
    int g = JGet(j, args, "group");
    const char* group = (g >= 0 && j->nodes[g].type == J_STR) ? j->nodes[g].str : NULL;
    int first = 1;

    SbAppend(text, "[");
    for (i = 0; i < CamTune_Count(); i++) {
        const tCam_param* p = CamTune_At(i);

        /* a group also lists its parts: stick = stick, stick_yaw and stick_pitch */
        if (group != NULL && strcmp(group, p->group) != 0 && !(strncmp(group, p->group, strlen(group)) == 0 && p->group[strlen(group)] == '_')) {
            continue;
        }
        SbAppend(text, first ? "\n" : ",\n");
        first = 0;
        ParamJson(text, p);
    }
    SbAppend(text, "\n]");
    return 0;
}

static int CameraSetParams(tJson* j, int args, tSb* text) {
    int is_error = 0;
    int v = JGet(j, args, "values");
    int c;

    if (v < 0 || j->nodes[v].type != J_OBJ) {
        SbAppend(text, "Missing \"values\": an object of parameter name to number.");
        is_error = 1;
    } else {
        for (c = j->nodes[v].child; c >= 0; c = j->nodes[c].next) {
            double applied = 0;

            if (j->nodes[c].type != J_NUM) {
                SbPrintf(text, "%s: not a number, ignored\n", j->nodes[c].key ? j->nodes[c].key : "?");
                is_error = 1;
            } else if (!CamTune_Set(j->nodes[c].key, j->nodes[c].num, &applied)) {
                SbPrintf(text, "%s: unknown parameter (use camera_list_params)\n", j->nodes[c].key);
                is_error = 1;
            } else {
                SbPrintf(text, "%s = %.10g", j->nodes[c].key, applied);
                if (applied != j->nodes[c].num) {
                    SbPrintf(text, " (clamped from %.10g)", j->nodes[c].num);
                }
                SbAppend(text, "\n");
                CamTune_Event("tuning: %s = %.6g", j->nodes[c].key, applied);
            }
        }
        if (text->len == 0) {
            SbAppend(text, "Nothing to change.");
        }
    }
    return is_error;
}

static int CameraResetParams(tJson* j, int args, tSb* text) {
    int is_error = 0;
    int n = JGet(j, args, "names");

    if (n >= 0 && j->nodes[n].type == J_ARR) {
        int c;
        for (c = j->nodes[n].child; c >= 0; c = j->nodes[c].next) {
            if (j->nodes[c].type == J_STR && CamTune_Find(j->nodes[c].str) != NULL) {
                CamTune_Reset(j->nodes[c].str);
                SbPrintf(text, "%s reset\n", j->nodes[c].str);
            } else {
                SbPrintf(text, "%s: unknown parameter\n", j->nodes[c].type == J_STR ? j->nodes[c].str : "?");
                is_error = 1;
            }
        }
    } else {
        CamTune_Reset(NULL);
        SbAppend(text, "All camera parameters are back to their factory defaults.");
    }
    CamTune_Event("tuning: reset");
    return is_error;
}

static int CameraGetState(tJson* j, int args, tSb* text) {

    TelemetryJson(text);
    return 0;
}

static int CameraGetRecent(tJson* j, int args, tSb* text) {
    int i;
    int s = JGet(j, args, "seconds");
    int eo = JGet(j, args, "events_only");
    double seconds = (s >= 0 && j->nodes[s].type == J_NUM) ? j->nodes[s].num : 5.0;
    int events_only = eo >= 0 && j->nodes[eo].type == J_BOOL && j->nodes[eo].num != 0;
    unsigned now = CamTune_Now();
    int n_events = CamTune_EventCount();
    int first = 1;
    int stride;

    if (seconds < 1) {
        seconds = 1;
    }
    if (seconds > 20) {
        seconds = 20;
    }
    SbAppend(text, "{\"events\":[");
    for (i = 0; i < n_events; i++) {
        unsigned t;
        const char* msg;

        CamTune_EventAt(i, &t, &msg);
        if (now - t > (unsigned)(seconds * 1000)) {
            break;
        }
        SbAppend(text, first ? "\n" : ",\n");
        first = 0;
        SbPrintf(text, "{\"ago_ms\":%u,\"event\":", now - t);
        SbJsonString(text, msg);
        SbAppend(text, "}");
    }
    SbAppend(text, "\n]");
    if (!events_only) {
        /* newest first; about 100 rows at most */
        stride = (int)(seconds * 30) / 100 + 1;
        SbAppend(text,
            ",\"sample_columns\":[\"ago_ms\",\"speedo_speed\",\"align\",\"camera_yaw_offset_deg\",\"swing_deg_per_frame\",\"car_yaw_rate\",\"heading_error_deg\","
            "\"flip_wait_ms\",\"flags(1=camera in front,2=spin guard,4=swing,8=flip pending,16=flying)\",\"view\",\"target\",\"base\",\"travel\",\"view_to_travel\","
            "\"d_follow\",\"d_swing\",\"d_flip_swing\",\"d_crash\",\"d_collision\",\"d_external\",\"d_stick\",\"d_correction\",\"state(1=crash hold,2=turn capped,4=travel valid,bits4-7=mode+2)\",\"d_follow_auto\",\"d_follow_stick\",\"d_follow_corr\",\"d_unattributed\",\"d_follow_jump\",\"flip_stage(0=none,1=first,2=waiting,3=second)\"],"
            "\"sample_note\":\"the d_ columns are sums over all frames since the previous kept sample\",\"samples\":[");
        first = 1;
        for (i = 0; i < CamTune_SampleCount(); i += stride) {
            const tCam_sample* sm = CamTune_SampleAt(i);

            if (sm == NULL || now - sm->time_ms > (unsigned)(seconds * 1000)) {
                break;
            }
            SbAppend(text, first ? "\n" : ",\n");
            first = 0;
            SbPrintf(text, "[%u,%.5f,%.3f,%.1f,%.2f,%.2f,%.1f,%.0f,%d,%.1f,%.1f,%.1f,%.1f,%.1f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%d]", now - sm->time_ms, sm->speedo_speed, sm->align,
                sm->camera_yaw_deg, sm->swing_deg_per_frame, sm->car_yaw_rate, sm->heading_error_deg, sm->flip_wait_ms, sm->flags, sm->view, sm->target, sm->base, sm->travel,
                sm->view_to_travel, sm->d_follow, sm->d_swing, sm->d_flip_swing, sm->d_crash, sm->d_collision, sm->d_external, sm->d_stick, sm->d_correction, sm->state, sm->d_follow_auto, sm->d_follow_stick, sm->d_follow_corr, sm->d_unattributed, sm->d_follow_jump, sm->flip_stage);
        }
        SbAppend(text, "\n]");
    }
    SbAppend(text, "}");
    return 0;
}

static int CameraExportChanges(tJson* j, int args, tSb* text) {
    int i;
    int changed = 0;

    for (i = 0; i < CamTune_Count(); i++) {
        const tCam_param* p = CamTune_At(i);

        if (*p->value == p->def) {
            continue;
        }
        changed++;
        SbPrintf(text, "%s: %.10g -> %.10g\n", p->name, p->def, *p->value);
    }
    if (!changed) {
        SbAppend(text, "Nothing differs from the factory defaults.");
    } else {
        SbAppend(text,
            "\nIn src/harness/include/harness/wide_tuning.h, keep the old line as a comment (the factory value) and put the new value on a line below it:\n\n");
        for (i = 0; i < CamTune_Count(); i++) {
            const tCam_param* p = CamTune_At(i);

            if (*p->value == p->def) {
                continue;
            }
            SbPrintf(text, "/* #define %s %.10g */   (factory)\n#define %s %.10g   /* tuned live */\n", p->macro, p->def, p->macro, *p->value);
        }
        SbAppend(text,
            "\nNote: override_idle_ms maps to WIDE_CAM_IDLE_MS; some defaults are used in several places.\n");
    }
    return 0;
}

static int Drive(tJson* j, int args, tSb* text) {
    int is_error = 0;
    int th = JGet(j, args, "throttle");
    int br = JGet(j, args, "brake");
    int st = JGet(j, args, "steer");
    int rc = JGet(j, args, "recover");
    int se = JGet(j, args, "seconds");
    int any = th >= 0 || br >= 0 || st >= 0 || rc >= 0;
    int seat = (int)JNumberOr(j, args, "seat", 0.0);
    int no_seat = seat < 0 || seat >= Drive_Players();
    const tDrive_telemetry* t = Drive_Telemetry(no_seat ? 0 : seat);
    int fresh = t->valid && (int)(CamTune_Now() - t->updated_ms) < 500;

    if (no_seat) {
        SbPrintf(text, "There is no player %d: %d sit at this computer, the first one is 0. This is player 0.\n", seat, Drive_Players());
        is_error = 1;
    } else if (any) {
        if (!fresh || !t->racing) {
            SbAppend(text, "No command was set: the car cannot be driven now (no race running, the race is over, the car is wrecked or the start is still counting down).\n");
            is_error = 1;
        } else {
            Drive_Set(seat, (th >= 0 && j->nodes[th].type == J_NUM) ? j->nodes[th].num : 0.0, (br >= 0 && j->nodes[br].type == J_NUM) ? j->nodes[br].num : 0.0,
                (st >= 0 && j->nodes[st].type == J_NUM) ? j->nodes[st].num : 0.0, rc >= 0 && j->nodes[rc].type == J_BOOL && j->nodes[rc].num != 0.0,
                (se >= 0 && j->nodes[se].type == J_NUM) ? j->nodes[se].num : 1.0);
            SbAppend(text, "Command set.\n");
        }
    }
    SbPrintf(text, "{\"race_running\":%s,\"can_drive\":%s,\"race_finished\":%s,\"wrecked\":%s,\"waiting_for_start\":%s,\"command_in_force\":%s,\"player_input_overrides\":%s,",
        fresh ? "true" : "false", fresh && t->racing ? "true" : "false", t->race_finished ? "true" : "false", t->wrecked ? "true" : "false",
        t->waiting_for_start ? "true" : "false", Drive_ActiveFor(no_seat ? 0 : seat) ? "true" : "false", t->player_override ? "true" : "false");
    SbAppend(text, "\"speed_mph\":");
    SbNumber(text, t->speed_mph);
    SbPrintf(text, ",\"gear\":%d,\"position\":[", t->gear);
    SbNumber(text, t->x);
    SbAppend(text, ",");
    SbNumber(text, t->y);
    SbAppend(text, ",");
    SbNumber(text, t->z);
    SbAppend(text, "],\"heading_deg\":");
    SbNumber(text, t->heading_deg);
    SbAppend(text, "}");
    return is_error;
}

static int CameraStick(tJson* j, int args, tSb* text) {
    int is_error = 0;
    int x = JGet(j, args, "x");
    int y = JGet(j, args, "y");
    int se = JGet(j, args, "seconds");
    const tCam_telemetry* t = &gCamTelemetry;
    int live = t->valid && CamTune_Now() - t->updated_ms < 500 && gCamTune_idle_why == NULL;

    if (x >= 0 || y >= 0) {
        if (!live || !t->gamepad_connected) {
            SbAppend(text, !live ? "No command was set: the outside camera is not in use now.\n" : "No command was set: the controller is not the active device (touch it once).\n");
            is_error = 1;
        } else {
            CamStick_Command((x >= 0 && j->nodes[x].type == J_NUM) ? j->nodes[x].num : 0.0, (y >= 0 && j->nodes[y].type == J_NUM) ? j->nodes[y].num : 0.0,
                (se >= 0 && j->nodes[se].type == J_NUM) ? j->nodes[se].num : 1.0);
            SbAppend(text, "Command set.\n");
        }
    }
    StickJson(text);
    return is_error;
}

static int CameraRecord(tJson* j, int args, tSb* text) {
    int is_error = 0;
    int a = JGet(j, args, "action");
    int sec = JGet(j, args, "seconds");
    const char* action = (a >= 0 && j->nodes[a].type == J_STR) ? j->nodes[a].str : "start";

    if (strcmp(action, "stop") == 0) {
        CamTune_RecordStop();
    } else if (strcmp(action, "start") == 0) {
        if (!CamTune_RecordStart((sec >= 0 && j->nodes[sec].type == J_NUM) ? j->nodes[sec].num : 10.0)) {
            SbAppend(text, "Could not start the recording.");
            is_error = 1;
        }
    }
    SbPrintf(text, "{\"recording\":%s,\"rows\":%d,\"seconds\":%.2f}", CamTune_RecordActive() ? "true" : "false", CamTune_RecordCount(), CamTune_RecordSeconds());
    return is_error;
}

static int CameraGetRecording(tJson* j, int args, tSb* text) {
    int of = JGet(j, args, "offset");
    int ln = JGet(j, args, "limit");
    int off = (of >= 0 && j->nodes[of].type == J_NUM) ? (int)j->nodes[of].num : 0;
    int lim = (ln >= 0 && j->nodes[ln].type == J_NUM) ? (int)j->nodes[ln].num : 500;
    int total = CamTune_RecordCount();
    int k;

    if (lim < 1 || lim > 2000) {
        lim = lim < 1 ? 1 : 2000;
    }
    off = off < 0 ? 0 : off > total ? total
                                    : off;
    SbPrintf(text, "rows %d, from %d, recording %s\nseq,t_ms,view,target,base,travel,view_to_travel,d_follow,d_swing,d_flip_swing,d_crash,d_collision,d_external,d_stick,d_correction,offset,swing_dpf,stick_x,stick_y,mode,side,spin,crash_hold,flying,capped,travel_ok,swinging,cockpit,spin_reason,d_follow_auto,d_follow_stick,d_follow_corr,d_unattributed,d_follow_jump,pitch,stick_yaw_deg_s,stick_pitch_deg_s,flip_stage,rt,lt,gas,push_ms2,speed_mph,revs,gear\n",
        total, off, CamTune_RecordActive() ? "ACTIVE" : "stopped");
    for (k = off; k < total && k < off + lim; k++) {
        const tCam_frame* f = CamTune_RecordAt(k);

        SbPrintf(text, "%u,%u,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.3f,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.1f,%.1f,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.0f,%d\n", f->seq, f->time_ms, f->view, f->target, f->base,
            f->travel, f->view_to_travel, f->d_follow, f->d_swing, f->d_flip_swing, f->d_crash, f->d_collision, f->d_external, f->d_stick, f->d_correction, f->offset, f->swing_dpf,
            f->stick_x, f->stick_y, f->mode, f->flags & 1, (f->flags >> 1) & 1, (f->flags >> 2) & 1, (f->flags >> 3) & 1, (f->flags >> 4) & 1, (f->flags >> 5) & 1, (f->flags >> 6) & 1,
            (f->flags >> 7) & 1, f->spin_reason, f->d_follow_auto, f->d_follow_stick, f->d_follow_corr, f->d_unattributed, f->d_follow_jump, f->pitch, f->stick_yaw_v, f->stick_pitch_v, f->flip_stage, f->rt, f->lt, f->gas, f->push, f->speed_mph, f->revs, f->gear);
    }
    if (off + lim < total) {
        SbPrintf(text, "(more: next offset %d)\n", off + lim);
    }
    return 0;
}

static int GameGetState(tJson* j, int args, tSb* text) {
    int f = JGet(j, args, "format");
    int json = f >= 0 && j->nodes[f].type == J_STR && strcmp(j->nodes[f].str, "json") == 0;
    char* r = json ? GameState_Json() : GameState_Brief();

    if (r == NULL) {
        SbAppend(text, json ? "{\"race\":null,\"note\":\"no race is running\"}" : "No race is running (nothing to report).");
    } else {
        SbAppend(text, r);
        free(r);
    }
    return 0;
}

static int GameWait(tJson* j, int args, tSb* text) {
    int is_error = 0;
    static const char* flags[] = { "checkpoint_passed", "collision", "stopped", "race_finished" };
    int k;
    int n;

    gMcp_later.mask = 0;
    for (k = 0; k < 4; k++) {
        n = JGet(j, args, flags[k]);
        if (n >= 0 && j->nodes[n].type == J_BOOL && j->nodes[n].num != 0.0) {
            gMcp_later.mask |= 1u << k;
        }
    }
    n = JGet(j, args, "speed_above");
    if (n >= 0 && j->nodes[n].type == J_NUM) {
        gMcp_later.mask |= 16u;
        gMcp_later.speed_above = j->nodes[n].num;
    }
    n = JGet(j, args, "speed_below");
    if (n >= 0 && j->nodes[n].type == J_NUM) {
        gMcp_later.mask |= 32u;
        gMcp_later.speed_below = j->nodes[n].num;
    }
    n = JGet(j, args, "wall_closer_than");
    if (n >= 0 && j->nodes[n].type == J_NUM) {
        gMcp_later.mask |= 64u;
        gMcp_later.wall = j->nodes[n].num;
    }
    n = JGet(j, args, "timeout");
    gMcp_later.timeout_ms = (unsigned)(((n >= 0 && j->nodes[n].type == J_NUM) ? j->nodes[n].num : 10.0) * 1000.0);
    if (gMcp_later.timeout_ms > 60000u) {
        gMcp_later.timeout_ms = 60000u;
    }
    if (gMcp_later.mask == 0 || !gGame_state.valid) {
        SbAppend(text, gMcp_later.mask == 0 ? "Give at least one condition (checkpoint_passed, collision, stopped, race_finished, speed_above, speed_below, wall_closer_than)." : "No race is running.");
        is_error = 1;
    } else {
        gMcp_later.requested = 1;
        gMcp_later.wait = 1;
    }
    return is_error;
}

static int GameGetMap(tJson* j, int args, tSb* text) {
    int is_error = 0;
    int fn = JGet(j, args, "first_node");
    int mn = JGet(j, args, "max_nodes");
    char* r = GameState_MapJson((fn >= 0 && j->nodes[fn].type == J_NUM) ? (int)j->nodes[fn].num : 0, (mn >= 0 && j->nodes[mn].type == J_NUM) ? (int)j->nodes[mn].num : 400);

    if (r == NULL) {
        SbAppend(text, "No race is running (no map).");
        is_error = 1;
    } else {
        SbAppend(text, r);
        free(r);
    }
    return is_error;
}

static int CrashReports(tJson* j, int args, tSb* text) {

    static tCrash_report reports[40];
    int count = CrashReports_List(reports, 40);
    int i;
    int k;

    if (CrashReports_Dir()[0] == '\0') {
        SbAppend(text, "This platform does not write crash reports (only Windows does).");
    } else if (count == 0) {
        SbPrintf(text, "No crash reports. The game writes them to %s when it crashes.", CrashReports_Dir());
    } else {
        SbAppend(text, "{\"folder\":");
        SbJsonString(text, CrashReports_Dir());
        SbAppend(text, ",\"reports\":[");
        for (i = 0; i < count; i++) {
            char ver[80], err[120], top[300], path[900];
            int complete;
            int has_dump = 0;

            for (k = 0; k < reports[i].file_count; k++) {
                size_t l2 = strlen(reports[i].files[k].name);

                if (l2 > 4 && strcmp(reports[i].files[k].name + l2 - 4, ".dmp") == 0) {
                    has_dump = 1;
                }
            }
            CrashReports_Summary(&reports[i], ver, sizeof(ver), err, sizeof(err), top, sizeof(top), &complete);
            SbPrintf(text, "%s{\"id\":", i ? "," : "");
            SbJsonString(text, reports[i].id);
            SbAppend(text, ",\"version\":");
            SbJsonString(text, ver);
            SbAppend(text, ",\"exception\":");
            SbJsonString(text, err);
            SbAppend(text, ",\"top_frame\":");
            SbJsonString(text, top);
            SbPrintf(text, ",\"complete\":%s,\"has_dump\":%s,\"files\":[", complete ? "true" : "false", has_dump ? "true" : "false");
            for (k = 0; k < reports[i].file_count; k++) {
                const char* fn = reports[i].files[k].name;
                size_t fl = strlen(fn);

                CrashReports_Path(reports[i].id, fn, path, sizeof(path));
                SbPrintf(text, "%s{\"name\":", k ? "," : "");
                SbJsonString(text, fn);
                SbPrintf(text, ",\"type\":\"%s\",\"size\":%ld,\"path\":", (fl > 4 && strcmp(fn + fl - 4, ".dmp") == 0) ? "minidump" : "text", reports[i].files[k].size);
                SbJsonString(text, path);
                SbAppend(text, "}");
            }
            SbAppend(text, "]}");
        }
        SbAppend(text, "]}");
    }
    return 0;
}

static int CrashReportFile(tJson* j, int args, tSb* text) {
    int is_error = 0;
    static tCrash_report reports[40];
    int count = CrashReports_List(reports, 40);
    int ii = JGet(j, args, "id");
    int nn = JGet(j, args, "name");
    int sc = JGet(j, args, "section");
    int of = JGet(j, args, "offset");
    int ln = JGet(j, args, "length");
    const char* id = (ii >= 0 && j->nodes[ii].type == J_STR) ? j->nodes[ii].str : (count > 0 ? reports[0].id : "");
    const char* fname = (nn >= 0 && j->nodes[nn].type == J_STR) ? j->nodes[nn].str : "dethrace-crash.log";
    long offset = (of >= 0 && j->nodes[of].type == J_NUM) ? (long)j->nodes[of].num : 0;
    long length = (ln >= 0 && j->nodes[ln].type == J_NUM) ? (long)j->nodes[ln].num : -1;
    size_t fl = strlen(fname);
    char path[900];

    if (id[0] == '\0') {
        SbAppend(text, "No crash reports.");
        is_error = 1;
    } else if (!CrashReports_Path(id, fname, path, sizeof(path))) {
        SbAppend(text, "No such crash report file. Use crash_reports to list the report ids and their files.");
        is_error = 1;
    } else if (!(fl > 4 && strcmp(fname + fl - 4, ".dmp") == 0)) {
        size_t tl = 0;
        char* body = CrashReports_LoadText(id, fname, &tl);

        if (body == NULL) {
            SbAppend(text, "The file could not be read (it may still be written).");
            is_error = 1;
        } else {
            const char* from = body;
            size_t avail = tl;
            const char* sec = (sc >= 0 && j->nodes[sc].type == J_STR) ? j->nodes[sc].str : NULL;
            int complete = strstr(body, "--- End of report ---") != NULL;

            if (sec != NULL && sec[0] != '\0') {
                const char* h = body;
                const char* found = NULL;

                while ((h = strstr(h, "--- ")) != NULL) {
                    const char* eol = strchr(h, '\n');
                    const char* hit = strstr(h, sec);

                    if ((h == body || h[-1] == '\n') && hit != NULL && eol != NULL && hit < eol) {
                        found = h;
                        break;
                    }
                    h += 4;
                }
                if (found == NULL) {
                    SbPrintf(text, "No section containing '%s'. Call without section to list them.", sec);
                    is_error = 1;
                } else {
                    const char* end = strstr(found + 4, "\n--- ");

                    from = found;
                    avail = end != NULL ? (size_t)(end + 1 - found) : (size_t)(body + tl - found);
                }
            }
            if (!is_error) {
                if (length < 1) {
                    length = 60000;
                }
                if (length > 200000) {
                    length = 200000;
                }
                if (offset < 0 || (size_t)offset > avail) {
                    offset = (long)avail;
                }
                if ((size_t)(offset + length) > avail) {
                    length = (long)avail - offset;
                }
                SbAppend(text, "{\"id\":");
                SbJsonString(text, id);
                SbAppend(text, ",\"name\":");
                SbJsonString(text, fname);
                SbPrintf(text, ",\"complete\":%s,\"size\":%lu,\"offset\":%ld,\"length\":%ld,\"eof\":%s,\"next_offset\":%ld", complete ? "true" : "false", (unsigned long)avail, offset,
                    length, (size_t)(offset + length) >= avail ? "true" : "false", offset + length);
                if (sec == NULL || sec[0] == '\0') {
                    const char* h = body;
                    int first = 1;

                    SbAppend(text, ",\"sections\":[");
                    while ((h = strstr(h, "--- ")) != NULL) {
                        const char* eol = strchr(h, '\n');

                        if ((h == body || h[-1] == '\n') && eol != NULL) {
                            char hd[120];
                            size_t hl = (size_t)(eol - h) < sizeof(hd) - 1 ? (size_t)(eol - h) : sizeof(hd) - 1;

                            memcpy(hd, h, hl);
                            hd[hl] = '\0';
                            SbPrintf(text, "%s", first ? "" : ",");
                            SbJsonString(text, hd);
                            first = 0;
                        }
                        h += 4;
                    }
                    SbAppend(text, "]");
                }
                SbAppend(text, ",\"text\":");
                {
                    char* piece = (char*)malloc((size_t)length + 1);

                    if (piece != NULL) {
                        memcpy(piece, from + offset, (size_t)length);
                        piece[length] = '\0';
                        SbJsonString(text, piece);
                        free(piece);
                    } else {
                        SbAppend(text, "\"\"");
                    }
                }
                SbAppend(text, "}");
            }
            free(body);
        }
    } else {
        static unsigned char chunk[393216];
        char err[300];
        char sha[65];
        long got = 0;
        long total = 0;

        if (length < 1) {
            length = 262144;
        }
        if (length > (long)sizeof(chunk)) {
            length = (long)sizeof(chunk);
        }
        if (!CrashReports_Read(id, fname, offset, length, chunk, &got, &total, err, sizeof(err))) {
            SbAppend(text, err);
            is_error = 1;
        } else {
            if (!CrashReports_Sha256(id, fname, sha)) {
                Text_Copy(sha, sizeof(sha), "");
            }
            SbAppend(text, "{\"id\":");
            SbJsonString(text, id);
            SbAppend(text, ",\"name\":");
            SbJsonString(text, fname);
            SbAppend(text, ",\"path\":");
            SbJsonString(text, path);
            SbPrintf(text, ",\"mime\":\"application/octet-stream\",\"size\":%ld,\"sha256\":\"%s\",\"offset\":%ld,\"length\":%ld,\"eof\":%s,\"next_offset\":%ld,\"data_base64\":\"", total, sha, offset, got,
                offset + got >= total ? "true" : "false", offset + got);
            SbBase64(text, chunk, (size_t)got);
            SbAppend(text, "\"}");
        }
    }
    return is_error;
}

static int GameInfo(tJson* j, int args, tSb* text) {

    const char* ver = Harness_CrashVersion();

    SbAppend(text, "{\"version\":");
    SbJsonString(text, ver);
    SbAppend(text, ",\"build_date\":");
    SbJsonString(text, __DATE__ " " __TIME__);
#if defined(_WIN32)
    SbAppend(text, ",\"platform\":\"windows\"");
#elif defined(__APPLE__)
    SbAppend(text, ",\"platform\":\"macos\"");
#else
    SbAppend(text, ",\"platform\":\"linux\"");
#endif
    SbPrintf(text, ",\"developer_mode\":%s,\"mcp_port\":%d,\"game_clock_ms\":%u", harness_game_config.developer ? "true" : "false", harness_game_config.mcp_port, CamTune_Now());
    SbPrintf(text, ",\"final_version\":%s,\"features\":{", Feature_IsFinalVersion(ver) ? "true" : "false");
    for (int f = 0; f < eFeature_count; f++) {
        SbPrintf(text, "%s\"%s\":%s", f > 0 ? "," : "", Feature_Name(f), Feature_On(f) ? "true" : "false");
    }
    SbAppend(text, "}}");
    return 0;
}

static int TelemetryGet(tJson* j, int args, tSb* text) {
    int is_error = 0;
    is_error = !Mcp_Telemetry(text, j, args);
    return is_error;
}

static int GameFiles(tJson* j, int args, tSb* text) {
    int is_error = 0;
    int ls = JGet(j, args, "list");
    int nm = JGet(j, args, "name");
    int of = JGet(j, args, "offset");
    int ln = JGet(j, args, "length");
    static tCapture_file files[40];
    int count = Capture_ListFiles(files, 40);
    char err[300];
    int i;

    if (ls >= 0 && j->nodes[ls].type == J_BOOL && j->nodes[ls].num != 0.0) {
        SbAppend(text, "[");
        for (i = 0; i < count; i++) {
            SbPrintf(text, "%s{\"name\":\"%s\",\"size\":%ld,\"age_s\":%ld}", i ? "," : "", files[i].name, files[i].size, files[i].age_s);
        }
        SbAppend(text, "]");
    } else {
        const char* fname = (nm >= 0 && j->nodes[nm].type == J_STR) ? j->nodes[nm].str : (count > 0 ? files[0].name : "");
        long offset = (of >= 0 && j->nodes[of].type == J_NUM) ? (long)j->nodes[of].num : 0;
        long length = (ln >= 0 && j->nodes[ln].type == J_NUM) ? (long)j->nodes[ln].num : 262144;
        static unsigned char chunk[393216];
        long got = 0;
        long total = 0;

        if (length < 1) {
            length = 1;
        }
        if (length > (long)sizeof(chunk)) {
            length = (long)sizeof(chunk);
        }
        if (fname[0] == 0) {
            SbAppend(text, "There are no saved captures yet.");
            is_error = 1;
        } else if (!Capture_ReadFile(fname, offset, length, chunk, &got, &total, err, sizeof(err))) {
            SbAppend(text, err);
            is_error = 1;
        } else {
            const char* ext = fname + strlen(fname) - 3;

            SbAppend(text, "{\"name\":");
            SbJsonString(text, fname);
            SbPrintf(text, ",\"mime\":\"%s\",\"size\":%ld,\"offset\":%ld,\"length\":%ld,\"eof\":%s,\"next_offset\":%ld,\"data_base64\":\"",
                strcmp(ext, "png") == 0 ? "image/png" : strcmp(ext, "gif") == 0 ? "image/gif"
                    : strcmp(ext, "csv") == 0                                   ? "text/csv"
                                                                                : "video/mp4",
                total, offset, got, offset + got >= total ? "true" : "false", offset + got);
            SbBase64(text, chunk, (size_t)got);
            SbAppend(text, "\"}");
        }
    }
    return is_error;
}

static int GameCapture(tJson* j, int args, tSb* text) {
    int is_error = 0;
    int m = JGet(j, args, "media");
    int a = JGet(j, args, "action");
    int sec = JGet(j, args, "seconds");
    int sc = JGet(j, args, "scale");
    const char* media = (m >= 0 && j->nodes[m].type == J_STR) ? j->nodes[m].str : "image";
    const char* action = (a >= 0 && j->nodes[a].type == J_STR) ? j->nodes[a].str : "start";
    double seconds = (sec >= 0 && j->nodes[sec].type == J_NUM) ? j->nodes[sec].num : 0.0;
    int scale = (sc >= 0 && j->nodes[sc].type == J_NUM) ? (int)j->nodes[sc].num : 0;
    char msg[700];

    msg[0] = 0;
    if (strcmp(action, "stop") == 0) {
        is_error = !Capture_Stop(msg, sizeof(msg));
    } else if (strcmp(action, "status") == 0) {
        Capture_Status(msg, sizeof(msg));
    } else if (strcmp(media, "image") == 0) {
        int sv = JGet(j, args, "save");

        gMcp_later.wait = 0;
        gMcp_later.shot = Capture_RequestShot(scale < 1 ? 1 : scale, !(sv >= 0 && j->nodes[sv].type == J_BOOL && j->nodes[sv].num == 0.0));
        gMcp_later.requested = 1;
        return 0;
    } else {
        is_error = !Capture_Start(media, seconds, scale, msg, sizeof(msg));
    }
    SbAppend(text, msg);
    return is_error;
}

/* Each one writes its answer to text and returns 1 when that says what went wrong */
static const struct {
    const char* name;
    int (*run)(tJson* j, int args, tSb* text);
} kTools[] = {
    { "camera_help", CameraHelp },
    { "camera_list_params", CameraListParams },
    { "camera_set_params", CameraSetParams },
    { "camera_reset_params", CameraResetParams },
    { "camera_get_state", CameraGetState },
    { "camera_get_recent", CameraGetRecent },
    { "camera_export_changes", CameraExportChanges },
    { "drive", Drive },
    { "camera_stick", CameraStick },
    { "camera_record", CameraRecord },
    { "camera_get_recording", CameraGetRecording },
    { "game_get_state", GameGetState },
    { "game_wait", GameWait },
    { "game_get_map", GameGetMap },
    { "crash_reports", CrashReports },
    { "crash_report_file", CrashReportFile },
    { "game_info", GameInfo },
    { "telemetry_get", TelemetryGet },
    { "game_files", GameFiles },
    { "game_capture", GameCapture },
};

void Mcp_ListTools(tSb* out) {

    SbAppend(out, kToolsJson);
    SbAppend(out, kGameToolsJson);
}

void Mcp_CallTool(tJson* j, int args, const char* name, tSb* out) {
    tSb text = { 0, 0, 0 };
    int is_error = 1;
    int count = (int)(sizeof(kTools) / sizeof(kTools[0]));
    int i;

    gMcp_later.requested = 0;
    if (IsGameTool(name)) {
        is_error = CallGameTool(j, args, name, &text);
    } else {
        for (i = 0; i < count && strcmp(name, kTools[i].name) != 0; i++) {
        }
        if (i < count) {
            is_error = kTools[i].run(j, args, &text);
        } else {
            SbPrintf(&text, "Unknown tool: %s", name);
        }
    }
    if (!gMcp_later.requested) {
        ToolText(out, text.data ? text.data : "", is_error);
    }
    free(text.data);
}

#endif
