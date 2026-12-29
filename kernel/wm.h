/* WCT-OS 2.0 multi-window manager (cooperative coroutines + off-screen window canvases).
 * Every GUI app keeps running inside its own coroutine stack and draws into its own buffer
 * (render target in kernel.c redirects fb_pixel/fb_fill). The scheduler composites the desktop,
 * z-ordered windows, taskbar and mouse cursor; input goes to the focused window. */
#ifndef WCT_WM_H
#define WCT_WM_H

#define WM_MAX 6
#define WM_PAD 16
#define WM_STACK (112 * 1024)
#define WM_POOL_WORDS (4 * 1024 * 1024)   /* 16 MiB window-canvas pool (fits a maximized 1080p window + other apps) */
#define WM_KEY 0x00FF00FEu                 /* transparent key colour in window canvases */

enum { APP_TERMINAL = 0, APP_FILES, APP_EDITOR, APP_CALC, APP_THEMES, APP_MONITOR, APP_CLOCK, APP_SYSTEM, APP_SETTINGS, APP_HELP, APP_GAMES, APP_PAINT, APP_BROWSER, APP_WCTAPP, APP_COUNT };
static void app_games(void);
static void app_paint(void);
static void app_browser(void);
static void app_wctapp(int fi);

typedef struct {
    const char *title;
    int w, h, dx, dy, mem_kb, single;
    const char *desc, *pname;
    void (*entry)(int);
} WmApp;

static void wm_ent_terminal(int a) { (void)a; app_terminal(); }
static void wm_ent_files(int a) { if (ramfs_is_bmp(a)) { app_bmp_view(a); return; } if (ramfs_is_wctapp(a)) { pending_app_run = a; return; } if (a >= 0 && a < ramfs_n) { if (ramfs[a].is_dir) app_files_at(a); else app_files_view(a); } else app_files(); }
static void wm_ent_editor(int a) { if (a >= 0 && a < ramfs_n && !ramfs[a].is_dir) app_editor_file(a); else app_editor(); }
static void wm_ent_calc(int a) { (void)a; app_calc(); }
static void wm_ent_themes(int a) { (void)a; app_themes(); }
static void wm_ent_monitor(int a) { (void)a; app_monitor(); }
static void wm_ent_clock(int a) { (void)a; app_clock(); }
static void wm_ent_system(int a) { (void)a; app_system(); }
static void wm_ent_settings(int a) { (void)a; app_settings(); }
static void wm_ent_help(int a) { (void)a; app_help(); }
static void wm_ent_games(int a) { (void)a; app_games(); }
static void wm_ent_paint(int a) { if (ramfs_is_bmp(a)) app_bmp_view(a); else app_paint(); }
static void wm_ent_browser(int a) { (void)a; app_browser(); }
static void wm_ent_wctapp(int a) { if (ramfs_is_wctapp(a)) app_wctapp(a); else if (a >= 0 && a < ramfs_n) app_wctapp(a); }

static const WmApp wm_apps[APP_COUNT] = {
    { "终端",   900, 580, 62,  92,  96, 1, "GUI 终端窗口 (wctsh)",          "terminal", wm_ent_terminal },
    { "文件",   660, 480, 182, 120, 64, 0, "文件管理器 (ramfs)",            "files",    wm_ent_files },
    { "编辑器", 720, 500, 152, 116, 64, 0, "文本编辑器 (ramfs)",            "editor",   wm_ent_editor },
    { "计算器", 420, 500, 302, 132, 48, 0, "计算器窗口",                     "calc",     wm_ent_calc },
    { "主题",   560, 600, 232, 92,  44, 0, "主题切换 (11 套配色)",           "themes",   wm_ent_themes },
    { "监视器", 680, 520, 172, 116, 56, 0, "任务管理器 (实时进程表)",        "monitor",  wm_ent_monitor },
    { "时钟",   460, 520, 282, 104, 40, 0, "时钟窗口 (模拟 + 数字)",          "clock",    wm_ent_clock },
    { "系统",   700, 540, 162, 116, 48, 0, "系统信息 (关于)",                "system",   wm_ent_system },
    { "设置",   720, 620, 146, 72,  64, 0, "系统设置 (账户/密码/外观/拖动)",  "settings", wm_ent_settings },
    { "帮助",   640, 560, 212, 150, 32, 0, "桌面帮助窗口",                   "help",     wm_ent_help },
    { "游戏",   760, 600, 118,  64, 92, 0, "经典小游戏 (贪吃蛇/2048/扫雷)",   "games",    wm_ent_games },
    { "画图",   900, 640, 108,  52, 72, 0, "画图 (鼠标绘制/保存图片/缩放)",     "paint",    wm_ent_paint },
    { "浏览器", 1000, 660, 38, 22, 96, 1, "WCT Web 浏览器 (HTTP/网页)",        "browser",  wm_ent_browser },
    { "WCT 应用", 780, 570, 118, 108, 64, 0, "WCT App Runtime v1 (.wctapp)",   "wctapp",   wm_ent_wctapp },
};

/* ---- window canvas pool ---- */
typedef struct { int used, off, size; } WmBlk;
static u32 wm_pool[WM_POOL_WORDS];
static WmBlk wm_blks[12];
static int wm_blk_n, wm_pool_top;
static int wm_used_words;
static u32 *wm_alloc(int words) {
    for (int i = 0; i < wm_blk_n; i++)
        if (!wm_blks[i].used && wm_blks[i].size >= words) { wm_blks[i].used = 1; wm_used_words += wm_blks[i].size; return &wm_pool[wm_blks[i].off]; }
    if (wm_pool_top + words > WM_POOL_WORDS) return 0;
    int off = wm_pool_top; wm_pool_top += words;
    if (wm_blk_n < 12) { wm_blks[wm_blk_n].used = 1; wm_blks[wm_blk_n].off = off; wm_blks[wm_blk_n].size = words; wm_blk_n++; }
    wm_used_words += words;
    return &wm_pool[off];
}
static void wm_free_buf(u32 *p) {
    if (!p) return;
    for (int i = 0; i < wm_blk_n; i++)
        if (&wm_pool[wm_blks[i].off] == p) { if (wm_blks[i].used) wm_used_words -= wm_blks[i].size; wm_blks[i].used = 0; return; }
}
/* off-screen strip back-buffer: compose dirty rect in RAM then flush once to the framebuffer (no flicker/tearing) */
#define WM_COMP_W 2560
#define WM_COMP_H 128
static u32 wm_comp_buf[WM_COMP_W * WM_COMP_H];

typedef struct {
    int used, app, arg, alive, waiting, minimized, launched;
    int x, y, w, h;
    int maxed, rest_x, rest_y, rest_w, rest_h;
    u32 *buf;
    void *sp;
    int ev;
    int s_win_x, s_win_y, s_win_w, s_win_h;
    int s_cx0, s_cy0, s_cx1, s_cy1, s_cx20, s_cy20, s_cx21, s_cy21;
    int s_dx0, s_dy0, s_dx1, s_dy1;
    int s_gt_active, s_cur_attr;
} Win;

static Win wm_wins[WM_MAX];
static u8 wm_stacks[WM_MAX][WM_STACK];
static int wm_z[WM_MAX], wm_nz;
static int wm_focus = -1;
static int wm_cur = -1;
static void *wm_sched_sp;
static int wm_tick_sec = -1, wm_blink_sec = -1, wm_blink_on = 1;
static int wm_last_theme = -1;
#define DOCK_MAX 20
#define DOCK_SLOT 52
#define DOCK_ICON 36
#define DOCK_H 56
#define DOCK_YOFF 100                    /* dock top = fb_h - 100; power button sits below it */
static int dock_hx0[DOCK_MAX], dock_hx1[DOCK_MAX], dock_hid[DOCK_MAX], dock_hn;
static int dock_x0, dock_y0, dock_w;
/* ---- dock motion state: intro slide-up, per-icon slide/pop, hover lift ---- */
static int dock_anim_x[160], dock_anim_pop[160], dock_anim_hover[160];
static u8 dock_anim_seen[160];
static int dock_intro_p = 256;
static int dock_bar_w_anim, dock_bar_w_seen;
static u64 dock_anim_last;
/* window open/close animation (one window at a time; synchronous zoom+fade) */
static int wm_anim_active, wm_anim_slot = -1, wm_anim_p = 256, wm_anim_suppress;
extern void wct_ctx_switch(void **old_sp, void *new_sp);

static void wm_trampoline(void);
static int wm_resume(int slot, int ev);
static void wm_repaint_all(void);
static void wm_repaint_rect(int rx, int ry, int rw, int rh);
static void wm_repaint_win(int slot);
static void wm_repaint_dock(void);
static int wm_anim_play(int slot, int opening);

