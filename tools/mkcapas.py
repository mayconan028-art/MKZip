#!/usr/bin/env python3
# Capas MKZip - arte propria (PIL), tema escuro/verde do app.
from PIL import Image, ImageDraw, ImageFont
import math, os, random

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Se7enZip_Aurora")
os.makedirs(OUT, exist_ok=True)
B = "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf"
SB = "/usr/share/fonts/truetype/noto/NotoSans-SemiBold.ttf"
R = "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf"
BG = (13, 16, 21); PANEL = (22, 27, 34); ACC = (61, 220, 132); TXT = (236, 240, 244); DIM = (180, 190, 201)

def font(p, s): return ImageFont.truetype(p, s)

def bg(w, h, glow=(0.72, 0.42)):
    im = Image.new("RGB", (w, h), BG)
    d = ImageDraw.Draw(im, "RGBA")
    gx, gy = w * glow[0], h * glow[1]
    for r in range(int(max(w, h) * 0.75), 0, -18):
        a = int(26 * (1 - r / (max(w, h) * 0.75)))
        d.ellipse([gx - r, gy - r, gx + r, gy + r], fill=(61, 220, 132, a))
    rnd = random.Random(42)
    for _ in range(int(w * h / 9000)):
        x, y, s = rnd.randrange(w), rnd.randrange(h), rnd.choice([2, 3, 4, 6])
        d.rectangle([x, y, x + s, y + s], fill=(61, 220, 132, rnd.randrange(30, 110)))
    return im

def logo(d, x, y, s, radius=None):
    radius = radius or s // 4
    d.rounded_rectangle([x, y, x + s, y + s], radius, fill=ACC)
    f = font(B, int(s * 0.44))
    bb = d.textbbox((0, 0), "MK", font=f)
    d.text((x + (s - (bb[2] - bb[0])) / 2 - bb[0], y + (s - (bb[3] - bb[1])) / 2 - bb[1]),
           "MK", font=f, fill=(13, 16, 21))

def center(d, cx, y, text, f, fill=TXT):
    bb = d.textbbox((0, 0), text, font=f)
    d.text((cx - (bb[2] - bb[0]) / 2 - bb[0], y), text, font=f, fill=fill)
    return bb[3] - bb[1]

def chip(d, x, y, text, color, f):
    bb = d.textbbox((0, 0), text, font=f)
    w = bb[2] - bb[0] + 28; h = bb[3] - bb[1] + 16
    d.rounded_rectangle([x, y, x + w, y + h], h // 2, fill=color)
    d.text((x + 14 - bb[0], y + 8 - bb[1]), text, font=f, fill=(13, 16, 21))
    return w

def save(im, name):
    im.save(f"{OUT}/{name}.png")
    im.save(f"{OUT}/{name}.jpg", quality=90)
    print(name, im.size)

# icon 64x64 (desenha grande e reduz)
im = Image.new("RGB", (512, 512), BG); d = ImageDraw.Draw(im)
logo(d, 36, 36, 440, 110)
save(im.resize((64, 64), Image.LANCZOS), "icon")

# banner 420x95
im = bg(840, 190, (0.85, 0.5)); d = ImageDraw.Draw(im)
logo(d, 28, 28, 134)
d.text((190, 34), "MKZip", font=font(B, 76), fill=TXT)
d.text((193, 122), "EXTRATOR E GERENCIADOR · XBOX 360", font=font(SB, 25), fill=DIM)
save(im.resize((420, 95), Image.LANCZOS), "banner")

# background 1280x720
im = bg(1280, 720); d = ImageDraw.Draw(im)
logo(d, 690, 150, 140)
d.text((856, 172), "MKZip", font=font(B, 84), fill=TXT)
d.text((860, 272), "Feito por Maycon Antonio", font=font(SB, 30), fill=ACC)
d.text((860, 312), "Instagram: @mayc028", font=font(SB, 30), fill=DIM)
save(im, "background")

# cover 900x600
im = bg(900, 600, (0.5, 0.38)); d = ImageDraw.Draw(im)
logo(d, 330, 56, 120)
center(d, 450, 200, "MKZip", font(B, 96))
center(d, 450, 312, "Extrator e gerenciador para Xbox 360", font(SB, 30), DIM)
center(d, 450, 356, "Extrai ZIP, 7z, RAR e TAR · copia do celular pelo cabo USB", font(R, 25), DIM)
labels = [("ZIP", (66, 135, 245)), ("7Z", ACC), ("RAR", (168, 92, 247)), ("TAR", (245, 140, 40)), ("GZ", (245, 180, 40))]
f = font(B, 26); widths = []
for t, c in labels:
    bb = d.textbbox((0, 0), t, font=f); widths.append(bb[2] - bb[0] + 28)
x = (900 - (sum(widths) + 16 * 4)) / 2
for (t, c), w in zip(labels, widths):
    chip(d, x, 424, t, c, f); x += w + 16
center(d, 450, 508, "Feito por Maycon Antonio · @mayc028", font(SB, 28), ACC)
save(im, "cover")
