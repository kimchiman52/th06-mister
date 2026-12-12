# sheet.py DIR OUT [cols]: the -up.png shots of DIR (or the .bmp when none) in frame order, small, on one sheet
import sys, glob
from PIL import Image, ImageDraw
d, out = sys.argv[1], sys.argv[2]
cols = int(sys.argv[3]) if len(sys.argv) > 3 else 6
fs = glob.glob(d + '/*-up.png') or glob.glob(d + '/*.bmp')
fs.sort(key=lambda p: int(p.split('shot-')[1].split('-')[0].split('.')[0]))
ims = [Image.open(f).convert('RGB') for f in fs]
w, h = ims[0].size
w, h = w // 2, h // 2
c = Image.new('RGB', ((w + 8) * cols, (h + 22) * ((len(ims) + cols - 1) // cols)), (30, 30, 30))
dr = ImageDraw.Draw(c)
for i, (f, im) in enumerate(zip(fs, ims)):
    x, y = (i % cols) * (w + 8), (i // cols) * (h + 22)
    c.paste(im.resize((w, h)), (x, y + 18))
    dr.text((x + 2, y + 3), f.split('shot-')[1].split('.')[0], fill=(255, 255, 255))
c.save(out)
