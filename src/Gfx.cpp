// Gfx.cpp - rasterizador por software (formas e texto com antialiasing)
#include "Gfx.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

static inline u32 Blend(u32 d, u32 s, u32 a)       // a: 0..255
{
    u32 ia = 255 - a;
    u32 rb = (((s & 0xFF00FF) * a + (d & 0xFF00FF) * ia) >> 8) & 0xFF00FF;
    u32 g  = (((s & 0x00FF00) * a + (d & 0x00FF00) * ia) >> 8) & 0x00FF00;
    u32 oa = a + ((d >> 24) * ia) / 255;      // "over" pré-multiplicado
    return (oa << 24) | rb | g;
}

static inline void Plot(Canvas& c, int x, int y, u32 color, u32 a)
{
    if (x < c.clipX0 || y < c.clipY0 || x >= c.clipX1 || y >= c.clipY1 || a == 0)
        return;
    u32* p = c.px + y * c.pitch + x;
    *p = (a >= 255) ? (color | 0xFF000000) : Blend(*p, color, a);
}

static inline float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

void Gfx_Init(Canvas& c, u32* pixels, int w, int h)
{
    c.px = pixels; c.w = w; c.h = h; c.pitch = w;
    Gfx_ResetClip(c);
}

void Gfx_SetClip(Canvas& c, int x, int y, int w, int h)
{
    c.clipX0 = x < 0 ? 0 : x;
    c.clipY0 = y < 0 ? 0 : y;
    c.clipX1 = (x + w > c.w) ? c.w : x + w;
    c.clipY1 = (y + h > c.h) ? c.h : y + h;
}

void Gfx_ResetClip(Canvas& c) { c.clipX0 = 0; c.clipY0 = 0; c.clipX1 = c.w; c.clipY1 = c.h; }

void Gfx_Clear(Canvas& c, u32 color)
{
    for (int i = 0, n = c.pitch * c.h; i < n; ++i)
        c.px[i] = color;
}

void Gfx_Fill(Canvas& c, int x, int y, int w, int h, u32 color)
{
    int x0 = x < c.clipX0 ? c.clipX0 : x, y0 = y < c.clipY0 ? c.clipY0 : y;
    int x1 = x + w > c.clipX1 ? c.clipX1 : x + w, y1 = y + h > c.clipY1 ? c.clipY1 : y + h;
    if (x0 >= x1 || y0 >= y1)
        return;
    u32 a = color >> 24;
    for (int yy = y0; yy < y1; ++yy)
    {
        u32* p = c.px + yy * c.pitch + x0;
        if (a >= 255)
            for (int xx = x0; xx < x1; ++xx) *p++ = color;
        else
            for (int xx = x0; xx < x1; ++xx, ++p) *p = Blend(*p, color, a);
    }
}

static u32 Lerp(u32 a, u32 b, int t)   // t 0..256
{
    u32 r = 0;
    for (int sh = 0; sh < 32; sh += 8)
    {
        int ca = (a >> sh) & 0xFF, cb = (b >> sh) & 0xFF;
        r |= (u32)(ca + ((cb - ca) * t >> 8)) << sh;
    }
    return r;
}

void Gfx_GradientV(Canvas& c, int x, int y, int w, int h, u32 top, u32 bottom)
{
    for (int i = 0; i < h; ++i)
        Gfx_Fill(c, x, y + i, w, 1, Lerp(top, bottom, h > 1 ? i * 256 / (h - 1) : 0));
}

void Gfx_RoundRect(Canvas& c, int x, int y, int w, int h, int r, u32 color)
{
    if (w <= 0 || h <= 0) return;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    if (r <= 0) { Gfx_Fill(c, x, y, w, h, color); return; }

    u32 ca = color >> 24;
    Gfx_Fill(c, x, y + r, w, h - 2 * r, color);               // middle band
    for (int row = 0; row < r; ++row)
    {
        float py = row + 0.5f;                                 // distance from top edge
        for (int col = 0; col < r; ++col)
        {
            float dx = r - (col + 0.5f), dy = r - py;
            float cov = Clamp01(r - sqrtf(dx * dx + dy * dy) + 0.5f);
            u32 a = (u32)(cov * ca + 0.5f);
            Plot(c, x + col,         y + row,         color, a);
            Plot(c, x + w - 1 - col, y + row,         color, a);
            Plot(c, x + col,         y + h - 1 - row, color, a);
            Plot(c, x + w - 1 - col, y + h - 1 - row, color, a);
        }
        Gfx_Fill(c, x + r, y + row,         w - 2 * r, 1, color);
        Gfx_Fill(c, x + r, y + h - 1 - row, w - 2 * r, 1, color);
    }
}

