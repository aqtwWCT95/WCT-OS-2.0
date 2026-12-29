/* WCT-OS 2.0 graphical applications: Files, Editor, Calculator, Themes, Monitor, Clock, System
 * Chinese UI (UTF-8 via 16x16 zhfont), full mouse support (click, drag title bar, close) and real
 * userland task registration (proc.h). */
#ifndef WCT_APPS_H
#define WCT_APPS_H

/* build "/docs/sub" style path of a ramfs directory */
static void app_path_of(int d, char *out, int cap) {
    const char *names[10]; int n = 0;
    while (d > 0 && n < 10 && ramfs[d].parent >= 0) { names[n++] = ramfs[d].name; d = ramfs[d].parent; }
    int k = 0; out[k++] = '/';
    while (n-- > 0) {
        for (const char *s = names[n]; *s && k < cap - 2; s++) out[k++] = *s;
        if (n > 0 && k < cap - 2) out[k++] = '/';
    }
    out[k] = 0;
}
/* draw string clipped to maxw pixels, returns width used */
static int draw_clip(int x, int y, const char *s, int maxw, u32 col) {
    const char *p = s; int used = 0;
    while (*p) {
        const char *q = p; (void)q;
        int cp = g_u8_next(&p);
        int w = g_uwidth(cp);
        if (used + w > maxw) break;
        g_chr(x + used, y, cp, col);
        used += w;
    }
    return used;
}
static void app_title_cat(char *out, int cap, const char *a, const char *b) {
    int k = 0;
    for (int i = 0; a[i] && k < cap - 1; i++) out[k++] = a[i];
    for (int i = 0; b[i] && k < cap - 1; i++) out[k++] = b[i];
    out[k] = 0;
}

