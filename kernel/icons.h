/* WCT-OS 2.0 desktop icon renderer: rounded gradient tiles with crisp glyphs */
#ifndef WCT_ICONS_H
#define WCT_ICONS_H

#define IP(v) ((s * (v)) / 100)
#define N_ICONS 12

static const char *icon_labels[N_ICONS] = { "终端", "文件", "编辑器", "计算器", "主题", "监视器", "时钟", "系统", "设置", "游戏", "画图", "浏览器" };

/* ---- avatars: palette shared by the pixel-avatar editor and renderer ---- */
static const u32 av_pal[16] = {
    0xF8FAFC, 0x111827, 0x6B7280, 0xEF4444,
    0xF97316, 0xFACC15, 0x22C55E, 0x14B8A6,
    0x06B6D4, 0x3B82F6, 0x4F46E5, 0xA855F7,
    0xEC4899, 0x92400E, 0x84CC16, 0x1E3A8A
};
/* preset avatars (0..5 normal presets, 6 = root/admin, 7 = user-drawn 24x24 pixel art) */
static void draw_avatar_ex(int av, const unsigned char *px, int cx, int cy, int r) {
    if (r < 8) r = 8;
    if (av == AVATAR_CUSTOM) {
        g_circle(cx + r / 16 + 1, cy + r / 14 + 2, r, mixc(pal()->w1, 0x000000, 130));
        g_circle(cx, cy, r, av_pal[0]);
        int lim = r - 1;
        if (lim < 2) lim = 2;
        for (int gy = 0; gy < AVATAR_PIX; gy++)
            for (int gx = 0; gx < AVATAR_PIX; gx++) {
                int x0 = cx - r + (gx * 2 * r) / AVATAR_PIX;
                int x1 = cx - r + ((gx + 1) * 2 * r) / AVATAR_PIX;
                int y0 = cy - r + (gy * 2 * r) / AVATAR_PIX;
                int y1 = cy - r + ((gy + 1) * 2 * r) / AVATAR_PIX;
                int ax = x0 - cx; if (-ax > ax) ax = -ax;
                int bx = x1 - cx; if (bx > ax) ax = bx; if (-bx > ax) ax = -bx;
                int ay = y0 - cy; if (-ay > ay) ay = -ay;
                int by = y1 - cy; if (by > ay) ay = by; if (-by > ay) ay = -by;
                if (ax * ax + ay * ay > lim * lim) continue;
                unsigned char ci = px ? (unsigned char)(px[gy * AVATAR_PIX + gx] & 15) : 0;
                if (x1 > x0 && y1 > y0) g_fill(x0, y0, x1 - x0, y1 - y0, av_pal[ci]);
            }
        return;
    }
    if (av < 0 || av > AVATAR_ROOT) av = 0;
    static const u32 bgs[7] = {
        0x3B82F6, 0xF59E0B, 0x8B5CF6, 0x22C55E, 0xF472B6, 0xFBBF24, 0xCA8A04
    };
    u32 bg = bgs[av];
    g_circle(cx + r / 16 + 1, cy + r / 14 + 2, r, mixc(pal()->w1, 0x000000, 130));
    g_circle(cx, cy, r, bg);
    g_circle(cx, cy, r - 1, bg);
    int e = r * 7 / 100; if (e < 1) e = 1;
    if (av == 0) {                      /* 蓝色短发人像 */
        g_circle(cx, cy - r * 8 / 100, r * 58 / 100, 0x1E3A8A);
        g_circle(cx, cy + r * 10 / 100, r * 50 / 100, 0xFDE7D2);
        g_circle(cx - r * 19 / 100, cy + r * 4 / 100, e, 0x1F2937);
        g_circle(cx + r * 19 / 100, cy + r * 4 / 100, e, 0x1F2937);
        g_line(cx - r * 13 / 100, cy + r * 23 / 100, cx, cy + r * 30 / 100, 0xB45309, e);
        g_line(cx, cy + r * 30 / 100, cx + r * 13 / 100, cy + r * 23 / 100, 0xB45309, e);
    } else if (av == 1) {               /* 橘猫 */
        g_round(cx - r * 48 / 100, cy - r * 55 / 100, r * 24 / 100, r * 34 / 100, r / 8, 0xFFF3D6);
        g_round(cx + r * 24 / 100, cy - r * 55 / 100, r * 24 / 100, r * 34 / 100, r / 8, 0xFFF3D6);
        g_circle(cx, cy + r * 6 / 100, r * 52 / 100, 0xFFF3D6);
        g_circle(cx - r * 19 / 100, cy, e, 0x3F2A14);
        g_circle(cx + r * 19 / 100, cy, e, 0x3F2A14);
        g_circle(cx, cy + r * 12 / 100, e, 0xEC4899);
        g_line(cx - r * 24 / 100, cy + r * 17 / 100, cx - r * 46 / 100, cy + r * 13 / 100, 0x92400E, 1);
        g_line(cx - r * 24 / 100, cy + r * 22 / 100, cx - r * 46 / 100, cy + r * 26 / 100, 0x92400E, 1);
        g_line(cx + r * 24 / 100, cy + r * 17 / 100, cx + r * 46 / 100, cy + r * 13 / 100, 0x92400E, 1);
        g_line(cx + r * 24 / 100, cy + r * 22 / 100, cx + r * 46 / 100, cy + r * 26 / 100, 0x92400E, 1);
    } else if (av == 2) {               /* 机器人 */
        g_line(cx, cy - r * 54 / 100, cx, cy - r * 72 / 100, 0xEDE9FE, 2);
        g_circle(cx, cy - r * 76 / 100, r * 8 / 100 > 2 ? r * 8 / 100 : 2, 0xEC4899);
        g_round(cx - r * 52 / 100, cy - r * 40 / 100, r * 104 / 100, r * 86 / 100, r / 5, 0xE5E7EB);
        g_round(cx - r * 39 / 100, cy - r * 17 / 100, r * 23 / 100, r * 20 / 100, r / 10, 0x2563EB);
        g_round(cx + r * 16 / 100, cy - r * 17 / 100, r * 23 / 100, r * 20 / 100, r / 10, 0x2563EB);
        g_round(cx - r * 24 / 100, cy + r * 18 / 100, r * 48 / 100, r * 10 / 100, r / 20, 0x4B5563);
    } else if (av == 3) {               /* 青蛙 */
        g_circle(cx - r * 28 / 100, cy - r * 40 / 100, r * 21 / 100, 0x86EFAC);
        g_circle(cx + r * 28 / 100, cy - r * 40 / 100, r * 21 / 100, 0x86EFAC);
        g_circle(cx - r * 28 / 100, cy - r * 42 / 100, r * 10 / 100 > 1 ? r * 10 / 100 : 1, 0xFFFFFF);
        g_circle(cx + r * 28 / 100, cy - r * 42 / 100, r * 10 / 100 > 1 ? r * 10 / 100 : 1, 0xFFFFFF);
        g_circle(cx - r * 28 / 100, cy - r * 42 / 100, e, 0x14532D);
        g_circle(cx + r * 28 / 100, cy - r * 42 / 100, e, 0x14532D);
        g_circle(cx, cy + r * 10 / 100, r * 52 / 100, 0xBEF264);
        g_circle(cx - r * 20 / 100, cy + r * 2 / 100, e, 0x14532D);
        g_circle(cx + r * 20 / 100, cy + r * 2 / 100, e, 0x14532D);
        g_line(cx - r * 24 / 100, cy + r * 24 / 100, cx, cy + r * 32 / 100, 0x14532D, e);
        g_line(cx, cy + r * 32 / 100, cx + r * 24 / 100, cy + r * 24 / 100, 0x14532D, e);
    } else if (av == 4) {               /* 兔子 */
        g_round(cx - r * 34 / 100, cy - r * 88 / 100, r * 22 / 100, r * 56 / 100, r / 3, 0xFFE4E6);
        g_round(cx + r * 12 / 100, cy - r * 88 / 100, r * 22 / 100, r * 56 / 100, r / 3, 0xFFE4E6);
        g_round(cx - r * 29 / 100, cy - r * 80 / 100, r * 12 / 100, r * 36 / 100, r / 4, 0xFDA4AF);
        g_round(cx + r * 17 / 100, cy - r * 80 / 100, r * 12 / 100, r * 36 / 100, r / 4, 0xFDA4AF);
        g_circle(cx, cy + r * 14 / 100, r * 48 / 100, 0xFFE4E6);
        g_circle(cx - r * 18 / 100, cy + r * 8 / 100, e, 0x831843);
        g_circle(cx + r * 18 / 100, cy + r * 8 / 100, e, 0x831843);
        g_circle(cx, cy + r * 20 / 100, e, 0xEC4899);
    } else if (av == 5) {               /* 小鸡 */
        g_line(cx - r * 10 / 100, cy - r * 50 / 100, cx - r * 16 / 100, cy - r * 67 / 100, 0xF59E0B, 2);
        g_line(cx, cy - r * 52 / 100, cx, cy - r * 70 / 100, 0xF59E0B, 2);
        g_line(cx + r * 10 / 100, cy - r * 50 / 100, cx + r * 16 / 100, cy - r * 67 / 100, 0xF59E0B, 2);
        g_circle(cx, cy + r * 6 / 100, r * 54 / 100, 0xFEF08A);
        g_circle(cx - r * 19 / 100, cy - r * 4 / 100, e, 0x422006);
        g_circle(cx + r * 19 / 100, cy - r * 4 / 100, e, 0x422006);
        g_round(cx - r * 12 / 100, cy + r * 10 / 100, r * 24 / 100, r * 14 / 100, r / 8, 0xF97316);
        g_line(cx - r * 12 / 100, cy + r * 17 / 100, cx + r * 12 / 100, cy + r * 17 / 100, 0xC2410C, 1);
    } else {                            /* root 管理员：金色徽章 + R */
        g_circle(cx, cy, r * 76 / 100, 0xFEF3C7);
        g_circle(cx, cy, r * 64 / 100, 0x92400E);
        int fs = r / 10;
        if (fs < 1) fs = 1;
        if (fs > 4) fs = 4;
        const u8 *g = font8x16['R' - 32];
        int gw = 8 * fs;
        int gx = cx - gw / 2, gy = cy - 8 * fs;
        for (int rr = 0; rr < 16; rr++) {
            u8 bits = g[rr];
            if (!bits) continue;
            for (int cc = 0; cc < 8; cc++) if (bits & (0x80 >> cc)) g_fill(gx + cc * fs, gy + rr * fs, fs, fs, 0xFFFFFF);
        }
    }
}
static void draw_avatar(int av, int cx, int cy, int r) { draw_avatar_ex(av, 0, cx, cy, r); }
static void draw_user_avatar(int idx, int cx, int cy, int r) {
    if (idx < 0 || idx >= user_n) { draw_avatar(0, cx, cy, r); return; }
    if (accounts[idx].avatar == AVATAR_CUSTOM)
        draw_avatar_ex(AVATAR_CUSTOM, accounts[idx].avatar_px, cx, cy, r);
    else draw_avatar(accounts[idx].avatar, cx, cy, r);
}

