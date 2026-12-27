/* WCT-OS 2.0 login screen (graphical). Shown after lock / logout and at boot only when a
 * password has been set; fresh systems boot straight to the desktop as `user` (no password). */
#ifndef WCT_AUTH_H
#define WCT_AUTH_H

static int login_screen(void) {
    char un[24], pw[24];
    str_copy(un, user_name, sizeof(un));
    int nu = strlen_k(un), np = 0;
    pw[0] = 0;
    int focus = 1;                 /* 0 = username field, 1 = password field */
    char err[80]; err[0] = 0;
    ms_enabled = 1;
    for (;;) {
        const Pal *p = pal();
        int W = (int)fb_w, H = (int)fb_h;
        int cw = 560, ch = 420, cx = W / 2 - cw / 2, cy = H / 2 - ch / 2 - 16;
        int fx = cx + 64, fw = cw - 128;
        int uy = cy + 150, py = uy + 84, by = cy + ch - 76;
        mouse_hide();
        draw_wallpaper();
        /* brand */
        g_round_grad(24, 20, 28, 28, 8, p->accent2, p->accent);
        g_text_c(38, 26, "W", 0xFFFFFF);
        g_text(60, 24, "WCT OS 2.0", p->text);
        g_text(60 + 92, 24, "| 登录", p->dim);
        /* card */
        g_round(cx + 10, cy + 12, cw, ch, 24, mixc(p->w1, 0x000000, 150));
        g_round(cx - 2, cy - 2, cw + 4, ch + 4, 23, mixc(p->accent, p->panel, 150));
        g_round(cx, cy, cw, ch, 21, p->panel);
        g_circle(W / 2, cy + 56, 34, mixc(p->accent, p->panel, 90));
        g_circle(W / 2, cy + 56, 30, p->accent);
        g_text_c(W / 2, cy + 48, "WCT", 0xFFFFFF);
        g_text_c(W / 2, cy + 102, "欢迎回来, 请登录 WCT OS", p->text);
        /* username field */
        g_text(fx, uy - 22, "用户名", p->dim);
        g_round(fx, uy, fw, 44, 10, focus == 0 ? p->accent : mixc(p->accent, p->panel, 140));
        g_round(fx + 1, uy + 1, fw - 2, 42, 9, mixc(p->panel, p->w1, 140));
        if (nu > 0) g_text(fx + 14, uy + 14, un, p->text);
        else g_text(fx + 14, uy + 14, "输入用户名（默认 user, 管理员 root）", p->dim);
        if (focus == 0) g_fill(fx + 14 + (nu ? g_len(un) : 0) + 2, uy + 13, 2, 18, p->accent2);
        /* password field */
        g_text(fx, py - 22, user_pass[0] ? "密码" : "密码（尚未设置，留空直接登录）", p->dim);
        g_round(fx, py, fw, 44, 10, focus == 1 ? p->accent : mixc(p->accent, p->panel, 140));
        g_round(fx + 1, py + 1, fw - 2, 42, 9, mixc(p->panel, p->w1, 140));
        if (np > 0) {
            for (int i = 0; i < np; i++) g_circle(fx + 20 + i * 14, py + 22, 4, p->text);
        } else g_text(fx + 14, py + 14, user_pass[0] ? "输入密码" : "无需密码，直接回车或点登录", p->dim);
        if (focus == 1) g_fill(fx + 14 + (np ? np * 14 : 0), py + 13, 2, 18, p->accent2);
        /* error line */
        if (err[0]) g_text_c(W / 2, py + 56, err, p->warn);
        /* sign in button */
        g_round(fx, by, fw, 42, 11, p->accent);
        g_round_grad(fx + 2, by + 2, fw - 4, 38, 9, mixc(p->accent, 0xFFFFFF, 40), p->accent);
        g_text_c(W / 2, by + 13, "登  录", 0xFFFFFF);
        /* hints */
        char hint[160];
        if (!user_pass[0])
            str_copy(hint, "账户 user 未设置密码，直接 Enter 即可登录 | root 密码 root | Tab 切换", sizeof(hint));
        else
            str_copy(hint, "已设置登录密码：输入密码登录 | root 密码 root | 可在 设置 应用修改", sizeof(hint));
        g_text_c(W / 2, H - 46, hint, p->dim);
        g_text_c(W / 2, H - 24, "鼠标可点击输入框或“登录” | WCT OS 2.0 | aqtwWCT95 个人开发者", p->dim);
        mouse_show();
        /* wait for one event */
        int submit = 0, changed = 0;
        for (;;) {
            input_poll();
            if (ms_click_x >= 0) {
                int mx = ms_click_x, my = ms_click_y, mbtn = ms_click_btn; ms_click_x = -1;
                if (!(mbtn & 1)) continue;
                if (mx >= fx && mx <= fx + fw && my >= uy && my <= uy + 44) { focus = 0; changed = 1; }
                else if (mx >= fx && mx <= fx + fw && my >= py && my <= py + 44) { focus = 1; changed = 1; }
                else if (mx >= fx && mx <= fx + fw && my >= by && my <= by + 42) { submit = 1; }
                if (changed || submit) break;
            }
            if (kqn) {
                int c = keyq_pop();
                if (c == '\t' || c == K_DOWN || c == K_UP) { focus ^= 1; changed = 1; break; }
                if (c == '\n' || c == '\r') { if (focus == 0) { focus = 1; changed = 1; break; } submit = 1; break; }
                if (c == '\b') {
                    if (focus == 0) { if (nu > 0) { nu--; un[nu] = 0; } }
                    else { if (np > 0) { np--; pw[np] = 0; } }
                    err[0] = 0; changed = 1; break;
                }
                if (c >= 32 && c <= 126) {
                    if (focus == 0) { if (nu < 20) { un[nu++] = (char)c; un[nu] = 0; } }
                    else { if (np < 20) { pw[np++] = (char)c; pw[np] = 0; } }
                    err[0] = 0; changed = 1; break;
                }
                continue;
            }
            __asm__ volatile("pause");
        }
        if (changed) continue;
        if (submit) {
            un[nu] = 0; pw[np] = 0;
            if (strcmp_k(un, "root") == 0 && strcmp_k(pw, ROOT_PASS) == 0) return 0;
            if (strcmp_k(un, user_name) == 0 && strcmp_k(pw, user_pass) == 0) return 1000;
            str_copy(err, "用户名或密码错误, 请重试", sizeof(err));
            np = 0; pw[0] = 0; focus = 1;
            continue;
        }
    }
}

#endif