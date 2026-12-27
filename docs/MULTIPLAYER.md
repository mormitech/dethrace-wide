# Multiplayer: how the code is prepared for several players

The work is planned in five stages: foundation, shared screen (2 to 4 players in one window), network core, lobby and connecting, later. This file
holds what is decided and what the code looks like; it grows with every stage.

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

1. 2, 3 or 4 players share a screen, all in the first release; at most 6 in one game over all computers, as in the original.
2. No computer opponents and no cops in the first version, as in the original network game.
3. Two players: side by side on wide screens (21:9, 32:9), one above the other on 16:9 and 4:3, with an option to change it.
4. Outside view only in shared screen at first; the cockpit comes later.
5. Every player has their own money.
6. Two players may share one keyboard.
7. Online play uses UDP. It does not talk to the original game or to upstream dethrace.
8. The browser version gets shared screen only.
9. No public list of games for now: local search and connecting by address.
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

A new variable for a player needs `SEAT_VAR` and a line in `groups.txt`; `check.py` reports a missing one (on macOS). Tests: `DETHRACE_SEAT_TEST=1` runs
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
- The game polls the devices once per seat: `PollKeys` between `Seat_Enter` and `Seat_Leave`. The dead zones and the other settings are the same for all.
- The gas pedal in the physics and the vibration look up the seat of the car. The `drive` tool of the MCP server takes a `seat`, 0 is the first.

Test: `common/seatinputtest.c`, with made-up devices, part of `DETHRACE_SEAT_TEST=1`.

## Moving and drawing

The original moved things while it drew them: sparks, smoke, the messages on the screen, the driver's film. Drawn twice, they would run twice
as fast. Now a frame has four steps (`RenderAFrame` in `common/graphics.c`):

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
A client that wants another one asks the host (`NETMSGID_WEATHER`, `WeatherSet`) and changes only when the host says so (`WeatherIs`). Where the flakes are is up to each computer.

To test it, set `draw_times` (MCP `camera_set_params`, developer mode) to 2, 3 or 4: every frame is drawn that often, also once from another
place, and must look and play the same, only slower. The lab compares the pictures to the pixel (`LAB_DRAWS`, see LAB.md).

Still done for one camera only, to be solved with the split screen: pedestrians, animated objects, damage and smoke of cars are only calculated
near that camera; at most 100 sprites are drawn (`gLollipops`); another local player's car has to be drawn from outside.

## Session: the players and the rules

`session.c` knows who plays; `netlink.c` is the way to the other computers. A shared screen game is a normal network game of the original whose host has
no connection: rules, scores, respawning and the waiting room before a race are the original's.

- **What to ask.** `Session_IsMultiplayer()`: do the multiplayer rules count? `Session_IsHost()`: does this computer decide?
  `Session_IsOnline()`: is there a connection? `Session_HasRemotePlayers()`: is a player at another computer?
- **Who is here.** `Session_SeatOfPlayer(index)` gives the seat of a player of `gNet_players`, or -1 for one at another computer;
  `Session_SeatOfID(id)` and `Session_PlayerOfSeat(seat)` likewise. `gThis_net_player_index` stays the player of the active seat.
- **IDs.** Every seat has its own (`Session_IDOfSeat`): a random number for the computer, with the seat in the last three bits. It used to be the clock
  at the start of the program, which two computers can share.
- **Sending.** All of `network.c` goes through `gNet_link`: `gLink_network` (the original messages, until stage N) or `gLink_nothing` (opens no socket).
  Messages for other players at this computer do not travel: `Session_Deliver` hands them over at once, as the player they are for.
- **Cars.** The car of seat 1 to 3 is loaded like the car of a player elsewhere, without cockpit pictures, and becomes `eDriver_local_human` in
  `Session_CarLoaded` (`DisposeCar` turns it back). `Split_IsPlayersCar(car)` tells the cars of this computer from the others.
- **Pause.** Without a connection the race stops while the menu is open, see "Pause and leaving".

To try it: `--local-players=2` (1 to 4) starts such a game at once, `--game-type=0` to `11` chooses the rules (fight to the death, car crusher, carnage,
checkpoint, sudden death, tag, fox; then the new ones, see "New game types"). It is for development. The lab program knows both options too, see LAB.md.

The original's waiting room (`NetSynchRaceStart2` in `racestrt.c`: all players with car and state, the host starts) comes before every race. The join
screen and the lobby are to be built on it.

## New game types (`common/gametype.c`)

After the original seven in the game type menu, where the list scrolls, in beta versions only (`NewGameTypes` under `[Features]`). A table gives each its name, its description and the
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
happens there. What belongs to a player follows at the same moment for the others, through `OtherPlayers(<what>, period)` in `mainloop.c`: keys, controls,
damage and repair, power-ups, recovery, camera, messages.

- **Something happens to a car** (a crash, a pedestrian, a power-up, a stunt, a recovery): the code runs as the player of that car, between
  `seat = Split_SwitchToCar(car)` and `Seat_Switch(seat)`. Points, vibration, shaking and messages then find the right player. Mind early returns.
- **Power-ups.** Every seat has its own `gPowerup_array` (who has what, for how long) and icons.
- **Recovery** fades the view of that player only (`Split_DrawHud`), not the palette.
- **Keys.** Players 2 to 4 have driving, camera, repair, recovery and buying (`CheckPlayersKeys`). Any controller's Start opens the menu.
  Everything else (help, sound, developer keys) is the first player's.

## Split screen (`common/split.c`)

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
(`CheckPlayersDevices` in mainloop.c).

## Rules and the end of a race

The rules of the seven game types are the original's (`CalcPlayerScores` in `netgame.c`): sudden death puts out whoever is last at each checkpoint, tag
whoever has been "it" for the time limit. Changed, for network games too:

- **A race is decided once** (`gRace_winner`, `Net_RaceWinner`). In the original the winner who wrecked their car in the eight seconds after the race
  lost it, and all points were given twice.
- **Two wrecks in the same moment** in a fight to the death: whoever is left has won; if nobody is, nobody has, and both get the points of the second
  place. The original gave it to a wreck and counted the race twice. When nobody wins, the table is shown at once, not after 20 seconds of waiting.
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
- **Leaving** (`Net_PlayerLeaves` in `netgame.c`). The seat stays until the game ends, but is empty (`Seat_IsGone`): no view, no device, the car out of
  the world. The others' views are laid out again (`ViewOf` in `split.c`). By the rules this player is out and gets no points; if only one is left, they
  have won. If "it" or the fox leaves, somebody else becomes it. Code that goes through all seats has to skip empty ones, and that can be seat 0.
- **The next race** without those who left is a new game with the same rules, in which the others keep their points (`GoOnWithoutGone`). Alone there is
  no next race, only another game or the main menu.
- **Cheats and flying** are as in the original network game.

## Action replay (`common/replay.c`, `common/piping.c`)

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

## Network (`common/netonline.c`, `harness/net/udp.c`, `common/netcodec.c`, `common/netcars.c`)

The original's network game is still what decides about races, cars and scores. What carries its messages is new. `netlink.h` has the few functions that a
connection must offer; `gLink_network` is the one over UDP, `gLink_nothing` the one for a split screen game.

- **Everything goes through the host.** Every computer has one connection, to the host. The host checks each message (does this computer have that
  player, may a client say this at all) and passes it on. A client never learns the addresses of the others.
- **UDP with ENet** (`lib/enet`). Two ways in one connection: guaranteed and in order (joining, race start, scores), and fast, where a lost packet is not
  repeated because a newer one is on its way (cars). `udp.c` is the only file that knows ENet. ENet's own rule for lost connections is replaced: a
  connection is lost after 15 seconds without any sign of life, not after one packet without an answer.
- **The message format** (`netcodec.c`) is written value by value with fixed sizes and limits, the same on every platform; the original sent its structures
  as they lay in memory. A value that cannot be is an error, and the message is dropped. A computer that sends 50 unreadable packets is thrown out.
  A car takes 84 bytes. `NET_PROTOCOL` goes up when the format changes.
- **Joining**: hello (protocol, version, a checksum of the cars and races), then welcome with a number and a secret, or a refusal with the reason. All
  players of a computer join together or not at all. `Net_SayWhyNot` tells the player what was in the way: another version, other cars, full, only so
  many places left, no answer, port in use.
- **Finding a game**: a question to everybody in the local network on ports 12286 to 12293; the host answers from its game port. The answer is never longer
  than the question, so that nobody can misuse a host to flood somebody else.
- **Data**: about 5 KB per second each way for two computers. Cars are sent 25 times per second.

Options: `--host`, `--connect=<address[:port]>`, `--name=`, `--port=`, `--password=`, `--wait-for=<players>` (the race starts by itself when so many are there),
`--local-players=<1 to 4>`, and for testing `--net-lag=` and `--net-jitter=` in ms, `--net-loss=` in percent. The menus have the original's list of games
and its waiting room.

### In the menus

*New network game* asks: split screen, network, or both. With both, `JoinScreen_Do` shows "Who plays?" first and returns `eJoin_network`; `DoMultiPlayerStart` then goes
the original's way for hosting and joining and asks `joinscreen.c` for what belongs to the players: `JoinScreen_ChooseCars` (everybody at once; with random
cars it is skipped), `JoinScreen_SeatAll` before `NetHostGame` or `NetJoinGame`, `JoinScreen_AllSeated` after it, which gives out the devices.

