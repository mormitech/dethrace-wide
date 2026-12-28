# Code layout

Which files are dethrace's is in [tools/original-files.txt](../tools/original-files.txt). Every other file is ours and says at its top what it is for.
In dethrace's files our changes are marked `// dethrace-wide:`.

## Where is ...?

Files without a folder are in `src/DETHRACE/common`, `harness/` is `src/harness`.

| Feature | Start here | Also | More |
|---|---|---|---|
| **Camera** with a controller | `camswing.c` (how it swings behind the car) | `cameracontrols.c` (right stick, zoom), `carcamera.c`, `harness/camstick.c`, `camflip.c`; settings by name in `camtune.c` | |
| **Controller**: sticks, triggers, buttons | `src/DETHRACE/pc-all/gamepad.c` | `cargas.c` (gentle gas), `harness/vibrate.c` | |
| **Wheel** of the controller (LB) | `devroster.c` | `devicons.c`, `devhand.c` | |
| **Every number picked by feel** | `harness/include/harness/wide_tuning.h` | | |
| **Wide picture** | `PDInitScreenVars` in `src/DETHRACE/pc-all/allsys.c` | `harness/cockpit.c` (mirror) | [WIDESCREEN.md](WIDESCREEN.md) |
| **Smooth picture** between two steps of the physics | `RenderAFrame` in `graphics.c` | `splitview.c`, `harness/perf.c` (frame times) | |
| **Weather** | `weather.c` | | |
| **Several players**: whose variables count now | `seat.c` | `seatinput.c` (devices), `playerloop.c` (main loop), `view.c`, `session.c` | [MULTIPLAYER.md](MULTIPLAYER.md) |
| **Split screen** | `split.c` | `splithud.c`, `splitpeds.c`, `splitview.c` | [MULTIPLAYER.md](MULTIPLAYER.md) |
| **Screens before and after such a game** | `joinscreen.c` | `joinplayers.c`, `joincars.c`, `joinpause.c`, `joinresult.c`, `jointyping.c`, `joinmenu.c` | [MULTIPLAYER.md](MULTIPLAYER.md) |
| **Game types** of our own | `gametype.c` | `netmenu.c` (the list), `copsnet.c` (police) | [MULTIPLAYER.md](MULTIPLAYER.md) |
| **Network** | `netonline.c` | `netsearch.c`, `netjoin.c`, `netmessages.c`, `netcodec.c`, `netcars.c`, `netopponents.c`, `netplayers.c`; `harness/net/udp.c`, `router.c`; `harness/secret.c` | [NETWORK.md](NETWORK.md) |
| **Waiting room, chat** | `readyscreen.c`, `netchat.c` | | [NETWORK.md](NETWORK.md) |
| **Action replay** with several players | `replaywatch.c` | `replay.c`, `piping.c` (dethrace's) | [MULTIPLAYER.md](MULTIPLAYER.md) |
| **Screenshots and videos** | `harness/capture.c` | `capimage.c` (PNG, GIF), `capsound.c`, `capmf.c` (Windows), `capfiles.c` | |
| **Recorded drives** (telemetry) | `drivelog.c` | `gamestatus.c` | |
| **MCP server** for other programs | `harness/mcp.c` | `mcptools.c`, `mcptelemetry.c`, `mcpjson.c`, `gamestate.c`, `drive.c`; the game's side in `mcpgame.c`, `mcpcars.c`, `mcpcheats.c`, `mcprace.c`, `mcptext.c` | |
| **Crash reports** | `harness/os/windows_crash.c` | `harness/crashreports.c`, `heapguard.c` | [README](../README.md) |
| **Quick start** from the command line | `quickstart.c` | `harness/harness.c` (all options) | |
| **Features that are not finished** | `harness/features.c` | | |
| **Window**: place and size | `harness/winstate.c` | | |
| **Web version** | `web/` | `harness/os/emscripten.c` | [web/README.md](../web/README.md) |
| **The lab**: the game without a window, for tests | `src/DETHRACE/lab.c` | `tools/lab`, `harness/audio/lab.c` | [LAB.md](LAB.md) |
| **Tests** | `test/` | `seattest.c`, `seatinputtest.c`, `sessiontest.c`, `netcodectest.c`, `harness/capturetest.c`, `harness/net/udptest.c` | [TESTING.md](TESTING.md) |

A header named `...parts.h` (`netparts.h`, `joinparts.h`, `mcpparts.h`, `devparts.h`) is only for the files of that feature. The rest of the game uses the
header with the feature's name.

## The folders

### DETHRACE
Game logic. According to the symbol dump, these files were originally stored in `C:\DETHRACE\src`.

- `DETHRACE/common` - common game logic
- `DETHRACE/pc-dos` - DOS-specific functions
- `DETHRACE/win95sys.c` - Windows-specific functions
- `DETHRACE/pd` - platform-dependent generic headers.

_All code here is kept as similar to how we think the original code might have looked. Any changes required are implemented as hooks into `harness`._

### BRSRC13

Graphics rendering library. [BRender](https://en.wikipedia.org/wiki/Argonaut_Games#BRender), originally stored in `C:\BRSRC13`. 

- Stainless Software used their own build of BRender with unknown modifications.

_All code here is kept as similar to how we think the original code might have looked. Any changes required are implemented as hooks into `harness`._

### S3

Audio library. Possibly short for "Stainless Sound System"?! Supports at least two audio backends - [SOS](http://web.archive.org/web/19990221132448/http://www.humanmachine.com/sos.html) (DOS) and DirectSound.

_All code here is kept as similar to how we think the original code might have looked, with the addition of a small amount of code integrating [miniaudio](https://miniaud.io)

### smackw32

Implements the [RAD Smacker lib](https://wiki.multimedia.cx/index.php/RAD_Game_Tools_Smacker_API) interface. The implementation is backed by [libsmacker](https://libsmacker.sourceforge.net/).

### harness

- Provides functions that the original game logic calls to implement modern cross-platform support. 
- SDL2, OpenGL, miniaudio

### test

The unit tests. How to run all tests: [TESTING.md](TESTING.md).