void Gfx_RoundRectOutline(Canvas& c, int x, int y, int w, int h, int r, int t, u32 color)
{
    // simple outline: thin edges plus anti-aliased corner rings
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    Gfx_Fill(c, x + r, y, w - 2 * r, t, color);
    Gfx_Fill(c, x + r, y + h - t, w - 2 * r, t, color);
    Gfx_Fill(c, x, y + r, t, h - 2 * r, color);
    Gfx_Fill(c, x + w - t, y + r, t, h - 2 * r, color);
    u32 ca = color >> 24;
    for (int row = 0; row < r; ++row)
        for (int col = 0; col < r; ++col)
        {
            float dx = r - (col + 0.5f), dy = r - (row + 0.5f);
            float d = sqrtf(dx * dx + dy * dy);
            float cov = Clamp01(r - d + 0.5f) * Clamp01(d - (r - t) + 0.5f);
            u32 a = (u32)(cov * ca + 0.5f);
            Plot(c, x + col, y + row, color, a);
            Plot(c, x + w - 1 - col, y + row, color, a);
            Plot(c, x + col, y + h - 1 - row, color, a);
            Plot(c, x + w - 1 - col, y + h - 1 - row, color, a);
        }
}

void Gfx_Circle(Canvas& c, float cx, float cy, float r, u32 color)
{
    int x0 = (int)floorf(cx - r - 1), x1 = (int)ceilf(cx + r + 1);
    int y0 = (int)floorf(cy - r - 1), y1 = (int)ceilf(cy + r + 1);
    u32 ca = color >> 24;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
        {
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            float cov = Clamp01(r - sqrtf(dx * dx + dy * dy) + 0.5f);
            if (cov > 0.0f) Plot(c, x, y, color, (u32)(cov * ca + 0.5f));
        }
}

// thick anti-aliased line segment with round caps
static void Capsule(Canvas& c, float x0, float y0, float x1, float y1, float rad, u32 color)
{
    int bx0 = (int)floorf((x0 < x1 ? x0 : x1) - rad - 1), bx1 = (int)ceilf((x0 > x1 ? x0 : x1) + rad + 1);
    int by0 = (int)floorf((y0 < y1 ? y0 : y1) - rad - 1), by1 = (int)ceilf((y0 > y1 ? y0 : y1) + rad + 1);
    float vx = x1 - x0, vy = y1 - y0, len2 = vx * vx + vy * vy;
    u32 ca = color >> 24;
    for (int y = by0; y <= by1; ++y)
        for (int x = bx0; x <= bx1; ++x)
        {
            float px = x + 0.5f - x0, py = y + 0.5f - y0;
            float t = len2 > 0 ? Clamp01((px * vx + py * vy) / len2) : 0.0f;
            float dx = px - vx * t, dy = py - vy * t;
            float cov = Clamp01(rad - sqrtf(dx * dx + dy * dy) + 0.5f);
            if (cov > 0.0f) Plot(c, x, y, color, (u32)(cov * ca + 0.5f));
        }
}

void Gfx_Triangle(Canvas& c, float x0, float y0, float x1, float y1, float x2, float y2, u32 color)
{
    float minx = x0, maxx = x0, miny = y0, maxy = y0;
    if (x1 < minx) minx = x1; if (x2 < minx) minx = x2; if (x1 > maxx) maxx = x1; if (x2 > maxx) maxx = x2;
    if (y1 < miny) miny = y1; if (y2 < miny) miny = y2; if (y1 > maxy) maxy = y1; if (y2 > maxy) maxy = y2;
    u32 ca = color >> 24;
    for (int y = (int)floorf(miny); y <= (int)ceilf(maxy); ++y)
        for (int x = (int)floorf(minx); x <= (int)ceilf(maxx); ++x)
        {
            int inside = 0;                                       // 4x4 supersampling
            for (int sy = 0; sy < 4; ++sy)
                for (int sx = 0; sx < 4; ++sx)
                {
                    float px = x + (sx + 0.5f) / 4, py = y + (sy + 0.5f) / 4;
                    float e0 = (x1 - x0) * (py - y0) - (y1 - y0) * (px - x0);
                    float e1 = (x2 - x1) * (py - y1) - (y2 - y1) * (px - x1);
                    float e2 = (x0 - x2) * (py - y2) - (y0 - y2) * (px - x2);
                    if ((e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0))
                        ++inside;
                }
            if (inside) Plot(c, x, y, color, ca * inside / 16);
        }
}

