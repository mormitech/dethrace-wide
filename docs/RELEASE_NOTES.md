## Dethrace Wide

### Beta: split screen for 2 to 4 players, and network play
**This is a test version.** Single player drives exactly as in 1.1.0. Split screen and network play are new and were tested mostly in a simulator, so expect rough edges and please report them.

**New in beta 17**
- **The host can throw a player out without typing.** In the waiting room: go up to the player, or click on them, and press A or Enter twice. In the race: hold RB, choose *Throw out* at the end of the list, and do it once more. Only the host needs this version for it.

**New in beta 16**
- **Join a game on the internet from the menu.** At the list of games press X or Tab, then type the address the host gave you, or paste it with Ctrl+V (Command+V on a Mac). With a controller, choose the letters on the screen. The game appears in the list, and the address is remembered.
- **Passwords in the menu**, for hosting and for joining, at the same place. A game with a password is shown as *locked* and asks for it. Capital and small letters are the same now, so with `--password=` everybody needs this version.
- **The list of game types scrolls** instead of turning pages.
- Fixed: for a moment a wrong text in big letters appeared when a new game type was chosen.

**New in beta 15**
- **Network: games of the new types are shown in the list.** Whoever wanted to join a game of *Race*, *Clean the streets*, *Wreck them all*, *Against the law* or *The police king* saw an empty list; only the original seven types were shown. Everybody who joins needs this version. A host with beta 13 or 14 still fits.

**New in beta 14**
- **Split screen: every player sees the pedestrians on their map** when they should be there. Only the first player did.
- **Split screen: every player sees the damage of their car**, also when the cars change between races, and now in every layout, not only side by side.
- **Split screen: revs, gear and speed** in every player's view, as in single player but smaller.
- **Who leads?** When pedestrians are counted, everybody is told when somebody takes the lead or is tied for it.
- **Pedestrians on the map**: as in the original, *Carnage Accumulator* shows them from the start. The other games do not, also not the new ones like *The Police King*, which did by mistake. There, a player who gets the barrel for it sees them (it now works in games with several players, too), and in *Clean the Streets* everybody does when 100 or fewer are left. The host can still switch them on in the options of a game.
- **More keys, for a MacBook and everybody else**: 1, 2, 3 buy armour, power and offence, R recovers the car, F shows the frames per second, T changes the weather, V switches vsync.
- The new game types are written in the same letters as the old ones in the setup screen.
- **Armour, power and offence on the developer wheel**: hold LB, point at A, P or O, let go. It costs credits, as with the keys, and works in multiplayer games.

**New in beta 13**
- **Network: the weather is the same for everybody.** Snow and rain only fell for the players at the computer where somebody switched them on. Now the host has the weather for the whole race, whoever changes it, and players who join late get it too.
- **Fixed: the *Race* game type crashed at the host** when one of the computer's opponents drove through a checkpoint.
- All computers in a network game need this version.

**New in beta 12**
- **Five new game types** for split screen and network, on the second page of the list:
  - *Race*: the first one to finish all laps wins. You choose how many, and the computer's opponents are on the road too.
  - *Clean the streets*: all together, until no pedestrian is left.
  - *Wreck them all*: all together against five of the computer's opponents.
  - *Against the law*: all together against the police, who send new cars for a long time.
  - *The police king*: all together against one big police truck that takes a lot, and gives a lot.
