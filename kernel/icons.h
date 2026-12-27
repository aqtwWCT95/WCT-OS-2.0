/* WCT-OS 2.0 desktop icon renderer: rounded gradient tiles with crisp glyphs */
#ifndef WCT_ICONS_H
#define WCT_ICONS_H

#define IP(v) ((s * (v)) / 100)
#define N_ICONS 9

static const char *icon_labels[N_ICONS] = { "终端", "文件", "编辑器", "计算器", "主题", "监视器", "时钟", "系统", "设置" };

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
    default: ico_help(x, y, s); break;
    }
}

#undef IP
#endif