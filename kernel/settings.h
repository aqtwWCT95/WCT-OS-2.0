/* WCT-OS 2.0 Settings app: account (change username / password / preset or custom drawn avatar),
 * appearance (theme / wallpaper), session (lock / logout). Works inside the multi-window manager
 * (coroutine app) and standalone. */
#ifndef WCT_SETTINGS_H
#define WCT_SETTINGS_H

static const char *st_res_label[6] = {
    "1280x720 (720p)", "1366x768 (WXGA)", "1600x900 (HD+)",
    "1920x1080 (Full HD)", "2560x1440 (2K)", "1024x768 (4:3)"
};
static int st_rect[16][4];      /* clickable regions computed while drawing: [id] = x0,y0,x1,y1 */
static void st_set(int id, int x0, int y0, int x1, int y1) {
    st_rect[id][0] = x0; st_rect[id][1] = y0; st_rect[id][2] = x1; st_rect[id][3] = y1;
}
static int st_hit(int id, int mx, int my) {
    return st_rect[id][0] >= 0 && mx >= st_rect[id][0] && mx <= st_rect[id][2] && my >= st_rect[id][1] && my <= st_rect[id][3];
}
static void st_button(const Pal *p, int id, const char *label, int x, int y, int w, int h, int focused) {
    u32 base = mixc(p->panel, p->accent, focused ? 125 : 80);
    g_round(x, y, w, h, 10, focused ? p->accent : mixc(p->accent, p->panel, 120));
    g_round(x + 1, y + 1, w - 2, h - 2, 9, base);
    g_text_c(x + w / 2, y + (h - 16) / 2, label, focused ? 0xFFFFFF : p->text);
    st_set(id, x, y, x + w, y + h);
}
static void st_field(const Pal *p, const char *text, int len, int mask, int x, int y, int w, int h, int focused, const char *placeholder) {
    g_round(x, y, w, h, 9, focused ? p->accent : mixc(p->accent, p->panel, 140));
    g_round(x + 1, y + 1, w - 2, h - 2, 8, mixc(p->panel, p->w1, 140));
    int tx = x + 12, ty = y + (h - 16) / 2;
    if (len == 0) { g_text(tx, ty, placeholder, p->dim); return; }
    if (mask) {
        for (int i = 0; i < len; i++) g_text(tx + i * 10, ty, "*", p->text);
        if (focused) g_fill(tx + len * 10 + 1, ty, 2, 16, p->accent2);
    } else {
        g_text(tx, ty, text, p->text);
        if (focused) g_fill(tx + g_len(text) + 2, ty, 2, 16, p->accent2);
    }
}

