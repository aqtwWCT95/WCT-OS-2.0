/* WCT-OS 2.0 Paint app: 560x380 indexed canvas, brush sizes, eraser, 16-color palette.
 * Supports click (dot) and press-drag continuous strokes with live redraw. */
#ifndef WCT_PAINT_H
#define WCT_PAINT_H

#define PT_W 560
#define PT_H 380
static unsigned char paint_px[PT_W * PT_H];
static int paint_col = 1, paint_size = 8, paint_eraser = 0;
static const u32 paint_pal[16] = {
    0xF8FAFC, 0x111827, 0x6B7280, 0xEF4444,
    0xF97316, 0xFACC15, 0x22C55E, 0x14B8A6,
    0x06B6D4, 0x3B82F6, 0x4F46E5, 0xA855F7,
    0xEC4899, 0x92400E, 0x84CC16, 0x1E3A8A
};

static void paint_layout(int bx, int by, int aw, int ah, int *ox, int *oy, int *ow, int *oh) {
    int cw = aw - 112; if (cw > PT_W) cw = PT_W; if (cw < 120) cw = 120;
    int ch = ah - 32; if (ch > PT_H) ch = PT_H; if (ch < 100) ch = 100;
    *ox = bx + 106; *oy = by + 28; *ow = cw; *oh = ch;
}
static void pt_plot(int x, int y, int col, int r) {
    if (r < 1) r = 1;
    for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) {
        if (dx * dx + dy * dy > r * r) continue;
        int px = x + dx, py = y + dy;
        if (px >= 0 && px < PT_W && py >= 0 && py < PT_H) paint_px[py * PT_W + px] = (unsigned char)col;
    }
}
static void pt_dot(int x, int y, int col, int size) {
    int r = size / 2; if (r < 1) r = 1;
    pt_plot(x, y, col, r);
}
static void pt_line(int x0, int y0, int x1, int y1, int col, int size) {
    int dx = x1 - x0, dy = y1 - y0;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    int steps = adx > ady ? adx : ady;
    if (steps <= 0) { pt_dot(x1, y1, col, size); return; }
    if (steps > 900) steps = 900;
    for (int i = 0; i <= steps; i++) {
        int x = x0 + (dx * i) / steps;
        int y = y0 + (dy * i) / steps;
        pt_dot(x, y, col, size);
    }
}
static void paint_render(const Pal *p, int bx, int by, int aw, int ah) {
    int ox, oy, cw, ch;
    paint_layout(bx, by, aw, ah, &ox, &oy, &cw, &ch);
    g_text(bx, by, "画图", p->accent);
    g_text(bx + 52, by, "颜色", p->dim);
    /* palette 2 cols x 8 rows */
    for (int i = 0; i < 16; i++) {
        int col_i = i & 1, row_i = i >> 1;
        int sx = bx + 18 + col_i * 27, sy = by + 54 + row_i * 27;
        u32 c = paint_pal[i];
        if (i == 0) g_round(sx - 1, sy - 1, 26, 26, 6, mixc(p->panel, 0x000000, 110));
        if (i == paint_col && !paint_eraser) g_round(sx - 3, sy - 3, 30, 30, 7, p->accent);
        g_round(sx, sy, 24, 24, 5, c);
    }
    /* brush sizes */
    for (int i = 0; i < 3; i++) {
        int sy = by + 282 + i * 30;
        int sel = (paint_size == (i == 0 ? 4 : (i == 1 ? 8 : 14)));
        g_round(bx + 18, sy, 54, 25, 6, sel ? p->accent : mixc(p->accent, p->panel, 130));
        g_text_c(bx + 45, sy + 5, i == 0 ? "细 4" : (i == 1 ? "中 8" : "粗 14"), sel ? 0xFFFFFF : p->text);
    }
    /* eraser / clear */
    g_round(bx + 18, by + 380, 54, 26, 6, paint_eraser ? p->accent2 : mixc(p->accent, p->panel, 130));
    g_text_c(bx + 45, by + 385, "橡皮", paint_eraser ? 0xFFFFFF : p->text);
    g_round(bx + 18, by + 412, 54, 26, 6, mixc(p->accent, p->panel, 130));
    g_text_c(bx + 45, by + 417, "清空", p->text);
    /* canvas frame */
    g_round(ox - 3, oy - 3, cw + 6, ch + 6, 8, mixc(p->accent, p->panel, 120));
    for (int y = 0; y < ch; y++) {
        int x = 0;
        while (x < cw) {
            unsigned char ci = paint_px[y * PT_W + x];
            int x2 = x + 1;
            while (x2 < cw && paint_px[y * PT_W + x2] == ci && x2 - x < 64) x2++;
            g_fill(ox + x, oy + y, x2 - x, 1, paint_pal[ci & 15]);
            x = x2;
        }
    }
    g_text(ox, by, "按住鼠标拖动绘制  C 清空  E 橡皮  B 画笔", p->dim);
}

static void paint_live_flush(void) {
    if (!wm_active || wm_cur < 0 || !wm_wins[wm_cur].used) return;
    Win *w = &wm_wins[wm_cur];
    rt_clear();
    mouse_hide();
    ms_enabled = 1;
    wm_blit(w);
    wm_draw_taskbar();
    mouse_show();
    rt_set(w->buf, w->x - WM_PAD, w->y - WM_PAD, w->w + 2 * WM_PAD, w->h + 2 * WM_PAD);
    ms_enabled = 0;
}

