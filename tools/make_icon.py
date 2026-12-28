"""Draws the app icon for phones: a clock face at zero hour. Usage: python tools/make_icon.py (needs Pillow)."""
import math, os
from PIL import Image, ImageDraw

# Android lays the clock over a plain ground and cuts the icon to its own shape: only the middle two thirds always show.
K, N, SIZE = 4, 432, 0.60  # drawn four times as large, then made smaller for smooth edges; SIZE is the clock's share of the picture
S = K * N
im = Image.new('RGBA', (S, S), (20, 27, 37, 0))
d = ImageDraw.Draw(im)
c, u, gold = S / 2, S * SIZE, (214, 170, 84, 255)
def ring(r, w, col): d.ellipse([c - r, c - r, c + r, c + r], outline=col, width=int(w))
ring(u * 0.50, u * 0.038, gold)
ring(u * 0.43, u * 0.008, (128, 104, 58, 255))
for h in range(12):
    a = math.radians(h * 30)
    r0, r1, w = (u * 0.335, u * 0.418, u * 0.028) if h % 3 == 0 else (u * 0.375, u * 0.418, u * 0.013)
    d.line([(c + r0 * math.sin(a), c - r0 * math.cos(a)), (c + r1 * math.sin(a), c - r1 * math.cos(a))], fill=gold, width=int(w))
d.polygon([(c - u * 0.032, c + u * 0.06), (c + u * 0.032, c + u * 0.06), (c + u * 0.010, c - u * 0.33), (c - u * 0.010, c - u * 0.33)], fill=(226, 230, 234, 255))
d.ellipse([c - u * 0.056, c - u * 0.056, c + u * 0.056, c + u * 0.056], fill=(84, 164, 236, 255))
out = os.path.join(os.path.dirname(__file__), '..', 'android', 'res', 'mipmap-xxxhdpi', 'clock.png')
im.resize((N, N), Image.LANCZOS).save(out)
