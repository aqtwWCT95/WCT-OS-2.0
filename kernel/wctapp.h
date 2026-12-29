/* WCT App Runtime v1: executes self-designed .wctapp applications inside a WM window.
 * .wctapp = WCTAPP 1 manifest (key=value lines, ---, script body).
 * Script language: WCT App Script v1 - line based, declarative drawing + small integer VM:
 *   clear <color> | text x y "s" [color] | heading x y "s" [color] [scale]
 *   rect x y w h <color> [radius] | line x1 y1 x2 y2 <color> [thick] | circle x y r <color>
 *   bar x y w h val max [color] | button x y w h "label" target [color]
 *   var = expr | var += expr | if expr op expr goto label | goto label | wait | exit
 * Text supports {var}, {time}, {date}, {user}, {app}, {id}, {version}.
 * Expressions: integers, variables, + - * / % ( ), builtins width height key clickx clicky
 *              sec min hour day month year uptime. */
#ifndef WCT_WCTAPP_H
#define WCT_WCTAPP_H

#include "wctmeta.h"

#define WCP_VARS 24
#define WCP_BTNS 16
#define WCP_LABELS 32

typedef struct {
    char name[20];
    int pos;
} WcpLabel;

typedef struct {
    int x, y, w, h;
    char target[24];
} WcpBtn;

typedef struct {
    const char *data;
    int len;
    WctMeta meta;
    char var_name[WCP_VARS][16];
    int var_val[WCP_VARS];
    int var_n;
    int pc, frame_pc;
    int exit, key;
    int clickx, clicky;
    int clicked;
    u32 rng;
    int hour, minute, second, year, month, day;
    WcpBtn btns[WCP_BTNS];
    int btn_n;
    WcpLabel labels[WCP_LABELS];
    int label_n;
    int vx, vy, vw, vh;
} WcpState;

static u32 wcp_color(WcpState *st, const char *s, u32 def) {
    (void)st;
    const Pal *p = pal();
    if (!s || !s[0]) return def;
    if (!strcmp_k(s, "accent")) return p->accent;
    if (!strcmp_k(s, "accent2")) return p->accent2;
    if (!strcmp_k(s, "panel")) return p->panel;
    if (!strcmp_k(s, "text")) return p->text;
    if (!strcmp_k(s, "dim")) return p->dim;
    if (!strcmp_k(s, "ok")) return p->ok;
    if (!strcmp_k(s, "warn")) return p->warn;
    if (!strcmp_k(s, "white")) return 0xF8FAFC;
    if (!strcmp_k(s, "black")) return 0x0A0E14;
    if (!strcmp_k(s, "red")) return 0xF87171;
    if (!strcmp_k(s, "green")) return 0x34D399;
    if (!strcmp_k(s, "blue")) return 0x60A5FA;
    if (!strcmp_k(s, "cyan")) return 0x22D3EE;
    if (!strcmp_k(s, "violet")) return 0xA78BFA;
    if (!strcmp_k(s, "amber")) return 0xFBBF24;
    if (!strcmp_k(s, "pink")) return 0xF472B6;
    if (!strcmp_k(s, "slate")) return 0x64748B;
    u32 v = wct_parse_hex6(s);
    return v == 0xFFFFFFFFu ? def : v;
}

static void wcp_set_time(WcpState *st) {
    cmos_now(&st->year, &st->month, &st->day, &st->hour, &st->minute, &st->second);
}

static int wcp_rand(WcpState *st) {
    u32 x = st->rng ? st->rng : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    st->rng = x ? x : 1;
    return (int)(x & 0x7FFF);
}

static int wcp_get_var(WcpState *st, const char *name) {
    if (!strcmp_k(name, "key")) return st->key;
    if (!strcmp_k(name, "rand")) return wcp_rand(st);
    if (!strcmp_k(name, "clicked")) return st->clicked;
    if (!strcmp_k(name, "clickx")) return st->clickx;
    if (!strcmp_k(name, "clicky")) return st->clicky;
    if (!strcmp_k(name, "width")) return st->vw;
    if (!strcmp_k(name, "height")) return st->vh;
    if (!strcmp_k(name, "sec")) return st->second;
    if (!strcmp_k(name, "min")) return st->minute;
    if (!strcmp_k(name, "hour")) return st->hour;
    if (!strcmp_k(name, "day")) return st->day;
    if (!strcmp_k(name, "month")) return st->month;
    if (!strcmp_k(name, "year")) return st->year;
    if (!strcmp_k(name, "uptime")) return (int)uptime_sec();
    for (int i = 0; i < st->var_n; i++)
        if (!strcmp_k(st->var_name[i], name)) return st->var_val[i];
    return 0;
}

