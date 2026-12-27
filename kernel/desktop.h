/* WCT-OS 2.0 desktop: wallpaper + app icons + ramfs desktop folders/files + top bar.
 * Multi-window compositor / taskbar / input routing live in wm.h (included below). */
#ifndef WCT_DESKTOP_H
#define WCT_DESKTOP_H

#include "palette.h"
#include "wallpaper.h"
#include "icons.h"
#include "widgets.h"
#include "avatar_edit.h"
#include "terminal_gui.h"
#include "apps.h"
#include "settings.h"
#include "auth.h"

#define ICON_COLS 3
#define ICON_X0 28
#define ICON_Y0 58
#define CELL_W 112
#define CELL_H 104
#define ICON_SZ 56
#define DESK_MAX_ROWS 6
#define DESK_ICON_MAX 48
static int desk_sel;
static int desk_theme_x0 = -1, desk_theme_x1 = -1, desk_wp_x0 = -1, desk_wp_x1 = -1;
/* floating dock pinned entries: app id 0..9, or 100 + ramfs index for desktop files/folders */
static int dock_n = 6;
static int dock_pins[STORE_DOCK_MAX] = { 0, 1, 8, 9, 10, 11 };
/* custom desktop icon positions (long-press an icon to drag it; saved in the store snapshot) */
#define desk_pos_set store_img.icon_set
#define desk_ix store_img.icon_x
#define desk_iy store_img.icon_y

