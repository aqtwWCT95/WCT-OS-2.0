/* WCT-OS true-color graphics helpers (framebuffer drawing primitives) */
#ifndef WCT_GFX_H
#define WCT_GFX_H
#include "font8x16_aa.h"
#include "zhfont.h"   /* 16x16 CJK antialiased 4-bit alpha glyphs */

#define g_rgb(r,g,b) ((((u32)(r) & 255) << 16) | (((u32)(g) & 255) << 8) | ((u32)(b) & 255))
static u32 mixc(u32 a, u32 b, int t) {
    if (t < 0) t = 0;
    if (t > 255) t = 255;
    u32 ar = (a >> 16) & 255, ag = (a >> 8) & 255, ab = a & 255;
    u32 br = (b >> 16) & 255, bg = (b >> 8) & 255, bb = b & 255;
    return g_rgb((ar * (255 - t) + br * t) / 255, (ag * (255 - t) + bg * t) / 255, (ab * (255 - t) + bb * t) / 255);
}
static int g_sqrt(int v) {
    if (v <= 0) return 0;
    int x = v, y = (x + 1) / 2;
    while (y < x) { x = y; y = (x + v / x) / 2; }
    return x;
}
static int g_iabs(int v) { return v < 0 ? -v : v; }
static void g_fill(int x, int y, int w, int h, u32 c) { fb_fill(x, y, w, h, c); }
static void g_grad_v(int x, int y, int w, int h, u32 c1, u32 c2) {
    for (int j = 0; j < h; j++) fb_fill(x, y + j, w, 1, mixc(c1, c2, h > 1 ? j * 255 / (h - 1) : 0));
}
static void g_round(int x, int y, int w, int h, int r, u32 c) {
    if (w <= 0 || h <= 0) return;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    if (r <= 0) { fb_fill(x, y, w, h, c); return; }
    for (int j = 0; j < h; j++) {
        int inset = 0, d;
        if (j < r) { d = r - j; inset = r - g_sqrt(r * r - d * d); }
        else if (j >= h - r) { d = j - (h - r) + 1; inset = r - g_sqrt(r * r - d * d); }
        fb_fill(x + inset, y + j, w - 2 * inset, 1, c);
    }
}
static void g_round_grad(int x, int y, int w, int h, int r, u32 c1, u32 c2) {
    if (w <= 0 || h <= 0) return;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    if (r <= 0) { g_grad_v(x, y, w, h, c1, c2); return; }
    for (int j = 0; j < h; j++) {
        int inset = 0, d;
        if (j < r) { d = r - j; inset = r - g_sqrt(r * r - d * d); }
        else if (j >= h - r) { d = j - (h - r) + 1; inset = r - g_sqrt(r * r - d * d); }
        fb_fill(x + inset, y + j, w - 2 * inset, 1, mixc(c1, c2, h > 1 ? j * 255 / (h - 1) : 0));
    }
}
static void g_round_outline(int x, int y, int w, int h, int r, u32 c, int th) {
    g_round(x, y, w, h, r, c);
    g_round(x + th, y + th, w - 2 * th, h - 2 * th, r > th ? r - th : 0, 0); /* overwritten by caller bg */
}
static void g_circle(int cx, int cy, int r, u32 c) {
    if (r <= 0) return;
    for (int dy = -r; dy <= r; dy++) {
        int dx = g_sqrt(r * r - dy * dy);
        fb_fill(cx - dx, cy + dy, 2 * dx + 1, 1, c);
    }
}
static void g_line(int x0, int y0, int x1, int y1, u32 c, int th) {
    int dx = g_iabs(x1 - x0), dy = g_iabs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;
    if (th < 1) th = 1;
    for (;;) {
        if (th == 1) fb_pixel(x0, y0, c);
        else fb_fill(x0 - th / 2, y0 - th / 2, th, th, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
}
/* antialiased 8x16 text */
static void g_blend_a(int x, int y, u32 fg, unsigned a) {
    if (!a) return;
    u32 bg = fb_getpx(x, y);
    fb_pixel(x, y, mixc(bg, fg, (int)a * 17));
}
static void g_char(int x, int y, u8 ch, u32 fg) {
    if (ch < 32 || ch > 126) ch = ' ';
    const u8 *g = font8x16_aa[ch - 32];
    for (int r = 0; r < 16; r++) {
        for (int c = 0; c < 8; c += 2) {
            u8 v = g[r * 4 + c / 2];
            unsigned a0 = v >> 4, a1 = v & 15;
            if (a0) g_blend_a(x + c, y + r, fg, a0);
            if (a1) g_blend_a(x + c + 1, y + r, fg, a1);
        }
    }
}
static void g_char_bg(int x, int y, u8 ch, u32 fg, u32 bg) {
    fb_fill(x, y, 8, 16, bg);
    g_char(x, y, ch, fg);
}
/* ---- UTF-8 decoding + 16x16 CJK glyphs ---- */
static int g_u8_next(const char **ps) {
    const unsigned char *s = (const unsigned char *)*ps;
    int cp;
    if (s[0] < 0x80) { cp = s[0]; *ps += 1; }
    else if ((s[0] & 0xE0) == 0xC0 && s[1]) { cp = ((s[0] & 0x1F) << 6) | (s[1] & 0x3F); *ps += 2; }
    else if ((s[0] & 0xF0) == 0xE0 && s[1] && s[2]) { cp = ((s[0] & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F); *ps += 3; }
    else if ((s[0] & 0xF8) == 0xF0 && s[1] && s[2] && s[3]) { cp = ((s[0] & 0x07) << 18) | ((s[1] & 0x3F) << 12) | ((s[2] & 0x3F) << 6) | (s[3] & 0x3F); *ps += 4; }
    else { cp = '?'; *ps += 1; }
    return cp;
}
static int g_uwidth(int cp) { return cp < 0x80 ? 8 : 16; }
static void g_wide16(int x, int y, int cp, u32 fg) {
    int idx = zh_lookup((unsigned short)cp);
    if (idx < 0) { g_char(x + 4, y, '?', fg); return; }
    const unsigned char *g = &zh_aa[idx * 128];
    for (int r = 0; r < 16; r++)
        for (int c = 0; c < 16; c += 2) {
            u8 v = g[r * 8 + c / 2];
            unsigned a0 = v >> 4, a1 = v & 15;
            if (a0) g_blend_a(x + c, y + r, fg, a0);
            if (a1) g_blend_a(x + c + 1, y + r, fg, a1);
        }
}
static void g_chr(int x, int y, int cp, u32 fg) {
    if (cp < 0x80) g_char(x, y, (u8)cp, fg);
    else g_wide16(x, y, cp, fg);
}
static void g_text(int x, int y, const char *s, u32 fg) {
    int x0 = x;
    while (*s) {
        int cp = g_u8_next(&s);
        if (cp == '\n') { x = x0; y += 16; continue; }
        g_chr(x, y, cp, fg);
        x += g_uwidth(cp);
    }
}
static void g_text_s(int x, int y, const char *s, u32 fg, u32 sh) {
    g_text(x + 1, y + 1, s, sh);
    g_text(x, y, s, fg);
}
static int g_u8_clen(unsigned char c) {
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}
/* remove one UTF-8 character from the end of a NUL-terminated editing buffer */
static void g_utf8_back(char *buf, int *n) {
    if (*n <= 0) return;
    int p = *n - 1;
    while (p > 0 && ((unsigned char)buf[p] & 0xC0) == 0x80) p--;
    *n = p;
    buf[p] = 0;
}
/* index of the start of the UTF-8 char immediately before byte position p */
static int g_utf8_prev(const char *buf, int p) {
    if (p <= 0) return 0;
    p--;
    while (p > 0 && ((unsigned char)buf[p] & 0xC0) == 0x80) p--;
    return p;
}
/* bytes of the UTF-8 char starting at p, clamped to len */
static int g_utf8_at(const char *buf, int p, int len) {
    if (p >= len) return 0;
    int k = g_u8_clen((unsigned char)buf[p]);
    if (p + k > len) k = len - p;
    return k;
}
/* encode Unicode codepoint to UTF-8; returns byte count */
static int g_utf8_enc(int cp, char *out) {
    if (cp < 0x80) { out[0] = (char)cp; return 1; }
    if (cp < 0x800) { out[0] = (char)(0xC0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 63)); return 2; }
    out[0] = (char)(0xE0 | (cp >> 12)); out[1] = (char)(0x80 | ((cp >> 6) & 63)); out[2] = (char)(0x80 | (cp & 63)); return 3;
}
static int g_len(const char *s) {
    int w = 0;
    while (*s) { int cp = g_u8_next(&s); if (cp == '\n') continue; w += g_uwidth(cp); }
    return w;
}
static void g_text_c(int cx, int y, const char *s, u32 fg) { g_text(cx - g_len(s) / 2, y, s, fg); }
static void g_text_big(int x, int y, const char *s, u32 fg, int sc) {
    if (sc < 1) sc = 1;
    while (*s) {
        int cp = g_u8_next(&s);
        if (cp == '\n') continue;
        if (cp < 0x80) {
            u8 ch = (u8)cp;
            if (ch < 32 || ch > 126) ch = ' ';
            const u8 *g = font8x16[ch - 32];
            for (int r = 0; r < 16; r++) {
                u8 bits = g[r];
                if (!bits) continue;
                for (int c = 0; c < 8; c++) if (bits & (0x80 >> c)) fb_fill(x + c * sc, y + r * sc, sc, sc, fg);
            }
            x += 8 * sc;
        } else if (sc == 1) {
            g_wide16(x, y, cp, fg);
            x += 16;
        } else {
            int idx = zh_lookup((unsigned short)cp);
            if (idx < 0) { g_text_big(x, y, "?", fg, sc); x += 8 * sc; continue; }
            const unsigned char *g = &zh_aa[idx * 128];
            if (sc == 2) {
                /* fast 2x nearest-neighbour with alpha blend */
                for (int r = 0; r < 16; r++) {
                    const u8 *row = g + r * 8;
                    for (int c = 0; c < 16; c += 2) {
                        u8 v = row[c / 2];
                        unsigned a0 = v >> 4, a1 = v & 15;
                        if (a0) {
                            g_blend_a(x + c * 2, y + r * 2, fg, a0); g_blend_a(x + c * 2 + 1, y + r * 2, fg, a0);
                            g_blend_a(x + c * 2, y + r * 2 + 1, fg, a0); g_blend_a(x + c * 2 + 1, y + r * 2 + 1, fg, a0);
                        }
                        if (a1) {
                            int xx = x + (c + 1) * 2;
                            g_blend_a(xx, y + r * 2, fg, a1); g_blend_a(xx + 1, y + r * 2, fg, a1);
                            g_blend_a(xx, y + r * 2 + 1, fg, a1); g_blend_a(xx + 1, y + r * 2 + 1, fg, a1);
                        }
                    }
                }
            } else {
                for (int r = 0; r < 16; r++)
                    for (int c = 0; c < 16; c++) {
                        u8 byte = g[r * 8 + c / 2];
                        unsigned a = (c & 1) ? (byte & 15) : (byte >> 4);
                        if (!a) continue;
                        for (int dy = 0; dy < sc; dy++)
                            for (int dx = 0; dx < sc; dx++)
                                g_blend_a(x + c * sc + dx, y + r * sc + dy, fg, a);
                    }
            }
            x += 16 * sc;
        }
    }
}

#endif