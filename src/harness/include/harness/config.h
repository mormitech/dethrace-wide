#ifndef HARNESS_CONFIG_H
#define HARNESS_CONFIG_H

#define HARNESS_MAX_PATH 1024 // not MAX_PATH: Windows has one of its own, 260

typedef enum tHarness_game_type {
    eGame_none,
    eGame_carmageddon,
    eGame_splatpack,
    eGame_carmageddon_demo,
    eGame_splatpack_demo,
    eGame_splatpack_xmas_demo,
} tHarness_game_type;

typedef enum {
    eGameLocalization_none,
    eGameLocalization_german,
    eGameLocalization_polish,
    eGameLocalization_french,
} tHarness_game_localization;

typedef struct tHarness_game_info {
    tHarness_game_type mode;
    tHarness_game_localization localization;
    struct {
        // different between carmageddon and splatpack
        char* INTRO_SMK_FILE;
        // different between demo and full game
        char* GERMAN_LOADSCRN;
        // some versions have an ascii table built-in, others provide it through KEYBOARD.COK
        int requires_ascii_table;
        // built-in keyboard look-up table for certain localized Carmageddon releases
        int* ascii_table;
        // built-in shifted keyboard look-up table for certain localized Carmageddon releases
        int* ascii_shift_table;
    } defines;
    int data_dir_has_3dfx_assets;
} tHarness_game_info;

typedef struct tHarness_game_dir {
    char name[256];
    char directory[HARNESS_MAX_PATH];
} tHarness_game_dir;

enum { eKey_layout_file, eKey_layout_arrows, eKey_layout_wasd };

typedef struct tHarness_game_config {
    int enable_cd_check;
    int physics_per_frame;
    float fps;
    int freeze_timer;
    unsigned demo_timeout;
    int enable_diagnostics;
    float volume_multiplier;
    int start_full_screen;
    // --window or --full-screen on the command line beats the remembered window state
    int window_mode_forced;
    int gore_check;
    int sound_options;

    int verbose;
    int opengl_3dfx_mode;
    int game_completed;
    // --keys=numpad, arrows or wasd: without it the game's own key file counts, which has the number pad
    int key_layout; // eKey_layout_*
    // --quickstart: skip the intro and menus, start a race with a random car and track at once (with or without --developer)
    int quickstart;
    // --local-players=N: quickstart with 2 to 4 players at this computer; --game-type=0..8 (tNet_game_type), -1 = as chosen last in the menus
    int local_players;
    // two players: 0 by the shape of the screen, 1 side by side, 2 one above the other
    int split_direction;
    int game_type;
    int laps; // --laps=N: of game type 7, 0 = as many as the track has
    // --mcp-port=N (or --mcp): an MCP server for live camera tuning on 127.0.0.1:N. 0 = off
    int mcp_port;
    // --developer (or --dev): developer mode = the LB roster, the MCP server (default port) and a frozen race clock
    int developer;

    int install_signalhandler;
    int no_bind;
    // Network game: --host and --connect=address go there without the menus. docs/MULTIPLAYER.md, "Network"
    int net_host;
    char net_connect[64];
    int net_wait; // --wait-for=N: the host starts the first race by itself once N players are there
    char net_name[32];
    int net_open_router; // --open-router: the host asks the router to let the others in from the internet, as with X in the waiting room
    char net_password[32]; // --password=: of the game one hosts or joins; "" = none
    int net_port; // --port=N; 0 = the first free one from 12286 on
    char network_adapter_name[256];
    char platform_name[256];

    char selected_dir[HARNESS_MAX_PATH];
    int game_dirs_count;
    tHarness_game_dir game_dirs[10];
    char default_game[256];

    // Widescreen (ported from TRPB's dethrace-slop-pack). Window size in pixels;
    // the aspect ratio of the picture follows it. 0 = game default (4:3).
    int screen_width;
    int screen_height;
} tHarness_game_config;

extern tHarness_game_info harness_game_info;
extern tHarness_game_config harness_game_config;

#endif