In the waiting room every player says "ready", and can take it back (`PollReady` in `racestrt.c`, `Session_SetReady`): A, Space or Enter, each player at a computer
with their own device. B takes it back too, then leaves. The status "unknown" of the original stands for "not ready", so the messages are the same. The race starts
when all are ready and somebody is there from another computer; the host's *Start now* does not wait for that. The buttons of the screen belong to player 1.
**Address and password**: X, Tab or a click on the line below the list of games opens `JoinScreen_Internet`. The address goes to `NetOnline_SearchAt`, which looks up a name once and
then asks there together with the local network, so the game appears in the same list; the line above says when nobody answers (`NetOnline_SearchState`). It is saved in
`splitscreen.ini`, the password never is: it is `harness_game_config.net_password`, for hosting and joining. A locked game asks for it (`JoinScreen_AskPassword`), and again after a
refusal; `NetOnline_TryAgain` forgets the refused connection. All of it is `TypingScreen`: a keyboard types, a controller chooses letters on the screen. Everything typed becomes
capitals, `--password=` too.

Before every race all start as not ready. A game started with `--host` or `--connect` says "ready" by itself, as the original did.

### The messages

All of the original's are kept. A client may send only what is listed for it (`Codec_ClientMaySay`), and about a car only if its player sits there. Everything is guaranteed (sent again until it arrives) except mechanics, non-car info, cop info, time sync, recover, scores and pedestrian: there the next message is
newer. Pedestrians that count for the score are guaranteed.

| Who | Messages |
|---|---|
| Client to host | send me details, car details request, join (one per player, with their number in the group), leave, host query, status report, headup, confirm, suicide (gameplay) |
| Client to everybody, through the host | mechanics (own cars), recover, power-up, oil spill, wasted, pedestrian, crush point |
| Host only | details, new player list (also the answer "no": full, car taken, only n places), car details, start race, host reply, race over, hosticide, time sync, scores, game scores, gameplay, non-car info and position, cop info, disable car (new use: that player was thrown out), enable car (not used) |

### Dents and smoke

Every dent is decided at one computer and sent as a crush point; all the others make the same one (only the random crumpling around it differs a little).
Between two cars the host decides, like the damage. For a wall it is the computer where the car is driven; the host passes it on. The number in the message
holds the crush point, the car's model (near, far, inside) and whether a driver's computer decided.
Smoke is not sent. It follows the damage: at the end of a physics step for cars driven here, on arrival for the others.

### Late news

News for one player (won, lost, a message) carries that player's ID, since several may sit at one computer; `Session_Arrived` gives it to the right seat, and
news for all to every seat.

What arrives about a car is old by the time the way takes. `netcars.c` remembers where each car was in the last 32 physics steps of 40 ms. A message for time T is
compared with the car at T, and only the difference is applied to the car of now. So a car on its expected way does not move at all, and
a correction is not made twice. The physics uses the corrected place at once; the picture glides there in about a tenth of a second. A difference of more
than 12 m is shown as a jump. A message that is ahead of the physics here waits for its step.

Crashes are the host's: after a crash it ignores what a client says about its car until the client has heard of it (`cc_coll_time`), but takes the
client's steering and pedals. Everybody else sees the host's result.

How far the shown car is from the true one, two cars racing, measured with `tools/lab/net.sh` (metres, middle and 95% of the time):

| Ping, lost packets | Car of the host at the client | Car of the client at the host |
|---|---|---|
| 50 ms | 0.2, 0.5 | 0.1, 0.4 |
| 200 ms, 2% | 0.6, 1.6 | 0.1, 0.5 |
| 300 ms, 2% | 0.8, 1.6 | 0.2, 1.0 |
| 500 ms, 3% | 1.7, 6.3 | 0.2, 1.1 |

Two cars pushing each other for ten seconds at 300 ms stay within 0.7 m (95%). At 500 ms the others visibly swim in bends.

### Lost connections and leaving

- After 5 seconds of silence everybody reads "WAITING FOR ...", after 15 the computer is gone with all its players.
- **Coming back**: from 3 seconds on a silent client knocks again with its number and its secret. If its address has changed (another Wi-Fi), the host moves
  the place to the new connection and sends the list of players and the state of the race again. Car and score stay.
- **One of several players** at a computer can leave alone (`Net_PlayerLeaves`); the others there play on. Their place in the list stays until the computer goes.
- **Throwing out** (`Net_ThrowOut`): one player, or the computer if it was the last one there; that address does not come into this game again. In the waiting room the host chooses
  the player's row (`StepToThrow` in `racestrt.c`), in the race an entry at the end of the list of messages (`PhraseFor` in `netchat.c`, so not when the game's option for messages is off). Both ask once
  more, and remember the player's ID, not the place in the list, which changes when somebody goes. `/KICK` does it at once.
- **The host leaves**: the game ends for everybody, with a message. Moving the host is not planned.

### Seeing what goes on

With **Toggle FPS** on the developer wheel a network game also shows ping and lost packets, KB per second out and in, and the average correction. Save
telemetry has the `net_` columns, MCP has `network_info` (connections) and `players_info` (every player: status, score, damage, levels), and crash reports have the state and the last 32 events. None of them contains an address.

### The way in from the internet
`harness/net/router.c` asks the router for the host's UDP port with UPnP: search (SSDP), description, `AddPortMapping`, `GetExternalIPAddress`, one small step per frame, so nothing waits.
The permission is for two hours and renewed after one; routers that only know permanent ones (error 725) get such an order. It is removed when the host closes the game or the program ends;
after a crash it runs out by itself. Only a router that answers from the address in its own description, inside the local network, is believed. No server outside is asked for anything.
It never happens by itself: X or Tab twice in the waiting room (`DrawWayIn`), or `--open-router`. `DETHRACE_ROUTER=127.0.0.1:<port>` is for tests with a stand-in.

### Safety: what a changed program or a stranger can do
Whoever joins may run something else than this game. What holds then:
- **Everything is read by the codec** (`netcodec.c`): ranges, no infinite numbers, texts that can be drawn, nothing longer than allowed. Places, speeds and dents
  are cut to what a map and a car can have, and the two directions of a car have to be directions.
- **The host decides who may say what** (`Codec_ClientMaySay`): a player only speaks for the players at their own computer.
- **The receivers** do nothing for a player, car, power-up or list that isn't there (any more).
- **Limits at the host**, all in `netonline.c`: 500 packets a second for one computer (3000 at once, after a gap), 2 texts on the others' screens a second,
  one join, 50 answers a second to searches, 5 s to say hello. 50 senseless messages, and the computer is out (`ThrowOut`): it hears why, and after a second its
  place is free, whether it agrees or not.
- **Password** (typed in the menu or `--password=`, `secret.c`): never sent. The host sends a salt and a question of 16 random bytes each; the answer is
  HMAC-SHA256 of the question with a key made of the password (PBKDF2, 20000 rounds). 10 wrong ones, and the address is not let in again.
- **Coming back** after a lost connection needs the number the host gave at the first hello. It is from the system's random numbers.
- **Developer mode** (`--developer`) in a race is announced to all. The MCP server only listens to the computer it runs on.
- Logs and crash reports have no addresses and no names of other players.

What does not hold: **nothing is encrypted**, so who can read the packets on the way can read the chat, and could take over a connection. A player's own computer says where
their car is, so cheating is possible (a car that is too fast, for instance). And the host can end the race or give out points at will: only join people you trust that far.

It is tested with a copy that attacks: docs/LAB.md, "Attack". Through home routers there is no way yet but opening the port.

## Which variables belong to whom

`tools/globals/groups.txt` sorts every changeable variable of the game, also the static ones inside functions, into one of five groups.
`tools/globals/check.py <debug build>` compares it with the compiled program: a new variable that nobody sorted is reported. The tables at the end of
this file are written by it.

- **seat**: one per local player. Marked with `SEAT_VAR`.
- **session**: one per game or race: the world, its rules, all cars, pedestrians, effects in the world.
- **machine**: one per running program: window, settings, menus, files, tools.
- **temp**: worked out anew in every call; needs no change.
- **fixed**: tables and pictures; needs no change.

`gProgram_state` is mixed. Per seat: `credits*`, `view_change_start`, `pratcam_move_start`, `peds_killed`, `rank`, `mirror_on`, `prat_cam_on`,
`cockpit_on`, `cockpit_image_index`, `current_render_*`, `revs`, `current_car_index`, `which_view`, `new_view`, `pending_view`, `old_view`,
`frank_or_anniness`, `current_car`, `player_name`, `car_name`, `number_of_cars`, `cars_available`, `initial_position`, `initial_yaw`, `current_depth_effect`. The rest is per session.

## What to look out for

- **One palette for the whole window.** The picture has 256 colours from one palette. The fade when a car is recovered (`gPalette_fade_time`), the
  colours of the drugs powerup (`MungePalette`, `gOn_drugs`) and every other palette effect change all views at once. In shared screen they have to be
  done in the pixels of one view, with a shade table.
- **The end of a race**: `MungeRaceFinished` still ends it for the active seat. With several players it has to wait for `RaceIsOver`, or end it for all.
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

## The tables