static void wm_putpx(int x, int y, u32 c) {
    fb_pixel(x, y, c);
}
static void wm_blit(Win *w) {
    if (!w->buf) return;
    int bw = w->w + 2 * WM_PAD, bh = w->h + 2 * WM_PAD;
    int ox = w->x - WM_PAD, oy = w->y - WM_PAD;
    int cx0, cy0, cx1, cy1;
    fb_clip_bounds(&cx0, &cy0, &cx1, &cy1);
    if (ox + bw <= cx0 || ox >= cx1 || oy + bh <= cy0 || oy >= cy1) return;
    int j0 = cy0 - oy; if (j0 < 0) j0 = 0;
    int j1 = cy1 - oy; if (j1 > bh) j1 = bh;
    int ci0 = cx0 - ox; if (ci0 < 0) ci0 = 0;
    int ci1 = cx1 - ox; if (ci1 > bw) ci1 = bw;
    for (int j = j0; j < j1; j++) {
        int sy = oy + j;
        if (sy < 0 || sy >= (int)fb_h) continue;
        u32 *src = w->buf + j * bw;
        int i0 = ci0, i1 = ci1;
        if (ox < 0) i0 = -ox;
        if (ox + bw > (int)fb_w) i1 = (int)fb_w - ox;
        if (i0 < 0) i0 = 0;
        if (i1 > bw) i1 = bw;
        for (int i = i0; i < i1; i++) { u32 c = src[i]; if (c != WM_KEY) fb_pixel(ox + i, sy, c); }
    }
}
/* ---- window open/close animation: gentle zoom + fade + small upward settle ---- */
static void wm_anim_rect(const Win *w, int p, int *x0, int *y0, int *x1, int *y1) {
    if (p <= 0) { *x0 = *y0 = *x1 = *y1 = 0; return; }
    int bw = w->w + 2 * WM_PAD, bh = w->h + 2 * WM_PAD;
    int fx = w->x - WM_PAD, fy = w->y - WM_PAD;
    int sp = 256 - (256 - p) * (256 - p) / 256;
    int s = 216 + 40 * sp / 256;                 /* 216..256 (84% -> 100%) */
    int dw = bw * s / 256, dh = bh * s / 256;
    if (dw < 16) dw = 16;
    if (dh < 16) dh = 16;
    int cx = fx + bw / 2, cy = fy + bh / 2;
    int dy = (256 - p) * 12 / 256;               /* settles upward 12px on open */
    *x0 = cx - dw / 2; *y0 = cy - dh / 2 + dy;
    *x1 = *x0 + dw; *y1 = *y0 + dh;
}
static void wm_blit_anim(Win *w) {
    int p = wm_anim_p;
    if (p >= 256) { wm_blit(w); return; }
    if (p <= 0 || !w->buf) return;
    int bw = w->w + 2 * WM_PAD, bh = w->h + 2 * WM_PAD;
    int dx0, dy0, dx1, dy1;
    wm_anim_rect(w, p, &dx0, &dy0, &dx1, &dy1);
    int dw = dx1 - dx0, dh = dy1 - dy0;
    if (dw <= 0 || dh <= 0) return;
    int cx0, cy0, cx1, cy1;
    fb_clip_bounds(&cx0, &cy0, &cx1, &cy1);
    int sx0 = dx0 > cx0 ? dx0 : cx0, sy0 = dy0 > cy0 ? dy0 : cy0;
    int sx1 = dx1 < cx1 ? dx1 : cx1, sy1 = dy1 < cy1 ? dy1 : cy1;
    if (sx0 < 0) sx0 = 0;
    if (sy0 < 0) sy0 = 0;
    if (sx1 > (int)fb_w) sx1 = (int)fb_w;
    if (sy1 > (int)fb_h) sy1 = (int)fb_h;
    if (sx0 >= sx1 || sy0 >= sy1) return;
    int alpha = p;
    int mw = sx1 - sx0;
    if (mw > 2560) mw = 2560;
    static int anim_xmap[2566];
    for (int i = 0; i < mw; i++) anim_xmap[i] = (i + sx0 - dx0) * bw / dw;
    for (int yy = sy0; yy < sy1; yy++) {
        int sy = (yy - dy0) * bh / dh;
        if (sy < 0 || sy >= bh) continue;
        u32 *row = w->buf + sy * bw;
        for (int i = 0; i < mw; i++) {
            int sx = anim_xmap[i];
            if (sx < 0 || sx >= bw) continue;
            u32 c = row[sx];
            if (c == WM_KEY) continue;
            int xx = sx0 + i;
            if (alpha >= 256) fb_pixel(xx, yy, c);
            else fb_pixel(xx, yy, mixc(fb_getpx(xx, yy), c, alpha));
        }
    }
}
static void wm_save_ctx(Win *w) {
    w->s_win_x = win_x; w->s_win_y = win_y; w->s_win_w = w->w; w->s_win_h = w->h;
    w->s_cx0 = ui_close_x0; w->s_cy0 = ui_close_y0; w->s_cx1 = ui_close_x1; w->s_cy1 = ui_close_y1;
    w->s_cx20 = ui_close2_x0; w->s_cy20 = ui_close2_y0; w->s_cx21 = ui_close2_x1; w->s_cy21 = ui_close2_y1;
    w->s_dx0 = ui_drag_x0; w->s_dy0 = ui_drag_y0; w->s_dx1 = ui_drag_x1; w->s_dy1 = ui_drag_y1;
    w->s_gt_active = gt_active; w->s_cur_attr = cur_attr;
}
static void wm_load_ctx(Win *w) {
    win_x = w->s_win_x; win_y = w->s_win_y;
    win_w = w->w; win_h = w->h;
    ui_win_w = w->w; ui_win_h = w->h;
    ui_close_x0 = w->s_cx0; ui_close_y0 = w->s_cy0; ui_close_x1 = w->s_cx1; ui_close_y1 = w->s_cy1;
    ui_close2_x0 = w->s_cx20; ui_close2_y0 = w->s_cy20; ui_close2_x1 = w->s_cx21; ui_close2_y1 = w->s_cy21;
    ui_drag_x0 = w->s_dx0; ui_drag_y0 = w->s_dy0; ui_drag_x1 = w->s_dx1; ui_drag_y1 = w->s_dy1;
    gt_active = w->s_gt_active; cur_attr = (u8)w->s_cur_attr;
}
static void wm_bind(Win *w) {
    mouse_hide();
    ms_enabled = 0;
    rt_set(w->buf, w->x - WM_PAD, w->y - WM_PAD, w->w + 2 * WM_PAD, w->h + 2 * WM_PAD);
}
static void wm_unbind(void) { rt_clear(); gt_active = 0; ms_enabled = 1; }
static void wm_enter(int slot) {
    Win *w = &wm_wins[slot];
    wm_cur = slot;
    wm_bind(w);
    wm_load_ctx(w);
    wct_ctx_switch(&wm_sched_sp, w->sp);
    /* coroutine yielded (waiting for the next event) or finished */
    wm_save_ctx(w);
    wm_unbind();
}
static void wm_trampoline(void) {
    int s = wm_cur;
    Win *w = &wm_wins[s];
    w->launched = 1;
    wm_apps[w->app].entry(w->arg);
    w->alive = 0;
    w->waiting = 1;
    for (;;) wct_ctx_switch(&w->sp, wm_sched_sp);
}
static int wm_yield_event(void) {
    Win *w = &wm_wins[wm_cur];
    w->waiting = 1;
    wct_ctx_switch(&w->sp, wm_sched_sp);
    w->waiting = 0;
    return w->ev;
}
static void wm_init_ctx(Win *w, int slot) {
    u64 top = (u64)&wm_stacks[slot][WM_STACK];
    top &= ~15ULL;
    u64 *sp = (u64 *)(top - 80);
    for (int i = 0; i < 8; i++) sp[i] = 0;
    sp[8] = (u64)(void *)wm_trampoline;
    w->sp = sp;
}
static void wm_z_remove(int slot) {
    int k = 0;
    for (int i = 0; i < wm_nz; i++) if (wm_z[i] != slot) wm_z[k++] = wm_z[i];
    wm_nz = k;
}
static void wm_raise(int slot) {
    wm_z_remove(slot);
    if (wm_nz < WM_MAX) wm_z[wm_nz++] = slot;
    wm_focus = slot;
    if (wm_wins[slot].used && wm_wins[slot].app == APP_TERMINAL) { wm_blink_on = 1; wm_blink_sec = -1; }
}
static int wm_top(int visible_only) {
    for (int i = wm_nz - 1; i >= 0; i--) {
        int s = wm_z[i];
        if (wm_wins[s].used && (!visible_only || !wm_wins[s].minimized)) return s;
    }
    return -1;
}
static int wm_find_app(int app) {
    for (int i = 0; i < WM_MAX; i++) if (wm_wins[i].used && wm_wins[i].app == app && wm_wins[i].alive) return i;
    return -1;
}
static void wm_close_slot(int slot) {
    Win *w = &wm_wins[slot];
    if (!w->used) return;
    if (wm_active && !wm_anim_suppress && !w->minimized) wm_anim_play(slot, 0);
    wm_z_remove(slot);
    wm_free_buf(w->buf);
    k_memset(w, 0, sizeof(Win));
    if (wm_focus == slot) wm_focus = wm_top(1);
    if (wm_cur == slot) wm_cur = -1;
}
static void wm_close_all(void) {
    wm_anim_suppress = 1;
    wm_anim_active = 0; wm_anim_slot = -1; wm_anim_p = 256;
    for (int i = 0; i < WM_MAX; i++) if (wm_wins[i].used) { wm_z_remove(i); wm_free_buf(wm_wins[i].buf); k_memset(&wm_wins[i], 0, sizeof(Win)); }
    wm_anim_suppress = 0;
    wm_nz = 0; wm_focus = -1; wm_cur = -1;
    wm_blk_n = 0; wm_pool_top = 0; wm_used_words = 0;
    wm_unbind();
    mouse_hide();
}
static void wm_proc_cleanup(void) { proc_cleanup_apps(); }