- **Opponents and cops in games with several players**, for the first time. They choose whom they are after, and are on the map.
- **Windows: one keyboard for each player.** Plug in a second keyboard and press Space on it on the *Who plays?* screen. Everybody has all keys then, also the same ones at the same time.
- **Split screen: the cockpit view**, with mirror and instruments, for every player: X on the controller, C or L on the keyboard.
- **Action replay in games with several players**, on the whole screen, with the car of any player: from the pause menu, or in a network game when the race is over (Y).
- **Chat** in network games, in the race and in the waiting room: hold RB for a list of messages, or type with a keyboard. The host can silence somebody.
- **Hosting over the internet**, a first step: in the waiting room, X or Tab twice asks your router to let the game in, and shows the address for the others. They join with `--connect=<address>`; the README tells what to do when the router says no.
- **`--keys=arrows` and `--keys=wasd`** choose the keys for driving. Without the option it is the number pad, as in the original. With the arrow keys, W A S D move the camera.
- With several players at a joined computer, the second one did not learn that they had won or lost.
- **Network games are safer**: a game can have a password (`--password=`), and a player with a changed program can't crash the others any more; the host throws such a computer out.
- Fixed: the game could crash when a player left while an oil slick came out of their car, or when the race ended in the middle of loading.
- When you play together, you hurt each other only a little. The team has three spare cars for each player.
- All computers in a network game need this version.

**New in beta 11**
- **Split screen and network together, from the menu**: *New network game*, *Split screen and network*. 2 to 4 players at one computer say who plays, then host or join a game, up to 6 players in all. Everybody chooses a car, unless the game type has random cars.
- **Every player says "ready"** in the waiting room, and can take it back: A on the controller, Space or Enter. The race starts when all are ready. The host can still press *Start now*.
- **Network: smoke and dents are the same on every computer.** A damaged car could smoke and hang in pieces on its player's screen and look new on the others'. One computer now decides each dent, and all the others show it.
- With a split screen, too, some hits raised the damage without starting the smoke.
- All computers in a network game need this version.

**New in beta 10**
- **Crashes hurt in multiplayer games**, in a network and with a split screen. Until now a hit did half as much damage as in single player, and small ones did none, so hardly anything happened. Now a crash costs as much as in single player, and when players ram each other small hits count too: the victim is hurt more than the one who rammed. The percentage at the top of fight to death goes down with the engine, the transmission and the wheels.
- **MCP: every player of a multiplayer game**, also those at other computers: status (racing, recovering, wasted, left, menu...), score, car, all 12 damage values, armour, power and offensive levels, invulnerable, repairing or not, and power-ups. The new tool is `players_info`; `game_get_state` has it too, and `car_get` and `car_compare` take a player's number.
- With a split screen, "me" in `game_get_state` is the first player; it was the last one.
- Three small animations of the menus were read one byte too far.
- All computers in a network game need this version.

**New in beta 9**
- **Mac: the game starts again** when DOSlib had installed the wrong one of two apps in the download, the one without its graphics libraries ("Could not find SDL3 library"). There is only one app in it now. If a library cannot be loaded, the game says why.
- Otherwise the same as 1.2.1, with network play switched on.

**New in beta 8**
- Unfinished features are on in beta versions and off in final ones. The first one is network play: the final 1.2.0 comes from the same code, with network play switched off. To choose yourself: `--feature=NetworkPlay` or `--no-feature=NetworkPlay`, or `NetworkPlay = 1` or `0` under `[Features]` in `dethrace.ini`.

**New in beta 7**
- **Play with other computers** in the same local network, up to 6 players in one game, all seven game types. One computer hosts: *New network game*, *Network*, *Host game*; the others find it in the list there. The race starts when every player has said "ready", or when the host presses *Start now*.
- Everybody needs this same version. Windows may ask whether the game may use the network: allow it on private networks. The host uses UDP port 12286, or the next free one.
- Your own car reacts at once, however slow the connection is. In the simulator it plays well up to a ping of about 300 ms. Please tell us how it goes.
- If a connection breaks, the others see who is missing for 5 to 15 seconds; whoever comes back in that time keeps their car and score.
- Several players at one computer can take part too: *Split screen and network*, or the options `--connect=<address> --local-players=2`. The host's options are `--host --wait-for=<players>`.
- Not there yet: playing over the internet, chat, a button for throwing somebody out. It does not work together with the original game.
- No more snow and rain in tunnels and mines whose roof can only be seen from inside.
- Over MCP, the state of the race can be read while it is paused, and says so. In developer mode, *Toggle FPS* also shows the connection in a network game.

