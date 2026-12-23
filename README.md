# Dethrace Wide

**Carmageddon (1997) on a modern PC: true widescreen, unlocked frame rate, and full game controller support. All in the original software renderer.**

Dethrace Wide is a fork of [Dethrace](https://github.com/dethrace-labs/dethrace), the open source rebuild of the Carmageddon engine. It keeps the original look of the game (the pixel-art software renderer, no OpenGL needed) and adds the things you expect from a game today. It runs on Windows, macOS and Linux.

You need your own copy of Carmageddon (for example from [GOG](https://www.gog.com/game/carmageddon_max_pack)). This project contains no game data.

## The easy way: DOSlib

[DOSlib](https://github.com/mormitech/dos-library) is a desktop app that finds your Carmageddon, installs Dethrace Wide with its widescreen art, sets up the resolution for your screen, and keeps both up to date. Download it, point it at your games folder, press Play.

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
- The Options menu has working sound volume sliders on every system, on by default.

### Game controller support
Plug in an Xbox style controller and play, like in GTA. No button mapping needed. Everything is **analog**: a light touch gives a light result.

| Control | Action |
|---|---|
| Right trigger | Accelerate (analog) |
| Left trigger | Brake, and reverse when stopped (analog, holds at your pull) |
| Left stick | Steer (analog, gentler at high speed) |
| A | Handbrake (menus: select) |
| X | Switch between outside view and cockpit |
| B | Mirror (menus: back) |
| Y | Recover the car |
| Back (small left button) | Map |
| Start (small right button) | Menu, same as Esc |
| Right stick left / right | Swing the outside camera around the car; it drifts back behind the car on its own |
| Right stick left / right (cockpit) | Look left / right |
| Right stick up / down | Raise or lower the outside camera, and it eases back |
| D-pad up / down | Zoom the outside camera closer or further |
| LB (hold) | Developer roster (only with `--developer`), see below |
| Any stick or D-pad | Navigate the menus, one direction at a time |

In the cockpit, pushing the left stick hard also looks into the corner. Keyboard controls are unchanged and work together with the controller.

#### Developer roster
Only in developer mode (`--developer`, or `--dev`): hold **LB** for half a second in a race and a translucent wheel of developer items fades in (a shorter LB press does nothing, it is kept free for another action). Move the right stick and a bloody hand (the game's own cursor) points at a slot on the ring, in the direction of the stick, like the GTA and RDR wheels; even a slight push picks a slot. **Let go of LB with the pointer on an item to run it** (an empty slot, or letting go in a menu, cancels). The pointer starts at the slot of the last opening (slot 0 the first time). While the wheel is open, the right stick does not move the camera and A does not handbrake. Items: **Snow** (only listed: the effect is written but not switched on, `ROSTER_ITEMS_ACTIVE` in `devroster.c`) and **Record**. **RB** changes the highlighted item's option: Record is *video* (default), *gif* or *screenshot*; while a recording runs the item reads **STOP**. The wheel is gone before a screenshot or recording starts.

### Quick start
`-quickstart` skips the logos, the opening animation, the menus and the grid screen. You land in a race on a random track, in a random car with every upgrade at maximum, on the last slot of the grid, and the race starts at once without the countdown. It is only for the first game: when the race ends, the menus work as usual.

```
dethrace -quickstart
```

On the web build use `?quickstart`.

### Tuning
- Every number picked by feel (dead zones, steering, camera timings, spin detection, recorder thresholds) is in [`src/harness/include/harness/wide_tuning.h`](src/harness/include/harness/wide_tuning.h).

### Remembers its window
- Position, size, maximized and full screen are saved when you quit and restored on the next start (`window.ini` next to `dethrace.ini`). `--window` or `--full-screen` on the command line override it.

### Frame time recorder
Hitting a stutter? Press **I** to show the frame counter. While it is on, the game records every frame in memory, and when a frame is more than 10% slower than usual it keeps what was going on around it: files opened, disk reads, CPU use of the game and the whole computer, page faults, time waiting for the display, and what the game was doing. Nothing is written while you play. Turn the counter off (or quit) and a report is written to `dethrace-perf.txt` next to the program, with a summary of what the slow frames had in common.

### Crash reports (Windows)
If the game crashes it writes `dethrace-crash.log` and a minidump next to the program, with the version, command line, memory, Windows version, what the game was doing (screen, view, track) and the last lines of the log.

### Fixes to the original engine
- The analog joystick brake of the original game rounded every pull below full down to nothing. Fixed, so analog brakes now work.

## Downloads

Every release has builds for Windows (x64, x86), macOS (Apple silicon and Intel) and Linux (x64, arm64). See the [releases page](https://github.com/mormitech/dethrace-wide/releases). Put the program into your Carmageddon folder (the one with `CARMA.EXE`), or let DOSlib do it for you.

## In the browser (WebAssembly, work in progress)

The engine also builds to WebAssembly and runs in a browser tab, with the same software renderer as the desktop game. You need your own copy of Carmageddon: the page downloads the game's `DATA` folder (about 210 MB) and keeps it in memory. Saved games and settings stay in the browser (IndexedDB). Network play is not in the web build.

Chrome or Edge is recommended (Esc during full screen needs Chrome's keyboard lock). Click **Start** (the browser needs a click before it plays sound), double-click the game for full screen.

URL parameters:

| Parameter | Effect |
|---|---|
| `?lowres` | start in the original 320x200 mode. High resolution (640x480) is the default (`?hires` still works) |
| `?aspect=21:9` | shape of the picture, `W:H` or a number like `2.33`. Default `16:9`. The picture is always letterboxed to this shape, in a window and in full screen |
| `?quickstart` | skip the menus and start a race at once, see [Quick start](#quick-start) |
| `?log` | show the engine's log in the bottom left corner. Hidden on a built site by default, shown by `npm run dev`; it is always in the browser console |
| `?window` | accepted, but the web build is always windowed (full screen is done by the page) |

They can be combined, for example `index.html?lowres&aspect=21:9`.

### Building and running it locally

You need the [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html) (the build looks in `$EMSDK`, then `~/Code/emsdk`) and Node.js.

```
cd web
npm install
npm run wasm      # builds the engine to ../build-web/dethrace.js + .wasm
ln -s /path/to/Carmageddon data      # the folder that contains DATA (development only)
npm run dev       # http://127.0.0.1:5173
```

### Hosting it on your own web server

The result is a plain static site, no server code. Everything the page needs is below one folder:

```
npm run build     # in web/: creates web/dist with the page and engine/ (dethrace.js, dethrace.wasm)
```

Then put your game data into that site folder:

```
<site folder>/
  index.html
  assets/...
  engine/dethrace.js
  engine/dethrace.wasm
  game/DATA/...          <- copy the DATA folder of your Carmageddon install here
  game-manifest.json     <- list of the game files, created by the next command
```

Copy `DATA` from the game (the folder with `CARMA.EXE` and `DATA`) to `game/DATA`. Only `DATA` is needed. Keep the file and folder names exactly as they are (the engine looks files up case-insensitively, but the web server may not). Then, in `web/`:

```
npm run manifest            # reads web/dist/game/DATA, writes web/dist/game-manifest.json
# or, if the site is somewhere else:
npm run manifest -- /var/www/carma
```

Re-run it whenever the game files change. A plain web server cannot list a folder, so the page needs this list to know what to download. Upload (or point your web server's document root at) the site folder. The page uses relative paths, so it can live in a subfolder.

Server notes:
- Serve `.wasm` as `application/wasm`.
- Turn on gzip or brotli for `.js`, `.wasm` and the game data. The data downloads on every visit unless the browser caches it, so set `Cache-Control` for `game/` and `engine/`.
- Use HTTPS if the page is not on `localhost`, the browser only allows some features there.
- The game data is copyrighted. Only serve it to people who own the game, for example behind a login or on a private network. Do not put it on a public site.

## Credits

- The [Dethrace](https://github.com/dethrace-labs/dethrace) team, who rebuilt the Carmageddon engine. Everything here stands on their work.
- TRPB (Tom Butler) for the [dethrace-slop-pack](https://github.com/TRPB/dethrace-slop-pack) widescreen work this builds on.
- Stainless Software, for Carmageddon.

---

# About Dethrace (original README)

Dethrace is an attempt to learn how the 1997 driving/mayhem game [Carmageddon](https://en.wikipedia.org/wiki/Carmageddon) works behind the scenes and rebuild it to run natively on modern systems.

## Building

### Dependencies

Dethrace using CMake to build, and SDL2 at runtime. The easiest way to install them is via your favorite package manager.

OSX:

```sh
brew install SDL2 cmake
```

Linux:

```sh
apt-get install libsdl2-dev cmake
```

### Clone

Dethrace uses [git submodules](https://git-scm.com/book/en/v2/Git-Tools-Submodules), so we must pull them after the inital clone:

```sh
git clone https://github.com/dethrace-labs/dethrace
cd dethrace
git submodule update --init --recursive
```

### Build

Dethrace uses [cmake](https://cmake.org/)

To generate the build files:

```sh
mkdir build
cd build
cmake ..
```

Once cmake has generated the build files for your platform, run the build. For example:

```sh
make
```

## Running the game

Dethrace does not ship with any content. You'll need access to the data from the original game. If you don't have an original CD then you can [buy Carmageddon from GoG.com](https://www.gog.com/game/carmageddon_max_pack).

`dethrace` also supports the various freeware demos:

- [Original Carmageddon demo](https://rr2000.cwaboard.co.uk/R4/PC/carmdemo.zip)
- [Splat Pack demo](https://rr2000.cwaboard.co.uk/R4/PC/splatdem.zip)
- [Splat Pack Xmas demo](https://rr2000.cwaboard.co.uk/R4/PC/Splatpack_christmas_demo.zip)

Dethrace generally expects to be placed into the top level Carmageddon folder. You know you have the right folder when you see the original `CARMA.EXE` there. If you are on Windows, you must also place `SDL2.dll` in the same folder.

### Configuration INI file

Alternatively, you may configure a different Carmageddon directory and settings by providing a [dethrace.ini file](docs/CONFIGURATION.md).

### CD audio

Dethrace supports the GOG cd audio convention. If there is a `MUSIC` folder in the Carmageddon folder containing files `Track02.ogg`, `Track03.ogg` etc, then Dethrace will use those files in place of the original CD audio functions.

<img width="571" alt="Screenshot 2024-09-30 at 8 31 59 AM" src="https://github.com/user-attachments/assets/cec72203-9156-4c2a-a15a-328609e65c68">

## Background

Watcom debug symbols for an earlier internal build [were discovered](http://1amstudios.com/2014/12/02/carma1-symbols-dumped) named `DETHRSC.SYM` on the [Carmageddon Splat Pack](http://carmageddon.wikia.com/wiki/Carmageddon_Splat_Pack) expansion CD release. The symbols unfortunately did not match any known released executable, meaning they were interesting but not immediately usable to reverse engineer the game.

This is what it looked like from the Watcom debugger - the names of all the methods were present but the code location they were pointing to was junk:

![watcom-debugger](http://1amstudios.com/img/watcom-debugger.jpg)

We are slowly replacing the original assembly code with equivalent C code, function by function.

### Is "dethrace" a typo?

No, well, I don't think so at least. The original files according to the symbol dump were stored in `c:\DETHRACE`, and the symbol file is called `DETHSRC.SYM`. Maybe they removed the "a" to be compatible with [8.3 filenames](https://en.wikipedia.org/wiki/8.3_filename)?

## Contributing
See [docs](./CONTRIBUTING.md)

## Changelog

[From the beginning until release](docs/CHANGELOG.md)

## Credits

- CrayzKirk (did the first manual matching up functions and data structures in the DOS executable to the debugging symbols and proved it was possible!)
- The developer at Stainless Software who left an old debugging .SYM file on the Splat Pack CD ;)
- https://github.com/isledecomp/reccmp tooling

## Legal

Dethrace is released to the Public Domain. The documentation and function provided by Dethrace may only be utilized with assets provided by ownership of Carmageddon.

The source code in this repository is for non-commerical use only. If you use the source code you may not charge others for access to it or any derivative work thereof.

Dethrace and any of its' maintainers are in no way associated with or endorsed by SCi, Stainless Software or THQ Nordic.

## Developer mode

`--developer` (short: `--dev`) is one switch for everything meant for development: the LB roster, the MCP server for camera tuning on port 7777 (native builds) and `-quickstart`, so the game starts straight in a race with a random car. The race clock is frozen too (the time left never runs down, so a test drive cannot end by running out of time). On the web build use `?developer` (roster and quick start; no MCP). DOSlib has a "Developer mode" checkbox for it.

## Live camera tuning over MCP (native builds)

The automatic camera alignment (when the camera swings behind or in front of the car, how fast, how loose it follows, the spin guard and the player override) can be tuned while the game runs. Start the game with `--mcp` (port 7777) or `--mcp-port=N` and connect an MCP client:

```
claude mcp add --transport http carma-camera http://127.0.0.1:7777/mcp
```

The server listens on `127.0.0.1` only, rejects foreign `Host` and `Origin` headers, and is off unless the switch is given. It is not part of the web build. Tools: `camera_help`, `camera_list_params`, `camera_set_params`, `camera_reset_params`, `camera_get_state`, `camera_get_recent`, `camera_export_changes`, `game_capture` and `drive`. The last one prints lines for `src/harness/include/harness/wide_tuning.h` (old value as a comment, new value below). The manual right-stick camera is not part of this.

### Screenshots and recordings

`game_capture` takes `media` (`image`, `gif` or `video`), `action` (`start`, `stop` or `status`), `seconds` and `scale` (1 to 4, shrinks the picture). `image` returns the current frame as a PNG. `gif` and `video` record: with `seconds` they stop by themselves, without it they run until `action=stop` (a guard ends an open recording after 2 minutes for gif and 15 minutes for video, and a recording is also closed when the game exits). Video is an mp4: on Windows it is written with the built-in Media Foundation H.264 encoder (no extra software), elsewhere by `ffmpeg`, so ffmpeg must be installed (it is looked for in the usual places and on the PATH); a gif needs nothing. Encoding and writing run on a background thread, so the game does not stutter, and the file is finished a moment after the stop (ask for `action=status`; the game shows "Video saved"). Files go to a `dethrace-captures` folder in the temp directory, and the answer names the file. The roster has a **Record** item (see above). None of this exists in the web build.

`drive` steers the player's car: `throttle` 0..1, `brake` 0..1 (the brake pedal, which reverses once the car stands), `steer` -1..1 (negative is left), `recover` true (presses the recover button once, it costs credits) and `seconds` (default 1, at most 10). Each call replaces the previous command and every command lapses by itself, so a lost connection cannot leave the throttle on. Whatever the player does on the controller or keyboard wins over the command. With no arguments it only reports: speed (mph, negative backwards), gear, position, heading and whether the car can be driven now (no race, finished race, wrecked car and the countdown all refuse). Native builds only.

After a slide or drift the camera keeps the view the player already set up (`keep_view`): when the automatic heading jumps, the player's offset is re-expressed so the camera looks the same way in the world, and only what is really left is corrected, by one gentle movement the shortest way (eases in, slows towards the end so it never passes the target, follows the car's speed, ignores a leftover under 1.5 degrees, and does not run during a slide). The parameters are in group `correct`, and the events "view kept", "correction START" and "correction END" show it live. The camera defaults are the values tuned live over MCP.

`game_info` reports the running version (also in the server's `serverInfo`), platform, build date and developer mode. `game_files` hands out the saved screenshots, gifs and videos themselves (the game may run as another user than the client): `list=true` lists them, `name` (default the newest), `offset` and `length` fetch a chunk as base64, repeat with `next_offset` until `eof`; a file still being written is refused and only plain names of files the game saved are served. `game_capture` takes `save=false` for an image that is neither written to disk nor announced on the game screen.

`camera_record` (start with seconds up to 60, stop, status) keeps every rendered frame of the outside camera; `camera_get_recording` hands the rows out as CSV with column names once, in pages (`offset`, `limit`). Each row has a sample number and game time (a gap shows a missing frame), the final view heading, the heading the automatic camera wants (target), the base heading without the player's offset, the travel heading, and how many degrees each cause turned the view this frame: follow, swing, flip swing, crash camera, wall/car push, external jump, plus the player's offset changed by the stick and by the gentle correction. `camera_get_recent` samples carry the same angles, with the d_ columns summed over all frames since the previous kept sample. Not yet named as their own cause: replay cameras, the circling after a race, and writes made while the camera is re-initialised (they show up in d_external).

The recording rows also split `d_follow` in view degrees (`d_follow_auto`, `d_follow_stick`, `d_follow_corr`, same sign as the view) and have `d_unattributed` (the view change minus all named causes; it should stay 0: a shadow check compares the player offset, the side and the automatic heading at fixed points in the frame against what the code named, and logs "UNATTRIBUTED offset/side/base ... at <place>" for the rest; `d_follow_jump` is the offset change that was neither stick nor correction). Events now name swing starts with a reason (follow threshold, standstill, camera reset, mode -1, flip) and the callers behind a view jump outside the camera update (race start, cockpit toggle, new race, viewed car removed, network restart, ...). `camera_get_state` has `camera_live` (false with a reason for cockpit, replay camera, or a car x above 500). `game_wait` waits without blocking the game for a checkpoint, a collision, a stop, the race end, a speed, or a wall closer than a distance. `game_get_map` sections carry the game's own opponent min/max speeds. Read-only tools are marked with readOnlyHint. Not in: power-ups in the state, vertical angle and concussion in the telemetry, and separate "source" helpers for every camera variable.

`game_get_state` gives the race as data instead of a screenshot: `format=brief` (default) is a few short text lines (race, my car, road, nearest cars, alerts, everything relative to the car: distance in game units, then the angle with R or L), `format=json` the same as numbers for a script (heading convention: forward is (-sin h, -cos h), bearings positive to the right). `game_get_map` gives the road network (path nodes and sections) and the checkpoints once per race (`race_id` changes with each race). `game_get_state` also reports the distance to the nearest wall in eight directions around the car and a drop-off ahead. Pedestrians, power-ups and a waiting tool are not in yet. After a crash or a slide with a controller the camera holds the view it really has (the old crash camera is off; `legacy_crash_camera` brings it back).

The distance of the external camera (the zoom keys or the D-pad up and down) is kept in `camera.ini` in the preferences folder and used again at the next start.

## Crash reports (Windows)

When the game crashes it writes `dethrace-crash.log` and `dethrace-crash.dmp` next to the program, and the same report to a folder every local account can read: `C:\ProgramData\dethrace\crashes\<date-time>-<version>-<pid>\` (the newest 10 are kept; every local account can read them, dumps contain game memory). The report has the exception and registers (also xmm), the call stack, the game state and the last log lines, the bytes around the code and the pointer registers, the module list, the whole memory map with the region of the faulting address and its neighbours, and a minidump with data segments, thread info and full memory info. The beginning of the report is also written to the Windows Application event log (source `dethrace`, event 1000). Crashes that Windows ends without letting the program run any code (heap corruption 0xc0000374, fail-fast 0xc0000409) are not caught by this; Windows Error Reporting LocalDumps (an administrator registry setting) is the way to get a dump for those.