### seat
<!-- seat -->
| File | Variables |
|---|---|
| `allsys.c` | `PollGamepad.go_ahead_ready` `PollGamepad.pad_active` `PollGamepad.prev_axis` `PollGamepad.prev_buttons` `PollGamepad.prev_keys` `PollGamepad.repair_ready` `gJoystick_min1x` `gJoystick_min1y` `gJoystick_min2x` `gJoystick_min2y` `gJoystick_range1x` `gJoystick_range1y` `gJoystick_range2x` `gJoystick_range2y` `gRaw_joystick1x` `gRaw_joystick1y` `gRaw_joystick2x` `gRaw_joystick2y` |
| `camflip.c` | `gCamFlip` |
| `camstick.c` | `gAxis` `gCamStick` |
| `camtune.c` | `gAccum` `gCamFrame` `gCamPending_correction` `gCamPending_stick` `gCamTelemetry` `gCamTune_idle_why` `gCamTune_why` `gSh_sign` `gSh_yaw` `gUnattr_pending` |
| `car.c` | `AmIGettingBoredWatchingCameraSpin.headup_timer` `AmIGettingBoredWatchingCameraSpin.time_of_death` `ApplyPhysicsToCars.steering_locked` `CheckCameraHither.old_hither` `ControlOurCar.steering_locked` `CrashNoise.crunch_tag` `CrashNoise.last_crunch_vol` `FlyCar.vel` `IncidentCam.count` `IncidentCam.info` `IncidentCam.next_incident_time` `IncidentCam.random` `IncidentCam.severity` `IncidentCam.type` `MoveWithWheels.move_with_wheels` `NormalPositionExternalCamera.followed_pos` `NormalPositionExternalCamera.looked_back` `NormalPositionExternalCamera.prev_final` `NormalPositionExternalCamera.prev_ov` `NormalPositionExternalCamera.prev_push` `NormalPositionExternalCamera.prev_s1` `NormalPositionExternalCamera.prev_valid` `PanningExternalCamera.inside_camera_zone` `PositionExternalCamera.old_camera_mode` `RememberSafePosition.time_count` `ScrapeNoise.last_scrape_vol` `ScrapeNoise.scrape_tag` `SetAmbientPratCam.last_time_on_ground` `SkidNoise.last_skid_vol` `SwingCamera.burst` `SwingCamera.burst_ms` `SwingCamera.crash_hold` `SwingCamera.crash_only` `SwingCamera.elapsed_time` `SwingCamera.flip_swing` `SwingCamera.hold_vn` `SwingCamera.old_vn` `SwingCamera.omega` `SwingCamera.other_way_metres` `SwingCamera.pad_flip_ms` `SwingCamera.prev_base` `SwingCamera.prev_base_valid` `SwingCamera.prev_sign` `SwingCamera.prev_spin` `SwingCamera.rest` `SwingCamera.spin_calm_ms` `SwingCamera.spin_reason` `SwingCamera.spinning` `SwingCamera.was_paused` `ViewOpponent.n` `gCamera_frozen` `gCamera_has_collided` `gCamera_mode` `gCamera_pos_before_collide` `gCamera_rebase` `gCamera_slip` `gCamera_slip_car` `gCamera_swing_cut` `gCamera_swing_stale` `gDouble_pling_water` `gGas_gentle` `gGas_pull` `gInTheSea` `gLast_car_to_skid` `gLast_cunning_stunt` `gNet_player_to_view_index` `gOld_yaw__car` `gOld_zoom` `gOn_me_wheels_start` `gOpponent_viewing_mode` `gOur_yaw__car` `gPanning_camera_angle` `gPanning_camera_height` `gPed_actor` `gQuite_wild_end` `gQuite_wild_start` `gReverse_pull` `gSave_camera` `gSkid_tag` `gSwitch_time` `gWild_start` `gWoz_upside_down_at_all` |
| `controls.c` | `CheckForBeingOutOfThisWorld.sLast_check` `CheckForBeingOutOfThisWorld.the_time` `CheckMapRenderMove.rest` `CheckOtherRacingKeys.NeedToExpandBoundingBox` `CheckOtherRacingKeys.amount` `CheckOtherRacingKeys.sound_tag` `CheckOtherRacingKeys.stopped_repairing` `CheckOtherRacingKeys.total_difference` `CheckOtherRacingKeys.total_repair_cost` `CheckPlayersKeys.down` `EnterUserMessage.about_to_die` `EnterUserMessage.last_key` `EnterUserMessage.next_time` `LookBackFromCockpit.borrowed` `PollCameraControls.zoom_dirty` `PollCameraControls.zoom_loaded` `PollCameraControls.zoom_still_ms` `PollCameraControlsOriginal.correct_ms` `PollCameraControlsOriginal.correcting` `PollCameraControlsOriginal.key_rest` `PollCameraControlsOriginal.last_swirl_mode` `PollCameraControlsOriginal.reported` `PollCameraControlsOriginal.step_rest` `PollStickPitch.return_ms` `PollStickYaw.rest` `SortOutRecover.old_time` `ToggleArrow.old_actor` `ToggleMap.old_indent` `ToggleMap.was_in_cockpit` `gAuto_repair` `gEntering_message` `gHad_auto_recover` `gInstant_handbrake` `gLast_repair_time` `gPalette_fade_time` `gPitch_idle_ms` `gRecover_timer` `gRecovery_voucher_count` `gRepair_last_time` `gString` `gToo_late` `gYaw_idle_ms` |
| `crush.c` | `DoCrashEarnings.last_earn_time` `DoWheelDamage.kev_index` `gWobble_spam_y` `gWobble_spam_z` |
| `depth.c` | `DoDrugWobbleCamera.mag00` `DoDrugWobbleCamera.mag01` `DoDrugWobbleCamera.mag02` `DoDrugWobbleCamera.mag10` `DoDrugWobbleCamera.mag11` `DoDrugWobbleCamera.mag12` `DoDrugWobbleCamera.mag20` `DoDrugWobbleCamera.mag21` `DoDrugWobbleCamera.mag22` `DoDrugWobbleCamera.period00` `DoDrugWobbleCamera.period01` `DoDrugWobbleCamera.period02` `DoDrugWobbleCamera.period10` `DoDrugWobbleCamera.period11` `DoDrugWobbleCamera.period12` `DoDrugWobbleCamera.period20` `DoDrugWobbleCamera.period21` `DoDrugWobbleCamera.period22` `DoWobbleCamera.mag00` `DoWobbleCamera.mag01` `DoWobbleCamera.mag02` `DoWobbleCamera.mag10` `DoWobbleCamera.mag11` `DoWobbleCamera.mag12` `DoWobbleCamera.mag20` `DoWobbleCamera.mag21` `DoWobbleCamera.mag22` `DoWobbleCamera.period00` `DoWobbleCamera.period01` `DoWobbleCamera.period02` `DoWobbleCamera.period10` `DoWobbleCamera.period11` `DoWobbleCamera.period12` `DoWobbleCamera.period20` `DoWobbleCamera.period21` `DoWobbleCamera.period22` `gLast_camera_special_volume` `gLast_depth_change` `gOld_fov` `gOld_yon` `gSwap_depth_effect_end` `gSwap_depth_effect_start` `gSwap_depth_effect_type` `gSwap_sky_texture` |
| `displays.c` | `UpdateHeadups.fancy_rest` `gCar_kill_count_headup` `gCredits_lost_headup` `gCredits_won_headup` `gHeadups` `gLaps_headup` `gLast_centre_headup` `gLast_credit_amount` `gLast_credit_headup__displays` `gLast_earn_time` `gLast_fancy_headup` `gLast_fancy_index` `gLast_fancy_time` `gLast_time_credit_amount` `gLast_time_credit_headup` `gLast_time_earn_time` `gNet_cash_headup` `gNet_ped_headup` `gOld_times` `gPed_kill_count_headup` `gQueued_headup_count` `gQueued_headups` `gTime_awarded_headup` `gTimer_headup` |
| `drive.c` | `gDrive_command` `gDrive_telemetry` `gRecover_pending` |
| `globvars.c` | `gArrow_mode` `gCamera` `gCamera_to_world` `gCheckpoint` `gDont_render_actor` `gFree_repairs` `gKey_map_index` `gKeys_pressed` `gLap` `gLast_credit_tick` `gMap_mode` `gNet_player_name` `gOn_drugs` `gOur_car_storage_space` `gOur_pos` `gProgram_state` `gRace_finished` `gRearview_camera` `gRearview_camera_to_world` `gRearview_depth_buffer` `gRearview_screen` `gRecover_car` `gRender_screen` `gSelf` `gShow_opponents` `gShow_peds_on_map` `gWasted_creds` `gWasted_time` |
| `globvrkm.c` | `gCamera_height` `gCamera_list` `gCamera_pitch` `gCamera_reset` `gCamera_sign` `gCamera_yaw` `gCamera_zoom` `gCar_flying` `gCar_to_view` `gGamepad_camera_tilt` `gView_direction` |
| `globvrpb.c` | `gCamera_direction` `gLocal_net_ID` `gRoot_to_camera` `gThis_net_player_index` |
| `graphics.c` | `MungePalette.last_omega` `MungePalette.last_sound` `MungePalette.next_repair_time` `MungePalette.palette_spammed` `gAR_fudge_headups` `gCamera_to_horiz_angle` `gConcussion` `gCosine_array` `gCurrent_ambience` `gHeight` `gMap_render_height` `gMap_render_height_i` `gMap_render_width` `gMap_render_width_i` `gMap_render_x` `gMap_render_x_i` `gMap_render_y` `gMap_render_y_i` `gMirror_on__graphics` `gScreen_wobble_x` `gScreen_wobble_y` `gSheer_mat` `gWidth` `gWobble_array` `gX_offset` `gY_offset` `gYon_squared` |
| `input.c` | `SetJoystickArrays.old_joy1X` `SetJoystickArrays.old_joy1Y` `SetJoystickArrays.old_joy2X` `SetJoystickArrays.old_joy2Y` `gGamepad_acc` `gGamepad_camera_yaw` `gGamepad_connected` `gGamepad_dec` `gGamepad_go_ahead` `gGamepad_look_back` `gGamepad_raw_lt` `gGamepad_raw_rt` `gGamepad_steer` `gJoy_array` `gKey_array` `gKey_mapping` `gKey_poll_counter` `gLast_key_down` `gLast_key_down_time` `gLast_poll_keys` `gLast_roll` |
| `mainloop.c` | `CameraPeriod.rest` `CheckTimer.last_demo_time_in_seconds` `CheckTimer.last_time_in_seconds` `MungeHeadups.last_rattle_time` `MungeHeadups.rest` `gLast_credit_headup__mainloop` `gLast_time_headup` `gLast_wasted_massage_start` `gMr_odo` `gNasty_kludgey_cockpit_variable` `gOld_camera_time` `gQueued_wasted_massages` `gQueued_wasted_massages_count` `gRace_bonus_headup` `gTime_bonus` `gTime_bonus_headup` `gTime_bonus_start` `gTime_bonus_state` `gWasted_flash_state` `gWasted_last_flash` |
| `netgame.c` | `DoNetworkHeadups.flash_state` `DoNetworkHeadups.last_flash` `gTime_for_punishment` |
| `network.c` | `ReceivedWasted.last_culprit` `ReceivedWasted.last_got_wasted_time` `ReceivedWasted.last_victim` `ReceivedWasted.last_wasted_em_time` `ReceivedWasted.last_wasty_message_time` |
| `pedestrn.c` | `gCurrent_ped_multiplier` `gLast_ped_splat_time` `gPed_pos_camera` `gPedestrian_harvest` |
| `powerup.c` | `gIcon_list` `gNumber_of_icons` `gPowerup_array` |
| `pratcam.c` | `gCurrent_ambient_prat_sequence` `gCurrent_pratcam_alternative` `gCurrent_pratcam_chunk` `gCurrent_pratcam_index` `gCurrent_pratcam_precedence` `gLast_pratcam_frame_time` `gPending_ambient_prat` `gPrat_buffer` `gPrat_flic` `gWhirr_noise` |
| `racestrt.c` | `gChallenge_time` `gCurrent_car_index` `gDead_car` `gJust_bought_part` `gOriginal_position` `gOur_starting_position` `gPart_category` `gPart_index` |
| `seattest.c` | `Count.calls` `gHidden` `gHidden_zero` |
| `sound.c` | `MungeEngineNoise.dethrace_last_executed` `gCamera_left` `gCamera_position` `gCamera_velocity` `gDriver_outlet` `gOld_camera_position` |
| `spark.c` | `gCameraToScreen` `gSmoke_camera_to_world` `gSpark_cam` `gSplash_rounds` |
| `split.c` | `gSplit_map` `gSplit_sight` |
| `structur.c` | `gCockpit_on` `gLast_checkpoint_time` `gLast_wrong_checkpoint` `gMirror_on__structur` `gPratcam_on` `gRace_over_reason` |
| `weather.c` | `WeatherUpdate.last_columns` `gCover` `gCover_next` `gSnow_camera_speed` `gSnow_have_camera` `gSnow_last_camera` `gWeather_count_seen` |
<!-- end -->