/* ---------------- Files (browse ramfs hierarchy, open files) ---------------- */
static void app_files_run(int start_dir, int start_view) {
    const Pal *p = pal();
    int sel = 0, view = start_view;
    int cdir = start_dir;
    if (cdir < 0 || cdir >= ramfs_n || !ramfs[cdir].is_dir) cdir = 0;
    if (!wm_active) { win_x = 182; win_y = 120; win_w = 660; win_h = 480; }
    int tp = proc_app_start("files", "文件管理器 (ramfs)", 64);
    int done = 0;
    while (!done) {
        int wx = win_x, wy = win_y, ww = win_w, wh = win_h, bx, by;
        int list[RAMFS_MAX], n = 0;
        for (int i = 1; i < ramfs_n; i++) if (ramfs[i].parent == cdir) list[n++] = i;
        int back = (cdir > 0) ? 1 : 0;
        int total = n + back;
        if (sel < 0) sel = 0;
        if (sel >= total) sel = total - 1;
        char title[96];
        if (view >= 0) str_copy(title, "文件 - 查看内容", 96);
        else if (cdir == 0) str_copy(title, "文件 - 根目录 / (桌面)", 96);
        else {
            char pp[64]; app_path_of(cdir, pp, sizeof(pp));
            app_title_cat(title, 96, "文件 - ", pp);
        }
        mouse_hide();
        ui_window(wx, wy, ww, wh, title, &bx, &by);
        if (view >= 0 && view < ramfs_n) {
            g_text(bx, by, ramfs[view].name, p->accent2);
            const char *ow = ramfs[view].uid == 0 ? "root 所有 (只读)" : "当前用户所有";
            g_text(wx + ww - 32 - g_len(ow), by, ow, p->dim);
            g_fill(bx, by + 24, ww - 72, 1, mixc(p->panel, p->accent, 110));
            draw_text_box(bx, by + 40, ww - 84, wh - 200, ramfs[view].data, ramfs[view].size, p->text);
            /* explicit back button (body clicks never close the view) */
            g_round(bx, wy + wh - 78, 150, 32, 9, mixc(p->panel, p->accent, 90));
            g_text(bx + 16, wy + wh - 68, "< 返回列表", p->text);
            g_text(wx + ww - g_len("Esc / × 返回列表") - 36, wy + wh - 68, "Esc / × 返回列表", p->dim);
        } else {
            if (total == 0) g_text(bx, by, "空文件夹（可在终端用 mkdir / touch 在此创建）", p->dim);
            for (int r = 0; r < total; r++) {
                int ry = by + r * 44;
                if (ry + 36 > wy + wh - 42) break;
                if (r == sel) g_round(bx - 10, ry - 8, ww - 44, 40, 9, mixc(p->panel, p->accent, 100));
                if (back && r == 0) {
                    g_round(bx, ry, 30, 26, 5, mixc(p->accent2, p->panel, 70));
                    g_fill(bx + 6, ry + 8, 18, 2, p->panel);
                    g_fill(bx + 6, ry + 14, 12, 2, p->panel);
                    g_text(bx + 44, ry + 5, "..", r == sel ? 0xFFFFFF : p->text);
                    g_text(wx + ww - 30 - g_len("<上级目录>"), ry + 5, "<上级目录>", p->dim);
                    continue;
                }
                int e = list[r - back];
                int ro = !ramfs_can_mod(e);
                if (ramfs[e].is_dir) {
                    g_round(bx, ry, 30, 26, 5, r == sel ? p->accent2 : mixc(p->accent2, p->panel, 70));
                    g_fill(bx + 6, ry + 8, 18, 2, p->panel);
                    g_fill(bx + 6, ry + 14, 12, 2, p->panel);
                    g_text(bx + 44, ry + 5, ramfs[e].name, r == sel ? 0xFFFFFF : p->text);
                    const char *tag = ramfs[e].uid == 0 ? "<目录 root>" : "<目录>";
                    g_text(wx + ww - 30 - g_len(tag), ry + 5, tag, p->dim);
                } else {
                    g_round(bx, ry, 30, 26, 5, r == sel ? p->accent : mixc(p->accent, p->panel, 80));
                    g_fill(bx + 6, ry + 8, 18, 2, p->panel);
                    g_fill(bx + 6, ry + 14, 12, 2, p->panel);
                    g_text(bx + 44, ry + 5, ramfs[e].name, r == sel ? 0xFFFFFF : p->text);
                    char sz[16]; itoa_k(ramfs[e].size, sz);
                    int sl = g_len(sz), R = wx + ww - 30;
                    g_text(R - 40, ry + 5, "字节", p->dim);
                    g_text(R - 48 - sl, ry + 5, sz, p->dim);
                    if (ro) g_text(R - 48 - sl - 56, ry + 5, "只读", p->warn);
                }
            }
            ui_hint(bx, wy + wh - 34, "↑↓ 选择  Enter 打开  拖边缘缩放  Esc 返回");
        }
        mouse_show();
        int c = ui_get_event();
        if (c == EV_DRAG || c == EV_RESIZE) continue;
        if (c == EV_CLICK) {
            int mx = ui_click_x, my = ui_click_y;
            if (ui_close_hit(mx, my)) { if (view >= 0) { view = -1; continue; } done = 1; continue; }
            if (view >= 0) {
                if (mx >= wx + 20 && mx <= wx + 200 && my >= wy + wh - 84 && my <= wy + wh - 40) { view = -1; continue; }
                continue;   /* clicking the text body does nothing */
            }
            for (int r = 0; r < total; r++) {
                int ry = by + r * 44;
                if (ry >= wy + wh - 42) break;
                if (mx >= bx - 10 && mx <= wx + ww - 20 && my >= ry - 8 && my <= ry + 32) {
                    sel = r;
                    if (back && r == 0) { cdir = ramfs[cdir].parent; if (cdir < 0) cdir = 0; sel = 0; break; }
                    int e = list[r - back];
                    if (ramfs[e].is_dir) { cdir = e; sel = 0; } else if (ramfs_is_bmp(e)) { app_bmp_view(e); } else if (ramfs_is_wctapp(e)) { pending_app_run = e; done = 1; break; } else view = e;
                    break;
                }
            }
            continue;
        }
        if (c == 27) { if (view >= 0) view = -1; else done = 1; }
        else if (c == K_UP) { if (sel > 0) sel--; }
        else if (c == K_DOWN) { if (sel < total - 1) sel++; }
        else if (c == K_LEFT || c == '\b') {
            if (view >= 0) view = -1;
            else if (cdir > 0) { cdir = ramfs[cdir].parent; if (cdir < 0) cdir = 0; sel = 0; }
        }
        else if (c == '\n' || c == '\r') {
            if (view >= 0) { view = -1; continue; }
            if (sel < total) {
                if (back && sel == 0) { cdir = ramfs[cdir].parent; if (cdir < 0) cdir = 0; sel = 0; continue; }
                int e = list[sel - back];
                if (ramfs[e].is_dir) { cdir = e; sel = 0; } else if (ramfs_is_bmp(e)) { app_bmp_view(e); } else if (ramfs_is_wctapp(e)) { pending_app_run = e; done = 1; break; } else view = e;
            }
        }
    }
    proc_app_end(tp);
    ui_close_reset(); ui_drag_reset();
}
static void app_files_at(int dir) { app_files_run(dir, -1); }
static void app_files_view(int fi) {
    if (fi < 0 || fi >= ramfs_n) return;
    app_files_run(ramfs[fi].parent >= 0 ? ramfs[fi].parent : 0, fi);
}
static void app_files(void) { app_files_at(0); }

