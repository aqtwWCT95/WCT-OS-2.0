/* WCT-OS 2.0 classic mini-games app: Snake / 2048 / Minesweeper.
 * Runs as a coroutine window inside wm.h (included after wm.h in desktop.h). */
#ifndef WCT_GAMES_H
#define WCT_GAMES_H

static u32 gm_rand(u32 *st) {
    *st = (*st) * 1664525u + 1013904223u;
    return (*st) >> 8;
}
static u64 gm_ms_after(int ms) {
    u64 hz = desk_tsc_hz ? desk_tsc_hz : 1000000000ULL;
    return desk_rdtsc() + (hz / 1000ULL) * (u64)ms;
}

/* ---------------- Snake ---------------- */
#define SN_W 24
#define SN_H 15
typedef struct {
    int xs[SN_W * SN_H], ys[SN_W * SN_H];
    int len, dir, food_x, food_y, score, state;   /* state: 0 running, 1 dead, 2 paused, 3 win */
    u32 rng;
    u64 next;
} SnakeState;

static void snake_food(SnakeState *s) {
    for (int tries = 0; tries < 400; tries++) {
        int fx = (int)(gm_rand(&s->rng) % SN_W), fy = (int)(gm_rand(&s->rng) % SN_H);
        int hit = 0;
        for (int i = 0; i < s->len; i++) if (s->xs[i] == fx && s->ys[i] == fy) { hit = 1; break; }
        if (!hit) { s->food_x = fx; s->food_y = fy; return; }
    }
    for (int y = 0; y < SN_H; y++) for (int x = 0; x < SN_W; x++) {
        int hit = 0;
        for (int i = 0; i < s->len; i++) if (s->xs[i] == x && s->ys[i] == y) { hit = 1; break; }
        if (!hit) { s->food_x = x; s->food_y = y; return; }
    }
}
static void snake_reset(SnakeState *s, u32 seed) {
    s->len = 3; s->dir = 1; s->score = 0; s->state = 0; s->rng = seed ? seed : 12345u;
    s->xs[0] = 8; s->ys[0] = 7;
    s->xs[1] = 7; s->ys[1] = 7;
    s->xs[2] = 6; s->ys[2] = 7;
    snake_food(s);
    s->next = gm_ms_after(260);
}
static void snake_step(SnakeState *s) {
    if (s->state != 0) return;
    int nx = s->xs[0], ny = s->ys[0];
    if (s->dir == 0) ny--; else if (s->dir == 1) nx++; else if (s->dir == 2) ny++; else nx--;
    if (nx < 0 || nx >= SN_W || ny < 0 || ny >= SN_H) { s->state = 1; return; }
    for (int i = 0; i < s->len - 1; i++) if (s->xs[i] == nx && s->ys[i] == ny) { s->state = 1; return; }
    int eat = (nx == s->food_x && ny == s->food_y);
    if (eat && s->len < SN_W * SN_H) {
        s->xs[s->len] = s->xs[s->len - 1]; s->ys[s->len] = s->ys[s->len - 1];
        s->len++;
    }
    for (int i = s->len - 1; i > 0; i--) { s->xs[i] = s->xs[i - 1]; s->ys[i] = s->ys[i - 1]; }
    s->xs[0] = nx; s->ys[0] = ny;
    if (eat) {
        s->score += 10;
        if (s->len >= SN_W * SN_H) { s->state = 3; return; }
        snake_food(s);
    }
}
static void snake_setdir(SnakeState *s, int nd) {
    if (s->state != 0) return;
    if ((nd == 0 && s->dir == 2) || (nd == 2 && s->dir == 0)) return;
    if ((nd == 1 && s->dir == 3) || (nd == 3 && s->dir == 1)) return;
    s->dir = nd;
}
static void snake_draw(SnakeState *s, const Pal *p, int bx, int by, int ww, int wh) {
    int cell = 24, bw = SN_W * cell, bh = SN_H * cell;
    if (ww < bw + 40) { cell = (ww - 40) / SN_W; if (cell < 10) cell = 10; bw = SN_W * cell; bh = SN_H * cell; }
    int ox = bx + (ww - bw) / 2, oy = by + 22;
    if (oy + bh > by + wh - 26) { int fit = (by + wh - 26 - oy) / SN_H; if (fit >= 10) { cell = fit; bw = SN_W * cell; bh = SN_H * cell; ox = bx + (ww - bw) / 2; } }
    g_text(bx, by, "贪吃蛇", p->accent);
    { char sc[40]; str_copy(sc, "分数 ", sizeof(sc));
      char nb[12]; itoa_k(s->score, nb);
      g_text(bx + 72, by, nb, p->text);
      g_text(bx + 140, by, "方向键/WASD 移动  Space 暂停  R 重开", p->dim); }
    g_round(ox - 2, oy - 2, bw + 4, bh + 4, 8, mixc(p->accent, p->panel, 130));
    g_round(ox, oy, bw, bh, 6, mixc(p->panel, p->w1, 170));
    /* subtle grid */
    for (int x = 0; x <= SN_W; x++) g_fill(ox + x * cell, oy, 1, bh, mixc(p->panel, p->w1, 130));
    for (int y = 0; y <= SN_H; y++) g_fill(ox, oy + y * cell, bw, 1, mixc(p->panel, p->w1, 130));
    /* food */
    g_circle(ox + s->food_x * cell + cell / 2, oy + s->food_y * cell + cell / 2, cell / 2 - 4, g_rgb(244, 63, 94));
    g_circle(ox + s->food_x * cell + cell / 2 - 2, oy + s->food_y * cell + cell / 2 - 2, 2, g_rgb(255, 205, 210));
    /* body */
    for (int i = s->len - 1; i >= 0; i--) {
        u32 col = (i == 0) ? p->accent2 : (i % 2 ? g_rgb(74, 222, 128) : g_rgb(34, 197, 94));
        g_round(ox + s->xs[i] * cell + 2, oy + s->ys[i] * cell + 2, cell - 3, cell - 3, 6, col);
    }
    if (s->state != 0) {
        const char *msg = s->state == 2 ? "已暂停 - 按 Space 继续" : (s->state == 3 ? "满屏通关！按 R 重开" : "游戏结束 - 按 R 重开");
        g_round(ox + bw / 2 - 152, oy + bh / 2 - 22, 304, 44, 12, mixc(p->panel, 0x000000, 170));
        g_text_c(ox + bw / 2, oy + bh / 2 - 8, msg, 0xFFFFFF);
    }
}

