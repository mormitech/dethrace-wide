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
| `LAB_SECONDS` | length of the drive | 10 |
| `LAB_FPS` | drawn frames per second | 120 |
| `LAB_JITTER` | the game starts each frame up to this many ms late | 0 |
| `LAB_RACE`, `LAB_CAR` | numbers of the race and the car | 0, 0 |
| `LAB_BIN` | another build to run (for `run.sh`) | `build-lab/dethrace` |

`measure.py` compares the turning speed of every frame with that of its neighbours, for the car, the camera and the car as seen on the screen.
Several drives can run at the same time. Everything but the picture on a screen, the sound and a real controller is the game's own code.
