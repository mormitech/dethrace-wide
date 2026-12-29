# Multiplayer: how the code is prepared for several players

Up to four players share a screen, and up to six play in one game over the network. This file says how the code does it. Two parts have files of their
own: the network is in [NETWORK.md](NETWORK.md), and the list of which variable belongs to whom in [VARIABLES.md](VARIABLES.md).

## Words

- **Seat**: everything that one local player has: car, camera, view, controls, HUD, credits, messages.
- **Computer**: one running copy of the game, with 1 to 4 seats.
- **Session**: one game with its rules, a list of computers, each with its players. The network is an optional part of it.

| Mode | Seats here | Players elsewhere | Network |
|---|---|---|---|
| Single player | 1 | 0 | none |
| Shared screen | 2-4 | 0 | none |
| Online, one per computer | 1 | 1-5 | yes |
| Combined | 2-4 | 1+ | yes |

## Decisions

1. 2, 3 or 4 players share a screen; at most 6 in one game over all computers, as in the original.
2. No computer opponents and no cops in the seven original game types, as in the original network game. Our own types have them.
3. Two players: side by side on wide screens (21:9, 32:9), one above the other on 16:9 and 4:3, with an option to change it.
4. The race starts in the outside view; each player can change to the cockpit.
5. Every player has their own money.
6. Two players may share one keyboard.
7. Online play uses UDP. It does not talk to the original game or to upstream dethrace.
8. The browser version gets shared screen only.
9. No public list of games and no server of ours: local search and connecting by address.
10. The lobby shows the addresses; the host can hide them from the other players.
11. Chat works with a keyboard and with a controller.
12. Single player stays exactly as it is. The lab (docs/LAB.md) compares every step with the version before.

## The own car

`gProgram_state.current_car` is the car of the active seat. Behind the name is a pointer, `gProgram_state.own_car`, into `gSeat_cars[MAX_SEATS]`; the
cars themselves never move, because car lists, network players and `gCar_to_view` keep their addresses.

## The seat (`common/seat.c`, `harness/seat_var.h`)

`SEAT_VAR` in front of a variable says that every player at this computer has their own. The linker puts all of them, also static ones inside functions,
into one block of memory (about 180 KB). The code uses them as before: they hold the values of the active seat. `Seat_Enter(n)` exchanges the block for
that of player n, `Seat_Leave()` goes back to seat 0. With one player nothing is copied and nothing changes.

- `Seat_SetCount(n)`: the new seats begin as a copy of seat 0, each with its own car. That includes pointers: an own camera, screen or sound has to be
  made for each of them afterwards.
- One `Seat_Enter` inside another is refused and logged.
- `Seat_Var(n, &variable)` reads or writes a variable of a seat that is not active, `Seat_OfCar(car)` finds the seat of a car. Code that goes through
  all cars uses these.
- The address of a `SEAT_VAR` always means the active seat. Do not keep it for one player.
- No other thread may use a `SEAT_VAR`.
- `gProgram_state` is mixed: `TakeSeatFields` in `seat.c` lists the fields of a player.
- `gRace_finished` says "this player is done"; `RaceIsOver()` says that all players here are. Opponents and the rules of a network game ask the latter.

A new variable for a player needs `SEAT_VAR` and a line in `tools/globals/groups.txt`; `tools/globals/check.py` reports a missing one (on macOS). Tests: `DETHRACE_SEAT_TEST=1` runs
`common/seattest.c`, also in CI; `LAB_SEATS=4` in the lab changes the other seats before every frame, and the drive must stay the same.

## Controls (`harness/devices.c`, `common/seatinput.c`)

`harness/devices.c` is the list of keyboards and controllers: number, kind, name, connected or not. The platform layer (SDL) reports what is plugged in
and out. A number is never used again: a controller that comes back is a new device. All keyboards are one device until a platform can tell them apart
(it then sets `ReadKeyboard`).

`common/seatinput.c` says who uses what:

