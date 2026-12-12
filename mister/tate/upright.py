# upright.py right|left in.bmp... : the window captures turned upright (as the turned monitor shows them), out = .png beside
import sys
from PIL import Image
d = sys.argv[1]
for p in sys.argv[2:]:
    im = Image.open(p).convert('RGB')
    im.rotate(-90 if d == 'right' else 90, expand=True).save(p.rsplit('.', 1)[0] + '-up.png')