/* ---------------- 2048 ---------------- */
typedef struct { int b[16], score, over, won; u32 rng; } Game2048;

static void g2048_spawn(Game2048 *g) {
    int empty[16], n = 0;
    for (int i = 0; i < 16; i++) if (!g->b[i]) empty[n++] = i;
    if (n <= 0) return;
    int idx = empty[gm_rand(&g->rng) % (u32)n];
    g->b[idx] = (gm_rand(&g->rng) % 10 == 0) ? 4 : 2;
}
static void g2048_reset(Game2048 *g, u32 seed) {
    for (int i = 0; i < 16; i++) g->b[i] = 0;
    g->score = 0; g->over = 0; g->won = 0; g->rng = seed ? seed : 2048u;
    g2048_spawn(g); g2048_spawn(g);
}
static int g2048_over(Game2048 *g) {
    for (int i = 0; i < 16; i++) if (!g->b[i]) return 0;
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
        int v = g->b[y * 4 + x];
        if (x < 3 && g->b[y * 4 + x + 1] == v) return 0;
        if (y < 3 && g->b[(y + 1) * 4 + x] == v) return 0;
    }
    return 1;
}
static void g2048_move(Game2048 *g, int dir) {
    if (g->over) return;
    int moved = 0;
    for (int line = 0; line < 4; line++) {
        int t[4], n = 0;
        for (int k = 0; k < 4; k++) {
            int x, y;
            if (dir == 0) { x = k; y = line; }
            else if (dir == 1) { x = 3 - k; y = line; }
            else if (dir == 2) { x = line; y = k; }
            else { x = line; y = 3 - k; }
            int v = g->b[y * 4 + x];
            if (v) t[n++] = v;
        }
        int out[4], m = 0;
        for (int i = 0; i < n; i++) {
            if (i + 1 < n && t[i] == t[i + 1]) {
                int v = t[i] * 2; g->score += v; if (v >= 2048) g->won = 1;
                out[m++] = v; i++;
            } else out[m++] = t[i];
        }
        while (m < 4) out[m++] = 0;
        for (int k = 0; k < 4; k++) {
            int x, y;
            if (dir == 0) { x = k; y = line; }
            else if (dir == 1) { x = 3 - k; y = line; }
            else if (dir == 2) { x = line; y = k; }
            else { x = line; y = 3 - k; }
            if (g->b[y * 4 + x] != out[k]) { g->b[y * 4 + x] = out[k]; moved = 1; }
        }
    }
    if (moved) {
        g2048_spawn(g);
        if (g2048_over(g)) g->over = 1;
    }
}
static u32 g2048_tile(int v) {
    switch (v) {
    case 0: return g_rgb(205, 193, 180);
    case 2: return g_rgb(238, 228, 218);
    case 4: return g_rgb(237, 224, 200);
    case 8: return g_rgb(242, 177, 121);
    case 16: return g_rgb(245, 149, 99);
    case 32: return g_rgb(246, 124, 95);
    case 64: return g_rgb(246, 94, 59);
    case 128: return g_rgb(237, 207, 114);
    case 256: return g_rgb(237, 204, 97);
    case 512: return g_rgb(237, 200, 80);
    case 1024: return g_rgb(237, 197, 63);
    case 2048: return g_rgb(237, 194, 46);
    default: return g_rgb(60, 58, 50);
    }
}
static void g2048_draw(Game2048 *g, const Pal *p, int bx, int by, int ww) {
    g_text(bx, by, "2048", p->accent);
    { char nb[16]; itoa_k(g->score, nb); g_text(bx + 58, by, "分数", p->dim); g_text(bx + 100, by, nb, p->text);
      g_text(bx + 170, by, "方向键/WASD 移动  R 重开", p->dim); }
    int cell = 82, gap = 10, bw = 4 * cell + 3 * gap, bh = bw;
    if (ww < bw + 40) { cell = (ww - 40 - 3 * gap) / 4; if (cell < 36) cell = 36; bw = 4 * cell + 3 * gap; bh = bw; }
    int ox = bx + (ww - bw) / 2, oy = by + 28;
    g_round(ox - 6, oy - 6, bw + 12, bh + 12, 12, mixc(p->panel, p->w1, 200));
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
        int v = g->b[y * 4 + x];
        int tx = ox + x * (cell + gap), ty = oy + y * (cell + gap);
        g_round(tx, ty, cell, cell, 8, g2048_tile(v));
        if (v) {
            char tb[12]; itoa_k(v, tb);
            int tw = g_len(tb) * 8;
            g_text_c(tx + cell / 2, ty + cell / 2 - 8, tb, v <= 4 ? g_rgb(119, 110, 101) : 0xFFFFFF);
            (void)tw;
        }
    }
    if (g->over) {
        g_round(ox + bw / 2 - 150, oy + bh / 2 - 24, 300, 48, 12, mixc(p->panel, 0x000000, 180));
        g_text_c(ox + bw / 2, oy + bh / 2 - 8, "游戏结束 - 按 R 重开", 0xFFFFFF);
    } else if (g->won) {
        g_text_c(ox + bw / 2, oy + bh + 18, "恭喜达成 2048！可以继续挑战更高分", p->accent2);
    }
}