/* ---- persistent storage glue (ramfs + accounts + theme/wallpaper + icon layout) ---- */
static int store_streq(const char *a, const char *b) {
    int i = 0;
    while (a[i] && b[i]) { if (a[i] != b[i]) return 0; i++; }
    return a[i] == b[i];
}
static int store_live_differs(void) {
    if (store_img.ramfs_n != ramfs_n) return 1;
    for (int i = 0; i < ramfs_n; i++) {
        const u8 *a = (const u8 *)&ramfs[i], *b = (const u8 *)&store_img.ramfs[i];
        for (unsigned k = 0; k < sizeof(RamFile); k++) if (a[k] != b[k]) return 1;
    }
    if (store_img.user_n != user_n || store_img.active_user != active_user) return 1;
    for (int i = 0; i < user_n; i++) {
        const u8 *a = (const u8 *)&accounts[i], *b = (const u8 *)&store_img.users[i];
        for (unsigned k = 0; k < sizeof(UserAccount); k++) if (a[k] != b[k]) return 1;
    }
    if (!store_streq(store_img.user_name, cur_user_name)) return 1;
    if (!store_streq(store_img.user_pass, cur_user_pass)) return 1;
    if (store_img.cur_theme != cur_theme || store_img.ui_wp != ui_wp) return 1;
    if (store_img.dock_n != dock_n) return 1;
    for (int i = 0; i < dock_n; i++) if (store_img.dock_pins[i] != dock_pins[i]) return 1;
    return 0;
}
static void store_save_now(void) {
    store_img.magic = STORE_MAGIC; store_img.ver = STORE_VER;
    store_img.ramfs_n = ramfs_n;
    for (int i = 0; i < ramfs_n; i++) store_img.ramfs[i] = ramfs[i];
    str_copy(store_img.user_name, cur_user_name, (int)sizeof(store_img.user_name));
    str_copy(store_img.user_pass, cur_user_pass, (int)sizeof(store_img.user_pass));
    store_img.user_n = user_n; store_img.active_user = active_user;
    for (int i = 0; i < USER_MAX; i++) store_img.users[i] = accounts[i];
    store_img.cur_theme = cur_theme; store_img.ui_wp = ui_wp;
    store_img.dock_n = dock_n;
    for (int i = 0; i < STORE_DOCK_MAX; i++) store_img.dock_pins[i] = (i < dock_n) ? dock_pins[i] : 0;
    store_img.csum = store_csum(&store_img);
    int nsec = STORE_SECTORS;
    if (store_mounted && nsec <= STORE_SECTORS_MAX) {
        memcpy(store_io, &store_img, sizeof(StoreImg));
        for (int i = (int)sizeof(StoreImg); i < nsec * 512; i++) store_io[i] = 0;
        dk_write(dk_store_dev, dk_store_lba, (u32)nsec, store_io);
    }
    store_dirty = 0;
}
static void store_poll(void) {
    if (!store_mounted) { store_dirty = 0; return; }
    if (store_dirty || store_live_differs()) store_save_now();
}
static void store_sync(void) { store_poll(); }
static void store_boot_load(void) {
    store_img.ramfs_n = -1;
    store_img.csum = 0;
    dk_init();
    store_mounted = dk_store_ok;
    if (!store_mounted) return;
    int nsec = STORE_SECTORS;
    if (nsec > STORE_SECTORS_MAX) { store_mounted = 0; return; }
    if (!dk_read(dk_store_dev, dk_store_lba, (u32)nsec, store_io)) { store_mounted = 0; return; }
    memcpy(&store_img, store_io, sizeof(StoreImg));
    if (store_img.magic != STORE_MAGIC || store_img.ver != STORE_VER) return;
    if (store_img.csum != store_csum(&store_img)) return;
    int n = store_img.ramfs_n;
    if (n < 1 || n > RAMFS_MAX) return;
    if (!store_img.ramfs[0].is_dir) return;
    for (int i = 0; i < n; i++) {
        if (store_img.ramfs[i].size < 0 || store_img.ramfs[i].size >= RAMFS_SIZE) return;
        if (store_img.ramfs[i].parent >= n) return;
        if (store_img.ramfs[i].parent < -1) return;
    }
    ramfs_n = n;
    for (int i = 0; i < n; i++) ramfs[i] = store_img.ramfs[i];
    if (store_img.user_n >= 1 && store_img.user_n <= USER_MAX) {
        user_n = store_img.user_n;
        for (int i = 0; i < USER_MAX; i++) accounts[i] = store_img.users[i];
        for (int i = 0; i < user_n; i++) {
            accounts[i].name[sizeof(accounts[i].name) - 1] = 0;
            accounts[i].pass[sizeof(accounts[i].pass) - 1] = 0;
            if (!((accounts[i].avatar >= 0 && accounts[i].avatar < AVATAR_PRESETS) || accounts[i].avatar == AVATAR_CUSTOM))
                accounts[i].avatar = 0;
            for (int k = 0; k < AVATAR_PIX * AVATAR_PIX; k++)
                if (accounts[i].avatar_px[k] > 15) accounts[i].avatar_px[k] = 0;
        }
        /* fall back to legacy single-account fields if the account array is empty */
        if (!accounts[0].name[0]) str_copy(accounts[0].name, store_img.user_name[0] ? store_img.user_name : "user", (int)sizeof(accounts[0].name));
        if (store_img.active_user >= 0 && store_img.active_user < user_n) active_user = store_img.active_user;
        else active_user = 0;
    } else accounts_init();
    if (store_img.ui_wp >= 0 && store_img.ui_wp < N_WP) ui_wp = store_img.ui_wp;
    if (store_img.cur_theme >= 0 && store_img.cur_theme < N_THEMES) set_theme(store_img.cur_theme);
    if (cur_theme == THEME_XP) ui_wp = 3;
    if (store_img.dock_n >= 0 && store_img.dock_n <= STORE_DOCK_MAX) {
        int ok = 1;
        for (int i = 0; i < store_img.dock_n; i++) {
            int id = store_img.dock_pins[i];
            if (!((id >= 0 && id < 100) || (id >= 100 && id < 100 + RAMFS_MAX))) ok = 0;
        }
        if (ok) {
            dock_n = store_img.dock_n;
            for (int i = 0; i < STORE_DOCK_MAX; i++) dock_pins[i] = (i < dock_n) ? store_img.dock_pins[i] : 0;
        }
    }
    for (int i = 0; i < STORE_ICON_MAX; i++)
        if (store_img.icon_x[i] < -100 || store_img.icon_x[i] > 2048 || store_img.icon_y[i] < -100 || store_img.icon_y[i] > 1024) store_img.icon_set[i] = 0;
}
static u64 desk_tsc_hz;
static inline u64 desk_rdtsc(void) { u32 lo, hi; __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi)); return ((u64)hi << 32) | lo; }
static void desk_tsc_init(void) {
    u8 v = inb(0x61);
    outb(0x61, (u8)(v & ~3));                 /* PIT channel 2 gate low, speaker off */
    outb(0x43, 0xB0);                         /* ch2, mode 0 (one-shot), lobyte/hibyte */
    int cnt = 11932;                          /* ~10 ms: 11932 / 1.193182 MHz */
    outb(0x42, (u8)(cnt & 0xFF));
    outb(0x42, (u8)((cnt >> 8) & 0xFF));
    u64 t0 = desk_rdtsc();
    outb(0x61, (u8)((v & ~2) | 1));           /* gate high -> start countdown */
    int guard = 0, done = 0;
    while (!done && guard++ < 2000000) { __asm__ volatile("pause"); if (inb(0x61) & 0x20) done = 1; }
    u64 t1 = desk_rdtsc();
    outb(0x61, (u8)(inb(0x61) & ~1));
    if (done && t1 > t0) desk_tsc_hz = (t1 - t0) * 100ULL;
    if (!desk_tsc_hz) desk_tsc_hz = 1000000000ULL;
}
static int desk_ms_ticks(u64 dt) { return (int)((dt * 1000ULL) / desk_tsc_hz); }
static int desk_ms_since(u64 t0) { return desk_ms_ticks(desk_rdtsc() - t0); }
static int desk_fs_list(int *out);
static void desk_icon_origin(int i, int *ox, int *oy) {
    if (i >= 0 && i < DESK_ICON_MAX && desk_pos_set[i]) { *ox = desk_ix[i]; *oy = desk_iy[i]; }
    else { *ox = ICON_X0 + (i % ICON_COLS) * CELL_W; *oy = ICON_Y0 + (i / ICON_COLS) * CELL_H; }
}
static int desk_icon_hit(int mx, int my) {
    int fs[RAMFS_MAX]; int nfs = desk_fs_list(fs); int total = N_ICONS + nfs;
    for (int i = 0; i < total; i++) {
        if (total > 0 && i >= DESK_ICON_MAX) break;
        if (!desk_pos_set[i] && i / ICON_COLS >= DESK_MAX_ROWS) continue;
        int x, y; desk_icon_origin(i, &x, &y);
        if (mx >= x && mx < x + CELL_W && my >= y - 6 && my < y + CELL_H - 6) return i;
    }
    return -1;
}

