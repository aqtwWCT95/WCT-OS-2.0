/* WCT-OS PS/2 mouse (8042 aux port, polled) + software cursor sprite.
 * mouse.h needs fb_* from kernel.c; included after gfx.h / gterm.h. */
#ifndef WCT_MOUSE_H
#define WCT_MOUSE_H

static int ms_x = 512, ms_y = 384;       /* cursor hotspot (top-left of arrow) */
static int ms_btn, ms_prev_btn;           /* bit0 left, bit1 right, bit2 middle */
static int ms_click_x = -1, ms_click_y = -1, ms_click_btn; /* pending click */
static int ms_wheel;                      /* accumulated wheel notches: >0 up, <0 down */
static int ms_cursor_on;                  /* sprite currently painted on screen */
static int ms_cursor_x, ms_cursor_y;      /* where the sprite was painted */
static int ms_enabled;                    /* GUI active: allow painting cursor */
static int wm_active;                     /* window-manager mode: apps run as coroutines */
static int wm_yield_event(void);          /* defined in wm.h */
static u32 ms_under[20][12];
static int ms_pkt[4], ms_pkt_n = 0, ms_pkt_sz = 3, ms_wheel_on = 0;

#define MS_W 12
#define MS_H 19
/* arrow bitmap rows, bit11 = leftmost pixel */
static const u16 ms_arrow[MS_H] = {
    0x800, 0xC00, 0xE00, 0xF00, 0xF80, 0xFC0, 0xFE0, 0xFF0, 0xFF8, 0xFFC,
    0xFFE, 0xFFE, 0xF80, 0xEC0, 0xCC0, 0x860, 0x060, 0x030, 0x018
};