- `SeatInput_Give(seat, device, keys)`: a device belongs to one player at most. A keyboard can be given as a whole (the player's own keys) or as a left
  and a right half with ready-made keys (`gLeft_keys` around W A S D, `gRight_keys` around the arrow keys).
- With one player nothing is given: all keyboards and the first controller work together, as always.
- **Several keyboards** (`harness/keyboards.c`, `harness/os/rawkeyboards.c`): Windows only, from the first *Who plays?* on. The game asks for raw input besides the
  normal messages, so menus, typing and Alt+Enter work as before. SDL's own raw mode is not used: it has one state for all keyboards, and if two players
  hold the same key, the second one to let go is not heard. A keyboard is a device from its first key press on, because mice and headsets say
  they are keyboards too. macOS would want the permission to watch all keys, Linux the right to read the devices: there all keyboards are one.
- With several, each player has only their own device while driving. In menus and in the action replay every device works. Esc and F1 to F12 belong
  to the game: they work on every keyboard, for seat 0.
- `SeatInput_Pressed` says which device (and which half) was just used, for the join screen.
- `SeatInput_Lost` says whose device was pulled out: that car rolls on without input. The game calls `SeatInput_Rejoin` every
  frame, until a button on a free device brings the player back. Online there is no pause.
- **Camera distance**: `camera.ini` in the settings folder keeps one for everything somebody can play with (`controller`, `controller2`, `keyboard`,
  `keyboard_left`, `keyboard_right` ...), not for the number of the player, and `zoom` for one player alone. A new name begins with the distance of
  `zoom`. The names come from `SeatInput_MethodName`, the numbers are those of *Who plays?*: a controller that comes back gets its number again.
- The game polls the devices once per seat: `PollKeys` between `Seat_Enter` and `Seat_Leave`. The dead zones and the other settings are the same for all.
- The gas pedal in the physics and the vibration look up the seat of the car. The `drive` tool of the MCP server takes a `seat`, 0 is the first.

Test: `common/seatinputtest.c`, with made-up devices, part of `DETHRACE_SEAT_TEST=1`.

## Moving and drawing

The original moved things while it drew them: sparks, smoke, the messages on the screen, the driver's film. Drawn twice, they would run twice
as fast. Now a frame has four steps (`RenderAFrame` in `common/graphics.c`, `UpdateForDrawing` in `common/splitview.c`):

1. `UpdateForDrawing`: everything moves, once.
2. `DrawView`: the world from one camera, once per view. **Nothing may move here, and nothing may take the game's random numbers**: effects that
   only look ragged use `PictureSeed` and `SPictureBetween` (`utility.h`).
3. `DrawHud`: what lies on that picture. The messages, the film and the icons move in step 1 (`UpdateHeadups`, `UpdatePratcam`, `UpdatePowerupIcons`).
4. The frame is shown.

Some things depend on the camera: pedestrians, flames and splashes are turned towards it, far cars are left out or drawn with less detail, oil
and skid marks are lifted a little towards it. The world is moved with the camera of seat 0. Another view is drawn between `View_Begin` and
`View_End` (`common/view.h`), which do these things for its camera and put everything back afterwards, because the physics reads some of it. With
one player they do nothing.

The weather belongs to the race: `WeatherFall` lets the same snow or rain fall for all players. Per seat there is only what the camera decides:
its speed, for the streaks, and the roofs around it (`WeatherSeatMoved`, `WeatherUpdate`).
In a network game the host has it: `NETMSGID_TIMESYNC`, which goes to everybody at every step of the physics, carries it, so somebody who joins late or loses packets gets it too.
Every race begins with weather by chance (`WeatherRaceBegins`; the chances are in `gWinter_tracks` and `RAIN_CHANCE` in `weather.c`), and the host's counts. What a developer
chose stays for the next races. A client that wants another one asks the host (`NETMSGID_WEATHER`, `WeatherSet`) and changes only when the host says so (`WeatherIs`). Where the flakes are is up to each computer.

To test it, set `draw_times` (MCP `camera_set_params`, developer mode) to 2, 3 or 4: every frame is drawn that often, also once from another
place, and must look and play the same, only slower. The lab compares the pictures to the pixel (`LAB_DRAWS`, see LAB.md).

With a split screen up to 400 sprites are drawn instead of 100 (`gLollipops`).

## Session: the players and the rules

`session.c` knows who plays; `netlink.c` is the way to the other computers. A shared screen game is a normal network game of the original whose host has
no connection: rules, scores, respawning and the waiting room before a race are the original's.

- **What to ask.** `Session_IsMultiplayer()`: do the multiplayer rules count? `Session_IsHost()`: does this computer decide?
  `Session_IsOnline()`: is there a connection? `Session_HasRemotePlayers()`: is a player at another computer?
- **Who is here.** `Session_SeatOfPlayer(index)` gives the seat of a player of `gNet_players`, or -1 for one at another computer;
  `Session_SeatOfID(id)` and `Session_PlayerOfSeat(seat)` likewise. `gThis_net_player_index` stays the player of the active seat.
- **IDs.** Every seat has its own (`Session_IDOfSeat`): a random number for the computer, with the seat in the last three bits. It used to be the clock
  at the start of the program, which two computers can share.
- **Sending.** All of `network.c` goes through `gNet_link`: `gLink_network` (UDP, see [NETWORK.md](NETWORK.md)) or `gLink_nothing` (opens no socket).
  Messages for other players at this computer do not travel: `Session_Deliver` hands them over at once, as the player they are for.
- **Cars.** The car of seat 1 to 3 is loaded like the car of a player elsewhere, without cockpit pictures, and becomes `eDriver_local_human` in
  `Session_CarLoaded` (`DisposeCar` turns it back). `Split_IsPlayersCar(car)` tells the cars of this computer from the others.
- **Pause.** Without a connection the race stops while the menu is open, see "Pause and leaving".

To try it: `--local-players=2` (1 to 4) starts such a game at once, `--game-type=0` to `11` chooses the rules (fight to the death, car crusher, carnage,
checkpoint, sudden death, tag, fox; then the new ones, see "New game types"). It is for development. The lab program knows both options too, see LAB.md.

The original's waiting room (`NetSynchRaceStart2` in `racestrt.c`: all players with car and state, the host starts) comes before every race. The join
screen leads to it.

## New game types (`common/gametype.c`)

After the original seven in the game type menu, where the list scrolls (`NewGameTypes = 0` under `[Features]` hides them). A table gives each its name, its description and the
type of the original whose list of races and options it uses; what is different is asked with `GameType_...()` at the places where the original has its rules.

| Number | Name | Rules |
|---|---|---|
| 7 | Race | checkpoints in their order, `--laps=N`, places 1 to 6; the computer's opponents drive along, without a place |
| 8 | Clean the streets | together: until no pedestrian is left |
| 9 | Wreck them all | together against five of the computer's opponents |
| 10 | Against the law | together against the police: 10 cops at a time, 8 + 4 for each player to be wrecked |
| 11 | The police king | together against one big truck, with 4 cops around him who are replaced without end |

In 8 to 11 players hurt each other a tenth as much. In 9 to 11 the team has 3 spare cars for each player, and has lost when none is left and everybody is
wrecked. The numbers are at the beginning of `gametype.c`.

## The computer's cars in a game with several players (`common/netopponents.c`, `opponent.c`)

- **The host drives them all.** `MungeOpponents` does nothing at the others. They get `COPINFO` messages and treat such a car like that of a far player
  (`netcars.c`). A car that stands still is told about twice a second. A flag says that it is a wreck, and a counter that a wreck has become another car.
- **Which ones.** The host picks opponents when it gives out the places on the grid, and the message that starts the race names them, also to somebody who
  joins later. The cops need no message: every computer adds the same ones, at the same places of the track's paths.
- **Whom they are after.** The original knows one player. Here `gPrey` is set for each opponent and cop before its turn (`ChoosePrey`): the nearest player,
  sooner the one who hit it last, and it stays with that one unless another is much nearer. Alone it is always the player, and nothing has changed.
- **Out of sight** a car goes along its path without physics, as in the original; out of sight means here: of all players.
- **Cops who hunt** (`GameType_Hunt`): in 10 and 11 they behave like opponents that are angry from the start: no waiting at the side of the road, no precinct.
- **Names in messages.** Where a message has a player's ID, a car of the computer has a number below zero: `NetOpponents_IDOfCar`, `NetOpponents_CarFromID`.

## Several players in the main loop

`MainGameLoop` runs as for one player, in seat 0. What happens once for the race (physics, pedestrians, the clock, checkpoints, opponents, messages)
happens there. What belongs to a player follows at the same moment for the others, through `OtherPlayers(<what>, period)` in `playerloop.c`: keys, controls,
damage and repair, power-ups, recovery, camera, messages.

- **Something happens to a car** (a crash, a pedestrian, a power-up, a stunt, a recovery): the code runs as the player of that car, between
  `seat = Split_SwitchToCar(car)` and `Seat_Switch(seat)`. Points, vibration, shaking and messages then find the right player. Mind early returns.
- **Power-ups.** Every seat has its own `gPowerup_array` (who has what, for how long) and icons.
- **Recovery** fades the view of that player only (`Split_DrawHud`), not the palette.
- **Keys.** Players 2 to 4 have driving, camera, repair, recovery and buying (`CheckPlayersKeys`). Any controller's Start opens the menu.
  Everything else (help, sound, developer keys) is the first player's.

## Split screen (`common/split.c`)

The instruments are in `splithud.c`, the pedestrians in `splitpeds.c`, the cockpit in `splitview.c`.

Two to four players see the race in one window. `Split_On()` says so: several seats, in a multiplayer game.

- **Where.** `Split_Layout`: two players side by side on 21:9 and wider, else one above the other (`--split=side`, `--split=stacked`, or
  `[General] SplitScreen=SideBySide` or `Stacked` in `dethrace.ini`); three have a quarter each and the map is in the fourth; four have a quarter each.
- **A view is a small screen.** Between `Split_Begin(seat)` and `Split_End()` that seat is active, `gBack_screen` is its part of the picture, starting at
  0,0, and `gRender_screen` and `gCamera` are its own. Code that draws needs to know nothing about it, as long as it takes the size from `gBack_screen`
  and not from `gGraf_specs`. Much of the original writes the bytes itself and knows no `base_x`, so the pixels of a view start at the view.
- **One of each.** The depth buffer is cleared for every view. The palette belongs to the window: an effect on it is seen by all.
- **The same world for all.** What the original does only near its one camera is done near any: `Split_NearestCamera`, `Split_NearestCarSquared`,
  and `PointOutOfSight` asks all seats. The players' cars are always drawn in full detail.
- **From inside** (X, C or L): the cockpits are pictures as large as the screen. So the whole view, with 3D, cockpit, instruments and mirror, is drawn as for
  one player into a picture of its own (`DrawInside`), and `ShowInside` fits it into the view: up to 1.35 times wider or higher than it should be, and
  the rest is cut off. In a wide, low view the instruments are cut off. Cars of players 2 to 4 are loaded with cockpit pictures and bonnet for this
  (`Split_NeedsCockpit`), and carry their cameras. The names over the cars are left out. The Prat Cam is off in both views. `Split_HeadupSlot` says where
  messages go, `Split_DrawScores` lists the scores, as wide as the names need. The damage picture is shown side by side only, where there is room; it uses the
  pictures of the first player's car, because only that one is loaded with them.
- **Map.** Each player opens their own (Back, Tab) and it fills their view, with the world in a small window at the upper left (`Split_ToggleMap`,
  `Split_RenderSize`). `gMap_mode` stays 0: it is about the whole screen. The original's rules hold: no map for the fox, nor for those who run from "it".
- **The others.** Names over their cars up to 60 m away, unless a wall is in between (`InSight`, asked about every 150 ms). An arrow at the top points to the
  fox, or to the nearest player for the one who is "it" (`DrawOthers`).
- **The developer wheel** belongs to whoever holds LB first (`gDev_roster_seat`) and is drawn in that player's view (`Split_BeginOver`).
- **Checked** by the lab: it reports every byte that is drawn outside the view of the player whose turn it is.

**Speed.** Measured with `LAB_SPEED=1` on an Apple M4 at 1920x1080 (hi-res, the picture has 480 lines): 1 player 2.0 ms a frame, 2 players 1.8, 3 players
1.9, 4 players 2.4; with rain or snow 4 players 3.4. The pixels stay the same, only the geometry is worked out for each view, and that is cheap. So there is no
shorter view distance, no simpler cars and no drawing on several cores. Weather costs the most per view (0.2 ms): start there if an old PC is too slow.

## Join screen (`common/joinscreen.c`)

`joinscreen.c` has the order of the questions and what the rest of the game calls. The screens are in `joinplayers.c` (who plays), `joincars.c`, `jointyping.c`,
`joinpause.c` and `joinresult.c`; `joinmenu.c` draws what they have in common.

`JoinScreen_Do` comes with "New network game" in the main menu and asks first: split screen or network. A network game goes on with the original's screens.
For a split screen there are three steps, drawn on the original's waiting room frame:

1. **Who plays?** A button on a free device takes the next free box: number, colour, name, device. Up and down choose the name (player 1 to 4, the names of the
   drivers, or what stands in `splitscreen.ini` next to the saved settings), left and right the place, back gives the device away again; for the
first player, and on a device nobody has, back leaves the screen. A keyboard belongs to one
   player as a whole until a second one presses a key of the other half (space on the left, enter on the right). With two players X or Tab chooses side by side,
   stacked or automatic. On it goes when at least two are there and all are ready.
2. **Game type, track and options**: the original's `NetGameChoices`; the controller of player 1 moves it (`SeatInput_MenuDevice`). It comes before the cars
   because the options say which cars are allowed.
3. **Choose your car**: all at the same time, no car twice. The pictures are the original's films with their colours matched to the screen's. The option
   "random cars" is left out here: X or Tab picks any car.

`JoinScreen_StartGame` then starts the session without a network; `--local-players` uses it too. Names, and the direction of the screen, stay in
`splitscreen.ini`; devices and cars are remembered while the program runs. If a game is still running, the new one starts when that has ended
(`JoinScreen_StartPending`).

During the race a player whose controller is gone reads so in their own part of the screen, and goes on with any free device by pressing a button on it
(`CheckPlayersDevices` in `playerloop.c`).

## Rules and the end of a race

The rules of the seven game types are the original's (`CalcPlayerScores` in `netgame.c`): sudden death puts out whoever is last at each checkpoint, tag
whoever has been "it" for the time limit. Changed, for network games too:

- **A race is decided once** (`gRace_winner`, `Net_RaceWinner`). In the original the winner who wrecked their car in the eight seconds after the race
  lost it, and all points were given twice.
- **Two wrecks in the same moment** in a fight to the death: whoever is left has won; if nobody is, nobody has, and both get the points of the second
  place. The original gave it to a wreck and counted the race twice. When nobody wins, the table is shown at once, not after 20 seconds of waiting.
- **Checkpoint**: the list and the points compare how many checkpoints are left (`NetScoreInOrder`). The original also compared which ones.
- **The list of the players** (`DoNetScores2`, `Split_DrawScores`) has the best first in every game type; of two who are level, whoever got there first. In
  the race over laps it says the lap and the checkpoint a player drives to, the same numbers as in the line under the credits (`GameType_ScoreText`).
- **Carnage** counts the pedestrians of all players at this computer for the target. If none is left and the best two are level, nobody wins;
  the original went on for ever.
- **Fox**: a wrecked fox is never chosen as the next one. **Tag and sudden death**: who is out does not come back with a new car.

After a race any player goes on with A after two seconds, else it takes eight. Then comes `JoinScreen_EndOfRace`, also when the race was abandoned: the
winner, the points of this race and in all, and what is next. Everybody can choose: the next track (left and right change it), the same one again, another
game or other cars with the same players (`gJoin_again`: the game ends, and the choice of the game type opens without "Who plays?"), or the main menu.

## Pause and leaving

With a split screen Start or Esc opens a menu of its own (`JoinScreen_Pause`); alone it is the original main menu. Everything stops for all.

- **Whose menu.** The title and the frame say who paused, and only their device moves it, or a keyboard nobody plays with. If their controller is lost,
  any device does. Esc belongs to the player at that keyboard. `JoinScreen_WhoPaused` has to look before the screen fades: a short press is over by then.
- **Choices.** Go on, options (the original's), this player leaves, end the race (the table comes), main menu, quit. The ones that cannot be undone ask
  once more.
- **Leaving** (`Net_PlayerLeaves` in `netplayers.c`). The seat stays until the game ends, but is empty (`Seat_IsGone`): no view, no device, the car out of
  the world. The others' views are laid out again (`ViewOf` in `split.c`). By the rules this player is out and gets no points; if only one is left, they
  have won. If "it" or the fox leaves, somebody else becomes it. Code that goes through all seats has to skip empty ones, and that can be seat 0.
- **The next race** without those who left is a new game with the same rules, in which the others keep their points (`GoOnWithoutGone`). Alone there is
  no next race, only another game or the main menu.
- **Cheats and flying** are as in the original network game.

## Action replay (`common/replay.c`, `common/replaywatch.c`, `common/piping.c`)

The original has none in a game with several players. Here everything is recorded in those too, in the first player's turn.

- **One picture for all.** `Split_On()` is 0 during the replay, so it has the whole screen and seat 0 is active. It shows one player's car at a time
  (`Watch`), first that of whoever asked. A wish in the middle of a frame is only noted (`Replay_Want`) and carried out by `CheckReplayTurnOn`.
- **Everybody here**: the race waits. **Others play too**: it cannot wait, so there is a replay only when the race is decided (`Replay_AfterRace`).
  Time goes on (no `AddLostTime`), and so does the network, but the positions of the others are not used until it is over.
- **The end.** Everything is run forward to where it was, also while Escape is still down; nothing waits for a key to come up, since that stops the picture.
- **Places are kept short**, from one car: always the first seat's (`REDUCED_FROM`), or a place written in one player's turn is wrong in another's.
- **Somebody comes or goes**: the cars get other numbers, so what was recorded is thrown away (`Piping_CarsChanged`).

## Chat (`common/netchat.c`)

- **Ready phrases** need no keyboard: RB opens the list, the stick chooses, letting go sends. Typing uses the original's own key and line. Two players who
  share a keyboard cannot type, only use a controller.
- **The host passes on.** What a silenced player says, or more than four messages at once and then one every 1.5 seconds, it drops, whatever the
  other program does. `/MUTE`, `/UNMUTE` and `/KICK` with the beginning of a name are typed by the host and not sent.
- Off with the original's option for messages: then nothing is shown or passed on.

## Network

See [NETWORK.md](NETWORK.md).

## What to look out for

- **One palette for the whole window.** The picture has 256 colours from one palette. An effect that changes it changes all views at
  once. For one player only it has to be done in the pixels of their view, as the fade when a car is recovered (`Split_DrawHud`).
- **`gMap_mode`, `gCamera_mode` and the view settings** are asked in code that also moves the world.
- **Cars are drawn between two physics steps.** The drawn place of a car is worked out once per frame; the camera follows it once per seat.
- **`CalcForce.slide_dist` and `stop_timer`, `CollCheck.oldk`** are shared by all cars in the original already. They stay as they are.
- **The telemetry (`drivelog.c`), the developer wheel and the camera tools** follow seat 0.
- **`newgame.c` copies and clears `gProgram_state` as a whole** (`DoOnePlayerStart`). Saved games do not: they have a format of their own.

### Sound in split screen

Every sound is played once, as the nearest player's camera hears it (`S3SetListeners`); a player's engine is always heard from their own camera. Left and
right count half, and views side by side sound a little from their side. Engines are quieter with more players, horns have a pitch per player, and the
announcer says the same thing only once.

### `eDriver_local_human` (90 places)

In nearly all places it means "a person at this computer", and works for every seat once the code runs for the right one: sounds, vibration, damage and
powerup messages, earnings. These need more:

| Place | Why |
|---|---|
| `structur.c` `SwapNetCarsLoad`, `racestrt.c`, `network.c`, `newgame.c`, `loadsave.c` | load exactly one car as the local one |
| `powerup.c` | credits, timers and HUD of the player who drove into it, not of the active seat |
| `pedestrn.c` | who gets the money, the multiplier and the message for a pedestrian |
| `crush.c`, `opponent.c`, `netgame.c` | who caused the damage or the wreck |
| `car.c` stunts and the car's sounds | their timers are one per computer |
| `spark.c` | hides splashes in the cockpit view of the one player |

### `gNet_mode` (218 places)

Hardly any place asks whether there is a network. `!= eNet_mode_none` means "multiplayer rules", `== eNet_mode_host` means "this computer decides" and
`== eNet_mode_client` means "another computer decides". So shared screen runs as **a host without a connection**, and the rules, scores and respawning of the
original network game work as they are. Only these ask for a real connection, with the questions of `session.h`:

- sending, receiving and searching: `network.c`, through `gNet_link`
- waiting for others: `racestrt.c` (`NetSynchRaceStart`), `structur.c`, `mainloop.c`
- the pause (`GetTotalTime` in `utility.c`): with nobody elsewhere the game can stop
