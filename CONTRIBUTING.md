# Working on dethrace-wide

This is a fork of [dethrace](https://github.com/dethrace-labs/dethrace). A fault that is there too is best reported there.

## Reporting a bug

Open an issue here, with the steps to get there, and a picture or a video if it can be seen. Say which version (it is in the name of the file you downloaded), which
system, and how many players. On Windows add the crash report, if there is one: the [README](README.md) says where it is.

## Building

You need CMake, Ninja, a C compiler and SDL2.

```sh
git clone --recursive https://github.com/mormitech/dethrace-wide
cd dethrace-wide
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
```

The game needs the files of Carmageddon or the Splat Pack: [docs/CONFIGURATION.md](docs/CONFIGURATION.md).

## Before a change goes in

```sh
tools/rules.py --fix                       # our rules, and the format of our files (needs clang-format 18: pipx install clang-format==18.1.8)
tools/test.sh                              # all tests, about a minute
tools/test.sh <a copy of the game folder>  # and drives with the real game
```

GitHub checks the same, except the drives, and builds for Windows and Linux. A warning in one of our files stops the build.

- What the tests are, and how to write one: [docs/TESTING.md](docs/TESTING.md)
- Measuring how the game moves, without a window: [docs/LAB.md](docs/LAB.md)

## The rules

**Two kinds of files.** `tools/original-files.txt` lists the files that are dethrace's; all others are ours.

- In dethrace's files we change as little as possible, so that its new versions can be taken over. A change sits in `#ifdef DETHRACE_FIX_BUGS`, has a comment
  `// dethrace-wide:`, and is best only a call to a file of ours. These files are not formatted anew. dethrace's own rules:
  [CONTRIBUTING.md](https://github.com/dethrace-labs/dethrace/blob/main/CONTRIBUTING.md).
- Our files: where things are is in [docs/CODE_LAYOUT.md](docs/CODE_LAYOUT.md). What the parts of a feature share is in a header `...parts.h`.

**In our files**

- C, no C++. The code has to build with GCC, Clang and Visual Studio.
- At the top 1 to 3 sentences: what the file is for.
- A function that other files call has a comment in the header: what goes in, what comes out, what to look out for. In the code comments say why, not what.
- Plain, short English.
- Text is copied with `Text_Copy`, `Text_Add` (`harness/text.h`) or `snprintf`, never with `strcpy`, `strcat` or `sprintf`.
- A number picked by feel belongs into `harness/wide_tuning.h`.
- A variable that each player at the computer has for themselves needs `SEAT_VAR`: [docs/MULTIPLAYER.md](docs/MULTIPLAYER.md). Every new
  global or static variable needs a line in `tools/globals/groups.txt`, unless its file has one for all.

**Features that are not finished** go into `main` too, switched off in final versions: `harness/features.c`.

## A release

1. Write what is new at the top of [docs/RELEASE_NOTES.md](docs/RELEASE_NOTES.md) and in [docs/CHANGELOG.md](docs/CHANGELOG.md), push `main`, and wait until
   GitHub is green.
2. On a Mac: `git tag v1.2.3`, then `tools/mac-release.sh v1.2.3 --publish`. It builds and checks the Mac file, pushes the tag, waits until GitHub has built the files for Windows
   and Linux, and adds its own. Without `--publish` it only builds and checks.

## License

What you contribute is under [GPL v3](LICENSE).