static int wm_open(int app, int arg) {
    if (app < 0 || app >= APP_COUNT) return -1;
    if (wm_apps[app].single) {
        int ex = wm_find_app(app);
        if (ex >= 0) {
            wm_wins[ex].minimized = 0;
            wm_raise(ex);
            wm_repaint_dock();
            if (!wm_anim_play(ex, 1)) wm_repaint_win(ex);
            return ex;
        }
    }
    int slot = -1;
    for (int i = 0; i < WM_MAX; i++) if (!wm_wins[i].used) { slot = i; break; }
    if (slot < 0) return -1;
    int bw = wm_apps[app].w + 2 * WM_PAD, bh = wm_apps[app].h + 2 * WM_PAD;
    u32 *buf = wm_alloc(bw * bh);
    if (!buf) return -1;
    for (int i = 0; i < bw * bh; i++) buf[i] = WM_KEY;
    Win *w = &wm_wins[slot];
    k_memset(w, 0, sizeof(Win));
    w->used = 1; w->alive = 1; w->app = app; w->arg = arg;
    w->buf = buf; w->w = wm_apps[app].w; w->h = wm_apps[app].h;
    int cascade = (wm_nz % 3) * 28;
    w->x = ((int)fb_w - w->w) / 2 + cascade;
    w->y = ((int)fb_h - w->h) / 2 - 24 + cascade;
    int maxx = (int)fb_w - w->w; if (maxx < 0) maxx = 0;
    int maxy = (int)fb_h - w->h - 4; if (maxy < 40) maxy = 40;
    if (w->x > maxx) w->x = maxx; if (w->x < 0) w->x = 0;
    if (w->y > maxy) w->y = maxy; if (w->y < 0) w->y = 0;
    w->s_win_x = w->x; w->s_win_y = w->y; w->s_win_w = w->w; w->s_win_h = w->h;
    w->s_cx0 = w->s_cy0 = w->s_cx1 = w->s_cy1 = -1;
    w->s_cx20 = w->s_cy20 = w->s_cx21 = w->s_cy21 = -1;
    w->s_dx0 = w->s_dy0 = w->s_dx1 = w->s_dy1 = -1;
    w->s_gt_active = 0; w->s_cur_attr = themes[cur_theme].fg;
    wm_init_ctx(w, slot);
    wm_z[wm_nz++] = slot;
    wm_focus = slot;
    if (app == APP_TERMINAL) { wm_blink_on = 1; wm_blink_sec = -1; }
    wm_enter(slot);              /* run until first ui_get_event() yield (draws its window) */
    wm_repaint_dock();
    if (!wm_anim_play(slot, 1)) wm_repaint_win(slot);
    return slot;
}
static int wm_resume(int slot, int ev) {
    Win *w = &wm_wins[slot];
    if (!w->used || !w->alive) return 0;
    w->ev = ev;
    w->waiting = 0;
    wm_enter(slot);
    if (w->launched && !w->alive) { wm_close_slot(slot); return 0; }
    return 1;
}

/* ---- window geometry: free resize (edge/corner ghost frame) + maximize/restore ---- */
static int wm_min_w(int app) {
    switch (app) {
    case APP_TERMINAL: return 420;
    case APP_FILES:    return 400;
    case APP_EDITOR:   return 480;
    case APP_CALC:     return 340;
    case APP_THEMES:   return 400;
    case APP_MONITOR:  return 520;
    case APP_CLOCK:    return 320;
    case APP_SYSTEM:   return 560;
    case APP_SETTINGS: return 560;
    case APP_HELP:     return 580;
    case APP_GAMES:    return 620;
    case APP_PAINT:    return 660;
    case APP_BROWSER:  return 680;
    case APP_WCTAPP:   return 440;
    }
    return 320;
}
static int wm_min_h(int app) {
    switch (app) {
    case APP_TERMINAL: return 260;
    case APP_FILES:    return 280;
    case APP_EDITOR:   return 300;
    case APP_CALC:     return 420;
    case APP_THEMES:   return 580;
    case APP_MONITOR:  return 420;
    case APP_CLOCK:    return 400;
    case APP_SYSTEM:   return 520;
    case APP_SETTINGS: return 580;
    case APP_HELP:     return 520;
    case APP_GAMES:    return 500;
    case APP_PAINT:    return 500;
    case APP_BROWSER:  return 420;
    case APP_WCTAPP:   return 320;
    }
    return 280;
}
static int wm_realloc_buf(Win *w, int ngw, int ngh) {
    int nw = ngw + 2 * WM_PAD, nh = ngh + 2 * WM_PAD;
    if (ngw <= 0 || ngh <= 0 || nw > DR_MAXW || nh > DR_MAXH) return 0;
    int words = nw * nh;
    int bi = -1;
    for (int i = 0; i < wm_blk_n; i++)
        if (&wm_pool[wm_blks[i].off] == w->buf) { bi = i; break; }
    if (bi < 0 || wm_blks[bi].size < words) {
        u32 *nb = wm_alloc(words);
        if (!nb) return 0;              /* keep old geometry/buffer on OOM */
        if (bi >= 0) wm_free_buf(w->buf);
        w->buf = nb;
    }
    for (int i = 0; i < words; i++) w->buf[i] = WM_KEY;
    w->w = ngw; w->h = ngh;
    return 1;
}
static int wm_apply_geom(int slot, int nx, int ny, int nw, int nh, int ev) {
    Win *w = &wm_wins[slot];
    if (!w->used) return 0;
    if (!wm_realloc_buf(w, nw, nh)) return 0;
    w->x = nx; w->y = ny;
    w->s_win_x = nx; w->s_win_y = ny; w->s_win_w = nw; w->s_win_h = nh;
    if (w->alive && w->waiting) wm_resume(slot, ev);
    return 1;
}
static void wm_toggle_max(int slot) {
    Win *w = &wm_wins[slot];
    if (!w->used) return;
    int ox = w->x, oy = w->y, ow = w->w, oh = w->h;
    int ok = 0;
    if (!w->maxed) {
        int nx = 0, ny = 0;
        int nw = (int)fb_w, nh = (int)fb_h;
        int minw = wm_min_w(w->app), minh = wm_min_h(w->app);
        if (nw < minw) nw = minw;
        if (nh < minh) nh = minh;
        w->rest_x = w->x; w->rest_y = w->y; w->rest_w = w->w; w->rest_h = w->h;
        ok = wm_apply_geom(slot, nx, ny, nw, nh, EV_RESIZE);
        if (ok) w->maxed = 1;
    } else {
        ok = wm_apply_geom(slot, w->rest_x, w->rest_y, w->rest_w, w->rest_h, EV_RESIZE);
        if (ok) w->maxed = 0;
    }
    if (ok) {
        int x0 = ox < w->x ? ox : w->x, y0 = oy < w->y ? oy : w->y;
        int x1 = ox + ow > w->x + w->w ? ox + ow : w->x + w->w;
        int y1 = oy + oh > w->y + w->h ? oy + oh : w->y + w->h;
        wm_repaint_rect(x0 - WM_PAD - 2, y0 - WM_PAD - 2, x1 - x0 + 2 * WM_PAD + 4, y1 - y0 + 2 * WM_PAD + 4);
        wm_repaint_dock();
    }
}

