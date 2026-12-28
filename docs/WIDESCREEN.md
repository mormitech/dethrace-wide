# Wide picture

The game draws for a screen of 4:3. Here it can be as wide as 32:9, with more to see at the sides, nothing stretched, and still with the original's software
renderer. The way to do it comes from TRPB's [dethrace-slop-pack](https://github.com/TRPB/dethrace-slop-pack), which has it for OpenGL.

## The idea

- `gGraf_specs[].total_width` is the original's picture, 640 or 320 wide. `phys_width` is the real one. `PDInitScreenVars` (`pc-all/allsys.c`) works it
  out: the height stays 480 or 200, the width follows the shape of the window, rounded up to a multiple of 4. 21:9 is 1120 x 480, 32:9 is 1708 x 480.
- All pictures of the screen (`gBack_screen`, `gRender_screen`, the depth buffer) are made as wide as that. SDL scales the result up to the window.
- The camera's angle is measured from top to bottom, so a wider picture shows more at the sides by itself.
- What is drawn in 2D stays 4:3 and moves to the middle: `WsScreenOffsetX()` is the width of the empty strip at the left. Menus have `gWs_menu_mode`.
- Without a size, or with 4:3 or narrower, the strip is 0 and everything is as in the original.

## Drawing something new

- A 2D thing in the middle of the screen: add `WsScreenOffsetX()` to its x. One that belongs to an edge: count from `gBack_screen->width`.
- Never write 640 or 320 for "the whole screen", and do not take `total_width` for it.
- The mouse: `PDGetMousePosition` already takes the strip off.
- With a split screen the view is `gBack_screen`, see [MULTIPLAYER.md](MULTIPLAYER.md), "Split screen".

## Cockpits for wide screens

They are not part of this project, but of the slop pack. The game looks for them in `DATA/11X48X8/PIXELMAP`, and for the place of the mirror in
`COCKPIT.TXT` (`harness/cockpit.c`). Without them the original's cockpit is in the middle, with black beside it.

How to choose the size: [README](../README.md).
