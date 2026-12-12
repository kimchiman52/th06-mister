#pragma once
#include "inttypes.hpp"

// Tate: the game drawn turned 90 degrees for a monitor on its side, straight into the window (no extra pass).
// TH06_TATE=right (the monitor turned clockwise) or left; anything else, or not set: the game as it always was.
// Only the fixed-function GL backend (TH06_RENDERER=ff, the MiSTer's) turns; the others ignore it.
//
// The game keeps drawing in its own 640x480 coordinates; the GL backend maps each viewport the game sets through the
// current region's map (a 90-degree turn, a scale and a move) and turns the projection to match, so everything the
// game draws in that viewport lands turned in the 480x640 portrait:
//   PLAYFIELD  while playing: the 384x448 playfield at 1.25x, 480x560 at portrait (0, 24) (the full width)
//   HUD        the HUD strips: game coordinates are portrait coordinates (1:1); the game sets a 480x640 viewport
//              (hiscore and score in the 24 lines above the playfield, the rest in the 56 below)
//   FULL       menus, title, results, ending, music room: the whole 640x480 frame at 0.75x, 480x360 in the middle
namespace Tate
{
enum Region
{
    PLAYFIELD,
    HUD,
    FULL,
};

bool On();
// at the start of each frame: PLAYFIELD while the game plays, FULL otherwise
void BeginFrame();
Region Get();
// the next viewport Set() is mapped through this region
void Set(Region region);

// the HUD while playing: an element of the 640x480 sidebar at (x, y) moved to its place in the HUD strips (portrait
// coordinates); false for the sidebar's parts tate does not show (the logo, the fps corner)
bool HudPos(f32 *x, f32 *y);

// for the GL backend: a viewport in GL conventions (y up, in the 640x480 window) mapped to the window
void MapViewport(i32 x, i32 y, i32 w, i32 h, i32 out[4]);
// the projection matrix (column-major) turned to match
void TurnProjection(const f32 in[16], f32 out[16]);
// the game's GL-convention rectangle (x, y, w, h) of the playfield read back un-turned: reads the window through
// read(x, y, w, h, buf) and writes w x h RGBA pixels, bottom row first, as glReadPixels of the untilted frame would
void ReadPixels(i32 x, i32 y, i32 w, i32 h, u8 *out, void (*read)(i32, i32, i32, i32, u8 *));
// the FULL region's frame in the window (GL conventions), for a clear that leaves the bars around it black
void FullFrameRect(i32 out[4]);
} // namespace Tate