// ---------------------------------------------------------------- text
//
// Texto em UTF-8 (literais pt-BR, nomes dentro dos compactados). Byte solto
// >= 0xA0 sem formar UTF-8 válido é lido como Latin-1 (nomes FATX em ANSI).
// Ver Font.h.

static bool IsCont(unsigned char c) { return (c & 0xC0) == 0x80; }

// Decodifica um caractere de s (no máximo maxBytes); devolve os bytes usados.
static int DecodeChar(const char* s, int maxBytes, unsigned& cp)
{
    unsigned char c = (unsigned char)s[0];
    if (c < 0x80) { cp = c; return 1; }
    if (c >= 0xC2 && c <= 0xDF && maxBytes >= 2 && IsCont((unsigned char)s[1]))
    { cp = ((c & 0x1F) << 6) | (s[1] & 0x3F); return 2; }
    if (c >= 0xE0 && c <= 0xEF && maxBytes >= 3 &&
        IsCont((unsigned char)s[1]) && IsCont((unsigned char)s[2]))
    { cp = ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F); return 3; }
    if (c >= 0xF0 && c <= 0xF4 && maxBytes >= 4 &&
        IsCont((unsigned char)s[1]) && IsCont((unsigned char)s[2]) && IsCont((unsigned char)s[3]))
    { cp = ((c & 0x07) << 18) | ((s[1] & 0x3F) << 12) | ((s[2] & 0x3F) << 6) | (s[3] & 0x3F); return 4; }
    cp = c;                                     // Latin-1 solto (ou inválido)
    return 1;
}

static const Glyph* GlyphFor(const Font& f, unsigned cp)
{
    int idx;
    if (cp >= 32 && cp <= 255 && !(cp >= 127 && cp <= 159))
        idx = (int)cp - f.firstChar;
    else if (cp == 0x2026) idx = 224;           // …
    else if (cp == 0x2192) idx = 225;           // →
    else if (cp == 0x2014) idx = 226;           // —
    else                   idx = '?' - f.firstChar;
    if (idx < 0 || idx >= f.numChars)
        idx = '?' - f.firstChar;
    return &f.glyphs[idx];
}

int Gfx_TextWidthN(const Font& f, const char* s, int n)
{
    int w = 0, i = 0;
    while (i < n && s[i])
    {
        unsigned cp;
        int len = DecodeChar(s + i, n - i, cp);
        w += GlyphFor(f, cp)->advance;
        i += len;
    }
    return w;
}

int Gfx_TextWidth(const Font& f, const char* s) { return Gfx_TextWidthN(f, s, 0x7FFFFFFF); }

static int DrawTextN(Canvas& c, const Font& f, int x, int y, const char* s, int n, u32 color)
{
    u32 ca = color >> 24;
    int i = 0;
    while (i < n && s[i])
    {
        unsigned cp;
        int len = DecodeChar(s + i, n - i, cp);
        i += len;
        const Glyph* g = GlyphFor(f, cp);
        if (g->w > 0 && x + g->x < c.clipX1 && x + g->x + g->w > c.clipX0)
        {
            int stride = (g->w + 1) / 2;
            const unsigned char* bits = f.bits + g->offset;
            for (int gy = 0; gy < g->h; ++gy)
            {
                int py = y + g->y + gy;
                if (py < c.clipY0 || py >= c.clipY1) continue;
                const unsigned char* row = bits + gy * stride;
                for (int gx = 0; gx < g->w; ++gx)
                {
                    unsigned cov = (gx & 1) ? (row[gx >> 1] & 15) : (row[gx >> 1] >> 4);
                    if (cov) Plot(c, x + g->x + gx, py, color, cov * 17 * ca / 255);
                }
            }
        }
        x += g->advance;
    }
    return x;
}

int Gfx_Text(Canvas& c, const Font& f, int x, int y, const char* s, u32 color)
{
    return DrawTextN(c, f, x, y, s, 0x7FFFFFFF, color);
}

