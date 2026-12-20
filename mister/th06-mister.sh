#!/bin/sh
# mister/th06-mister.sh: starts th06 (beside this script, with the game's files) on the Pinedra core, through
# Pinedra's SDL2 runtime and driver in lib/ beside it. NAME=value lines in env.txt beside it are read last and win.
#   PND_MSAA=0          no multisampling (the game draws 2D sprites; edges stay as the PC draws them)
#   PND_FRAMES_AHEAD=1  the driver one frame ahead, not its default (as gibletto's ports and MBAACC run)
#   PND_CPU_MHZ=1000    the ARM at 1000 MHz while the game runs (the driver sets it and puts the clock back after;
#                       when the game ends at once on a core change the driver's put-back does not run, so this script
#                       puts the clock back itself after the program, however it ended)
#   PND_SPLASH=0        no start animation, when Pinedra Collection's settings say so
#   TH06_RENDERER=ff    the fixed-function GL backend: Pinedra's GL has no shaders (the default, WebGL, crashes in
#                       its shader set-up there)
#   TH06_END_ON_TERM=1  SIGTERM ends the game at once (status 75): the driver's ask when the core went away
#   TH06_SWAP=0         the swap does not wait for the display (vsync off); the game's own timer paces 60 frames a
#                       second. TH06_SWAP=1: vsync on
# The pad: the MiSTer's pad is the game's controller ("MiSTer gamepad"): A shot, B bomb, L focus, R skip, Start pause,
# the d-pad and the left stick move (the game's own Key Config page changes the buttons). Map the pad's buttons to
# A B X Y L R Select Start once with MiSTer's "Define buttons". Keyboard: arrows, Z shot, X bomb, Shift focus, Esc
# pause, Ctrl skip.
cd "$(dirname "$0")" || exit 1
grep -qx 'splash=0' /media/fat/pinedra/settings/all.cfg 2>/dev/null && export PND_SPLASH=0
export PND_MSAA=0
export PND_FRAMES_AHEAD=1
export PND_CPU_MHZ=1000
export TH06_SWAP=0
export TH06_END_ON_TERM=1
export TH06_RENDERER=ff
export LD_LIBRARY_PATH="$PWD/lib"
export SDL_VIDEO_GL_DRIVER="$PWD/lib/libGL.so.1"
# th06-mister.cfg beside it: the settings MiSTer_TH06's OSD writes ("key = value"; a commented line counts for nothing)
#   vsync = on      TH06_SWAP=1
#   lines = 240p    PND_240P=1: 240 progressive lines on a 15 kHz display (480i otherwise)
#   analog = 15k60  PND_SCAN_HZ=59.94 for the analog output at 15 kHz, 60 Hz (an NTSC set's own rate)
#   screen = right  TH06_TATE=right: the game turned for a monitor on its side, clockwise (the OSD's Orientation cw; left: ccw
#                   turned the other way); the playfield fills the turned screen's width, the HUD in strips above and below it
#   hitbox = on     TH06_HITBOX=1: while focus is held, the player's hitbox shown as a white dot (as TH07 does; drawing
#                   only: the game and its replays run the same); the running game also reads this key again when the
#                   file changes, so the OSD's Hitbox line takes effect at once
#   language = english  read by the game itself (src/Lang.cpp), at its start and again when the file changes: the game's
#                   text from lang/<code>.txt (japanese, the default, is the game as it is)
cfg() { sed -n "s/^[[:blank:]]*$1[[:blank:]]*=[[:blank:]]*\([^[:space:]]*\).*/\1/p" th06-mister.cfg 2>/dev/null | tail -n 1; }
[ "$(cfg vsync)" = on ] && export TH06_SWAP=1
[ "$(cfg lines)" = 240p ] && export PND_240P=1
[ "$(cfg analog)" = 15k60 ] && export PND_SCAN_HZ=59.94
case "$(cfg screen)" in right | left) export TH06_TATE="$(cfg screen)" ;; esac
[ "$(cfg hitbox)" = on ] && export TH06_HITBOX=1
if [ -f env.txt ]; then
    set -a
    . ./env.txt
    set +a
