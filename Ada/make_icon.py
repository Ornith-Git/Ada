import math
import os
from PIL import Image, ImageDraw, ImageFont

OUT = os.path.dirname(os.path.abspath(__file__))
S = 256


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))


def rounded_mask(size, radius):
    m = Image.new("L", (size, size), 0)
    d = ImageDraw.Draw(m)
    d.rounded_rectangle((0, 0, size - 1, size - 1), radius=radius, fill=255)
    return m


def font_path(name):
    p = os.path.join(r"C:\Windows\Fonts", name)
    return p if os.path.exists(p) else None


def gear(draw, cx, cy, r, teeth, color, width=2):
    pts = []
    for i in range(teeth * 2):
        ang = i * math.pi / teeth
        rr = r if i % 2 == 0 else r * 0.78
        pts.append((cx + math.cos(ang) * rr, cy + math.sin(ang) * rr))
    draw.polygon(pts, outline=color, width=width)
    draw.ellipse((cx - r * 0.32, cy - r * 0.32, cx + r * 0.32, cy + r * 0.32), outline=color, width=width)


def make_base():
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    px = img.load()
    top = (43, 18, 82)
    bottom = (92, 44, 138)
    for y in range(S):
        t = y / (S - 1)
        c = lerp(top, bottom, t)
        for x in range(S):
            glow = math.hypot(x - S * 0.5, y - S * 0.35) / S
            boost = max(0.0, 0.22 - glow * 0.35)
            col = tuple(min(255, int(v + boost * 255)) for v in c)
            px[x, y] = col + (255,)

    mask = rounded_mask(S, 46)
    img.putalpha(mask)
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((4, 4, S - 5, S - 5), radius=44, outline=(212, 175, 106, 255), width=4)
    d.rounded_rectangle((10, 10, S - 11, S - 11), radius=39, outline=(168, 128, 214, 120), width=2)

    # Lace-like decorative dots inspired by Ada Lovelace
    for a in range(0, 360, 30):
        rad = math.radians(a)
        x = S / 2 + math.cos(rad) * 108
        y = S / 2 + math.sin(rad) * 108
        d.ellipse((x - 2, y - 2, x + 2, y + 2), fill=(224, 192, 128, 150))

    # Screen bezel
    d.rounded_rectangle((44, 40, 212, 166), radius=12, fill=(26, 20, 44, 255), outline=(214, 178, 108, 255), width=3)
    d.rounded_rectangle((54, 50, 202, 154), radius=6, fill=(15, 24, 52, 255))
    # Screen inner gradient
    for y in range(52, 153):
        t = (y - 52) / 100
        c = lerp((22, 38, 82), (48, 30, 92), t)
        d.line((55, y, 201, y), fill=c + (255,))

    # Analytical engine gears on screen
    gear(d, 84, 102, 22, 10, (214, 178, 108, 130), 2)
    gear(d, 176, 78, 16, 8, (214, 178, 108, 110), 2)
    gear(d, 174, 128, 12, 8, (166, 132, 220, 120), 2)

    # Golden A for Ada
    fp = font_path("georgiab.ttf") or font_path("timesbd.ttf")
    font = ImageFont.truetype(fp, 76) if fp else ImageFont.load_default()
    d.text((128, 101), "A", font=font, anchor="mm", fill=(240, 208, 140, 255))

    # Laptop base
    d.polygon([(30, 168), (226, 168), (238, 192), (18, 192)], fill=(58, 52, 82, 255), outline=(214, 178, 108, 255))
    d.polygon([(30, 168), (226, 168), (222, 174), (34, 174)], fill=(120, 108, 148, 255))
    d.rounded_rectangle((104, 176, 152, 187), radius=3, outline=(214, 178, 108, 190), width=2)
    d.line((24, 192, 232, 192), fill=(232, 200, 138, 255), width=3)
    d.rounded_rectangle((16, 194, 240, 200), radius=3, fill=(26, 20, 44, 255))
    return img


base = make_base()
base.save(os.path.join(OUT, "ada_icon.png"))

sizes = [(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)]
frames = [base.resize(sz, Image.Resampling.LANCZOS) if sz != (256, 256) else base for sz in sizes]
frames[0].save(
    os.path.join(OUT, "ada.ico"),
    format="ICO",
    sizes=sizes,
    append_images=frames[1:],
)
print("Created ada.ico and ada_icon.png")
