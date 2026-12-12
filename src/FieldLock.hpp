#pragma once

// mister: the game's frames held at a fixed place in the CRT's field with vsync off (the MBAACC port's field lock,
//   mbaacc-decomp port/mister/mister_fieldlock.h, f88cdaa76). FieldLock.cpp has the why and the how.
namespace FieldLock
{
// starts the watcher of the Pinedra core's display word (MiSTer build, TH06_SWAP=0 and TH06_FIELDLOCK not 0); harmless elsewhere
void Start();
// right after a present: the time the next frame is to take, in seconds (1/60 while there is no lock)
double NextFrameSeconds();
} // namespace FieldLock
