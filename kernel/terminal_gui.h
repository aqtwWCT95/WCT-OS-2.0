/* WCT-OS 2.0 GUI terminal: Ubuntu/GNOME-style windowed terminal (uses the gterm cell renderer)
 * Mouse: drag the header bar to move the window; click the red dot or top-right hint to close. */
#ifndef WCT_TERMINAL_GUI_H
#define WCT_TERMINAL_GUI_H

#define TERM_W 900
#define TERM_H 580

static void term_draw_frame(void) {
    const Pal *p = pal();
    int wx = win_x, wy = win_y, ww = win_w, wh = win_h;
    int bx = wx + 18, by = wy + 58;
    int xp = ui_is_xp();
    u32 bg = xp ? g_rgb(12,30,64) : (cur_theme == 0) ? 0x300A24u : mixc(p->panel, 0x000000, 40);
    if (!xp) {
        u32 bar = (cur_theme == 0) ? 0x3D3846u : mixc(p->panel, 0xFFFFFF, 16);
        ui_win_w = ww; ui_win_h = wh;
        /* shadow, accent border, rounded base */
        g_round(wx + 8, wy + 10, ww, wh, 18, mixc(p->w1, 0x000000, 170));
        g_round(wx - 3, wy - 3, ww + 6, wh + 6, 17, mixc(p->accent, p->panel, 155));
        g_round(wx, wy, ww, wh, 14, bg);
        /* GNOME-style header bar */
        g_round(wx, wy, ww, 48, 14, bar);
        g_fill(wx, wy + 32, ww, 16, bar);
        g_circle(wx + 26, wy + 24, 7, 0xFF5F57);
        g_circle(wx + 50, wy + 24, 7, 0xFEBC2E);
        g_circle(wx + 74, wy + 24, 7, 0x28C840);
    } else {
        /* Windows XP Luna window frame + classic blue console area */
        ui_win_w = ww; ui_win_h = wh;
        g_round(wx + 6, wy + 9, ww, wh, 8, mixc(p->w1, 0x000000, 120));
        g_round(wx - 3, wy - 3, ww + 6, wh + 6, 9, g_rgb(0,60,180));
        g_round(wx, wy, ww, wh, 7, bg);
        g_round_grad(wx, wy, ww, 42, 7, g_rgb(58,140,255), g_rgb(0,72,214));
        g_fill(wx, wy + 28, ww, 14, g_rgb(6,80,214));
        int cxb = wx + ww - 24, cyb = wy + 21;
        g_round(cxb - 12, cyb - 10, 24, 20, 4, g_rgb(228,74,58));
        g_line(cxb - 4, cyb - 4, cxb + 4, cyb + 4, 0xFFFFFF, 2);
        g_line(cxb + 4, cyb - 4, cxb - 4, cyb + 4, 0xFFFFFF, 2);
        int mxb = wx + ww - 54;   /* maximize / restore button */
        g_round(mxb - 12, cyb - 10, 24, 20, 4, g_rgb(74,148,255));
        g_fill(mxb - 6, cyb - 7, 12, 2, 0xFFFFFF);
        g_fill(mxb - 6, cyb + 5, 12, 2, 0xFFFFFF);
        g_fill(mxb - 6, cyb - 5, 2, 10, 0xFFFFFF);
        g_fill(mxb + 4, cyb - 5, 2, 10, 0xFFFFFF);
        g_fill(wx + 1, wy + 42, ww - 2, 1, g_rgb(0,60,180));
    }
    char title[64]; int tl = 0;
    const char *pre = "wct-os@"; for (int i = 0; pre[i] && tl < 50; i++) title[tl++] = pre[i];
    const char *un = uname_of(cur_uid); for (int i = 0; un[i] && tl < 50; i++) title[tl++] = un[i];
    char path[40]; cwd_path(path, sizeof(path));
    const char *s1 = ": "; for (int i = 0; s1[i] && tl < 50; i++) title[tl++] = s1[i];
    for (int i = 0; path[i] && tl < 50; i++) title[tl++] = path[i];
    const char *s2 = "  -  WCT 终端"; for (int i = 0; s2[i] && tl < 62; i++) title[tl++] = s2[i];
    title[tl] = 0;
    const char *hint = "Esc 或 × 关闭";
    if (xp) {
        g_text_c(wx + ww / 2, wy + 13, title, 0xFFFFFF);
        g_text(wx + ww - g_len(hint) - 42, wy + 13, hint, g_rgb(206,224,255));
        g_fill(wx + 1, wy + 48, ww - 2, 1, g_rgb(0,60,180));
    } else {
        g_text_c(wx + ww / 2, wy + 16, title, 0xE6E6E6);
        g_text(wx + ww - g_len(hint) - 16, wy + 16, hint, 0x9A9A9A);
        g_fill(wx, wy + 48, ww, 1, mixc(mixc(p->panel, 0xFFFFFF, 16), 0x000000, 120));
    }
    /* mouse close regions: red dot (or XP red X), and top-right hint */
    if (xp) { ui_close_x0 = wx + ww - 42; ui_close_y0 = wy + 4; ui_close_x1 = wx + ww - 4; ui_close_y1 = wy + 42; }
    else { ui_close_x0 = wx + 10; ui_close_y0 = wy + 8; ui_close_x1 = wx + 42; ui_close_y1 = wy + 40; }
    ui_close2_x0 = wx + ww - g_len(hint) - 26; ui_close2_y0 = wy + 4; ui_close2_x1 = wx + ww - 4; ui_close2_y1 = wy + 46;
    /* draggable header bar (the close regions are checked first by ui_get_event) */
    ui_drag_set(wx, wy, wx + ww - 1, wy + 48);
    (void)bx; (void)by;
}

