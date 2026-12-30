// Font.h - fontes pré-rasterizadas com antialiasing (ver FontData.cpp,
// gerado por tools/mkfont.py a partir da Noto Sans, OFL 1.1).
//
// Codificação do texto (Gfx.cpp): as strings são UTF-8 — os literais pt-BR
// do código, os nomes dentro dos compactados (ZIP/7z/RAR/TAR gravam UTF-8)
// e os extras abaixo. Um byte solto >= 0xA0 que não forme UTF-8 válido é
// lido como Latin-1, o que cobre nomes FATX antigos gravados em ANSI
// (ex.: 0xE9 = é). Codepoints fora de U+0020..U+00FF e dos extras viram '?'.
#pragma once

struct Glyph
{
    int offset;          // em bits[]
    int x, y;            // deslocamento a partir da caneta / do topo da linha
    int w, h;            // tamanho do bitmap (linhas alinhadas a bytes)
    int advance;
};

struct Font
{
    int                  lineHeight;
    int                  ascent;
    int                  firstChar;   // 32
    int                  numChars;    // U+0020..U+00FF (224) + 3 extras = 227
    const Glyph*         glyphs;
    const unsigned char* bits;        // cobertura de 4 bits
};

// Caracteres extras presentes em todas as fontes (UTF-8, para usar em literais)
#define CH_ELLIPSIS "\xE2\x80\xA6"   // …
#define CH_DOT      "\xC2\xB7"       // ·
#define CH_ARROW    "\xE2\x86\x92"   // →
#define CH_DASH     "\xE2\x80\x94"   // —

extern const Font g_font_small;     // Noto Sans Regular 17
extern const Font g_font_small_b;   // Noto Sans SemiBold 17
extern const Font g_font_body;      // Noto Sans Regular 21
extern const Font g_font_body_b;    // Noto Sans SemiBold 21
extern const Font g_font_head;      // Noto Sans SemiBold 27
extern const Font g_font_title;     // Noto Sans Bold 32