/* ---- floating dock: pinned apps/files + running apps, icon-only; red dot = running, red line = minimized ---- */
static int dock_is_pinned(int id) {
    for (int i = 0; i < dock_n; i++) if (dock_pins[i] == id) return 1;
    return 0;
}
static void dock_toggle_pin(int id) {
    int at = -1;
    for (int i = 0; i < dock_n; i++) if (dock_pins[i] == id) { at = i; break; }
    if (at >= 0) {
        for (int i = at; i + 1 < dock_n; i++) dock_pins[i] = dock_pins[i + 1];
        dock_n--;
    } else if (dock_n < STORE_DOCK_MAX && (id >= 0 && id < APP_COUNT)) {
        int dup = 0;
        for (int i = 0; i < dock_n; i++) if (dock_pins[i] == id) dup = 1;
        if (!dup) dock_pins[dock_n++] = id;
    } else if (dock_n < STORE_DOCK_MAX && id >= 100 && id - 100 < ramfs_n) {
        dock_pins[dock_n++] = id;
    }
    store_dirty = 1;
}
static void dock_on_ramfs_del(int e) {
    int w = 0;
    for (int i = 0; i < dock_n; i++) {
        int id = dock_pins[i];
        if (id == 100 + e) continue;
        if (id > 100 + e) id--;
        dock_pins[w++] = id;
    }
    dock_n = w;
    store_dirty = 1;
}
static int dock_build(int *ids) {
    int n = 0;
    for (int i = 0; i < dock_n && n < DOCK_MAX; i++) {
        int id = dock_pins[i];
        if (id >= 0 && id < APP_COUNT) { ids[n++] = id; }
        else if (id >= 100 && id - 100 >= 0 && id - 100 < ramfs_n) { ids[n++] = id; }
    }
    for (int i = 0; i < wm_nz && n < DOCK_MAX; i++) {
        int s = wm_z[i]; Win *w = &wm_wins[s];
        if (!w->used) continue;
        int app = w->app, seen = 0;
        for (int k = 0; k < n; k++) if (ids[k] == app) { seen = 1; break; }
        if (!seen) ids[n++] = app;
    }
    return n;
}
static int dock_running(int app, int *any_visible) {
    int any = 0, vis = 0;
    for (int i = 0; i < WM_MAX; i++) if (wm_wins[i].used && wm_wins[i].app == app) {
        any = 1; if (!wm_wins[i].minimized) vis = 1;
    }
    if (any_visible) *any_visible = vis;
    return any;
}
static void wm_dock_activate(int id) {
    if (id >= 100) {
        int e = id - 100;
        if (e >= 0 && e < ramfs_n) wm_open(ramfs_is_bmp(e) ? APP_PAINT : APP_FILES, e);
        return;
    }
    if (id < 0 || id >= APP_COUNT) return;
    int top = -1;
    for (int i = wm_nz - 1; i >= 0; i--) {
        int s = wm_z[i];
        if (wm_wins[s].used && wm_wins[s].app == id) { top = s; break; }
    }
    if (top < 0) { wm_open(id, -1); return; }
    Win *w = &wm_wins[top];
    if (w->minimized) {
        for (int i = 0; i < WM_MAX; i++) if (wm_wins[i].used && wm_wins[i].app == id) wm_wins[i].minimized = 0;
        wm_raise(top);
        for (int i = 0; i < WM_MAX; i++) if (wm_wins[i].used && wm_wins[i].app == id) wm_repaint_win(i);
    } else if (wm_focus == top) {
        int rs[WM_MAX], rn = 0;
        for (int i = 0; i < WM_MAX; i++) if (wm_wins[i].used && wm_wins[i].app == id) { wm_wins[i].minimized = 1; rs[rn++] = i; }
        wm_focus = wm_top(1);
        for (int k = 0; k < rn; k++) wm_repaint_win(rs[k]);
    } else {
        wm_raise(top);
        wm_repaint_win(top);
    }
    wm_repaint_dock();
}
static void dock_measure(int W, const int *ids, int n, int *slot_o, int *w_o, int *x0_o) {
    (void)ids;
    int slot = DOCK_SLOT;
    if (n > 0 && n * slot + 24 > W - 40) slot = (W - 64) / n;
    if (slot < 30) slot = 30;
    int w = n * slot + 20;
    if (w > W - 8) w = W - 8;
    if (w < 24) w = 24;
    *slot_o = slot; *w_o = w; *x0_o = (W - w) / 2;
}
static int dock_ease_step(int cur, int tgt, int dt, int ms) {
    int diff = tgt - cur;
    if (diff == 0) return cur;
    int step = diff * dt / ms;
    if (step == 0) step = diff > 0 ? 1 : -1;
    int n = cur + step;
    if ((diff > 0 && n > tgt) || (diff < 0 && n < tgt)) n = tgt;
    return n;
}
static void dock_anim_init(void) {
    for (int i = 0; i < 160; i++) { dock_anim_seen[i] = 0; dock_anim_x[i] = 0; dock_anim_pop[i] = 0; dock_anim_hover[i] = 0; }
    dock_intro_p = 0; dock_bar_w_anim = 0; dock_bar_w_seen = 0; dock_anim_last = desk_rdtsc();
}
/* per-frame dock animation: slide-up intro, smooth icon reflow/pop and hover lift */
static void dock_anim_tick(void) {
    if (!wm_active) return;
    u64 now = desk_rdtsc();
    int dt = (int)desk_ms_ticks(now - dock_anim_last);
    if (dt < 16) return;
    if (dt > 50) dt = 50;
    dock_anim_last = now;
    int changed = 0;
    if (dock_intro_p < 256) { dock_intro_p += dt * 256 / 420; if (dock_intro_p > 256) dock_intro_p = 256; changed = 1; }
    int ids[DOCK_MAX];
    int n = dock_build(ids);
    int slot, w, x0;
    dock_measure((int)fb_w, ids, n, &slot, &w, &x0);
    if (!dock_bar_w_seen) { dock_bar_w_seen = 1; dock_bar_w_anim = w; }
    if (dock_bar_w_anim != w) { dock_bar_w_anim = dock_ease_step(dock_bar_w_anim, w, dt, 110); changed = 1; }
    int y0 = (int)fb_h - DOCK_YOFF;
    int hover_id = -1;
    if (ms_y >= y0 - 8 && ms_y <= y0 + DOCK_H + 6) {
        for (int i = 0; i < n; i++) {
            int sx = x0 + 10 + i * slot;
            if (ms_x >= sx && ms_x < sx + slot) { hover_id = ids[i]; break; }
        }
    }
    for (int i = 0; i < n; i++) {
        int id = ids[i], tx = x0 + 10 + i * slot;
        if (!dock_anim_seen[id]) {
            dock_anim_seen[id] = 1; dock_anim_x[id] = tx;
            dock_anim_pop[id] = 0; dock_anim_hover[id] = 0; changed = 1;
        } else if (dock_anim_x[id] != tx) {
            dock_anim_x[id] = dock_ease_step(dock_anim_x[id], tx, dt, 110); changed = 1;
        }
        if (dock_anim_pop[id] < 256) { dock_anim_pop[id] += dt * 256 / 220; if (dock_anim_pop[id] > 256) dock_anim_pop[id] = 256; changed = 1; }
    }
    for (int id = 0; id < 160; id++) if (dock_anim_seen[id]) {
        int tgt = (id == hover_id) ? 256 : 0;
        if (dock_anim_hover[id] != tgt) { dock_anim_hover[id] = dock_ease_step(dock_anim_hover[id], tgt, dt, 90); changed = 1; }
    }
    if (changed) wm_repaint_dock();
}
static u32 wm_blend1(int x, int y, u32 tint, int alpha) {
    u32 bg = fb_getpx(x, y);
    return mixc(bg, tint, alpha);
}
/* alpha-blended rounded rect with vertical gradient (true see-through glass) */
static void wm_glass_round(int x, int y, int w, int h, int r, u32 ctop, u32 cbot, int alpha) {
    if (w <= 0 || h <= 0) return;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    int cx0, cy0, cx1, cy1;
    fb_clip_bounds(&cx0, &cy0, &cx1, &cy1);
    int jx0 = y < cy0 ? cy0 - y : 0, jx1 = y + h > cy1 ? cy1 - y : h;
    for (int j = jx0; j < jx1; j++) {
        int inset = 0;
        if (r > 0) {
            int d;
            if (j < r) { d = r - j; inset = r - g_sqrt(r * r - d * d); }
            else if (j >= h - r) { d = j - (h - r) + 1; inset = r - g_sqrt(r * r - d * d); }
        }
        int i0 = inset, i1 = w - inset;
        if (x + i0 < cx0) i0 = cx0 - x;
        if (x + i1 > cx1) i1 = cx1 - x;
        if (i0 >= i1) continue;
        u32 tint = mixc(ctop, cbot, h > 1 ? j * 255 / (h - 1) : 0);
        int py = y + j;
        for (int i = i0; i < i1; i++) {
            int px = x + i;
            fb_pixel(px, py, wm_blend1(px, py, tint, alpha));
        }
    }
}
static void wm_blend_hline(int x, int y, int w, u32 tint, int alpha) {
    int cx0, cy0, cx1, cy1;
    fb_clip_bounds(&cx0, &cy0, &cx1, &cy1);
    if (y < cy0 || y >= cy1) return;
    int i0 = 0, i1 = w;
    if (x + i0 < cx0) i0 = cx0 - x;
    if (x + i1 > cx1) i1 = cx1 - x;
    for (int i = i0; i < i1; i++) {
        int px = x + i;
        fb_pixel(px, y, wm_blend1(px, y, tint, alpha));
    }
}
/* dock stores app ids; draw_icon() uses legacy desktop icon numbering
 * (9=games,10=paint,11=browser,12=help) */