static void wcp_set_var(WcpState *st, const char *name, int val) {
    for (int i = 0; i < st->var_n; i++)
        if (!strcmp_k(st->var_name[i], name)) { st->var_val[i] = val; return; }
    if (st->var_n >= WCP_VARS) return;
    str_copy(st->var_name[st->var_n], name, 16);
    st->var_val[st->var_n] = val;
    st->var_n++;
}

static void wcp_skip_sp(const char **pp) { while (**pp == ' ' || **pp == '\t') (*pp)++; }

static int wcp_expr_add(const char **pp, WcpState *st);

static int wcp_expr_factor(const char **pp, WcpState *st) {
    wcp_skip_sp(pp);
    char c = **pp;
    if (c == '(') {
        (*pp)++;
        int v = wcp_expr_add(pp, st);
        wcp_skip_sp(pp);
        if (**pp == ')') (*pp)++;
        return v;
    }
    if (c == '-') { (*pp)++; return -wcp_expr_factor(pp, st); }
    if (c == '+') { (*pp)++; return wcp_expr_factor(pp, st); }
    if (c >= '0' && c <= '9') {
        int v = 0;
        while (**pp >= '0' && **pp <= '9') { v = v * 10 + (**pp - '0'); (*pp)++; }
        return v;
    }
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_') {
        char nm[16]; int n = 0;
        while ((**pp >= 'a' && **pp <= 'z') || (**pp >= 'A' && **pp <= 'Z') ||
               (**pp >= '0' && **pp <= '9') || **pp == '_') {
            if (n < 15) nm[n++] = **pp;
            (*pp)++;
        }
        nm[n] = 0;
        return wcp_get_var(st, nm);
    }
    return 0;
}

static int wcp_expr_mul(const char **pp, WcpState *st) {
    int v = wcp_expr_factor(pp, st);
    for (;;) {
        wcp_skip_sp(pp);
        char c = **pp;
        if (c != '*' && c != '/' && c != '%') break;
        (*pp)++;
        int r = wcp_expr_factor(pp, st);
        if (c == '*') v *= r;
        else if (c == '/') v = r ? v / r : 0;
        else v = r ? v % r : 0;
    }
    return v;
}

static int wcp_expr_add(const char **pp, WcpState *st) {
    int v = wcp_expr_mul(pp, st);
    for (;;) {
        wcp_skip_sp(pp);
        char c = **pp;
        if (c != '+' && c != '-') break;
        (*pp)++;
        int r = wcp_expr_mul(pp, st);
        v = (c == '+') ? v + r : v - r;
    }
    return v;
}

static int wcp_expr(const char **pp, WcpState *st) {
    wcp_skip_sp(pp);
    return wcp_expr_add(pp, st);
}

static int wcp_word(const char **pp, char *out, int cap) {
    wcp_skip_sp(pp);
    if (!**pp) { out[0] = 0; return 0; }
    int n = 0;
    while (**pp && **pp != ' ' && **pp != '\t' && **pp != '\r' && **pp != '\n') {
        if (n < cap - 1) out[n++] = **pp;
        (*pp)++;
    }
    out[n] = 0;
    return 1;
}

static int wcp_qstring(const char **pp, char *out, int cap) {
    wcp_skip_sp(pp);
    if (**pp != '"') { out[0] = 0; return 0; }
    (*pp)++;
    int n = 0;
    while (**pp && **pp != '"') {
        char c = **pp;
        if (c == '\\' && (*pp)[1]) { (*pp)++; c = **pp; }
        if (n < cap - 1) out[n++] = c;
        (*pp)++;
    }
    if (**pp == '"') (*pp)++;
    out[n] = 0;
    return 1;
}

static void wcp_append(char *out, int *n, int cap, const char *s) {
    while (*s && *n < cap - 1) out[(*n)++] = *s++;
    out[*n] = 0;
}

static void wcp_append_int(char *out, int *n, int cap, int v, int pad, int width) {
    char tmp[16]; int tn = 0;
    int neg = v < 0;
    unsigned uv = neg ? (unsigned)(-v) : (unsigned)v;
    if (uv == 0) tmp[tn++] = '0';
    while (uv && tn < 14) { tmp[tn++] = (char)('0' + uv % 10); uv /= 10; }
    while (tn < width && tn < 14) tmp[tn++] = pad ? '0' : ' ';
    if (neg && *n < cap - 1) out[(*n)++] = '-';
    while (tn > 0 && *n < cap - 1) out[(*n)++] = tmp[--tn];
    out[*n] = 0;
}