### session
<!-- session -->
| File | Variables |
|---|---|
| `allnet.c` | `PDNetGetNextJoinGame.next_broadcast_time` `gAny_addr` `gBroadcast_addr` `gJoinable_games` `gLast_received_addr` `gLast_received_addr_copyable` `gListen_packet` `gListen_packet_ptr` `gLocal_addr` `gLocal_addr_copyable` `gLocal_addr_string` `gLocal_net_player_info` `gMatts_PC` `gNumber_of_hosts` `gNumber_of_networks` `gPlayer_id` `gReceive_buffer` `gRemote_addr` `gRemote_net_player_info` `gSend_buffer` `gSend_packet` `gSend_packet_ptr` `gSocket` `gSocket_number_pd_format` |
| `camtune.c` | `gCamTune` `gParams` |
| `car.c` | `CalcForce.slide_dist` `CalcForce.stop_timer` `CheckForDeAttachmentOfNonCars.total_time` `PrepareCars.last_frame_start` `ResetOldmat.normalise_count` `gActive_non_car_list` `gAverage_grid_position` `gCar_car_collisions` `gCollision_count` `gCollision_detection_on__car` `gDoing_physics` `gFreeze_mechanics` `gGravity__car` `gLast_mechanics_time` `gMechanics_time_sync` `gMin_world_y` `gNon_car_spec_list` `gNum_active_non_cars` `gNum_cars_and_non_cars` `gOver_shoot` `gStop_opponents_moving` |
| `controls.c` | `GameStateUpdate.frame` `GameStateUpdate.prev_coll` `GameStateUpdate.prev_race` `GameStateUpdate.race_id` `GameStateUpdate.was_racing` `gAllow_car_flying` |
| `depth.c` | `gAcid_shade_table` `gAcid_shade_table_power` `gDepth_cueing_on` `gDepth_shade_table` `gDepth_shade_table_power` `gDistance_depth_effects` `gFog_shade_table` `gFog_shade_table_power` `gForward_sky_actor` `gForward_sky_model` `gHorizon_material` `gRearview_sky_actor` `gRearview_sky_model` `gSky_height` `gSky_image_height` `gSky_image_underground` `gSky_image_width` `gSky_on` `gSky_width` `gSky_x_multiplier` `gSky_y_multiplier` `gWater_shade_table` `gWater_shade_table_power` |
| `gamestate.c` | `GameState_Brief.names` `gGame_map` `gGame_phase` `gGame_state` `gGame_tool` |
| `globvars.c` | `gAbandon_game` `gAction_replay_mode` `gArrow_actor` `gAustere_override` `gAusterity_mode` `gCheck_point_cash` `gCheckpoint_count` `gCountdown` `gCredit_period` `gCurrent_race` `gDisallow_abandon_race` `gFrame_period` `gFrame_rate` `gFrame_start_time` `gFreeze_timer` `gGravity_multiplier` `gHost_abandon_game` `gKnobbled_frame_period` `gLast_replay_frame_time` `gNet_cars_storage_space` `gNo_races_yet` `gNon_track_actor` `gNumber_of_racers` `gPedestrians_storage_space` `gPinball_factor` `gPipe_reg_snap_after_our_car` `gPipe_reg_snap_before_new_game` `gPipe_reg_snap_before_our_car` `gPre_race_saved_game` `gRace_start` `gSeat_cars` `gTag_start_time` `gTheir_cars_storage_space` `gTimer` `gTotal_laps` `gTrack_actor` `gTrack_storage_space` `gUniverse_actor` `gWait_for_it` |
| `globvrkm.c` | `gActive_car_list` `gNum_active_cars` |
| `globvrme.c` | `gNum_viewable_cars` `gViewable_car_list` |
| `globvrpb.c` | `gCar_details` `gCurrent_net_game` `gNeed_to_send_start_race` `gNet_mode` `gNet_options` `gNet_players` `gNetwork_available` `gNumber_of_net_players` `gPending_race` `gReceived_car_details` `gStart_race_sent` `gSynch_race_start` `gWaiting_for_unpause` |
| `init.c` | `gAustere_time` `gDefault_track_material` `gNet_mode_of_last_game` `gRender_indent` |
| `mainloop.c` | `CalculateFrameRate.frames` `CalculateFrameRate.since` `UpdateFramePeriod.last_AR_mode` `UpdateTick.waiting` `gActual_last_tick_count` `gAverage_frame_period` `gLast_tick_count` `gTick_period` |
| `mcpgame.c` | `gMcp_in_race` `gOriginals` |
| `netcars.c` | `gTracks` |
| `netgame.c` | `DoNetGameManagement.last` `DoNetScores2.flash_state` `DoNetScores2.last_flash` `SendCarData.last_time` `SetGone.next` `gGame_scores` `gGone` `gHost_has_paused` `gInitialised_grid` `gIt_or_fox` `gLast_it_change` `gLast_lepper` `gNot_shown_race_type_headup` `gPed_target` `gRace_winner` `gScores_before` |
| `netlink.c` | `gNet_link` |
| `netonline.c` | `Host.mine` `NetOnline_Service.last` `NetOnline_WhyNot.text` `ReadGame.contents` `gAgain` `gAgain_ready` `gAgain_since` `gAlso_search` `gArrived` `gArrived_at` `gArrived_count` `gArrived_from` `gComputers` `gEnd` `gFound` `gFound_count` `gHost_address` `gHost_gone_text` `gHosting` `gKicked` `gKicked_count` `gLast_search` `gMe` `gNo_port` `gNote_count` `gNotes` `gOnly_there` `gOther_version` `gReason` `gRefused` `gRefused_types` `gSearching` `gWaited_for` `gWaiting` `gWaiting_count` |
| `network.c` | `NetAllocateMessage.rr_max` `NetAllocateMessage.rr_mid` `NetAllocateMessage.rr_min` `NetService.last_status_broadcast` `ReceivedJoin.count` `ReceivedJoin.from` `ReceivedJoin.group` `ReceivedTimeSync.average` `gAdd_proc` `gAsk_time` `gBastard_has_answered` `gBroadcast_stack` `gCar_was_taken` `gCurrent_join_poll_game` `gDont_allow_joiners` `gFull_screen_text` `gGuarantee_list` `gGuarantee_number` `gHost_died` `gIn_net_service` `gJoin_list_mode` `gJoin_poll_index` `gJoin_request_denied` `gLast_flush_message` `gLast_player_list_received` `gMessage_to_free` `gNet_initialised` `gNet_service_disable` `gNew_net_players` `gNext_guarantee` `gOnly_receive_guarantee_replies` `gPlaces_left` `gPlayer_list_batch_number` `gReceived_game_scores` `gReceiving_batch_number` `gReceiving_new_players` `gTime_for_next_one` `gTo_host_stack` `gWasted_news` |
| `newgame.c` | `gCurrent_game_selection` `gCurrent_net_game_count` `gGames_to_join` `gLast_game_type` `gLast_net_choose_box` `gNet_name` `gNet_race_sequence__newgame` `gNet_settings` `gNet_storage_allocated` `gNet_target` `gOptions` `gRace_index` `gShifted_default_yet` |
| `oil.c` | `gMin_z_diff` `gNext_oil_pixie` `gOil_pixies` `gOily_spills` `gZ_buffer_diff` |
| `opponent.c` | `RebuildOppoPathModel.nfaces_last_time` `RebuildOppoPathModel.nvertices_last_time` `gAcknowledged_start` `gAcme_frame_count` `gActive_car_list_rebuild_required` `gAlready_elasticating` `gBig_bang` `gChallenger_index__opponent` `gFaces_used_in_non_edit_paths` `gFirst_frame` `gMade_path_filename` `gMats_allocated` `gMellow_opponents` `gMobile_section` `gNext_elastication` `gNext_grudge_reduction` `gNext_write_during_elastication` `gNum_of_opponents_completing_race` `gNum_of_opponents_getting_near` `gNum_of_opponents_pursuing` `gNumber_of_cops_before_faffage` `gOppo_path_actor` `gOppo_path_filename` `gOppo_path_model` `gOppo_paths_shown` `gProcessing_opponents` `gStart_jumped` `gTest_toggle` `gVertices_used_in_non_edit_paths` `gWanky_arse_tit_fuck` |
| `pedestrn.c` | `gAttracted_pedestrians` `gBlind_pedestrians` `gCurrent_lollipop_index` `gCurrent_ped_path_actor` `gDanger_direction` `gDanger_level` `gDetect_peds` `gExploding_pedestrians` `gFlag_waving_bastard` `gInit_ped_instruc` `gInit_pos_mat_calc` `gInitial_instruction` `gLast_ped_message_send` `gMax_distance_squared` `gMin_respawn_time` `gNumber_of_ped_gibs` `gNumber_of_pedestrians` `gPath_actor` `gPath_mat_calc` `gPath_mat_normal` `gPed_count` `gPed_gibs` `gPed_instruc_count` `gPed_instrucs` `gPed_material` `gPed_model` `gPed_other` `gPed_ref_num` `gPed_scale_factor` `gPedestrian_array` `gPedestrian_speed_factor` `gPedestrians_on` `gProximity_rays` `gReally_stupid_ped_bug_enable` `gRespawn_variance` `gSend_peds` `gTotal_peds` `gVesuvian_corpses` `gVesuvians_last_time` `gVesuvians_this_time` `gZombie_factor` |
| `piping.c` | `gCurrent_snapshot_registration_index` `gDisable_advance` `gDisable_sound` `gEnd_of_session` `gEnd_time` `gLast_time` `gLocal_buffer` `gLocal_buffer_record_ptr` `gLocal_buffer_size` `gLoop_abort_time` `gMax_rewind_chunks` `gModel_geometry_space` `gOldest_time` `gPipe_buffer_oldest` `gPipe_buffer_phys_end` `gPipe_buffer_size` `gPipe_buffer_start` `gPipe_buffer_working_end` `gPipe_play_ptr` `gPipe_record_ptr` `gReentrancy_array` `gReentrancy_count` `gRegistration_snapshots` `gSmudge_space` `gWall_impact_point` `gWall_severity` `gYoungest_time` |
| `powerup.c` | `gNumber_of_powerups` |
| `racestrt.c` | `gBest_pos_available` `gChallenger_index__racestrt` `gChallenger_position` `gChange_race_net_mode` `gChoose_car_net_game` `gCurrent_race_index` `gGrid_number_colour` `gGrid_number_x_coords` `gLast_host_query` `gNet_race_sequence__racestrt` `gNet_synch_start` `gOpponent_index` |
| `replay.c` | `DoActionReplay.behind` `DoActionReplay.last_real_time` `PollActionReplayControls.last_real_time` `PollActionReplayControls.mouse_areas` `PollActionReplayControls.psuedo_mouse_keys` `ReverseSound.stub_printed` `SynchronizeActionReplay.gLast_synch_time` `gAction_replay_camera_mode` `gAction_replay_end_time` `gAction_replay_start_time` `gCam_change_button_down` `gCam_change_time` `gKey_down` `gLast_replay_zappy_screen` `gNo_cursor` `gPaused` `gPending_replay_rate` `gPlay_direction` `gProgress_line_left` `gProgress_line_right` `gProgress_line_top` `gReplay_rate` `gSave_bunch_ID` `gSave_file` `gSave_frame_number` `gSingle_frame_mode` `gStopped_time` |
| `seat.c` | `Activate.state` `gGone` `gInside` `gSeat_active` `gSeat_count` `gStored` |
| `session.c` | `gDelivering` `gID_base` `gSession_cars` `gSession_own_name` |
| `skidmark.c` | `SkidSection.skid` `gSkids` |
| `spark.c` | `MungeSplash.splash_ms` `MungeSplash.splash_time` `gBR_smoke_pointers` `gBR_smoke_structs` `gColumn_flags` `gDust_rotate` `gFlame_map` `gIt_type` `gN_BR_smoke_structs` `gNext_column` `gNext_shrapnel` `gNext_spark` `gNext_splash` `gOffset` `gShrapnel` `gShrapnel_flags` `gSmoke` `gSmoke_column` `gSmoke_flags` `gSmoke_num` `gSmoke_on` `gSmoke_shape` `gSpark_flags` `gSparks` `gSplash` `gSplash_car` `gSplash_flags` `gSplash_material` `gSplash_model` `gSplash_point` |
| `structur.c` | `gOpponent_mix` |
| `weather.c` | `gSnow_drift` `gSnow_last_time` `gSnow_wind` `gWeather` `gWeather_count` `gWeather_dt` `gWeather_falling` |
| `world.c` | `gActor_array` `gAdditional_actor_path` `gAdditional_actors` `gAdditional_model_path` `gAdditional_models` `gFunkotronics_array` `gFunkotronics_array_size` `gGroove_by_proxy_actor` `gGroovidelics_array` `gGroovidelics_array_size` `gKnown_actor` `gLast_actor` `gLight_array` `gNumber_of_actors` `gNumber_of_additional_models` `gNumber_of_lights` `gPrevious_groove_times` `gRace_file_version` `gRendering_accessories` `gSpec_vol_actors` `gStandard_lamp` |
<!-- end -->

