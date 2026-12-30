#!/usr/bin/env python3
"""Gera src/FontData.cpp (fontes pre-rasterizadas, cobertura de 4 bits).

v2: alem do ASCII, inclui todo o Latin-1 (U+00A0..U+00FF: a a a a c e e i
o o o u u e maiusculas) para a interface em pt-BR, mais tres extras
(reticencias, seta, travessao). O ponto medio e o proprio U+00B7.

Layout dos glifos (ver src/Font.h e Gfx.cpp):
  indice = codepoint - 32          para U+0020..U+00FF  (224 glifos)
  indice = 224, 225, 226           para U+2026, U+2192, U+2014
U+007F..U+009F (controles) sao glifos vazios; o Gfx os troca por '?'.

Fonte: Noto Sans (SIL Open Font License 1.1), arquivos do sistema em
/usr/share/fonts/truetype/noto/. Os tamanhos/metricas (lineHeight/ascent)
sao os mesmos da v1 (Inter), para nao mudar o layout das telas: o glifo e
deslocado verticalmente de (ascent_alvo - ascent_da_fonte).

Uso:  python3 tools/mkfont.py [caminho/FontData.cpp]
Requer: Pillow (PIL).
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

FONT_DIR = "/usr/share/fonts/truetype/noto"
# A Noto Sans não tem a seta U+2192 (sai a caixinha .notdef); ela vem da
# DejaVu Sans, alinhada pela mesma linha de base.
FALLBACK = {
    0x2192: ("dejavu", "DejaVuSans.ttf", "DejaVuSans-Bold.ttf"),
}

# nome, arquivo, tamanho px, lineHeight, ascent  (metricas da v1)
FONTS = [
    ("small",   "NotoSans-Regular.ttf",  17, 22, 17),
    ("small_b", "NotoSans-SemiBold.ttf", 17, 22, 17),
    ("body",    "NotoSans-Regular.ttf",  21, 27, 21),
    ("body_b",  "NotoSans-SemiBold.ttf", 21, 27, 21),
    ("head",    "NotoSans-SemiBold.ttf", 27, 34, 27),
    ("title",   "NotoSans-Bold.ttf",     32, 39, 31),
]

CODEPOINTS = list(range(32, 256)) + [0x2026, 0x2192, 0x2014]  # ... -> --
PAD = 16


def render(font, ch, ascent_alvo):
    """Retorna (x, y, w, h, advance, bits) de um glifo."""
    advance = int(round(font.getlength(ch)))
    if ch in (" ", "\u00a0") or ord(ch) < 0xA0 and ord(ch) >= 0x7F:
        return 0, 0, 0, 0, advance, b""
    img = Image.new("L", (128, 128), 0)
    d = ImageDraw.Draw(img)
    d.text((PAD, PAD), ch, font=font, fill=255, anchor="la")
    bbox = img.getbbox()
    if bbox is None:
        return 0, 0, 0, 0, advance, b""
    pil_ascent = font.getmetrics()[0]
    x = bbox[0] - PAD
    y = (bbox[1] - PAD) + (ascent_alvo - pil_ascent)
    crop = img.crop(bbox)
    w, h = crop.size
    px = crop.load()
    bits = bytearray()
    for row in range(h):
        for col in range(0, w, 2):
            hi = (px[col, row] * 15 + 127) // 255
            lo = (px[col + 1, row] * 15 + 127) // 255 if col + 1 < w else 0
            bits.append((hi << 4) | lo)
    return x, y, w, h, advance, bytes(bits)


def emit_font(out, name, filename, size, line_height, ascent):
    font = ImageFont.truetype(os.path.join(FONT_DIR, filename), size)
    bold = "Regular" not in filename
    glyphs = []
    bits = bytearray()
    for cp in CODEPOINTS:
        use = font
        if cp in FALLBACK:
            sub, reg, bld = FALLBACK[cp]
            use = ImageFont.truetype(
                os.path.join("/usr/share/fonts/truetype", sub, bld if bold else reg), size)
        x, y, w, h, adv, b = render(use, chr(cp), ascent)
        glyphs.append((len(bits), x, y, w, h, adv))
        bits += b
    out.append("static const unsigned char font_%s_bits[%d] = {" % (name, len(bits)))
    for i in range(0, len(bits), 24):
        out.append("  " + ",".join(str(v) for v in bits[i:i + 24]) + ",")
    out.append("};")
    out.append("static const Glyph font_%s_glyphs[%d] = {" % (name, len(glyphs)))
    for g in glyphs:
        out.append("  {%d,%d,%d,%d,%d,%d}," % g)
    out.append("};")
    out.append("const Font g_font_%s = { %d, %d, 32, %d, font_%s_glyphs, font_%s_bits };"
               % (name, line_height, ascent, len(glyphs), name, name))
    out.append("")
    return len(bits)


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    dst = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "src", "FontData.cpp")
    out = [
        "// Gerado por tools/mkfont.py a partir da Noto Sans (SIL Open Font License 1.1).",
        "// Cobertura de 4 bits, dois pixels por byte (nibble alto primeiro), linhas",
        "// alinhadas a bytes inteiros. Glifos: U+0020..U+00FF (ASCII + Latin-1, com",
        "// acentos do pt-BR) e os extras U+2026/U+2192/U+2014. Ver src/Font.h.",
        '#include "Font.h"',
        "",
    ]
    total = 0
    for name, filename, size, lh, asc in FONTS:
        total += emit_font(out, name, filename, size, lh, asc)
    with open(dst, "w") as f:
        f.write("\n".join(out))
    print("FontData.cpp: %d bytes de bitmap no total -> %s" % (total, dst))


if __name__ == "__main__":
    main()