static void wcp_expand(WcpState *st, const char *src, char *out, int cap) {
    int n = 0; out[0] = 0;
    for (int i = 0; src[i] && n < cap - 1; ) {
        if (src[i] != '{') { out[n++] = src[i++]; continue; }
        int j = i + 1;
        while (src[j] && src[j] != '}' && j - i < 20) j++;
        if (src[j] != '}') { out[n++] = src[i++]; continue; }
        char nm[24]; int nl = 0;
        for (int k = i + 1; k < j && nl < 23; k++) nm[nl++] = src[k];
        nm[nl] = 0;
        if (!strcmp_k(nm, "time")) {
            wcp_append_int(out, &n, cap, st->hour, 1, 2); wcp_append(out, &n, cap, ":");
            wcp_append_int(out, &n, cap, st->minute, 1, 2); wcp_append(out, &n, cap, ":");
            wcp_append_int(out, &n, cap, st->second, 1, 2);
        } else if (!strcmp_k(nm, "date")) {
            wcp_append_int(out, &n, cap, st->year, 1, 4); wcp_append(out, &n, cap, "-");
            wcp_append_int(out, &n, cap, st->month, 1, 2); wcp_append(out, &n, cap, "-");
            wcp_append_int(out, &n, cap, st->day, 1, 2);
        } else if (!strcmp_k(nm, "user")) {
            wcp_append(out, &n, cap, uname_of(cur_uid));
        } else if (!strcmp_k(nm, "app")) {
            wcp_append(out, &n, cap, st->meta.name);
        } else if (!strcmp_k(nm, "id")) {
            wcp_append(out, &n, cap, st->meta.id);
        } else if (!strcmp_k(nm, "version")) {
            wcp_append(out, &n, cap, st->meta.version);
        } else if (!strcmp_k(nm, "key")) {
            if (st->key >= 32 && st->key < 127) { char c = (char)st->key; char b[2] = { c, 0 }; wcp_append(out, &n, cap, b); }
        } else {
            int found = 0, val = 0;
            for (int q = 0; q < st->var_n; q++)
                if (!strcmp_k(st->var_name[q], nm)) { val = st->var_val[q]; found = 1; break; }
            if (!found) {
                if (!strcmp_k(nm, "rand")) { val = wcp_rand(st); found = 1; }
                else if (!strcmp_k(nm, "clicked")) { val = st->clicked; found = 1; }
                else if (!strcmp_k(nm, "uptime")) { val = (int)uptime_sec(); found = 1; }
                else if (!strcmp_k(nm, "sec")) { val = st->second; found = 1; }
                else if (!strcmp_k(nm, "min")) { val = st->minute; found = 1; }
                else if (!strcmp_k(nm, "hour")) { val = st->hour; found = 1; }
                else if (!strcmp_k(nm, "day")) { val = st->day; found = 1; }
                else if (!strcmp_k(nm, "month")) { val = st->month; found = 1; }
                else if (!strcmp_k(nm, "year")) { val = st->year; found = 1; }
                else if (!strcmp_k(nm, "width")) { val = st->vw; found = 1; }
                else if (!strcmp_k(nm, "height")) { val = st->vh; found = 1; }
                else if (!strcmp_k(nm, "clickx")) { val = st->clickx; found = 1; }
                else if (!strcmp_k(nm, "clicky")) { val = st->clicky; found = 1; }
            }
            if (found) wcp_append_int(out, &n, cap, val, 0, 0);
        }
        i = j + 1;
    }
    out[n] = 0;
}

static int wcp_label_pos(WcpState *st, const char *name) {
    for (int i = 0; i < st->label_n; i++)
        if (!strcmp_k(st->labels[i].name, name)) return st->labels[i].pos;
    return -1;
}

