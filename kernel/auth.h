/* WCT-OS 2.0 multi-user avatar login + registration (graphical).
 * Shown after lock / logout and at boot when accounts need a password (or >1 users);
 * fresh single passwordless `user` still boots straight to the desktop. */
#ifndef WCT_AUTH_H
#define WCT_AUTH_H

static void auth_field(int x, int y, int w, int h, const char *buf, int n, int masked,
                       int focused, const char *ph, const Pal *p)
{
    g_round(x, y, w, h, 10, focused ? p->accent : mixc(p->accent, p->panel, 140));
    g_round(x + 1, y + 1, w - 2, h - 2, 9, mixc(p->panel, p->w1, 140));
    if (masked) {
        if (n > 0) {
            for (int i = 0; i < n; i++) g_circle(x + 18 + i * 13, y + h / 2, 4, p->text);
        } else if (ph) g_text(x + 14, y + (h - 16) / 2, ph, p->dim);
        if (focused) g_fill(x + 14 + (n ? n * 13 + 2 : 0), y + h / 2 - 9, 2, 18, p->accent2);
    } else {
        if (n > 0) g_text(x + 14, y + (h - 16) / 2, buf, p->text);
        else if (ph) g_text(x + 14, y + (h - 16) / 2, ph, p->dim);
        if (focused) g_fill(x + 14 + (n ? g_len(buf) : 0) + 2, y + h / 2 - 9, 2, 18, p->accent2);
    }
}

/* Compact login selector layout (shared by draw + hit testing). The carousel shows
 * only the selected account and up to AUTH_VIS_SIDE avatars on each side; any further
 * accounts are reached by scrolling (mouse wheel / arrows / dots) instead of widening
 * the panel. */
#define AUTH_VIS_SIDE 2
typedef struct {
    int stage_y, panel_x, panel_y, panel_w, panel_h, gap, vis;
    int px0, py0, cw, ch, fx, fw, fy, fh, by0, ry0, rh0;
} AuthLayout;
static void auth_layout(int W, int H, AuthLayout *L) {
    L->vis = AUTH_VIS_SIDE;
    L->gap = 94;
    L->panel_w = 700;
    if (L->panel_w > W - 48) L->panel_w = W - 48;
    L->panel_h = 172;
    L->panel_x = W / 2 - L->panel_w / 2;
    L->stage_y = H / 2 - 175;
    L->panel_y = L->stage_y - 74;
    L->px0 = W / 2 - 220; L->cw = 440; L->ch = 296;
    L->py0 = L->panel_y + L->panel_h + 24;
    L->fx = L->px0 + 32; L->fw = L->cw - 64; L->fy = L->py0 + 72; L->fh = 46;
    L->by0 = L->py0 + 132; L->ry0 = L->py0 + 214; L->rh0 = 38;
}

static void auth_avatar_editor_draw(const Pal *p, int W, int H, const unsigned char *px,
                                    int sel_col, AvLayout *outL) {
    int cw = 800, ch = 620, cx = W / 2 - cw / 2, cy = H / 2 - ch / 2 - 6;
    g_round(cx + 10, cy + 12, cw, ch, 24, mixc(p->w1, 0x000000, 150));
    g_round(cx - 2, cy - 2, cw + 4, ch + 4, 23, mixc(p->accent, p->panel, 150));
    g_round(cx, cy, cw, ch, 21, p->panel);
    g_text(cx + 36, cy + 24, "自绘头像", p->text);
    g_text(cx + cw - 180, cy + 26, "24 x 24 像素画", p->dim);
    av_editor_render(p, cx + 36, cy + 64, cw - 72, ch - 90, px, sel_col, outL);
    g_text_c(W / 2, H - 32, "WCT OS 2.0 - 多用户头像登录 - aqtwWCT95 个人开发者", p->dim);
}