static u32 ms_getpx(int x, int y) {
    return fb_getpx(x, y);
}
static void ms_cursor_paint(int x, int y) {
    if (!fb_addr) return;
    for (int r = 0; r < MS_H; r++) {
        u16 bits = ms_arrow[r];
        for (int c = 0; c < MS_W; c++) {
            if (!(bits & (0x800 >> c))) continue;
            fb_pixel(x + c, y + r, 0xFFFFFF);
            /* 1px dark outline on the lower/right rim for contrast on light wallpapers */
            if (c + 1 < MS_W && !(bits & (0x800 >> (c + 1)))) fb_pixel(x + c + 1, y + r, 0x101418);
            if (r + 1 < MS_H && !(ms_arrow[r + 1] & (0x800 >> c))) fb_pixel(x + c, y + r + 1, 0x101418);
        }
    }
}
static void mouse_hide(void) {
    if (!ms_cursor_on) return;
    for (int r = 0; r < MS_H; r++)
        for (int c = 0; c < MS_W; c++) fb_pixel(ms_cursor_x + c, ms_cursor_y + r, ms_under[r][c]);
    ms_cursor_on = 0;
}
static void mouse_show(void) {
    if (!ms_enabled || !fb_addr || ms_cursor_on) return;
    ms_cursor_x = ms_x; ms_cursor_y = ms_y;
    for (int r = 0; r < MS_H; r++)
        for (int c = 0; c < MS_W; c++) ms_under[r][c] = ms_getpx(ms_cursor_x + c, ms_cursor_y + r);
    ms_cursor_on = 1;
    ms_cursor_paint(ms_cursor_x, ms_cursor_y);
}
static void mouse_move_to(int nx, int ny) {
    /* allow the pointer hotspot to reach the outer edge pixels so window borders/title-bar
     * buttons at the right and bottom screen edges stay clickable/resizable */
    int maxx = (int)fb_w - 1, maxy = (int)fb_h - 1;
    if (maxx < 0) maxx = 0;
    if (maxy < 0) maxy = 0;
    if (nx < 0) nx = 0;
    if (ny < 0) ny = 0;
    if (nx > maxx) nx = maxx;
    if (ny > maxy) ny = maxy;
    if (nx == ms_x && ny == ms_y) return;
    int was = ms_cursor_on;
    if (was) mouse_hide();
    ms_x = nx; ms_y = ny;
    if (was) mouse_show();
}
static void mouse_report(int nb, int dx, int dy) {
    /* shared by PS/2 and USB HID boot mouse: dx right +, dy down + */
    static int guard = 0;
    if (guard) return;
    guard = 1;
    ms_prev_btn = ms_btn;
    ms_btn = nb;
    if (dx || dy) mouse_move_to(ms_x + dx, ms_y + dy);
    int pressed = nb & ~ms_prev_btn;
    if (pressed) { ms_click_x = ms_x; ms_click_y = ms_y; ms_click_btn = pressed; }
    guard = 0;
}
static void mouse_wheel_report(int dz) {
    /* shared by PS/2 IntelliMouse and USB HID: dz > 0 = wheel up, dz < 0 = wheel down */
    ms_wheel += dz;
    if (ms_wheel > 32) ms_wheel = 32;
    if (ms_wheel < -32) ms_wheel = -32;
}
static void mouse_byte(u8 b) {
    if (ms_pkt_n == 0 && !(b & 0x08)) return;          /* sync: bit3 must be 1 */
    ms_pkt[ms_pkt_n++] = b;
    if (ms_pkt_n < ms_pkt_sz) return;
    ms_pkt_n = 0;
    int flags = ms_pkt[0];
    int dx = (int)(signed char)ms_pkt[1];
    int dy = (int)(signed char)ms_pkt[2];
    if (flags & 0x40) dx -= 256; /* X overflow */
    if (flags & 0x80) dy -= 256;
    int wz = 0;
    if (ms_wheel_on && ms_pkt_sz == 4) wz = (int)(signed char)(ms_pkt[3] << 4) >> 4; /* signed 4-bit wheel */
    mouse_report(flags & 7, dx, -dy);  /* PS/2 dy positive = up, invert to screen-down */
    if (wz) mouse_wheel_report(wz);
}
static int ps2_mouse_cmd(u8 c) {
    kbd_wait_in(); outb(0x64, 0xD4);
    kbd_wait_in(); outb(0x60, c);
    if (!kbd_wait_out()) return -1;
    return inb(0x60);
}
static int ps2_mouse_arg(u8 c) {
    /* command arguments also go through the 0xD4 "next byte is for aux" prefix */
    kbd_wait_in(); outb(0x64, 0xD4);
    kbd_wait_in(); outb(0x60, c);
    if (!kbd_wait_out()) return -1;
    return inb(0x60);
}
static int ps2_mouse_read(void) {
    if (!kbd_wait_out()) return -1;
    return inb(0x60);
}
static void mouse_init(void) {
    /* enable aux (mouse) port and its IRQ/clock bits in controller command byte */
    kbd_wait_in(); outb(0x64, 0xA8);
    kbd_wait_in(); outb(0x64, 0x20);
    if (kbd_wait_out()) {
        u8 cb = inb(0x60);
        cb |= 0x43;        /* IRQ1 + IRQ12 + translation */
        cb &= (u8)~0x30;   /* both keyboard and aux clocks enabled */
        kbd_wait_in(); outb(0x64, 0x60);
        kbd_wait_in(); outb(0x60, cb);
    }
    /* mouse defaults (resets to standard 3-byte packets), then enable streaming.
     * Try the IntelliMouse sample-rate magic (200,100,80) + Get Device ID so wheel
     * scrolling works; if the device stays 3-byte standard, fall back cleanly. */
    (void)ps2_mouse_cmd(0xF6);
    ms_wheel_on = 0; ms_pkt_sz = 3;
    (void)ps2_mouse_cmd(0xF3); (void)ps2_mouse_arg(200);
    (void)ps2_mouse_cmd(0xF3); (void)ps2_mouse_arg(100);
    (void)ps2_mouse_cmd(0xF3); (void)ps2_mouse_arg(80);
    (void)ps2_mouse_cmd(0xF2);
    int dev_id = ps2_mouse_read();
    if (dev_id == 3 || dev_id == 4) { ms_wheel_on = 1; ms_pkt_sz = 4; }
    else { (void)ps2_mouse_cmd(0xF6); ms_wheel_on = 0; ms_pkt_sz = 3; }
    (void)ps2_mouse_cmd(0xF4);
    /* drain any leftovers */
    for (int i = 0; i < 64 && (inb(0x64) & 1); i++) inb(0x60);
    ms_pkt_n = 0; ms_btn = ms_prev_btn = 0; ms_wheel = 0;
    ms_x = (int)fb_w / 2; ms_y = (int)fb_h / 2;
}
/* clickable close regions of the top-most window (set by ui_window / terminal app) */
static int ui_close_x0 = -1, ui_close_y0 = -1, ui_close_x1 = -1, ui_close_y1 = -1;
static int ui_close2_x0 = -1, ui_close2_y0 = -1, ui_close2_x1 = -1, ui_close2_y1 = -1;
static int ui_close_hit(int x, int y) {
    if (x >= ui_close_x0 && x <= ui_close_x1 && y >= ui_close_y0 && y <= ui_close_y1) return 1;
    return x >= ui_close2_x0 && x <= ui_close2_x1 && y >= ui_close2_y0 && y <= ui_close2_y1;
}
static void ui_close_reset(void) {
    ui_close_x0 = ui_close_y0 = ui_close_x1 = ui_close_y1 = -1;
    ui_close2_x0 = ui_close2_y0 = ui_close2_x1 = ui_close2_y1 = -1;
}
/* draggable title-bar region of the top-most window (set by ui_window / terminal chrome) */
static int ui_drag_x0 = -1, ui_drag_y0 = -1, ui_drag_x1 = -1, ui_drag_y1 = -1;
static int win_x = 512, win_y = 384;   /* origin of the current window (updated by dragging) */
static int win_w = 900, win_h = 580;   /* current window client size (WM updates these on resize) */
static int ui_win_w, ui_win_h;         /* size of the current window */
static void ui_drag_reset(void) { ui_drag_x0 = ui_drag_y0 = ui_drag_x1 = ui_drag_y1 = -1; }
static void ui_drag_set(int x0, int y0, int x1, int y1) { ui_drag_x0 = x0; ui_drag_y0 = y0; ui_drag_x1 = x1; ui_drag_y1 = y1; }
static int ui_drag_hit(int x, int y) {
    return x >= ui_drag_x0 && x <= ui_drag_x1 && y >= ui_drag_y0 && y <= ui_drag_y1;
}
#endif