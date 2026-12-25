ENet (https://github.com/lsalzman/enet), master at commit 5aa1b688acc9, unchanged; only the files the game needs. MIT licence, see LICENSE.
Not the release 1.3.18: the checks of fragments and waiting data were corrected after it.

`protocol.c` is compiled with its two socket functions renamed, so that all packets pass through `src/harness/net/udp.c`, which can delay and lose them for testing.
