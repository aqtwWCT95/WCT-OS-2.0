/* WCT OS 2.0 - built-in Linux GUI demo (static Linux ELF64, framebuffer + evdev ABI)
 * No libc: talks only to Linux syscalls provided by the native WCT Linux ABI layer.
 * /dev/fb0 (mmap XRGB8888 + FBIOGET_VSCREENINFO) + /dev/input/event0/1 (input_event). */
typedef unsigned long long u64;
typedef long long i64;
typedef unsigned int u32;
typedef int i32;
typedef unsigned short u16;
typedef unsigned char u8;

extern i64 lx_syscall6(i64 n, i64 a1, i64 a2, i64 a3, i64 a4, i64 a5, i64 a6);
static i64 sys_open(const char *p, i64 fl) { return lx_syscall6(2, (i64)p, fl, 0, 0, 0, 0); }
static i64 sys_close(i64 fd) { return lx_syscall6(3, fd, 0, 0, 0, 0, 0); }
static i64 sys_read(i64 fd, void *b, u64 n) { return lx_syscall6(0, fd, (i64)b, (i64)n, 0, 0, 0); }
static i64 sys_ioctl(i64 fd, u64 req, void *arg) { return lx_syscall6(16, fd, (i64)req, (i64)arg, 0, 0, 0); }
static i64 sys_mmap(void *addr, u64 len, i64 prot, i64 flags, i64 fd, u64 off) {
    return lx_syscall6(9, (i64)addr, (i64)len, prot, flags, fd, (i64)off);
}
static i64 sys_clock_gettime(i64 clk, void *ts) { return lx_syscall6(228, clk, (i64)ts, 0, 0, 0, 0); }
static i64 sys_nanosleep(i64 sec, i64 nsec) {
    i64 ts[2]; ts[0] = sec; ts[1] = nsec;
    return lx_syscall6(35, (i64)ts, 0, 0, 0, 0, 0);
}

void *memset(void *d, int c, u64 n) { u8 *p = (u8 *)d; while (n--) *p++ = (u8)c; return d; }
void *memcpy(void *d, const void *s, u64 n) { u8 *a = (u8 *)d; const u8 *b = (const u8 *)s; while (n--) *a++ = *b++; return d; }

#include "../../kernel/font8x16.h"

/* ---------- Linux ABI structs ---------- */
struct input_event { i64 sec, usec; u16 type, code; i32 value; };
struct fb_var { u32 xres, yres, xres_virtual, yres_virtual, xoffset, yoffset, bpp, grayscale; u32 extra[40]; };
struct timespec { i64 sec, nsec; };

#define EV_SYN 0
#define EV_KEY 1
#define EV_REL 2
#define REL_X 0
#define REL_Y 1
#define REL_WHEEL 8
#define BTN_LEFT 272
#define BTN_RIGHT 273
#define BTN_MIDDLE 274
#define KEY_ESC 1
#define KEY_1 2
#define KEY_2 3
#define KEY_3 4
#define KEY_TAB 15
#define KEY_C 46

#define O_RDWR 2
#define O_NONBLOCK 0x800
#define PROT_RW 3
#define MAP_SHARED 1
#define FBIOGET_VSCREENINFO 0x4600
#define FBIOPAN_DISPLAY 0x4606

/* ---------- colors ---------- */
#define COL(r,g,b) ((((u32)(r)) << 16) | (((u32)(g)) << 8) | ((u32)(b)))
#define C_TEXT   0xF5F2FB
#define C_DIM    0xA79FBC
#define C_ACCENT 0xE07A3F
#define C_GREEN  0x2ECC71
#define C_RED    0xE74C3C
#define C_YELLOW 0xF1C40F
#define C_PURPLE 0x8C6AE8
#define C_CARD   0x221E35
#define C_WIN    0x181526
#define C_TITLE  0x272138
#define C_LINE   0x443A66
#define C_BG1    0x1B1030
#define C_BG2    0x4A235F

/* ---------- framebuffer ---------- */
static u32 *fb;
static int W, H;
static int fb_fd = -1, kbd_fd = -1, mouse_fd = -1;