static void app_paint(void) {
    int done = 0;
    if (!wm_active) { win_x = 110; win_y = 64; win_w = 780; win_h = 600; }
    int tp = proc_app_start("paint", "画图 (鼠标绘制)", 72);
    while (!done) {
        const Pal *p = pal();
        int wx = win_x, wy = win_y, ww = win_w, wh = win_h, bx, by;
        char title[64];
        app_title_cat(title, 64, "画图 - ", paint_eraser ? "橡皮" : "画笔");
        mouse_hide();
        ui_window(wx, wy, ww, wh, title, &bx, &by);
        int aw = ww - 56, ah = wh - 62 - 32;
        paint_render(p, bx, by, aw, ah);
        ui_hint(bx, wy + wh - 28, "按住左键拖动绘制 | 左侧色板/粗细/橡皮/清空 | Esc 关闭");
        mouse_show();
        int ox, oy, cw, ch;
        paint_layout(bx, by, aw, ah, &ox, &oy, &cw, &ch);

        int ev = ui_get_event();
        if (ev == EV_DRAG || ev == EV_RESIZE) continue;
        if (ev == EV_CLICK) {
            int mx = ui_click_x, my = ui_click_y, btn = ms_click_btn;
            if (ui_close_hit(mx, my)) { done = 1; continue; }
            if (!(btn & 1)) continue;
            /* palette */
            int hit = 0;
            for (int i = 0; i < 16; i++) {
                int col_i = i & 1, row_i = i >> 1;
                int sx = bx + 18 + col_i * 27, sy = by + 54 + row_i * 27;
                if (mx >= sx - 2 && mx < sx + 26 && my >= sy - 2 && my < sy + 26) {
                    paint_col = i; paint_eraser = 0; hit = 1; break;
                }
            }
            if (hit) continue;
            /* sizes */
            for (int i = 0; i < 3; i++) {
                int sy = by + 282 + i * 30;
                if (mx >= bx + 18 && mx < bx + 72 && my >= sy && my < sy + 25) {
                    paint_size = i == 0 ? 4 : (i == 1 ? 8 : 14); paint_eraser = 0; hit = 1; break;
                }
            }
            if (hit) continue;
            if (mx >= bx + 18 && mx < bx + 72 && my >= by + 380 && my < by + 406) { paint_eraser = !paint_eraser; continue; }
            if (mx >= bx + 18 && mx < bx + 72 && my >= by + 412 && my < by + 438) {
                for (int i = 0; i < PT_W * PT_H; i++) paint_px[i] = 0;
                continue;
            }
            /* canvas click + drag stroke */
            int px = mx - ox, py = my - oy;
            if (px >= 0 && px < cw && py >= 0 && py < ch) {
                int col = paint_eraser ? 0 : paint_col;
                int lastx = px, lasty = py;
                pt_dot(px, py, col, paint_size);
                ms_click_x = -1;
                for (;;) {
                    input_poll();
                    int nx = ms_x - ox, ny = ms_y - oy;
                    if (nx != lastx || ny != lasty) {
                        if (nx >= 0 && nx < cw && ny >= 0 && ny < ch) {
                            pt_line(lastx, lasty, nx, ny, col, paint_size);
                        } else {
                            int clx = nx < 0 ? 0 : (nx >= cw ? cw - 1 : nx);
                            int cly = ny < 0 ? 0 : (ny >= ch ? ch - 1 : ny);
                            if ((nx >= 0 && nx < cw) || (ny >= 0 && ny < ch)) pt_line(lastx, lasty, clx, cly, col, paint_size);
                        }
                        lastx = nx; lasty = ny;
                        if (wm_active) {
                            mouse_hide();
                            ui_window(wx, wy, ww, wh, title, &bx, &by);
                            paint_render(p, bx, by, aw, ah);
                            ui_hint(bx, wy + wh - 28, "按住左键拖动绘制 | 左侧色板/粗细/橡皮/清空 | Esc 关闭");
                            paint_live_flush();
                        }
                    }
                    if (!(ms_btn & 1)) break;
                    __asm__ volatile("pause");
                }
                ms_click_x = -1;
                if (wm_active && wm_cur >= 0 && wm_wins[wm_cur].used) {
                    Win *w = &wm_wins[wm_cur];
                    rt_clear(); mouse_hide(); ms_enabled = 1;
                    rt_set(w->buf, w->x - WM_PAD, w->y - WM_PAD, w->w + 2 * WM_PAD, w->h + 2 * WM_PAD);
                    ms_enabled = 0;
                }
            }
            continue;
        }
        if (ev == 27) { done = 1; continue; }
        if (ev == 'c' || ev == 'C') { for (int i = 0; i < PT_W * PT_H; i++) paint_px[i] = 0; continue; }
        if (ev == 'e' || ev == 'E') { paint_eraser = !paint_eraser; continue; }
        if (ev == 'b' || ev == 'B') { paint_eraser = 0; continue; }
        if (ev == '1') { paint_size = 4; continue; }
        if (ev == '2') { paint_size = 8; continue; }
        if (ev == '3') { paint_size = 14; continue; }
    }
    proc_app_end(tp);
    ui_close_reset();
    ui_drag_reset();
}

#endif