/* ---------------- Editor (edits a ramfs file, F2 saves; root-owned files are read-only) ---------------- */
static void app_editor_file(int fi) {
    const Pal *p = pal();
    if (fi < 0 || fi >= ramfs_n || ramfs[fi].is_dir) fi = ramfs_child(0, "note.txt");
    if (fi < 0) fi = 0;
    char title[64];
    app_title_cat(title, 64, "编辑器 - ", ramfs[fi].name);
    int saved_tick = 0;   /* >0 shows "已保存" flash */
    if (!wm_active) { win_x = 152; win_y = 116; win_w = 720; win_h = 500; }
    int tp = proc_app_start("editor", "文本编辑器 (ramfs)", 64);
    int done = 0;
    while (!done) {
        int wx = win_x, wy = win_y, ww = win_w, wh = win_h, bx, by;
        int ro = !ramfs_can_mod(fi);
        mouse_hide();
        ui_window(wx, wy, ww, wh, title, &bx, &by);
        u32 eb = mixc(p->accent, p->w1, 90);
        g_round(bx - 8, by - 6, ww - 40, wh - 148, 8, eb);
        int tx = bx + 8, ty = by + 6, maxw = ww - 62, maxh = wh - 166;
        int cx = tx, cy = ty;
        int n = ramfs[fi].size;
        const char *sp = ramfs[fi].data, *se = ramfs[fi].data + n;
        while (sp < se) {
            int cp = g_u8_next(&sp);
            if (cp == '\r') continue;
            if (cp == '\n') { cx = tx; cy += 16; continue; }
            int w = g_uwidth(cp);
            if (cx + w > tx + maxw) { cx = tx; cy += 16; }
            if (cy + 16 > ty + maxh) break;
            g_chr(cx, cy, cp, p->text);
            cx += w;
        }
        if (!ro && cy + 16 <= ty + maxh) g_fill(cx, cy, 8, 16, p->accent2); /* caret */
        char szb[16]; itoa_k(n, szb);
        g_text(bx, wy + wh - 60, ramfs[fi].name, p->accent);
        g_text(bx + 132, wy + wh - 60, szb, p->dim);
        g_text(bx + 176, wy + wh - 60, "字节", p->dim);
        if (ro) g_text(bx + 228, wy + wh - 60, "只读：属于 root（sudo 后编辑）", p->warn);
        else if (saved_tick > 0) { g_text(bx + 228, wy + wh - 60, "已保存到 ramfs", p->ok); saved_tick--; }
        ui_hint(bx, wy + wh - 34, ro ? "只读文件  Esc 退出  F2 保存  拖边缘缩放"
                                     : "输入编辑  Backspace 删除  F2 保存  Esc 退出  拖边缘缩放");
        mouse_show();
        int c = ui_get_event();
        if (c == EV_DRAG || c == EV_RESIZE) continue;
        if (c == EV_CLICK) { if (ui_close_hit(ui_click_x, ui_click_y)) done = 1; continue; }
        if (c == 27) done = 1;
        else if (c == K_F2) {
            if (ro) { saved_tick = 0; }
            else { ramfs[fi].data[ramfs[fi].size] = 0; saved_tick = 3; }
        }
        else if (c == '\b') {
            if (!ro && ramfs[fi].size > 0) {
                ramfs[fi].size--;                       /* drop trailing UTF-8 continuation bytes too */
                while (ramfs[fi].size > 0 && ((u8)ramfs[fi].data[ramfs[fi].size - 1] & 0xC0) == 0x80) ramfs[fi].size--;
                ramfs[fi].data[ramfs[fi].size] = 0;
            }
        }
        else if (c == '\n' || c == '\r') {
            if (!ro && ramfs[fi].size < RAMFS_SIZE - 2) { ramfs[fi].data[ramfs[fi].size++] = '\n'; ramfs[fi].data[ramfs[fi].size] = 0; }
        }
        else if (c >= 32 && c < 256 && c != 127) {
            if (!ro && ramfs[fi].size < RAMFS_SIZE - 2) { ramfs[fi].data[ramfs[fi].size++] = (char)c; ramfs[fi].data[ramfs[fi].size] = 0; }
        }
    }
    proc_app_end(tp);
    ui_close_reset(); ui_drag_reset();
}
static void app_editor(void) {
    int fi = ramfs_create_child(cwd, "note.txt", cur_uid);
    if (fi == -2) fi = ramfs_child(cwd, "note.txt");
    if (fi < 0) fi = ramfs_child(0, "note.txt");
    app_editor_file(fi);
}

