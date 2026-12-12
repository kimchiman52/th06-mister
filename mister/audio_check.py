#!/usr/bin/env python3
"""mister/audio_check.py RAW WAV [START_S]: checks the game's sound output against the music file it plays.

RAW is what the game sent to SDL's "disk" audio driver (SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=RAW: 44.1 kHz stereo
S16LE), WAV the bgm/*.wav being played, alone (no sound effects after START_S). The game mixes the music at 1/8
(SoundPlayer::MixAudio's divisor), so every output frame must equal the WAV's frame divided by 8, truncated, at a
position that only moves on by one each frame, except at the loop: one jump back. Reported: where the music starts in
RAW, each discontinuity (a gap: silence or a slip; a loop: a jump back; another sound mixed over the music, which
keeps its time).
Exit 0 when the music runs from its start without a gap (loops allowed), else 1."""
import sys
import wave

import numpy as np

raw = np.fromfile(sys.argv[1], dtype="<i2").reshape(-1, 2).astype(np.int64)
w = wave.open(sys.argv[2])
assert w.getparams()[:3] == (2, 2, 44100), w.getparams()
wav = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").reshape(-1, 2).astype(np.int64)
want = np.trunc(wav / 8).astype(np.int64)
start = int(float(sys.argv[3]) * 44100) if len(sys.argv) > 3 else 0
W = 1024


def keys(a):
    """a 64-bit key for each position: the 4 frames from it"""
    u = (a & 0xFFFF).astype(np.uint64)
    return (u[:-3, 0] << np.uint64(48)) | (u[1:-2, 0] << np.uint64(32)) | (u[2:-1, 1] << np.uint64(16)) | u[3:, 0]


wkeys = keys(want)
order = np.argsort(wkeys, kind="stable")
sorted_keys = wkeys[order]


def find(block):
    """positions in want where block matches exactly"""
    k = keys(block[:4])[0]
    lo, hi = np.searchsorted(sorted_keys, k), np.searchsorted(sorted_keys, k, side="right")
    return sorted(int(h) for h in order[lo:hi] if h + len(block) <= len(want) and
                  np.array_equal(want[h:h + len(block)], block))


# the music's start: the first loud frame, found in the WAV, then back while the frames before match too
loud = np.nonzero(np.abs(raw[start:, 0]) > 64)[0]
if not len(loud):
    print("no sound")
    sys.exit(1)
i = start + int(loud[0])
hits = find(raw[i:i + W])
if not hits:
    print("music not found at %.3f s" % (i / 44100))
    sys.exit(1)
pos = hits[0]
while i > start and pos > 0 and np.array_equal(raw[i - 1], want[pos - 1]):
    i -= 1
    pos -= 1
print("music from %.3f s of RAW = WAV frame %d" % (i / 44100, pos))
gaps = loops = others = 0
while i + W <= len(raw):
    if pos + W <= len(want) and np.array_equal(raw[i:i + W], want[pos:pos + W]):
        i += W
        pos += W
        continue
    # find the first frame that differs, then where the music goes on
    n = 0
    while pos + n < len(want) and np.array_equal(raw[i + n], want[pos + n]):
        n += 1
    i += n
    pos += n
    for skip in range(0, 44100 * 2):
        if i + skip + W > len(raw):
            break
        hits = find(raw[i + skip:i + skip + W])
        if hits:
            to = hits[0]            # the earliest: a quiet block matches all over a silence, from its start
            if skip == 0 and to < pos:
                loops += 1
                print("loop at %.3f s: WAV frame %d -> %d" % (i / 44100, pos, to))
            elif to - pos == skip:
                others += 1
                print("other sound over the music at %.3f s for %d frames (in time)" % (i / 44100, skip))
            else:
                gaps += 1
                print("GAP at %.3f s: %d frames of RAW match nowhere, the music goes on at WAV frame %d (%+d)" % (
                    i / 44100, skip, to, to - pos))
            i += skip
            pos = to
            break
    else:
        print("music lost at %.3f s (WAV frame %d)" % (i / 44100, pos))
        gaps += 1
        break
    if not hits:
        break                       # RAW's end
print("checked %.1f s of music: %d gaps, %d loops, %d other sounds" % ((i - start) / 44100, gaps, loops, others))
sys.exit(1 if gaps else 0)