static inline u32 mixc(u32 a, u32 b, int t) {
    if (t < 0) t = 0; if (t > 255) t = 255;
    int ar = (int)((a >> 16) & 255), ag = (int)((a >> 8) & 255), ab = (int)(a & 255);
    int br = (int)((b >> 16) & 255), bg = (int)((b >> 8) & 255), bb = (int)(b & 255);
    return COL((ar * (255 - t) + br * t) / 255, (ag * (255 - t) + bg * t) / 255, (ab * (255 - t) + bb * t) / 255);
}
static int isqrt(int v) {
    if (v <= 0) return 0;
    int x = v; if (x > 46340) x = 46340;
    for (int i = 0; i < 18; i++) { int nx = (x + v / x) >> 1; if (nx >= x) break; x = nx; }
    return x;
}
static void fill_rect(int x, int y, int w, int h, u32 c) {
    if (w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    if (w <= 0 || h <= 0) return;
    for (int j = 0; j < h; j++) {
        u32 *row = fb + (y + j) * W + x;
        for (int i = 0; i < w; i++) row[i] = c;
    }
}
static void blend_pix(int x, int y, u32 c, int a) {
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    u32 d = fb[y * W + x];
    fb[y * W + x] = mixc(d, c, a);
}
static void fill_circle(int cx, int cy, int r, u32 c) {
    if (r <= 0) return;
    for (int dy = -r; dy <= r; dy++) {
        int dx = isqrt(r * r - dy * dy);
        fill_rect(cx - dx, cy + dy, 2 * dx + 1, 1, c);
    }
}
static void blend_circle(int cx, int cy, int r, u32 c, int a) {
    if (r <= 0) return;
    for (int dy = -r; dy <= r; dy++) {
        int yy = cy + dy; if (yy < 0 || yy >= H) continue;
        int dx = isqrt(r * r - dy * dy);
        int x0 = cx - dx, x1 = cx + dx;
        if (x0 < 0) x0 = 0; if (x1 >= W) x1 = W - 1;
        for (int x = x0; x <= x1; x++) blend_pix(x, yy, c, a);
    }
}
static void fill_round(int x, int y, int w, int h, int r, u32 c) {
    if (w <= 0 || h <= 0) return;
    if (r * 2 > w) r = w / 2; if (r * 2 > h) r = h / 2;
    if (r <= 0) { fill_rect(x, y, w, h, c); return; }
    for (int j = 0; j < h; j++) {
        int inset = 0;
        if (j < r) { int d = r - j; inset = r - isqrt(r * r - d * d); }
        else if (j >= h - r) { int d = j - (h - r) + 1; inset = r - isqrt(r * r - d * d); }
        fill_rect(x + inset, y + j, w - 2 * inset, 1, c);
    }
}
static void draw_line_raw(int x0, int y0, int x1, int y1, u32 c, int th) {
    int dx = x1 - x0; if (dx < 0) dx = -dx;
    int dy = y1 - y0; if (dy < 0) dy = -dy;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx - dy;
    for (;;) {
        if (th <= 1) fill_rect(x0, y0, 1, 1, c); else fill_rect(x0 - th / 2, y0 - th / 2, th, th, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
}

/* ---------- text ---------- */
static void draw_char(int x, int y, int ch, u32 c, int sc) {
    if (ch < 32 || ch > 126) return;
    const u8 *g = font8x16[ch - 32];
    for (int r = 0; r < 16; r++) {
        u8 bits = g[r];
        if (!bits) continue;
        for (int col = 0; col < 8; col++) if (bits & (0x80 >> col)) {
            if (sc <= 1) fill_rect(x + col, y + r, 1, 1, c);
            else fill_rect(x + col * sc, y + r * sc, sc, sc, c);
        }
    }
}
static int text_w(const char *s, int sc) { int n = 0; while (s[n]) n++; return n * 8 * sc; }
static void draw_text(int x, int y, const char *s, u32 c, int sc) {
    int cx = x;
    while (*s) { draw_char(cx, y, (u8)*s, c, sc); cx += 8 * sc; s++; }
}
static void draw_text_c(int cx, int y, const char *s, u32 c, int sc) {
    draw_text(cx - text_w(s, sc) / 2, y, s, c, sc);
}

/* ---------- UI state ---------- */
struct Rect { int x, y, w, h; };
static int in_rect(const struct Rect *r, int x, int y) { return x >= r->x && y >= r->y && x < r->x + r->w && y < r->y + r->h; }

#define APP_ABOUT 0
#define APP_PAINT 1
#define APP_MOTION 2
static int active_app = 0;
static int win_x = 140, win_y = 90, win_w = 1000, win_h = 560;
static int close_cx, close_cy;
static struct Rect dock_rect[4];
static int dock_x = 14, dock_y = 58;
static struct Rect btn_open, btn_motion, btn_exit;
static struct Rect canvas_rect, pal_rect[8], size_rect[3], clear_rect;
static struct Rect motion_rect;

static int mx, my;              /* app-tracked evdev relative pointer (matches kernel cursor) */
static int mouse_down;
static int dragging, drag_dx, drag_dy;
static int painting, last_px, last_py;
static int quit;

/* palette / strokes */
static const u32 pal_colors[8] = { 0x1F2937, 0xE74C3C, 0xF39C12, 0xF1C40F, 0x2ECC71, 0x3498DB, 0x9B59B6, 0xFFFFFF };
static const int brush_radii[3] = { 1, 2, 4 };
static int cur_color = 0, cur_size = 1;
struct Stroke { short x0, y0, x1, y1; u8 ci, sz; u8 pad[2]; };
#define MAX_STROKES 8000
static struct Stroke strokes[MAX_STROKES];
static int nstrokes;

/* bouncing balls (motion page) */
struct Ball { int x, y, vx, vy, r; u32 c; };
static struct Ball balls[6];
static int balls_ready, motion_w, motion_h;

static i64 cur_sec;

static void fb_flush_rect(int x, int y, int w, int h) {
    if (fb_fd < 0) return;
    int r[4]; r[0] = x; r[1] = y; r[2] = w; r[3] = h;
    sys_ioctl(fb_fd, 0x40105701, r);   /* WCTFB_FLUSH_RECT */
}
static void fb_flush(void) { fb_flush_rect(0, 0, W, H); }

/* ---------- background / chrome ---------- */
static void draw_background(void) {
    for (int y = 0; y < H; y++) {
        u32 c = mixc(C_BG1, C_BG2, y * 255 / (H > 1 ? H - 1 : 1));
        fill_rect(0, y, W, 1, c);
    }
    blend_circle(W - 130, 90, 230, COL(70, 200, 230), 18);
    blend_circle(80, H - 40, 190, COL(240, 140, 70), 16);
}
static void draw_clock(void) {
    char t[12]; int s = (int)(cur_sec % 86400); if (s < 0) s = 0;
    int hh = s / 3600, mm = (s / 60) % 60, ss = s % 60;
    t[0] = (char)('0' + hh / 10); t[1] = (char)('0' + hh % 10); t[2] = ':';
    t[3] = (char)('0' + mm / 10); t[4] = (char)('0' + mm % 10); t[5] = ':';
    t[6] = (char)('0' + ss / 10); t[7] = (char)('0' + ss % 10); t[8] = 0;
    fill_rect(W - 92, 0, 92, 30, COL(18, 14, 30));
    draw_text(W - 80, 7, t, C_TEXT, 1);
}
static void draw_topbar(void) {
    fill_rect(0, 0, W, 30, COL(18, 14, 30));
    fill_rect(0, 30, W, 1, COL(95, 62, 125));
    fill_circle(18, 15, 4, C_ACCENT);
    draw_text(30, 7, "Activities", C_TEXT, 1);
    draw_text_c(W / 2, 7, "WCT OS 2.0  |  LINUX GUI RUNTIME", C_DIM, 1);
    draw_clock();
}
static const u32 dock_cols[4] = { 0x1A8FA6, 0xE07A3F, 0x7C5CE0, 0xC0392B };
static const char *dock_syms[4] = { "i", "P", "M", "X" };
static void draw_dock(void) {
    int panel_h = 4 * 64 + 14;
    fill_round(dock_x - 2, dock_y - 4, 72, panel_h, 16, COL(24, 20, 38));
    for (int i = 0; i < 4; i++) {
        int ix = dock_x + 6, iy = dock_y + 4 + i * 64;
        dock_rect[i].x = ix; dock_rect[i].y = iy; dock_rect[i].w = 54; dock_rect[i].h = 54;
        fill_round(ix, iy, 54, 54, 15, dock_cols[i]);
        draw_text_c(ix + 27, iy + 19, dock_syms[i], 0xFFFFFF, 2);
        if ((i == 0 && active_app == APP_ABOUT) || (i == 1 && active_app == APP_PAINT) || (i == 2 && active_app == APP_MOTION))
            fill_circle(dock_x - 1, iy + 27, 3, C_ACCENT);
    }
}
static const char *page_titles[3] = { "WCT LINUX GUI  -  ABOUT", "WCT LINUX GUI  -  PAINT", "WCT LINUX GUI  -  MOTION" };
static void draw_window_chrome(void) {
    fill_round(win_x + 8, win_y + 10, win_w, win_h, 16, COL(11, 8, 20));
    fill_round(win_x - 1, win_y - 1, win_w + 2, win_h + 2, 16, COL(96, 74, 138));
    fill_round(win_x, win_y, win_w, win_h, 15, C_WIN);
    fill_round(win_x, win_y, win_w, 46, 15, C_TITLE);
    fill_rect(win_x, win_y + 30, win_w, 16, C_TITLE);
    fill_rect(win_x + 1, win_y + 45, win_w - 2, 1, C_LINE);
    close_cx = win_x + 24; close_cy = win_y + 23;
    fill_circle(win_x + 24, win_y + 23, 7, COL(255, 95, 87));
    fill_circle(win_x + 47, win_y + 23, 7, COL(254, 188, 46));
    fill_circle(win_x + 70, win_y + 23, 7, COL(40, 200, 64));
    draw_line_raw(close_cx - 3, close_cy - 3, close_cx + 3, close_cy + 3, COL(90, 15, 10), 1);
    draw_line_raw(close_cx + 3, close_cy - 3, close_cx - 3, close_cy + 3, COL(90, 15, 10), 1);
    draw_text_c(win_x + win_w / 2, win_y + 15, page_titles[active_app], C_TEXT, 1);
}
static void draw_button(const struct Rect *r, const char *label, u32 bg, u32 fg) {
    fill_round(r->x, r->y, r->w, r->h, 10, bg);
    draw_text_c(r->x + r->w / 2, r->y + (r->h - 16) / 2, label, fg, 1);
}

/* ---------- About page ---------- */
static void draw_card(int x, int y, int w, int h, const char *label, const char *value, const char *sub, u32 accent) {
    fill_round(x, y, w, h, 12, C_CARD);
    fill_rect(x + 16, y + 14, 26, 3, accent);
    draw_text(x + 16, y + 24, label, C_DIM, 1);
    draw_text(x + 16, y + 44, value, C_TEXT, 2);
    draw_text(x + 16, y + 74, sub, C_DIM, 1);
}
static void draw_about(void) {
    int x = win_x + 36, y = win_y + 64;
    draw_text(x, y, "LINUX GUI ON WCT OS", C_TEXT, 2);
    draw_text(x, y + 38, "A static Linux ELF64 binary is running on the native WCT Linux ABI", C_DIM, 1);
    fill_round(x, y + 62, 288, 24, 12, COL(20, 64, 44));
    fill_circle(x + 14, y + 74, 4, C_GREEN);
    draw_text(x + 26, y + 66, "RUNNING  :  /dev/fb0 + evdev HID", COL(190, 242, 208), 1);

    int cw = (win_w - 72 - 32) / 3;
    int cy = y + 104;
    char res[24]; int rp = 0;
    int vals[2]; vals[0] = W; vals[1] = H;
    for (int k = 0; k < 2; k++) {
        char tmp[12]; int tn = 0, v = vals[k];
        if (v == 0) tmp[tn++] = '0';
        while (v > 0) { tmp[tn++] = (char)('0' + v % 10); v /= 10; }
        while (tn > 0) res[rp++] = tmp[--tn];
        if (k == 0) { res[rp++] = ' '; res[rp++] = 'x'; res[rp++] = ' '; }
    }
    res[rp] = 0;
    draw_card(x, cy, cw, 92, "DISPLAY", res, "32-bit XRGB8888", C_ACCENT);
    draw_card(x + cw + 16, cy, cw, 92, "INPUT", "evdev", "keyboard + mouse", C_PURPLE);
    draw_card(x + (cw + 16) * 2, cy, cw, 92, "RUNTIME", "Linux ABI", "ELF64 static binary", C_GREEN);

    const char *lines[5] = {
        "/dev/fb0 mmap() -> linear framebuffer, flushed to the WCT compositor",
        "/dev/input/event0  keyboard  EV_KEY + EV_SYN input_event records",
        "/dev/input/event1  mouse     EV_REL + BTN_LEFT / BTN_RIGHT",
        "ioctl(FBIOGET_VSCREENINFO) reports the live boot resolution",
        "Drag the title bar to move this Linux window; ESC returns to WCT desktop"
    };
    int by = cy + 118;
    for (int i = 0; i < 5; i++) {
        fill_circle(x + 5, by + i * 25 + 8, 3, (i & 1) ? C_ACCENT : C_PURPLE);
        draw_text(x + 20, by + i * 25, lines[i], C_TEXT, 1);
    }
    int bw = (win_w - 72 - 28) / 3; if (bw > 220) bw = 220;
    int bh = 38, byy = win_y + win_h - 62;
    btn_open.x = x; btn_open.y = byy; btn_open.w = bw; btn_open.h = bh;
    btn_motion.x = x + bw + 14; btn_motion.y = byy; btn_motion.w = bw; btn_motion.h = bh;
    btn_exit.x = x + (bw + 14) * 2; btn_exit.y = byy; btn_exit.w = bw; btn_exit.h = bh;
    draw_button(&btn_open, "OPEN PAINT", C_ACCENT, 0xFFFFFF);
    draw_button(&btn_motion, "MOTION DEMO", COL(70, 110, 220), 0xFFFFFF);
    draw_button(&btn_exit, "EXIT TO WCT", COL(54, 47, 78), C_TEXT);
}

/* ---------- Paint page ---------- */
static void paint_stamp_local(int local_x, int local_y, int ci, int sz) {
    int cx = canvas_rect.x + local_x, cy = canvas_rect.y + local_y;
    u32 c = pal_colors[ci];
    int r = brush_radii[sz];
    /* clip brush to canvas */
    for (int dy = -r; dy <= r; dy++) {
        int yy = cy + dy; if (yy < canvas_rect.y || yy >= canvas_rect.y + canvas_rect.h) continue;
        int dx = isqrt(r * r - dy * dy);
        int x0 = cx - dx, x1 = cx + dx;
        if (x0 < canvas_rect.x) x0 = canvas_rect.x;
        if (x1 >= canvas_rect.x + canvas_rect.w) x1 = canvas_rect.x + canvas_rect.w - 1;
        for (int xx = x0; xx <= x1; xx++) fb[yy * W + xx] = c;
    }
}
static void paint_draw_stroke(const struct Stroke *s) {
    int x0 = s->x0, y0 = s->y0, x1 = s->x1, y1 = s->y1;
    int dx = x1 - x0; if (dx < 0) dx = -dx;
    int dy = y1 - y0; if (dy < 0) dy = -dy;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx - dy;
    for (;;) {
        paint_stamp_local(x0, y0, s->ci, s->sz);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
    /* partial flush: only the dirty bounding box of this stroke */
    int rad = brush_radii[s->sz] + 2;
    int bx0 = (s->x0 < s->x1 ? s->x0 : s->x1) - rad;
    int by0 = (s->y0 < s->y1 ? s->y0 : s->y1) - rad;
    int bx1 = (s->x0 > s->x1 ? s->x0 : s->x1) + rad;
    int by1 = (s->y0 > s->y1 ? s->y0 : s->y1) + rad;
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    if (bx1 >= canvas_rect.w) bx1 = canvas_rect.w - 1;
    if (by1 >= canvas_rect.h) by1 = canvas_rect.h - 1;
    if (bx1 >= bx0 && by1 >= by0)
        fb_flush_rect(canvas_rect.x + bx0, canvas_rect.y + by0, bx1 - bx0 + 1, by1 - by0 + 1);
}
static void draw_paint(void) {
    int x = win_x + 36, y = win_y + 62;
    draw_text(x, y, "PAINT", C_TEXT, 2);
    draw_text(x + 120, y + 14, "Left drag: draw  |  C: clear  |  ESC: exit", C_DIM, 1);

    int ty = win_y + 106;
    for (int i = 0; i < 8; i++) {
        pal_rect[i].x = x + i * 32; pal_rect[i].y = ty; pal_rect[i].w = 24; pal_rect[i].h = 24;
        fill_round(pal_rect[i].x, pal_rect[i].y, 24, 24, 7, pal_colors[i]);
        if (i == cur_color) {
            fill_rect(pal_rect[i].x - 2, pal_rect[i].y - 2, 28, 2, C_TEXT);
            fill_rect(pal_rect[i].x - 2, pal_rect[i].y + 24, 28, 2, C_TEXT);
            fill_rect(pal_rect[i].x - 2, pal_rect[i].y - 2, 2, 28, C_TEXT);
            fill_rect(pal_rect[i].x + 24, pal_rect[i].y - 2, 2, 28, C_TEXT);
        }
    }
    const char *szlab[3] = { "S", "M", "L" };
    int sx0 = x + 8 * 32 + 20;
    for (int i = 0; i < 3; i++) {
        size_rect[i].x = sx0 + i * 36; size_rect[i].y = ty; size_rect[i].w = 30; size_rect[i].h = 24;
        fill_round(size_rect[i].x, size_rect[i].y, 30, 24, 7, i == cur_size ? C_PURPLE : COL(50, 44, 72));
        draw_text_c(size_rect[i].x + 15, size_rect[i].y + 4, szlab[i], 0xFFFFFF, 1);
    }
    clear_rect.x = win_x + win_w - 36 - 92; clear_rect.y = ty; clear_rect.w = 92; clear_rect.h = 24;
    fill_round(clear_rect.x, clear_rect.y, 92, 24, 7, COL(110, 42, 48));
    draw_text_c(clear_rect.x + 46, clear_rect.y + 4, "CLEAR", 0xFFD9D9, 1);

    canvas_rect.x = x; canvas_rect.y = win_y + 146; canvas_rect.w = win_w - 72; canvas_rect.h = win_h - 146 - 42;
    if (canvas_rect.h < 120) canvas_rect.h = 120;
    fill_round(canvas_rect.x - 2, canvas_rect.y - 2, canvas_rect.w + 4, canvas_rect.h + 4, 6, COL(92, 78, 128));
    fill_rect(canvas_rect.x, canvas_rect.y, canvas_rect.w, canvas_rect.h, COL(247, 243, 234));
    for (int i = 0; i < nstrokes; i++) paint_draw_stroke(&strokes[i]);
    draw_text(x, win_y + win_h - 30, "Strokes are kept in app memory and replayed when the Linux window is moved.", C_DIM, 1);
}

/* ---------- Motion page ---------- */
static void motion_prepare(void) {
    struct Rect r;
    r.x = win_x + 36; r.y = win_y + 106; r.w = win_w - 72; r.h = win_h - 106 - 44;
    if (r.h < 140) r.h = 140;
    motion_rect = r;
    if (!balls_ready || motion_w != r.w || motion_h != r.h) {
        motion_w = r.w; motion_h = r.h;
        for (int i = 0; i < 6; i++) {
            int rad = 12 + (i * 3) % 10;
            balls[i].r = rad;
            balls[i].x = 40 + (i * 97) % (r.w - 80);
            balls[i].y = 50 + (i * 53) % (r.h - 90);
            balls[i].vx = (i & 1) ? 3 + i : -(2 + i);
            balls[i].vy = (i & 2) ? 2 + (i & 1) : -(3 + (i % 3));
            u32 cols[6] = { 0xE74C3C, 0xF39C12, 0xF1C40F, 0x2ECC71, 0x3498DB, 0x9B59B6 };
            balls[i].c = cols[i];
        }
        balls_ready = 1;
    }
}
static void motion_update(void) {
    for (int i = 0; i < 6; i++) {
        balls[i].x += balls[i].vx; balls[i].y += balls[i].vy;
        int r = balls[i].r;
        if (balls[i].x < r + 4) { balls[i].x = r + 4; balls[i].vx = -balls[i].vx; }
        if (balls[i].x > motion_w - r - 4) { balls[i].x = motion_w - r - 4; balls[i].vx = -balls[i].vx; }
        if (balls[i].y < r + 34) { balls[i].y = r + 34; balls[i].vy = -balls[i].vy; }
        if (balls[i].y > motion_h - r - 4) { balls[i].y = motion_h - r - 4; balls[i].vy = -balls[i].vy; }
    }
}
static void draw_motion_static(void) {
    struct Rect r = motion_rect;
    fill_rect(r.x, r.y, r.w, r.h, COL(12, 17, 34));
    fill_rect(r.x, r.y, r.w, 1, COL(80, 66, 120));
    fill_rect(r.x, r.y + r.h - 1, r.w, 1, COL(80, 66, 120));
    draw_text(r.x + 14, r.y + 12, "LIVE  |  evdev + fbdev", C_DIM, 1);
    draw_text(r.x + r.w - 180, r.y + 12, "TARGET 60 FPS", C_GREEN, 1);
}
static void draw_ball(int i) {
    struct Rect r = motion_rect;
    int cx = r.x + balls[i].x, cy = r.y + balls[i].y;
    fill_circle(cx, cy, balls[i].r, balls[i].c);
    fill_circle(cx - balls[i].r / 3, cy - balls[i].r / 3, balls[i].r / 3, mixc(balls[i].c, 0xFFFFFF, 130));
}
static void motion_step(void) {
    struct Rect r = motion_rect;
    int ox[6], oy[6];
    /* erase old ball footprints */
    for (int i = 0; i < 6; i++) {
        ox[i] = balls[i].x; oy[i] = balls[i].y;
        int rad = balls[i].r + 2;
        int x0 = r.x + ox[i] - rad, y0 = r.y + oy[i] - rad;
        if (x0 < r.x) x0 = r.x; if (y0 < r.y + 31) y0 = r.y + 31;
        int x1 = r.x + ox[i] + rad + 1, y1 = r.y + oy[i] + rad + 1;
        if (x1 > r.x + r.w) x1 = r.x + r.w; if (y1 > r.y + r.h) y1 = r.y + r.h;
        fill_rect(x0, y0, x1 - x0, y1 - y0, COL(12, 17, 34));
    }
    motion_update();
    for (int i = 0; i < 6; i++) draw_ball(i);
    /* partial flushes: old + new footprint of each ball */
    for (int i = 0; i < 6; i++) {
        int rad = balls[i].r + 2;
        for (int k = 0; k < 2; k++) {
            int bx = k == 0 ? ox[i] : balls[i].x;
            int by = k == 0 ? oy[i] : balls[i].y;
            int x0 = r.x + bx - rad, y0 = r.y + by - rad;
            if (x0 < r.x) x0 = r.x; if (y0 < r.y + 31) y0 = r.y + 31;
            int x1 = r.x + bx + rad + 1, y1 = r.y + by + rad + 1;
            if (x1 > r.x + r.w) x1 = r.x + r.w; if (y1 > r.y + r.h) y1 = r.y + r.h;
            if (x1 > x0 && y1 > y0) fb_flush_rect(x0, y0, x1 - x0, y1 - y0);
        }
    }
}
static void draw_motion_page(void) {
    int x = win_x + 36, y = win_y + 62;
    draw_text(x, y, "MOTION", C_TEXT, 2);
    draw_text(x + 150, y + 14, "Bouncing balls at 60 FPS  |  nanosleep(16 ms) + partial flush", C_DIM, 1);
    motion_prepare();
    draw_motion_static();
    for (int i = 0; i < 6; i++) draw_ball(i);
    draw_text(x, win_y + win_h - 30, "Drag the window while animating; press 1/2/3 to switch pages, ESC exits.", C_DIM, 1);
}

static void full_redraw(void) {
    draw_background();
    draw_topbar();
    draw_dock();
    draw_window_chrome();
    if (active_app == APP_ABOUT) draw_about();
    else if (active_app == APP_PAINT) draw_paint();
    else draw_motion_page();
    fb_flush();
}
static void layout_init(void) {
    win_w = W - 190; if (win_w > 1180) win_w = 1180; if (win_w < 600) win_w = W - 110;
    win_h = H - 150; if (win_h > 680) win_h = 680; if (win_h < 420) win_h = H - 100;
    win_x = 96 + (W - 96 - win_w) / 2;
    win_y = 48 + (H - 48 - win_h) / 2 - 6;
    if (win_x < 90) win_x = 90; if (win_y < 36) win_y = 36;
    if (win_x + win_w > W - 10) win_x = W - 10 - win_w;
    if (win_y + win_h > H - 8) win_y = H - 8 - win_h;
    dock_x = 14; dock_y = 56;
}

/* ---------- input handling ---------- */
static void switch_app(int a) {
    if (a == active_app) return;
    active_app = a;
    full_redraw();
}
static void on_close_click(void) { quit = 1; }
static void on_mouse_press(void) {
    int dx = mx - close_cx, dy = my - close_cy;
    if (dx * dx + dy * dy <= 13 * 13) { on_close_click(); return; }
    for (int i = 0; i < 4; i++) if (in_rect(&dock_rect[i], mx, my)) {
        if (i == 0) switch_app(APP_ABOUT);
        else if (i == 1) switch_app(APP_PAINT);
        else if (i == 2) switch_app(APP_MOTION);
        else quit = 1;
        return;
    }
    if (my >= win_y && my < win_y + 46 && mx >= win_x && mx < win_x + win_w) {
        dragging = 1; drag_dx = mx - win_x; drag_dy = my - win_y; return;
    }
    if (active_app == APP_ABOUT) {
        if (in_rect(&btn_open, mx, my)) { switch_app(APP_PAINT); return; }
        if (in_rect(&btn_motion, mx, my)) { switch_app(APP_MOTION); return; }
        if (in_rect(&btn_exit, mx, my)) { quit = 1; return; }
    } else if (active_app == APP_PAINT) {
        if (in_rect(&clear_rect, mx, my)) { nstrokes = 0; full_redraw(); return; }
        for (int i = 0; i < 8; i++) if (in_rect(&pal_rect[i], mx, my)) { cur_color = i; full_redraw(); return; }
        for (int i = 0; i < 3; i++) if (in_rect(&size_rect[i], mx, my)) { cur_size = i; full_redraw(); return; }
        if (in_rect(&canvas_rect, mx, my)) {
            int lx = mx - canvas_rect.x, ly = my - canvas_rect.y;
            painting = 1; last_px = lx; last_py = ly;
            if (nstrokes < MAX_STROKES) {
                struct Stroke *s = &strokes[nstrokes++];
                s->x0 = s->x1 = (short)lx; s->y0 = s->y1 = (short)ly; s->ci = (u8)cur_color; s->sz = (u8)cur_size;
                paint_draw_stroke(s);
            }
            return;
        }
    }
}
static void on_mouse_move(int oldx, int oldy) {
    if (dragging) {
        int nx = mx - drag_dx, ny = my - drag_dy;
        if (nx < 88) nx = 88; if (nx + win_w > W - 8) nx = W - 8 - win_w;
        if (ny < 34) ny = 34; if (ny + win_h > H - 8) ny = H - 8 - win_h;
        if (nx != win_x || ny != win_y) { win_x = nx; win_y = ny; full_redraw(); }
        return;
    }
    if (painting && active_app == APP_PAINT) {
        if (mx < canvas_rect.x || mx >= canvas_rect.x + canvas_rect.w || my < canvas_rect.y || my >= canvas_rect.y + canvas_rect.h) return;
        int lx = mx - canvas_rect.x, ly = my - canvas_rect.y;
        if (lx != last_px || ly != last_py) {
            if (nstrokes < MAX_STROKES) {
                struct Stroke *s = &strokes[nstrokes++];
                s->x0 = (short)last_px; s->y0 = (short)last_py; s->x1 = (short)lx; s->y1 = (short)ly;
                s->ci = (u8)cur_color; s->sz = (u8)cur_size;
                paint_draw_stroke(s);
            }
            last_px = lx; last_py = ly;
        }
    }
    (void)oldx; (void)oldy;
}
static int syn_ox, syn_oy;
static void on_mouse_event(const struct input_event *e) {
    if (e->type == EV_REL) {
        if (e->code == REL_X) {
            mx += e->value; if (mx < 0) mx = 0; if (mx >= W) mx = W - 1;
        } else if (e->code == REL_Y) {
            my += e->value; if (my < 0) my = 0; if (my >= H) my = H - 1;
        }
    } else if (e->type == EV_SYN) {
        if (mx != syn_ox || my != syn_oy) {
            on_mouse_move(syn_ox, syn_oy);
            syn_ox = mx; syn_oy = my;
        }
    } else if (e->type == EV_KEY) {
        if (e->code == BTN_LEFT) {
            if (e->value == 1) { mouse_down = 1; on_mouse_press(); }
            else if (e->value == 0) { mouse_down = 0; dragging = 0; painting = 0; }
        }
    }
}
static void on_key_event(int code) {
    if (code == KEY_ESC) { quit = 1; return; }
    if (code == KEY_1) { switch_app(APP_ABOUT); return; }
    if (code == KEY_2) { switch_app(APP_PAINT); return; }
    if (code == KEY_3) { switch_app(APP_MOTION); return; }
    if (code == KEY_TAB) { switch_app((active_app + 1) % 3); return; }
    if (code == KEY_C && active_app == APP_PAINT) { nstrokes = 0; full_redraw(); return; }
}

/* ---------- entry ---------- */
void gui_main(void) {
    fb_fd = (int)sys_open("/dev/fb0", O_RDWR);
    if (fb_fd < 0) return;
    struct fb_var var;
    for (u32 i = 0; i < sizeof(var) / 4; i++) ((u32 *)&var)[i] = 0;
    if (sys_ioctl(fb_fd, FBIOGET_VSCREENINFO, &var) < 0) return;
    W = (int)var.xres; H = (int)var.yres;
    if (W < 320 || H < 200 || W > 2560 || H > 1440) return;
    u64 len = (u64)W * (u64)H * 4;
    i64 mp = sys_mmap((void *)0, len, PROT_RW, MAP_SHARED, fb_fd, 0);
    if (mp < 0) return;
    fb = (u32 *)(u64)mp;
    kbd_fd = (int)sys_open("/dev/input/event0", O_NONBLOCK);
    mouse_fd = (int)sys_open("/dev/input/event1", O_NONBLOCK);

    mx = W / 2; my = H / 2;   /* matches the relative-input origin sent by the ABI layer */
    syn_ox = mx; syn_oy = my;
    layout_init();
    struct timespec ts;
    if (sys_clock_gettime(1, &ts) == 0) cur_sec = ts.sec; else cur_sec = 0;
    full_redraw();

    struct input_event ev[24];
    for (;;) {
        if (quit) break;
        if (kbd_fd >= 0) {
            for (;;) {
                i64 n = sys_read(kbd_fd, ev, sizeof(ev));
                if (n < (i64)sizeof(struct input_event)) break;
                int cnt = (int)(n / (i64)sizeof(struct input_event));
                for (int i = 0; i < cnt; i++)
                    if (ev[i].type == EV_KEY && ev[i].value == 1) on_key_event(ev[i].code);
                if (quit) break;
            }
        }
        if (quit) break;
        if (mouse_fd >= 0) {
            for (;;) {
                i64 n = sys_read(mouse_fd, ev, sizeof(ev));
                if (n < (i64)sizeof(struct input_event)) break;
                int cnt = (int)(n / (i64)sizeof(struct input_event));
                for (int i = 0; i < cnt; i++) on_mouse_event(&ev[i]);
                if (quit) break;
            }
        }
        if (quit) break;
        if (sys_clock_gettime(1, &ts) == 0 && ts.sec != cur_sec) { cur_sec = ts.sec; draw_clock(); fb_flush_rect(W - 92, 0, 92, 30); }
        if (active_app == APP_MOTION && !dragging) {
            motion_step();
            sys_nanosleep(0, 16000000);       /* 60 FPS target */
        } else {
            sys_nanosleep(0, 20000000);       /* idle poll, 50 FPS cursor/event loop */
        }
    }
    if (kbd_fd >= 0) sys_close(kbd_fd);
    if (mouse_fd >= 0) sys_close(mouse_fd);
    sys_close(fb_fd);
}
