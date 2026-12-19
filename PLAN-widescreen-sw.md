# Plan: true widescreen in the software renderer

Goal: Carmageddon in dethrace at 16:9, 21:9 or any wider shape, with **more picture at the sides** (not stretched). It uses the **software renderer** (no `--opengl`) and keeps the original look. The approach is to copy the widescreen work from TRPB's [dethrace-slop-pack](https://github.com/TRPB/dethrace-slop-pack) (GPL-3.0, OpenGL-only widescreen) and make it work without OpenGL.

- Repo: `mormitech/dethrace-wide`, local `~/Code/dethrace-wide`, commits straight on `main`.
- Commit author: mormitech. Credit TRPB / Tom Butler in each ported commit and in the README.
- Source of the changes: `~/Code/dethrace-widescreen` (remote `dw` there points at this repo). The two forks split on 2026-09-07 at `08aa5df3`.

## Why most of this already fits software mode

- The slop pack keeps the real screen width in `gGraf_specs[].phys_width` and the game's 4:3 canvas in `total_width`. All its HUD, menu, map and cockpit fixes shift 2D drawing by `WsScreenOffsetX() = (phys_width - total_width) / 2`. That code is shared by both renderers.
- The software branch of `PDInitScreen` (`src/DETHRACE/pc-all/allsys.c`) already makes the window and BRender's `virtualframebuffer` from `phys_width × phys_height`. The back screen, render screen and depth buffer are all `BrPixelmapMatch` copies of it, so they widen with it.
- The camera aspect is `gWidth / gHeight` of the render area (`init.c`, `InitialiseCamera` and friends). BRender's field of view is vertical, so a wider render area gives more picture at the sides ("Hor+") by itself.
- The one gate is in `PDInitScreenVars`: `phys_width` is widened only `if (harness_game_config.opengl_3dfx_mode && …)`. Lifting it for software mode is the core change. Everything else is fixing places that assume 640 or 320.

## What gets ported (from the slop pack)

Upstream has changed many of the same files since the split (car.c, displays.c and graphics.c by hundreds of lines). So each piece is **hand-ported**, not cherry-picked.

| Slop commit | What | Port |
|---|---|---|
| `a1775f55` harness: custom resolution | `[Slop] Width/Height` in dethrace.ini → `harness_game_config.screen_width/height` (config.h, harness.c). Window size separate from render size; letterboxed viewport and mouse mapping in sdl2.c/sdl3.c | Adapt: keep ini keys and the window/render split for the **software** path (`SDL_RenderSetLogicalSize` + texture of render size). Skip MSAA and GL attributes |
| `fa62849f` hud: offsets for widescreen | `PDInitScreenVars` widening; `ReallyCopyBackScreen` 640 → real width and centring; `PDGetMousePosition` pillarbox offset; HUD in displays.c; menus in flicplay.c, intrface.c; pratcam.c; render rect in `ReinitialiseRenderStuff` | Port, gate on "wide" instead of "3dfx" |
| `d911a337` cockpit: widescreen/ultrawide | Cockpit image centring, 3D area behind cockpit to full width, mirror offset, cockpit HUD slots, `cockpit_pixel_width` in `tCar_spec`, 21:9 cockpit loading from `11X48X8/PIXELMAP`, InterpolateCars cockpit Y-nudge fix | Port. `Copy8BitStripImageTo16Bit` fix is 16-bit (3dfx) only but harmless; the 8-bit `CopyStripImage` path is what software uses. Skip skidmark/pedestrn/piping bits unless they turn out to be widescreen related |
| `f173897b`, `d2a181eb`, `2af73dc8`, `e31d8afb` | Countdown timer, wreck gallery grid/labels/3D cars, map background and overlays centred | Port |
| `f1c2339f` | Wreck gallery + 16-bit masked doubling for glrend | Port racesumm.c part; allsys.c part is 3dfx only — write the 8-bit equivalent (`DRPixelmapDoubledCopy` with x offset) |
| `428d63e6` | `WsScreenOffsetX()` helper | Port first, use everywhere |
| `024d53d8` | Mirror rect from `DATA/COCKPIT.TXT` (harness/cockpit.c, loading.c) | Port (needed by the widened cockpits) |
| `b7deb3a5` | 21:9 cockpit placement (`CockpitImageX`-style logic in graphics.c, side views flush to one edge) | Port code only; the art is game data (below) |
| `245218cb` | SMOKE.PIX for wide screens | Data only |

Skipped: anything GL-only (MSAA, SampleRateShading, glrend texture/backface work), and the unrelated features listed at the end (separate phase, your call).

## Settings

- `dethrace.ini` in the working folder (dethrace already reads it there first): `[Slop] Width = 3440`, `Height = 1440`. The same keys as the slop pack, so DOS Library's existing ini writer works unchanged.
- Command-line flags too, so no ini is needed: `--width=3440 --height=1440` (and `--aspect=21:9` as a shortcut).
- Nothing set, or a 4:3 (or narrower) size → exactly today's behaviour. All new code is under `DETHRACE_FIX_BUGS` and only runs when `phys_width > total_width`.
- Internal picture: height stays the game's (480 with `-hires`, 200 without), width = height × aspect rounded to a multiple of 4. 21:9 hires → 1120×480; 16:9 → 856×480; 32:9 → 1708×480. SDL scales that up to the window, so it stays sharp-edged pixel art.
- Upper limit: clamp aspect at 32:9 to keep fixed-size buffers safe; log and fall back to 4:3 if a buffer can't be made.

## Software-only work (not in the slop pack)

