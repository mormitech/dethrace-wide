# Versions of the libraries

Write the new version here when you update a library. "Unchanged" means that the files are exactly those of the project.

| Folder | Project | Version | Changes of ours |
|---|---|---|---|
| `BRender-v1.3.2` | https://github.com/mormitech/BRender-v1.3.2 | a submodule, see git | our own branch of dethrace-labs/BRender-v1.3.2 |
| `enet` | https://github.com/lsalzman/enet | commit 5aa1b688acc9, newer than 1.3.18 | unchanged, see its README |
| `inih` | https://github.com/benhoyt/inih | r63 | unchanged |
| `libsmacker` | https://github.com/greg-kennedy/libsmacker | 1.1.1 | two error messages switched off; the palette fix of 22 February 2026 (acad48d) |
| `miniaudio` | https://github.com/mackron/miniaudio | 0.11.26 | unchanged |
| `stb` | https://github.com/nothings/stb | `stb_vorbis.c` 1.25 | unchanged |

**libsmacker stays at 1.1.1.** Version 1.2.0 ends a debug build at an empty film file, and some copies of the game have empty films. It has to be
tested with real films first.

**SDL** is not in this folder. The files for Windows and Linux use the versions in `.github/workflows/workflow.yaml`; the Mac file has to use the same.
