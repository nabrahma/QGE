"""python look.py <out.png> <scale> <image>...: pictures beside each other, larger, to look at while drawing."""
import sys
from PIL import Image
from pixels import IMAGES
out, k, names = sys.argv[1], int(sys.argv[2]), sys.argv[3:]
ps = [Image.open(IMAGES / f"{n}.png").convert("RGBA") for n in names]
w, h = max(p.width for p in ps), sum(p.height + 4 for p in ps)
im = Image.new("RGBA", (w, h), (90, 20, 90, 255))
y = 0
for p in ps:
    im.alpha_composite(p, (0, y)); y += p.height + 4
im.resize((w * k, h * k), 0).convert("RGB").save(out)
