## mormiRace

The new name of Dethrace Wide. The program, its settings and its saved games keep their old names and places.

### New in 1.2.5: a new name, weather, and a better list of the players
1.2.4 and 1.2.5 can play together in a network game. For the same list of the players everywhere, use 1.2.5 on all computers.
- **The new name** is also on the wheel.
- **Weather**: it always snows in Slalom Slayfest, and every second time in Fridge Racer and Chiller. On all other tracks it rains every fifth time. In a network game everybody has the same weather. It is only to be seen: the cars drive as before.
- **The list of the players in a race over laps** shows the lap and the checkpoint of everybody (`L1 CP3`), not only the lap. So you can see who is ahead, and by how much.
- **Checkpoint game**: two players with as many checkpoints left count as level, and who got there first is ahead. In the original it depended on which checkpoints they had left, also for the points at the end.
- **The wheel** shows armour, power and offence only in games with several players. Alone they cannot be bought.

### New in 1.2.4: camera distance in split screen, and many fixes
1.2.3 and 1.2.4 can play together in a network game, but only the computers with 1.2.4 have the fixes.
- **Split screen: the camera distance is remembered for what you play with**: controller, second controller, keyboard, or half of a keyboard. It does not matter which player you are. Playing alone has its own distance.

**Fixed in network games**
- **The computer's opponents and the police** count at every computer: their dents, their oil and the pedestrians they run over, and messages say the driver's name instead of COP.
- Coming back after a lost connection, wrong passwords, two players leaving at once, and the list of games when many are found.
- Names and messages that are too long are cut off and can no longer overwrite memory.

**Also fixed**
- **Windows**: crash reports no longer contain the password of `--password=`, and videos are recorded also when the user name has accents.
- Several mistakes with damaged or unusual settings files.
- Sounds are no longer cut off at the end, and films keep their right colours.
- The memory guard takes less time in every frame, and the drive log 10 instead of 68 MB.
- Remote control server (MCP): a wrong request could end the game, and some web pages were let in.

The code was reviewed and tidied up, and has more automatic tests. Driving is the same, compared frame by frame.

### New in 1.2.3: three memory errors fixed
Nothing else has changed. 1.2.2 and 1.2.3 can play together in a network game, but only the computers with 1.2.3 have the fixes.
- **Two cars crashing into each other** in an unlucky way, with more than 8 places touching at once, could overwrite memory and so crash the game. This is an error of the original game and could happen in every kind of race.
- **A car damaged in the first moment of the next race** wrote to memory that was no longer in use.
- **Network games**: a change of the weather that arrived between two races was looked up in a table that was too short. `dethrace-asan.exe` stopped there; the normal version went on.

### New in 1.2.2: play with other computers, and new games for several players
Everything from the beta versions is in this one, and on. Everybody in a network game needs 1.2.2 or newer. Single player drives as in 1.2.1.

**Play with other computers**
- **Up to 6 players** in one local network: *New network game*, *Network*. One computer hosts, the others find the game in the list. With *Split screen and network*, 2 to 4 players at one computer take part together.
- **Over the internet**: in the waiting room, X or Tab twice asks your router to let the game in, and shows the address. The others press X or Tab at the list of games and type or paste it. This is new and was tried mostly on test connections, so please tell us how it goes. The README says what to do when the router says no.
- **Passwords**, at the same place. A game with one is shown as *locked*. Set one before you give your address to somebody: nothing is encrypted.
- **The host can throw a player out**, in the waiting room (choose the player, A or Enter twice) and in the race (hold RB, *Throw out*).
- **Chat**: hold RB for a list of messages, or type.
- Your own car reacts at once, however slow the connection is. Who loses the connection has 15 seconds to come back, and keeps car and score.
- Windows may ask whether the game may use the network: allow it. The host uses UDP port 12286, or the next free one.

**Games for several players**, with a split screen or a network
- **Five new game types**: *Race*, *Clean the streets*, *Wreck them all*, *Against the law* and *The police king*. In these the computer's opponents or the police drive too.
- **Crashes hurt** as much as in single player. Before, a hit did half the damage or none.
- **Cockpit view** for every player, and **action replay** with the car of any player.
- **Windows: one keyboard for each player**, if you plug in a second one.
- Every player sees their own damage, revs, gear and speed, and the pedestrians on their map when they should be there. Everybody is told who takes the lead.

**The wheel and recordings**
- **Videos have sound**: the game's effects and music. Gifs are silent. On macOS and Linux a video needs ffmpeg.
- **The wheel is there for everybody**, not only in developer mode: hold LB in a race to record a video, a gif or a screenshot, show the frames per second, switch vsync, save telemetry, or buy armour, power and offence in games with several players. The weather is only on it in developer mode.

**Also new**
- **More keys**, for a MacBook and everybody else: 1, 2, 3 buy armour, power and offence, R recovers the car, F shows the frames per second, V switches vsync. `--keys=arrows` and `--keys=wasd` choose the keys for driving.
- Over MCP: the state of every player (`players_info`).