/* ---------------- Minesweeper ---------------- */
#define MW 9
#define MH 9
#define MS_N (MW * MH)
#define MS_MINES 10
typedef struct { unsigned char mine[MS_N], open[MS_N], flag[MS_N]; int started, over, win, flags, opened; u32 rng; } Mines;
static int ms_adj(Mines *m, int x, int y) {
    int c = 0;
    for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
        if (!dx && !dy) continue;
        int nx = x + dx, ny = y + dy;
        if (nx >= 0 && nx < MW && ny >= 0 && ny < MH && m->mine[ny * MW + nx]) c++;
    }
    return c;
}
static void ms_reset(Mines *m, u32 seed) {
    for (int i = 0; i < MS_N; i++) { m->mine[i] = 0; m->open[i] = 0; m->flag[i] = 0; }
    m->started = 0; m->over = 0; m->win = 0; m->flags = 0; m->opened = 0;
    m->rng = seed ? seed : 999u;
}
static void ms_place(Mines *m, int safe) {
    int placed = 0;
    while (placed < MS_MINES) {
        int i = (int)(gm_rand(&m->rng) % MS_N);
        if (i == safe || m->mine[i]) continue;
        m->mine[i] = 1; placed++;
    }
    m->started = 1;
}
static void ms_flood(Mines *m, int start) {
    int st[MS_N], top = 0;
    st[top++] = start;
    while (top > 0) {
        int i = st[--top];
        if (m->open[i] || m->flag[i] || m->mine[i]) continue;
        m->open[i] = 1; m->opened++;
        int x = i % MW, y = i / MW;
        if (ms_adj(m, x, y) == 0) {
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                int nx = x + dx, ny = y + dy;
                if (nx < 0 || nx >= MW || ny < 0 || ny >= MH) continue;
                int j = ny * MW + nx;
                if (!m->open[j] && !m->flag[j] && !m->mine[j]) st[top++] = j;
            }
        }
    }
}
static void ms_reveal(Mines *m, int x, int y) {
    if (m->over || m->win) return;
    int i = y * MW + x;
    if (m->open[i] || m->flag[i]) return;
    if (!m->started) ms_place(m, i);
    if (m->mine[i]) { m->over = 1; m->open[i] = 1; return; }
    ms_flood(m, i);
    if (m->opened >= MS_N - MS_MINES) m->win = 1;
}
static void ms_flag(Mines *m, int x, int y) {
    if (m->over || m->win) return;
    int i = y * MW + x;
    if (m->open[i]) return;
    if (m->flag[i]) { m->flag[i] = 0; m->flags--; }
    else { m->flag[i] = 1; m->flags++; }
}
static u32 ms_num_col(int n) {
    switch (n) {
    case 1: return g_rgb(37, 99, 235);
    case 2: return g_rgb(22, 163, 74);
    case 3: return g_rgb(220, 38, 38);
    case 4: return g_rgb(79, 70, 229);
    case 5: return g_rgb(153, 27, 27);
    case 6: return g_rgb(8, 145, 178);
    case 7: return g_rgb(31, 41, 55);
    default: return g_rgb(107, 114, 128);
    }
}
static void ms_draw(Mines *m, const Pal *p, int bx, int by, int ww) {
    g_text(bx, by, "扫雷", p->accent);
    { char nb[16]; itoa_k(MS_MINES - m->flags, nb);
      g_text(bx + 58, by, "剩余雷", p->dim); g_text(bx + 122, by, nb, p->text);
      g_text(bx + 176, by, "左键翻开  右键插旗  R 重开", p->dim); }
    int cell = 40, bw = MW * cell, bh = MH * cell;
    if (ww < bw + 40) { cell = (ww - 40) / MW; if (cell < 22) cell = 22; bw = MW * cell; bh = MH * cell; }
    int ox = bx + (ww - bw) / 2, oy = by + 28;
    g_round(ox - 4, oy - 4, bw + 8, bh + 8, 8, mixc(p->accent, p->panel, 130));
    for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) {
        int i = y * MW + x;
        int cx = ox + x * cell, cy = oy + y * cell;
        int opened = m->open[i] || (m->over && m->mine[i]);
        u32 base = opened ? mixc(p->panel, p->w1, 210) : mixc(p->accent, p->panel, 105);
        if (m->over && m->mine[i] && !m->open[i]) base = g_rgb(244, 63, 94);
        g_round(cx + 2, cy + 2, cell - 4, cell - 4, 5, base);
        if (!opened) {
            g_fill(cx + 4, cy + 4, cell - 8, 2, mixc(base, 0xFFFFFF, 55));
        } else if (m->mine[i]) {
            g_circle(cx + cell / 2, cy + cell / 2, cell / 3 - 3, g_rgb(17, 24, 39));
            g_circle(cx + cell / 2 - 3, cy + cell / 2 - 3, 3, g_rgb(248, 250, 252));
        } else {
            int n = ms_adj(m, x, y);
            if (n > 0) { char tb[4]; tb[0] = (char)('0' + n); tb[1] = 0; g_text_c(cx + cell / 2, cy + cell / 2 - 8, tb, ms_num_col(n)); }
        }
        if (m->flag[i] && !m->open[i]) {
            int fx = cx + cell / 2, fy = cy + cell / 2;
            g_fill(fx - 2, fy - 8, 2, 17, g_rgb(31, 41, 55));
            g_round(fx - 9, fy - 10, 14, 10, 3, g_rgb(239, 68, 68));
            g_fill(fx - 8, fy + 7, 17, 3, g_rgb(31, 41, 55));
        }
    }
    if (m->over) {
        g_round(ox + bw / 2 - 150, oy + bh / 2 - 22, 300, 44, 12, mixc(p->panel, 0x000000, 180));
        g_text_c(ox + bw / 2, oy + bh / 2 - 8, "踩雷了！按 R 重开", 0xFFFFFF);
    } else if (m->win) {
        g_round(ox + bw / 2 - 150, oy + bh / 2 - 22, 300, 44, 12, mixc(p->panel, 0x000000, 180));
        g_text_c(ox + bw / 2, oy + bh / 2 - 8, "扫雷成功！按 R 重开", 0xFFFFFF);
    }
}

