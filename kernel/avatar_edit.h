/* WCT-OS 2.0 user-drawn pixel avatar editor (shared by registration page and Settings app).
 * Canvas is a 24x24 grid using the 16-colour av_pal palette; index 0 doubles as eraser/background. */
#ifndef WCT_AVATAR_EDIT_H
#define WCT_AVATAR_EDIT_H

typedef struct {
    int gx, gy, cell, gw, gh;
    int right_x, right_w;
    int pv_x, pv_y, pv_r;
    int pal_x, pal_y, sw, sg;
    int save_x, save_y, save_w, save_h;
    int clear_x, clear_y, clear_w, clear_h;
    int cancel_x, cancel_y, cancel_w, cancel_h;
} AvLayout;

static void av_layout(int bx, int by, int aw, int ah, int max_cell, AvLayout *L) {
    int availw = aw - 250; if (availw < AVATAR_PIX * 8) availw = AVATAR_PIX * 8;
    int availh = ah - 58; if (availh < AVATAR_PIX * 8) availh = AVATAR_PIX * 8;
    int cell = 20;
    if (cell > max_cell) cell = max_cell;
    int cwmax = availw / AVATAR_PIX, chmax = availh / AVATAR_PIX;
    if (cell > cwmax) cell = cwmax;
    if (cell > chmax) cell = chmax;
    if (cell < 8) cell = 8;
    L->cell = cell;
    L->gx = bx + 4; L->gy = by + 4;
    L->gw = cell * AVATAR_PIX; L->gh = cell * AVATAR_PIX;
    int rx = L->gx + L->gw + 24;
    int pw = aw - (rx - bx) - 8;
    if (pw < 180) pw = 180;
    L->right_x = rx; L->right_w = pw;
    int pr = cell * 5;
    if (pr < 36) pr = 36;
    if (pr > 62) pr = 62;
    L->pv_r = pr;
    L->pv_x = rx + pw / 2;
    L->pv_y = L->gy + pr + 22;
    int sw = cell * 3 / 2;
    if (sw < 22) sw = 22;
    if (sw > 30) sw = 30;
    L->sw = sw; L->sg = 7;
    int palw = 4 * sw + 3 * L->sg;
    L->pal_x = rx + (pw - palw) / 2;
    if (L->pal_x < rx + 4) L->pal_x = rx + 4;
    L->pal_y = L->gy + 2 * pr + 58;
    int bh = 36;
    int byy = L->pal_y + 4 * sw + 3 * L->sg + 16;
    L->save_x = rx; L->save_y = byy; L->save_w = pw; L->save_h = bh;
    int bw = (pw - 8) / 2;
    L->clear_w = bw; L->clear_x = rx; L->clear_y = byy + bh + 8; L->clear_h = 34;
    L->cancel_w = bw; L->cancel_x = rx + bw + 8; L->cancel_y = L->clear_y; L->cancel_h = 34;
}
static int av_hit_grid(const AvLayout *L, int mx, int my, int *gx, int *gy) {
    if (mx < L->gx || my < L->gy || mx >= L->gx + L->gw || my >= L->gy + L->gh) return 0;
    int cx = (mx - L->gx) / L->cell, cy = (my - L->gy) / L->cell;
    if (cx < 0 || cx >= AVATAR_PIX || cy < 0 || cy >= AVATAR_PIX) return 0;
    *gx = cx; *gy = cy;
    return 1;
}
static int av_hit_pal(const AvLayout *L, int mx, int my) {
    if (mx < L->pal_x || my < L->pal_y) return -1;
    int step = L->sw + L->sg;
    int col = (mx - L->pal_x) / step, row = (my - L->pal_y) / step;
    if (col < 0 || col > 3 || row < 0 || row > 3) return -1;
    int sx = L->pal_x + col * step, sy = L->pal_y + row * step;
    if (mx >= sx + L->sw || my >= sy + L->sw) return -1;
    return row * 4 + col;
}
static void av_px_cell(unsigned char *px, int gx, int gy, int col) {
    if (gx < 0 || gx >= AVATAR_PIX || gy < 0 || gy >= AVATAR_PIX) return;
    px[gy * AVATAR_PIX + gx] = (unsigned char)(col & 15);
}
static void av_px_line(unsigned char *px, int x0, int y0, int x1, int y1, int col) {
    int dx = x1 - x0, dy = y1 - y0;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    int steps = adx > ady ? adx : ady;
    if (steps <= 0) { av_px_cell(px, x1, y1, col); return; }
    for (int i = 0; i <= steps; i++)
        av_px_cell(px, x0 + (dx * i) / steps, y0 + (dy * i) / steps, col);
}
static void av_button(const Pal *p, int x, int y, int w, int h, const char *lab, int primary) {
    if (primary) {
        g_round(x, y, w, h, 9, p->accent);
        g_round_grad(x + 1, y + 1, w - 2, h - 2, 8, mixc(p->accent, 0xFFFFFF, 36), p->accent);
        g_text_c(x + w / 2, y + (h - 16) / 2, lab, 0xFFFFFF);
    } else {
        g_round(x, y, w, h, 9, mixc(p->accent, p->panel, 130));
        g_round(x + 1, y + 1, w - 2, h - 2, 8, mixc(p->panel, p->w1, 145));
        g_text_c(x + w / 2, y + (h - 16) / 2, lab, p->text);
    }
}
static void av_editor_render(const Pal *p, int bx, int by, int aw, int ah,
                             const unsigned char *px, int sel_col, AvLayout *out) {
    AvLayout L;
    av_layout(bx, by, aw, ah, 20, &L);
    if (out) *out = L;
    /* pixel canvas */
    g_round(L.gx - 4, L.gy - 4, L.gw + 8, L.gh + 8, 8, mixc(p->accent, p->panel, 120));
    g_round(L.gx - 2, L.gy - 2, L.gw + 4, L.gh + 4, 6, mixc(p->panel, 0x000000, 95));
    for (int gy = 0; gy < AVATAR_PIX; gy++)
        for (int gx = 0; gx < AVATAR_PIX; gx++) {
            unsigned char ci = px ? (unsigned char)(px[gy * AVATAR_PIX + gx] & 15) : 0;
            g_fill(L.gx + gx * L.cell, L.gy + gy * L.cell, L.cell - 1, L.cell - 1, av_pal[ci]);
        }
    /* preview: user-drawn pixels clipped into the same circular avatar frame used on login/desktop */
    g_text_c(L.pv_x, L.pv_y - L.pv_r - 26, "预览", p->dim);
    g_circle(L.pv_x, L.pv_y, L.pv_r + 4, mixc(p->accent, p->panel, 115));
    draw_avatar_ex(AVATAR_CUSTOM, px, L.pv_x, L.pv_y, L.pv_r);
    /* palette 4x4 */
    g_text(L.pal_x, L.pal_y - 22, "颜色 0=橡皮/背景", p->dim);
    for (int i = 0; i < 16; i++) {
        int col = i & 3, row = i >> 2;
        int sx = L.pal_x + col * (L.sw + L.sg), sy = L.pal_y + row * (L.sw + L.sg);
        if (i == sel_col) g_round(sx - 3, sy - 3, L.sw + 6, L.sw + 6, 7, p->accent);
        else g_round(sx - 1, sy - 1, L.sw + 2, L.sw + 2, 6, mixc(p->panel, 0x000000, 110));
        g_round(sx, sy, L.sw, L.sw, 5, av_pal[i]);
    }
    av_button(p, L.save_x, L.save_y, L.save_w, L.save_h, "保存并应用", 1);
    av_button(p, L.clear_x, L.clear_y, L.clear_w, L.clear_h, "清空", 0);
    av_button(p, L.cancel_x, L.cancel_y, L.cancel_w, L.cancel_h, "取消", 0);
    g_text(bx + 4, by + ah - 20,
           "点击/按住拖动上色 | 0-9/a-f 选色 | S 保存 | Esc 取消", p->dim);
}

#endif