fi
cf=/sys/devices/system/cpu/cpu0/cpufreq
# MiSTer's kernel has the clock driver but does not load it by itself; without it the game runs at 800 MHz
[ -d $cf ] || modprobe socfpga-cpufreq 2>/dev/null
khz=$(cat $cf/scaling_cur_freq 2>/dev/null)
# CPU0 left to the game thread while the game runs (as the MBAACC port's mbaa-mister.sh): every other process's
# threads that may run on both CPUs (MiSTer's own sync loop /etc/resync, menu daemons, proftpd, sshd, kswapd0,
# kcompactd0, ...) and every device interrupt that goes to both (USB, the SD card, SPI, the framebuffer, ...) are put on
# CPU1 before the game starts; misterzine-plex's menu_launcher.py (python3 .../misterzine-plex/menu_launcher.py, matched
# by its arguments), which reads /tmp/CORENAME 10 times a second, is paused (SIGSTOP); the kernel's memory compaction in
# the background is turned off (compaction_proactiveness and watermark_boost_factor at 0: kcompactd, woken on CPU1,
# moves the game's heap pages, and a game thread touching a page in its move waits until kcompactd has CPU1 again; in
# the MBAACC port that held its game thread 7-38 ms a frame mid-fight). What was changed is written in
# /tmp/th06-cpu.<this script's pid> and put back exactly after: a task or an interrupt only if it is still where this
# script put it, a task born meanwhile of one put there to that one's CPUs, the poller continued only if it is the same
# process, a vm setting only if still 0. The put-back is done by a watcher waiting on a lock this script and the game
# hold (fd 8): it runs however both end (the game's end, a crash, the launcher's kill, a core change, even a kill -9 of
# this script), and the next start puts back a file a run before left. The CPU clock is put back there too. Not paused,
# only moved: /etc/resync (writes must reach the card), sshd, proftpd, the network, bluetooth, udev (pads), MiSTer's
# main program, the launcher and pinedrad.sh (they read an inotify pipe: stopped, the core load they wait for is lost).
# Needs python3 (MiSTer has it); without it nothing is moved. The game's own threads are started after and keep the
# CPUs they choose (board, 2026-12-14): the game thread CPU0 at nice 0 (Pinedra's driver pins the thread that opens GL
# there), Pinedra's sound thread (SDLAudioP2) CPU0 at nice -20, a thread at nice -10 (src/FieldLock.cpp's level) and
# two more of the game's CPU0, Pinedra's driver thread CPU1 at nice -10; MiSTer_TH06, the main program, already on CPU1.
# The interrupts go to CPU1 as well: it has room (the driver thread used about 40% of it). Board, stage 1 Normal, 20 s
# at 1000 MHz (lane meleeQuiet): no repeated field in 1198 without the block, with it, or with the interrupts left.
# TH06_IRQ_CPU=0 puts them on CPU0, =both leaves them.
# "pin FILE PID..." puts every task (not PIDs' and its own) whose CPUs are all of them on CPU1, and every interrupt
# with a handler whose affinity is all CPUs on TH06_IRQ_CPU's (CPU1 by default), turns the background compaction off,
# pauses the poller, and writes what it changed into FILE; "undo FILE" puts it back.
cpus='
import os, signal, sys
ALL = (1 << os.cpu_count()) - 1
TO = 2
IRQ = {"0": 1, "1": 2}.get(os.environ.get("TH06_IRQ_CPU", "1"))   # the CPU mask the interrupts are put on; None: left
PAUSE = b"/misterzine-plex/menu_launcher.py"
VM = ("compaction_proactiveness", "watermark_boost_factor")
def mask(t):
    return sum(1 << c for c in os.sched_getaffinity(t))
def stat(t):
    f = open("/proc/%d/stat" % t).read().rsplit(")", 1)[1].split()
    return int(f[1]), int(f[6]), int(f[19])             # ppid, flags, start time
def tasks():
    for p in os.listdir("/proc"):
        if p.isdigit():
            try:
                for t in os.listdir("/proc/%s/task" % p):
                    yield int(p), int(t)
            except OSError:
                pass
def irqs():
    for q in os.listdir("/proc/irq"):
        d = "/proc/irq/" + q
        if q.isdigit() and any(os.path.isdir(d + "/" + e) for e in os.listdir(d)):
            yield q, d + "/smp_affinity"
if sys.argv[1] == "pin":
    keep = set(int(a) for a in sys.argv[3:]) | {os.getpid()}
    out = ["S %d" % stat(os.getpid())[2]]
    for p, t in tasks():
        if p in keep:
            continue
        try:
            if stat(t)[1] & 0x04000000 or mask(t) != ALL:   # PF_NO_SETAFFINITY: a bound kernel thread
                continue
            os.sched_setaffinity(t, {1})
            out.append("T %d %d %d %d" % (t, p, stat(t)[2], ALL))
        except OSError:
            pass
    for p in set(p for p, t in tasks()) - keep:     # the pollers paused, those found running
        try:
            a = open("/proc/%d/cmdline" % p, "rb").read().split(b"\0")
            st = open("/proc/%d/stat" % p).read().rsplit(")", 1)[1].split()
            if (os.path.basename(a[0]).startswith(b"python") and len(a) > 1 and a[1].endswith(PAUSE)
                    and st[0] not in "TtZX"):
                os.kill(p, signal.SIGSTOP)
                out.append("P %d %s" % (p, st[19]))
        except (OSError, IndexError):
            pass
    for q, f in (irqs() if IRQ else ()):
        try:
            a = open(f).read().strip()
            if int(a, 16) != ALL:
                continue
            with open(f, "w") as h:     # closed here: a refused write raises here
                h.write("%x" % IRQ)
            out.append("I %s %s %x" % (q, a, IRQ))
        except (OSError, ValueError):
            pass
    for k in VM:
        try:
            f = "/proc/sys/vm/" + k
            a = open(f).read().strip()
            if a != "0":
                with open(f, "w") as h:
                    h.write("0")
                out.append("V %s %s" % (k, a))
        except OSError:
            pass
    open(sys.argv[2], "w").write("\n".join(out) + "\n")
    print("th06-mister.sh: %d tasks on CPU1, %d interrupts on %s, %d pollers paused, %d compaction settings at 0 while the game runs" % (
        sum(l[0] == "T" for l in out), sum(l[0] == "I" for l in out), {1: "CPU0", 2: "CPU1"}.get(IRQ, "both CPUs (left)"),
        sum(l[0] == "P" for l in out),
        sum(l[0] == "V" for l in out)), file=sys.stderr)
