/* WCT-OS 2.0 Paint app:
 * - custom canvas pixel size (16..1280 x 16..720, default 560x380)
 * - 16-color indexed canvas, brush sizes, eraser, clear
 * - zoom 25/50/100/200/300/400/800%, right-drag pan + arrow keys pan
 * - save drawing as standard 4-bit BMP to FAT32 /WCTUSER (visible on PC) */
#ifndef WCT_PAINT_H
#define WCT_PAINT_H

#define PT_MAX_W 1280
#define PT_MAX_H 720
#define PT_SIDE 118
static int paint_w = 560, paint_h = 380;
static unsigned char paint_px[PT_MAX_W * PT_MAX_H];
static unsigned char paint_tmp[PT_MAX_W * PT_MAX_H];
static int paint_col = 1, paint_size = 8, paint_eraser = 0;
static int paint_zoom_i = 2;
static int paint_pan_x = 0, paint_pan_y = 0;
static char paint_msg[72];
static int paint_msg_ok = 1;
static const int paint_zooms[7] = { 25, 50, 100, 200, 300, 400, 800 };
static const char *paint_zoom_names[7] = { "25%", "50%", "100%", "200%", "300%", "400%", "800%" };
static const u32 paint_pal[16] = {
    0xF8FAFC, 0x111827, 0x6B7280, 0xEF4444,
    0xF97316, 0xFACC15, 0x22C55E, 0x14B8A6,
    0x06B6D4, 0x3B82F6, 0x4F46E5, 0xA855F7,
    0xEC4899, 0x92400E, 0x84CC16, 0x1E3A8A
};

static void pt_u2s(int v, char *out) {
    char t[12]; int n = 0;
    if (v <= 0) { out[0] = '0'; out[1] = 0; return; }
    while (v > 0) { t[n++] = (char)('0' + v % 10); v /= 10; }
    for (int i = 0; i < n; i++) out[i] = t[n - 1 - i];
    out[n] = 0;
}
static void pt_sappend(char *buf, int *k, const char *s) {
    while (*s) buf[(*k)++] = *s++;
    buf[*k] = 0;
}
static void pt_sappnum(char *buf, int *k, int v) {
    char t[12]; pt_u2s(v, t); pt_sappend(buf, k, t);
}

static void paint_layout(int bx, int by, int aw, int ah, int *ox, int *oy, int *vw, int *vh) {
    *ox = bx + PT_SIDE; *oy = by + 26;
    *vw = aw - PT_SIDE - 2; if (*vw < 80) *vw = 80;
    *vh = ah - 26; if (*vh < 80) *vh = 80;
}
static void paint_view_origin(int ox, int oy, int vw, int vh, int *dx, int *dy) {
    int z = paint_zooms[paint_zoom_i];
    int sw = paint_w * z / 100, sh = paint_h * z / 100;
    if (sw < 1) sw = 1;
    if (sh < 1) sh = 1;
    if (sw <= vw) paint_pan_x = 0;
    else {
        int base = (vw - sw) / 2;
        int pmin = (vw - sw) - base, pmax = -base;
        if (paint_pan_x < pmin) paint_pan_x = pmin;
        if (paint_pan_x > pmax) paint_pan_x = pmax;
    }
    if (sh <= vh) paint_pan_y = 0;
    else {
        int base = (vh - sh) / 2;
        int pmin = (vh - sh) - base, pmax = -base;
        if (paint_pan_y < pmin) paint_pan_y = pmin;
        if (paint_pan_y > pmax) paint_pan_y = pmax;
    }
    *dx = ox + (vw - sw) / 2 + paint_pan_x;
    *dy = oy + (vh - sh) / 2 + paint_pan_y;
}
static void pt_plot(int x, int y, int col, int r) {
    if (r < 1) r = 1;
    for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) {
        if (dx * dx + dy * dy > r * r) continue;
        int px = x + dx, py = y + dy;
        if (px >= 0 && px < paint_w && py >= 0 && py < paint_h)
            paint_px[py * PT_MAX_W + px] = (unsigned char)(col & 15);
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
    if (steps > 1600) steps = 1600;
    for (int i = 0; i <= steps; i++) {
        int x = x0 + (dx * i) / steps;
        int y = y0 + (dy * i) / steps;
        pt_dot(x, y, col, size);
    }
}
static int paint_screen_to_px(int mx, int my, int ox, int oy, int vw, int vh, int *px, int *py) {
    int dx, dy;
    paint_view_origin(ox, oy, vw, vh, &dx, &dy);
    int z = paint_zooms[paint_zoom_i];
    int x = (mx - dx) * 100 / z;
    int y = (my - dy) * 100 / z;
    if (x < 0 || y < 0 || x >= paint_w || y >= paint_h) return 0;
    *px = x; *py = y;
    return 1;
}
static void paint_resize_canvas(int nw, int nh) {
    if (nw < 16) nw = 16; if (nw > PT_MAX_W) nw = PT_MAX_W;
    if (nh < 16) nh = 16; if (nh > PT_MAX_H) nh = PT_MAX_H;
    for (int y = 0; y < nh; y++) {
        for (int x = 0; x < nw; x++) {
            paint_tmp[y * PT_MAX_W + x] = (x < paint_w && y < paint_h) ? paint_px[y * PT_MAX_W + x] : 0;
        }
    }
    for (int y = 0; y < nh; y++)
        for (int x = 0; x < nw; x++) paint_px[y * PT_MAX_W + x] = paint_tmp[y * PT_MAX_W + x];
    paint_w = nw; paint_h = nh;
    paint_pan_x = 0; paint_pan_y = 0; paint_zoom_i = 2;
}

