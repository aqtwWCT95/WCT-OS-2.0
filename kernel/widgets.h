/* WCT-OS 2.0 window frame + shared UI widgets (UTF-8 / CJK aware, mouse close button) */
#ifndef WCT_WIDGETS_H
#define WCT_WIDGETS_H

/* clickable close regions of the top-most window live in mouse.h (ui_close_hit / ui_close_reset) */

static void ui_window(int x, int y, int w, int h, const char *title, int *bx, int *by) {
    const Pal *p = pal();
    ui_win_w = w; ui_win_h = h;
    ui_drag_set(x, y, x + w - 1, y + 44);   /* drag by the title bar */
    if (ui_is_xp()) {
        /* Windows XP Luna window: dark-blue frame, gradient blue title bar, single red X button */
        g_round(x + 6, y + 9, w, h, 8, mixc(p->w1, 0x000000, 120));
        g_round(x - 3, y - 3, w + 6, h + 6, 9, g_rgb(0,60,180));
        g_round(x, y, w, h, 7, p->panel);
        g_round_grad(x, y, w, 42, 7, g_rgb(58,140,255), g_rgb(0,72,214));
        g_fill(x, y + 28, w, 14, g_rgb(6,80,214));
        g_text(x + 14, y + 13, title, 0xFFFFFF);
        const char *hint = "Esc 返回";
        int hw = g_len(hint);
        g_text(x + w - hw - 76, y + 13, hint, g_rgb(206,224,255));
        int cxb = x + w - 24, cyb = y + 21;
        g_round(cxb - 12, cyb - 10, 24, 20, 4, g_rgb(228,74,58));
        g_line(cxb - 4, cyb - 4, cxb + 4, cyb + 4, 0xFFFFFF, 2);
        g_line(cxb + 4, cyb - 4, cxb - 4, cyb + 4, 0xFFFFFF, 2);
        /* maximize / restore button (blue square left of the red X) */
        int mxb = x + w - 54;
        g_round(mxb - 12, cyb - 10, 24, 20, 4, g_rgb(74,148,255));
        g_fill(mxb - 6, cyb - 7, 12, 2, 0xFFFFFF);
        g_fill(mxb - 6, cyb + 5, 12, 2, 0xFFFFFF);
        g_fill(mxb - 6, cyb - 5, 2, 10, 0xFFFFFF);
        g_fill(mxb + 4, cyb - 5, 2, 10, 0xFFFFFF);
        ui_close_x0 = x + w - 40; ui_close_y0 = y + 6; ui_close_x1 = x + w - 4; ui_close_y1 = y + 40;
        ui_close2_x0 = ui_close2_y0 = ui_close2_x1 = ui_close2_y1 = -1;
        g_fill(x + 1, y + 42, w - 2, 1, g_rgb(0,60,180));
        *bx = x + 28; *by = y + 62;
        return;
    }
    u32 bar = mixc(p->accent, p->panel, 105);
    g_round(x + 8, y + 10, w, h, 16, mixc(p->w1, 0x000000, 170));
    g_round(x - 2, y - 2, w + 4, h + 4, 17, mixc(p->accent, p->panel, 150));
    g_round(x, y, w, h, 14, p->panel);
    g_round(x, y, w, 44, 14, bar);
    g_fill(x, y + 30, w, 14, bar);
    /* Ubuntu-style traffic-light dots */
    g_circle(x + 24, y + 22, 6, 0xFF5F57);
    g_circle(x + 46, y + 22, 6, 0xFEBC2E);
    g_circle(x + 68, y + 22, 6, 0x28C840);
    g_text(x + 86, y + 14, title, p->text);
    /* clickable close button (top-right) */
    const char *hint = "Esc 返回";
    int hw = g_len(hint);
    g_text(x + w - hw - 38, y + 14, hint, p->dim);
    int cxb = x + w - 22, cyb = y + 22;
    g_circle(cxb, cyb, 10, mixc(bar, p->text, 70));
    g_line(cxb - 4, cyb - 4, cxb + 4, cyb + 4, p->text, 2);
    g_line(cxb + 4, cyb - 4, cxb - 4, cyb + 4, p->text, 2);
    /* clickable regions: red traffic-light dot closes, right-hand hint/X also closes */
    ui_close_x0 = x + 12; ui_close_y0 = y + 10; ui_close_x1 = x + 36; ui_close_y1 = y + 34;
    ui_close2_x0 = x + w - hw - 44; ui_close2_y0 = y + 6; ui_close2_x1 = x + w - 4; ui_close2_y1 = y + 40;
    g_fill(x + 16, y + 44, w - 32, 1, mixc(bar, p->text, 30));
    *bx = x + 28; *by = y + 62;
}
static void ui_hint(int x, int y, const char *s) { g_text(x, y, s, pal()->dim); }
static void wm_live_flush(void);   /* defined in wm.h: redraw focused window immediately during drag painting */
static void wm_live_restore(void); /* defined in wm.h: restore offscreen target after a live drag loop */