else:
    since, was, irq, paused, vm = 0, {}, [], [], []
    for l in open(sys.argv[2]):
        w = l.split()
        if w[0] == "S": since = int(w[1])
        elif w[0] == "V": vm.append((w[1], w[2]))
        elif w[0] == "P": paused.append((int(w[1]), int(w[2])))
        elif w[0] == "T": was[int(w[1])] = (int(w[3]), int(w[4]))
        elif w[0] == "I": irq.append((w[1], w[2], int(w[3], 16) if len(w) > 3 else TO))
    def origin(p):                  # the CPUs the oldest ancestor of p from before the pin had, if it was put on CPU1
        for _ in range(64):
            pp, _f, st = stat(p)
            if st <= since:
                return was[p][1] if p in was and was[p][0] == st else None
            p = pp
        return None
    n = m = 0
    for p, t in tasks():
        try:
            pp, _f, st = stat(t)
            if mask(t) != TO:
                continue
            if t in was and was[t][0] == st:
                to = was[t][1]
            elif st > since:                # born meanwhile: a process of its parent, a thread of its process
                to = origin(pp if t == p else p)
            else:
                continue
            if to:
                os.sched_setaffinity(t, {c for c in range(32) if to >> c & 1})
                n += 1
        except (OSError, KeyError):
            pass
    for q, a, to in irq:
        try:
            f = "/proc/irq/%s/smp_affinity" % q
            if int(open(f).read().strip(), 16) == to:
                with open(f, "w") as h:
                    h.write(a)
                m += 1
        except (OSError, ValueError):
            pass
    k = 0
    for p, st in paused:            # the same process (its start time), still stopped
        try:
            if stat(p)[2] == st:
                os.kill(p, signal.SIGCONT)
                k += 1
        except OSError:
            pass
    v = 0
    for name, a in vm:              # put back when still ours (0)
        try:
            f = "/proc/sys/vm/" + name
            if open(f).read().strip() == "0":
                with open(f, "w") as h:
                    h.write(a)
                v += 1
        except OSError:
            pass
    print("th06-mister.sh: %d tasks and %d interrupts put back, %d pollers continued, %d compaction settings put back" % (
        n, m, k, v), file=sys.stderr)
'
undo() {
    [ -f "$1" ] && python3 -c "$cpus" undo "$1"
    rm -f "$1"
}
w=
if command -v python3 > /dev/null; then
    # a run before: its watcher puts its file back once it has ended (waited for here, up to 10 s); a file left
    # (the watcher killed too) is put back here
    for f in /tmp/th06-cpu.[0-9]*; do
        [ -f "$f" ] || continue
        timeout 10 flock "/tmp/th06-cpu-lock.${f##*.}" true
        undo "$f"
        rm -f "/tmp/th06-cpu-lock.${f##*.}"
    done
    lk=/tmp/th06-cpu-lock.$$
    st=/tmp/th06-cpu.$$
    exec 8> "$lk"
    flock 8
    python3 -c "$cpus" pin "$st" $$
    # the watcher: its lock is free once this script and the game (which keeps fd 8) have both ended
    (
        trap '' TERM INT HUP
        exec 8>&-
        flock 9
        undo "$st"
        [ -n "$khz" ] && [ "$(cat $cf/scaling_cur_freq 2>/dev/null)" != "$khz" ] && echo "$khz" > $cf/scaling_setspeed 2>/dev/null
        rm -f "$lk"
    ) 9< "$lk" < /dev/null &
    w=$!
fi
# a stop sent to this script (the launcher's) goes on to the game, and the script stays to put the clock back
./th06 "$@" < /dev/null &
p=$!
trap 'kill -TERM $p 2>/dev/null' TERM INT HUP
wait $p
rc=$?
while kill -0 $p 2>/dev/null; do
    wait $p
    rc=$?
done
if [ -n "$w" ]; then
    exec 8>&-
    while kill -0 $w 2>/dev/null; do
        wait $w
    done
else
    [ -n "$khz" ] && [ "$(cat $cf/scaling_cur_freq 2>/dev/null)" != "$khz" ] && echo "$khz" > $cf/scaling_setspeed 2>/dev/null
fi
exit $rc
