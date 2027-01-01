"""The emulator's screenshots, judged: is the firmware's picture really there, does it move, and does it fill the screen?"""
import sys
from PIL import Image, ImageChops

shots = [Image.open(f"smoke-{i}.png").convert("RGB") for i in (1, 2, 3)]
bad = 0
for i, im in enumerate(shots, 1):
    w, h = im.size
    body = im.crop((0, h // 8, w, h * 15 // 16)).resize((240, 480), Image.NEAREST)
    colours = body.getcolors(240 * 480)
    black = sum(n for n, c in colours if max(c) < 12) / (240 * 480)
    rows = [y for y in range(480) if body.crop((0, y, 240, y + 1)).getextrema() != ((0, 0),) * 3]
    print(f"screen {i}: {w}x{h}, {len(colours)} colours, {black:.0%} black, drawn from {min(rows, default=0)} to {max(rows, default=0)} of 480")
    if len(colours) < 12 or black > 0.9 or not rows or max(rows) < 400:
        print("  not the firmware's screen"); bad = 1
diff = ImageChops.difference(shots[0], shots[1]).convert("L").point(lambda v: 255 if v > 16 else 0).histogram()[255]
print(f"changed after the taps: {diff / (shots[0].width * shots[0].height):.0%}")
sys.exit(bad or diff == 0)