### machine
<!-- machine -->
| File | Variables |
|---|---|
| `allsys.c` | `Double8BitTo16BitPixelmap.line_buff` `KeyboardHandler.extended` `PDEnterDebugger.save_it` `PDGetMousePosition.mouse_x` `PDGetMousePosition.mouse_y` `PDShutdownSystem.been_here` `gASCII_shift_table` `gASCII_table` `gBr_diaghandler` `gDOSGfx_initialized` `gExit_code` `gExtra_mem` `gFatal_error_string` `gForce_voodoo_mode` `gForce_voodoo_rush_mode` `gGraf_specs` `gKeyboard_bits` `gNetwork_profile_fname` `gNo_voodoo` `gReal_back_screen` `gReal_back_screen_locked` `gReplay_override` `gScan_code` `gShow_fatal_error` `gSwitched_resolution` `gTemp_screen` `gl_callbacks` `virtualfb_callbacks` |
| `camstick.c` | `gCommand` |
| `camtune.c` | `gChange_notice` `gEvent_count` `gEvent_head` `gEvents` `gLast_sample_time` `gRecord` `gRecord_count` `gRecord_end_ms` `gRecord_on` `gRecord_seq` `gRecord_start_ms` `gSample_count` `gSample_head` `gSamples` |
| `capture.c` | `CaptureDir.dir` `Capture_NewPath.counter` `Capture_ShotPng.copy` `Capture_ShotPng.path` `Capture_TakeNotice.text` `Crc32.ready` `Crc32.table` `FindFfmpeg.found` `FindFfmpeg.places` `FindFfmpeg.searched` `TelemetryDir.dir` `W` `gExit_hooked` `gLast_text` `gLock` `gNotice` `gQueue_bytes` `gQueue_frames` `gQueue_head` `gQueue_tail` `gRec` `gSaving` `gShot_h` `gShot_path` `gShot_png` `gShot_save` `gShot_scale` `gShot_serial` `gShot_w` `gShot_wanted` `gTask_arg` `gTask_done` `gTask_lock` `gTask_ready` `gTask_started` `gTask_thread` `gTask_work` `gThread` `gThread_started` `gWake` |
| `car.c` | `gCar_simplification_level` |
| `controls.c` | `gWhich_edit_mode` |
| `crashreports.c` | `CrashReports_Dir.dir` |
| `cutscene.c` | `gLast_demo_end_anim` |
| `demo.c` | `gLast_demo` |
| `devices.c` | `gDevice_count` `gDevices` `gLast_id` |
| `devroster.c` | `DevRosterDraw.last_time` `DrawNetwork.in` `DrawNetwork.last` `DrawNetwork.last_received` `DrawNetwork.last_sent` `DrawNetwork.out` `DrawPointer.last_spawn` `DrawRoster.bound_cos` `DrawRoster.bound_sin` `DrawRoster.tables_ready` `DrawRosterFaded.saved` `DrawRosterFaded.saved_size` `QuickRandom.seed` `gDev_roster_open` `gDev_roster_seat` `gDrips` `gFps_shown` `gHand` `gHand_map` `gHand_palette_key` `gHand_tried` `gQuickstart_active` `gQuickstart_instant` `gQuickstart_pending` `gRoster_alpha` `gRoster_angle` `gRoster_groups` `gRoster_lb_down` `gRoster_lb_time` `gRoster_missed` `gRoster_names` `gRoster_option_names` `gRoster_pending` `gRoster_prev_rb` `gRoster_record_option` `gRoster_rest_x` `gRoster_rest_y` `gRoster_selected` `gRoster_session` `gRoster_strong_time` `gRoster_weather_names` `gRoster_weather_option` |
| `drfile.c` | `gFilesystem` `gOld_file_system` |
| `drivelog.c` | `gKeys_now` `gPad` `gPad_there` `gRow_count` `gRow_total` `gRows` |
| `drmem.c` | `gAllocator` `gGuard_cap` `gGuard_count` `gGuard_cursor` `gGuard_frame` `gGuard_queue` `gGuard_queue_bytes` `gGuard_queue_cursor` `gGuard_queue_head` `gGuard_queue_len` `gGuard_reports` `gGuard_seq` `gGuard_state` `gGuard_tab` `gGuard_text` `gGuard_text_len` `gNon_fatal_allocation_errors` |
| `errors.c` | `dr_dprintf.first_time` `gError_code` `gMouse_was_started__errors` `gPalette_copy__errors` `gPixel_buffer_size__errors` `gPixels_copy__errors` |
| `features.c` | `gFeature_wanted` |
| `flicplay.c` | `gDark_mode` `gFirst_flic` `gLast_flic_name` `gLast_panel_frame_time` `gPalette` `gPalette_allocate_count` `gPalette_fuck_prevention` `gPalette_pixels` `gPanel_buffer` `gPanel_flic` `gPanel_flic_data` `gPanel_flic_data_length` `gPanel_flic_disable` `gPanel_flic_left` `gPanel_flic_top` `gPending_flic` `gPending_pending_flic` `gPlay_from_disk` `gSound_ID` `gSound_time` `gTrans_enabled` `gTransparency_on` |
| `globvars.c` | `gBack_screen` `gCD_is_in_drive` `gCut_scene_override` `gDepth_buffer` `gDiagnostic_file` `gGame_to_load` `gGraf_spec_index` `gI_am_cheating` `gInfo_on` `gInterface_within_race_mode` `gReal_graf_data_index` `gSausage_override` `gScreen` `gSound_available` `gSound_enabled` `gSound_override` `gTyping` `gTyping_slot` `gWhole_screen` |
| `globvrbm.c` | `g16bit_palette_valid` `g2d_camera` `gAlready_copied` `gBlend_actor` `gBlend_material` `gBlend_model` `gBlitting_is_slow` `gDevious_2d` `gDim_actor` `gDim_material` `gDim_model` `gExceptions` `gExceptions_file_suffix` `gExceptions_general_file` `gInterpolate_textures` `gLine_actor` `gLine_material` `gLine_model` `gMaterial` `gMaterial_fogging` `gMax_texture_aspect_ratio` `gMax_texture_side` `gNo_2d_effects` `gNo_transients` `gPerspective_is_fast` `gPrat_actor` `gPrat_material` `gPrat_model` `gShade_tables_do_not_work` `gSmall_frames_are_slow` `gTextures_need_powers_of_2` `gUse_mip_maps` `gVoodoo_rush_mode` `gYon_factor` |
| `grafdata.c` | `gCurrent_graf_data` `gGraf_data_index` |
| `graphics.c` | `DoMouseCursor.button_was_down` `DoMouseCursor.delta_x` `DoMouseCursor.last_call_time` `DoMouseCursor.last_cursor_change` `DoMouseCursor.last_required_change` `DoMouseCursor.required_cursor` `DoMouseCursor.zero_count` `FlashyMapCheckpoint.flash_state` `FlashyMapCheckpoint.last_flash` `gCurrent_conversion_table` `gCurrent_cursor_index` `gCurrent_palette` `gCurrent_palette_pixels` `gCurrent_splash` `gEval_1` `gEval_2` `gFaded_palette` `gFancy_shadow` `gFlic_palette` `gLast_palette_change` `gMouse_in_use` `gMouse_last_x_coord` `gMouse_last_y_coord` `gMouse_started` `gNext_transient` `gOrig_render_palette` `gPalette_index` `gPalette_munged` `gRender_palette` `gTransient_bitmaps` `gWs_menu_mode` |
| `harness.c` | `OS_crash_context_hook` `gHarness_platform` `gNo_network_play` `harness_game_config` `harness_game_info` |
| `harness_trace.c` | `harness_debug_level` `trace_ring` `trace_ring_count` |
| `init.c` | `Init2DStuff.fadealpha` `InitSmokeStuff.fadealpha` `gBrZb_initialized` `gBr_initialized` `gCredits_per_rank` `gGame_initialized` `gINT_005454c4` `gINT_0055142c` `gInitialisation_finished` |
| `input.c` | `KevKeyService.code` `KevKeyService.code2` `KevKeyService.last_key` `KevKeyService.last_single_key` `KevKeyService.last_time` `KevKeyService.return_val` `KevKeyService.sum` `gCurrent_cursor` `gCurrent_position` `gCurrent_typing` `gEdge_trigger_mode` `gInsert_mode` `gRolling_letters` `gThe_key` `gThe_length` `gVisible_length` |
| `intrface.c` | `gAlways_typing` `gCurrent_choice` `gCurrent_mode` `gDisabled_choices` `gDisabled_count` `gSpec` `gStart_time` |
| `joinscreen.c` | `KindScreen.last` `KindScreen.mouse_areas` `KindScreen.none` `KindScreen.spec` `NameChoice.name` `gJoin` `gJoin_again` `gJoin_frame` `gJoin_game` `gJoin_loaded` `gJoin_played` `gPictures` `gSources` |
| `loading.c` | `GetCDPathFromPathsTxtFile.cd_pathname` `GetCDPathFromPathsTxtFile.got_it_already` `OldDRfopen.source_exists` `gAllow_open_to_fail` `gCurrent_race_file_index` |
| `loadsave.c` | `ConfirmMidGameSave.flicker_off` `ConfirmMidGameSave.flicker_on` `ConfirmMidGameSave.interface_spec` `ConfirmMidGameSave.mouse_areas` `ConfirmMidGameSave.push` `DoLoadGame.flicker_off` `DoLoadGame.flicker_on` `DoLoadGame.interface_spec` `DoLoadGame.mouse_areas` `DoLoadGame.push` `DoLoadGame.recopy_areas` `SaveGameInterface.flicker_off` `SaveGameInterface.flicker_on` `SaveGameInterface.interface_spec` `SaveGameInterface.mouse_areas` `SaveGameInterface.push` `SaveGameInterface.recopy_areas` `gSave_allowed` `gSaved_games` `gStarted_typing` |
| `mainloop.c` | `gInfo_mode` |
| `mainmenu.c` | `DoMainMenuInterface.flicker_off1` `DoMainMenuInterface.flicker_off2` `DoMainMenuInterface.flicker_on1` `DoMainMenuInterface.flicker_on2` `DoMainMenuInterface.interface_spec1` `DoMainMenuInterface.interface_spec2` `DoMainMenuInterface.mouse_areas1` `DoMainMenuInterface.mouse_areas2` `DoMainMenuInterface.push1` `DoMainMenuInterface.push2` `DoVerifyQuit.flicker_off` `DoVerifyQuit.flicker_on` `DoVerifyQuit.interface_spec` `DoVerifyQuit.mouse_areas` `DoVerifyQuit.push` `gMain_menu_spec` `gMouse_was_started__mainmenu` `gPalette_copy__mainmenu` `gPixel_buffer_size__mainmenu` `gPixels_copy__mainmenu` `gReplace_background` |
| `mcp.c` | `gClients` `gDefer_a` `gDefer_b` `gDefer_id` `gDefer_mask` `gDefer_need` `gDefer_requested` `gDefer_timeout` `gDefer_w` `gDefer_wait` `gListen` `gPort` `gStarted` |
| `netcodectest.c` | `NetCodec_Test.again` `NetCodec_Test.bytes` `NetCodec_Test.seen` `gCodec_failed` `gCodec_random` |
| `newgame.c` | `DoNetOptions.flicker_off` `DoNetOptions.flicker_on` `DoNetOptions.interface_spec` `DoNetOptions.mouse_areas` `DoNetOptions.push` `FrankieOrAnnie.flicker_off` `FrankieOrAnnie.flicker_on` `FrankieOrAnnie.interface_spec` `FrankieOrAnnie.mouse_areas` `FrankieOrAnnie.push` `FrankieOrAnnie.recopy_areas` `JoinOrHostGame.flicker_off` `JoinOrHostGame.flicker_on` `JoinOrHostGame.interface_spec` `JoinOrHostGame.mouse_areas` `JoinOrHostGame.push` `JoinOrHostGame.recopy_areas` `NetGameChoices.flicker_off` `NetGameChoices.flicker_on` `NetGameChoices.interface_spec` `NetGameChoices.mouse_areas` `NetGameChoices.push` `SelectSkillLevel.flicker_off` `SelectSkillLevel.flicker_on` `SelectSkillLevel.interface_spec` `SelectSkillLevel.mouse_areas` `SelectSkillLevel.push` `gLast_graph_sel__newgame` `gRadio_bastards__newgame` `gRadio_selected` `gThe_interface_spec__newgame` |
| `options.c` | `DoControlOptions.flicker_off` `DoControlOptions.flicker_on` `DoControlOptions.interface_spec` `DoControlOptions.mouse_areas` `DoControlOptions.push` `DoGraphicsOptions.flicker_off` `DoGraphicsOptions.flicker_on` `DoGraphicsOptions.interface_spec` `DoGraphicsOptions.mouse_areas` `DoGraphicsOptions.push` `DoOptions.flicker_off` `DoOptions.flicker_on` `DoOptions.interface_spec` `DoOptions.mouse_areas` `DoOptions.push` `DoSoundOptions.flicker_off` `DoSoundOptions.flicker_on` `DoSoundOptions.interface_spec` `DoSoundOptions.mouse_areas` `DoSoundOptions.push` `DrawKeyAssignments.on_radios_last_time` `gCurrent_key` `gLast_graph_sel__options` `gPending_entry` `gRadio_bastards__options` `gThe_interface_spec__options` |
| `perf.c` | `Perf_context_hook` `buckets` `current_part` `enabled` `event_count` `events` `frame_count` `frame_parts` `frames` `frames_load` `frames_parts` `frames_total` `hitch_count` `hitches` `hitches_lost` `last_counters` `last_end_ms` `max_dt` `max_parts` `part_start_ms` `recent_dts` `start_ms` `sum_dt` `sum_parts` `sum_parts_dt` `swap_start_ms` `typical_ms` |
| `racestrt.c` | `ChangeCar.flicker_off` `ChangeCar.flicker_on` `ChangeCar.interface_spec` `ChangeCar.mouse_areas` `ChangeCar.push` `ChangeRace.flicker_off` `ChangeRace.flicker_on` `ChangeRace.interface_spec` `ChangeRace.mouse_areas` `ChangeRace.push` `DoAutoPartsShop.flicker_off` `DoAutoPartsShop.flicker_on` `DoAutoPartsShop.interface_spec` `DoAutoPartsShop.mouse_areas` `DoAutoPartsShop.push` `DoChallengeScreen.flicker_off` `DoChallengeScreen.flicker_on` `DoChallengeScreen.interface_spec` `DoChallengeScreen.mouse_areas` `DoChallengeScreen.push` `DoGridPosition.flicker_off` `DoGridPosition.flicker_on` `DoGridPosition.interface_spec` `DoGridPosition.mouse_areas` `DoGridPosition.push` `DoPartsShop.flicker_off` `DoPartsShop.flicker_on` `DoPartsShop.interface_spec` `DoPartsShop.mouse_areas` `DoPartsShop.push` `DoSelectRace.flicker_off` `DoSelectRace.flicker_on` `DoSelectRace.interface_spec` `DoSelectRace.mouse_areas` `DoSelectRace.push` `NetSynchRaceStart2.flicker_off_c` `NetSynchRaceStart2.flicker_off_hf` `NetSynchRaceStart2.flicker_off_hs` `NetSynchRaceStart2.flicker_on_c` `NetSynchRaceStart2.flicker_on_hf` `NetSynchRaceStart2.flicker_on_hs` `NetSynchRaceStart2.interface_spec_c` `NetSynchRaceStart2.interface_spec_hf` `NetSynchRaceStart2.interface_spec_hs` `NetSynchRaceStart2.mouse_areas_c` `NetSynchRaceStart2.mouse_areas_hf` `NetSynchRaceStart2.mouse_areas_hs` `NetSynchRaceStart2.push_c` `NetSynchRaceStart2.push_hf` `NetSynchRaceStart2.push_hs` `SelectRaceDraw.test2` `gDare_start_time` `gDraw_grid_status` `gFade_away_parts_shop` `gGrid_transition_stage` `gStart_interface_spec` `gSwap_grid_1` `gSwap_grid_2` |
| `racesumm.c` | `DoEndRaceSummary1.flicker_off` `DoEndRaceSummary1.flicker_on` `DoEndRaceSummary1.interface_spec` `DoEndRaceSummary1.mouse_areas` `DoEndRaceSummary1.push` `DoEndRaceSummary2.flicker_off` `DoEndRaceSummary2.flicker_on` `DoEndRaceSummary2.interface_spec` `DoEndRaceSummary2.mouse_areas` `DoEndRaceSummary2.push` `DoNetRaceSummary.flicker_off` `DoNetRaceSummary.flicker_on` `DoNetRaceSummary.interface_spec` `DoNetRaceSummary.mouse_areas` `DoNetRaceSummary.push` `DrawSummary.last_change_time` `DrawSummary.last_time` `gBack_button_ptr` `gCredits_per_ms` `gDone_initial` `gLast_wreck_draw` `gOld_back_button` `gPlayer_lookup` `gRank_etc_munged` `gRank_increase` `gRank_per_ms` `gSumm_sound` `gSummary_start` `gTemp_credits` `gTemp_earned` `gTemp_lost` `gTemp_rank` `gTemp_rank_increase` `gUser_interacted` `gWreck_array` `gWreck_camera` `gWreck_count` `gWreck_gallery_start` `gWreck_render_area` `gWreck_root` `gWreck_selected` `gWreck_start_zoom` `gWreck_z_buffer` `gWreck_zoom_in` `gWreck_zoom_out` `gWreck_zoomed_in` |
| `seatinput.c` | `gKeys_any` `gKeys_one_player` `gKeys_own` `gMenu_device` `gSeat_input` `gSeen` |
| `seatinputtest.c` | `gInput_failed` `gMade_up` `gTicks` |
| `seattest.c` | `gFailed` `gShared` |
| `sessiontest.c` | `Session_Test.game` `Session_Test.message` `gSession_failed` |
| `sound.c` | `DRS3StartSound.last_seat` `DRS3StartSound.last_sound` `DRS3StartSound.last_time` `gCDA_is_playing` `gCDA_tag` `gCD_fully_installed` `gCD_is_disabled` `gCar_outlet` `gChannel_seats` `gEffects_outlet` `gEngine_outlet` `gIndexed_outlets` `gLast_sound_service` `gLast_tune` `gMIDI_id` `gMusic_available` `gMusic_outlet` `gOld_sound_detail_level` `gPedestrians_outlet` `gRandom_CDA_tunes` `gRandom_MIDI_tunes` `gRandom_Rockin_MIDI_tunes` `gServicing_sound` `gSong_repeat_count` `gSound_detail_level` `gSound_sources_inited` `gVirgin_pass` |
| `spark.c` | `gShrapnel_model` `gSparks_shown` |
| `split.c` | `Split_DrawScores.flash` `Split_DrawScores.last_flash` `Split_HeadupSlot.slot` `gFirst_seat` `gFirst_seat_changed` `gSplit_back` `gSplit_cameras` `gSplit_powerups` `gSplit_render` `gSplit_whole` |
| `udp.c` | `gUdp_cut` `gUdp_cut_end` `gUdp_ends` `gUdp_jitter` `gUdp_lag` `gUdp_loss` `gUdp_random` `gUdp_users` |
| `udptest.c` | `Round.fast` `Round.next` `gFailed` |
| `utility.c` | `BlendifyMaterialPrimitively.alpha25` `BlendifyMaterialPrimitively.alpha50` `BlendifyMaterialPrimitively.alpha75` `DRMaterialClone.name_suffix` `PossibleService.last_service` `g16bit_palette` `gEncryption_method` `gIn_check_quit` `gLost_time` `gPicture_random` `gSource_for_16bit_palette` |
| `vibrate.c` | `gStrength` `gUntil_ms` |
| `weather.c` | `gFlakes` `gFlakes_ready` |
| `world.c` | `ReallySetWallTexturingLevel.tweaker` `gGroove_funk_bindings` `gSpec_vol_mode` `gWall_texturing_level` |
<!-- end -->