static void desk_time(char *t, char *d) {
    int Y, M, D, h, mi, s; cmos_now(&Y, &M, &D, &h, &mi, &s);
    fmt2(t, h); t[2] = ':'; fmt2(t + 3, mi); t[5] = ':'; fmt2(t + 6, s); t[8] = 0;
    (void)Y;
    fmt2(d, M); d[2] = '-'; fmt2(d + 3, D); d[5] = 0;
}
static void desk_date(char *b) {
    int Y, M, D, h, mi, s; cmos_now(&Y, &M, &D, &h, &mi, &s);
    b[0] = (char)('0' + Y / 1000); b[1] = (char)('0' + (Y / 100) % 10); b[2] = (char)('0' + (Y / 10) % 10); b[3] = (char)('0' + Y % 10);
    b[4] = '-'; fmt2(b + 5, M); b[7] = '-'; fmt2(b + 8, D); b[10] = 0;
}
/* root-level ramfs entries shown on the desktop (folders first, then files) */
static int desk_fs_list(int *out) {
    int n = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 1; i < ramfs_n; i++)
            if (ramfs[i].parent == 0 && (pass == 0 ? ramfs[i].is_dir : !ramfs[i].is_dir)) out[n++] = i;
    return n;
}
static int desk_total(void) { int l[RAMFS_MAX]; return N_ICONS + desk_fs_list(l); }