### Split screen for 2 to 4 players
- **Start it** with *New network game*, *Split screen*.
- **Who plays?** Press A on a controller, or Space or Enter on the keyboard. Two players can share one keyboard: W A S D with Space, and the arrow keys with Enter. Up and down choose the name, left and right the place on the screen. With two players, X or Tab switches between side by side and stacked.
- **Player 1 chooses** the game, the options and the track. Then everybody chooses a car at the same time. After every race a table shows the points and what comes next.
- **Everyone for themselves**: own car, damage, credits, repairs, power-ups, map, horn and vibration.
- **Pause** with Start or Esc. One player can leave while the others go on. Controller gone? Press a button on another one.

Carmageddon on a modern PC: **true widescreen**, **unlocked frame rate**, and **game controller support**, in the original software renderer. Get it the easy way with [DOSlib](https://github.com/mormitech/dos-library), or put the program in your Carmageddon folder.

### What you get
- **Widescreen** from 4:3 up to 32:9 with more picture at the sides, not stretched. HUD, menus, map, mirror and cockpit are all widened. `--aspect=21:9` or `--width=... --height=...`.
- **Unlocked frame rate**: follows your display (120, 144, 240 Hz...) with vsync. `--fps=N` sets a limit. `--no-vsync` (or `vsync` over MCP, while you play) lets it run up to 500 fps.
- **Same game at every frame rate**, with vsync on or off: steering with the keys, camera, opponents, pedestrians, damage, repairs and effects go by time, not by frames. 60, 120 and 500 fps play the same. Cars turn smoothly in every frame, not in 25 steps per second. Replays run at the right speed too, also when the race was recorded at a higher frame rate.
- **Game controller support**, GTA style and fully analog: right trigger accelerates, left trigger brakes and reverses, left stick steers, A handbrake, X cockpit/outside view, B repair (hold, or press twice for everything), Y recover, Back map, Start menu. Right stick swings the outside camera (it drifts back behind the car on its own) and raises or lowers it. D-pad zooms. Press the left stick for the horn, hold the right stick pressed to look back. Menus work with the stick or D-pad. After a race, A skips the bonus count and goes on to the summary.
- **Gas pedal without jerks**: the car answers to the slightest pull of the right trigger, and the push grows evenly with it. Before, a small pull did nothing or gave full power in short bursts, which also made the car and the camera wobble in slow turns. The left trigger does the same in reverse.
- **Controller vibration**: a light tap when you hit a pedestrian, and stronger the harder you crash into a wall, a car or an object.
- **No stutter in turns**: the outside camera turns evenly in every frame, also at low speed, and no longer shakes when a wheel touches a kerb.
- **Sound volume sliders** work in Options on every system.
- **Steady camera in a spin**: when the car slides or spins out of control the camera keeps its heading instead of flipping to the reverse view; it only swings round after steady reversing.
- **Remembers its window**: position, size, maximized and full screen come back on the next start.
- **Faster software renderer**: the drawing loops of the original renderer are rewritten and take much less time for the same picture.
- **Frame time recorder**: press I, and slow frames are recorded in memory with CPU, disk and file activity, and also what each part of a frame costs. Turn it off to write `dethrace-perf.txt`.
- **Crash reports** on Windows: `dethrace-crash.log` and a minidump next to the program.
- **AddressSanitizer version** on Windows x64: `dethrace-asan.exe` in the same zip checks every memory access and reports the exact cause of a crash. Slower; for finding bugs.
- **Snow and rain** (developer mode, hold LB; RB switches between them): they fall in the 3D world and stream past you as you drive.
- **Every number of the right stick camera** (developer mode, over MCP): speed, dead zone, response curve and easing, separately for sideways and up/down.
- **Camera when you change direction**: it goes to the other side of the car in two stages: quickly through the first 80% as soon as the car moves the other way, then the rest once the car has gone 2 metres further, with a soft stop when the car stops. All of it is adjustable (developer mode, over MCP); `flip_two_stage` 0 gives the old turn in one go.
- **Crash report (Windows)**: a crashed game could now and then hang while the memory dump was written, instead of closing. Fixed.
- **The wheel** (hold LB): the pointer appears from 15% of the stick's way, adjustable over MCP (`roster_pointer_from`). **Toggle FPS** shows only the frames per second, in the top right corner. **Toggle vsync** switches vsync while you play. **Save telemetry** keeps the last 60 seconds of your drive: every input, the car, the place on the map, all opponents and the camera in every frame. An AI assistant can read it over MCP (`telemetry_get`) at any time later, and a problem can be driven again and examined. The game runs on while it saves.
- **Cheats and car tuning from outside** (developer mode, over MCP): turn on any power-up or cheat by name, read every detail of your car, change its values while you drive, compare it with other cars, and get information about the race, the opponents and the map.
- **Map in widescreen**: the blinking marker of the next checkpoint and the race timer are in their right places on the map.

### Fixed from the original game
- The original analog joystick brake rounded every pull below full to zero. Analog brakes now work.
- The direction the camera follows was mixed wrongly between two physics steps at more than 25 fps, so in a turn the camera ran ahead and stopped 25 times per second. It moves evenly now.
- Skipping the end of a race before the bonus count started lost the time bonus. It is paid now.

### Install
Download the build for your system below. Windows x64 or x86 zip, macOS dmg (Apple silicon and Intel), Linux x64 or arm64. You need your own copy of Carmageddon. See the [README](https://github.com/mormitech/mormiRace#readme) for all features and the controller layout.
