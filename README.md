# mormiRace

**Carmageddon (1997) on a modern PC: true widescreen, unlocked frame rate, and full game controller support. All in the original software renderer.**

mormiRace is a fork of [Dethrace](https://github.com/dethrace-labs/dethrace), the open source rebuild of the Carmageddon engine. It keeps the original look of the game (the pixel-art software renderer, no OpenGL needed) and adds the things you expect from a game today. It runs on Windows, macOS and Linux.

mormiRace was called Dethrace Wide up to version 1.2.4. The program itself, its settings file and its folders are still called `dethrace`, so your settings and saved games stay where they are.

You need your own copy of Carmageddon (for example from [GOG](https://www.gog.com/game/carmageddon_max_pack)). This project contains no game data.

This is a free, unofficial fan project. It is not connected with or approved by the owners of Carmageddon; the name is only used to say which game it runs.

## The easy way: DOSlib

[DOSlib](https://github.com/mormitech/dos-library) is a desktop app that finds your Carmageddon, installs mormiRace with its widescreen art, sets up the resolution for your screen, and keeps both up to date. Download it, point it at your games folder, press Play.

## Features

### True widescreen
- Any shape of screen, from 4:3 to 32:9. You get **more of the world at the sides**, not a stretched picture.
- The whole game is widened: HUD, menus, map, wreck gallery, race summary, countdown, mirror and the cockpit.
- 16:9 and 21:9 cockpit pictures (installed by DOSlib, or from the `dethrace-wide-art.zip` in the first release). 16:9 screens get the 21:9 cockpit cut down to fit.
- Based on TRPB's [dethrace-slop-pack](https://github.com/TRPB/dethrace-slop-pack) widescreen work, ported to work in the software renderer.
- Set it with `--width=3440 --height=1440` (or just `--aspect=21:9`), or in `dethrace.ini`: `[Slop]`, `Width`, `Height`.

### Unlocked frame rate
- No more 60 fps cap. The game follows your display: 120, 144, 240 Hz, whatever you have. Vsync keeps it smooth.
- You can still set a limit with `--fps=N`.
- Vsync off: `--no-vsync`, or `VSync = 0` under `[General]` in `dethrace.ini`, or while you play over MCP (developer mode): `camera_set_params` with `vsync` 0 or 1. Up to 500 fps; the picture can tear.
- The game plays the same at every frame rate: steering, camera, opponents, pedestrians, damage, repairs and effects go by time, not by frames.
- The Options menu has working sound volume sliders on every system, on by default.

### Game controller support
Plug in an Xbox style controller and play, like in GTA. No button mapping needed. Everything is **analog**: a light touch gives a light result.

| Control | Action |
|---|---|
| Right trigger | Gas pedal: the pull asks for a speed (pull x the car's top speed); a slight pull gives a slight push, a deeper one a stronger push, and the car eases into its speed and holds it. From about 95% of the pull it is full power |
| Left trigger | Brake, and reverse when stopped (analog, holds at your pull) |
| Left stick | Steer (analog, gentler at high speed) |
| A | Handbrake (menus: select; after the race: skip the bonus count and go on to the summary) |
| X | Switch between outside view and cockpit |
| B | Repair the car, like Backspace: hold it, or press it twice quickly to repair everything (menus: back) |
| Y | Recover the car |
| Back (small left button) | Map |
| Start (small right button) | Menu, same as Esc |
| Left stick press | Horn |
| Right stick press (hold) | Look back; let go for the normal view |
| Right stick left / right | Swing the outside camera around the car; it drifts back behind the car on its own |
| Right stick left / right (cockpit) | Look left / right |
| Right stick up / down | Raise or lower the outside camera, and it eases back |
| D-pad up / down | Zoom the outside camera closer or further |
| RB (hold) | In a game with several players: say something. The right stick or the D-pad chooses, letting go sends |
| LB (hold) | The wheel: record a video, frames per second and more, see below |
| Any stick or D-pad | Navigate the menus, one direction at a time |

The controller vibrates: a light tap when you hit a pedestrian, and stronger the harder you crash into a wall, a car or an object.

In the cockpit, pushing the left stick hard also looks into the corner. Keyboard controls are unchanged and work together with the controller.

#### More keys
For keyboards without Insert, Delete, End and Page Down, like a MacBook's; the original's keys work too.

| Key | What it does |
|---|---|
| 1, 2, 3 | Buy the next level of armour, power, offence (A, P, O; only in games with several players) |
| R | Recover the car, like Insert |
| F | Show or hide the frames per second |
| T | Weather: snow, rain, none (only with `--developer`) |
| V | Vsync on or off |

A key that you have chosen for something else in the options keeps that. When two players share one keyboard, they need all keys: 1, 2, 3 and G (recover) are the left player's, 8, 9, 0 and Enter the right player's, and F, T and V are not available.

#### The wheel
Hold **LB** for half a second in a race and a translucent wheel fades in (a shorter LB press does nothing, it is kept free for another action). Move the right stick and a bloody hand (the game's own cursor) points at a slot on the ring, in the direction of the stick, like the GTA and RDR wheels; pushing it past 15% of its way is enough. The hand is only there while you push the stick further than that: let go of the stick and nothing is selected. **Let go of LB with the pointer on an item to run it** (no hand, an empty slot, or letting go in a menu: nothing happens). While the wheel is open, the right stick does not move the camera and A does not handbrake. Items: **Record** and **Toggle FPS** (shows or hides the frames per second in the top right corner, only that number, in the font of the I key's display), **Toggle vsync** and **Save telemetry** (the last 60 seconds of your drive, as a file that an AI assistant can read over MCP). In multiplayer games **Armour**, **Power** and **Offence** (the letters A, P and O of the bars on the right) buy the next level for the shown price. **RB** changes the highlighted item's option: Record is *video* (default), *gif* or *screenshot*; while a recording runs the item reads **STOP**. The wheel is gone before a screenshot or recording starts. **Videos have the sound of the game**, effects and music, as loud as you play; gifs are silent. The files are in the folder `dethrace-captures` of the temporary files; on macOS and Linux a video needs [ffmpeg](https://ffmpeg.org).

**Weather**: it always snows in Slalom Slayfest and every second time in Fridge Racer and Chiller; on all other tracks it rains every fifth time.

Only in developer mode (`--developer`, or `--dev`) you can choose it: **Weather** (*snow* or *rain*, on and off: flakes or drops in the 3D world around the camera, so they come towards you as you drive, are hidden by what is in front of them, and do not fall under bridges or in tunnels; their number is fixed, whatever the size of the map, see `weather.c`), and RB changes between snow and rain.

### Split screen for 2 to 4 players
Play the original's multiplayer games on one screen: *New network game*, and *Split screen* if the game asks.
- **Who plays?** Everybody presses A on their controller, or Space or Enter on the keyboard. Two players can share one keyboard: W A S D with Space, and the arrow keys with Enter. On Windows every keyboard counts for itself: plug in a second one, press Space on it, and each player has all keys. macOS and Linux do not tell a game which keyboard a key is on. Up and down choose the name, left and right the place on the screen; with two players, X or Tab switches between side by side and stacked.
- **Player 1 chooses** the game, the options and the track; then everybody chooses a car at the same time.
- **Twelve games**: the original's seven (fight to the death, car crusher, carnage, checkpoint, sudden death, tag and fox) and five new ones: a race over laps, clean the streets, wreck them all, against the law, and the police king. In the new ones the computer's opponents or the police drive too. After every race a table shows the points and what comes next.
- **Everyone for themselves**: every player has their own car, damage, credits, repairs, power-ups, map, horn and vibration, and hears what is near their car.
- **Start or Esc** pauses for everybody. Whoever paused has the menu; one player can leave while the others go on. If a controller is lost, press a button on another one.
- Four players cost about a quarter more computing time than one (measured on an Apple M4 at 1920x1080).
- **Outside view or cockpit** for every player: X, or C and L on the keyboard. In a wide, low view the instruments do not fit.
- **Action replay** for everybody on the whole screen, from the pause menu; the race waits. Y or Enter shows the next player's car, A stops and goes on, X changes the camera, the triggers wind, B goes back to the race.

### Network play
Up to 6 players at several computers, in the same local network or over the internet. To switch it off, start with `--no-feature=NetworkPlay`, or put `NetworkPlay = 0` under `[Features]` in [dethrace.ini](docs/CONFIGURATION.md).
- **Host**: *New network game*, *Network*, *Host game*; choose the game type and the race. **Join**: choose the game in the list at the same place. With *Split screen and network* 2 to 4 players at your computer take part together.
- In the waiting room every player says "ready", or takes it back, with A, Space or Enter. The race starts when all are ready, or when the host presses *Start now*.
- Everybody needs the same version of the game. Windows may ask whether the game may use the network. The host uses UDP port 12286, or the next free one.
- **Chat**, in the race and in the waiting room: hold RB for a list of short messages, or press the key left of 1 and type. The host can silence a player with `/MUTE name` (and `/UNMUTE name`), or send them away with `/KICK name`.
- **Throwing a player out** (host only): in the waiting room go up to the player, or click on them, and press A or Enter twice. In the race hold RB, choose *Throw out* at the end of the list, and do it once more within 10 seconds. A computer that was thrown out cannot come back into this game.
- **Action replay** when the race is over: Y on the controller, or the replay key.
- If a connection breaks, the others wait up to 15 seconds for the player, who keeps their car and score.
- **Password**: X or Tab at the list of games, before *Host game*. The list shows such a game as *locked*, and who chooses it is asked for the password. Capital and small letters are the same. It counts until you change it or close the game, and is never sent.
- By command line: `--host`, `--connect=<address[:port]>`, `--name=`, `--port=`, `--password=` (the same for all; it is never sent), `--wait-for=<players>` (the race starts by itself when so many are there). With `--local-players=2` to `4` several players at one computer take part, with a split screen.
- **Over the internet**: the host's router must let the game in. In the waiting room, press X on the controller or Tab, and once more to confirm: the game asks the router (UPnP) and shows the address for the others. The way in is closed again when the game ends. `--open-router` does it with `--host`. The others press X or Tab at the list of games, type that address (or paste it with Ctrl+V, Command+V on a Mac), and the game appears in the list. The game remembers the address. The host should set a password first, at the same place: anybody who knows the address can try to join. Nothing is encrypted. If it does not work:
  - *The router does not answer* or *refuses*: switch on UPnP in the router's settings, or forward the UDP port shown (normally 12286) to this computer by hand. The address of this computer is at the top of the waiting room.
  - *The port goes to another computer*: start with another one, `--port=12300`.
  - *The provider shares your address*: several customers have the same address, so nobody can reach you. Let somebody else host, or ask the provider for a public address.
  - Windows: allow the game in the firewall, for public networks too if yours is one.
- Not together with the original game. How it works: [docs/MULTIPLAYER.md](docs/MULTIPLAYER.md) and [docs/NETWORK.md](docs/NETWORK.md).

### Quick start
`--keys=arrows` or `--keys=wasd` chooses the keys for driving. Without it, or with `--keys=numpad`, the original's keys count: the number pad. With the arrow keys, W A S D move the camera (W and S zoom); with both, the sound key is N and *look forward* is G. The game's own key files are not changed.

```
dethrace --keys=arrows
```

`--quickstart` skips the logos, the opening animation, the menus and the grid screen. You land in a race on a random track, in a random car with every upgrade at maximum, on the last slot of the grid, and the race starts at once without the countdown. It is only for the first game: when the race ends, the menus work as usual. Developer mode does not switch it on: `--developer` alone starts the game normally, with its menus; add `--quickstart` for both.

```
dethrace --quickstart
```

On the web build use `?quickstart`.

### Tuning
- Every number picked by feel (dead zones, steering, camera timings, spin detection, recorder thresholds) is in [`src/harness/include/harness/wide_tuning.h`](src/harness/include/harness/wide_tuning.h).

### Remembers its window
- Position, size, maximized and full screen are saved when you quit and restored on the next start (`window.ini` next to `dethrace.ini`). `--window` or `--full-screen` on the command line override it.

### Frame time recorder
Hitting a stutter? Press **I** to show the frame counter. While it is on, the game records every frame in memory, and when a frame is more than 10% slower than usual it keeps what was going on around it: files opened, disk reads, CPU use of the game and the whole computer, page faults, time waiting for the display, and what the game was doing. Nothing is written while you play. Turn the counter off (or quit) and a report is written to `dethrace-perf.txt` next to the program, with a summary of what the slow frames had in common. It also says what an average frame costs, part by part (game logic, 3D world, fog, effects, mirror, cockpit, showing the picture), and how many frames per second the game could do if it did not wait for the display.

### Crash reports (Windows)

When the game crashes it writes the report itself (no helper process, no setting to change, also without developer mode): `dethrace-crash.log` and `dethrace-crash.dmp` next to the program, and the same files in a folder every local account can read: `C:\ProgramData\dethrace\crashes\<date-time>-<version>-<pid>\` (the newest 10 are kept). The dump holds the game's memory, so every local account can read that memory.

The text log has the exception and registers (also xmm), values on the stack that point into a module, the bytes around the code and the pointer registers, the whole memory map with the region of the faulting address, the game state (screen, buffers, the last SmokeCircle and SmokeLine arguments), the last log lines, the call stack with function names and line numbers, the stacks of all other threads, and the module list. The first part is written and flushed first (it needs no heap and no symbols), then the symbols, then the dump, so a failure in a later part keeps the earlier ones; a part that crashes is noted in the log. The report is written by a thread made at start-up, so it also works after a stack overflow. The beginning is also written to the Windows Application event log (source `dethrace`, event 1000). The log names the PDB (GUID and age); every release zip has the matching `dethrace.pdb` next to `dethrace.exe`.

Reported: access violations and other exceptions, heap corruption (0xc0000374, seen by a vectored handler), `abort()` and assert failures, invalid parameters passed to the C runtime, stack overflow. A true fail-fast (`__fastfail`, 0xc0000409) and some heap corruptions are ended by Windows without running any code of the program, so no report can be written at that moment. For those the running game keeps a small marker file `C:\ProgramData\dethrace\sessions\<pid>.txt` (game state and the last log lines, rewritten every 5 seconds, deleted on a normal exit or after a finished report); the next start turns the marker of a run that is gone into a report folder ending in `-lost` (at most 5 per start), so such a crash is not silent. It shows the state up to 5 seconds before the end, no stack and no dump.

With developer mode these MCP tools work on the running race:

| Tool | What it does |
| --- | --- |
| `cheat_list`, `cheat` | lists and turns on every power-up and cheat (`electro ray`, `hot_rod`, `credits`, `time`, `freeze_timer`, `god_mode`, `fly`, `repair`, `waste_opponents`...), with an own duration if wanted |
| `car_get` | every detail of the player's car, an opponent or a cop; `describe=true` adds units, ranges and explanations |
| `car_set` | changes attributes one by one or several at once, felt immediately; `reset=true` restores the original car |
| `car_compare` | cars side by side: the opponents, named cars or every car of the game |
| `players_info`, `network_info` | every player of a multiplayer game with status, score, car, levels and damage, and how good the connections are |
| `race_info`, `opponents_info`, `map_info` | the race, every opponent and cop, and the map with checkpoints, special areas and power-ups |

Changes are refused in network games, menus and the action replay.

With developer mode the MCP tools `crash_reports` (list, with every file's path, size and type) and `crash_report_file` (the text log by section or in parts; the dump in base64 parts with SHA-256) read the reports; they only answer while the game runs, so the files are the main route. Anyone who reaches the MCP server (127.0.0.1 only) can read a dump.

Test: the environment variable `DETHRACE_CRASH_TEST` (`read`, `heap`, `heapfree`, `heaplock`, `heapthreads`, `abort`, `stack`, `param`, `asan`, `newmemory`, `exit`, `failfast`) makes the game crash on purpose at start-up; the Windows CI builds run each one and check for exactly one report with a log and a dump (none for `exit`).

## AddressSanitizer version (Windows x64)

The Windows x64 zip has a second program, `dethrace-asan.exe`. It is the same source code, compiled with [AddressSanitizer](https://clang.llvm.org/docs/AddressSanitizer.html) (`-DDETHRACE_ASAN=ON`), so every change to the game is in it too and there is nothing separate to maintain: CI builds and tests both for every release. It checks every single memory access and names the line of code of a bad one at the moment it happens, together with the place where the memory was allocated or freed. That finds what a crash report often cannot: the crash itself may come much later. It is slower and takes more memory, so use it to look for a crash, not to play.

Start it in place of `dethrace.exe`, with the same options (DOSlib has a checkbox for it). The game goes on after a bad access; all of them, each with the game state and the last log lines, are in one report: `C:\ProgramData\dethrace\crashes\<time>-<version>-<process>-asan\dethrace-crash.log`. It needs `clang_rt.asan_dynamic-x86_64.dll`, which is in the zip. The heap guard below is off in this version, since AddressSanitizer does the same and more.

## Heap guard (finding memory that is written outside its block)

Every block BRender allocates (pixelmaps, models, actors, device objects) gets a header and a trailer of known bytes; a freed block is kept in a queue (up to 256 blocks or 32 MB) and a hash of its contents is taken. A part of all blocks is checked every frame, all of them when a block is freed or when the game quits (before BRender is taken down). A block that was written past its end or before its start, written after it was freed, or freed twice is reported with where it was allocated from (module and offset, resolve with the release's `dethrace.pdb`), its size and type, the frame, and the game state. The game goes on. On Windows the report is a folder next to the crash reports (`...-heapguard`, listed by the `crash_reports` MCP tool, at most 3 per run); the log and the MCP event list get a line too. The report shows the block that was damaged: the code that allocated it is the first suspect (it usually wrote too much), and a damaged header or a block that was written after it was freed points at its neighbour. Costs a little memory (128 bytes per block) and a little time per frame. Switch it off with the environment variable `DETHRACE_HEAP_GUARD=0`.