int Gfx_TextFit(Canvas& c, const Font& f, int x, int y, int maxW, const char* s, u32 color, bool fromLeft)
{
    int len = (int)strlen(s);
    if (Gfx_TextWidth(f, s) <= maxW)
        return Gfx_Text(c, f, x, y, s, color);
    int ell = Gfx_TextWidth(f, CH_ELLIPSIS);
    if (!fromLeft)
    {
        int n = len;
        while (n > 0 && Gfx_TextWidthN(f, s, n) + ell > maxW) --n;
        while (n > 0 && IsCont((unsigned char)s[n])) --n;   // não partir um UTF-8
        x = DrawTextN(c, f, x, y, s, n, color);
        return Gfx_Text(c, f, x, y, CH_ELLIPSIS, color);
    }
    int start = 0;
    while (start < len && Gfx_TextWidth(f, s + start) + ell > maxW)
    {
        unsigned cp;
        start += DecodeChar(s + start, len - start, cp);
    }
    x = Gfx_Text(c, f, x, y, CH_ELLIPSIS, color);
    return Gfx_Text(c, f, x, y, s + start, color);
}

void Gfx_TextRight(Canvas& c, const Font& f, int right, int y, const char* s, u32 color)
{
    Gfx_Text(c, f, right - Gfx_TextWidth(f, s), y, s, color);
}

void Gfx_TextCenter(Canvas& c, const Font& f, int cx, int y, const char* s, u32 color)
{
    Gfx_Text(c, f, cx - Gfx_TextWidth(f, s) / 2, y, s, color);
}

int Gfx_TextWrap(Canvas& c, const Font& f, int x, int y, int maxW, int maxLines,
                 const char* s, u32 color, int lineGap)
{
    int lines = 0;
    const char* p = s;
    while (*p && lines < maxLines)
    {
        // quantos bytes cabem nesta linha, quebrando em espaços/separadores
        int n = 0, lastBreak = -1;
        while (p[n] && p[n] != '\n')
        {
            unsigned cp;
            int len = DecodeChar(p + n, 0x7FFFFFFF, cp);
            if (Gfx_TextWidthN(f, p, n + len) > maxW) break;
            if (p[n] == ' ' || p[n] == '\\' || p[n] == '/' || p[n] == '-' || p[n] == '_')
                lastBreak = n;
            n += len;
        }
        if (p[n] && p[n] != '\n' && lastBreak >= 0)
            n = lastBreak + 1;
        if (n == 0 && *p != '\n')
        {
            unsigned cp;
            n = DecodeChar(p, 0x7FFFFFFF, cp);
        }

        bool last = (lines == maxLines - 1) && p[n] && p[n] != '\n';
        if (last)
            Gfx_TextFit(c, f, x, y, maxW, p, color);   // reticências no resto
        else
            DrawTextN(c, f, x, y, p, n, color);
        p += n;
        if (*p == '\n') ++p;
        while (*p == ' ') ++p;
        y += f.lineHeight + lineGap;
        ++lines;
        if (last) break;
    }
    return lines;
}

// ---------------------------------------------------------------- widgets


// ---------------------------------------------------------------- ícones
//
// Ícones desenhados em 4x num buffer transparente e reduzidos com média
// (supersampling): as laterais/cantos ficam suaves na TV em vez de
// serrilhados, sem mudar o desenho. Texto do ícone é desenhado depois,
// na resolução normal, para continuar nítido. Os selos de botão do
// rodapé (A/B/X/Y, LB/RB/START/BACK) usam 8x: são círculos pequenos e
// coloridos, e em 4x o Maycon ainda via serrilhado nas laterais na TV
// (2026-12-24 23:12).
static const int SS = 4, SS_BADGE = 8, SS_PAD = 2;
static u32* s_ssBuf = 0;
static int s_ssCap = 0;                       // capacidade em pixels

struct SsIcon { Canvas c; int x, y, w, h, scale; };

static bool SsBegin(SsIcon& t, Canvas& dst, int x, int y, int w, int h,
                    int scale = SS)
{
    t.x = x; t.y = y; t.w = w; t.h = h; t.scale = scale;
    int bw = (w + 2 * SS_PAD) * scale, bh = (h + 2 * SS_PAD) * scale;
    if (bw * bh > s_ssCap)
    {
        free(s_ssBuf);
        s_ssBuf = (u32*)malloc(bw * bh * 4);
        s_ssCap = s_ssBuf ? bw * bh : 0;
        if (!s_ssBuf) return false;
    }
    for (int i = 0; i < bw * bh; ++i) s_ssBuf[i] = 0;
    Gfx_Init(t.c, s_ssBuf, bw, bh);
    (void)dst;
    return true;
}