static int wm_icon_id_for_app(int app) {
    if (app == APP_HELP) return 12;
    if (app == APP_GAMES) return 9;
    if (app == APP_PAINT) return 10;
    if (app == APP_BROWSER) return 11;
    return app;
}
static void wm_draw_dock(int W, int H, int xp, const Pal *p) {
    int ids[DOCK_MAX];
    int n = dock_build(ids);
    int slot, w, x0;
    dock_measure(W, ids, n, &slot, &w, &x0);
    int isz = DOCK_ICON; if (isz > slot - 10) isz = slot - 10;
    int y0 = H - DOCK_YOFF, h = DOCK_H;
    dock_x0 = x0; dock_y0 = y0; dock_w = w;
    int intro = dock_intro_p; if (intro > 256) intro = 256;
    if (intro < 0) intro = 0;
    int dy = y0 + (256 - intro) * 54 / 256;
    int bw = dock_bar_w_anim ? dock_bar_w_anim : w;
    if (bw < 24) bw = 24; if (bw > W - 8) bw = W - 8;
    int bx0 = (W - bw) / 2;
    int alpha = 62 + 95 * intro / 256;      /* 62..157: translucent glass */
    u32 gt = xp ? g_rgb(74, 142, 242) : mixc(p->panel, p->w1, 105);
    u32 gb = xp ? g_rgb(22, 88, 214) : mixc(p->panel, 0x000000, 88);
    u32 rim = xp ? g_rgb(156, 204, 255) : mixc(p->panel, p->accent2, 125);
    wm_glass_round(bx0 + 2, dy + 5, bw, h, 20, 0x000000, 0x000000, 40);
    wm_glass_round(bx0, dy, bw, h, 20, gt, gb, alpha);
    wm_blend_hline(bx0 + 20, dy + 1, bw - 40, 0xFFFFFF, 120 + intro * 40 / 256);
    wm_blend_hline(bx0 + 24, dy + h - 2, bw - 48, rim, 140 + intro * 50 / 256);
    dock_hn = 0;
    for (int i = 0; i < n; i++) {
        int id = ids[i];
        int sx = x0 + 10 + i * slot;
        int ax = dock_anim_seen[id] ? dock_anim_x[id] : sx;
        int pop = dock_anim_seen[id] ? dock_anim_pop[id] : 256;
        int hf = dock_anim_hover[id];
        int running = 0, visible = 0;
        if (id < 100) running = dock_running(id, &visible);
        int focused = (id < 100 && wm_focus >= 0 && wm_wins[wm_focus].used && wm_wins[wm_focus].app == id && !wm_wins[wm_focus].minimized);
        if (focused) {
            u32 ft = xp ? g_rgb(118, 178, 255) : mixc(p->accent, p->w1, 95);
            wm_glass_round(ax + 2, dy + 7, slot - 4, h - 14, 12, ft, ft, 78 + hf * 50 / 256);
        }
        if (hf > 0) {
            u32 ht = xp ? g_rgb(164, 210, 255) : mixc(p->accent2, 0xFFFFFF, 85);
            wm_glass_round(ax + 3, dy + 5, slot - 6, h - 10, 14, ht, ht, hf * 105 / 256);
        }
        int sz = (isz * (150 + 106 * pop / 256)) / 256;
        if (sz < 12) sz = 12;
        int lift = (hf * 7) / 256;
        if (hf > 0) sz += (hf * 5) / 256;
        if (sz > slot - 6) sz = slot - 6;
        int ix = ax + (slot - sz) / 2, iy = dy + (h - sz) / 2 - lift;
        if (id < 100) draw_icon(wm_icon_id_for_app(id), ix, iy, sz);
        else draw_fs_icon(ramfs[id - 100].is_dir, ix, iy, sz);
        if (running && visible) g_circle(ix + sz - 1, iy + sz - 1, 4, 0xFF3B30);
        if (running && !visible) g_fill(ax + slot / 2 - 12, dy + h - 8, 24, 3, 0xFF3B30);
        dock_hx0[dock_hn] = sx; dock_hx1[dock_hn] = sx + slot; dock_hid[dock_hn] = id; dock_hn++;
    }
    /* power button centered under the dock */
    int cx = W / 2, cy = H - 20;
    g_circle(cx, cy, 16, xp ? g_rgb(255,255,255) : mixc(p->panel, 0xFFFFFF, 190));
    g_circle(cx, cy, 14, g_rgb(214,58,54));
    g_circle(cx, cy + 2, 7, 0xFFFFFF);
    g_circle(cx, cy + 2, 5, g_rgb(214,58,54));
    g_fill(cx - 1, cy - 7, 3, 9, 0xFFFFFF);
}
/* ---- taskbar replacement: floating icon dock + power button under it ---- */
static void wm_draw_taskbar(void) {
    const Pal *p = pal();
    wm_draw_dock((int)fb_w, (int)fb_h, ui_is_xp(), p);
}
/* dirty-rect compositor: compose desktop + windows + dock in an off-screen strip buffer,
 * then copy the finished strip to the framebuffer once (no intermediate flicker / black frames) */
static void wm_repaint_rect(int rx, int ry, int rw, int rh) {
    if (!wm_active) return;
    int x0 = rx, y0 = ry, x1 = rx + rw, y1 = ry + rh;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)fb_w) x1 = (int)fb_w;
    if (y1 > (int)fb_h) y1 = (int)fb_h;
    if (x0 >= x1 || y0 >= y1) return;
    if (!ms_cursor_on) ms_enabled = 1;
    mouse_hide();
    ms_enabled = 1;
    for (int ty = y0; ty < y1; ty += WM_COMP_H) {
        int th = y1 - ty; if (th > WM_COMP_H) th = WM_COMP_H;
        for (int tx = x0; tx < x1; tx += WM_COMP_W) {
            int tw = x1 - tx; if (tw > WM_COMP_W) tw = WM_COMP_W;
            rt_set(wm_comp_buf, tx, ty, tw, th);
            fb_set_clip(tx, ty, tw, th);
            draw_desktop();
            for (int i = 0; i < wm_nz; i++) {
                int s = wm_z[i]; Win *w = &wm_wins[s];
                if (!w->used || w->minimized) continue;
                if (wm_anim_active && s == wm_anim_slot) wm_blit_anim(w);
                else wm_blit(w);
            }
            wm_draw_taskbar();
            ime_draw_overlay();
            rt_clear();
            fb_copy_rect(tx, ty, tw, th, wm_comp_buf, tw);
        }
    }
    fb_clear_clip();
    wm_last_theme = cur_theme;
    mouse_show();
}
static void wm_repaint_ime(void) {
    int x, y, w, h;
    ime_overlay_bounds(&x, &y, &w, &h);
    wm_repaint_rect(x, y, w, h);
}
static void wm_repaint_win(int slot) {
    if (slot < 0 || slot >= WM_MAX) return;
    Win *w = &wm_wins[slot];
    if (!w->used) return;
    int pad = WM_PAD + 2;
    wm_repaint_rect(w->x - pad, w->y - pad, w->w + 2 * pad, w->h + 2 * pad);
}
/* union of two window footprints (old + new position/size) */
static void wm_repaint_union(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh) {
    int x0 = ax < bx ? ax : bx, y0 = ay < by ? ay : by;
    int x1 = ax + aw > bx + bw ? ax + aw : bx + bw;
    int y1 = ay + ah > by + bh ? ay + ah : by + bh;
    int pad = WM_PAD + 2;
    wm_repaint_rect(x0 - pad, y0 - pad, x1 - x0 + 2 * pad, y1 - y0 + 2 * pad);
}
static void wm_repaint_dock(void) {
    int W = (int)fb_w, H = (int)fb_h;
    int ids[DOCK_MAX];
    int n = dock_build(ids);
    int slot, w, x0;
    dock_measure(W, ids, n, &slot, &w, &x0);
    int bw = dock_bar_w_anim ? dock_bar_w_anim : w;
    int maxw = bw > w ? bw : w;
    int pad = 20;
    int rx = W / 2 - maxw / 2 - pad, rw = maxw + 2 * pad;
    int ry = H - DOCK_YOFF - 18, rh = H - ry;
    wm_repaint_rect(rx, ry, rw, rh);
}
/* play window zoom/fade open or close animation using only dirty-rect strip composition */
static int wm_anim_play(int slot, int opening) {
    if (!wm_active || wm_anim_suppress || slot < 0 || slot >= WM_MAX) return 0;
    Win *w = &wm_wins[slot];
    if (!w->used || w->minimized) return 0;
    int steps = opening ? 10 : 8;
    int px0 = 0, py0 = 0, px1 = 0, py1 = 0, has_prev = 0;
    if (!opening) { wm_anim_rect(w, 256, &px0, &py0, &px1, &py1); has_prev = 1; }
    wm_anim_active = 1; wm_anim_slot = slot;
    for (int f = 0; f <= steps; f++) {
        int t = f * 256 / steps;
        int p = opening ? t : 256 - t;
        int nx0 = 0, ny0 = 0, nx1 = 0, ny1 = 0;
        if (p > 0) wm_anim_rect(w, p, &nx0, &ny0, &nx1, &ny1);
        int rx0 = 0, ry0 = 0, rx1 = 0, ry1 = 0, has_r = 0;
        if (has_prev) { rx0 = px0; ry0 = py0; rx1 = px1; ry1 = py1; has_r = 1; }
        if (nx1 > nx0 && ny1 > ny0) {
            if (has_r) {
                if (nx0 < rx0) rx0 = nx0; if (ny0 < ry0) ry0 = ny0;
                if (nx1 > rx1) rx1 = nx1; if (ny1 > ry1) ry1 = ny1;
            } else { rx0 = nx0; ry0 = ny0; rx1 = nx1; ry1 = ny1; has_r = 1; }
        }
        if (has_r) {
            wm_anim_p = p;
            wm_repaint_rect(rx0 - 2, ry0 - 2, rx1 - rx0 + 4, ry1 - ry0 + 4);
        }
        px0 = nx0; py0 = ny0; px1 = nx1; py1 = ny1; has_prev = (nx1 > nx0 && ny1 > ny0);
        if (f < steps) {
            u64 until = desk_rdtsc() + desk_tsc_hz / 60;
            while (desk_rdtsc() < until) { input_poll(); __asm__ volatile("pause"); }
        }
    }
    wm_anim_active = 0; wm_anim_slot = -1; wm_anim_p = 256;
    return 1;
}
/* repaint the focused window straight to the screen while an app is in a mouse-drag loop */
static void wm_live_flush(void) {
    if (!wm_active || wm_cur < 0 || !wm_wins[wm_cur].used) return;
    Win *w = &wm_wins[wm_cur];
    rt_clear();
    wm_repaint_win(wm_cur);
    rt_set(w->buf, w->x - WM_PAD, w->y - WM_PAD, w->w + 2 * WM_PAD, w->h + 2 * WM_PAD);
    ms_enabled = 0;
}
static void wm_live_restore(void) {
    if (!wm_active || wm_cur < 0 || !wm_wins[wm_cur].used) return;
    Win *w = &wm_wins[wm_cur];
    rt_clear(); mouse_hide(); ms_enabled = 1;
    rt_set(w->buf, w->x - WM_PAD, w->y - WM_PAD, w->w + 2 * WM_PAD, w->h + 2 * WM_PAD);
    ms_enabled = 0;
}
static void wm_repaint_all(void) {
    wm_repaint_rect(0, 0, (int)fb_w, (int)fb_h);
}