/* draw text (CR/LF aware, wrapped, UTF-8) clipped into a box; returns next y */
static int draw_text_box(int x, int y, int maxw, int maxh, const char *s, int len, u32 fg) {
    (void)len;
    int cx = x, cy = y;
    const char *p = s;
    while (*p) {
        int cp = g_u8_next(&p);
        if (cp == '\r') continue;
        if (cp == '\n') { cx = x; cy += 16; continue; }
        int w = g_uwidth(cp);
        if (cx + w > x + maxw) { cx = x; cy += 16; }
        if (cy + 16 > y + maxh) break;
        g_chr(cx, cy, cp, fg);
        cx += w;
    }
    return cy + 16;
}
static void draw_desktop(void);   /* defined in desktop.h */

/* ---- window dragging: modern minimalist 2px ghost outline (no fill) follows the mouse ---- */
#define DR_MAXW 2560
#define DR_MAXH 1600
static u32 dr_top[2][DR_MAXW], dr_bot[2][DR_MAXW], dr_left[2][DR_MAXH], dr_right[2][DR_MAXH];
static int dr_x, dr_y, dr_w, dr_h;
static void dr_put(int x, int y, u32 c) { if (x >= 0 && y >= 0 && (u32)x < fb_w && (u32)y < fb_h) fb_pixel(x, y, c); }
static void dr_save(void) {
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < dr_w; i++) {
            dr_top[k][i] = ms_getpx(dr_x + i, dr_y + k);
            dr_bot[k][i] = ms_getpx(dr_x + i, dr_y + dr_h - 1 - k);
        }
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < dr_h; i++) {
            dr_left[k][i] = ms_getpx(dr_x + k, dr_y + i);
            dr_right[k][i] = ms_getpx(dr_x + dr_w - 1 - k, dr_y + i);
        }
}
static void dr_restore(void) {
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < dr_w; i++) {
            dr_put(dr_x + i, dr_y + k, dr_top[k][i]);
            dr_put(dr_x + i, dr_y + dr_h - 1 - k, dr_bot[k][i]);
        }
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < dr_h; i++) {
            dr_put(dr_x + k, dr_y + i, dr_left[k][i]);
            dr_put(dr_x + dr_w - 1 - k, dr_y + i, dr_right[k][i]);
        }
}
static void dr_draw(void) {
    const Pal *p = pal();
    u32 c = mixc(p->accent, 0xFFFFFF, 70);   /* one accent-tinted colour, flat 2px line */
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < dr_w; i++) { dr_put(dr_x + i, dr_y + k, c); dr_put(dr_x + i, dr_y + dr_h - 1 - k, c); }
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < dr_h; i++) { dr_put(dr_x + k, dr_y + i, c); dr_put(dr_x + dr_w - 1 - k, dr_y + i, c); }
}
static int ui_drag_run(int cx, int cy) {
    int w = ui_win_w, h = ui_win_h;
    if (w <= 2 || h <= 2 || w >= DR_MAXW || h >= DR_MAXH) { ms_click_x = -1; return EV_DRAG; }
    int offx = cx - win_x, offy = cy - win_y;
    int maxx = (int)fb_w - w; if (maxx < 0) maxx = 0;
    int maxy = (int)fb_h - 48 - h; if (maxy < 36) maxy = 36;
    int nx = win_x, ny = win_y;
    if (nx < 0) nx = 0; if (nx > maxx) nx = maxx;
    if (ny < 36) ny = 36; if (ny > maxy) ny = maxy;
    dr_w = w; dr_h = h; dr_x = nx; dr_y = ny;
    mouse_hide(); dr_save(); dr_draw(); mouse_show();
    for (;;) {
        input_poll();
        int tx = ms_x - offx, ty = ms_y - offy;
        if (tx < 0) tx = 0; if (tx > maxx) tx = maxx;
        if (ty < 36) ty = 36; if (ty > maxy) ty = maxy;
        if (tx != dr_x || ty != dr_y) {
            mouse_hide(); dr_restore();
            dr_x = tx; dr_y = ty;
            dr_save(); dr_draw(); mouse_show();
        }
        if (!(ms_btn & 1)) break;
        __asm__ volatile("pause");
    }
    int fx = dr_x, fy = dr_y;
    mouse_hide(); dr_restore();
    win_x = fx; win_y = fy;
    draw_desktop();          /* repaint wallpaper/icons/bars behind the moved window */
    ms_click_x = -1;
    return EV_DRAG;
}
static void fmt2(char *b, int v) { b[0] = (char)('0' + (v / 10) % 10); b[1] = (char)('0' + v % 10); b[2] = 0; }
static void itoa_k(i64 v, char *b) {
    char tmp[24]; int n = 0, neg = v < 0;
    u64 u = neg ? (u64)(-v) : (u64)v;
    if (!u) tmp[n++] = '0';
    while (u) { tmp[n++] = (char)('0' + u % 10); u /= 10; }
    int k = 0; if (neg) b[k++] = '-';
    while (n--) b[k++] = tmp[n];
    b[k] = 0;
}

#endif