static void draw_desktop(void) {
    const Pal *p = pal();
    int W = (int)fb_w, H = (int)fb_h;
    draw_wallpaper();
    int fs[RAMFS_MAX]; int nfs = desk_fs_list(fs);
    int total = N_ICONS + nfs;
    if (desk_sel >= total) desk_sel = total > 0 ? total - 1 : 0;
    if (desk_sel < 0) desk_sel = 0;
    for (int i = 0; i < total; i++) {
        if (i >= DESK_ICON_MAX) break;
        if (!desk_pos_set[i] && i / ICON_COLS >= DESK_MAX_ROWS) continue;
        int cx0, cy0; desk_icon_origin(i, &cx0, &cy0);
        if (i == desk_sel && wm_active == 0) {
            g_round(cx0 + 2, cy0 - 6, CELL_W - 4, CELL_H - 10, 14, mixc(p->w1, p->accent, 95));
            g_round(cx0 + 5, cy0 - 3, CELL_W - 10, CELL_H - 16, 12, mixc(p->w1, p->accent, 55));
        } else if (i == desk_sel && wm_active) {
            g_round(cx0 + 2, cy0 - 6, CELL_W - 4, CELL_H - 10, 14, mixc(p->w1, p->accent, 70));
        }
        int ix = cx0 + (CELL_W - ICON_SZ) / 2, iy = cy0 + 6;
        const char *lb;
        if (i < N_ICONS) { draw_icon(i, ix, iy, ICON_SZ); lb = icon_labels[i]; }
        else {
            int e = fs[i - N_ICONS];
            draw_fs_icon(ramfs[e].is_dir, ix, iy, ICON_SZ);
            lb = ramfs[e].name;
        }
        int lw = g_len(lb);
        if (lw > CELL_W - 10) lw = CELL_W - 10;
        int lx = cx0 + CELL_W / 2 - lw / 2, ly = iy + ICON_SZ + 12;
        if (i == desk_sel) g_round(lx - 7, ly - 4, lw + 14, 24, 8, p->accent);
        draw_clip(lx, ly, lb, lw, i == desk_sel ? 0xFFFFFF : (ui_is_xp() ? 0xFFFFFF : p->text));
    }
    /* top bar */
    int xp = ui_is_xp();
    u32 c_txt = xp ? 0xFFFFFFu : p->text, c_dim = xp ? g_rgb(196,218,252) : p->dim;
    u32 c_th  = xp ? g_rgb(255,236,150) : p->accent2, c_wp = xp ? 0xFFFFFFu : p->accent;
    if (xp) {
        g_grad_v(0, 0, W, 36, g_rgb(40,110,228), g_rgb(16,74,196));
        g_fill(0, 36, W, 2, g_rgb(96,162,255));
    } else {
        g_fill(0, 0, W, 36, p->panel);
        g_fill(0, 36, W, 2, p->accent);
    }
    if (xp) g_round_grad(12, 6, 24, 24, 7, g_rgb(126,206,84), g_rgb(44,138,22));
    else g_round_grad(12, 6, 24, 24, 7, p->accent2, p->accent);
    g_text_c(24, 10, "W", 0xFFFFFF);
    g_text(46, 10, "WCT OS 2.0", c_txt);
    g_text(46 + 84, 10, "| 桌面", c_dim);
    {
        char ub[48]; app_title_cat(ub, 48, "wct-os@", uname_of(cur_uid));
        g_text(46 + 84 + 64, 10, ub, cur_uid == 0 ? (xp ? g_rgb(255,220,120) : p->warn) : c_th);
    }
    /* centre status: theme + wallpaper (both clickable) */
    const char *th = themes[cur_theme].name;
    const char *wp = wp_names[ui_wp];
    int tl = g_len(th), wl = g_len(wp);
    int tot = 56 + tl + 24 + 56 + wl;
    int tx = W / 2 + 40 - tot / 2 + 30;
    g_text(tx, 10, "主题: ", c_dim); g_text(tx + 56, 10, th, c_th);
    g_text(tx + 56 + tl + 24, 10, "壁纸: ", c_dim); g_text(tx + 56 + tl + 24 + 56, 10, wp, c_wp);
    desk_theme_x0 = tx; desk_theme_x1 = tx + 56 + tl + 8;
    desk_wp_x0 = tx + 56 + tl + 24; desk_wp_x1 = tx + 56 + tl + 24 + 56 + wl + 8;
    /* right: date + kernel */
    char dstr[16]; desk_date(dstr);
    g_text(W - 16 - 80, 10, dstr, c_txt);
    g_text(W - 16 - 80 - 8 - 64, 10, "内核 1.0", c_dim);
    /* bottom area is left clean: wm.h draws the floating dock + power button on top */
}

