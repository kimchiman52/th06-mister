#!/usr/bin/env python3
# mister/padtest.py STEP...: a virtual gamepad on the MiSTer (uinput) for tests without hands at the board. MiSTer's
# main program takes it like a USB pad (vendor 045e product 028e, an Xbox 360 pad: main maps it from its
# gamecontrollerdb when the core has no map of its own) and passes it to the core; Pinedra's SDL shows it to the game
# as "MiSTer gamepad". Each step is printed with the time when done (the test's oracle for the game's TH06_INPUTLOG).
# Steps:
#   a b x y lb rb back start      press 0.15 s and let go, 0.35 s pause
#   up down left right            the d-pad (hat), the same
#   lx+ lx- ly+ ly-               the left stick to one end for 0.3 s and back
#   hold:BUTTON:SECS              hold a button that long
#   wait:FILE:TEXT                wait until FILE contains TEXT (at most 120 s)
#   SECS                          wait
# It ends by itself after PAD_LIFE seconds (default 300) and on TERM, letting go of everything.
import fcntl
import os
import signal
import struct
import sys
import time

UI_SET_EVBIT, UI_SET_KEYBIT, UI_SET_ABSBIT = 0x40045564, 0x40045565, 0x40045567
UI_DEV_CREATE, UI_DEV_DESTROY = 0x5501, 0x5502
EV_SYN, EV_KEY, EV_ABS = 0, 1, 3
BTN = {"a": 0x130, "b": 0x131, "x": 0x133, "y": 0x134, "lb": 0x136, "rb": 0x137, "back": 0x13a, "start": 0x13b}
HAT = {"up": (17, -1), "down": (17, 1), "left": (16, -1), "right": (16, 1)}
STICK = {"lx+": (0, 32767), "lx-": (0, -32768), "ly+": (1, 32767), "ly-": (1, -32768)}
t0 = time.time()


def leave(*_):
    raise SystemExit(0)


# a stop (TERM) or the end of its life (PAD_LIFE seconds, default 300) takes the pad away cleanly (finally below):
# never a pad left pressing buttons after the test
signal.signal(signal.SIGTERM, leave)
signal.signal(signal.SIGALRM, leave)
signal.alarm(int(os.environ.get("PAD_LIFE", "300")))


def say(s):
    print("%7.2f %s" % (time.time() - t0, s), flush=True)


def ev(t, c, v):
    os.write(fd, struct.pack("llHHi", 0, 0, t, c, v))
    os.write(fd, struct.pack("llHHi", 0, 0, EV_SYN, 0, 0))


fd = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
fcntl.ioctl(fd, UI_SET_EVBIT, EV_KEY)
fcntl.ioctl(fd, UI_SET_EVBIT, EV_ABS)
for b in range(0x130, 0x13f):
    fcntl.ioctl(fd, UI_SET_KEYBIT, b)
for a in (0, 1, 2, 3, 4, 5, 16, 17):
    fcntl.ioctl(fd, UI_SET_ABSBIT, a)
absmax, absmin = [0] * 64, [0] * 64
for a in (0, 1, 3, 4):
    absmax[a], absmin[a] = 32767, -32768
for a in (2, 5):
    absmax[a] = 255
for a in (16, 17):
    absmax[a], absmin[a] = 1, -1
dev = struct.pack("80sHHHHi", b"Microsoft X-Box 360 pad", 3, 0x045e, 0x028e, 0x114, 0)
dev += struct.pack("64i", *absmax) + struct.pack("64i", *absmin) + struct.pack("64i", *([0] * 64)) * 2
os.write(fd, dev)
fcntl.ioctl(fd, UI_DEV_CREATE)
say("pad there")
time.sleep(3)
try:
    for s in sys.argv[1:]:
        if s in BTN:
            ev(EV_KEY, BTN[s], 1)
            time.sleep(0.15)
            ev(EV_KEY, BTN[s], 0)
            say("pressed " + s)
            time.sleep(0.35)
        elif s in HAT:
            ev(EV_ABS, HAT[s][0], HAT[s][1])
            time.sleep(0.15)
            ev(EV_ABS, HAT[s][0], 0)
            say("pressed " + s)
            time.sleep(0.35)
        elif s in STICK:
            ev(EV_ABS, STICK[s][0], STICK[s][1])
            time.sleep(0.3)
            ev(EV_ABS, STICK[s][0], 0)
            say("pushed " + s)
            time.sleep(0.35)
        elif s.startswith("hold:"):
            _, b, secs = s.split(":")
            ev(EV_KEY, BTN[b], 1)
            say("holding " + b)
            time.sleep(float(secs))
            ev(EV_KEY, BTN[b], 0)
            say("let go " + b)
        elif s.startswith("wait:"):
            _, f, text = s.split(":", 2)
            end = time.time() + 120
            while time.time() < end:
                try:
                    if text in open(f, errors="replace").read():
                        break
                except OSError:
                    pass
                time.sleep(0.2)
            say("waited for %s in %s" % (text, f))
        else:
            time.sleep(float(s))
finally:
    fcntl.ioctl(fd, UI_DEV_DESTROY)
    os.close(fd)
    say("pad gone")
