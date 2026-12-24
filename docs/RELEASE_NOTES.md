## Dethrace Wide

Carmageddon on a modern PC: **true widescreen**, **unlocked frame rate**, and **game controller support**, in the original software renderer. Get it the easy way with [DOSlib](https://github.com/mormitech/dos-library), or put the program in your Carmageddon folder.

### What you get
- **Widescreen** from 4:3 up to 32:9 with more picture at the sides, not stretched. HUD, menus, map, mirror and cockpit are all widened. `--aspect=21:9` or `--width=... --height=...`.
- **Unlocked frame rate**: follows your display (120, 144, 240 Hz...) with vsync. `--fps=N` sets a limit.
- **Game controller support**, GTA style and fully analog: right trigger accelerates, left trigger brakes and reverses, left stick steers, A handbrake, X cockpit/outside view, B mirror, Y recover, Back map, Start menu. Right stick swings the outside camera (it drifts back behind the car on its own) and raises or lowers it. D-pad zooms. Menus work with the stick or D-pad.
- **Sound volume sliders** work in Options on every system.
- **Steady camera in a spin**: when the car slides or spins out of control the camera keeps its heading instead of flipping to the reverse view; it only swings round after steady reversing.
- **Remembers its window**: position, size, maximized and full screen come back on the next start.
- **Frame time recorder**: press I, and slow frames are recorded in memory with CPU, disk and file activity. Turn it off to write `dethrace-perf.txt`.
- **Crash reports** on Windows: `dethrace-crash.log` and a minidump next to the program.
- **AddressSanitizer version** on Windows x64: `dethrace-asan.exe` in the same zip checks every memory access and reports the exact cause of a crash. Slower; for finding bugs.
- **Snow** (developer mode, hold LB): snowfall in the 3D world that streams past you as you drive.

### Fixed from the original game
- The original analog joystick brake rounded every pull below full to zero. Analog brakes now work.

### Install
Download the build for your system below. Windows x64 or x86 zip, macOS dmg (Apple silicon and Intel), Linux x64 or arm64. You need your own copy of Carmageddon. See the [README](https://github.com/mormitech/dethrace-wide#readme) for all features and the controller layout.