#include "wm.h"
#include "games.h"
#include "paint.h"

/* left press on a desktop icon: release quickly = click (two quick clicks open the icon),
 * hold ~420 ms = pick the icon up, a 2px flat ghost frame follows the mouse, drop to reposition. */
static void desk_press_icon(int hit, int mx, int my) {
    static int last_hit = -1;
    static u64 last_t;
    int cx, cy; desk_icon_origin(hit, &cx, &cy);
    int offx = mx - cx, offy = my - cy;
    u64 t0 = desk_rdtsc();
    const int hold_ms = 420;
    for (;;) {
        input_poll();
        if (!(ms_btn & 1)) break;
        if (desk_ms_since(t0) >= hold_ms) {
            int maxx = (int)fb_w - CELL_W - 4, maxy = (int)fb_h - 108 - CELL_H - 4;
            int nx = cx, ny = cy;
            if (nx < 6) nx = 6; if (nx > maxx) nx = maxx;
            if (ny < 42) ny = 42; if (ny > maxy) ny = maxy;
            dr_w = CELL_W - 4; dr_h = CELL_H - 10;
            dr_x = nx + 2; dr_y = ny - 6;
            mouse_hide(); ms_enabled = 1; dr_save(); dr_draw(); mouse_show();
            for (;;) {
                input_poll();
                int tx = ms_x - offx, ty = ms_y - offy;
                if (tx < 6) tx = 6; if (tx > maxx) tx = maxx;
                if (ty < 42) ty = 42; if (ty > maxy) ty = maxy;
                if (tx != nx || ty != ny) {
                    mouse_hide(); dr_restore();
                    nx = tx; ny = ty; dr_x = nx + 2; dr_y = ny - 6;
                    dr_save(); dr_draw(); mouse_show();
                }
                if (!(ms_btn & 1)) break;
                __asm__ volatile("pause");
            }
            mouse_hide(); dr_restore(); mouse_hide();
            if (hit >= 0 && hit < DESK_ICON_MAX) { desk_pos_set[hit] = 1; desk_ix[hit] = nx; desk_iy[hit] = ny; store_dirty = 1; }
            desk_sel = hit;
            ms_click_x = -1;
            last_hit = -1;
            store_poll();
            wm_repaint_all();
            return;
        }
        __asm__ volatile("pause");
    }
    ms_click_x = -1;
    u64 t1 = desk_rdtsc();
    if (last_hit == hit && desk_ms_ticks(t1 - last_t) < 600) {
        last_hit = -1;
        desk_sel = hit;
        wm_open_icon(hit);
    } else {
        last_hit = hit; last_t = t1;
        desk_sel = hit;
        wm_repaint_all();
    }
}

