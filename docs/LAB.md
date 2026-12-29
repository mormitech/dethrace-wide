# The lab

The real game without a window, on a simulated clock, with scripted driving. It writes one line per drawn frame, so movement can be measured
instead of judged by eye, at any frame rate, and two versions can be compared on the same drive. For development only: releases do not contain it.

```sh
cmake -B build-lab -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DDETHRACE_PLATFORM_LAB=ON -DDETHRACE_PLATFORM_SDL2=OFF -DDETHRACE_SOUND_ENABLED=OFF
cmake --build build-lab
tools/lab/run.sh <a copy of the game folder> turn.csv LAB_DRIVE=0:0:0.2,2.5:0.3:0.2 LAB_SECONDS=9
tools/lab/measure.py turn.csv
```

| Variable | Meaning | Default |
|---|---|---|
| `LAB_DRIVE` | list of `second:steering:gas`; steering -1 (left) to 1, gas -1 (brake, reverse) to 1, like the controller | `0:0:0.1,3:0.2:0.1` |
| `LAB_LOOK` | the right stick, for the camera: list of `second:x:y`, each -1 to 1 | in the middle |
| `LAB_SECONDS` | length of the drive | 10 |
| `LAB_FPS` | drawn frames per second | 120 |
| `LAB_JITTER` | the game starts each frame up to this many ms late | 0 |
| `LAB_RACE`, `LAB_CAR` | numbers of the race and the car | 0, 0 |
| `LAB_DRIVE_2` to `LAB_DRIVE_4` | the same for the other players of `--local-players`, who each have a controller | stands still |
| `LAB_DO` | list of `second:what`, done once: `snow`, `rain`, `clear`, `score_<player>` (one point more), `cockpit`, `mirror`, `map`, `record_<seconds>` (a gif), `smoke_<colour>`, `power_<number of the power-up>`, `barrel_<player>` (the one that shows pedestrians on the map); in a game with several players also `wreck_<player>`, `win_<player>` (from 0), `check_<player>` (through the checkpoint they need next), `target_<number>` (kills, or milliseconds, to win), `press<a, b, x, y, m = map, l = the developer wheel for 2.5 s, or s = Start>_<player>`, `pull_<player>` (their controller is gone), `abandon` and `leave` | |
| `LAB_SOUND` | a file for the sounds: every start, stop and change of volume with its time, channel and number. Nothing is heard | no sound |
| `LAB_DRAWS` | 1 to 4: draws every frame that often and tells at the end how many of the pictures differed from the real one; it must be none | 1 |
| `LAB_SHOW` | 1: prints the pixels that differed | |
| `LAB_PICTURE` | adds a checksum of every picture to the file; with `LAB_PICTURE_EVERY=<seconds>` also saves pictures, with names that start with this | |
| `LAB_WEATHER` | 0 to 99: the number that decides about snow or rain at the start of a race, 0 for as much weather as there can be | no weather |
| `LAB_SPEED` | 1: tells at the end what an average frame cost this computer, by parts (game, world, weather, instruments). Run one at a time. The colours for the window and the display itself are not in it | |
| `LAB_BIN` | another build to run (for `run.sh`) | `build-lab/dethrace` |

## Several players

Add `--local-players=2` (1 to 4) and `--game-type=0` to `11` instead of `--quickstart` to the command of the program: a multiplayer game without a network
(docs/MULTIPLAYER.md, "Session"). The lab then prints a line for a player whenever their state changes: seat, car, wrecked, score, games won. After the end
of a race the lab presses A in the table, and the next one starts; with `LAB_MENU_RACE` it waits for the buttons given there. At the end it says how many views were drawn, and in how many something was drawn outside the player's part of the
screen: it must be none. `--split=side` and `--split=stacked` place two players side by side or one above the other.

`LAB_DO` can do things, `second:what_number`: `check_0` (player 0 passes the next checkpoint), `wreck_1` (player 1), `smash_2` (the third of the computer's cars,
opponents first, then cops), `peds_3` (only 3 pedestrians are left), `replay_1` (player 1 asks for the replay, or it ends), `key_35` (a key, by its number in
`dethrace_scancodes.h`), `pressr_0` (player 0 holds RB, goes down the list of messages and lets go; `pressu_0` one up, to its end, `pressn_0` without the stick).

In every game with several players there is `<LAB_OUT>.cars`: the computer's cars, where they are, what they do (`does`) and after which player (`after`), every
`LAB_CARS_EVERY` ms (500).

## Network

`tools/lab/net.sh <game folder> <result folder> <copies> [VAR=value ...] [-- options]` starts several copies that play a race with each other over the
network of this computer, in real time. The first one is the host.

| Variable | Meaning | Default |
|---|---|---|
| `LAG`, `JITTER` | ms between the host and each other copy, there and back; ms of chance per packet. Between two clients it is twice as much | 0 |
| `LOSS` | percent of lost packets, each way | 0 |
| `PLAYERS` | how many play at each copy, `"2 1 1"` | 1 each |
| `TYPE` | the game type, 0 to 11 | 0 |
| `SECONDS_OF_RACE`, `SECONDS_OF_1` | how long; for copy 1 only | 20 |
| `LAB_DRIVE_OF_1`, `LAB_DO_OF_1` | `LAB_DRIVE`, `LAB_DO` for copy 1 only | |
| `LAB_CHASE_OF_1` | copy 1 steers at the car of this player; the pedals are still those of `LAB_DRIVE` | |
| `LAB_GRID` | 1: start next to each other, so that they meet soon | |
| `LAB_SAVE` | 1: every copy also saves its telemetry | |
| `LAB_TEXTS` | 1: prints what the players are told | |

