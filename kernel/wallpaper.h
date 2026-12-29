/* WCT-OS 2.0 wallpapers: 0 = starry night (default), 1 = neon grid, 2 = soft gradient, 3 = nostalgic XP "Bliss" hills */
#ifndef WCT_WALLPAPER_H
#define WCT_WALLPAPER_H

#define N_WP 4
static const char *wp_names[N_WP] = { "星空", "霓虹网格", "渐变", "怀旧蓝天" };

/* cycle wallpapers; the 怀旧主题 keeps its paired Bliss wallpaper locked */
static void wp_cycle(int d) {
    if (ui_is_xp()) { ui_wp = 3; return; }
    ui_wp = (ui_wp + d + N_WP) % N_WP;
}

/* smooth glowing orb: concentric circles blended from rim colour to core colour */
static void wp_glow(int ox, int oy, int rmax, u32 rim, u32 core, int steps) {
    for (int i = 0; i < steps; i++) {
        int r = rmax - (rmax * i) / steps;
        g_circle(ox, oy, r, mixc(rim, core, i * 255 / (steps - 1)));
    }
}

/* puffy flat-shaded cloud built from overlapping circles */
static void wp_cloud(int cx, int cy, int s, u32 sky) {
    u32 hi = g_rgb(252,254,255), lo = mixc(g_rgb(222,236,250), sky, 55);
    g_circle(cx - s * 3 / 4, cy + s / 5, s * 3 / 4, lo);
    g_circle(cx + s * 3 / 4, cy + s / 4, s * 2 / 3, lo);
    g_circle(cx, cy + s / 4, s * 4 / 5, lo);
    g_circle(cx - s / 2, cy, s * 3 / 4, hi);
    g_circle(cx + s / 3, cy - s / 5, s * 9 / 10, hi);
    g_circle(cx + s / 8, cy + s / 6, s * 3 / 4, hi);
}

/* Windows XP "Bliss"-style wallpaper: deep blue sky, white cumulus, rolling sunlit green hill */
static void wp_xp_bliss(int W, int H) {
    int cx0, cy0, cx1, cy1; fb_clip_bounds(&cx0, &cy0, &cx1, &cy1);
    u32 sky_top = g_rgb(30,104,202), sky_hor = g_rgb(172,216,248);
    int horizon = H * 62 / 100;
    for (int y = cy0; y < cy1; y++) {
        int t = y < horizon ? y * 255 / horizon : 255;
        fb_fill(0, y, W, 1, mixc(sky_top, sky_hor, t));
    }
    /* clouds */
    wp_cloud(W * 16 / 100, H * 17 / 100, 46, sky_hor);
    wp_cloud(W * 44 / 100, H * 10 / 100, 30, sky_hor);
    wp_cloud(W * 73 / 100, H * 19 / 100, 58, sky_hor);
    wp_cloud(W * 91 / 100, H * 11 / 100, 28, sky_hor);
    wp_cloud(W * 58 / 100, H * 29 / 100, 22, sky_hor);

    /* distant blue-green ridge on the right, behind the main hill */
    int far_top = H * 55 / 100;
    for (int x = cx0; x < cx1; x++) {
        int dx = x - W * 88 / 100;
        int yb = far_top + (dx * dx) * H / (W * W * 6);
        u32 fc = mixc(g_rgb(118,178,150), g_rgb(86,154,120), (yb - far_top) * 255 / (H / 3));
        if (yb < cy1) {
            int y0 = yb < cy0 ? cy0 : yb;
            if (y0 < cy1) fb_fill(x, y0, 1, cy1 - y0, fc);
        }
    }

    /* main hill: crest near x = 36% W, quadratic fall-off to both sides */
    int xc = W * 36 / 100, ytop = H * 46 / 100;
    for (int x = cx0; x < cx1; x++) {
        long long dx = (long long)x - xc;
        int yh = ytop + (int)(dx * dx * H / ((long long)W * W * 2));
        if (yh >= cy1) continue;
        int span = H - yh;
        u32 ridge = g_rgb(176,224,92);
        if (yh + 3 > cy0 && yh < cy1) fb_fill(x, yh, 1, 3, ridge);
        int ys = yh + 3; if (ys < cy0) ys = cy0;
        for (int y = ys; y < cy1; y++) {
            int t = (y - yh) * 255 / span;
            u32 c;
            if (t < 120) c = mixc(g_rgb(128,198,58), g_rgb(74,164,42), t * 255 / 120);
            else c = mixc(g_rgb(74,164,42), g_rgb(30,106,38), (t - 120) * 255 / 135);
            fb_fill(x, y, 1, 1, c);
        }
    }
    /* sunlit field streaks across the foreground grass */
    for (int k = 0; k < 5; k++) {
        int sy = H * (66 + k * 6) / 100;
        if (sy < cy0 || sy >= cy1) continue;
        for (int x = cx0; x < cx1; x++) {
            int dx = x - xc; int yh = ytop + (int)((long long)dx * dx * H / ((long long)W * W * 2));
            if (sy <= yh + 4) continue;
            int wave = (x + k * 190) % 300;
            if (wave < 120) {
                int edge = wave < 30 ? wave : (wave > 90 ? 120 - wave : 30);
                fb_fill(x, sy, 1, 1, mixc(g_rgb(120,190,60), g_rgb(74,164,42), 150 - edge));
            }
        }
    }
}