/* returns 1 = native terminal requested, 3 = logout/lock requested */
static int desktop_loop(void) {
    ms_enabled = 1;
    ui_drag_reset();
    desk_tsc_init();
    wm_active = 1;
    wm_close_all();
    wm_tick_sec = -1; wm_blink_sec = -1; wm_blink_on = 1; wm_tick_sec = -1;
    Task *dp = proc_find_name("desktop"); proc_set(dp, "运行中");
    wm_repaint_all();
    for (;;) {
        if (mode_request == 2 || mode_request == 3) {
            int r = mode_request == 2 ? 1 : 3;
            mouse_hide(); ms_enabled = 0;
            wm_close_all();
            wm_proc_cleanup();
            wm_active = 0;
            ui_close_reset(); ui_drag_reset();
            proc_set(dp, "空闲");
            return r;
        }
        if (pending_edit_fi >= 0) {
            int fi = pending_edit_fi; pending_edit_fi = -1;
            proc_set(dp, "活动");
            wm_open(APP_EDITOR, fi);
            proc_set(dp, "运行中");
            continue;
        }
        input_poll();
        wm_tick();
        if (kqn) {
            int c = keyq_pop();
            int fs = wm_focus;   /* slot id */
            if (fs >= 0 && wm_wins[fs].used && wm_wins[fs].alive && !wm_wins[fs].minimized) {
                int was_app = wm_wins[fs].app;
                if (was_app == APP_TERMINAL) { wm_blink_on = 1; wm_blink_sec = wm_tick_sec; }
                wm_resume(fs, c);
                if (pending_edit_fi >= 0 || mode_request) continue;
                if (wm_wins[fs].used) {
                    if (cur_theme != wm_last_theme) { wm_repaint_all(); }
                    else {
                        mouse_hide(); ms_enabled = 1;
                        wm_blit(&wm_wins[fs]);
                        wm_draw_taskbar();
                        mouse_show();
                    }
                } else wm_repaint_all();
                continue;
            }
            int fsl[RAMFS_MAX]; int nfs = desk_fs_list(fsl); int total = N_ICONS + nfs;
            if (desk_sel >= total) desk_sel = total - 1;
            if (desk_sel < 0) desk_sel = 0;
            if (c == K_LEFT) { if ((desk_sel % ICON_COLS) > 0) desk_sel--; wm_repaint_all(); }
            else if (c == K_RIGHT) { if ((desk_sel % ICON_COLS) < ICON_COLS - 1 && desk_sel + 1 < total) desk_sel++; wm_repaint_all(); }
            else if (c == K_UP) { if (desk_sel >= ICON_COLS) desk_sel -= ICON_COLS; wm_repaint_all(); }
            else if (c == K_DOWN) { if (desk_sel + ICON_COLS < total) desk_sel += ICON_COLS; wm_repaint_all(); }
            else if (c == '\t') { desk_sel = (desk_sel + 1) % total; wm_repaint_all(); }
            else if (c == 't' || c == 'T') { set_theme((cur_theme + 1) % N_THEMES); wm_repaint_all(); }
            else if (c == 'w' || c == 'W') { wp_cycle(1); wm_repaint_all(); }
            else if (c == '?' || c == 'h' || c == 'H') { wm_open(APP_HELP, -1); }
            else if (c == '\n' || c == '\r' || c == ' ') { wm_open_icon(desk_sel); }
            else if (c >= '1' && c <= '9') { desk_sel = c - '1'; wm_open_icon(desk_sel); }
            continue;
        }
        if (ms_click_x >= 0) {
            int mx = ms_click_x, my = ms_click_y, btn = ms_click_btn;
            ms_click_x = -1;
            if (btn & 2) {
                int rslot = wm_win_at(mx, my);
                if (rslot >= 0 && wm_wins[rslot].used && wm_wins[rslot].app == APP_GAMES && my > wm_wins[rslot].y + 44) {
                    wm_click(mx, my);              /* right click inside game content: minesweeper flag etc. */
                } else { wm_context_menu(mx, my); store_poll(); }   /* right click: compact context menu */
            }
            else if (my >= 36 && my < (int)fb_h - 48 && wm_win_at(mx, my) < 0) {
                int hit = desk_icon_hit(mx, my);
                if (hit >= 0) desk_press_icon(hit, mx, my);   /* click/双击/长按拖动 */
                else wm_click(mx, my);
            } else wm_click(mx, my);
            continue;
        }
        __asm__ volatile("pause");
    }
}

#endif