`LAB_DO` can break things, `second:what_number`: `cut_8` (nothing gets through for 8 seconds), `address_1` (another port, as when changing the Wi-Fi), `gone_2` (player 2 leaves),
`throw_2` (the host throws player 2 out), `leave_0` (to the main menu).

Each copy writes `<n>.csv.net`: where it draws every car in every frame, how old the last message about it was, and the correction.
`tools/lab/netmeasure.py <result folder> [from second]` compares what each copy shows with the player's own copy at the same moment of the race:

```sh
LAG=200 JITTER=20 LOSS=2 LAB_FPS=60 tools/lab/net.sh <copy of the game folder> /tmp/net 2
tools/lab/netmeasure.py /tmp/net 9
```

### Attack
`LAB_NET_NONSENSE=5` makes one copy send five messages with every look at the network that are well formed and make no sense, in the name of itself, of others and of nobody, and now and then
a packet that is no message at all. `LAB_NO_LIMITS=1` for the host keeps it from throwing that copy out, `LAB_NET_WORST=1` adds what ends or restarts a race.
Build the other copies with the memory checker (`-DCMAKE_C_FLAGS=-fsanitize=address`). Do it from a client and from the host, in every game type; nobody else may crash. With `tools/lab/net.sh`
the variable holds for every copy, so all attack each other. In some game types that ends the race for a copy; it then waits in the main menu and has to be stopped by hand.

## Menus

Without `--quickstart` and `--local-players` the program starts in the main menu, and these press the buttons:

| Variable | Meaning | Default |
|---|---|---|
| `LAB_MENU` | list of `second:what` from the start of the program on, each for a tenth of a second: `a_1` is A on the controller of player 2 (from 0; also `b`, `x`, `y`, `s` = Start, `u`, `d`, `l`, `r` = up, down, left, right), `key_57` the key with that scan code, `kone_57` and `ktwo_57` the same on one of two keyboards that are told apart (`LAB_KEYBOARDS=1`), `+2` after it holds it for 2 seconds, `pull_1` pulls that controller out | |
| `LAB_MENU_RACE` | the same with the seconds since the first race began, for the menus in it and after it | |
| `LAB_MENU_PICTURE` | start of the names of the pictures, one every `LAB_MENU_EVERY` seconds | 1 |
| `LAB_MENU_SECONDS` | when to stop if no race began | 1000 |
| `LAB_PADS` | how many controllers there are; 0 to drive with keys: `LAB_MENU_RACE=0:key_200+5` holds the arrow key up for 5 seconds | 1 |

## Replaying a player's drive

With a controller, or in developer mode, the game always remembers the last 60 seconds of the race. **Save telemetry** on the wheel (hold LB) writes them to
`carma-telemetry-<time>.csv` in the `telemetry` folder next to the saved settings, where they stay: `%APPDATA%\dethrace\telemetry` on Windows,
`~/Library/Application Support/dethrace/telemetry` on macOS, `~/.local/share/dethrace/telemetry` on Linux. Over MCP, `telemetry_get` lists them and
reads the wanted columns and part of the time as text, `game_files` hands out the whole file.

The file starts with the race, map and car names, the opponents with their cars, the checkpoints, the settings that differ from the default, an
explanation of the columns, and the last events (crash camera, camera changes, ...) with their race time. Then one line per drawn frame:

- **times**: race time, frame time and the computer's precise clock
- **input**: both sticks, both triggers, every button and key, and what the game made of it (steering, gas, brake, handbrake, gear, horn)
- **the car**: the whole state of the physics, engine, wheels, damage and power-ups
- **the place**: position, heading, speed, position on the map picture, road, lap, next checkpoint, time left, credits, pedestrians near and killed, weather
- **every opponent and cop**: position, place on the map, heading, speed, what it is doing, wrecked or not; and the full physics of the four nearest
- **a multiplayer game**: every player's place, speed and score; with other computers also ping, jitter, lost packets, bytes, how old the last message about each car was
  and how far it was corrected. The file explains the columns itself. Such a drive cannot be replayed
- **the camera**: its matrix and opening angle, inside or outside view, map open or not, its state, and how far each cause turned it in this frame

A minute at 120 fps is about 20 MB.

```sh
tools/lab/stutter.py drive.csv                                  # where it stuttered, and whether it was a late frame, the camera or the car
tools/lab/run.sh <game folder> play.csv LAB_REPLAY=drive.csv    # drives it again with this build; the rec_ columns are the recording
```

| Variable | Meaning | Default |
|---|---|---|
| `LAB_REPLAY` | the saved drive; it chooses the race, the car, the opponents and the settings | |
| `LAB_FROM` | start this many seconds into it | 0 |
| `LAB_RESYNC` | put the car back on the recorded path every so many ms; 0 = never, to try a change of the physics | 40 |
| `LAB_SAVE` | write the lab's own drive to this file; `telemetry` = where Save telemetry puts it | |
| `LAB_SEATS` | 2 to 4: visits that many seats before every frame and changes things in the others; the drive must stay the same | 1 |

The physics makes random choices when tyres slip, so without `LAB_RESYNC` a slide does not go the same way twice. Pedestrians, knocked over
objects and the start countdown are not part of the scene. A drive from another version may lack columns; they count as 0.

`measure.py` compares the turning speed of every frame with that of its neighbours, for the car, the camera and the car as seen on the screen.
Several drives can run at the same time.

A drive is not perfectly repeatable: about one in ten differs in the last digits from some moment on (seen at a collision with another car), always in
the same few ways. The cause is not found. It is not the clock, a thread, an unset local variable or the place of the program in memory. Compare several
drives before calling a small difference a change.

`same.sh` compares two builds in twelve races, half of them for the camera, frame by frame, for changes that must not change the game; it runs one drive at a time. Everything but the picture on a screen, the sound and a real controller is the game's own code.