static void app_games(void) {
    SnakeState snake;
    Game2048 g;
    Mines ms;
    u32 seed = (u32)(desk_rdtsc() ^ (desk_rdtsc() >> 17) ^ 0xA5A55A3Cu);
    snake_reset(&snake, seed);
    g2048_reset(&g, seed ^ 0x9E3779B9u);
    ms_reset(&ms, seed ^ 0x51ED270Bu);
    int tab = 0, done = 0;
    if (!wm_active) { win_x = 128; win_y = 64; win_w = 760; win_h = 600; }
    int tp = proc_app_start("games", "经典小游戏 (贪吃蛇/2048/扫雷)", 96);
    while (!done) {
        const Pal *p = pal();
        int wx = win_x, wy = win_y, ww = win_w, wh = win_h, bx, by;
        char title[64];
        app_title_cat(title, 64, "游戏 - ", tab == 0 ? "贪吃蛇" : (tab == 1 ? "2048" : "扫雷"));
        mouse_hide();
        ui_window(wx, wy, ww, wh, title, &bx, &by);
        int tab_w = 132, tab_h = 36, tab_gap = 10;
        for (int i = 0; i < 3; i++) {
            int tx = bx + i * (tab_w + tab_gap), ty = by;
            u32 col = (i == tab) ? p->accent : mixc(p->accent, p->panel, 130);
            g_round(tx, ty, tab_w, tab_h, 9, col);
            g_text_c(tx + tab_w / 2, ty + 10, i == 0 ? "贪吃蛇" : (i == 1 ? "2048" : "扫雷"), (i == tab) ? 0xFFFFFF : p->text);
        }
        int gx = bx, gy = by + tab_h + 16, gw = ww - 56, gh = wh - 62 - tab_h - 16 - 8;
        if (tab == 0) snake_draw(&snake, p, gx, gy, gw, gh);
        else if (tab == 1) g2048_draw(&g, p, gx, gy, gw);
        else ms_draw(&ms, p, gx, gy, gw);
        ui_hint(bx, wy + wh - 28, "1/2/3 或点击标签切换游戏  Esc 关闭  R 重开");
        mouse_show();

        int ev = ui_get_event();
        if (ev == EV_DRAG || ev == EV_RESIZE) continue;
        if (ev == EV_CLICK) {
            int mx = ui_click_x, my = ui_click_y, btn = ms_click_btn;
            if (ui_close_hit(mx, my)) { done = 1; continue; }
            if (my >= by && my < by + tab_h) {
                for (int i = 0; i < 3; i++) {
                    int tx = bx + i * (tab_w + tab_gap);
                    if (mx >= tx && mx < tx + tab_w) { tab = i; break; }
                }
                continue;
            }
            if (tab == 2) {
                int cell = 40;
                if (gw < MW * cell + 40) { cell = (gw - 40) / MW; }
                int bw = MW * cell, ox = gx + (gw - bw) / 2, oy = gy + 28;
                int cx = (mx - ox) / cell, cy = (my - oy) / cell;
                if (mx >= ox && my >= oy && cx >= 0 && cx < MW && cy >= 0 && cy < MH) {
                    if (btn & 2) ms_flag(&ms, cx, cy);
                    else ms_reveal(&ms, cx, cy);
                }
            }
            continue;
        }
        if (ev == EV_TICK) {
            if (tab == 0 && snake.state == 0) {
                u64 now = desk_rdtsc();
                if (now >= snake.next) {
                    snake_step(&snake);
                    snake.next = gm_ms_after(145);
                }
            }
            continue;
        }
        if (ev == 27) { done = 1; continue; }
        if (ev == '1') { tab = 0; continue; }
        if (ev == '2') { tab = 1; continue; }
        if (ev == '3') { tab = 2; continue; }
        if (ev == 'r' || ev == 'R') {
            if (tab == 0) snake_reset(&snake, (u32)desk_rdtsc());
            else if (tab == 1) g2048_reset(&g, (u32)desk_rdtsc());
            else ms_reset(&ms, (u32)desk_rdtsc());
            continue;
        }
        if (tab == 0) {
            if (ev == K_UP || ev == 'w' || ev == 'W') snake_setdir(&snake, 0);
            else if (ev == K_RIGHT || ev == 'd' || ev == 'D') snake_setdir(&snake, 1);
            else if (ev == K_DOWN || ev == 's' || ev == 'S') snake_setdir(&snake, 2);
            else if (ev == K_LEFT || ev == 'a' || ev == 'A') snake_setdir(&snake, 3);
            else if (ev == ' ') {
                if (snake.state == 0) snake.state = 2;
                else if (snake.state == 2) { snake.state = 0; snake.next = gm_ms_after(160); }
            }
        } else if (tab == 1) {
            if (ev == K_UP || ev == 'w' || ev == 'W') g2048_move(&g, 2);
            else if (ev == K_DOWN || ev == 's' || ev == 'S') g2048_move(&g, 3);
            else if (ev == K_LEFT || ev == 'a' || ev == 'A') g2048_move(&g, 0);
            else if (ev == K_RIGHT || ev == 'd' || ev == 'D') g2048_move(&g, 1);
        }
    }
    proc_app_end(tp);
    ui_close_reset();
    ui_drag_reset();
}

#endif