/* ---- resize hit-testing & ghost-frame edge resize (2px flat outline, like drag) ---- */
static int wm_resize_mode(Win *w, int mx, int my) {
    int x0 = w->x, y0 = w->y, x1 = w->x + w->w - 1, y1 = w->y + w->h - 1;
    if (mx < x0 - 5 || mx > x1 + 5 || my < y0 - 4 || my > y1 + 5) return 0;
    int m = 0;
    if (mx <= x0 + 5) m |= 1;
    else if (mx >= x1 - 5) m |= 2;
    if (my <= y0 + 3) m |= 4;
    else if (my >= y1 - 5) m |= 8;
    return m;
}
static int wm_max_hit(Win *w, int mx, int my) {
    if (ui_is_xp()) {
        int x0 = w->x + w->w - 66, x1 = w->x + w->w - 42;
        int y0 = w->y + 10, y1 = w->y + 32;
        if (w->app == APP_TERMINAL) { x0 = w->x + w->w - 66; x1 = w->x + w->w - 42; y0 = w->y + 11; y1 = w->y + 31; }
        return mx >= x0 && mx <= x1 && my >= y0 && my <= y1;
    }
    int cx = w->x + (w->app == APP_TERMINAL ? 74 : 68);
    int cy = w->y + (w->app == APP_TERMINAL ? 24 : 22);
    return (mx - cx) * (mx - cx) + (my - cy) * (my - cy) <= 12 * 12;
}
static void wm_resize(int slot, int mx, int my, int mode) {
    Win *w = &wm_wins[slot];
    int minw = wm_min_w(w->app), minh = wm_min_h(w->app);
    int ox = w->x, oy = w->y, ow = w->w, oh = w->h;
    int rx1 = ox + ow, by1 = oy + oh;
    int nx = ox, ny = oy, nw = ow, nh = oh;
    int H = (int)fb_h, W = (int)fb_w;
    int docktop = H - 4;
    dr_x = ox; dr_y = oy; dr_w = ow; dr_h = oh;
    mouse_hide(); ms_enabled = 1;
    dr_save(); dr_draw(); mouse_show();
    for (;;) {
        input_poll();
        int tx0 = ox, ty0 = oy, tx1 = rx1, ty1 = by1;
        if (mode & 1) { tx0 = ms_x; if (tx0 < 0) tx0 = 0; if (tx0 > rx1 - minw) tx0 = rx1 - minw; }
        if (mode & 2) { tx1 = ms_x + 1; if (tx1 > W) tx1 = W; if (tx1 < ox + minw) tx1 = ox + minw; }
        if (mode & 4) { ty0 = ms_y; if (ty0 < 0) ty0 = 0; if (ty0 > by1 - minh) ty0 = by1 - minh; }
        if (mode & 8) { ty1 = ms_y + 1; if (ty1 > docktop) ty1 = docktop; if (ty1 < oy + minh) ty1 = oy + minh; }
        nx = tx0; ny = ty0; nw = tx1 - tx0; nh = ty1 - ty0;
        if (nx != dr_x || ny != dr_y || nw != dr_w || nh != dr_h) {
            mouse_hide(); dr_restore();
            dr_x = nx; dr_y = ny; dr_w = nw; dr_h = nh;
            dr_save(); dr_draw(); mouse_show();
        }
        if (!(ms_btn & 1)) break;
        __asm__ volatile("pause");
    }
    mouse_hide(); dr_restore();
    ms_click_x = -1;
    if (nx != ox || ny != oy || nw != ow || nh != oh) {
        wm_apply_geom(slot, nx, ny, nw, nh, EV_RESIZE);
        w->maxed = 0;
        wm_repaint_union(ox, oy, ow, oh, nx, ny, nw, nh);
        wm_repaint_dock();
    }
}
/* ---- window drag: ghost 2px outline (default) or live full drag, switchable in Settings ---- */
static void wm_drag(int slot, int cx, int cy) {
    Win *w = &wm_wins[slot];
    int offx = cx - w->x, offy = cy - w->y;
    int maxx = (int)fb_w - w->w; if (maxx < 0) maxx = 0;
    int maxy = (int)fb_h - w->h - 4; if (maxy < 40) maxy = 40;
    int tx = w->x, ty = w->y;
    if (tx < 0) tx = 0; if (tx > maxx) tx = maxx;
    if (ty < 0) ty = 0; if (ty > maxy) ty = maxy;
    if (store_img.drag_full) {
        /* full drag: window itself follows the mouse every frame (partial redraw of old+new rect) */
        mouse_hide(); ms_enabled = 1;
        for (;;) {
            input_poll();
            int nx = ms_x - offx, ny = ms_y - offy;
            if (nx < 0) nx = 0; if (nx > maxx) nx = maxx;
            if (ny < 0) ny = 0; if (ny > maxy) ny = maxy;
            if (nx != w->x || ny != w->y) {
                int ox = w->x, oy = w->y;
                w->x = nx; w->y = ny;
                w->s_win_x = nx; w->s_win_y = ny;
                wm_repaint_union(ox, oy, w->w, w->h, nx, ny, w->w, w->h);
            }
            if (!(ms_btn & 1)) break;
            __asm__ volatile("pause");
        }
        ms_click_x = -1;
        if (w->used && w->alive && w->waiting) wm_resume(slot, EV_DRAG);   /* app redraws its canvas using the new win_x/win_y */
        if (w->used) wm_repaint_win(slot);
        return;
    }
    dr_w = w->w; dr_h = w->h; dr_x = tx; dr_y = ty;
    mouse_hide(); ms_enabled = 1;
    dr_save(); dr_draw(); mouse_show();
    for (;;) {
        input_poll();
        int nx = ms_x - offx, ny = ms_y - offy;
        if (nx < 0) nx = 0; if (nx > maxx) nx = maxx;
        if (ny < 0) ny = 0; if (ny > maxy) ny = maxy;
        if (nx != dr_x || ny != dr_y) {
            mouse_hide(); dr_restore();
            dr_x = nx; dr_y = ny;
            dr_save(); dr_draw(); mouse_show();
        }
        if (!(ms_btn & 1)) break;
        __asm__ volatile("pause");
    }
    int fx = dr_x, fy = dr_y;
    int ox = w->x, oy = w->y;
    mouse_hide(); dr_restore();
    w->x = fx; w->y = fy;
    w->s_win_x = fx; w->s_win_y = fy;
    ms_click_x = -1;
    if (w->used && w->alive && w->waiting) wm_resume(slot, EV_DRAG);   /* app redraws its canvas using the new win_x/win_y */
    if (w->used) wm_repaint_union(ox, oy, w->w, w->h, fx, fy, w->w, w->h);
}
static int wm_win_at(int mx, int my) {
    for (int i = wm_nz - 1; i >= 0; i--) {
        int s = wm_z[i]; Win *w = &wm_wins[s];
        if (!w->used || w->minimized) continue;
        if (mx >= w->x - WM_PAD && mx <= w->x + w->w + WM_PAD && my >= w->y - WM_PAD && my <= w->y + w->h + WM_PAD) return s;
    }
    return -1;
}
static int wm_close_rect_hit(Win *w, int mx, int my) {
    if (mx >= w->s_cx0 && mx <= w->s_cx1 && my >= w->s_cy0 && my <= w->s_cy1 && w->s_cx0 >= 0) return 1;
    if (mx >= w->s_cx20 && mx <= w->s_cx21 && my >= w->s_cy20 && my <= w->s_cy21 && w->s_cx20 >= 0) return 1;
    return 0;
}
static int wm_drag_rect_hit(Win *w, int mx, int my) {
    return w->s_dx0 >= 0 && mx >= w->s_dx0 && mx <= w->s_dx1 && my >= w->s_dy0 && my <= w->s_dy1;
}

