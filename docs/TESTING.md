# Tests

```sh
tools/test.sh                              # everything that needs no files of the game, about a minute
tools/test.sh <a copy of the game folder>  # and drives in the lab
```

The game is built twice, once with AddressSanitizer, which stops at every bad memory access. Use a copy of the game folder, never the one you play with.

| What | Where | Runs on GitHub |
|---|---|---|
| Unit tests: single functions | `test/` | yes |
| Tests inside the game: the players' variables, controls, sessions, network, recording | `seattest.c`, `seatinputtest.c`, `sessiontest.c`, `netcodectest.c`, `udptest.c`, `capturetest.c` | yes |
| Crash reports on Windows | `.github/workflows/workflow.yaml` | yes |
| Drives in the lab ([LAB.md](LAB.md)) | `tools/lab` | no, they need the game's files |

GitHub runs the first two on Windows and Linux, there also with AddressSanitizer.

`tools/rules.py` checks the rules for our own files: a description at the top, no unsafe text functions, and with `--format` the format. GitHub runs it too.

## With CTest

```sh
cmake -B build -G Ninja -DBUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure   # add -R unit for the unit tests only
```

A test inside the game can also be started by hand: `DETHRACE_SEAT_TEST=1`, `DETHRACE_NET_TEST=1` or `DETHRACE_CAPTURE_TEST=1` as an environment
variable, then the game.

## A new unit test

`dethrace_tests` is a program of its own, made of the game's compiled files, so a test can call every function that is not `static`.

1. Write `test/<name>.c` with a function `Test_<Name>`. `CHECK(...)` and `CHECK_NEAR(value, wanted, by)` are in `test/test.h`.
2. Add the function to `test/test.h`, to the list in `test/main.c`, and the name to the two lists in `test/CMakeLists.txt`.
3. Break the function on purpose once, and see that the test fails.

A change that must not change how the game drives is checked with `tools/lab/same.sh`, which compares two builds frame by frame.