/* returns UID (0 for root, 1000+idx for normal users) */
static int login_screen(void) {
    int sel = active_user;
    if (sel < 0 || sel >= user_n) sel = 0;
    int mode = 0;                       /* 0 = pick user/login, 1 = register, 2 = draw custom avatar */
    int focus = 0;                      /* 0 = password field, 1 = login button */
    char pw[24]; int np = 0; pw[0] = 0;
    char msg[96]; msg[0] = 0; int msg_ok = 0;
    /* registration state */
    char ru[24], rp[24], rp2[24];
    int rnu = 0, rnp = 0, rnp2 = 0, rav = 0, rfocus = 0;
    unsigned char reg_px[AVATAR_PIX * AVATAR_PIX];
    int rsel_col = 1;
    char rmsg[96]; rmsg[0] = 0;
    avatar_px_default(reg_px);
    ru[0] = rp[0] = rp2[0] = 0;
    ms_enabled = 1;
    ms_wheel = 0;
    for (;;) {
        const Pal *p = pal();
        int W = (int)fb_w, H = (int)fb_h;
        mouse_hide();
        draw_wallpaper();
        /* brand */
        g_round_grad(24, 20, 28, 28, 8, p->accent2, p->accent);
        g_text_c(38, 26, "W", 0xFFFFFF);
        g_text(60, 24, "WCT OS 2.0", p->text);
        g_text(60 + 92, 24, "| 登录", p->dim);

        if (mode == 0) {
            int total = user_n + 1;             /* normal accounts + root */
            if (sel < 0 || sel >= total) sel = 0;
            AuthLayout L; auth_layout(W, H, &L);
            int visible = L.vis * 2 + 1;

            /* compact carousel backdrop */
            g_round(L.panel_x + 10, L.panel_y + 12, L.panel_w, L.panel_h, 38, mixc(p->w1, 0x000000, 150));
            g_round(L.panel_x - 2, L.panel_y - 2, L.panel_w + 4, L.panel_h + 4, 37, mixc(p->accent, p->panel, 150));
            g_round(L.panel_x, L.panel_y, L.panel_w, L.panel_h, 35, p->panel);
            g_round(L.panel_x + 16, L.panel_y + 18, L.panel_w - 32, 2, 1, mixc(p->accent, p->panel, 70));

            /* side avatars: only up to AUTH_VIS_SIDE each side, far to near, selected draws last */
            for (int dist = L.vis; dist >= 1; dist--) {
                for (int side = -1; side <= 1; side += 2) {
                    int i = sel + side * dist;
                    if (i < 0 || i >= total) continue;
                    int is_root = (i == user_n);
                    int ax = W / 2 + side * dist * L.gap;
                    int r = dist == 1 ? 32 : 26;
                    int ay = L.stage_y + 10 + (dist > 1 ? 6 : 0);
                    g_circle(ax, ay, r + 4, mixc(p->accent, p->panel, 160));
                    g_circle(ax, ay, r, mixc(p->panel, p->w1, 175));
                    if (is_root) draw_avatar(AVATAR_ROOT, ax, ay, r - 8);
                    else draw_user_avatar(i, ax, ay, r - 8);
                    const char *sn = is_root ? "root" : accounts[i].name;
                    char sl[14]; int k; for (k = 0; k < 10 && sn[k]; k++) sl[k] = sn[k]; sl[k] = 0;
                    g_text_c(ax, ay + r + 6, sl, p->dim);
                }
            }
            /* selected avatar: compact foreground card */
            int is_root = (sel == user_n);
            const char *nm = is_root ? "root" : accounts[sel].name;
            int ax = W / 2, ay = L.stage_y;
            g_circle(ax, ay, 58, mixc(p->panel, p->accent, 190));
            g_circle(ax, ay, 52, 0xFFFFFF);
            g_circle(ax, ay, 48, p->accent);
            g_circle(ax, ay, 43, p->panel);
            if (is_root) draw_avatar(AVATAR_ROOT, ax, ay, 35);
            else draw_user_avatar(sel, ax, ay, 35);
            g_text_c(ax, L.stage_y + 62, nm, p->text);
            g_text_c(ax, L.stage_y + 80, is_root ? "系统管理员" : "普通用户", p->dim);
            if (total > 1) {
                g_circle(W / 2 - 300, L.stage_y, 22, mixc(p->accent, p->panel, 150));
                g_circle(W / 2 + 300, L.stage_y, 22, mixc(p->accent, p->panel, 150));
                g_text_c(W / 2 - 302, L.stage_y - 8, "<", p->text);
                g_text_c(W / 2 + 298, L.stage_y - 8, ">", p->text);
            }
            /* overflow indicator: scroll track under the panel when more users exist than visible */
            if (total > visible) {
                int tw_trk = 150, tx0 = W / 2 - tw_trk / 2, ty0 = L.panel_y + L.panel_h + 9;
                g_round(tx0, ty0, tw_trk, 4, 2, mixc(p->accent, p->panel, 175));
                int tw_th = tw_trk * visible / total;
                if (tw_th < 24) tw_th = 24;
                int tx = tx0 + (tw_trk - tw_th) * sel / (total > 1 ? total - 1 : 1);
                g_round(tx, ty0, tw_th, 4, 2, p->accent);
            }

            /* login card below the compact carousel */
            g_round(L.px0 + 10, L.py0 + 12, L.cw, L.ch, 24, mixc(p->w1, 0x000000, 150));
            g_round(L.px0 - 2, L.py0 - 2, L.cw + 4, L.ch + 4, 23, mixc(p->accent, p->panel, 150));
            g_round(L.px0, L.py0, L.cw, L.ch, 21, p->panel);
            int has_pw = is_root || accounts[sel].pass[0] != 0;
            g_text_c(W / 2, L.py0 + 20, is_root ? "管理员登录" : "欢迎回来", p->text);
            g_text_c(W / 2, L.py0 + 44, has_pw ? "输入密码后按 Enter 或点击登录" : "尚未设置密码，可直接登录；密码可在设置中修改", p->dim);
            auth_field(L.fx, L.fy, L.fw, L.fh, pw, np, 1, focus == 0,
                       has_pw ? "输入密码" : "未设置密码，直接点登录", p);
            g_round(L.fx, L.by0, L.fw, 46, 11, p->accent);
            g_round_grad(L.fx + 2, L.by0 + 2, L.fw - 4, 42, 9, mixc(p->accent, 0xFFFFFF, 40), p->accent);
            g_text_c(W / 2, L.by0 + 15, focus == 1 ? "[ 登 录 ]" : "登  录", 0xFFFFFF);
            if (msg[0]) g_text_c(W / 2, L.by0 + 54, msg, msg_ok ? p->accent2 : p->warn);
            int can_reg = user_n < USER_MAX;
            g_round(L.fx, L.ry0, L.fw, L.rh0, 10, mixc(p->accent, p->panel, 90));
            g_round(L.fx + 1, L.ry0 + 1, L.fw - 2, L.rh0 - 2, 9, mixc(p->panel, p->w1, 150));
            g_text_c(W / 2, L.ry0 + 11, can_reg ? "+ 注册新用户" : "用户数已满 (8/8)", can_reg ? p->text : p->dim);
            g_text_c(W / 2, H - 62, "滚轮 / 点击两侧头像或 ← → 滚动选择 | Enter 登录 | 密码仅在登录后的设置中修改",
                     p->dim);
            g_text_c(W / 2, H - 32, "WCT OS 2.0 - 多用户头像登录 - aqtwWCT95 个人开发者", p->dim);
        } else if (mode == 1) {
            /* registration card */
            int cw = 620, ch = 570, cx = W / 2 - cw / 2, cy = H / 2 - ch / 2 - 6;
            int fx = cx + 70, fw = 480;
            int uy = cy + 218, py = cy + 286, cy2 = cy + 354;
            int by = cy + ch - 88;
            g_round(cx + 10, cy + 12, cw, ch, 24, mixc(p->w1, 0x000000, 150));
            g_round(cx - 2, cy - 2, cw + 4, ch + 4, 23, mixc(p->accent, p->panel, 150));
            g_round(cx, cy, cw, ch, 21, p->panel);
            g_text(cx + 54, cy + 42, "注册新用户", p->text);
            g_text(cx + cw - 200, cy + 42, "创建本地账户", p->dim);

            g_text(cx + 54, cy + 84, "选择头像（最后一个可自绘）", p->dim);
            int nav = AVATAR_PRESETS + 1;
            int aw = nav * 66 - 10, ax0 = cx + (cw - aw) / 2;
            for (int i = 0; i < nav; i++) {
                int acx = ax0 + i * 66 + 28, acy = cy + 150;
                int is_sel = (i == AVATAR_PRESETS) ? (rav == AVATAR_CUSTOM) : (rav == i);
                if (is_sel) {
                    g_circle(acx, acy, 30, p->accent);
                    g_circle(acx, acy, 27, 0xFFFFFF);
                } else {
                    g_circle(acx, acy, 29, mixc(p->accent, p->panel, 150));
                    g_circle(acx, acy, 26, p->panel);
                }
                if (i == AVATAR_PRESETS) {
                    draw_avatar_ex(AVATAR_CUSTOM, reg_px, acx, acy, 23);
                    g_circle(acx + 19, acy + 19, 9, p->accent);
                    g_text_c(acx + 19, acy + 11, "+", 0xFFFFFF);
                } else draw_avatar(i, acx, acy, 23);
            }
            g_text(fx, uy - 20, "用户名（字母/数字/下划线，2-20 位）", p->dim);
            auth_field(fx, uy, fw, 40, ru, rnu, 0, rfocus == 0, "输入新用户名", p);
            g_text(fx, py - 20, "密码（1-20 位）", p->dim);
            auth_field(fx, py, fw, 40, rp, rnp, 1, rfocus == 1, "输入密码", p);
            g_text(fx, cy2 - 20, "确认密码", p->dim);
            auth_field(fx, cy2, fw, 40, rp2, rnp2, 1, rfocus == 2, "再次输入密码", p);
            if (rmsg[0]) g_text_c(cx + cw / 2, cy2 + 58, rmsg, p->warn);

            int bw = 220, bx1 = cx + 70, bx2 = cx + cw - 70 - bw;
            g_round(bx1, by, bw, 42, 11, p->accent);
            g_text_c(bx1 + bw / 2, by + 13, "创建账户", 0xFFFFFF);
            g_round(bx2, by, bw, 42, 11, mixc(p->accent, p->panel, 110));
            g_text_c(bx2 + bw / 2, by + 13, "返回登录", p->text);
            g_text_c(cx + cw / 2, cy + ch - 28, "Tab / 上下键切换输入框 | Enter 下一步 | Esc 返回登录", p->dim);
            g_text_c(W / 2, H - 32, "WCT OS 2.0 - 多用户头像登录 - aqtwWCT95 个人开发者", p->dim);
        } else {
            /* custom avatar editor card (drawn over the same wallpaper/brand) */
            auth_avatar_editor_draw(p, W, H, reg_px, rsel_col, 0);
        }

        ime_draw_overlay();
        mouse_show();

        int submit = 0, changed = 0, do_reg = 0;
        for (;;) {
            input_poll();
            if (ime_dirty) { ime_dirty = 0; changed = 1; break; }
            if (ms_wheel) {
                int wz = ms_wheel; ms_wheel = 0;
                if (mode == 0) {
                    int total = user_n + 1;
                    if (wz < 0) sel = (sel + 1) % total;         /* wheel down -> next/right */
                    else sel = (sel + total - 1) % total;        /* wheel up -> previous/left */
                    np = 0; pw[0] = 0; msg[0] = 0; focus = 0; changed = 1; break;
                }
            }
            if (ms_click_x >= 0) {
                int mx = ms_click_x, my = ms_click_y, mbtn = ms_click_btn; ms_click_x = -1;
                if (!(mbtn & 1)) continue;
                if (mode == 0) {
                    int total = user_n + 1;
                    AuthLayout L; auth_layout(W, H, &L);
                    /* click selected avatar: no-op; click compact visible side avatar: switch selection */
                    int dxs = mx - W / 2, dys = my - L.stage_y;
                    int in_sel = dxs * dxs + dys * dys <= 58 * 58;
                    if (!in_sel) {
                        for (int d = -L.vis; d <= L.vis; d++) {
                            if (d == 0) continue;
                            int i = sel + d;
                            if (i < 0 || i >= total) continue;
                            int dist = d < 0 ? -d : d;
                            int ax = W / 2 + d * L.gap;
                            int ay = L.stage_y + 10 + (dist > 1 ? 6 : 0);
                            int r = (dist == 1 ? 32 : 26) + 8;
                            int dx = mx - ax, dy = my - ay;
                            if (dx * dx + dy * dy <= r * r) {
                                sel = i; np = 0; pw[0] = 0; msg[0] = 0; focus = 0; changed = 1; break;
                            }
                        }
                    }
                    if (changed) break;
                    if (total > 1) {
                        int da = (mx - (W / 2 - 300)) * (mx - (W / 2 - 300)) + (my - L.stage_y) * (my - L.stage_y);
                        int db = (mx - (W / 2 + 300)) * (mx - (W / 2 + 300)) + (my - L.stage_y) * (my - L.stage_y);
                        if (da <= 30 * 30) { sel = (sel + total - 1) % total; np = 0; pw[0] = 0; msg[0] = 0; focus = 0; changed = 1; break; }
                        if (db <= 30 * 30) { sel = (sel + 1) % total; np = 0; pw[0] = 0; msg[0] = 0; focus = 0; changed = 1; break; }
                    }
                    /* click on the compact overflow scroll track jumps to that account */
                    int visible = L.vis * 2 + 1;
                    if (total > visible) {
                        int tw_trk = 150, tx0 = W / 2 - tw_trk / 2, ty0 = L.panel_y + L.panel_h + 9;
                        if (mx >= tx0 - 6 && mx <= tx0 + tw_trk + 6 && my >= ty0 - 6 && my <= ty0 + 10) {
                            int nx = mx - tx0; if (nx < 0) nx = 0; if (nx > tw_trk) nx = tw_trk;
                            sel = nx * (total - 1) / tw_trk;
                            if (sel < 0) sel = 0; if (sel >= total) sel = total - 1;
                            np = 0; pw[0] = 0; msg[0] = 0; focus = 0; changed = 1; break;
                        }
                    }
                    if (mx >= L.fx && mx < L.fx + L.fw && my >= L.fy && my < L.fy + L.fh) { focus = 0; changed = 1; break; }
                    if (mx >= L.fx && mx < L.fx + L.fw && my >= L.by0 && my < L.by0 + 46) { submit = 1; break; }
                    if (mx >= L.fx && mx < L.fx + L.fw && my >= L.ry0 && my < L.ry0 + L.rh0) {
                        if (user_n < USER_MAX) {
                            mode = 1; rnu = rnp = rnp2 = 0; ru[0] = rp[0] = rp2[0] = 0;
                            rav = 0; rfocus = 0; rmsg[0] = 0;
                            avatar_px_default(reg_px); rsel_col = 1; changed = 1;
                        }
                        break;
                    }
                } else if (mode == 1) {
                    int cw = 620, ch = 570, cx = W / 2 - cw / 2, cy = H / 2 - ch / 2 - 6;
                    int fx = cx + 70, fw = 480;
                    int uy = cy + 218, py = cy + 286, cy2 = cy + 354;
                    int nav = AVATAR_PRESETS + 1;
                    int aw = nav * 66 - 10, ax0 = cx + (cw - aw) / 2;
                    int hit_av = 0;
                    for (int i = 0; i < nav; i++) {
                        int acx = ax0 + i * 66 + 28, acy = cy + 150;
                        int dx = mx - acx, dy = my - acy;
                        if (dx * dx + dy * dy <= 31 * 31) {
                            if (i == AVATAR_PRESETS) { mode = 2; rmsg[0] = 0; }
                            else rav = i;
                            hit_av = 1; changed = 1; break;
                        }
                    }
                    if (hit_av) break;
                    if (mx >= fx && mx < fx + fw && my >= uy && my < uy + 40) { rfocus = 0; changed = 1; break; }
                    if (mx >= fx && mx < fx + fw && my >= py && my < py + 40) { rfocus = 1; changed = 1; break; }
                    if (mx >= fx && mx < fx + fw && my >= cy2 && my < cy2 + 40) { rfocus = 2; changed = 1; break; }
                    int by = cy + ch - 88, bw = 220, bx1 = cx + 70, bx2 = cx + cw - 70 - bw;
                    if (mx >= bx1 && mx < bx1 + bw && my >= by && my < by + 42) { do_reg = 1; break; }
                    if (mx >= bx2 && mx < bx2 + bw && my >= by && my < by + 42) {
                        mode = 0; rmsg[0] = 0; msg[0] = 0; changed = 1; break;
                    }
                } else {
                    /* custom avatar editor */
                    int cw = 800, ch = 620, cx = W / 2 - cw / 2, cy = H / 2 - ch / 2 - 6;
                    AvLayout L;
                    av_layout(cx + 36, cy + 64, cw - 72, ch - 90, 20, &L);
                    if (mx >= L.save_x && mx < L.save_x + L.save_w && my >= L.save_y && my < L.save_y + L.save_h) {
                        rav = AVATAR_CUSTOM; mode = 1; rmsg[0] = 0; changed = 1; break;
                    }
                    if (mx >= L.cancel_x && mx < L.cancel_x + L.cancel_w && my >= L.cancel_y && my < L.cancel_y + L.cancel_h) {
                        mode = 1; changed = 1; break;
                    }
                    if (mx >= L.clear_x && mx < L.clear_x + L.clear_w && my >= L.clear_y && my < L.clear_y + L.clear_h) {
                        for (int k = 0; k < AVATAR_PIX * AVATAR_PIX; k++) reg_px[k] = 0;
                        changed = 1; break;
                    }
                    int pi = av_hit_pal(&L, mx, my);
                    if (pi >= 0) { rsel_col = pi; changed = 1; break; }
                    int gx, gy;
                    if (av_hit_grid(&L, mx, my, &gx, &gy)) {
                        av_px_cell(reg_px, gx, gy, rsel_col);
                        int lx = gx, ly = gy;
                        ms_click_x = -1;
                        for (;;) {
                            input_poll();
                            int ngx, ngy;
                            if (av_hit_grid(&L, ms_x, ms_y, &ngx, &ngy) && (ngx != lx || ngy != ly)) {
                                av_px_line(reg_px, lx, ly, ngx, ngy, rsel_col);
                                lx = ngx; ly = ngy;
                                mouse_hide();
                                auth_avatar_editor_draw(p, W, H, reg_px, rsel_col, &L);
                                mouse_show();
                            }
                            if (!(ms_btn & 1)) break;
                            __asm__ volatile("pause");
                        }
                        ms_click_x = -1;
                        changed = 1; break;
                    }
                }
            }
            if (kqn) {
                int c = keyq_pop();
                if (mode == 0) {
                    int total = user_n + 1;
                    if (c == K_LEFT) { sel = (sel + total - 1) % total; np = 0; pw[0] = 0; msg[0] = 0; focus = 0; changed = 1; break; }
                    if (c == K_RIGHT) { sel = (sel + 1) % total; np = 0; pw[0] = 0; msg[0] = 0; focus = 0; changed = 1; break; }
                    if (c == K_UP || c == K_DOWN || c == '\t') { sel = (sel + 1) % total; np = 0; pw[0] = 0; msg[0] = 0; focus = 0; changed = 1; break; }
                    if (c == '\n' || c == '\r') { submit = 1; break; }
                    if (c == '\b') { g_utf8_back(pw, &np); msg[0] = 0; changed = 1; break; }
                    if (c >= 32 && c < 256 && c != 127) {
                        if (np < 20) { pw[np++] = (char)c; pw[np] = 0; }
                        msg[0] = 0; focus = 0; changed = 1; break;
                    }
                    continue;
                } else if (mode == 1) {
                    if (c == 27) { mode = 0; rmsg[0] = 0; changed = 1; break; }
                    if (c == '\t' || c == K_DOWN) { rfocus = (rfocus + 1) % 3; rmsg[0] = 0; changed = 1; break; }
                    if (c == K_UP) { rfocus = (rfocus + 2) % 3; rmsg[0] = 0; changed = 1; break; }
                    if (c == '\n' || c == '\r') {
                        if (rfocus < 2) { rfocus++; rmsg[0] = 0; changed = 1; break; }
                        do_reg = 1; break;
                    }
                    if (c == '\b') {
                        if (rfocus == 0) { g_utf8_back(ru, &rnu); }
                        else if (rfocus == 1) { g_utf8_back(rp, &rnp); }
                        else { g_utf8_back(rp2, &rnp2); }
                        rmsg[0] = 0; changed = 1; break;
                    }
                    if (c >= 32 && c < 256 && c != 127) {
                        if (rfocus == 0) { if (rnu < 20) { ru[rnu++] = (char)c; ru[rnu] = 0; } }
                        else if (rfocus == 1) { if (rnp < 20) { rp[rnp++] = (char)c; rp[rnp] = 0; } }
                        else { if (rnp2 < 20) { rp2[rnp2++] = (char)c; rp2[rnp2] = 0; } }
                        rmsg[0] = 0; changed = 1; break;
                    }
                    continue;
                } else {
                    /* custom avatar editor keys */
                    if (c == 27) { mode = 1; changed = 1; break; }
                    if (c == 's' || c == 'S') { rav = AVATAR_CUSTOM; mode = 1; rmsg[0] = 0; changed = 1; break; }
                    if (c == 'c' || c == 'C') {
                        for (int k = 0; k < AVATAR_PIX * AVATAR_PIX; k++) reg_px[k] = 0;
                        changed = 1; break;
                    }
                    if (c >= '0' && c <= '9') { rsel_col = c - '0'; changed = 1; break; }
                    if (c >= 'a' && c <= 'f') { rsel_col = 10 + (c - 'a'); changed = 1; break; }
                    if (c >= 'A' && c <= 'F') { rsel_col = 10 + (c - 'A'); changed = 1; break; }
                    continue;
                }
            }
            __asm__ volatile("pause");
        }
        if (changed) continue;
        if (mode == 0 && submit) {
            pw[np] = 0;
            int is_root = (sel == user_n);
            const char *expect = is_root ? ROOT_PASS : accounts[sel].pass;
            if (is_root || expect[0]) {
                if (strcmp_k(pw, expect) != 0) {
                    str_copy(msg, "密码错误，请重试", sizeof(msg)); msg_ok = 0;
                    np = 0; pw[0] = 0; focus = 0; continue;
                }
            }
            if (is_root) return 0;
            active_user = sel;
            return uid_of_user(sel);
        }
        if (mode == 1 && do_reg) {
            ru[rnu] = 0; rp[rnp] = 0; rp2[rnp2] = 0;
            if (!uname_valid(ru)) str_copy(rmsg, "用户名无效：2-20 位字母/数字/下划线/短横线", sizeof(rmsg));
            else if (accounts_find(ru, -1) >= 0) str_copy(rmsg, "用户名已存在，请换一个", sizeof(rmsg));
            else if (rnp < 1 || rnp > 20) str_copy(rmsg, "密码长度需为 1-20 位", sizeof(rmsg));
            else if (strcmp_k(rp, rp2) != 0) str_copy(rmsg, "两次输入的密码不一致", sizeof(rmsg));
            else if (user_n >= USER_MAX) str_copy(rmsg, "用户数已满（最多 8 个）", sizeof(rmsg));
            else {
                int idx = account_add(ru, rp, rav, reg_px);
                if (idx < 0) str_copy(rmsg, "创建账户失败，请重试", sizeof(rmsg));
                else {
                    sel = idx; np = 0; pw[0] = 0; focus = 0;
                    str_copy(msg, "注册成功！请输入密码登录", sizeof(msg)); msg_ok = 1;
                    mode = 0; rmsg[0] = 0; rnu = rnp = rnp2 = 0; ru[0] = rp[0] = rp2[0] = 0;
                    store_dirty = 1;
                    store_poll();
                    store_sync();
                }
            }
            continue;
        }
    }
}

#endif