static void ico_tile(int x, int y, int s, u32 c1, u32 c2) {
    const Pal *p = pal();
    int rr = (s * 23) / 100; if (rr < 5) rr = 5;
    int sx = (s * 4) / 100; if (sx < 1) sx = 1;
    int sy = (s * 7) / 100; if (sy < 2) sy = 2;
    g_round(x + sx, y + sy, s, s, rr, mixc(p->w2, 0x000000, 180));
    g_round_grad(x, y, s, s, rr, c1, c2);
    int hi = (s * 9) / 100; if (hi < 2) hi = 2;
    int hh = (s * 5) / 100; if (hh < 1) hh = 1;
    g_round(x + hi, y + (s * 4) / 100, s - 2 * hi, hh, 2, mixc(c1, 0xFFFFFF, 150));
}
static void ico_terminal(int x, int y, int s) {
    ico_tile(x, y, s, g_rgb(44,58,94), g_rgb(15,20,34));
    g_circle(x + IP(18), y + IP(20), 3, g_rgb(255,95,86));
    g_circle(x + IP(30), y + IP(20), 3, g_rgb(255,189,46));
    g_circle(x + IP(42), y + IP(20), 3, g_rgb(39,201,63));
    g_line(x + IP(22), y + IP(42), x + IP(40), y + IP(56), g_rgb(57,255,136), 5);
    g_line(x + IP(40), y + IP(56), x + IP(22), y + IP(70), g_rgb(57,255,136), 5);
    g_round(x + IP(50), y + IP(70), IP(18), IP(8), 2, g_rgb(240,246,255));
}
static void ico_files(int x, int y, int s) {
    ico_tile(x, y, s, g_rgb(255,208,92), g_rgb(240,140,10));
    g_round(x + IP(20), y + IP(26), IP(22), IP(12), 3, g_rgb(255,255,255));
    g_round(x + IP(20), y + IP(34), IP(60), IP(34), 5, g_rgb(255,255,255));
    g_fill(x + IP(27), y + IP(46), IP(28), 2, g_rgb(245,170,40));
    g_fill(x + IP(27), y + IP(53), IP(40), 2, g_rgb(245,170,40));
}
static void ico_editor(int x, int y, int s) {
    ico_tile(x, y, s, g_rgb(104,164,255), g_rgb(37,99,235));
    g_round(x + IP(25), y + IP(16), IP(42), IP(60), 4, g_rgb(255,255,255));
    g_fill(x + IP(31), y + IP(28), IP(30), 2, g_rgb(150,175,220));
    g_fill(x + IP(31), y + IP(38), IP(30), 2, g_rgb(150,175,220));
    g_fill(x + IP(31), y + IP(48), IP(20), 2, g_rgb(150,175,220));
    g_line(x + IP(62), y + IP(72), x + IP(84), y + IP(50), g_rgb(255,196,60), 6);
    g_line(x + IP(60), y + IP(74), x + IP(64), y + IP(69), g_rgb(40,40,60), 4);
}
static void ico_calc(int x, int y, int s) {
    ico_tile(x, y, s, g_rgb(45,212,191), g_rgb(8,145,178));
    g_round(x + IP(21), y + IP(14), IP(58), IP(72), 7, g_rgb(15,42,51));
    g_round(x + IP(27), y + IP(20), IP(46), IP(15), 3, g_rgb(209,250,241));
    for (int r = 0; r < 2; r++) for (int c = 0; c < 3; c++)
        g_round(x + IP(29 + c * 15), y + IP(45 + r * 15), IP(11), IP(10), 3,
                (r == 1 && c == 2) ? g_rgb(255,170,60) : g_rgb(236,254,255));
}
static void ico_themes(int x, int y, int s) {
    const Pal *p = pal();
    ico_tile(x, y, s, g_rgb(244,114,182), g_rgb(147,51,234));
    g_circle(x + IP(50), y + IP(52), IP(27), g_rgb(255,255,255));
    g_circle(x + IP(34), y + IP(36), 4, g_rgb(239,68,68));
    g_circle(x + IP(50), y + IP(30), 4, g_rgb(250,204,21));
    g_circle(x + IP(66), y + IP(38), 4, g_rgb(34,197,94));
    g_circle(x + IP(68), y + IP(56), 4, g_rgb(59,130,246));
    g_circle(x + IP(50), y + IP(56), IP(12), p->accent);
}
static void ico_monitor(int x, int y, int s) {
    ico_tile(x, y, s, g_rgb(99,102,241), g_rgb(49,46,129));
    int base = y + IP(74);
    g_fill(x + IP(20), base, IP(60), 3, g_rgb(199,210,254));
    static const int hts[4] = { 16, 34, 24, 44 };
    static const u32 cols[4] = { 0x67E8F9, 0xA5B4FC, 0x6EE7B7, 0xFDE68A };
    for (int i = 0; i < 4; i++) {
        int bw = IP(10), gap = IP(4);
        u32 c = cols[i];
        g_round(x + IP(22) + i * (bw + gap), base - IP(hts[i]), bw, IP(hts[i]), 2, c);
    }
}
static void ico_clock(int x, int y, int s) {
    static const int tx[12] = { 0, 50, 87, 100, 87, 50, 0, -50, -87, -100, -87, -50 };
    static const int ty[12] = { -100, -87, -50, 0, 50, 87, 100, 87, 50, 0, -50, -87 };
    ico_tile(x, y, s, g_rgb(56,189,248), g_rgb(3,105,161));
    int cx = x + IP(50), cy = y + IP(50), r = IP(31);
    g_circle(cx, cy, r, g_rgb(255,255,255));
    g_circle(cx, cy, r - 5, g_rgb(241,248,255));
    for (int i = 0; i < 12; i++)
        g_circle(cx + tx[i] * (r - 4) / 100, cy + ty[i] * (r - 4) / 100, 1, g_rgb(80,110,160));
    int Y, M, D, h, mi, sec; cmos_now(&Y, &M, &D, &h, &mi, &sec);
    int m = mi, a = m / 5, f = m % 5, b = (a + 1) % 12;
    int mx = tx[a] + (tx[b] - tx[a]) * f / 5, my = ty[a] + (ty[b] - ty[a]) * f / 5;
    int hm = (h % 12) * 60 + mi, ha = hm / 60, hf = hm % 60, hb = (ha + 1) % 12;
    int hx = tx[ha % 12] + (tx[hb] - tx[ha % 12]) * hf / 60;
    int hy = ty[ha % 12] + (ty[hb] - ty[ha % 12]) * hf / 60;
    g_line(cx, cy, cx + hx * (r - 14) / 100, cy + hy * (r - 14) / 100, g_rgb(30,50,90), 3);
    g_line(cx, cy, cx + mx * (r - 8) / 100, cy + my * (r - 8) / 100, g_rgb(30,50,90), 2);
    g_circle(cx, cy, 3, g_rgb(239,68,68));
}
static void ico_system(int x, int y, int s) {
    ico_tile(x, y, s, g_rgb(148,163,184), g_rgb(51,65,85));
    int cx = x + IP(50), cy = y + IP(50), r = IP(29);
    g_circle(cx, cy, r, g_rgb(255,255,255));
    g_circle(cx, cy, r - 5, g_rgb(71,85,105));
    g_circle(cx, y + IP(37), 4, g_rgb(255,255,255));
    g_round(cx - 4, y + IP(45), 8, IP(22), 3, g_rgb(255,255,255));
}