### temp
<!-- temp -->
| File | Variables |
|---|---|
| `brucetrk.c` | `RenderTrack.camera` `RenderTrack.column_x` `RenderTrack.column_z` `RenderTrack.edge_after` `RenderTrack.edge_before` `RenderTrack.max_x` `RenderTrack.max_z` `RenderTrack.min_x` `RenderTrack.min_z` `RenderTrack.result` `RenderTrack.tan_fov_ish` `StripBlendedFaces.nfaces_allocated` `gDefault_blend_pc` `gMr_blendy` |
| `car.c` | `AddCollPoint.d` `CollCheck.oldk` `CollideTwoCars.is_old_point_available` `CollideTwoCars.oldn1` `CollideTwoCars.oldn2` `CollideTwoCars.oldr1` `CollideTwoCars.oldr2` `RotateCarFirstOrder.max_rad` `gAccel` `gControl__car` `gDt` `gEliminate_faces` `gFace_count` `gFace_list__car` `gFace_num__car` `gGround_normal__car` `gMaterial_index` `gMetal_crunch_sound_id__car` `gMetal_scrape_sound_id__car` `gNew_ground_normal__car` |
| `crashreports.c` | `CrashReports_List.dirs` `CrashReports_Path.reports` `CrashReports_Sha256.buf` `CrashReports_Sha256.cache_hex` `CrashReports_Sha256.cache_key` `CrashReports_Sha256.cache_size` |
| `crush.c` | `gHit_by_car` |
| `displays.c` | `gDim_amount` |
| `drivelog.c` | `DriveLog_Load.line` |
| `finteray.c` | `gNearest_T` `gNearest_face` `gNearest_face_group` `gNearest_model` `gNfaces` `gPick_model_to_view__finteray` `gPling_face` `gPling_materials` `gReal_material` `gSelected_model` `gSub_material` `gTemp_group` |
| `globvrpb.c` | `gRendering_mirror` |
| `graphics.c` | `gIdentity34` `gLollipops` `gNumber_of_lollipops` `gSaved_shade_tables` `gSaved_table_count` `gScratch_palette` `gScratch_pixels` `gShadow_clip_plane_count` `gShadow_clip_planes` `gShadow_hither_min_move` `gShadow_hither_z_move` `gShadow_level` `gShadow_light_ray` `gShadow_light_x` `gShadow_light_z` |
| `mainloop.c` | `CheckPlayersDevices.last_shown` `gMenu_wanted` |
| `mcp.c` | `CallTool.chunk` `CallTool.files` `CallTool.flags` `CallTool.reports` `TelemetryGet.files` `TelemetryGet.line` `TelemetryGet.wanted` |
| `oppocar.c` | `ControlCar__oppocar` `gCollision_detection_on__oppocar` `gControl__oppocar` `gFace_list__oppocar` `gFace_num__oppocar` `gGravity__oppocar` `gGround_normal__oppocar` `gMetal_crunch_sound_id__oppocar` `gMetal_scrape_sound_id__oppocar` `gNew_ground_normal__oppocar` `gOld_yaw__oppocar` `gOur_yaw__oppocar` |
| `opponent.c` | `RematerialiseOpponent.count` `RematerialiseOpponent.highest` `RematerialiseOpponent.total` `SearchForSection.routes_found` `SearchForSection.shortest_dist` `gFrame_period_for_this_munging` `gFrame_period_for_this_munging_in_secs` `gSFS_count` `gSFS_cycles_this_time` `gSFS_max_cycles` `gSFS_total_cycles` `gTime_stamp_for_this_munging` |
| `pedestrn.c` | `gPed_colliding` |
| `piping.c` | `gCar_pos` `gCar_ptr` `gMax_distance` `gMr_chunky` `gMr_chunky2` `gReference_pos` `gTrigger_time` |
| `raycast.c` | `gAbove_face_index` `gAbove_model` `gBelow_face_index` `gBelow_model` `gCurrent_y` `gHighest_y_below` `gLowest_y_above` `gPick_model_to_view__raycast` `gY_picking_camera` `material_unk1` `model_unk1` |
| `spark.c` | `gLollipop_model` `gSmoke_dep_hi` `gSmoke_dep_lo` `gSmoke_last_circle` `gSmoke_last_line` `gSmoke_rejected` `gSmoke_scr_hi` `gSmoke_scr_lo` `gSmoke_shade_max_offset` |
| `trig.c` | `mat23tmp1` `mat23tmp2` `mattmp1__trig` `mattmp2__trig` |
| `view.c` | `gKept` `gKept_bytes` `gKept_count` `gKept_room` `gKept_size` `gKept_used` `gView_changed` `gWorld_camera` |
| `world.c` | `FunkThoseTronics.tmp_v2` `gActor_centre` `gCurrent_rotate_mode` `gCurrent_scale_mode` `gDelete_count` `gDelete_list` `gNearest_actor` `gNearest_distance` `gSight_distance_squared` `gTemp` |
<!-- end -->

