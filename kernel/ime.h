/* WCT-OS 2.0 input method: English / Chinese Pinyin (offline dictionary), Ctrl+Space to switch.
 * Works at the keyboard queue level so terminal, editor, browser, settings and dialogs all
 * receive UTF-8 Chinese text as ordinary bytes. */
#ifndef WCT_IME_H
#define WCT_IME_H
#include "pinyin.h"

#ifndef K_IME_TOGGLE
#define K_IME_TOGGLE 0x110
#endif
static int ime_cn;                 /* 0 = English, 1 = Chinese Pinyin */
static char ime_buf[32];           /* uncommitted pinyin letters */
static int ime_n;
static int ime_sel;
static int ime_dirty;              /* desktop asks WM to repaint candidate/indicator rects */
static int ime_inject;             /* UTF-8 bytes just committed: bypass IME filter */

static int ime_islower(int c) { return c >= 'a' && c <= 'z'; }
static int ime_strcmp_n(const char *a, const char *b, int n) {
    for (int i = 0; i < n; i++) {
        int ca = (unsigned char)a[i], cb = (unsigned char)b[i];
        if (ca != cb) return ca - cb;
        if (!ca) return 0;
        if (!cb) return 1;
    }
    return 0;
}
/* exact syllable lookup: returns pool range [lo,hi) or 0 candidates */
static int ime_lookup(const char *s, int len, int *plo, int *phi) {
    int lo = 0, hi = PY_SYL_N - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        const char *m = py_syl[mid];
        int cmp = 0;
        for (int i = 0; i < len; i++) {
            unsigned char a = (unsigned char)s[i], b = (unsigned char)m[i];
            if (a != b) { cmp = (int)a - (int)b; break; }
            if (!b) { cmp = 1; break; }
        }
        if (cmp == 0 && m[len]) cmp = -1;   /* table word longer than prefix */
        if (cmp == 0) { *plo = py_off[mid]; *phi = py_off[mid + 1]; return *phi - *plo; }
        if (cmp < 0) hi = mid - 1; else lo = mid + 1;
    }
    *plo = *phi = 0;
    return 0;
}
/* pick the first syllable from the buffer: longest prefix that is a complete pinyin syllable */
static int ime_segment(int *plo, int *phi) {
    int k = ime_n > 6 ? 6 : ime_n;
    for (; k >= 1; k--) {
        if (ime_lookup(ime_buf, k, plo, phi) > 0) return k;
    }
    *plo = *phi = 0;
    return 0;
}
static int ime_cur_cands(int *plo, int *phi, int *seg) {
    *seg = ime_segment(plo, phi);
    return *phi - *plo;
}
static void ime_clear(void) { ime_n = 0; ime_buf[0] = 0; ime_sel = 0; }
static void ime_commit_cp(int cp, int seg) {
    char u8[4]; int u = g_utf8_enc(cp, u8);
    /* push UTF-8 bytes to the keyboard queue for the application */
    ime_inject += u;
    for (int i = 0; i < u; i++) keyq_push((unsigned char)u8[i]);
    if (seg > 0) {
        int rest = ime_n - seg;
        for (int i = 0; i < rest; i++) ime_buf[i] = ime_buf[seg + i];
        ime_n = rest; ime_buf[ime_n] = 0;
        ime_sel = 0;
    } else ime_clear();
}
static void ime_commit_raw(int add_space) {
    ime_inject += ime_n + add_space;
    for (int i = 0; i < ime_n; i++) keyq_push((unsigned char)ime_buf[i]);
    if (add_space) keyq_push(' ');
    ime_clear();
}
static int ime_filter(int k) {
    if (ime_inject > 0) { ime_inject--; return k; }
    if (k == K_IME_TOGGLE) { ime_cn = !ime_cn; ime_clear(); ime_dirty = 1; return 0; }
    if (!ime_cn) return k;
    int plo, phi, seg;
    int nc = ime_cur_cands(&plo, &phi, &seg);
    /* letters accumulate as pinyin while composing */
    if ((k >= 'a' && k <= 'z') || (k >= 'A' && k <= 'Z')) {
        if (ime_n < 30) { ime_buf[ime_n++] = (char)((k >= 'A' && k <= 'Z') ? k - 'A' + 'a' : k); ime_buf[ime_n] = 0; ime_sel = 0; ime_dirty = 1; }
        return 0;
    }
    if (ime_n > 0) {
        if (k == '\b') {
            ime_n--; ime_buf[ime_n] = 0; ime_sel = 0; ime_dirty = 1; return 0;
        }
        if (k == 27) { ime_clear(); ime_dirty = 1; return 0; }
        if (k == ' ' || k == '\n' || k == '\r') {
            if (nc > 0) {
                int idx = ime_sel; if (idx < 0 || idx >= nc) idx = 0;
                ime_commit_cp(py_cps[plo + idx], seg);
                ime_dirty = 1; return 0;
            }
            if (k == ' ') { ime_commit_raw(1); ime_dirty = 1; return 0; }
            ime_commit_raw(0); ime_dirty = 1; return k;
        }
        if (k >= '1' && k <= '9' && nc > 0) {
            int idx = k - '1';
            if (idx < nc) ime_commit_cp(py_cps[plo + idx], seg);
            ime_dirty = 1; return 0;
        }
        if (k == K_LEFT || k == K_RIGHT) return 0;
        /* punctuation / arrows during composition: ignore to keep pinyin clean */
        if (k >= 32 && k < 0x100) { ime_dirty = 1; return 0; }
        return k;
    }
    return k;
}