/* Desktop folder / file icons (drawn without the app tile so they look like real files) */
static void draw_fs_icon(int is_dir, int x, int y, int s) {
    const Pal *p = pal();
    if (is_dir) {
        int sh = mixc(p->w1, 0x000000, 170);
        int rd = (s * 18) / 100; if (rd < 2) rd = 2;
        g_round(x + IP(7), y + IP(14), s - IP(11), s - IP(18), rd, sh);
        g_round(x + IP(7), y + IP(21), IP(40), IP(18), IP(9), g_rgb(230, 160, 30));
        g_round_grad(x + IP(7), y + IP(32), s - IP(14), s - IP(39), IP(16), g_rgb(255, 214, 102), g_rgb(240, 150, 20));
        g_round(x + IP(14), y + IP(39), s - IP(28), IP(7), IP(4), g_rgb(255, 246, 200));
        int lw = (s * 5) / 100; if (lw < 2) lw = 2;
        g_fill(x + IP(25), y + IP(71), s - IP(50), lw, g_rgb(255, 240, 196));
        g_fill(x + IP(25), y + IP(82), s - IP(64), lw, g_rgb(255, 240, 196));
    } else {
        int sh = mixc(p->w1, 0x000000, 170);
        int rd = (s * 12) / 100; if (rd < 2) rd = 2;
        int lw = (s * 5) / 100; if (lw < 2) lw = 2;
        g_round(x + IP(21), y + IP(16), s - IP(39), s - IP(21), rd, sh);
        g_round(x + IP(14), y + IP(11), s - IP(39), s - IP(21), rd, g_rgb(248, 250, 252));
        /* folded corner */
        g_round(x + s - IP(43), y + IP(11), IP(25), IP(25), IP(7), g_rgb(203, 213, 225));
        g_fill(x + IP(25), y + IP(36), s - IP(57), lw, g_rgb(148, 163, 184));
        g_fill(x + IP(25), y + IP(48), s - IP(57), lw, g_rgb(148, 163, 184));
        g_fill(x + IP(25), y + IP(61), s - IP(68), lw, g_rgb(148, 163, 184));
        g_round(x + IP(18), y + s - IP(25), s - IP(47), IP(14), IP(5), g_rgb(59, 130, 246));
    }
}

