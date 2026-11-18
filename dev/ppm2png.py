import sys
from PIL import Image
imgs = [Image.open(p).convert("RGB") for p in sys.argv[2:]]
scale = 2
w = sum(i.width for i in imgs) * scale + 8 * (len(imgs) - 1)
h = max(i.height for i in imgs) * scale
out = Image.new("RGB", (w, h), (40, 40, 40))
x = 0
for i in imgs:
    out.paste(i.resize((i.width * scale, i.height * scale), Image.NEAREST), (x, 0))
    x += i.width * scale + 8
out.save(sys.argv[1])