// Reduz o buffer em supersampling para um sprite pré-multiplicado
// (alfa + RGB já multiplicado pelo alfa), do tamanho (w+2*SS_PAD) x
// (h+2*SS_PAD). Pré-multiplicado pelo alfa: pixel de borda meio
// transparente contribui só com a fração coberta, sem halo/franja
// clara ao reduzir. Devolve 0 se faltar memória.
static u32* SsDownscale(const SsIcon& t)
{
    const int S = t.scale;
    int bw = (t.w + 2 * SS_PAD) * S;
    int sw = t.w + 2 * SS_PAD, sh = t.h + 2 * SS_PAD;
    u32* spr = (u32*)malloc(sw * sh * 4);
    if (!spr) return 0;
    for (int fy = 0; fy < sh; ++fy)
        for (int fx = 0; fx < sw; ++fx)
        {
            u32 sa = 0, sr = 0, sg = 0, sb = 0;
            const u32* p = s_ssBuf + fy * S * bw + fx * S;
            for (int sy = 0; sy < S; ++sy, p += bw)
                for (int sx = 0; sx < S; ++sx)
                {
                    u32 v = p[sx], va = v >> 24;
                    sa += va;
                    sr += ((v >> 16) & 0xFF) * va / 255;
                    sg += ((v >> 8) & 0xFF) * va / 255;
                    sb += (v & 0xFF) * va / 255;
                }
            spr[fy * sw + fx] = ((sa / (S * S)) << 24) |
                ((sr / (S * S)) << 16) | ((sg / (S * S)) << 8) |
                (sb / (S * S));
        }
    return spr;
}

static void SsBlit(Canvas& dst, int x, int y, int w, int h, const u32* spr)
{
    int sw = w + 2 * SS_PAD;
    for (int fy = -SS_PAD; fy < h + SS_PAD; ++fy)
        for (int fx = -SS_PAD; fx < w + SS_PAD; ++fx)
        {
            int dx = x + fx, dy = y + fy;
            if (dx < dst.clipX0 || dy < dst.clipY0 || dx >= dst.clipX1 || dy >= dst.clipY1)
                continue;
            u32 v = spr[(fy + SS_PAD) * sw + (fx + SS_PAD)];
            u32 a = v >> 24;
            if (!a) continue;
            u32* d = dst.px + dy * dst.pitch + dx;
            u32 ia = 255 - a, dv = *d;
            u32 r = ((v >> 16) & 0xFF) + ((dv >> 16) & 0xFF) * ia / 255;
            u32 g = ((v >> 8) & 0xFF) + ((dv >> 8) & 0xFF) * ia / 255;
            u32 b = (v & 0xFF) + (dv & 0xFF) * ia / 255;
            *d = 0xFF000000 | (r << 16) | (g << 8) | b;
        }
}

static void SsEnd(SsIcon& t, Canvas& dst)
{
    u32* spr = SsDownscale(t);
    if (spr)
    {
        SsBlit(dst, t.x, t.y, t.w, t.h, spr);
        free(spr);
    }
}

// Cache de sprites: ícone/selo é igual em todo quadro, mas o
// supersampling (4x/8x) era refeito a cada redesenho da tela
// inteira — custo alto no núcleo da interface, que também atende
// o teclado na tela do sistema. Renderiza uma vez, cola depois.
struct SsSprite { int kind, w, h; u32 color; u32* px; };
static SsSprite s_sprites[64];
static int s_spriteCount = 0;

enum
{
    SPR_FOLDER = 1, SPR_FILE, SPR_DRIVE, SPR_ARCHIVE,
    SPR_CHECK, SPR_CROSS, SPR_PILL, SPR_BUTTON = 16   // + letra
};

typedef void (*SsDrawFn)(Canvas& c, void* ctx);

