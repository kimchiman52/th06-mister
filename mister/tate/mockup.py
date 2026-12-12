# Tate layout mockups from a real 640x480 th06 capture: pieces cut at the positions the game draws them
# (Gui::DrawGameScene, front.anm script positions dumped from Gui::impl->vms) and placed on a 480x640 portrait canvas.
import sys
from PIL import Image, ImageDraw
src = Image.open(sys.argv[1]).convert('RGB')
out = sys.argv[2]
PF = (32, 16, 416, 464)                      # playfield 384x448
ROW = {  # label at x=432, value at x=496; one 16-px row each (Gui::DrawGameScene y values)
    'hiscore': (432, 58, 624, 74), 'score': (432, 82, 624, 98),
    'player': (432, 122, 624, 138), 'bomb': (432, 146, 624, 162),
    'power': (432, 186, 624, 202), 'graze': (432, 206, 560, 222), 'point': (432, 226, 528, 242),
}
LOGO = (440, 288, 616, 464)
FPS = (512, 464, 640, 480)
tile = src.crop((0, 32, 32, 64))             # sidebar background tile (vm6, 32x32)

def canvas():
    c = Image.new('RGB', (480, 640))
    for y in range(0, 640, 32):
        for x in range(0, 480, 32):
            c.paste(tile, (x, y))
    return c

def put(c, key, x, y, scale=1.0):
    box = ROW.get(key) or {'logo': LOGO, 'fps': FPS}[key]
    p = src.crop(box)
    if scale != 1.0:
        p = p.resize((round(p.width * scale), round(p.height * scale)), Image.BILINEAR)
    c.paste(p, (x, y))

def playfield(c, x, y, scale):
    p = src.crop(PF)
    if scale != 1.0:
        p = p.resize((round(384 * scale), round(448 * scale)), Image.BILINEAR)
    c.paste(p, (x, y))

layouts = {}
# A: playfield 1:1 (crisp), the sidebar moved under it as a 176-row panel with the logo
c = canvas(); playfield(c, 48, 16, 1.0)
for k, y in [('hiscore', 474), ('score', 494), ('player', 522), ('bomb', 542), ('power', 570), ('graze', 590), ('point', 610)]:
    put(c, k, 64, y)
put(c, 'logo', 288, 464)
layouts['A'] = c
# B: playfield 1.25x (480x560, full width); score strip on top, the rest at the bottom (arcade order), no logo
c = canvas(); playfield(c, 0, 24, 1.25)
put(c, 'hiscore', 40, 4); put(c, 'score', 256, 4)
put(c, 'player', 24, 592); put(c, 'bomb', 264, 592)
put(c, 'power', 24, 614); put(c, 'graze', 264, 614); put(c, 'point', 392, 614)
layouts['B'] = c
# C: playfield 1.25x at the top, every HUD item in one 80-row panel below, a small logo
c = canvas(); playfield(c, 0, 0, 1.25)
for k, x, y in [('hiscore', 8, 566), ('score', 8, 584), ('player', 8, 604), ('bomb', 8, 620),
                ('power', 208, 566), ('graze', 208, 590), ('point', 208, 610)]:
    put(c, k, x, y)
put(c, 'logo', 404, 564, 72 / 176)
layouts['C'] = c

for k, c in layouts.items():
    c.save(f'{out}-{k}.png')
# side by side with labels, plus "today on a turned monitor" (the landscape frame seen sideways, 3:4 box)
today = canvas(); today.paste(Image.new('RGB', (480, 640)), (0, 0))
rot = src.rotate(90, expand=True)            # 480x640: what a sideways monitor shows of today's frame
today.paste(rot, (0, 0))
panel = Image.new('RGB', (4 * 500 + 20, 700), (24, 24, 24))
d = ImageDraw.Draw(panel)
for i, (name, im) in enumerate([('today, monitor turned (sideways)', today), ('A: 1:1 playfield, HUD panel below', layouts['A']),
                                 ('B: 1.25x, score top / stock bottom', layouts['B']), ('C: 1.25x, all HUD below', layouts['C'])]):
    panel.paste(im, (20 + i * 500, 44))
    d.text((20 + i * 500, 14), name, fill=(240, 240, 240))
panel.save(f'{out}-all.png')
