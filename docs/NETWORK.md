# Playing with other computers

What a session, a seat and the join screen are: [MULTIPLAYER.md](MULTIPLAYER.md). Testing it: [LAB.md](LAB.md), "Network".

| File | What is in it |
|---|---|
| `common/netonline.c` | the connection, from opening to closing, and how much a computer may send |
| `common/netsearch.c` | finding games, in the local network and at an address |
| `common/netjoin.c` | who is let in: versions, password, coming back |
| `common/netmessages.c` | the messages of the game, in packets and out of them |
| `common/netcodec.c` | writes and reads every kind of message, and checks it |
| `common/netcars.c` | works out where a far car is by now |
| `common/netopponents.c` | opponents and cops, which the host drives |
| `common/netplayers.c` | who leaves or is thrown out, scores |
| `common/netlink.c` | the way for messages when nobody is elsewhere |
| `common/netmenu.c`, `readyscreen.c`, `netchat.c` | menus, waiting room, chat |
| `harness/net/udp.c`, `net/router.c`, `secret.c` | packets, asking the router, the password |

## How it works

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

## In the menus

*New network game* asks: split screen, network, or both. With both, `JoinScreen_Do` shows "Who plays?" first and returns `eJoin_network`; `DoMultiPlayerStart` then goes
the original's way for hosting and joining and asks `joinscreen.c` for what belongs to the players: `JoinScreen_ChooseCars` (everybody at once; with random
cars it is skipped), `JoinScreen_SeatAll` before `NetHostGame` or `NetJoinGame`, `JoinScreen_AllSeated` after it, which gives out the devices.

In the waiting room every player says "ready", and can take it back (`PollReady` in `readyscreen.c`, `Session_SetReady`): A, Space or Enter, each player at a computer
with their own device. B takes it back too, then leaves. The status "unknown" of the original stands for "not ready", so the messages are the same. The race starts
when all are ready and somebody is there from another computer; the host's *Start now* does not wait for that. The buttons of the screen belong to player 1.
**Address and password**: X, Tab or a click on the line below the list of games opens `JoinScreen_Internet`. The address goes to `NetOnline_SearchAt`, which looks up a name once and
then asks there together with the local network, so the game appears in the same list; the line above says when nobody answers (`NetOnline_SearchState`). It is saved in
`splitscreen.ini`, the password never is: it is `harness_game_config.net_password`, for hosting and joining. A locked game asks for it (`JoinScreen_AskPassword`), and again after a
refusal; `NetOnline_TryAgain` forgets the refused connection. All of it is `TypingScreen`: a keyboard types, a controller chooses letters on the screen. Everything typed becomes
capitals, `--password=` too.

Before every race all start as not ready. A game started with `--host` or `--connect` says "ready" by itself, as the original did.

## The messages

All of the original's are kept. A client may send only what is listed for it (`Codec_ClientMaySay`), and about a car only if its player sits there. Everything is guaranteed (sent again until it arrives) except mechanics, non-car info, cop info, time sync, recover, scores and pedestrian: there the next message is
newer. Pedestrians that count for the score are guaranteed.

| Who | Messages |
|---|---|
| Client to host | send me details, car details request, join (one per player, with their number in the group), leave, host query, status report, headup, confirm, suicide (gameplay) |
| Client to everybody, through the host | mechanics (own cars), recover, power-up, oil spill, wasted, pedestrian, crush point |
| Host only | details, new player list (also the answer "no": full, car taken, only n places), car details, start race, host reply, race over, hosticide, time sync, scores, game scores, gameplay, non-car info and position, cop info, disable car (new use: that player was thrown out), enable car (not used) |

## Dents and smoke

Every dent is decided at one computer and sent as a crush point; all the others make the same one (only the random crumpling around it differs a little).
Between two cars the host decides, like the damage. For a wall it is the computer where the car is driven; the host passes it on. The number in the message
holds the crush point, the car's model (near, far, inside) and whether a driver's computer decided.
Smoke is not sent. It follows the damage: at the end of a physics step for cars driven here, on arrival for the others.

## Late news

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

## Lost connections and leaving

- After 5 seconds of silence everybody reads "WAITING FOR ...", after 15 the computer is gone with all its players.
- **Coming back**: from 3 seconds on a silent client knocks again with its number and its secret. If its address has changed (another Wi-Fi), the host moves
  the place to the new connection and sends the list of players and the state of the race again. Car and score stay.
- **One of several players** at a computer can leave alone (`Net_PlayerLeaves`); the others there play on. Their place in the list stays until the computer goes.
- **Throwing out** (`Net_ThrowOut`): one player, or the computer if it was the last one there; that address does not come into this game again. In the waiting room the host chooses
  the player's row (`StepToThrow` in `readyscreen.c`), in the race an entry at the end of the list of messages (`PhraseFor` in `netchat.c`, so not when the game's option for messages is off). Both ask once
  more, and remember the player's ID, not the place in the list, which changes when somebody goes. `/KICK` does it at once.
- **The host leaves**: the game ends for everybody, with a message. Moving the host is not planned.

## Seeing what goes on

With **Toggle FPS** on the developer wheel a network game also shows ping and lost packets, KB per second out and in, and the average correction. Save
telemetry has the `net_` columns, MCP has `network_info` (connections) and `players_info` (every player: status, score, damage, levels), and crash reports have the state and the last 32 events. None of them contains an address.

## The way in from the internet

`harness/net/router.c` asks the router for the host's UDP port with UPnP: search (SSDP), description, `AddPortMapping`, `GetExternalIPAddress`, one small step per frame, so nothing waits.
The permission is for two hours and renewed after one; routers that only know permanent ones (error 725) get such an order. It is removed when the host closes the game or the program ends;
after a crash it runs out by itself. Only a router that answers from the address in its own description, inside the local network, is believed. No server outside is asked for anything.
It never happens by itself: X or Tab twice in the waiting room (`DrawWayIn`), or `--open-router`. `DETHRACE_ROUTER=127.0.0.1:<port>` is for tests with a stand-in.

## Safety: what a changed program or a stranger can do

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

It is tested with a copy that attacks: [LAB.md](LAB.md), "Attack".
