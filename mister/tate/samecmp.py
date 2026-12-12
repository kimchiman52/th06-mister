# samecmp.py DIR_A DIR_B: each shot-N.bmp in both, pixel for pixel, outside the fps counter's corner (512-640 x 464-480:
# its digits follow the wall clock); prints same / DIFF (bbox) per frame, exit 1 on any DIFF
import sys, glob, os
from PIL import Image, ImageChops, ImageDraw
bad = 0
for pa in sorted(glob.glob(os.path.join(sys.argv[1], 'shot-*.bmp')), key=lambda p: int(p.rsplit('-', 1)[1][:-4])):
    pb = os.path.join(sys.argv[2], os.path.basename(pa))
    if not os.path.exists(pb):
        continue
    ims = []
    for p in (pa, pb):
        im = Image.open(p).convert('RGB')
        ImageDraw.Draw(im).rectangle((512, 464, 639, 479), fill=(0, 0, 0))
        ims.append(im)
    box = ImageChops.difference(*ims).getbbox() if ims[0].size == ims[1].size else 'size'
    print(os.path.basename(pa), 'same' if box is None else 'DIFF %s' % (box,))
    bad += box is not None
sys.exit(1 if bad else 0)