/* ---------------- Calculator ---------------- */
static void app_calc(void) {
    const Pal *p = pal();
    char expr[40]; int el = 0; expr[0] = 0; char res[32]; res[0] = 0; int res_err = 0;
    static const char *keys[20] = { "7","8","9","/", "4","5","6","*", "1","2","3","-", "0",".","=","+", "C","(",")","%" };
    int kw = 80, kh = 48, gap = 6;
    if (!wm_active) { win_x = 302; win_y = 132; win_w = 420; win_h = 500; }
    int tp = proc_app_start("calc", "计算器窗口", 48);
    int done = 0;
    while (!done) {
        int wx = win_x, wy = win_y, ww = win_w, wh = win_h, bx, by;
        mouse_hide();
        ui_window(wx, wy, ww, wh, "计算器", &bx, &by);
        int dw = ww - 56;
        kw = (dw - 3 * gap) / 4; if (kw < 46) kw = 46;
        int kavail = wh - 62 - 104 - 40;
        kh = (kavail - 4 * gap) / 5; if (kh < 32) kh = 32; if (kh > 64) kh = 64;
        g_round(bx, by, dw, 92, 10, mixc(p->panel, p->w1, 130));
        int ex = bx + dw - 16 - el * 8;
        g_text(ex, by + 14, expr, p->text);
        if (!el && !res[0]) g_text(bx + dw - 16 - 8, by + 14, "0", p->dim);
        if (res[0]) {
            if (res_err == 2) g_text(bx + dw - 16 - g_len("除以零"), by + 52, "除以零", p->warn);
            else if (res_err == 1) g_text(bx + dw - 16 - g_len("表达式错误"), by + 52, "表达式错误", p->warn);
            else { int rl = g_len(res); g_text(bx + dw - 16 - rl, by + 50, res, p->ok); }
        }
        int ky0 = by + 104;
        for (int i = 0; i < 20; i++) {
            int r = i / 4, c = i % 4;
            int kx = bx + c * (kw + gap), ky = ky0 + r * (kh + gap);
            u32 kc;
            if (i == 14) kc = p->accent;                     /* = */
            else if (i == 16) kc = mixc(p->warn, p->panel, 70);
            else if (c == 3) kc = mixc(p->accent2, p->panel, 110);
            else kc = mixc(p->panel, p->text, 26);
            g_round_grad(kx, ky, kw, kh, 10, mixc(kc, 0xFFFFFF, 40), kc);
            g_text_c(kx + kw / 2, ky + 16, keys[i], i == 14 ? 0xFFFFFF : p->text);
        }
        ui_hint(bx, wy + wh - 30, "Enter 计算  C 清空  Esc 退出  拖边缘缩放");
        mouse_show();
        int c = ui_get_event();
        if (c == EV_DRAG || c == EV_RESIZE) continue;
        if (c == EV_CLICK) {
            int mx = ui_click_x, my = ui_click_y;
            if (ui_close_hit(mx, my)) { done = 1; continue; }
            int got = 0;
            for (int i = 0; i < 20; i++) {
                int r = i / 4, cc = i % 4;
                int kx = bx + cc * (kw + gap), ky = ky0 + r * (kh + gap);
                if (mx >= kx && mx <= kx + kw && my >= ky && my <= ky + kh) {
                    const char *k = keys[i];
                    if (k[0] == '=') c = '\n';
                    else if (k[0] == 'C') c = 'c';
                    else c = k[0];
                    got = 1;
                    break;
                }
            }
            if (!got) continue;
        }
        if (c == 27) { done = 1; continue; }
        if (c == 'c' || c == 'C') { el = 0; expr[0] = 0; res[0] = 0; res_err = 0; continue; }
        if (c == '\b') { if (el > 0) el--; expr[el] = 0; continue; }
        if (c == '\n' || c == '\r') {
            expr[el] = 0;
            if (!el) continue;
            i64 v = 0; int err = 0;
            calc_eval(expr, &v, &err);
            res_err = err;
            if (!err) itoa_k(v, res); else res[0] = 0;
            continue;
        }
        if (c >= 32 && c <= 126 && el < 36) {
            if ((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '*' || c == '/' || c == '%' || c == '(' || c == ')' || c == '.' || c == ' ') {
                expr[el++] = (char)c; expr[el] = 0; res[0] = 0;
            }
        }
    }
    proc_app_end(tp);
    ui_close_reset(); ui_drag_reset();
}

/* ---------------- Themes ---------------- */
static void app_themes(void) {
    int sel = cur_theme;
    if (!wm_active) { win_x = 232; win_y = 92; win_w = 560; win_h = 600; }
    int tp = proc_app_start("themes", "主题切换 (11 套配色)", 44);
    int done = 0;
    while (!done) {
        const Pal *p = pal();
        int wx = win_x, wy = win_y, ww = win_w, wh = win_h, bx, by;
        mouse_hide();
        ui_window(wx, wy, ww, wh, "主题 - 选择配色方案", &bx, &by);
        for (int i = 0; i < N_THEMES; i++) {
            int ry = by + i * 44;
            if (i == sel) g_round(bx - 12, ry - 8, ww - 40, 42, 10, mixc(p->panel, p->accent, 105));
            const Pal *q = &pals[i];
            u32 sw[4] = { q->w1, q->w2, q->accent, q->accent2 };
            for (int k = 0; k < 4; k++) g_round(bx + k * 26, ry, 22, 26, 6, sw[k]);
            g_text(bx + 118, ry + 5, themes[i].name, i == sel ? 0xFFFFFF : p->text);
            if (i == cur_theme) g_text(bx + ww - 118, ry + 5, "当前", p->ok);
        }
        ui_hint(bx, wy + wh - 34, "↑↓ 选择  Enter 应用  Esc 返回  拖边缘缩放");
        mouse_show();
        int c = ui_get_event();
        if (c == EV_DRAG || c == EV_RESIZE) continue;
        if (c == EV_CLICK) {
            int mx = ui_click_x, my = ui_click_y;
            if (ui_close_hit(mx, my)) { done = 1; continue; }
            for (int i = 0; i < N_THEMES; i++) {
                int ry = by + i * 44;
                if (mx >= bx - 12 && mx <= wx + ww - 20 && my >= ry - 8 && my <= ry + 34) {
                    sel = i; set_theme(sel); done = 1; break;
                }
            }
            continue;
        }
        if (c == 27) done = 1;
        else if (c == K_UP) { if (sel > 0) sel--; }
        else if (c == K_DOWN) { if (sel < N_THEMES - 1) sel++; }
        else if (c == '\n' || c == '\r') { set_theme(sel); done = 1; }
    }
    proc_app_end(tp);
    ui_close_reset(); ui_drag_reset();
}

/* ---------------- Monitor (task manager: reads the live process table) ---------------- */
static void app_monitor(void) {
    if (!wm_active) { win_x = 172; win_y = 116; win_w = 680; win_h = 520; }
    int tp = proc_app_start("monitor", "任务管理器 (实时进程表)", 56);
    int done = 0;
    while (!done) {
        const Pal *p = pal();
        int wx = win_x, wy = win_y, ww = win_w, wh = win_h, bx, by;
        mouse_hide();
        ui_window(wx, wy, ww, wh, "监视器 - 任务管理器", &bx, &by);
        char br[52], num[32]; cpu_brand(br);
        int Y, M, D, h, mi, s; cmos_now(&Y, &M, &D, &h, &mi, &s);
        char t1[3], t2[3], t3[3]; fmt2(t1, h); fmt2(t2, mi); fmt2(t3, s);
        g_text(bx, by, "系统状态", p->accent);
        g_fill(bx, by + 20, ww - 72, 1, mixc(p->panel, p->accent, 110));
        int ry = by + 28;
        g_text(bx, ry, "运行时间", p->dim); itoa_k((i64)uptime_sec(), num); g_text(bx + 130, ry, num, p->text); g_text(bx + 130 + g_len(num) + 8, ry, "秒", p->dim); ry += 18;
        g_text(bx, ry, "实时时钟", p->dim); g_text(bx + 130, ry, t1, p->text); g_text(bx + 154, ry, ":", p->dim); g_text(bx + 162, ry, t2, p->text); g_text(bx + 178, ry, ":", p->dim); g_text(bx + 186, ry, t3, p->text); ry += 18;
        g_text(bx, ry, "内存", p->dim); itoa_k((i64)mb_mem_total_kb, num); g_text(bx + 130, ry, num, p->text); g_text(bx + 130 + g_len(num) + 8, ry, "KiB", p->dim); ry += 18;
        g_text(bx, ry, "处理器", p->dim);
        int bl = strlen_k(br); if (bl > 46) bl = 46; for (int i = 0; i < bl; i++) g_char(bx + 130 + i * 8, ry, (u8)br[i], p->text); ry += 18;
        g_text(bx, ry, "当前用户", p->dim); g_text(bx + 130, ry, uname_of(cur_uid), cur_uid == 0 ? p->warn : p->ok);
        { char uidb[20]; str_copy(uidb, "uid=", sizeof(uidb)); char nb[12]; itoa_k(cur_uid, nb);
          int ul = strlen_k(uidb); for (int ui = 0; nb[ui] && ul < 18; ui++) uidb[ul++] = nb[ui]; uidb[ul] = 0;
          g_text(bx + 190, ry, uidb, p->dim); }
        g_text(bx + 330, ry, "用户态任务:", p->dim); itoa_k(proc_count(), num); g_text(bx + 424, ry, num, p->accent2); ry += 18;
        g_text(bx, ry, "主题/壁纸", p->dim); g_text(bx + 130, ry, themes[cur_theme].name, p->text); g_text(bx + 230, ry, wp_names[ui_wp], p->dim);
        g_text(bx + 330, ry, "Linux 模块:", p->dim);
        if (lx_mod_start && lx_mod_size) g_text(bx + 430, ry, "busybox", p->accent2);
        else g_text(bx + 430, ry, "无", p->dim);
        ry += 28;
        g_text(bx, ry, "任务列表 (实时进程表)", p->accent);
        g_fill(bx, ry + 20, ww - 72, 1, mixc(p->panel, p->accent, 110));
        ry += 28;
        g_text(bx + 4, ry, "PID", p->dim);
        g_text(bx + 46, ry, "用户", p->dim);
        g_text(bx + 106, ry, "类型", p->dim);
        g_text(bx + 172, ry, "状态", p->dim);
        g_text(bx + 242, ry, "内存", p->dim);
        g_text(bx + 306, ry, "名称 / 说明", p->dim);
        ry += 22;
        int row = 0;
        for (int i = 0; i < task_n; i++) {
            Task *tk = &tasks[i];
            if (!tk->used) continue;
            int r2 = ry + row * 22;
            if (r2 + 20 > wy + wh - 42) break;
            if (row == 0) g_round(bx - 8, r2 - 4, ww - 56, 22, 6, mixc(p->panel, p->accent, 70));
            char pidb[12]; itoa_k(tk->pid, pidb);
            g_text(bx + 8, r2, pidb, p->accent2);
            g_text(bx + 46, r2, uname_of(tk->uid), tk->uid == 0 ? p->warn : p->text);
            g_text(bx + 106, r2, tk->kind, strcmp_k(tk->kind, "内核") == 0 ? p->dim : p->accent2);
            g_text(bx + 172, r2, tk->state, strcmp_k(tk->state, "运行中") == 0 ? p->ok : p->dim);
            char mb[16]; itoa_k(tk->mem_kb, mb);
            int ml = g_len(mb) + 16;
            g_text(bx + 242, r2, mb, p->dim);
            g_text(bx + 242 + g_len(mb) + 4, r2, "K", p->dim);
            int namew = g_len(tk->name);
            g_text(bx + 306, r2, tk->name, p->text);
            int rem = (wx + ww - 28) - (bx + 306 + namew + 10);
            if (rem > 24) {
                g_fill(bx + 306 + namew + 5, r2 + 7, 2, 2, p->dim);
                draw_clip(bx + 306 + namew + 12, r2, tk->desc, rem, p->dim);
            }
            (void)ml;
            row++;
        }
        ui_hint(bx, wy + wh - 34, "R 刷新  Esc 返回  拖标题栏移动 / 拖边缘缩放");
        mouse_show();
        int c = ui_get_event();
        if (c == EV_DRAG || c == EV_RESIZE) continue;
        if (c == EV_CLICK) { if (ui_close_hit(ui_click_x, ui_click_y)) done = 1; continue; }
        if (c == 27) done = 1;
    }
    proc_app_end(tp);
    ui_close_reset(); ui_drag_reset();
}

/* ---------------- Clock (analog + digital, live, draggable) ---------------- */
static void app_clock(void) {
    if (!wm_active) { win_x = 282; win_y = 104; win_w = 460; win_h = 520; }
    int tp = proc_app_start("clock", "时钟窗口 (模拟 + 数字)", 40);
    int done = 0;
    while (!done) {
        const Pal *p = pal();
        int wx = win_x, wy = win_y, ww = win_w, wh = win_h, bx, by;
        mouse_hide();
        ui_window(wx, wy, ww, wh, "时钟", &bx, &by);
        const Pal *q = p;
        int r = 128;
        int roomh = wh - 214;
        if (roomh / 2 < r) r = roomh / 2;
        if ((ww - 80) / 2 < r) r = (ww - 80) / 2;
        if (r < 54) r = 54;
        if (r > 150) r = 150;
        int cx = wx + ww / 2, cy = wy + 44 + 16 + r;
        g_circle(cx, cy, r + 10, mixc(q->accent, q->panel, 150));
        g_circle(cx, cy, r + 4, q->accent);
        g_circle(cx, cy, r, mixc(q->panel, q->w1, 150));
        static const int tx[12] = { 0, 50, 87, 100, 87, 50, 0, -50, -87, -100, -87, -50 };
        static const int ty[12] = { -100, -87, -50, 0, 50, 87, 100, 87, 50, 0, -50, -87 };
        for (int i = 0; i < 12; i++) {
            int x1 = cx + tx[i] * (r - 20) / 100, y1 = cy + ty[i] * (r - 20) / 100;
            int x2 = cx + tx[i] * (r - 8) / 100, y2 = cy + ty[i] * (r - 8) / 100;
            g_line(x1, y1, x2, y2, i % 3 == 0 ? q->text : q->dim, i % 3 == 0 ? 4 : 2);
        }
        int Y, M, D, h, mi, sec; cmos_now(&Y, &M, &D, &h, &mi, &sec);
        int m = mi, a = m / 5, f = m % 5, b = (a + 1) % 12;
        int mx = tx[a] + (tx[b] - tx[a]) * f / 5, my = ty[a] + (ty[b] - ty[a]) * f / 5;
        int hm = (h % 12) * 60 + mi, ha = hm / 60, hf = hm % 60, hb = (ha + 1) % 12;
        int hx = tx[ha % 12] + (tx[hb] - tx[ha % 12]) * hf / 60;
        int hy = ty[ha % 12] + (ty[hb] - ty[ha % 12]) * hf / 60;
        int sm = sec * 12 / 10, sa = sm / 12, sf = sm % 12, sb = (sa + 1) % 12;
        int sx = tx[sa % 12] + (tx[sb] - tx[sa % 12]) * sf / 12, sy = ty[sa % 12] + (ty[sb] - ty[sa % 12]) * sf / 12;
        g_line(cx, cy, cx + sx * (r - 14) / 100, cy + sy * (r - 14) / 100, q->warn, 2);
        g_line(cx, cy, cx + hx * (r - 52) / 100, cy + hy * (r - 52) / 100, q->text, 8);
        g_line(cx, cy, cx + mx * (r - 26) / 100, cy + my * (r - 26) / 100, q->text, 5);
        g_circle(cx, cy, 7, q->accent);
        g_circle(cx, cy, 3, q->text);
        char b1[3], b2[3], b3[3]; fmt2(b1, h); fmt2(b2, mi); fmt2(b3, sec);
        char big[16]; int k = 0;
        big[k++] = b1[0]; big[k++] = b1[1]; big[k++] = ':'; big[k++] = b2[0]; big[k++] = b2[1]; big[k++] = ':'; big[k++] = b3[0]; big[k++] = b3[1]; big[k] = 0;
        g_text_big(cx - 8 * 8 * 2 / 2 - 8 * 2, cy + r + 22, big, q->accent2, 2);
        char date[24]; int di = 0, v;
        v = Y; date[di++] = (char)('0' + v / 1000); date[di++] = (char)('0' + (v / 100) % 10); date[di++] = (char)('0' + (v / 10) % 10); date[di++] = (char)('0' + v % 10); date[di++] = '-';
        fmt2(date + di, M); di += 2; date[di++] = '-';
        fmt2(date + di, D); di += 2; date[di] = 0;
        g_text_c(cx, cy + r + 74, date, q->text);
        g_text_c(cx, cy + r + 96, "WCT OS 2.0  -  CMOS 实时时钟", q->dim);
        ui_hint(bx, wy + wh - 30, "Esc 返回  拖标题栏移动 / 拖边缘缩放（每秒刷新）");
        mouse_show();
        int last = sec;
        for (;;) {
            if (wm_active) {           /* window-manager mode: wait for events; scheduler sends EV_TICK each second */
                int ev = ui_get_event();
                if (ev == 27) { done = 1; break; }
                if (ev == EV_CLICK && ui_close_hit(ui_click_x, ui_click_y)) { done = 1; break; }
                if (ev == EV_DRAG || ev == EV_RESIZE || ev == EV_TICK) break;
                continue;
            }
            input_poll();
            int ev = 0;
            if (kqn) ev = keyq_pop();
            else if (ms_click_x >= 0) {
                int ccx = ms_click_x, ccy = ms_click_y; ms_click_x = -1;
                if (ui_drag_hit(ccx, ccy) && !ui_close_hit(ccx, ccy)) { ui_drag_run(ccx, ccy); ev = EV_DRAG; }
                else { ui_click_x = ccx; ui_click_y = ccy; ev = EV_CLICK; }
            }
            if (ev == 27) { done = 1; break; }
            if (ev == EV_CLICK && ui_close_hit(ui_click_x, ui_click_y)) { done = 1; break; }
            if (ev == EV_DRAG) break;
            cmos_now(&Y, &M, &D, &h, &mi, &sec);
            if (sec != last) break;
            __asm__ volatile("pause");
        }
    }
    proc_app_end(tp);
    ui_close_reset(); ui_drag_reset();
}

/* ---------------- System (About WCT OS 2.0) ---------------- */
static void app_system(void) {
    if (!wm_active) { win_x = 162; win_y = 116; win_w = 700; win_h = 540; }
    int tp = proc_app_start("system", "系统信息 (关于)", 48);
    int done = 0;
    while (!done) {
        const Pal *p = pal();
        int wx = win_x, wy = win_y, ww = win_w, wh = win_h, bx, by;
        mouse_hide();
        ui_window(wx, wy, ww, wh, "系统 - 关于 WCT OS 2.0", &bx, &by);
        static const u32 lc[5] = { 0x7CF7FF, 0xFFE066, 0xFF7EB6, 0x9BFF8F, 0xFFFFFF };
        for (unsigned r = 0; r < sizeof(logo) / sizeof(logo[0]); r++) {
            const char *s = logo[r];
            int x = bx + 12, y = by + 2 + (int)r * 18, col = 0;
            for (const char *c = s; *c; c++, col++) {
                if (*c == ' ') continue;
                g_char(x + col * 8, y, (u8)*c, lc[(col / 5 + (int)r) % 5]);
            }
        }
        int ry = by + 108;
        char br[52], vn[16]; cpu_brand(br); cpu_vendor(vn);
        g_text(bx, ry, "WCT OS 2.0", p->accent); g_text(bx + 128, ry, "内核 1.0 - 原生 Multiboot2 x86-64 内核", p->text); ry += 22;
        g_fill(bx, ry - 5, ww - 72, 1, mixc(p->panel, p->accent, 110));
        g_text(bx, ry, "引导", p->dim); g_text(bx + 130, ry, "GRUB2 -> Multiboot2（不是 UEFI 应用）", p->text); ry += 21;
        g_text(bx, ry, "处理器", p->dim); g_text(bx + 130, ry, br, p->text); ry += 21;
        g_text(bx, ry, "厂商", p->dim); g_text(bx + 130, ry, vn, p->text); ry += 21;
        char num[32];
        g_text(bx, ry, "内存", p->dim); itoa_k((i64)mb_mem_total_kb, num); g_text(bx + 130, ry, num, p->text); g_text(bx + 130 + g_len(num) + 8, ry, "KiB（Multiboot2）", p->dim); ry += 21;
        g_text(bx, ry, "显卡", p->dim); g_text(bx + 130, ry, "1024x768 / 1920x1080 线性帧缓冲，8x16 英文 + 16x16 中文点阵", p->text); ry += 21;
        g_text(bx, ry, "桌面", p->dim); g_text(bx + 130, ry, "3 列图标（11 应用 + 文件夹/文件），多窗口，悬浮 Dock（红点=使用中，红线=已隐藏）", p->text); ry += 21;
        g_text(bx, ry, "存储", p->dim); g_text(bx + 130, ry, store_mounted ? "磁盘 WCTSTORE 分区：文件/多用户账户/主题/图标位置掉电保留" : "未发现 WCTSTORE 分区：仅内存 ramfs", store_mounted ? p->ok : p->warn); ry += 21;
        g_text(bx, ry, "输入", p->dim); g_text(bx + 130, ry, "PS/2 + USB xHCI 键鼠（指针、双击图标、右键菜单、幽灵框拖动/缩放）", p->text); ry += 21;
        g_text(bx, ry, "用户态", p->dim); { char ub[96]; app_title_cat(ub, 96, uname_of(cur_uid), " 多用户头像登录/注册，uid 1000+序号，root uid 0，sudo 提权"); g_text(bx + 130, ry, ub, p->text); } ry += 21;
        char cbuf[24]; itoa_k(N_CMDS, cbuf);
        g_text(bx, ry, "命令行", p->dim); g_text(bx + 130, ry, "wctsh:", p->text);
        g_text(bx + 130 + 56, ry, cbuf, p->accent2);
        g_text(bx + 130 + 56 + g_len(cbuf) + 8, ry, "条命令，Tab 补全，历史，native 原生终端", p->text); ry += 21;
        g_text(bx, ry, "Linux 兼容层", p->dim); g_text(bx + 130, ry, "原生 Linux x86-64 ABI：ELF64 加载器 + 系统调用层", p->text); ry += 24;
        g_text(bx, ry, "WCT OS 2.0  -  aqtwWCT95  -  Esc 或 × 返回桌面", p->dim);
        mouse_show();
        int c = ui_get_event();
        if (c == EV_DRAG || c == EV_RESIZE) continue;
        if (c == EV_CLICK) { if (ui_close_hit(ui_click_x, ui_click_y)) done = 1; continue; }
        if (c == 27) done = 1;
    }
    proc_app_end(tp);
    ui_close_reset(); ui_drag_reset();
}

/* ---------------- Help (desktop help as a normal multi-window app) ---------------- */
static void app_help(void) {
    if (!wm_active) { win_x = 212; win_y = 150; win_w = 640; win_h = 560; }
    int tp = proc_app_start("help", "桌面帮助窗口", 32);
    int done = 0;
    while (!done) {
        const Pal *p = pal();
        int wx = win_x, wy = win_y, ww = win_w, wh = win_h, bx, by;
        mouse_hide();
        ui_window(wx, wy, ww, wh, "帮助 - WCT OS 2.0", &bx, &by);
        int y = by + 2;
        g_text(bx, y, "多窗口与鼠标", p->accent); y += 22;
        g_text(bx, y, "单击悬浮栏图标         打开 / 切换 / 最小化（红点=使用中，红线=已隐藏）", p->text); y += 19;
        g_text(bx, y, "拖动窗口标题栏         2px 极简幽灵框，松手后窗口移到新位置", p->text); y += 19;
        g_text(bx, y, "自由缩放               拖窗口四边或四角，2px 幽灵框预览，松手生效", p->text); y += 19;
        g_text(bx, y, "最大化 / 还原          点绿色圆点(XP 蓝色方块)、双击标题栏或右键菜单", p->text); y += 19;
        g_text(bx, y, "关闭窗口               点左上红色圆点 / 右上 × 或按 Esc（点正文不误关）", p->text); y += 19;
        g_text(bx, y, "悬浮栏操作             右键桌面应用/文件固定；右键栏内图标取消固定 / 关闭", p->text); y += 19;
        g_text(bx, y, "关机按钮               悬浮栏正下方的红色电源按钮，保存数据后关机", p->text); y += 19;
        g_text(bx, y, "右键菜单               桌面/图标/窗口右键：新建、重命名、删除、最小化/关闭", p->text); y += 19;
        g_text(bx, y, "桌面快捷键             方向键/Tab 选图标  Enter/双击打开  T 主题  W 壁纸  ? 帮助", p->text); y += 19;
        g_text(bx, y, "桌面图标               双击打开，长按拖动换位置，右键紧凑菜单（系统应用不可改名）", p->text); y += 19;
        g_text(bx, y, "设置应用               修改用户名、密码、头像、主题、壁纸、锁定/注销", p->text); y += 24;
        g_text(bx, y, "登录与账户", p->accent); y += 22;
        g_text(bx, y, "登录页：头像 + 密码，左侧选用户（含 root），支持注册新用户（最多 8 个）", p->text); y += 19;
        g_text(bx, y, "默认 user 无密码且仅一个账户时不阻拦开机；root 密码 root；登录数据存磁盘", p->text); y += 19;
        g_text(bx, y, "在 登录页/设置/终端(passwd,rename) 管理账户，重启后保留", p->text); y += 19;
        g_text(bx, y, "终端: sudo su 变 root；passwd / rename / users / su <用户> / lock / logout", p->text); y += 24;
        g_text(bx, y, "终端特性", p->accent); y += 22;
        g_text(bx, y, "Tab 补全、↑↓ 历史、→ 接受淡蓝色行内命令建议、光标闪烁", p->text); y += 19;
        g_text(bx, y, "桌面图标：终端 文件 编辑器 计算器 主题 监视器 时钟 系统 设置 游戏 画图", p->dim); y += 19;
        g_text(bx, wy + wh - 32, "Esc/× 关闭   拖标题栏移动   拖边缘缩放   双击标题栏最大化", p->accent2);
        mouse_show();
        int c = ui_get_event();
        if (c == EV_DRAG || c == EV_RESIZE) continue;
        if (c == EV_CLICK) { if (ui_close_hit(ui_click_x, ui_click_y)) done = 1; continue; }
        if (c == 27 || c == 'q' || c == 'Q') done = 1;
    }
    proc_app_end(tp);
    ui_close_reset(); ui_drag_reset();
}

#endif