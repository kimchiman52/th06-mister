# cost.py OUT...: per board run output, from the 4th 300-frame window on (frame 900+, the stage under way): frames over
# 16.7 ms, frames counted, mean work ms/frame, mean fps, the worst window's fps, mean CPU wait for the core
import re, sys
for p in sys.argv[1:]:
    w = [l for l in open(p, errors='replace') if l.startswith('th06 stats 300 frames:')]
    core = [float(m.group(1)) for m in (re.search(r'waiting for the core ([\d.]+) ms', l) for l in open(p, errors='replace')) if m]
    w = w[3:]
    if not w:
        print(p, 'no windows'); continue
    over = sum(int(re.search(r'(\d+) over 16.7', l).group(1)) for l in w)
    work = [float(re.search(r'work ([\d.]+) ms', l).group(1)) for l in w]
    fps = [float(re.search(r'frames: ([\d.]+) fps', l).group(1)) for l in w]
    c = core[3:] or [0]
    print('%-40s %5d over 16.7 of %5d frames; work %.2f ms/frame; %.2f fps mean, worst 5 s %.2f fps; core wait %.2f ms' % (
        p.rsplit('/', 1)[-1], over, 300 * len(w), sum(work) / len(work), sum(fps) / len(fps), min(fps), sum(c) / len(c)))