static void draw_wallpaper(void) {
    const Pal *p = pal();
    int W = (int)fb_w, H = (int)fb_h;
    if (cur_theme == THEME_XP || ui_wp == 3) { wp_xp_bliss(W, H); return; }
    g_grad_v(0, 0, W, H, p->w1, p->w2);
    if (ui_wp == 0) {
        /* starfield + crescent moon + soft horizon glow */
        u32 seed = 0x12345u + (u32)cur_theme * 7919u;
        for (int n = 0; n < 170; n++) {
            seed = seed * 1103515245u + 12345u;
            int x = (int)((seed >> 10) % (u32)W);
            seed = seed * 1103515245u + 12345u;
            int y = (int)((seed >> 10) % (u32)(H - 120));
            u32 c = (n % 6 == 0) ? mixc(p->accent2, 0xFFFFFF, 90) : mixc(p->text, p->w2, 110);
            if (n % 11 == 0) fb_fill(x, y, 2, 2, c); else fb_pixel(x, y, c);
        }
        int mx = W - 180, my = 150, r = 58;
        wp_glow(mx, my, r + 40, p->w2, p->accent2, 18);
        g_circle(mx, my, r, mixc(p->accent2, 0xFFFFFF, 130));
        g_circle(mx + 26, my - 14, r - 8, p->w1);
        g_circle(mx + 26, my - 14, r - 10, mixc(p->w1, p->w2, 20));
        /* smooth fade into the accent glow toward the bottom edge */
        for (int y = H - 230; y < H; y++) {
            int t = (y - (H - 230)) * 255 / 229;
            int b = (t * t / 255) * 95 / 255;
            fb_fill(0, y, W, 1, mixc(mixc(p->w1, p->w2, y * 255 / (H - 1)), p->accent, b));
        }
    } else if (ui_wp == 1) {
        /* perspective grid with a smooth glow orb */
        wp_glow(W - 170, H - 120, 240, p->w2, p->accent, 44);
        u32 lc = mixc(p->w2, p->accent, 110);
        for (int y = 48; y < H; y += 40) fb_fill(0, y, W, 1, lc);
        int vanish = W / 2;
        for (int i = -8; i <= 8; i++) g_line(vanish, 0, vanish + i * 140, H, lc, 1);
    } else {
        /* soft multi-layer glow, top-left */
        wp_glow(130, 70, 380, p->w1, p->accent, 24);
        wp_glow(130, 70, 190, p->accent, p->accent2, 12);
    }
}

#endif