/* ---- per-second timer: taskbar clock, clock app redraw, terminal cursor blink ---- */
static void gt_cursor_blink_toggle(void);
static u64 wm_game_tick_t;
static void wm_tick(void) {
    int Y, M, D, h, mi, s; cmos_now(&Y, &M, &D, &h, &mi, &s);
    if (wm_tick_sec < 0) { wm_tick_sec = s; wm_blink_sec = s; wm_game_tick_t = desk_rdtsc(); return; }
    if (s != wm_tick_sec) {
        wm_tick_sec = s;
        store_poll();                      /* persist files / accounts / theme / icon positions */
        if (wm_focus >= 0) {
            Win *cw = &wm_wins[wm_focus];
            if (cw->used && cw->alive && (cw->app == APP_CLOCK || cw->app == APP_GAMES || cw->app == APP_WCTAPP) && !cw->minimized && cw->waiting) {
                wm_resume(wm_focus, EV_TICK);
                if (wm_wins[wm_focus].used) wm_repaint_win(wm_focus);
                else wm_repaint_all();
            }
        }
        int ts = wm_find_app(APP_TERMINAL);
        if (ts >= 0 && wm_wins[ts].used && wm_wins[ts].waiting && !wm_wins[ts].minimized && wm_focus == ts) {
            Win *tw = &wm_wins[ts];
            if (tw->s_gt_active) {
                wm_bind(tw);
                gt_cursor_blink_toggle();
                rt_clear(); gt_active = 0;
                wm_repaint_win(ts);
            }
        }
    }
    /* classic games: ~12 fps step while focused */
    u64 now = desk_rdtsc();
    if (desk_ms_ticks(now - wm_game_tick_t) >= 85) {
        wm_game_tick_t = now;
        int gs = wm_find_app(APP_GAMES);
        if (gs >= 0 && wm_focus == gs && wm_wins[gs].used && wm_wins[gs].alive && wm_wins[gs].waiting && !wm_wins[gs].minimized) {
            wm_resume(gs, EV_TICK);
            if (wm_wins[gs].used) wm_repaint_win(gs);
            else wm_repaint_all();
        }
    }
    dock_anim_tick();   /* dock slide-up intro / reflow / hover lift (dirty-rect only) */
}
/* wrapper so wm.h does not depend on blink state beyond gterm */
static void gt_cursor_blink_toggle(void) {
    if (wm_blink_sec != wm_tick_sec) { wm_blink_sec = wm_tick_sec; wm_blink_on = !wm_blink_on; }
    gt_blink(wm_blink_on);
}

/* ---- composite desktop loop (multi-window) ---- */
static int wm_icon_to_app(int hit) {
    if (hit == 9) return APP_GAMES;
    if (hit == 10) return APP_PAINT;
    if (hit == 11) return APP_BROWSER;
    return hit;
}
static void wm_open_icon(int hit) {
    if (hit < N_ICONS) {
        wm_open(wm_icon_to_app(hit), -1);
    } else {
        int fs[RAMFS_MAX]; int nfs = desk_fs_list(fs);
        int idx = hit - N_ICONS;
        if (idx >= 0 && idx < nfs) wm_open(ramfs_is_bmp(fs[idx]) ? APP_PAINT : (ramfs_is_wctapp(fs[idx]) ? APP_WCTAPP : APP_FILES), fs[idx]);
    }
}
static void wm_click(int mx, int my) {
    int H = (int)fb_h;
    if (my >= dock_y0 && my <= dock_y0 + DOCK_H) {
        for (int i = 0; i < dock_hn; i++) {
            if (mx >= dock_hx0[i] && mx < dock_hx1[i]) { wm_dock_activate(dock_hid[i]); return; }
        }
        /* translucent empty dock area: let clicks pass through to windows below */
    }
    int pcx = (int)fb_w / 2, pcy = H - 20;
    if ((mx - pcx) * (mx - pcx) + (my - pcy) * (my - pcy) <= 18 * 18) {
        store_sync();
        power_off_system();
        for (;;) __asm__ volatile("cli; hlt");
    }
    int slot = wm_win_at(mx, my);
    if (slot >= 0) {
        Win *w = &wm_wins[slot];
        static int tb_slot = -1; static u64 tb_t;
        int close_hit = wm_close_rect_hit(w, mx, my);
        int max_hit = (!close_hit) && wm_max_hit(w, mx, my);
        int rmode = (!close_hit && !max_hit) ? wm_resize_mode(w, mx, my) : 0;
        int drag_hit = (!close_hit && !max_hit && !rmode) && wm_drag_rect_hit(w, mx, my);
        int was_focus = (wm_focus == slot);
        if (!was_focus) { wm_raise(slot); wm_repaint_win(slot); wm_repaint_dock(); }
        if (max_hit) { wm_toggle_max(slot); return; }
        if (rmode) { wm_resize(slot, mx, my, rmode); return; }
        if (drag_hit) {
            u64 now = desk_rdtsc();
            if (tb_slot == slot && desk_ms_ticks(now - tb_t) < 430) {
                tb_slot = -1;
                wm_toggle_max(slot);
                return;
            }
            tb_slot = slot; tb_t = now;
            if (w->maxed) return;             /* double-click restores; single drag ignored while maximized */
            wm_drag(slot, mx, my);
            return;
        }
        tb_slot = -1;
        ui_click_x = mx; ui_click_y = my;
        int owx = w->x, owy = w->y, oww = w->w, owh = w->h;
        wm_resume(slot, EV_CLICK);
        if (wm_wins[slot].used) {
            if (cur_theme != wm_last_theme) wm_repaint_all();
            else wm_repaint_win(slot);
        } else {
            wm_repaint_union(owx, owy, oww, owh, owx, owy, oww, owh);
            wm_repaint_dock();
        }
        return;
    }
    /* desktop background */
    int changed = 0;
    if (wm_focus != -1) { wm_focus = -1; changed = 1; }
    int hit = desk_icon_hit(mx, my);
    if (hit >= 0) {
        desk_sel = hit;
        wm_open_icon(hit);
        return;
    }
    if (changed) wm_repaint_dock();
}