**New in beta 6**
- The picture is drawn a little faster, with one player and with several. It looks exactly the same.
- The README explains split screen.

**New in beta 5**
- Every player can pause, with Start or Esc. The menu shows who paused, and only that player moves it: go on, options, leave, end the race, main menu, quit.
- One player can leave while the others go on. The screen is divided again among those who stay, and the next race goes on without the one who left; the points stay. The last one left wins.
- There is no action replay with a split screen; the game says so.

**New in beta 4**
- Sound for every player: you hear what is near any player's car, not only player 1's. Each sound plays once, as the nearest player hears it.
- Every player's engine can be heard, a little quieter with more players. Side by side, a player's sounds come a little more from their side.
- Every player's horn has its own pitch, and letting go no longer silences the others.
- The volumes were not judged by ear yet. Please tell us what is too loud or too quiet.

**New in beta 3**
- After every race a table: who won, the points, and what comes next. Any player can choose the next track, the same one again, another game or other cars with the same players, or the main menu.
- A race is decided once. Wrecking your car after you had won made you lose, and gave all points twice.
- When the last two wreck each other in the same moment, nobody wins; before, a wreck did.
- Carnage counts the pedestrians of all players for its target, and ends when the best two are level and nobody is left to run over.
- A wrecked fox is not chosen as the next fox, and who is out in tag or sudden death stays out.
- Every player can skip the wait after a race with A.

**New in beta 2**
- B goes back from "Who plays?".
- Every player has their own map: Back on the controller, Tab on the keyboard (P for the player on the right half). The fox has none, and in tag only the one who is "it".
- The other players' names are over their cars. In fox and tag games an arrow points to the car to catch.
- The score list shows whole names. Side by side, everybody sees the damage of their car.
- The developer wheel opens on the screen of the player who holds LB.

**How it works**
- **Start it** with New network game, then Split screen.
- **Who plays?** Press A on a controller, or Space or Enter on the keyboard. Two players can share one keyboard: W A S D with Space, and the arrow keys with Enter. Up and down choose the name, left and right the place on the screen. With two players, X or Tab switches between side by side and stacked.
- **Player 1 chooses** the game type, the options and the track. Then everybody chooses a car at the same time.
- **Everyone for themselves**: each player drives, crashes, earns, repairs, recovers and collects power-ups on their own. All seven game types of the original are there. Three players get the map in the fourth part of the screen.
- **Controller gone?** Press a button on another one and drive on.
- **Not finished yet**: only the outside view, no computer opponents or police.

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
- **Developer wheel**: the pointer appears from 15% of the stick's way, adjustable over MCP (`roster_pointer_from`). **Toggle FPS** shows only the frames per second, in the top right corner. **Toggle vsync** switches vsync while you play. **Save telemetry** keeps the last 60 seconds of your drive: every input, the car, the place on the map, all opponents and the camera in every frame. An AI assistant can read it over MCP (`telemetry_get`) at any time later, and a problem can be driven again and examined. The game runs on while it saves.
- **Cheats and car tuning from outside** (developer mode, over MCP): turn on any power-up or cheat by name, read every detail of your car, change its values while you drive, compare it with other cars, and get information about the race, the opponents and the map.
- **Map in widescreen**: the blinking marker of the next checkpoint and the race timer are in their right places on the map.

### Fixed from the original game
- The original analog joystick brake rounded every pull below full to zero. Analog brakes now work.
- The direction the camera follows was mixed wrongly between two physics steps at more than 25 fps, so in a turn the camera ran ahead and stopped 25 times per second. It moves evenly now.
- Skipping the end of a race before the bonus count started lost the time bonus. It is paid now.

### Install
Download the build for your system below. Windows x64 or x86 zip, macOS dmg (Apple silicon and Intel), Linux x64 or arm64. You need your own copy of Carmageddon. See the [README](https://github.com/mormitech/dethrace-wide#readme) for all features and the controller layout.