static void paint_draw_canvas(int ox, int oy, int vw, int vh, const Pal *p) {
    int dx, dy;
    paint_view_origin(ox, oy, vw, vh, &dx, &dy);
    g_round(ox - 3, oy - 3, vw + 6, vh + 6, 8, mixc(p->accent, p->panel, 120));
    g_fill(ox, oy, vw, vh, mixc(p->panel, 0x000000, 70));
    int cx0 = ox, cy0 = oy, cx1 = ox + vw, cy1 = oy + vh;
    int z = paint_zooms[paint_zoom_i];
    if (z >= 100) {
        int sc = z / 100;
        int sx0 = 0, sy0 = 0, sx1 = paint_w, sy1 = paint_h;
        if (dx < cx0) { int d = cx0 - dx; sx0 = (d + sc - 1) / sc; }
        if (dy < cy0) { int d = cy0 - dy; sy0 = (d + sc - 1) / sc; }
        if (dx + paint_w * sc > cx1) { int d = cx1 - dx; sx1 = d / sc; if (sx1 > paint_w) sx1 = paint_w; }
        if (dy + paint_h * sc > cy1) { int d = cy1 - dy; sy1 = d / sc; if (sy1 > paint_h) sy1 = paint_h; }
        if (sx0 < 0) sx0 = 0; if (sy0 < 0) sy0 = 0;
        if (sx1 > paint_w) sx1 = paint_w; if (sy1 > paint_h) sy1 = paint_h;
        for (int sy = sy0; sy < sy1; sy++) {
            int py = dy + sy * sc, ph = sc;
            if (py < cy0) { ph -= cy0 - py; py = cy0; }
            if (py + ph > cy1) ph = cy1 - py;
            if (ph <= 0) continue;
            const unsigned char *row = paint_px + sy * PT_MAX_W;
            int px = sx0;
            while (px < sx1) {
                unsigned char ci = row[px];
                int x2 = px + 1;
                while (x2 < sx1 && row[x2] == ci) x2++;
                int x0 = dx + px * sc, x1 = dx + x2 * sc;
                if (x0 < cx0) x0 = cx0;
                if (x1 > cx1) x1 = cx1;
                if (x1 > x0) g_fill(x0, py, x1 - x0, ph, paint_pal[ci & 15]);
                px = x2;
            }
        }
    } else {
        int step = 100 / z;
        for (int vy = 0; vy < vh; vy++) {
            int vy0 = oy + vy - dy;
            if (vy0 < 0) continue;
            int sy = vy0 / step;
            if (sy >= paint_h) continue;
            const unsigned char *row = paint_px + sy * PT_MAX_W;
            int vx = 0;
            while (vx < vw) {
                int vx0 = ox + vx - dx;
                if (vx0 < 0) { vx += -vx0; if (vx >= vw) break; continue; }
                int sx = vx0 / step;
                if (sx >= paint_w) break;
                unsigned char ci = row[sx];
                int nx = dx + (sx + 1) * step - ox;
                if (nx <= vx) nx = vx + 1;
                if (nx > vw) nx = vw;
                int curx = nx;
                while (curx < vw) {
                    int vv = ox + curx - dx;
                    if (vv < 0) break;
                    int nsx = vv / step;
                    if (nsx >= paint_w) break;
                    if (row[nsx] != ci) break;
                    int nnx = dx + (nsx + 1) * step - ox;
                    if (nnx <= curx) nnx = curx + 1;
                    if (nnx > vw) nnx = vw;
                    curx = nnx;
                }
                g_fill(ox + vx, oy + vy, curx - vx, 1, paint_pal[ci & 15]);
                vx = curx;
            }
        }
    }
}