/* ---------- screen overlay: candidate bar + language pill ---------- */
static void ime_overlay_bounds(int *x, int *y, int *w, int *h) {
    /* fixed region so the previous frame can be repainted without ghosts */
    *w = (int)fb_w;
    *h = 78;
    *x = 0;
    *y = (int)fb_h - 176;
    if (*y < 0) *y = 0;
}
static void ime_draw_overlay(void) {
    if (!fb_w || !fb_h) return;
    if (!ime_cn && ime_n == 0) {
        /* still show little EN pill so the current mode is visible */
    }
    int W = (int)fb_w, H = (int)fb_h;
    /* language indicator pill near bottom-right, above the floating dock */
    int px = W - 78, py = H - 136, pw = 58, ph = 26;
    if (px < 0 || py < 0) { px = 8; py = 8; }
    u32 pill = ime_cn ? 0x2563EBu : 0x475569u;
    g_round(px + 2, py + 2, pw, ph, 12, 0xCBD5E1);
    g_round(px, py, pw, ph, 12, pill);
    g_text_c(px + pw / 2, py + 5, ime_cn ? "中" : "EN", 0xFFFFFF);

    if (ime_n <= 0) return;
    int plo, phi, seg;
    int nc = ime_cur_cands(&plo, &phi, &seg);
    const int maxshow = 9;
    if (nc > maxshow) nc = maxshow;
    /* composition width: each ASCII letter 8px; candidates: two-char index + wide glyph */
    int bw = 24 + seg * 8 + 12;
    if (nc > 0) {
        for (int i = 0; i < nc; i++) bw += 26 + 16;   /* "1." + 16px glyph + gap */
    } else bw += 96;   /* "..." hint */
    if (bw < 220) bw = 220;
    if (bw > 620) bw = 620;
    int bx = (W - bw) / 2, by = H - 172;
    if (by < 0) by = 4;
    /* shadow + card + subtle border */
    g_round(bx + 4, by + 5, bw, 42, 12, 0xCBD5E1);
    g_round(bx, by, bw, 42, 12, 0x93C5FD);
    g_round(bx + 1, by + 1, bw - 2, 40, 11, 0xF8FAFC);
    /* composition pinyin in accent blue */
    int tx = bx + 12;
    g_text(tx, by + 13, ime_buf, 0x2563EBu);
    tx += seg * 8 + 4;
    g_fill(tx, by + 10, 1, 22, 0xBFDBFE); tx += 8;
    if (nc > 0) {
        for (int i = 0; i < nc; i++) {
            int cp = py_cps[plo + i];
            int cw = 22 + g_uwidth(cp);
            if (tx + cw > bx + bw - 8) break;
            if (i == ime_sel) g_round(tx - 2, by + 6, cw, 30, 7, 0xDBEAFE);
            char num[4]; num[0] = (char)('1' + i); num[1] = '.'; num[2] = 0;
            g_text(tx, by + 13, num, i == ime_sel ? 0x1D4ED8u : 0x64748B);
            int gx = tx + 18;
            g_chr(gx, by + 13, cp, i == ime_sel ? 0x1E3A8Au : 0x0F172Au);
            tx += cw;
        }
    } else {
        g_text(tx, by + 13, "继续输入拼音…", 0x64748B);
    }
}

#endif