### fixed
<!-- fixed -->
| File | Variables |
|---|---|
| `allnet.c` | `gMsg_header_strlen` |
| `car.c` | `ControlCar` `gCar_simplification_factor` `gDefensive_powerup_factor` `gEngine_powerup_factor` `gOffensive_powerup_factor` `gZero_v__car` |
| `cockpit.c` | `s_count` `s_entries` `s_loaded` |
| `controls.c` | `gAbuse_text` `gEdit_funcs` `gEdit_mode_names` `gKev_keys` `gToggle_array` |
| `crush.c` | `gSmoke_damage_step` `gSteal_ranks` `gWheel_circ_to_width` |
| `displays.c` | `gBR_fonts` `gCached_font` `gHeadup_images` |
| `drmem.c` | `gMem_names` `gStainless_classes` |
| `errors.c` | `gError_messages` |
| `flicplay.c` | `gFlic_bunch` `gFlic_bunch0` `gFlic_bunch1` `gFlic_bunch2` `gFlic_bunch3` `gFlic_bunch4` `gFlic_bunch5` `gFlic_bunch6` `gFlic_bunch7` `gFlic_bunch8` `gMain_flic_list` `gTrans_fonts` `gTranslation_count` `gTranslations` |
| `globvars.c` | `gApplication_path` `gBig_font` `gCamera_angle` `gCamera_hither` `gCamera_yon` `gCar_cred_value` `gCar_crush_limit_deviant` `gCar_crush_max_fold` `gCar_crush_min_fold` `gCar_crush_softness` `gCar_crush_split_chance` `gCar_crush_wibble` `gCar_time_value` `gCop_speed_factor` `gCredit_period_network` `gCredit_period_single` `gCunning_stunt_bonus` `gCut_delay_1` `gCut_delay_2` `gCut_delay_3` `gCut_delay_4` `gDefault_default_water_spec_vol` `gDefault_engine_noise_index` `gDefault_gravity` `gDefault_water_spec_vol` `gDigits_pix` `gDir_separator` `gDisabled_vector` `gFont_7` `gFox_start_time` `gHeadup_font` `gIcons_pix` `gIcons_pix_low_res` `gInitial_net_credits` `gJoystick_deadzone` `gJump_start_fine` `gNet_offensive` `gNet_recovery_cost` `gNet_repair_cost` `gNet_softness` `gNumber_of_races` `gOpponent_speed_factor` `gOpponents` `gPed_time_value` `gPoints_per_second` `gRace_list` `gRender_shade_table` `gRepair_cost` `gRoll_over_creds` `gRoll_over_time` `gYon_multiplier` |
| `globvrkm.c` | `gMin_camera_car_distance` `gRecovery_cost` |
| `globvrpb.c` | `gHighest_pedestrian_value` `gPedestrian_distance_squared` `gPedestrian_image` |
| `grafdata.c` | `gGraf_data` |
| `graphics.c` | `gAmbient_adjustment` `gArrows` `gColourValues` `gColours` `gCursor_gib_x_offsets` `gCursor_gib_y_offsets` `gCursor_giblet_images` `gCursor_giblet_sequence0` `gCursor_giblet_sequence1` `gCursor_giblet_sequence2` `gCursor_giblet_sequence3` `gCursor_giblet_sequences` `gCursor_giblets` `gCursor_transient_index` `gCursor_x_offsets` `gCursor_y_offsets` `gCursors` `gFont_names` `gFonts` `gMap_colours` `gPalette_conversion_table` `gRGB_colours` `gShadow_actor` `gShadow_dim_amount` `gShadow_material` `gShadow_model` `gShadow_points` |
| `harness.c` | `carmageddon_ascii_tables` `carmageddon_german_ascii_tables` `demo_ascii_tables` `platform_bootstraps` `xmas_ascii_tables` |
| `init.c` | `gInitial_credits` `gInitial_rank` |
| `input.c` | `gGo_ahead_keys` `gLetter_x_coords` `gLetter_y_coords` |
| `loading.c` | `gDamage_names` `gDecode_string` `gDecode_thing` `gDef_def_water_screen_name` `gDemo_armour` `gDemo_offensive` `gDemo_opponents` `gDemo_power` `gDemo_rank` `gDestn_screen_mat` `gDrivable_car_names` `gFloorpan_names` `gFunk_groove_flags` `gGroove_funk_offset` `gHeadup_image_info` `gNet_avail_names` `gRaces_file_names` `gSource_screen_mat` `gWheel_actor_names` `gYour_car_names` |
| `mcp.c` | `IsGameTool.names` `StickJson.names` `kDeferredReply` `kToolsJson` |
| `mcpgame.c` | `Phase.types` `PlayerStatus.names` `ReadCarFile.actor` `ToolCarCompare.list` `ToolNetwork.kinds` `ToolOpponents.objectives` `ToolPlayersBrief.units` `ToolRaceInfo.skills` `ToolRaceInfo.weathers` `gRepairs` |
| `netgame.c` | `gPowerup_cost` |
| `network.c` | `gMax_messages` `gMess_max_flags` `gMess_mid_flags` `gMess_min_flags` `gMessage_header_size` `gMid_messages` `gMin_messages` `gRace_only_flags` |
| `newgame.c` | `_name1` `_name2` `gAnne_flic_data` `gAnne_flic_data_length` `gBasic_car_names` `gFrank_flic_data` `gFrank_flic_data_length` |
| `oil.c` | `gOil_pixie_names` |
| `opponent.c` | `gBIG_APC_index` `gBit_per_node` `gCop_name` `gCop_pursuit_speed_percentage_multiplier` `gDefinite_cop_pursuit_speed` `gDefinite_no_cop_pursuit_speed` `gDrone_name` `gGrudge_reduction_per_period` `gHead_on_cos_value` `gIn_view_distance` `gMat_dk_blu` `gMat_dk_grn` `gMat_dk_gry` `gMat_dk_red` `gMat_dk_turq` `gMat_dk_yel` `gMat_lt_blu` `gMat_lt_grn` `gMat_lt_gry` `gMat_lt_red` `gMat_lt_turq` `gMat_lt_yel` `gMat_md_gry` `gMat_md_yel` `gMax_bangness` `gMin_bangness` `gMinimum_yness_before_knackerisation` `gOpponent_nastyness_frigger` `gPath_section_type_names` |
| `options.c` | `gDials_pix` `gKey_count` `gKey_defns` `gKey_names` `gOrig_key_mapping` |
| `pedestrn.c` | `gCollide_commands` `gExploding_ped_scale` `gInstruc_commands` `gMin_ped_gib_speeds` `gPed_geb_names` `gPed_gib_counts` `gPed_gib_distrib` `gPed_gib_materials` `gPed_gib_maxes` `gPed_gib_names` `gPed_gib_speeds` `gPed_size_counts` `gPed_sound_disable` `gProx_ray_shade_table` `gRate_commands` `gZero_v__pedestrn` |
| `piping.c` | `gReset_procs` `gZero_vector` |
| `powerup.c` | `gFizzle_height` `gFizzle_in` `gFizzle_names` `gGot_procs` `gLose_procs` `gPed_harvest_sounds` `gPeriodic_procs` `gReal_render_palette` `gZero_v__powerup` |
| `pratcam.c` | `gNumber_of_prat_flics` `gNumber_of_prat_sequences` `gPratcam_flics` `gPratcam_sequences` |
| `racestrt.c` | `gBullet_image` `gDeceased_image` `gGrid_y_adjust` `gRefund_rate` `gTaken_image` |
| `racesumm.c` | `gChrome_font` |
| `replay.c` | `gReplay_pixie_names` `gReplay_pixies` |
| `skidmark.c` | `gBoring_material_names` `gMaterial_names` |
| `spark.c` | `GenerateSmokeShades.bb` `GenerateSmokeShades.bd` `GenerateSmokeShades.bg` `GenerateSmokeShades.gb` `GenerateSmokeShades.gd` `GenerateSmokeShades.gg` `GenerateSmokeShades.rb` `GenerateSmokeShades.rd` `GenerateSmokeShades.rg` `MakeCarIt.shade_num` `gBlack_material` `gBlack_smoke_shade_table` `gDark_smoke_shade_table` `gDust_table` `gGrey_smoke_shade_table` `gIt_shade_table` `gNum_dust_tables` `gNum_splash_types` `gShade_list` |
| `trig.c` | `gFixed_sine_table` `gFloat_sine_table` |
| `utility.c` | `gLong_key` `gMisc_strings` `gOther_long_key` |
| `world.c` | `DisposeSuffixedMaterials.suffixes` `gAxis_names` `gCar_texturing_level` `gDepth_effect_names` `gFunk_anim_names` `gFunk_move_names` `gFunk_nature_names` `gFunk_type_names` `gGroove_nature_names` `gGroove_object_names` `gGroove_path_names` `gLollipop_names` `gRoad_texturing_level` `gTime_mode_names` |
<!-- end -->