1. `PDInitScreenVars`: widen `phys_width` when `screen_width/height` are set, in either renderer.
2. `PDInitScreen` software branch: window created at the configured window size, but the virtual framebuffer at `phys_width × phys_height`. sdl2.c `CreateWindow_` and `Swap`: texture at render size, `RenderSetLogicalSize(render)`. Check SDL1/SDL3 drivers compile; widen SDL3 the same way, SDL1 can stay 4:3.
3. Lowres (no `-hires`): the game draws 320×200 and doubles it into the 640×480 real screen (`ReallyCopyBackScreen`, `gReal_graf_data_index != gGraf_data_index`). Fix the 640 fills and offset the 8-bit doubled copy by `ws_x`, like the slop pack did for 16-bit.
4. Audit every remaining `640`, `320`, `480`, `200` and `total_width` in `src/DETHRACE` for screen-sized drawing: fades and palette flashes, `ClearWobbles`/screen wobble, pause and options screens, loading screen, `DoMouseCursor`, chat/messages (`DoHeadups`), race summary, network screens, `DRPixelmapRectangleCopy` of full-screen backgrounds. Fix each by centring (`WsScreenOffsetX`) or filling black.
5. Smacker cutscenes (`src/smackw32`) and FLI menus: draw centred with black sides.
6. Depth-cue/sky (`depth.c` uses `camera->aspect`, should follow) and `brucetrk.c` edge culling (uses `camera->aspect`): check nothing is culled at the new outer edges.
7. Performance: 1120×480 software is ~1.75× today's pixels; fine on Apple silicon, check FPS stays at the limit.

## 21:9 cockpit art

- Comes from the slop pack release `DATA` folder: `11X48X8/PIXELMAP/CKPT*.PIX`, `COCKPIT.TXT` (mirror rects), `PIXELMAP/SMOKE.PIX`.
- The engine looks for `11X48X8` under the game's DATA folder. DOS Library already plays from its own copy of the game (`~/Games/carma`), so the new engine entry copies these files **into that copy**. Your original `carma` folder is never touched.
- If they're missing: the normal 4:3 cockpit is drawn centred, with black at the sides behind it (3D still fills the screen around it).

## Steps (each builds on its own; one commit each)

| # | Step | Size |
|---|---|---|
| 1 | `WsScreenOffsetX()`, `[Slop] Width/Height` + `--width/--height/--aspect`, `PDInitScreenVars` widening, software window/render split in sdl2.c. Picture is wide but HUD/menus left-aligned | S–M |
| 2 | Menus and full-screen images centred: flicplay.c, intrface.c (incl. mouse hit areas), `PDGetMousePosition`, `ReallyCopyBackScreen` | M |
| 3 | In-race HUD (displays.c), countdown, pratcam, map (graphics.c), render rect (`ReinitialiseRenderStuff`) | M |
| 4 | Cockpit: centring, full-width 3D behind it, mirror, cockpit HUD slots, Y-nudge fix | M |
| 5 | 21:9 cockpit loading + COCKPIT.TXT mirror rects (harness/cockpit.c, loading.c, `tCar_spec.cockpit_pixel_width`) | M |
| 6 | Wreck gallery / race summary (racesumm.c) | S |
| 7 | Lowres 320×200 path; leftover 640/320 audit; cutscenes | M |
| 8 | README section, credit, sample dethrace.ini | S |
| 9 | DOS Library: new engine "dethrace wide (software)" built from this repo (or a release from it), with the same resolution choices as the OpenGL one, writing `[Slop] Width/Height` and copying the 21:9 cockpit files into the game copy. Separate commit in `dos-library` | S–M |

## Checking it

- Every step: build with `-DDETHRACE_WERROR=ON` and run with no Width/Height to confirm 4:3 is unchanged.
- Upstream dethrace has no unit test suite in this repo, so testing is by running the game. I can launch it in a window and take screenshots of menus and a race start at 4:3, 16:9 and 21:9 (only if you OK me running the game; otherwise you do the checklist).
- Checklist for you:
  - main menu, options, car select (mouse clicks land right)
  - race start countdown, external view HUD
  - cockpit view with and without 21:9 art; looking left/right; rear mirror
  - map screen, pause, damage screen
  - wreck gallery and race summary
  - lowres (no `-hires`)
  - full-screen and windowed

## Risks

- **Fixed-size buffers** sized for 640 somewhere in software drawing: watch for crashes at 1708 wide; clamp keeps it bounded.
- **Upstream drift**: hand-porting into changed functions may miss a slop fix; compare behaviour against the slop pack's OpenGL mode as a reference.
- **Objects popping in at the screen edges**: culling uses the camera aspect, but some draw-distance/pedestrian checks might use a fixed angle. Fix if seen.
- **Mouse** coordinates in menus must subtract the offset everywhere `PDGetMousePosition` is used.

## The slop pack's other extras (separate phase, your call)

These are TRPB's additions, **not** in any dethrace release. dethrace v0.11.0 (16 Nov 2026) is what DOS Library uses today; this repo is v0.11.0 plus 51 upstream commits (mostly decompilation matching and a few fixes), so none of these are in either.

- Anti-aliasing (MSAA/SSAA) is **OpenGL only** and can't come to software mode.
- Work in software mode and could be ported later, one by one: round wheels, extended draw distance, camera judder fix, persistent skid marks, pedestrian fixes, full key remapping, achievements, "Meld" (Splat Pack + C1 in one campaign), add Max/Anna as opponent, CUE/ISO disc images, network relay.