static void app_settings(void) {
    int mode = 0;              /* 0 main, 1 edit username, 2 change password, 3 draw custom avatar */
    int focus = 0;             /* focused main button id 0..11 */
    int res_sel = fat32_read_res_pref();   /* 0..5, matches GRUB resolution menu order */
    int theme_sel = cur_theme;             /* pending appearance config, applied with 应用配置 */
    int wp_sel = ui_wp;
    int fld = 0;               /* focused password field 0..2 */
    char f1[24], f2[24], f3[24]; int n1 = 0, n2 = 0, n3 = 0;
    f1[0] = f2[0] = f3[0] = 0;
    unsigned char ed_px[AVATAR_PIX * AVATAR_PIX];
    int ed_col = 1;
    avatar_px_default(ed_px);
    char msg[110]; msg[0] = 0; int msg_ok = 0;
    if (!wm_active) { win_x = 146; win_y = 72; win_w = 720; win_h = 620; }
    int tp = proc_app_start("settings", "系统设置 (账户/密码/外观)", 64);
    int done = 0;
    while (!done) {
        const Pal *p = pal();
        int wx = win_x, wy = win_y, ww = win_w, wh = win_h, bx, by;
        for (int i = 0; i < 16; i++) st_set(i, -1, -1, -1, -1);
        char title[64];
        if (mode == 3) app_title_cat(title, 64, "设置 - 自绘头像", "");
        else app_title_cat(title, 64, "设置 - 系统设置", "");
        mouse_hide();
        ui_window(wx, wy, ww, wh, title, &bx, &by);
        if (mode == 0) {
            int y = by;
            g_text(bx, y, "账户与安全", p->accent);
            g_fill(bx, y + 20, ww - 72, 1, mixc(p->panel, p->accent, 110)); y += 30;
            g_circle(bx + 26, y + 16, 25, mixc(p->accent, p->panel, 120));
            draw_user_avatar(active_user, bx + 26, y + 16, 21);
            g_text(bx + 64, y + 8, "当前用户", p->dim); g_text(bx + 136, y + 8, cur_user_name, p->text);
            g_text(bx + 252, y + 8, "uid=", p->dim);
            { char nb[12]; itoa_k(cur_uid, nb); g_text(bx + 252 + 32, y + 8, nb, p->text);
              g_text(bx + 252 + 32 + g_len(nb) * 8 + 8, y + 8, cur_uid == 0 ? "管理员 (root)" : "普通用户", p->dim); }
            y += 46;
            int bw = (ww - 76 - 3 * 8) / 4;
            if (bw < 100) bw = 100;
            st_button(p, 0, "修改用户名", bx, y, bw, 36, focus == 0);
            st_button(p, 1, "修改密码", bx + (bw + 8), y, bw, 36, focus == 1);
            st_button(p, 8, "更换头像", bx + 2 * (bw + 8), y, bw, 36, focus == 8);
            st_button(p, 9, "自绘头像", bx + 3 * (bw + 8), y, bw, 36, focus == 9);
            y += 48;
            if (msg[0]) { g_text(bx, y, msg, msg_ok ? p->ok : p->warn); y += 22; }
            y += 10;
            g_text(bx, y, "外观与主题", p->accent);
            g_fill(bx, y + 20, ww - 72, 1, mixc(p->panel, p->accent, 110)); y += 30;
            g_text(bx, y, "主题", p->dim);
            st_button(p, 2, "<", bx + 80, y - 4, 36, 30, focus == 2);
            g_text(bx + 140, y, themes[theme_sel].name, p->accent2);
            st_button(p, 3, ">", bx + 300, y - 4, 36, 30, focus == 3);
            g_text(bx + 360, y, "设置中选择，点击应用配置生效", p->dim); y += 40;
            g_text(bx, y, "壁纸", p->dim);
            st_button(p, 4, "<", bx + 80, y - 4, 36, 30, focus == 4);
            g_text(bx + 140, y, theme_sel == THEME_XP ? "怀旧蓝天（锁定）" : wp_names[wp_sel], p->accent);
            st_button(p, 5, ">", bx + 300, y - 4, 36, 30, focus == 5);
            g_text(bx + 360, y, "设置中选择，点击应用配置生效", p->dim); y += 40;
            st_button(p, 12, "应用配置", bx + 80, y, 180, 34, focus == 12);
            {
                int eff_wp = theme_sel == THEME_XP ? 3 : wp_sel;
                if (theme_sel == cur_theme && eff_wp == ui_wp) g_text(bx + 280, y + 9, "当前配置已应用", p->dim);
                else g_text(bx + 280, y + 9, "有未应用的更改", p->warn);
            }
            y += 46;
            g_text(bx, y, "窗口拖动", p->dim);
            st_button(p, 10, store_img.drag_full ? "完整拖动（实时跟随）" : "幽灵框（极简 2px 边框）", bx + 110, y - 4, 280, 30, focus == 10);
            g_text(bx + 404, y, "点击切换，立即生效并持久化", p->dim); y += 40;
            g_text(bx, y, "分辨率", p->dim);
            st_button(p, 11, st_res_label[res_sel], bx + 110, y - 4, 280, 30, focus == 11);
            g_text(bx + 404, y, "点击切换，写入U盘重启生效", p->dim); y += 42;
            g_text(bx, y, "会话", p->accent);
            g_fill(bx, y + 20, ww - 72, 1, mixc(p->panel, p->accent, 110)); y += 30;
            st_button(p, 6, "锁定屏幕", bx, y, 180, 36, focus == 6);
            st_button(p, 7, "注销登录", bx + 200, y, 180, 36, focus == 7);
            y += 44;
            g_text(bx, y, store_mounted ? "账户与系统设置保存在磁盘 WCTSTORE 分区（重启后保留；root 密码 root）" : "未找到 WCTSTORE 分区：本次设置仅保存在内存中（root 密码 root）", p->dim);
            ui_hint(bx, wy + wh - 32, "↑↓←→ 选择  Enter 执行  Esc 关闭  拖边缘缩放");
        } else if (mode == 1) {
            int y = by + 4;
            g_text(bx, y, "修改用户名", p->accent);
            g_fill(bx, y + 20, ww - 72, 1, mixc(p->panel, p->accent, 110)); y += 34;
            g_text(bx, y, "新用户名（2-20 位字母/数字/_/-，不能为 root，不能与其它账户重名）", p->text); y += 26;
            st_field(p, f1, n1, 0, bx, y, 420, 40, 1, "输入新的用户名..."); y += 56;
            if (msg[0]) { g_text(bx, y, msg, msg_ok ? p->ok : p->warn); y += 24; }
            st_button(p, 8, "保存", bx, y + 8, 160, 36, 1);
            st_button(p, 9, "取消", bx + 180, y + 8, 160, 36, 0);
            g_text(bx, y + 64, "修改后：提示符、桌面顶栏、登录界面、窗口标题立即使用新用户名", p->dim);
            ui_hint(bx, wy + wh - 32, "输入 Backspace  Enter 保存  Esc 取消");
        } else if (mode == 2) {
            int y = by + 4;
            g_text(bx, y, "修改密码（普通用户 ", p->text); g_text(bx + 184, y, cur_user_name, p->accent2); g_text(bx + 184 + g_len(cur_user_name) * 8, y, "）", p->text);
            g_fill(bx, y + 20, ww - 72, 1, mixc(p->panel, p->accent, 110)); y += 34;
            g_text(bx, y, "当前密码", p->dim);
            st_field(p, f1, n1, 1, bx + 110, y - 8, 380, 36, fld == 0, cur_user_pass[0] ? "输入当前密码" : "尚未设置密码，留空即可"); y += 50;
            g_text(bx, y, "新密码", p->dim);
            st_field(p, f2, n2, 1, bx + 110, y - 8, 380, 36, fld == 1, "输入新密码 (1-20 位)"); y += 50;
            g_text(bx, y, "确认新密码", p->dim);
            st_field(p, f3, n3, 1, bx + 110, y - 8, 380, 36, fld == 2, "再次输入新密码"); y += 52;
            if (msg[0]) { g_text(bx, y, msg, msg_ok ? p->ok : p->warn); y += 24; }
            st_button(p, 8, "保存新密码", bx, y + 6, 170, 36, 1);
            st_button(p, 9, "取消", bx + 190, y + 6, 160, 36, 0);
            g_text(bx, y + 62, "设置密码后开机需登录；写入磁盘 WCTSTORE 分区后重启仍然生效", p->dim);
            ui_hint(bx, wy + wh - 32, "Tab 切换输入框  Enter 下一步/保存  Esc 取消");
        } else {
            /* custom 24x24 pixel avatar editor */
            int eaw = ww - 56, eah = wh - 90;
            AvLayout edL;
            av_editor_render(p, bx, by, eaw, eah, ed_px, ed_col, &edL);
        }
        mouse_show();
        int c = ui_get_event();
        if (c == EV_DRAG || c == EV_RESIZE) continue;
        int act = -1;
        if (c == EV_CLICK) {
            int mx = ui_click_x, my = ui_click_y;
            if (ui_close_hit(mx, my)) { if (mode == 0) done = 1; else { mode = 0; msg[0] = 0; } continue; }
            if (mode == 3) {
                int eaw = ww - 56, eah = wh - 90;
                AvLayout L;
                av_layout(bx, by, eaw, eah, 20, &L);
                if (mx >= L.save_x && mx < L.save_x + L.save_w && my >= L.save_y && my < L.save_y + L.save_h) {
                    accounts[active_user].avatar = AVATAR_CUSTOM;
                    for (int k = 0; k < AVATAR_PIX * AVATAR_PIX; k++) accounts[active_user].avatar_px[k] = (unsigned char)(ed_px[k] & 15);
                    store_dirty = 1; store_poll();
                    mode = 0; msg_ok = 1;
                    str_copy(msg, "自绘头像已应用（登录界面与桌面同步生效）", sizeof(msg));
                    continue;
                }
                if (mx >= L.cancel_x && mx < L.cancel_x + L.cancel_w && my >= L.cancel_y && my < L.cancel_y + L.cancel_h) {
                    mode = 0; msg[0] = 0; continue;
                }
                if (mx >= L.clear_x && mx < L.clear_x + L.clear_w && my >= L.clear_y && my < L.clear_y + L.clear_h) {
                    for (int k = 0; k < AVATAR_PIX * AVATAR_PIX; k++) ed_px[k] = 0;
                    continue;
                }
                int pi = av_hit_pal(&L, mx, my);
                if (pi >= 0) { ed_col = pi; continue; }
                int gx, gy;
                if (av_hit_grid(&L, mx, my, &gx, &gy)) {
                    av_px_cell(ed_px, gx, gy, ed_col);
                    int lx = gx, ly = gy;
                    ms_click_x = -1;
                    for (;;) {
                        input_poll();
                        int ngx, ngy;
                        if (av_hit_grid(&L, ms_x, ms_y, &ngx, &ngy) && (ngx != lx || ngy != ly)) {
                            av_px_line(ed_px, lx, ly, ngx, ngy, ed_col);
                            lx = ngx; ly = ngy;
                            mouse_hide();
                            ui_window(wx, wy, ww, wh, title, &bx, &by);
                            av_editor_render(p, bx, by, eaw, eah, ed_px, ed_col, 0);
                            wm_live_flush();
                        }
                        if (!(ms_btn & 1)) break;
                        __asm__ volatile("pause");
                    }
                    ms_click_x = -1;
                    wm_live_restore();
                    continue;
                }
                continue;
            }
            if (mode == 1 || mode == 2) {
                if (st_hit(8, mx, my)) act = 8;
                else if (st_hit(9, mx, my)) act = 9;
                else if (mode == 2) {
                    /* click near a field selects it */
                    if (my < by + 100) fld = 0; else if (my < by + 150) fld = 1; else if (my < by + 200) fld = 2;
                }
                continue;
            }
            for (int i = 0; i < 13; i++) if (st_hit(i, mx, my)) { focus = i; act = i; break; }
            if (act < 0) continue;
        } else if (mode == 0) {
            if (c == 27) { done = 1; continue; }
            if (c == K_UP || c == K_LEFT) { focus = (focus + 12) % 13; continue; }
            if (c == K_DOWN || c == K_RIGHT) { focus = (focus + 1) % 13; continue; }
            if (c == '\n' || c == '\r' || c == ' ') { act = focus; }
            else continue;
        } else if (mode == 1) {
            if (c == 27) { mode = 0; msg[0] = 0; continue; }
            if (c == '\b') { g_utf8_back(f1, &n1); continue; }
            if (c == '\n' || c == '\r') { act = 8; }
            else if (c >= 32 && c < 256 && c != 127 && n1 < 20) { f1[n1++] = (char)c; f1[n1] = 0; continue; }
            else continue;
        } else if (mode == 3) {
            if (c == 27) { mode = 0; msg[0] = 0; continue; }
            if (c == 's' || c == 'S') {
                accounts[active_user].avatar = AVATAR_CUSTOM;
                for (int k = 0; k < AVATAR_PIX * AVATAR_PIX; k++) accounts[active_user].avatar_px[k] = (unsigned char)(ed_px[k] & 15);
                store_dirty = 1; store_poll();
                mode = 0; msg_ok = 1;
                str_copy(msg, "自绘头像已应用（登录界面与桌面同步生效）", sizeof(msg));
                continue;
            }
            if (c == 'c' || c == 'C') {
                for (int k = 0; k < AVATAR_PIX * AVATAR_PIX; k++) ed_px[k] = 0;
                continue;
            }
            if (c >= '0' && c <= '9') { ed_col = c - '0'; continue; }
            if (c >= 'a' && c <= 'f') { ed_col = 10 + (c - 'a'); continue; }
            if (c >= 'A' && c <= 'F') { ed_col = 10 + (c - 'A'); continue; }
            continue;
        } else {
            if (c == 27) { mode = 0; msg[0] = 0; continue; }
            if (c == '\t' || c == K_DOWN || c == K_UP) { fld = (fld + (c == K_UP ? 2 : 1)) % 3; continue; }
            if (c == '\b') {
                if (fld == 0) g_utf8_back(f1, &n1); else if (fld == 1) g_utf8_back(f2, &n2); else if (fld == 2) g_utf8_back(f3, &n3);
                continue;
            }
            if (c == '\n' || c == '\r') { if (fld < 2) { fld++; continue; } act = 8; }
            else if (c >= 32 && c < 256 && c != 127) { if (fld == 0 && n1 < 20) { f1[n1++] = (char)c; f1[n1] = 0; } else if (fld == 1 && n2 < 20) { f2[n2++] = (char)c; f2[n2] = 0; } else if (fld == 2 && n3 < 20) { f3[n3++] = (char)c; f3[n3] = 0; } continue;
            }
            else continue;
        }
        if (act < 0 || act > 12) continue;
        if (mode == 0 && act == 8) {
            int av = accounts[active_user].avatar;
            if (av == AVATAR_CUSTOM || av >= AVATAR_PRESETS - 1) av = 0;
            else av++;
            accounts[active_user].avatar = av;
            store_dirty = 1;
            msg_ok = 1; str_copy(msg, "头像已更换（登录界面与桌面同步生效）", sizeof(msg));
        }
        else if (act == 0) {
            if (cur_uid == 0) { msg_ok = 0; str_copy(msg, "当前为 root，请先退出 root 再修改普通账户", sizeof(msg)); }
            else { mode = 1; n1 = 0; f1[0] = 0; msg[0] = 0; msg_ok = 0; }
        }
        else if (act == 1) {
            if (cur_uid == 0) { msg_ok = 0; str_copy(msg, "root 密码固定为 root；请切回普通用户修改密码", sizeof(msg)); }
            else { mode = 2; fld = 0; n1 = n2 = n3 = 0; f1[0] = f2[0] = f3[0] = 0; msg[0] = 0; msg_ok = 0; }
        }
        else if (act == 2) {
            int old = theme_sel;
            theme_sel = (theme_sel + N_THEMES - 1) % N_THEMES;
            if (theme_sel == THEME_XP) wp_sel = 3;
            else if (old == THEME_XP && wp_sel == 3) wp_sel = 0;
        }
        else if (act == 3) {
            int old = theme_sel;
            theme_sel = (theme_sel + 1) % N_THEMES;
            if (theme_sel == THEME_XP) wp_sel = 3;
            else if (old == THEME_XP && wp_sel == 3) wp_sel = 0;
        }
        else if (act == 4) { if (theme_sel != THEME_XP) wp_sel = (wp_sel + N_WP - 1) % N_WP; }
        else if (act == 5) { if (theme_sel != THEME_XP) wp_sel = (wp_sel + 1) % N_WP; }
        else if (act == 12) {
            if (theme_sel == THEME_XP) wp_sel = 3;
            set_theme(theme_sel);
            ui_wp = (theme_sel == THEME_XP) ? 3 : wp_sel;
            store_dirty = 1; store_poll();
            msg_ok = 1;
            str_copy(msg, store_mounted ? "外观配置已应用并写入磁盘" : "外观配置已应用（未挂载磁盘，仅本次有效）", sizeof(msg));
        }
        else if (act == 10) {
            store_img.drag_full = store_img.drag_full ? 0 : 1;
            store_dirty = 1; msg_ok = 1;
            str_copy(msg, store_img.drag_full ? "窗口拖动：完整拖动（窗口实时跟随鼠标）" : "窗口拖动：幽灵框（拖动时只显示 2px 极简边框）", sizeof(msg));
        }
        else if (act == 11) {
            res_sel = (res_sel + 1) % 6;
            int ok = fat32_write_res_pref(res_sel);
            msg_ok = ok;
            if (ok) str_copy(msg, "分辨率已保存，重启后生效（开机菜单默认选中该项）", sizeof(msg));
            else str_copy(msg, "未能写入 U 盘，分辨率设置未保存", sizeof(msg));
        }
        else if (act == 6 || act == 7) { store_sync(); mode_request = 3; done = 1; }
        else if (act == 9) {
            if (mode == 0) {
                mode = 3; ed_col = 1; msg[0] = 0;
                for (int k = 0; k < AVATAR_PIX * AVATAR_PIX; k++) ed_px[k] = accounts[active_user].avatar_px[k];
            } else { mode = 0; msg[0] = 0; }
        }
        else if (act == 8) {
            if (mode == 1) {
                if (!uname_valid(f1)) { msg_ok = 0; str_copy(msg, "名称无效：需 2-20 位字母/数字/_/-，且不能为 root", sizeof(msg)); }
                else if (accounts_find(f1, active_user) >= 0) { msg_ok = 0; str_copy(msg, "该用户名已存在，请换一个", sizeof(msg)); }
                else if (!strcmp_k(f1, cur_user_name)) { msg_ok = 0; str_copy(msg, "新用户名与当前用户名相同", sizeof(msg)); }
                else {
                    str_copy(cur_user_name, f1, (int)sizeof(cur_user_name));
                    store_dirty = 1;
                    msg_ok = 1; str_copy(msg, store_mounted ? "用户名已修改并写入磁盘" : "用户名已修改（仅本次有效）", sizeof(msg));
                    mode = 0;
                }
            } else {
                if (strcmp_k(f1, cur_user_pass) != 0) { msg_ok = 0; str_copy(msg, "当前密码不正确", sizeof(msg)); }
                else if (n2 < 1) { msg_ok = 0; str_copy(msg, "新密码不能为空", sizeof(msg)); }
                else if (strcmp_k(f2, f3) != 0) { msg_ok = 0; str_copy(msg, "两次输入的新密码不一致", sizeof(msg)); }
                else {
                    str_copy(cur_user_pass, f2, (int)sizeof(cur_user_pass));
                    store_dirty = 1;
                    msg_ok = 1; str_copy(msg, store_mounted ? "密码已修改并写入磁盘（重启后保留）" : "密码已修改（未挂载磁盘，仅本次有效）", sizeof(msg));
                    mode = 0;
                }
            }
        }
        if (act == 8 || act == 10) store_poll();   /* avatar / drag mode changes -> save; theme+wallpaper saved by 应用配置 */
    }
    proc_app_end(tp);
    ui_close_reset(); ui_drag_reset();
}

#endif