static void paint_render(const Pal *p, int bx, int by, int aw, int ah) {
    int ox, oy, vw, vh;
    paint_layout(bx, by, aw, ah, &ox, &oy, &vw, &vh);
    g_text(bx, by, "画图", p->accent);
    char ib[64]; int k = 0;
    pt_sappnum(ib, &k, paint_w); pt_sappend(ib, &k, "x"); pt_sappnum(ib, &k, paint_h);
    pt_sappend(ib, &k, "  "); pt_sappend(ib, &k, paint_zoom_names[paint_zoom_i]);
    g_text(ox, by, ib, p->text);
    if (paint_msg[0]) draw_clip(ox + 120, by, paint_msg, vw - 120, paint_msg_ok ? p->ok : p->warn);
    /* palette 4x4 */
    for (int i = 0; i < 16; i++) {
        int col_i = i & 3, row_i = i >> 2;
        int sx = bx + 14 + col_i * 27, sy = by + 40 + row_i * 27;
        u32 c = paint_pal[i];
        if (i == 0) g_round(sx - 1, sy - 1, 24, 24, 6, mixc(p->panel, 0x000000, 110));
        if (i == paint_col && !paint_eraser) g_round(sx - 3, sy - 3, 28, 28, 7, p->accent);
        g_round(sx, sy, 22, 22, 5, c);
    }
    /* brush sizes */
    g_text(bx + 14, by + 154, "粗细", p->dim);
    for (int i = 0; i < 3; i++) {
        int sz = i == 0 ? 4 : (i == 1 ? 8 : 14);
        int sx = bx + 14 + i * 32, sy = by + 174;
        int sel = (paint_size == sz);
        g_round(sx, sy, 30, 24, 6, sel ? p->accent : mixc(p->accent, p->panel, 130));
        g_text_c(sx + 15, sy + 4, i == 0 ? "4" : (i == 1 ? "8" : "14"), sel ? 0xFFFFFF : p->text);
    }
    /* eraser / clear */
    g_round(bx + 14, by + 208, 48, 26, 6, paint_eraser ? p->accent2 : mixc(p->accent, p->panel, 130));
    g_text_c(bx + 38, by + 213, "橡皮", paint_eraser ? 0xFFFFFF : p->text);
    g_round(bx + 66, by + 208, 48, 26, 6, mixc(p->accent, p->panel, 130));
    g_text_c(bx + 90, by + 213, "清空", p->text);
    /* zoom controls */
    g_text(bx + 14, by + 244, "缩放", p->dim);
    g_round(bx + 14, by + 264, 26, 26, 6, mixc(p->accent, p->panel, 130));
    g_text_c(bx + 27, by + 269, "-", p->text);
    g_round(bx + 43, by + 264, 42, 26, 6, mixc(p->panel, p->w1, 130));
    g_text_c(bx + 64, by + 269, paint_zoom_names[paint_zoom_i], p->text);
    g_round(bx + 88, by + 264, 26, 26, 6, mixc(p->accent, p->panel, 130));
    g_text_c(bx + 101, by + 269, "+", p->text);
    /* canvas size / save */
    g_round(bx + 14, by + 302, 100, 28, 7, mixc(p->accent, p->panel, 115));
    g_text_c(bx + 64, by + 308, "画布尺寸", p->text);
    g_round(bx + 14, by + 336, 100, 28, 7, mixc(p->accent2, p->panel, 110));
    g_text_c(bx + 64, by + 342, "保存图片", 0xFFFFFF);
    g_text(bx + 14, by + 372, "右键拖动平移", p->dim);
    paint_draw_canvas(ox, oy, vw, vh, p);
}

/* ---- in-window modal for canvas size / save filename ---- */
typedef struct {
    int mx, my, mw, mh, fx, fy, fw, fh, okx, oky, okw, okh, cx, cy, cw, ch;
} PtModalLay;
static void pt_modal_layout(int bx, int by, int aw, int ah, PtModalLay *L) {
    L->mw = aw - 60; if (L->mw > 430) L->mw = 430; if (L->mw < 240) L->mw = 240;
    L->mh = 156;
    L->mx = bx + (aw - L->mw) / 2;
    L->my = by + (ah - L->mh) / 2;
    if (L->my < by + 4) L->my = by + 4;
    L->fx = L->mx + 18; L->fy = L->my + 44; L->fw = L->mw - 36; L->fh = 34;
    L->okw = 78; L->okh = 28; L->oky = L->my + L->mh - 40;
    L->okx = L->mx + L->mw - 24 - 2 * L->okw - 10;
    L->cx = L->okx + L->okw + 10; L->cy = L->oky; L->cw = L->okw; L->ch = L->okh;
}
static void pt_modal_render(const Pal *p, int bx, int by, int aw, int ah, int mode,
                            const char *buf, const char *err) {
    PtModalLay L; pt_modal_layout(bx, by, aw, ah, &L);
    g_round(L.mx + 4, L.my + 5, L.mw, L.mh, 10, mixc(p->panel, 0x000000, 80));
    g_round(L.mx, L.my, L.mw, L.mh, 10, mixc(p->accent, p->panel, 110));
    g_round(L.mx + 1, L.my + 1, L.mw - 2, L.mh - 2, 9, mixc(p->panel, p->w1, 165));
    g_text(L.mx + 18, L.my + 12, mode == 1 ? "自定义画布像素大小" : "保存图片", p->accent);
    g_round(L.fx, L.fy, L.fw, L.fh, 7, p->accent);
    g_round(L.fx + 1, L.fy + 1, L.fw - 2, L.fh - 2, 6, mixc(p->panel, p->w1, 140));
    int fl = strlen_k(buf);
    if (fl == 0) g_text(L.fx + 10, L.fy + 9, mode == 1 ? "例如 640x480" : "例如 paint.bmp", p->dim);
    else draw_clip(L.fx + 10, L.fy + 9, buf, L.fw - 24, p->text);
    int tw = g_len(buf);
    if (L.fx + 11 + tw < L.fx + L.fw - 12) g_fill(L.fx + 11 + tw, L.fy + 7, 2, 20, p->accent2);
    if (err && err[0]) g_text(L.mx + 18, L.my + L.mh - 58, err, p->warn);
    else g_text(L.mx + 18, L.my + L.mh - 58,
                mode == 1 ? "范围 16-1280 x 16-720（宽x高）" : "保存为 BMP 到 /WCTUSER，可在电脑打开", p->dim);
    g_round(L.okx, L.oky, L.okw, L.okh, 7, p->accent);
    g_text_c(L.okx + L.okw / 2, L.oky + 6, "确定", 0xFFFFFF);
    g_round(L.cx, L.cy, L.cw, L.ch, 7, mixc(p->panel, p->text, 45));
    g_text_c(L.cx + L.cw / 2, L.cy + 6, "取消", p->text);
}