static bool SsDrawCached(Canvas& dst, int x, int y, int w, int h,
                         int scale, int kind, u32 color,
                         SsDrawFn draw, void* ctx)
{
    for (int i = 0; i < s_spriteCount; ++i)
        if (s_sprites[i].kind == kind && s_sprites[i].w == w &&
            s_sprites[i].h == h && s_sprites[i].color == color)
        {
            SsBlit(dst, x, y, w, h, s_sprites[i].px);
            return true;
        }
    SsIcon t;
    if (!SsBegin(t, dst, x, y, w, h, scale)) return false;
    draw(t.c, ctx);
    u32* spr = SsDownscale(t);
    if (!spr) { SsEnd(t, dst); return true; }
    bool stored = false;
    if (s_spriteCount < (int)(sizeof(s_sprites) / sizeof(s_sprites[0])))
    {
        s_sprites[s_spriteCount].kind = kind;
        s_sprites[s_spriteCount].w = w;
        s_sprites[s_spriteCount].h = h;
        s_sprites[s_spriteCount].color = color;
        s_sprites[s_spriteCount].px = spr;
        ++s_spriteCount;
        stored = true;
    }
    SsBlit(dst, x, y, w, h, spr);
    if (!stored) free(spr);
    return true;
}

struct SsBadgeCtx { int r, w, h; u32 bg; };

static void DrawBadgeCircle(Canvas& c, void* vctx)
{
    const SsBadgeCtx* ctx = (const SsBadgeCtx*)vctx;
    Gfx_Circle(c, (SS_PAD + ctx->r) * SS_BADGE + 0.0f,
               (SS_PAD + ctx->r) * SS_BADGE + 0.0f,
               ctx->r * SS_BADGE + 0.0f, ctx->bg);
}

static void DrawBadgePill(Canvas& c, void* vctx)
{
    const SsBadgeCtx* ctx = (const SsBadgeCtx*)vctx;
    Gfx_RoundRect(c, SS_PAD * SS_BADGE, SS_PAD * SS_BADGE,
                  ctx->w * SS_BADGE, ctx->h * SS_BADGE,
                  7 * SS_BADGE, 0xFF3B4350);
}

int Gfx_ButtonGlyph(Canvas& c, int x, int cy, char button)
{
    u32 bg = 0xFF5DB82A, fg = 0xFFFFFFFF;                     // A
    if (button == 'B') bg = 0xFFE0433A;
    if (button == 'X') bg = 0xFF2F7FE0;
    if (button == 'Y') { bg = 0xFFF2C21B; fg = 0xFF1B1F24; }
    const int r = 13;
    SsBadgeCtx ctx = { r, 2 * r, 2 * r, bg };
    if (!SsDrawCached(c, x, cy - r, 2 * r, 2 * r, SS_BADGE,
                      SPR_BUTTON + (unsigned char)button, bg,
                      DrawBadgeCircle, &ctx))
        Gfx_Circle(c, x + r + 0.0f, (float)cy, (float)r, bg);
    char s[2] = { button, 0 };
    Gfx_TextCenter(c, g_font_small_b, x + r, cy - g_font_small_b.lineHeight / 2, s, fg);
    return x + 2 * r;
}

int Gfx_PillGlyph(Canvas& c, int x, int cy, const char* label)
{
    int tw = Gfx_TextWidth(g_font_small_b, label);
    int w = tw + 18, h = 26;
    SsBadgeCtx ctx = { 0, w, h, 0xFF3B4350 };
    if (!SsDrawCached(c, x, cy - h / 2, w, h, SS_BADGE,
                      SPR_PILL, 0xFF3B4350, DrawBadgePill, &ctx))
        Gfx_RoundRect(c, x, cy - h / 2, w, h, 7, 0xFF3B4350);
    Gfx_Text(c, g_font_small_b, x + 9, cy - g_font_small_b.lineHeight / 2, label, 0xFFF1F4F7);
    return x + w;
}

int Gfx_Hint(Canvas& c, int x, int cy, const char* button, const char* label, u32 textColor)
{
    if (button[0] && !button[1])
        x = Gfx_ButtonGlyph(c, x, cy, button[0]);
    else
        x = Gfx_PillGlyph(c, x, cy, button);
    x += 9;
    // Rótulo em SemiBold, como o selo do botão: Regular 17 borrava na TV.
    x = Gfx_Text(c, g_font_small_b, x, cy - g_font_small_b.lineHeight / 2, label, textColor);
    return x + 26;
}

// Desenho cru dos ícones: geometria calculada no tamanho final e
// multiplicada por k (supersampling), para as bordas retas continuarem
// alinhadas ao pixel e só os cantos/diagonais ganharem suavidade.
static void DrawIconFolder(Canvas& c, int x, int y, int s, int k)
{
    int r = s / 10 + 1;
    Gfx_RoundRect(c, x + (s * 6 / 100) * k, y + (s * 16 / 100) * k,
                  (s * 42 / 100) * k, (s * 24 / 100) * k, r * k, 0xFFC98E1E);
    Gfx_RoundRect(c, x + (s * 4 / 100) * k, y + (s * 26 / 100) * k,
                  (s * 92 / 100) * k, (s * 62 / 100) * k, r * k, 0xFFF2B640);
    Gfx_Fill(c, x + (s * 4 / 100 + r) * k, y + (s * 26 / 100 + 1) * k,
             (s * 92 / 100 - 2 * r) * k, (s / 28 + 1) * k, 0x40FFFFFF);
}