static void ico_settings(int x, int y, int s) {
    /* modern rounded gear tile */
    ico_tile(x, y, s, g_rgb(125, 211, 252), g_rgb(37, 99, 235));
    int cx = x + IP(50), cy = y + IP(50);
    int gs = (s * 18) / 100; if (gs < 5) gs = 5;
    int gr = (s * 5) / 100; if (gr < 2) gr = 2;
    for (int i = 0; i < 8; i++) {
        static const int gx[8] = { 0, 20, 28, 20, 0, -20, -28, -20 };
        static const int gy[8] = { -30, -20, 0, 20, 30, 20, 0, -20 };
        g_round(cx + gx[i] * s / 100 - gs / 2, cy + gy[i] * s / 100 - gs / 2, gs, gs, gr, g_rgb(255, 255, 255));
    }
    g_circle(cx, cy, IP(23), g_rgb(255, 255, 255));
    g_circle(cx, cy, IP(11), g_rgb(30, 64, 175));
    g_circle(cx, cy, IP(5), g_rgb(191, 219, 254));
}
static void ico_help(int x, int y, int s) {
    ico_tile(x, y, s, g_rgb(96, 165, 250), g_rgb(29, 78, 216));
    int cx = x + s / 2;
    g_circle(cx, y + IP(56), IP(30), g_rgb(255, 255, 255));
    g_circle(cx, y + IP(56), IP(30) - (s * 7) / 100, g_rgb(37, 99, 235));
    g_text_c(cx, y + IP(36), "?", 0xFFFFFF);
}