/* ---- export 4-bpp indexed BMP to ramfs root (synced to FAT32 /WCTUSER) ---- */
static void pt_le16(unsigned char *p, u32 v) { p[0] = (unsigned char)(v & 255); p[1] = (unsigned char)((v >> 8) & 255); }
static void pt_le32(unsigned char *p, u32 v) {
    p[0] = (unsigned char)(v & 255); p[1] = (unsigned char)((v >> 8) & 255);
    p[2] = (unsigned char)((v >> 16) & 255); p[3] = (unsigned char)((v >> 24) & 255);
}
static int paint_export_bmp(const char *fname, char *saved_name, int saved_cap, char *err, int err_cap) {
    char nm[RAMFS_NAME]; int n = 0;
    while (fname[n] && n < RAMFS_NAME - 1) { nm[n] = fname[n]; n++; }
    nm[n] = 0;
    if (n == 0) { str_copy(err, "文件名不能为空", err_cap); return 0; }
    for (int i = 0; i < n; i++) {
        char c = nm[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || (unsigned char)c >= 128)) {
            str_copy(err, "文件名只能含字母/数字/中文/_/-/.", err_cap); return 0;
        }
    }
    int has_ext = n >= 4 && nm[n - 4] == '.' &&
        (nm[n - 3] == 'b' || nm[n - 3] == 'B') &&
        (nm[n - 2] == 'm' || nm[n - 2] == 'M') &&
        (nm[n - 1] == 'p' || nm[n - 1] == 'P');
    if (!has_ext) {
        if (n + 4 >= RAMFS_NAME) { str_copy(err, "文件名过长", err_cap); return 0; }
        nm[n++] = '.'; nm[n++] = 'b'; nm[n++] = 'm'; nm[n++] = 'p'; nm[n] = 0;
    }
    int w = paint_w, h = paint_h;
    int rowbytes = (((w + 1) / 2) + 3) & ~3;
    int pixoff = 14 + 40 + 16 * 4;
    int filesz = pixoff + rowbytes * h;
    if (filesz > RAMFS_SIZE - 2) { str_copy(err, "画布太大，图片超出文件容量", err_cap); return 0; }
    int fi = ramfs_child(0, nm);
    if (fi >= 0) {
        if (ramfs[fi].is_dir) { str_copy(err, "同名文件夹已存在", err_cap); return 0; }
        if (!ramfs_can_mod(fi)) { str_copy(err, "无权限覆盖该文件", err_cap); return 0; }
    } else {
        fi = ramfs_new(0, nm, 0, cur_uid);
        if (fi < 0) { str_copy(err, "文件数量已满（最多 24 项）", err_cap); return 0; }
    }
    unsigned char *d = (unsigned char *)ramfs[fi].data;
    d[0] = 'B'; d[1] = 'M';
    pt_le32(d + 2, (u32)filesz); pt_le32(d + 6, 0); pt_le32(d + 10, (u32)pixoff);
    pt_le32(d + 14, 40); pt_le32(d + 18, (u32)w); pt_le32(d + 22, (u32)h);
    pt_le16(d + 26, 1); pt_le16(d + 28, 4); pt_le32(d + 30, 0);
    pt_le32(d + 34, (u32)(rowbytes * h)); pt_le32(d + 38, 2835); pt_le32(d + 42, 2835);
    pt_le32(d + 46, 16); pt_le32(d + 50, 16);
    for (int i = 0; i < 16; i++) {
        u32 c = paint_pal[i];
        d[54 + i * 4 + 0] = (unsigned char)(c & 255);
        d[54 + i * 4 + 1] = (unsigned char)((c >> 8) & 255);
        d[54 + i * 4 + 2] = (unsigned char)((c >> 16) & 255);
        d[54 + i * 4 + 3] = 0;
    }
    for (int y = 0; y < h; y++) {
        const unsigned char *src = paint_px + (h - 1 - y) * PT_MAX_W;
        unsigned char *dst = d + pixoff + y * rowbytes;
        for (int x = 0; x < w; x += 2) {
            int hi = src[x] & 15;
            int lo = (x + 1 < w) ? (src[x + 1] & 15) : 0;
            dst[x >> 1] = (unsigned char)((hi << 4) | lo);
        }
        for (int b = (w + 1) / 2; b < rowbytes; b++) dst[b] = 0;
    }
    ramfs[fi].size = filesz;
    if (filesz < RAMFS_SIZE - 1) d[filesz] = 0;
    ramfs[fi].uid = cur_uid;
    int sync_ok = store_sync();   /* detect ramfs change and sync /WCTUSER to FAT32 */
    if (saved_name && saved_cap > 0) str_copy(saved_name, nm, saved_cap);
    if (!sync_ok && !f32.ok) { str_copy(err, "未找到 FAT32 分区，图片只保存在内存中", err_cap); return 0; }
    if (!sync_ok) { str_copy(err, "写入 U 盘 FAT32 失败，请重试", err_cap); return 0; }
    return 1;
}

static void paint_live_flush(void) {
    if (!wm_active || wm_cur < 0 || !wm_wins[wm_cur].used) return;
    Win *w = &wm_wins[wm_cur];
    rt_clear();
    wm_repaint_win(wm_cur);
    rt_set(w->buf, w->x - WM_PAD, w->y - WM_PAD, w->w + 2 * WM_PAD, w->h + 2 * WM_PAD);
    ms_enabled = 0;
}
static void paint_live_redraw(const Pal *p, int wx, int wy, int ww, int wh, const char *title) {
    if (!wm_active) return;
    int bx, by;
    mouse_hide();
    ui_window(wx, wy, ww, wh, title, &bx, &by);
    int aw = ww - 56, ah = wh - 62 - 32;
    paint_render(p, bx, by, aw, ah);
    ui_hint(bx, wy + wh - 28, "左键绘制 | 右键拖动平移 | 方向键平移 | +/- 缩放 | 保存图片");
    paint_live_flush();
}