static void Page(Canvas& c, int x, int y, int s, int k, u32 color)
{
    int px = x + (s * 17 / 100) * k, py = y + (s * 6 / 100) * k;
    int pw = (s * 66 / 100) * k, ph = (s * 88 / 100) * k;
    int fold = (s * 22 / 100) * k;
    Gfx_RoundRect(c, px, py, pw, ph, (s / 14 + 1) * k, color);
    // folded corner
    Gfx_Triangle(c, (float)(px + pw - fold), (float)py, (float)(px + pw), (float)py,
                 (float)(px + pw), (float)(py + fold), 0xFF0E1116);
    Gfx_Triangle(c, (float)(px + pw - fold), (float)py, (float)(px + pw), (float)(py + fold),
                 (float)(px + pw - fold), (float)(py + fold), 0x60FFFFFF);
}

static void DrawIconFile(Canvas& c, int x, int y, int s, int k)
{
    Page(c, x, y, s, k, 0xFFA9B4C2);
    for (int i = 0; i < 3; ++i)
        Gfx_Fill(c, x + (s * 29 / 100) * k, y + (s * (44 + i * 14) / 100) * k,
                 (s * 42 / 100) * k, (s / 20 + 1) * k, 0x70263039);
}

static void DrawIconArchive(Canvas& c, int x, int y, int s, int k, u32 color, const char* label)
{
    Page(c, x, y, s, k, color);
    // zipper
    int zx = x + (s * 46 / 100) * k, zw = (s * 8 / 100 + 1) * k;
    for (int i = 0; i < 4; ++i)
        Gfx_Fill(c, zx + ((i & 1) ? zw : 0), y + (s * (12 + i * 7) / 100) * k,
                 zw, (s * 6 / 100 + 1) * k, 0x90FFFFFF);
    (void)label;   // rótulo desenhado pelo wrapper, na resolução normal
}

static void DrawIconDrive(Canvas& c, int x, int y, int s, int k, u32 color)
{
    Gfx_RoundRect(c, x + (s / 10) * k, y + (s * 3 / 10) * k,
                  (s * 8 / 10) * k, (s * 4 / 10) * k, (s / 10) * k, color);
    Gfx_Circle(c, x + s * 0.74f * k, y + s * 0.5f * k, s * 0.06f * k, 0xFF0E1116);
}

static void DrawIconCheck(Canvas& c, int cx, int cy, int r, int k, u32 bg)
{
    Gfx_Circle(c, (float)cx, (float)cy, (float)(r * k), bg);
    float t = r * 0.13f * k;
    Capsule(c, cx - r * 0.42f * k, cy + r * 0.02f * k, cx - r * 0.12f * k, cy + r * 0.32f * k, t, 0xFFFFFFFF);
    Capsule(c, cx - r * 0.12f * k, cy + r * 0.32f * k, cx + r * 0.45f * k, cy - r * 0.30f * k, t, 0xFFFFFFFF);
}

static void DrawIconCross(Canvas& c, int cx, int cy, int r, int k, u32 bg)
{
    Gfx_Circle(c, (float)cx, (float)cy, (float)(r * k), bg);
    float t = r * 0.13f * k, m = r * 0.36f * k;
    Capsule(c, cx - m, cy - m, cx + m, cy + m, t, 0xFFFFFFFF);
    Capsule(c, cx - m, cy + m, cx + m, cy - m, t, 0xFFFFFFFF);
}

void Gfx_ProgressBar(Canvas& c, int x, int y, int w, int h, double frac, u32 track, u32 fill)
{
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    Gfx_RoundRect(c, x, y, w, h, h / 2, track);
    int fw = (int)(w * frac + 0.5);
    if (fw > 0)
        Gfx_RoundRect(c, x, y, fw < h ? h : fw, h, h / 2, fill);
}