static int term_cols_for(int ww) {
    int c = (ww - 36) / 8;
    if (c < 20) c = 20;
    if (c > GT_MAXC) c = GT_MAXC;
    return c;
}
static int term_rows_for(int wh) {
    int r = (wh - 58 - 22) / 16;
    if (r < 6) r = 6;
    if (r > GT_MAXR) r = GT_MAXR;
    return r;
}
static void term_widget_bg(int *w, int *h, u32 *bg) {
    const Pal *p = pal();
    if (w) *w = win_w;
    if (h) *h = win_h;
    if (bg) *bg = ui_is_xp() ? g_rgb(12,30,64) : (cur_theme == 0) ? 0x300A24u : mixc(p->panel, 0x000000, 40);
}

/* called after a window drag so the terminal chrome & cells follow the new position */
static void term_widget_redraw(void) {
    if (!gt_active) return;
    mouse_hide();
    term_draw_frame();
    gt_ox = win_x + 18; gt_oy = win_y + 58;
    gt_render_all();
    mouse_show();
}

/* called when the window is resized (edge drag / maximize): reflow the cell grid, keep content */
static void term_apply_geometry(void) {
    if (!gt_active) return;
    int ww = win_w, wh = win_h; u32 bg;
    term_widget_bg(0, 0, &bg);
    int cols = term_cols_for(ww), rows = term_rows_for(wh);
    mouse_hide();
    term_draw_frame();
    gt_resize(cols, rows, win_x + 18, win_y + 58, bg);
    mouse_show();
}

static void app_terminal(void) {
    int bx = win_x + 18, by = win_y + 58;
    (void)bx; (void)by;
    int cols = term_cols_for(win_w);
    int rows = term_rows_for(win_h);
    const Pal *p = pal();
    u32 bg;
    term_widget_bg(0, 0, &bg);
    if (!wm_active) { win_x = 62; win_y = 92; win_w = TERM_W; win_h = TERM_H; cols = term_cols_for(win_w); rows = term_rows_for(win_h); }
    int tp = proc_app_start("terminal", "GUI 终端窗口 (wctsh)", 96);
    Task *sh = proc_find_name("wctsh"); proc_set(sh, "运行中");
    mouse_hide();
    term_draw_frame();
    /* switch console output into the window */
    gt_active = 1;
    gt_init(cols, rows, win_x + 18, win_y + 58, bg);
    kclear();
    const Theme *t = &themes[cur_theme];
    print_logo();
    kputs_a("  WCT OS 2.0", mkattr(t->accent, cur_theme));
    kputs_a(" - 内核 1.0，原生 Multiboot2 x86-64 内核（非 UEFI 应用）\r\n", mkattr(t->dim, cur_theme));
    kprintf("  引导: %s  内存: %u KiB  Linux 模块: %s\r\n", mb_bootloader, (unsigned)mb_mem_total_kb,
            (lx_mod_start && lx_mod_size) ? "busybox" : "无");
    kputs_a("  Tab 补全命令/路径，上下键历史，Ctrl+L 清屏，拖动标题栏移动，拖窗口边缘缩放，双击标题栏最大化，Esc 关闭\r\n", mkattr(t->dim, cur_theme));
    kprintf("  %d 条命令：试试 'help'、'ps'、'sudo su'、'mkdir 项目'、'native'；mkdir/touch 新建后桌面可见\r\n", N_CMDS);
    kputs("\r\n");
    mouse_show();
    for (;;) {
        mouse_hide();
        make_prompt();
        mouse_show();
        int r = read_line();
        if (r == -2) break;              /* clicked mouse close button / Esc on empty line */
        int is_exit = !strcmp_k(input_buf, "exit");
        int is_logout = !strcmp_k(input_buf, "logout");
        if (is_exit && cur_uid == 0 && sudo_depth) {
            cur_uid = uid_of_user(active_user); sudo_depth = 0;
            kprintf("已退出 root，返回 %s\r\n", uname_of(cur_uid));
            continue;
        }
        hist_push(input_buf);
        log_add(input_buf);
        shell_leave = 0;
        if (!is_exit) { mouse_hide(); run_command(0); mouse_show(); }
        if (is_exit || is_logout || shell_leave || mode_request == 2 || mode_request == 3) { shell_leave = 0; break; }
    }
    gt_active = 0;
    if (mode_request != 2) { if (cur_uid == 0) cur_uid = uid_of_user(active_user); sudo_depth = 0; }   /* 关窗回桌面 */
    proc_set(sh, "空闲");
    proc_app_end(tp);
    ui_close_reset();
    ui_drag_reset();
}

#endif