static void wcp_scan_labels(WcpState *st) {
    int pos = st->meta.body_off;
    while (pos < st->len) {
        int st0 = pos;
        while (pos < st->len && st->data[pos] != '\n') pos++;
        int en = pos;
        if (en > st0 && st->data[en - 1] == '\r') en--;
        if (pos < st->len && st->data[pos] == '\n') pos++;
        int i = st0;
        while (i < en && (st->data[i] == ' ' || st->data[i] == '\t')) i++;
        int ns = i;
        while (i < en && ((st->data[i] >= 'a' && st->data[i] <= 'z') || (st->data[i] >= 'A' && st->data[i] <= 'Z') ||
                          (st->data[i] >= '0' && st->data[i] <= '9') || st->data[i] == '_')) i++;
        if (i > ns && i < en && st->data[i] == ':') {
            int nl = i - ns;
            if (nl >= 24) nl = 23;
            if (st->label_n < WCP_LABELS) {
                int q = 0;
                for (int k = 0; k < nl; k++) st->labels[st->label_n].name[q++] = st->data[ns + k];
                st->labels[st->label_n].name[q] = 0;
                st->labels[st->label_n].pos = pos;
                st->label_n++;
            }
        }
    }
}

static int wcp_is_ident(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

/* execute one line. returns 1 if 'wait' hit, sets st->exit on exit. */
static int wcp_exec_line(WcpState *st, char *line) {
    const char *p = line;
    wcp_skip_sp(&p);
    if (!*p || *p == '#') return 0;
    if (p[0] == '/' && p[1] == '/') return 0;
    char cmd[24];
    if (!wcp_word(&p, cmd, sizeof(cmd))) return 0;
    /* label: no-op */
    {
        int l = strlen_k(cmd);
        if (l > 0 && cmd[l - 1] == ':') return 0;
    }
    if (!strcmp_k(cmd, "wait")) return 1;
    if (!strcmp_k(cmd, "exit") || !strcmp_k(cmd, "quit")) { st->exit = 1; return 0; }
    if (!strcmp_k(cmd, "clear")) {
        char cs[24]; wcp_word(&p, cs, sizeof(cs));
        u32 c = wcp_color(st, cs, wcp_color(st, st->meta.bg, 0x0B1220));
        g_fill(st->vx, st->vy, st->vw, st->vh, c);
        return 0;
    }
    if (!strcmp_k(cmd, "text") || !strcmp_k(cmd, "big") || !strcmp_k(cmd, "heading")) {
        int x = wcp_expr(&p, st);
        int y = wcp_expr(&p, st);
        char raw[220], txt[320], cs[24];
        wcp_qstring(&p, raw, sizeof(raw));
        wcp_word(&p, cs, sizeof(cs));
        int scale = 2;
        if (!strcmp_k(cmd, "heading")) {
            const char *q = p; wcp_skip_sp(&q);
            if (*q >= '0' && *q <= '9') scale = wcp_expr(&p, st);
            if (scale < 1) scale = 1; if (scale > 4) scale = 4;
        } else if (!strcmp_k(cmd, "big")) scale = 2;
        wcp_expand(st, raw, txt, sizeof(txt));
        u32 col = wcp_color(st, cs, pal()->text);
        if (!strcmp_k(cmd, "text")) g_text(st->vx + x, st->vy + y, txt, col);
        else g_text_big(st->vx + x, st->vy + y, txt, col, scale);
        return 0;
    }
    if (!strcmp_k(cmd, "rect") || !strcmp_k(cmd, "fill")) {
        int x = wcp_expr(&p, st), y = wcp_expr(&p, st), w = wcp_expr(&p, st), h = wcp_expr(&p, st);
        char cs[24]; wcp_word(&p, cs, sizeof(cs));
        u32 col = wcp_color(st, cs, pal()->panel);
        const char *q = p; wcp_skip_sp(&q);
        int rad = (*q >= '0' && *q <= '9') ? wcp_expr(&p, st) : 0;
        if (rad > 0) g_round(st->vx + x, st->vy + y, w, h, rad, col);
        else g_fill(st->vx + x, st->vy + y, w, h, col);
        return 0;
    }
    if (!strcmp_k(cmd, "circle")) {
        int x = wcp_expr(&p, st), y = wcp_expr(&p, st), r = wcp_expr(&p, st);
        char cs[24]; wcp_word(&p, cs, sizeof(cs));
        g_circle(st->vx + x, st->vy + y, r, wcp_color(st, cs, pal()->accent));
        return 0;
    }
    if (!strcmp_k(cmd, "line")) {
        int x1 = wcp_expr(&p, st), y1 = wcp_expr(&p, st), x2 = wcp_expr(&p, st), y2 = wcp_expr(&p, st);
        char cs[24]; wcp_word(&p, cs, sizeof(cs));
        const char *q = p; wcp_skip_sp(&q);
        int th = (*q >= '0' && *q <= '9') ? wcp_expr(&p, st) : 2;
        g_line(st->vx + x1, st->vy + y1, st->vx + x2, st->vy + y2, wcp_color(st, cs, pal()->text), th);
        return 0;
    }
    if (!strcmp_k(cmd, "bar")) {
        int x = wcp_expr(&p, st), y = wcp_expr(&p, st), w = wcp_expr(&p, st), h = wcp_expr(&p, st);
        int val = wcp_expr(&p, st), mx = wcp_expr(&p, st);
        char cs[24]; wcp_word(&p, cs, sizeof(cs));
        u32 col = wcp_color(st, cs, pal()->accent);
        g_round(st->vx + x, st->vy + y, w, h, h / 2 > 0 ? h / 2 : 1, 0x1E293B);
        if (mx > 0 && val > 0) {
            int fw = w * val / mx;
            if (fw > w) fw = w;
            if (fw < 4) fw = 4;
            g_round(st->vx + x, st->vy + y, fw, h, h / 2 > 0 ? h / 2 : 1, col);
        }
        return 0;
    }
    if (!strcmp_k(cmd, "button")) {
        int x = wcp_expr(&p, st), y = wcp_expr(&p, st), w = wcp_expr(&p, st), h = wcp_expr(&p, st);
        char raw[96], label[160], target[24], cs[24];
        wcp_qstring(&p, raw, sizeof(raw));
        wcp_word(&p, target, sizeof(target));
        wcp_word(&p, cs, sizeof(cs));
        wcp_expand(st, raw, label, sizeof(label));
        u32 col = wcp_color(st, cs, pal()->accent);
        g_round(st->vx + x, st->vy + y, w, h, 10, col);
        g_text_c(st->vx + x + w / 2, st->vy + y + (h - 16) / 2, label, 0xFFFFFF);
        if (st->btn_n < WCP_BTNS) {
            WcpBtn *b = &st->btns[st->btn_n++];
            b->x = st->vx + x; b->y = st->vy + y; b->w = w; b->h = h;
            str_copy(b->target, target, sizeof(b->target));
        }
        return 0;
    }
    if (!strcmp_k(cmd, "goto")) {
        char lab[24]; wcp_word(&p, lab, sizeof(lab));
        int q = wcp_label_pos(st, lab);
        if (q >= 0) st->pc = q;
        return 0;
    }
    if (!strcmp_k(cmd, "if")) {
        int a = wcp_expr(&p, st);
        wcp_skip_sp(&p);
        int op = 0;
        if (p[0] == '=' && p[1] == '=') { op = 1; p += 2; }
        else if (p[0] == '!' && p[1] == '=') { op = 2; p += 2; }
        else if (p[0] == '<' && p[1] == '=') { op = 3; p += 2; }
        else if (p[0] == '>' && p[1] == '=') { op = 4; p += 2; }
        else if (p[0] == '<') { op = 5; p++; }
        else if (p[0] == '>') { op = 6; p++; }
        int b = wcp_expr(&p, st);
        char kw[16], lab[24];
        wcp_word(&p, kw, sizeof(kw));
        wcp_word(&p, lab, sizeof(lab));
        int ok = 0;
        if (op == 1) ok = a == b;
        else if (op == 2) ok = a != b;
        else if (op == 3) ok = a <= b;
        else if (op == 4) ok = a >= b;
        else if (op == 5) ok = a < b;
        else if (op == 6) ok = a > b;
        if (ok && !strcmp_k(kw, "goto")) {
            int q = wcp_label_pos(st, lab);
            if (q >= 0) st->pc = q;
        }
        return 0;
    }
    /* assignment: name = / += / -= / *= / /= expr */
    const char *q = p;
    wcp_skip_sp(&q);
    int op = 0;
    if (q[0] == '=') { op = 1; q++; }
    else if (q[0] == '+' && q[1] == '=') { op = 2; q += 2; }
    else if (q[0] == '-' && q[1] == '=') { op = 3; q += 2; }
    else if (q[0] == '*' && q[1] == '=') { op = 4; q += 2; }
    else if (q[0] == '/' && q[1] == '=') { op = 5; q += 2; }
    if (op) {
        p = q;
        int v = wcp_expr(&p, st);
        int cur = wcp_get_var(st, cmd);
        if (op == 1) cur = v;
        else if (op == 2) cur += v;
        else if (op == 3) cur -= v;
        else if (op == 4) cur *= v;
        else if (op == 5) cur = v ? cur / v : 0;
        wcp_set_var(st, cmd, cur);
        return 0;
    }
    /* unknown opcode: ignore */
    return 0;
}

/* run until wait/exit/end. returns 1 if wait encountered. */
static int wcp_run_frame(WcpState *st) {
    for (int guard = 0; guard < 3000 && !st->exit; guard++) {
        if (st->pc < st->meta.body_off || st->pc >= st->len) { st->exit = 1; return 0; }
        int pos = st->pc;
        int st0 = pos;
        while (pos < st->len && st->data[pos] != '\n') pos++;
        int en = pos;
        if (en > st0 && st->data[en - 1] == '\r') en--;
        if (pos < st->len && st->data[pos] == '\n') pos++;
        st->pc = pos;
        char line[240];
        int n = en - st0, o = 0;
        while (n > 0 && (st->data[st0] == ' ' || st->data[st0] == '\t')) { st0++; n--; }
        while (o < n && o < (int)sizeof(line) - 1) { line[o] = st->data[st0 + o]; o++; }
        line[o] = 0;
        if (wcp_exec_line(st, line)) return 1;
    }
    return 0;
}

static void app_wctapp(int ridx) {
    if (ridx < 0 || ridx >= ramfs_n || ramfs[ridx].is_dir) return;
    int len = ramfs[ridx].size;
    if (len <= 0 || len >= RAMFS_SIZE) return;
    WcpState st;
    k_memset(&st, 0, sizeof(st));
    st.data = ramfs[ridx].data;
    st.len = len;
    if (wct_parse_meta(st.data, st.len, &st.meta) != 0) return;
    st.pc = st.meta.body_off;
    wcp_set_time(&st);
    st.rng = ((u32)st.hour * 3600u + (u32)st.minute * 60u + (u32)st.second) ^
             ((u32)uptime_sec() * 2654435761u) ^ 0x9E3779B9u;
    if (!st.rng) st.rng = 1;
    wcp_scan_labels(&st);
    if (!wm_active) { win_x = 160; win_y = 90; win_w = 780; win_h = 570; }
    int tp = proc_app_start("wctapp", st.meta.name, 72);
    u32 bg = wcp_color(&st, st.meta.bg, 0x0B1220);
    int done = 0;
    while (!done) {
        int wx = win_x, wy = win_y, ww = win_w, wh = win_h, bx, by;
        mouse_hide();
        ui_window(wx, wy, ww, wh, st.meta.name, &bx, &by);
        int vx = bx - 4, vy = by;
        int vw = ww - 48, vh = wh - 74;
        if (vw < 60) vw = 60;
        if (vh < 60) vh = 60;
        g_round(vx - 4, vy - 4, vw + 8, vh + 8, 10, bg);
        st.vx = vx; st.vy = vy; st.vw = vw; st.vh = vh;
        wcp_set_time(&st);
        ui_hint(bx, wy + wh - 27, "WCT App Runtime v1  ·  .wctapp  ·  Esc 退出");
        st.btn_n = 0;
        int frame_pc = st.pc;
        st.frame_pc = frame_pc;
        int waited = wcp_run_frame(&st);
        if (st.exit) break;
        (void)waited;
        mouse_show();
        st.clicked = 0;
        int ev = ui_get_event();
        if (ev == EV_DRAG || ev == EV_RESIZE) { st.pc = frame_pc; continue; }
        if (ev == EV_CLICK) {
            st.clicked = 1;
            int mx = ui_click_x, my = ui_click_y;
            if (ui_close_hit(mx, my)) break;
            st.clickx = mx - vx; st.clicky = my - vy;
            st.key = 0;
            int hit = -1;
            for (int i = st.btn_n - 1; i >= 0; i--) {
                WcpBtn *b = &st.btns[i];
                if (mx >= b->x && mx <= b->x + b->w && my >= b->y && my <= b->y + b->h) { hit = i; break; }
            }
            if (hit >= 0) {
                int q = wcp_label_pos(&st, st.btns[hit].target);
                st.pc = q >= 0 ? q : frame_pc;
            }
        } else if (ev == EV_TICK) {
            st.key = 0;
        } else {
            if (ev == 27) break;
            st.key = ev;
        }
        if (st.pc < st.meta.body_off || st.pc >= st.len) break;
    }
    proc_app_end(tp);
    ui_close_reset();
    ui_drag_reset();
}

#endif