static int paint_parse_size(const char *s, int *w, int *h) {
    int i = 0, a = 0, b = 0, got = 0;
    while (s[i] >= '0' && s[i] <= '9') { a = a * 10 + (s[i] - '0'); i++; if (a > 100000) return 0; }
    if (a <= 0) return 0;
    while (s[i] == 'x' || s[i] == 'X' || s[i] == '*' || s[i] == ' ' || s[i] == ',') i++;
    while (s[i] >= '0' && s[i] <= '9') { b = b * 10 + (s[i] - '0'); i++; got = 1; if (b > 100000) return 0; }
    if (!got || b <= 0) return 0;
    if (a < 16 || a > PT_MAX_W || b < 16 || b > PT_MAX_H) return 0;
    *w = a; *h = b;
    return 1;
}

static void app_paint(void) {
    int done = 0;
    int mode = 0;              /* 0 paint, 1 canvas size modal, 2 save filename modal */
    char mbuf[48]; int mlen = 0;
    char merr[64]; merr[0] = 0;
    if (!wm_active) { win_x = 92; win_y = 42; win_w = 900; win_h = 640; }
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
        PtModalLay ML;
        if (mode != 0) {
            pt_modal_layout(bx, by, aw, ah, &ML);
            pt_modal_render(p, bx, by, aw, ah, mode, mbuf, merr);
        }
        ui_hint(bx, wy + wh - 28, mode ? "输入后 Enter 确定  Esc 取消" : "左键绘制 | 右键拖动平移 | 方向键平移 | +/- 缩放 | 保存图片 | Esc 关闭");
        mouse_show();
        int ox, oy, vw, vh;
        paint_layout(bx, by, aw, ah, &ox, &oy, &vw, &vh);

        int ev = ui_get_event();
        if (ev == EV_DRAG || ev == EV_RESIZE) continue;

        if (mode != 0) {
            if (ev == EV_CLICK) {
                int mx = ui_click_x, my = ui_click_y, btn = ms_click_btn;
                if (!(btn & 1)) continue;
                if (mx >= ML.okx && mx < ML.okx + ML.okw && my >= ML.oky && my < ML.oky + ML.okh) {
                    ev = '\n';
                } else if (mx >= ML.cx && mx < ML.cx + ML.cw && my >= ML.cy && my < ML.cy + ML.ch) {
                    mode = 0; merr[0] = 0; continue;
                } else continue;
            }
            if (ev == 27) { mode = 0; merr[0] = 0; continue; }
            if (ev == '\b') { g_utf8_back(mbuf, &mlen); merr[0] = 0; continue; }
            if (ev == '\n' || ev == '\r') {
                if (mode == 1) {
                    int nw, nh;
                    if (!paint_parse_size(mbuf, &nw, &nh)) {
                        str_copy(merr, "无效尺寸：请输入 宽x高，范围 16-1280 x 16-720", sizeof(merr));
                        continue;
                    }
                    paint_resize_canvas(nw, nh);
                    paint_msg_ok = 1;
                    char tb[48]; int k = 0; pt_sappend(tb, &k, "画布已设为 "); pt_sappnum(tb, &k, paint_w);
                    pt_sappend(tb, &k, "x"); pt_sappnum(tb, &k, paint_h);
                    str_copy(paint_msg, tb, sizeof(paint_msg));
                    mode = 0; merr[0] = 0;
                } else {
                    char sn[RAMFS_NAME], err[64]; err[0] = 0;
                    if (paint_export_bmp(mbuf, sn, (int)sizeof(sn), err, (int)sizeof(err))) {
                        paint_msg_ok = 1;
                        char tb[72]; int k = 0; pt_sappend(tb, &k, "已保存 "); pt_sappend(tb, &k, sn);
                        str_copy(paint_msg, tb, sizeof(paint_msg));
                        mode = 0; merr[0] = 0;
                    } else {
                        str_copy(merr, err, sizeof(merr));
                    }
                }
                continue;
            }
            if (ev >= 32 && ev <= 126 && mlen < (int)sizeof(mbuf) - 2) {
                char c = (char)ev;
                int ok = 0;
                if (mode == 1) ok = (c >= '0' && c <= '9') || c == 'x' || c == 'X' || c == '*' || c == ' ';
                else ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                          c == '_' || c == '-' || c == '.';
                if (ok) { mbuf[mlen++] = c; mbuf[mlen] = 0; merr[0] = 0; }
            }
            else if (mode == 2 && ev >= 128 && ev < 256 && mlen < (int)sizeof(mbuf) - 3) {
                mbuf[mlen++] = (char)ev; mbuf[mlen] = 0; merr[0] = 0;   /* UTF-8 Chinese filename */
            }
            continue;
        }

        if (ev == EV_CLICK) {
            int mx = ui_click_x, my = ui_click_y, btn = ms_click_btn;
            if (ui_close_hit(mx, my)) { done = 1; continue; }
            /* right-drag pan inside viewport */
            int mvx = mx - ox, mvy = my - oy;
            if ((btn & 2) && mvx >= 0 && mvx < vw && mvy >= 0 && mvy < vh) {
                int sx0 = ms_x, sy0 = ms_y, p0x = paint_pan_x, p0y = paint_pan_y;
                ms_click_x = -1;
                for (;;) {
                    input_poll();
                    int nx = p0x + (ms_x - sx0), ny = p0y + (ms_y - sy0);
                    if (nx != paint_pan_x || ny != paint_pan_y) {
                        paint_pan_x = nx; paint_pan_y = ny;
                        if (wm_active) paint_live_redraw(p, wx, wy, ww, wh, title);
                    }
                    if (!(ms_btn & 2)) break;
                    __asm__ volatile("pause");
                }
                ms_click_x = -1;
                if (wm_active && wm_cur >= 0 && wm_wins[wm_cur].used) {
                    Win *w = &wm_wins[wm_cur];
                    rt_clear(); mouse_hide(); ms_enabled = 1;
                    rt_set(w->buf, w->x - WM_PAD, w->y - WM_PAD, w->w + 2 * WM_PAD, w->h + 2 * WM_PAD);
                    ms_enabled = 0;
                }
                continue;
            }
            if (!(btn & 1)) continue;
            /* palette 4x4 */
            int hit = 0;
            for (int i = 0; i < 16; i++) {
                int col_i = i & 3, row_i = i >> 2;
                int sx = bx + 14 + col_i * 27, sy = by + 40 + row_i * 27;
                if (mx >= sx - 2 && mx < sx + 24 && my >= sy - 2 && my < sy + 24) {
                    paint_col = i; paint_eraser = 0; hit = 1; break;
                }
            }
            if (hit) continue;
            /* sizes */
            for (int i = 0; i < 3; i++) {
                int sx = bx + 14 + i * 32, sy = by + 174;
                if (mx >= sx && mx < sx + 30 && my >= sy && my < sy + 24) {
                    paint_size = i == 0 ? 4 : (i == 1 ? 8 : 14);
                    paint_eraser = 0; hit = 1; break;
                }
            }
            if (hit) continue;
            if (mx >= bx + 14 && mx < bx + 62 && my >= by + 208 && my < by + 234) { paint_eraser = !paint_eraser; continue; }
            if (mx >= bx + 66 && mx < bx + 114 && my >= by + 208 && my < by + 234) {
                for (int y = 0; y < paint_h; y++)
                    for (int x = 0; x < paint_w; x++) paint_px[y * PT_MAX_W + x] = 0;
                paint_msg[0] = 0;
                continue;
            }
            if (mx >= bx + 14 && mx < bx + 40 && my >= by + 264 && my < by + 290) {
                if (paint_zoom_i > 0) paint_zoom_i--;
                paint_pan_x = 0; paint_pan_y = 0;
                continue;
            }
            if (mx >= bx + 88 && mx < bx + 114 && my >= by + 264 && my < by + 290) {
                if (paint_zoom_i < 6) paint_zoom_i++;
                paint_pan_x = 0; paint_pan_y = 0;
                continue;
            }
            if (mx >= bx + 14 && mx < bx + 114 && my >= by + 302 && my < by + 330) {
                char tb[32]; int k = 0; pt_sappnum(tb, &k, paint_w); pt_sappend(tb, &k, "x"); pt_sappnum(tb, &k, paint_h);
                str_copy(mbuf, tb, sizeof(mbuf)); mlen = strlen_k(mbuf);
                merr[0] = 0; mode = 1; continue;
            }
            if (mx >= bx + 14 && mx < bx + 114 && my >= by + 336 && my < by + 364) {
                str_copy(mbuf, "paint.bmp", sizeof(mbuf)); mlen = strlen_k(mbuf);
                merr[0] = 0; mode = 2; continue;
            }
            /* canvas click + drag stroke */
            int px, py;
            if (paint_screen_to_px(mx, my, ox, oy, vw, vh, &px, &py)) {
                int col = paint_eraser ? 0 : paint_col;
                int lastx = px, lasty = py, has_last = 1;
                pt_dot(px, py, col, paint_size);
                ms_click_x = -1;
                for (;;) {
                    input_poll();
                    int nx, ny;
                    int inside = paint_screen_to_px(ms_x, ms_y, ox, oy, vw, vh, &nx, &ny);
                    int moved = 0;
                    if (inside) {
                        if (!has_last) { lastx = nx; lasty = ny; has_last = 1; }
                        else if (nx != lastx || ny != lasty) {
                            pt_line(lastx, lasty, nx, ny, col, paint_size);
                            lastx = nx; lasty = ny; moved = 1;
                        }
                    } else if (has_last) {
                        has_last = 0;
                    }
                    if (moved && wm_active) paint_live_redraw(p, wx, wy, ww, wh, title);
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
        if (ev == 'c' || ev == 'C') {
            for (int y = 0; y < paint_h; y++)
                for (int x = 0; x < paint_w; x++) paint_px[y * PT_MAX_W + x] = 0;
            paint_msg[0] = 0; continue;
        }
        if (ev == 'e' || ev == 'E') { paint_eraser = !paint_eraser; continue; }
        if (ev == 'b' || ev == 'B') { paint_eraser = 0; continue; }
        if (ev == '1') { paint_size = 4; continue; }
        if (ev == '2') { paint_size = 8; continue; }
        if (ev == '3') { paint_size = 14; continue; }
        if (ev == '+' || ev == '=') { if (paint_zoom_i < 6) paint_zoom_i++; paint_pan_x = paint_pan_y = 0; continue; }
        if (ev == '-' || ev == '_') { if (paint_zoom_i > 0) paint_zoom_i--; paint_pan_x = paint_pan_y = 0; continue; }
        if (ev == K_LEFT) { paint_pan_x += 24; continue; }
        if (ev == K_RIGHT) { paint_pan_x -= 24; continue; }
        if (ev == K_UP) { paint_pan_y += 24; continue; }
        if (ev == K_DOWN) { paint_pan_y -= 24; continue; }
    }
    proc_app_end(tp);
    ui_close_reset();
    ui_drag_reset();
}

/* ---- BMP image viewer (opened when double-clicking a .bmp on the desktop/files) ---- */
typedef struct {
    const u8 *d;
    u32 sz, pixoff, rowbytes;
    int w, h, bpp, topdown, pal_n;
    u32 pal[256];
    int ok;
} BmpInfo;
static u16 bv_rd16(const u8 *p) { return (u16)(p[0] | ((u16)p[1] << 8)); }
static u32 bv_rd32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static int bv_rd32s(const u8 *p) { return (int)bv_rd32(p); }
static int bv_parse(int fi, BmpInfo *b) {
    k_memset(b, 0, sizeof(*b));
    if (fi <= 0 || fi >= ramfs_n || ramfs[fi].is_dir) return 0;
    int sz = ramfs[fi].size;
    if (sz < 54) return 0;
    const u8 *d = (const u8 *)ramfs[fi].data;
    if (d[0] != 'B' || d[1] != 'M') return 0;
    b->d = d; b->sz = (u32)sz;
    u32 pixoff = bv_rd32(d + 10);
    u32 dib = bv_rd32(d + 14);
    if (dib < 40 || dib > (u32)sz - 14) return 0;
    int w = bv_rd32s(d + 18), h = bv_rd32s(d + 22);
    int topdown = 0;
    if (h < 0) { topdown = 1; h = -h; }
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return 0;
    int bpp = (int)bv_rd16(d + 28);
    u32 comp = bv_rd32(d + 30);
    if (!(bpp == 1 || bpp == 4 || bpp == 8 || bpp == 24 || bpp == 32)) return 0;
    if (comp != 0 && !(bpp == 32 && comp == 3)) return 0;
    u32 rowbytes = (u32)(((u64)w * (u32)bpp + 31) / 32 * 4);
    if (pixoff < 14 + dib || pixoff > (u32)sz) return 0;
    if ((u64)rowbytes * (u32)h > (u64)sz - pixoff) return 0;
    int pn = 0;
    if (bpp <= 8) {
        u32 cp = bv_rd32(d + 46);
        if (cp == 0) cp = (u32)1 << bpp;
        if (cp > 256) cp = 256;
        u32 poff = 14 + dib;
        if ((u64)poff + (u64)cp * 4 > (u64)sz) return 0;
        for (u32 i = 0; i < cp; i++) {
            const u8 *q = d + poff + i * 4;
            b->pal[i] = (u32)q[0] | ((u32)q[1] << 8) | ((u32)q[2] << 16);  /* BGR -> 0xRRGGBB */
        }
        pn = (int)cp;
    }
    b->pixoff = pixoff; b->rowbytes = rowbytes; b->w = w; b->h = h;
    b->bpp = bpp; b->topdown = topdown; b->pal_n = pn; b->ok = 1;
    return 1;
}
static u32 bv_px(const BmpInfo *b, int x, int y) {
    int sy = b->topdown ? y : (b->h - 1 - y);
    const u8 *row = b->d + b->pixoff + (u32)sy * b->rowbytes;
    u32 idx;
    if (b->bpp == 24) return (u32)row[x * 3] | ((u32)row[x * 3 + 1] << 8) | ((u32)row[x * 3 + 2] << 16);
    if (b->bpp == 32) return (u32)row[x * 4] | ((u32)row[x * 4 + 1] << 8) | ((u32)row[x * 4 + 2] << 16);
    if (b->bpp == 8) idx = row[x];
    else if (b->bpp == 4) { u8 v = row[x >> 1]; idx = (x & 1) ? (v & 15u) : (v >> 4); }
    else { u8 v = row[x >> 3]; idx = (v >> (7 - (x & 7))) & 1u; }
    if ((int)idx < b->pal_n) return b->pal[idx];
    return 0xFFFFFF;
}
static void bmp_draw_image(const BmpInfo *b, int ox, int oy, int vw, int vh, int zi, int *pan_x, int *pan_y, const Pal *p) {
    int z = paint_zooms[zi];
    int sw = b->w * z / 100, sh = b->h * z / 100;
    if (sw < 1) sw = 1; if (sh < 1) sh = 1;
    if (sw <= vw) *pan_x = 0;
    else {
        int base = (vw - sw) / 2, pmin = (vw - sw) - base, pmax = -base;
        if (*pan_x < pmin) *pan_x = pmin; if (*pan_x > pmax) *pan_x = pmax;
    }
    if (sh <= vh) *pan_y = 0;
    else {
        int base = (vh - sh) / 2, pmin = (vh - sh) - base, pmax = -base;
        if (*pan_y < pmin) *pan_y = pmin; if (*pan_y > pmax) *pan_y = pmax;
    }
    g_round(ox - 3, oy - 3, vw + 6, vh + 6, 8, mixc(p->accent, p->panel, 120));
    g_fill(ox, oy, vw, vh, mixc(p->panel, 0x000000, 70));
    int dx = ox + (vw - sw) / 2 + *pan_x, dy = oy + (vh - sh) / 2 + *pan_y;
    int cx0 = ox, cy0 = oy, cx1 = ox + vw, cy1 = oy + vh;
    if (z >= 100) {
        int sc = z / 100;
        int sx0 = 0, sy0 = 0, sx1 = b->w, sy1 = b->h;
        if (dx < cx0) { int d0 = cx0 - dx; sx0 = (d0 + sc - 1) / sc; }
        if (dy < cy0) { int d0 = cy0 - dy; sy0 = (d0 + sc - 1) / sc; }
        if (dx + b->w * sc > cx1) { int d0 = cx1 - dx; sx1 = d0 / sc; if (sx1 > b->w) sx1 = b->w; }
        if (dy + b->h * sc > cy1) { int d0 = cy1 - dy; sy1 = d0 / sc; if (sy1 > b->h) sy1 = b->h; }
        if (sx0 < 0) sx0 = 0; if (sy0 < 0) sy0 = 0;
        if (sx1 > b->w) sx1 = b->w; if (sy1 > b->h) sy1 = b->h;
        for (int sy = sy0; sy < sy1; sy++) {
            int py = dy + sy * sc, ph = sc;
            if (py < cy0) { ph -= cy0 - py; py = cy0; }
            if (py + ph > cy1) ph = cy1 - py;
            if (ph <= 0) continue;
            int px = sx0;
            while (px < sx1) {
                u32 c = bv_px(b, px, sy);
                int x2 = px + 1;
                while (x2 < sx1 && bv_px(b, x2, sy) == c) x2++;
                int x0 = dx + px * sc, x1 = dx + x2 * sc;
                if (x0 < cx0) x0 = cx0; if (x1 > cx1) x1 = cx1;
                if (x1 > x0) g_fill(x0, py, x1 - x0, ph, c);
                px = x2;
            }
        }
    } else {
        for (int vy = 0; vy < vh; vy++) {
            int ry = oy + vy - dy;
            if (ry < 0) continue;
            int sy = ry * z / 100;
            if (sy >= b->h) continue;
            int vx = 0;
            while (vx < vw) {
                int rx = ox + vx - dx;
                if (rx < 0) { vx += -rx; if (vx >= vw) break; continue; }
                int sx = rx * z / 100;
                if (sx >= b->w) break;
                u32 c = bv_px(b, sx, sy);
                int nx = dx + (sx + 1) * 100 / z - ox;
                if (nx <= vx) nx = vx + 1;
                if (nx > vw) nx = vw;
                g_fill(ox + vx, oy + vy, nx - vx, 1, c);
                vx = nx;
            }
        }
    }
}
static void app_bmp_view(int fi) {
    BmpInfo b;
    int valid = bv_parse(fi, &b);
    int zi = 2, pan_x = 0, pan_y = 0;
    char title[64];
    app_title_cat(title, 64, "图片 - ", (fi > 0 && fi < ramfs_n) ? ramfs[fi].name : "BMP");
    int tp = proc_app_start("viewer", "图片查看器", 64);
    int done = 0;
    while (!done) {
        const Pal *p = pal();
        int wx = win_x, wy = win_y, ww = win_w, wh = win_h, bx, by;
        mouse_hide();
        ui_window(wx, wy, ww, wh, title, &bx, &by);
        int aw = ww - 56, ah = wh - 62 - 32;
        int ox = bx, oy = by + 26;
        int vw = aw, vh = ah - 26;
        if (vw < 80) vw = 80; if (vh < 60) vh = 60;
        if (valid) {
            const char *fn = (fi > 0 && fi < ramfs_n) ? ramfs[fi].name : "";
            g_text(bx, by, fn, p->accent);
            char inf[64]; int k = 0;
            pt_sappnum(inf, &k, b.w); pt_sappend(inf, &k, "x"); pt_sappnum(inf, &k, b.h);
            pt_sappend(inf, &k, "  "); pt_sappnum(inf, &k, b.bpp); pt_sappend(inf, &k, "bpp  ");
            pt_sappend(inf, &k, paint_zoom_names[zi]);
            draw_clip(bx + 180, by, inf, aw - 180, p->dim);
        } else {
            g_text(bx, by, "不是有效的 BMP 图片", p->warn);
        }
        if (valid) bmp_draw_image(&b, ox, oy, vw, vh, zi, &pan_x, &pan_y, p);
        else g_fill(ox, oy, vw, vh, mixc(p->panel, 0x000000, 70));
        ui_hint(bx, wy + wh - 28, "+/- 缩放 | 方向键平移 | Esc 关闭");
        mouse_show();
        int ev = ui_get_event();
        if (ev == EV_DRAG || ev == EV_RESIZE) continue;
        if (ev == EV_CLICK) {
            int mx = ui_click_x, my = ui_click_y, btn = ms_click_btn;
            if (!(btn & 1)) continue;
            if (ui_close_hit(mx, my)) { done = 1; continue; }
            if (valid) {
                int zby = by - 2, zbh = 24;
                if (mx >= bx + aw - 58 && mx < bx + aw - 34 && my >= zby && my < zby + zbh) {
                    if (zi > 0) zi--; pan_x = pan_y = 0;
                } else if (mx >= bx + aw - 30 && mx < bx + aw - 6 && my >= zby && my < zby + zbh) {
                    if (zi < 6) zi++; pan_x = pan_y = 0;
                }
            }
            continue;
        }
        if (ev == 27) { done = 1; continue; }
        if (!valid) continue;
        if (ev == '+' || ev == '=') { if (zi < 6) zi++; pan_x = pan_y = 0; }
        else if (ev == '-' || ev == '_') { if (zi > 0) zi--; pan_x = pan_y = 0; }
        else if (ev == K_LEFT) pan_x += 24;
        else if (ev == K_RIGHT) pan_x -= 24;
        else if (ev == K_UP) pan_y += 24;
        else if (ev == K_DOWN) pan_y -= 24;
    }
    proc_app_end(tp);
    ui_close_reset();
    ui_drag_reset();
}

#endif