/* ================= right-click context menu + modal text dialog ================= */
#define WM_MROW 24
static void wm_menu_layout(const char *title, const char **items, int n, int px, int py, int *ox, int *oy, int *omw, int *omh, int *otop) {
    int wmax = 0;
    for (int i = 0; i < n; i++) { int l = g_len(items[i]); if (l > wmax) wmax = l; }
    int top = 0;
    if (title && title[0]) { top = 24; int l = g_len(title); if (l > wmax) wmax = l; }
    int mw = wmax + 28; if (mw < 112) mw = 112;
    int mh = 10 + top + n * WM_MROW;
    if (px + mw > (int)fb_w - 4) px = (int)fb_w - 4 - mw;
    if (py + mh > (int)fb_h - 64) py = (int)fb_h - 64 - mh;
    if (px < 4) px = 4;
    if (py < 0) py = 0;
    *ox = px; *oy = py; *omw = mw; *omh = mh; *otop = top;
}
static void wm_menu_paint(const char *title, const char **items, int n, int x, int y, int mw, int mh, int top, int hover) {
    const Pal *p = pal();
    g_round(x + 3, y + 4, mw, mh, 8, mixc(p->panel, 0x000000, 80));
    g_round(x, y, mw, mh, 8, mixc(p->accent, p->panel, 110));
    g_round(x + 1, y + 1, mw - 2, mh - 2, 7, mixc(p->panel, p->w1, 165));
    int yy = y + 5;
    if (top) {
        draw_clip(x + 10, yy + 2, title, mw - 20, p->dim);
        yy += top - 2;
        g_fill(x + 8, yy, mw - 16, 1, mixc(p->panel, p->accent, 130));
        yy += 3;
    }
    for (int i = 0; i < n; i++) {
        if (i == hover) g_round(x + 4, yy, mw - 8, WM_MROW - 2, 5, p->accent);
        draw_clip(x + 12, yy + 3, items[i], mw - 20, i == hover ? 0xFFFFFF : p->text);
        yy += WM_MROW;
    }
}
/* show a context menu at (px,py); returns chosen item index or -1 */
static int wm_ctx_run(const char *title, const char **items, int n, int px, int py) {
    int x, y, mw, mh, top;
    wm_menu_layout(title, items, n, px, py, &x, &y, &mw, &mh, &top);
    int hover = -1;
    mouse_hide(); ms_enabled = 1;
    wm_menu_paint(title, items, n, x, y, mw, mh, top, hover);
    mouse_show();
    int result = -1;
    for (;;) {
        input_poll();
        int hv = -1;
        if (ms_x >= x + 4 && ms_x <= x + mw - 4) {
            int rel = ms_y - (y + 5 + top);
            if (rel >= 0) { int idx = rel / WM_MROW; if (idx >= 0 && idx < n) hv = idx; }
        }
        if (hv != hover) { hover = hv; mouse_hide(); wm_menu_paint(title, items, n, x, y, mw, mh, top, hover); mouse_show(); }
        if (kqn) { int c = keyq_pop(); if (c == 27 || c == '\n' || c == '\r') break; }
        if (ms_click_x >= 0) {
            int btn = ms_click_btn; ms_click_x = -1;
            if ((btn & 1) && hover >= 0) result = hover;
            break;
        }
        __asm__ volatile("pause");
    }
    mouse_hide();
    return result;
}
/* modal single-line text input (modal loop over the framebuffer; callers repaint afterwards) */
static int wm_input_dialog(const char *title, const char *init, char *out, int cap) {
    const Pal *p = pal();
    int dw = 360, dh = 146;
    int x = (int)fb_w / 2 - dw / 2, y = (int)fb_h / 2 - dh / 2 - 40;
    int bx0 = x + 16, fw = dw - 32;
    int okx = x + dw - 176, cx = x + dw - 96, by = y + dh - 42, bw = 74, bh = 28;
    char buf[RAMFS_NAME + 8]; int n = 0;
    str_copy(buf, init ? init : "", (int)sizeof(buf));
    n = strlen_k(buf);
    for (;;) {
        mouse_hide(); ms_enabled = 1;
        g_round(x + 4, y + 5, dw, dh, 10, mixc(p->panel, 0x000000, 80));
        g_round(x, y, dw, dh, 10, mixc(p->accent, p->panel, 110));
        g_round(x + 1, y + 1, dw - 2, dh - 2, 9, mixc(p->panel, p->w1, 165));
        g_text(bx0, y + 12, title, p->accent);
        g_round(bx0, y + 36, fw, 34, 7, p->accent);
        g_round(bx0 + 1, y + 37, fw - 2, 32, 6, mixc(p->panel, p->w1, 140));
        if (n == 0) g_text(bx0 + 10, y + 45, "名称（英文/数字）", p->dim);
        else draw_clip(bx0 + 10, y + 45, buf, fw - 24, p->text);
        int tw = g_len(buf);
        if (bx0 + 11 + tw < bx0 + fw - 12) g_fill(bx0 + 11 + tw, y + 43, 2, 20, p->accent2);
        g_round(okx, by, bw, bh, 7, p->accent); g_text_c(okx + bw / 2, by + 6, "确定", 0xFFFFFF);
        g_round(cx, by, bw, bh, 7, mixc(p->panel, p->text, 45)); g_text_c(cx + bw / 2, by + 6, "取消", p->text);
        g_text(bx0, y + dh - 20, "Enter 确定  Esc 取消", p->dim);
        mouse_show();
        int ev = 0;
        for (;;) {
            input_poll();
            if (kqn) {
                int c = keyq_pop();
                if (c == 27) { ev = -1; break; }
                if (c == '\n' || c == '\r') { ev = 1; break; }
                if (c == '\b') { g_utf8_back(buf, &n); break; }
                if (c >= 32 && c < 256 && c != 127 && n < RAMFS_NAME - 1) { buf[n++] = (char)c; buf[n] = 0; break; }
                break;
            }
            if (ms_click_x >= 0) {
                int mx = ms_click_x, my = ms_click_y, btn = ms_click_btn; ms_click_x = -1;
                if (btn & 1) {
                    if (mx >= okx && mx <= okx + bw && my >= by && my <= by + bh) { ev = 1; break; }
                    if (mx >= cx && mx <= cx + bw && my >= by && my <= by + bh) { ev = -1; break; }
                }
                break;
            }
            __asm__ volatile("pause");
        }
        if (ev == -1) { mouse_hide(); return 0; }
        if (ev == 1) {
            if (n == 0) continue;
            str_copy(out, buf, cap);
            mouse_hide();
            return 1;
        }
    }
}
static int wm_name_ok(const char *nm) {
    int l = strlen_k(nm);
    if (l < 1 || l >= RAMFS_NAME - 1) return 0;
    for (int i = 0; i < l; i++) { char c = nm[i]; if (c == '/' || c == '\\' || (unsigned char)c < 32) return 0; }
    return 1;
}
/* right-click menu dispatcher: window / desktop icon / desktop background */
static void wm_context_menu(int mx, int my) {
    if (my >= dock_y0 && my <= dock_y0 + DOCK_H) {
        for (int i = 0; i < dock_hn; i++) {
            if (mx >= dock_hx0[i] && mx < dock_hx1[i]) {
                int id = dock_hid[i];
                int app = id < 100 ? id : -1;
                int running = app >= 0 ? dock_running(app, 0) : 0;
                const char *items[3]; int cnt = 0;
                items[cnt++] = dock_is_pinned(id) ? "取消固定" : "固定到任务栏";
                if (running) items[cnt++] = "关闭";
                wm_repaint_all();
                int r = wm_ctx_run("悬浮任务栏", items, cnt, mx, my);
                if (r == 0) { dock_toggle_pin(id); store_poll(); wm_repaint_all(); return; }
                if (r == 1 && running) {
                    for (int k = 0; k < WM_MAX; k++) if (wm_wins[k].used && wm_wins[k].app == app) {
                        proc_kill_name(wm_apps[app].pname);
                        wm_close_slot(k);
                    }
                    wm_focus = wm_top(1);
                    wm_repaint_all();
                    return;
                }
                wm_repaint_all();
                return;
            }
        }
    }
    int slot = wm_win_at(mx, my);
    if (slot >= 0) {
        Win *w = &wm_wins[slot];
        int app = w->app;
        const char *items[5] = { w->maxed ? "还原窗口" : "最大化", "最小化", "关闭窗口", "关闭其他窗口", "显示桌面" };
        wm_repaint_all();
        int r = wm_ctx_run(wm_apps[app].title, items, 5, mx, my);
        if (r == 0) {
            wm_toggle_max(slot);
            return;
        } else if (r == 1) {
            if (w->minimized == 0 && wm_focus == slot) { w->minimized = 1; wm_focus = wm_top(1); }
        } else if (r == 2) {
            wm_close_slot(slot); proc_kill_name(wm_apps[app].pname);
        } else if (r == 3) {
            for (int i = 0; i < WM_MAX; i++) if (wm_wins[i].used && i != slot) {
                proc_kill_name(wm_apps[wm_wins[i].app].pname);
                wm_close_slot(i);
            }
            wm_focus = slot; wm_raise(slot);
        } else if (r == 4) {
            for (int i = 0; i < WM_MAX; i++) if (wm_wins[i].used) wm_wins[i].minimized = 1;
            wm_focus = -1;
        }
        wm_repaint_all();
        return;
    }
    int fs[RAMFS_MAX]; int nfs = desk_fs_list(fs); (void)nfs;
    int hit = desk_icon_hit(mx, my);
    if (hit >= N_ICONS) {
        int e = fs[hit - N_ICONS];
        int did = 100 + e;
        const char *items[6]; int cnt = 0;
        items[cnt++] = "打开"; items[cnt++] = "重命名";
        int canmod = ramfs_can_mod(e);
        if (canmod) items[cnt++] = "删除";
        items[cnt++] = dock_is_pinned(did) ? "取消固定" : "固定到任务栏";
        items[cnt++] = "刷新桌面";
        wm_repaint_all();
        int r = wm_ctx_run(ramfs[e].name, items, cnt, mx, my);
        if (r == 0) { wm_open(APP_FILES, e); return; }
        if (r == 1) {
            char nn[RAMFS_NAME];
            wm_repaint_all();
            for (;;) {
                if (!wm_input_dialog("重命名", ramfs[e].name, nn, (int)sizeof(nn))) break;
                if (!wm_name_ok(nn)) continue;
                if (strcmp_k(nn, ramfs[e].name) == 0) break;
                if (ramfs_child(0, nn) >= 0) continue;
                str_copy(ramfs[e].name, nn, (int)sizeof(ramfs[e].name));
                break;
            }
            wm_repaint_all();
            return;
        }
        if (r == 2 && canmod) { if (e > 0 && e < ramfs_n) { ramfs_del_idx(e); dock_on_ramfs_del(e); } desk_sel = 0; store_poll(); wm_repaint_all(); return; }
        if (r == (canmod ? 3 : 2)) { dock_toggle_pin(did); store_poll(); wm_repaint_all(); return; }
        wm_repaint_all();
        return;
    }
    if (hit >= 0) {
        int aid = wm_icon_to_app(hit);
        const char *items[3];
        items[0] = "打开"; items[1] = dock_is_pinned(aid) ? "取消固定" : "固定到任务栏"; items[2] = "刷新桌面";
        wm_repaint_all();
        int r = wm_ctx_run(icon_labels[hit], items, 3, mx, my);
        if (r == 0) wm_open_icon(hit);
        else if (r == 1) { dock_toggle_pin(aid); store_poll(); wm_repaint_all(); }
        else wm_repaint_all();
        return;
    }
    /* desktop background */
    const char *items[9] = { "新建文件夹", "新建文件", "刷新桌面", "打开终端", "系统设置", "显示桌面", "帮助" };
    wm_repaint_all();
    int r = wm_ctx_run("桌面", items, 7, mx, my);
    if (r == 0 || r == 1) {
        char nn[RAMFS_NAME];
        const char *init = r == 0 ? "new_folder" : "new_file.txt";
        const char *ttl = r == 0 ? "新建文件夹" : "新建文件";
        wm_repaint_all();
        for (;;) {
            if (!wm_input_dialog(ttl, init, nn, (int)sizeof(nn))) break;
            if (!wm_name_ok(nn)) continue;
            if (ramfs_child(0, nn) >= 0) continue;
            int ni = ramfs_new(0, nn, r == 0 ? 1 : 0, cur_uid);
            if (ni >= 0) {
                int fl[RAMFS_MAX]; int fn = desk_fs_list(fl);
                for (int k = 0; k < fn; k++) if (fl[k] == ni) { desk_sel = N_ICONS + k; break; }
            }
            break;
        }
        wm_repaint_all();
    } else if (r == 2) {
        wm_repaint_all();
    } else if (r == 3) {
        wm_open(APP_TERMINAL, -1);
    } else if (r == 4) {
        wm_open(APP_SETTINGS, -1);
    } else if (r == 5) {
        for (int i = 0; i < WM_MAX; i++) if (wm_wins[i].used) wm_wins[i].minimized = 1;
        wm_focus = -1; wm_repaint_all();
    } else if (r == 6) {
        wm_open(APP_HELP, -1);
    } else {
        wm_repaint_all();
    }
}

#endif