static void ico_games(int x, int y, int s) {
    /* modern rounded gamepad tile */
    ico_tile(x, y, s, g_rgb(192, 132, 252), g_rgb(88, 28, 135));
    int bx = x + IP(12), by = y + IP(31), bw = IP(76), bh = IP(44);
    g_round(bx, by, bw, bh, IP(18), g_rgb(248, 250, 252));
    g_round(bx + IP(5), by + IP(5), bw - IP(10), IP(10), IP(5), g_rgb(224, 231, 255));
    /* D-pad */
    g_round(x + IP(24), y + IP(47), IP(5), IP(17), 2, g_rgb(51, 65, 85));
    g_round(x + IP(18), y + IP(53), IP(17), IP(5), 2, g_rgb(51, 65, 85));
    /* action buttons */
    g_circle(x + IP(65), y + IP(50), IP(5), g_rgb(244, 63, 94));
    g_circle(x + IP(75), y + IP(58), IP(5), g_rgb(59, 130, 246));
    g_circle(x + IP(55), y + IP(58), IP(4), g_rgb(250, 204, 21));
}
static void ico_paint(int x, int y, int s) {
    /* painter's palette + brush tile */
    ico_tile(x, y, s, g_rgb(251, 146, 60), g_rgb(190, 24, 93));
    g_circle(x + IP(45), y + IP(51), IP(29), g_rgb(255, 251, 235));
    g_circle(x + IP(45), y + IP(56), IP(15), g_rgb(254, 243, 199));
    g_circle(x + IP(27), y + IP(43), IP(5), g_rgb(239, 68, 68));
    g_circle(x + IP(43), y + IP(32), IP(5), g_rgb(250, 204, 21));
    g_circle(x + IP(59), y + IP(36), IP(5), g_rgb(34, 197, 94));
    g_circle(x + IP(64), y + IP(50), IP(5), g_rgb(59, 130, 246));
    g_circle(x + IP(24), y + IP(57), IP(5), g_rgb(168, 85, 247));
    /* brush */
    g_line(x + IP(61), y + IP(77), x + IP(82), y + IP(56), g_rgb(120, 53, 15), 4);
    g_line(x + IP(55), y + IP(82), x + IP(63), y + IP(74), g_rgb(255, 255, 255), 3);
}
static void ico_browser(int x, int y, int s) {
    /* blue tile + white globe with meridians */
    ico_tile(x, y, s, g_rgb(56, 189, 248), g_rgb(37, 99, 235));
    g_circle(x + IP(50), y + IP(50), IP(30), g_rgb(255, 255, 255));
    g_circle(x + IP(50), y + IP(50), IP(26), g_rgb(37, 99, 235));
    g_line(x + IP(24), y + IP(50), x + IP(76), y + IP(50), g_rgb(255, 255, 255), 3);
    g_line(x + IP(50), y + IP(24), x + IP(50), y + IP(76), g_rgb(255, 255, 255), 3);
    g_line(x + IP(28), y + IP(36), x + IP(72), y + IP(36), g_rgb(186, 230, 253), 2);
    g_line(x + IP(28), y + IP(64), x + IP(72), y + IP(64), g_rgb(186, 230, 253), 2);
    g_circle(x + IP(50), y + IP(50), IP(10), g_rgb(56, 189, 248));
}
static void ico_help(int x, int y, int s);
static void draw_icon(int id, int x, int y, int s) {
    switch (id) {
    case 0: ico_terminal(x, y, s); break;
    case 1: ico_files(x, y, s); break;
    case 2: ico_editor(x, y, s); break;
    case 3: ico_calc(x, y, s); break;
    case 4: ico_themes(x, y, s); break;
    case 5: ico_monitor(x, y, s); break;
    case 6: ico_clock(x, y, s); break;
    case 7: ico_system(x, y, s); break;
    case 8: ico_settings(x, y, s); break;
    case 9: ico_games(x, y, s); break;
    case 10: ico_paint(x, y, s); break;
    case 11: ico_browser(x, y, s); break;
    case 12: ico_help(x, y, s); break;
    default: ico_help(x, y, s); break;
    }
}

#undef IP
#endif