void Gfx_Spinner(Canvas& c, int cx, int cy, int r, unsigned timeMs, u32 color)
{
    const int dots = 10;
    int head = (int)(timeMs / 80) % dots;
    for (int i = 0; i < dots; ++i)
    {
        float ang = 6.2831853f * i / dots;
        int age = (head - i + dots) % dots;
        u32 a = (u32)(255 - age * 22);
        Gfx_Circle(c, cx + sinf(ang) * r, cy - cosf(ang) * r, r * 0.16f, (color & 0xFFFFFF) | (a << 24));
    }
}

// Wrappers: desenham o ícone em 4x, reduzem e guardam no cache de
// sprites (ver SsDrawCached); nos quadros seguintes só colam.
struct SsIconCtx { int s; u32 color; };

static void DrawFolderSs(Canvas& c, void* v)
{ DrawIconFolder(c, SS_PAD * SS, SS_PAD * SS, ((SsIconCtx*)v)->s, SS); }
static void DrawFileSs(Canvas& c, void* v)
{ DrawIconFile(c, SS_PAD * SS, SS_PAD * SS, ((SsIconCtx*)v)->s, SS); }
static void DrawDriveSs(Canvas& c, void* v)
{ SsIconCtx* ctx = (SsIconCtx*)v;
  DrawIconDrive(c, SS_PAD * SS, SS_PAD * SS, ctx->s, SS, ctx->color); }
static void DrawArchiveSs(Canvas& c, void* v)
{ SsIconCtx* ctx = (SsIconCtx*)v;
  DrawIconArchive(c, SS_PAD * SS, SS_PAD * SS, ctx->s, SS, ctx->color, 0); }
static void DrawCheckSs(Canvas& c, void* v)
{ SsIconCtx* ctx = (SsIconCtx*)v;
  DrawIconCheck(c, (SS_PAD + ctx->s) * SS, (SS_PAD + ctx->s) * SS, ctx->s, SS, ctx->color); }
static void DrawCrossSs(Canvas& c, void* v)
{ SsIconCtx* ctx = (SsIconCtx*)v;
  DrawIconCross(c, (SS_PAD + ctx->s) * SS, (SS_PAD + ctx->s) * SS, ctx->s, SS, ctx->color); }

void Gfx_IconFolder(Canvas& c, int x, int y, int s)
{
    SsIconCtx ctx = { s, 0 };
    if (!SsDrawCached(c, x, y, s, s, SS, SPR_FOLDER, 0, DrawFolderSs, &ctx))
        DrawIconFolder(c, x, y, s, 1);
}
void Gfx_IconFile(Canvas& c, int x, int y, int s)
{
    SsIconCtx ctx = { s, 0 };
    if (!SsDrawCached(c, x, y, s, s, SS, SPR_FILE, 0, DrawFileSs, &ctx))
        DrawIconFile(c, x, y, s, 1);
}
void Gfx_IconDrive(Canvas& c, int x, int y, int s, u32 color)
{
    SsIconCtx ctx = { s, color };
    if (!SsDrawCached(c, x, y, s, s, SS, SPR_DRIVE, color, DrawDriveSs, &ctx))
        DrawIconDrive(c, x, y, s, 1, color);
}
void Gfx_IconArchive(Canvas& c, int x, int y, int s, u32 color, const char* label)
{
    SsIconCtx ctx = { s, color };
    if (!SsDrawCached(c, x, y, s, s, SS, SPR_ARCHIVE, color, DrawArchiveSs, &ctx))
        DrawIconArchive(c, x, y, s, 1, color, label);
    if (label && s >= 40)
    {
        const Font& f = (s >= 60) ? g_font_body_b : g_font_small_b;
        Gfx_TextCenter(c, f, x + s / 2, y + s * 52 / 100, label, 0xFFFFFFFF);
    }
}
void Gfx_IconCheck(Canvas& c, int cx, int cy, int r, u32 bg)
{
    SsIconCtx ctx = { r, bg };
    if (!SsDrawCached(c, cx - r, cy - r, 2 * r, 2 * r, SS,
                      SPR_CHECK, bg, DrawCheckSs, &ctx))
        DrawIconCheck(c, cx, cy, r, 1, bg);
}
void Gfx_IconCross(Canvas& c, int cx, int cy, int r, u32 bg)
{
    SsIconCtx ctx = { r, bg };
    if (!SsDrawCached(c, cx - r, cy - r, 2 * r, 2 * r, SS,
                      SPR_CROSS, bg, DrawCrossSs, &ctx))
        DrawIconCross(c, cx, cy, r, 1, bg);
}
