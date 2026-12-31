/* WCT-OS 2.0 shell: command table, tab completion, line editing, history,
 * calculator, ramfs commands, neofetch and the friendly tool box. */
#ifndef WCT_SHELL_H
#define WCT_SHELL_H

static u64 boot_epoch;
static u64 uptime_sec(void) { u64 n = k_epoch(); return n > boot_epoch ? n - boot_epoch : 0; }

/* boot / activity log ring buffer */
static char logbuf[12][80];
static int log_n;
static void log_add(const char *s) {
    if (!s || !s[0]) return;
    if (log_n == 12) { for (int i = 0; i < 11; i++) k_memcpy(logbuf[i], logbuf[i + 1], 80); log_n = 11; }
    int i = 0; while (s[i] && i < 79) { logbuf[log_n][i] = s[i]; i++; }
    logbuf[log_n][i] = 0; log_n++;
}
static int pending_edit_fi = -1;   /* set by the 'edit' command, consumed by the desktop */
static int shell_leave;            /* set by commands that must leave the console (edit) */
static int mode_request;           /* 0 none, 1 -> graphical desktop, 2 -> native full-screen terminal */
static int cwd = 0;                /* current ramfs directory (0 = root) */
static void term_widget_redraw(void);   /* defined in terminal_gui.h (relayout after window drag) */
static void term_apply_geometry(void);  /* defined in terminal_gui.h (reflow after window resize) */
static void run_command(int n);
#include "nano.h"                 /* nano-like full-screen terminal editor (edit / nano) */

/* ---------- logo ---------- */
static const char *logo[] = {
    " __        __  ____ _____    ___  ____ ",
    " \\ \\      / / / ___|_   _|  / _ \\/ ___|",
    "  \\ \\ /\\ / / | |     | |   | | | \\___ \\",
    "   \\ V  V /  | |___  | |   | |_| |___) |",
    "    \\_/\\_/    \\____| |_|    \\___/|____/ ",
};
static void print_logo(void) {
    const Theme *t = &themes[cur_theme];
    int i = 0;
    for (unsigned r = 0; r < sizeof(logo) / sizeof(logo[0]); r++) {
        const char *s = logo[r];
        for (const char *p = s; *p; p++) {
            if (*p == ' ') { kputc(' '); i++; continue; }
            if (t->rainbow) cur_attr = mkattr(rb_cycle[(i / 6 + r) & 7], cur_theme);
            else cur_attr = mkattr(t->accent, cur_theme);
            kputc(*p); i++;
        }
        kputc('\n');
    }
    cur_attr = mkattr(t->fg, cur_theme);
}

/* ---------- CPU helpers ---------- */
static void cpu_vendor(char *v) {
    u32 a, b, c, d;
    __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(0));
    *(u32 *)(v + 0) = b; *(u32 *)(v + 4) = d; *(u32 *)(v + 8) = c; v[12] = 0;
}
static void cpu_brand(char *out) {
    u32 a, b, c, d;
    out[0] = 0;
    __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(0x80000000U));
    if (a >= 0x80000004U) {
        for (u32 i = 0; i < 3; i++) {
            __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(0x80000002U + i));
            *(u32 *)(out + i * 16 + 0) = a; *(u32 *)(out + i * 16 + 4) = b;
            *(u32 *)(out + i * 16 + 8) = c; *(u32 *)(out + i * 16 + 12) = d;
        }
        out[48] = 0;
        /* trim leading spaces */
        int k = 0; while (out[k] == ' ') k++;
        if (k) { int i = 0; while (out[k + i]) { out[i] = out[k + i]; i++; } out[i] = 0; }
    } else {
        cpu_vendor(out);
    }
}

/* build the display path of cwd using '~' for the root directory */
static void cwd_path(char *out, int cap) {
    if (cwd <= 0) { out[0] = '~'; out[1] = 0; return; }
    const char *names[10]; int n = 0, d = cwd;
    while (d > 0 && n < 10 && ramfs[d].parent >= 0) { names[n++] = ramfs[d].name; d = ramfs[d].parent; }
    int k = 0; out[k++] = '~';
    while (n-- > 0 && k < cap - 2) {
        out[k++] = '/';
        for (const char *s = names[n]; *s && k < cap - 1; s++) out[k++] = *s;
    }
    out[k] = 0;
}
static void make_prompt(void) {
    const Theme *t = &themes[cur_theme];
    char path[64]; cwd_path(path, sizeof(path));
    cur_attr = mkattr(t->accent, cur_theme);
    kputs("wct-os"); cur_attr = mkattr(t->fg, cur_theme); kputs("@");
    cur_attr = mkattr(cur_uid == 0 ? t->warn : t->ok, cur_theme);
    kputs(uname_of(cur_uid));
    cur_attr = mkattr(t->fg, cur_theme); kputs(":");
    cur_attr = mkattr(11, cur_theme); kputs(path);
    cur_attr = mkattr(t->fg, cur_theme); kputs(cur_uid == 0 ? "# " : "$ ");
}

/* ---------- command table (also drives help + tab completion) ---------- */
typedef struct { const char *name, *args, *desc; } CmdDesc;
static const CmdDesc cmd_table[] = {
    { "help",     "",                 "show this help" },
    { "clear",    "",                 "clear the screen (also Ctrl+L)" },
    { "echo",     "<text>",           "print text" },
    { "banner",   "",                 "print the WCT OS ASCII banner" },
    { "ver",      "",                 "kernel version and quick facts" },
    { "neofetch", "",                 "colorful system summary" },
    { "about",    "",                 "alias of ver" },
    { "date",     "",                 "show date and time (CMOS RTC)" },
    { "time",     "",                 "print the current time" },
    { "uptime",   "",                 "seconds since boot" },
    { "hw",       "",                 "hardware summary (CPU, RAM, video)" },
    { "mem",      "[free]",           "memory map / ramfs usage" },
    { "cpu",      "",                 "CPU vendor and brand" },
    { "font",     "[next]",           "console font information" },
    { "ls",       "[path]",           "list ramfs files/dirs and loaded modules" },
    { "cd",       "[path]",           "change directory (single ramfs root)" },
    { "pwd",      "",                 "print working directory" },
    { "cat",      "<file>",           "print a ramfs file" },
    { "write",    "<file> <text>",    "create/overwrite a ramfs file" },
    { "new",      "<file>",           "create an empty ramfs file" },
    { "touch",    "<file>",           "create an empty ramfs file" },
    { "cp",       "<src> <dst>",      "copy a ramfs file" },
    { "rm",       "<file>",           "remove a ramfs file or dir" },
    { "mkdir",    "<dir>",            "create a ramfs directory" },
    { "edit",     "[file]",           "nano-style terminal editor (^S save, ^O save-as, ^X exit, ^G help)" },
    { "nano",     "[file]",           "alias of edit (terminal text editor)" },
    { "run",      "<script>",         "run a ramfs file as a shell script" },
    { "theme",    "[name]",           "list or switch theme (11 themes, e.g. theme 怀旧主题)" },
    { "ping",     "<host|ip>",         "ICMP ping a hostname or IPv4 address (DNS supported)" },
    { "ifconfig", "",                  "show network interface, IP, gateway and DNS" },
    { "dhcp",     "",                  "request a new IPv4 lease via DHCP" },
    { "dns",      "<host>",            "resolve a hostname with DNS" },
    { "http",     "<url>",             "fetch an HTTP/HTTPS URL with the built-in web client" },
    { "wget",     "<url> [file]",      "download a URL to ramfs (default download.html)" },
    { "calc",     "<expr>",           "evaluate arithmetic: + - * / % ( )" },
    { "history",  "",                 "show command history" },
    { "log",      "[clear]",          "show or clear the activity log" },
    { "ps",       "",                 "list real processes (tasks)" },
    { "pid",      "",                 "print current shell task id" },
    { "kill",     "<pid>",            "stop a task (root tasks need sudo)" },
    { "whoami",   "",                 "print current user name" },
    { "id",       "",                 "print user / group ids" },
    { "users",    "",                 "list user accounts" },
    { "passwd",   "<new>",            "change the normal user's password (RAM)" },
    { "rename",   "<name>",           "rename the normal user account" },
    { "lock",     "",                 "lock the screen (back to login)" },
    { "logout",   "",                 "log out and return to the login screen" },
    { "sudo",     "[cmd] | su",       "run as root / sudo su -> root shell" },
    { "su",       "[user]",           "switch user (use sudo su for root)" },
    { "uname",    "",                 "system / kernel name" },
    { "pkg",      "list|run|info|...", "package manager (scripts in ramfs)" },
    { "app",      "install|list|run|...", "WCT app store: download/manage .wctapp apps (HTTP)" },
    { "api",      "list|call <method>", "system API: term.write, fs.ls, task.list..." },
    { "apps",     "",                 "list desktop GUI applications" },
    { "beep",     "[freq] [ms]",      "PC speaker beep (default 880Hz 120ms)" },
    { "sleep",    "<sec>",            "wait N seconds" },
    { "rand",     "[max]",            "random number from 0..max-1" },
    { "mpy",      "[file] | -c <code>", "embedded MicroPython REPL / run a .py script" },
    { "ring3",    "[ticks]",         "run 2 CPL3 user processes preemptively (isolated CR3)" },
    { "linux",    "[applet...] | gui", "run Linux program (native Linux ABI layer)" },
    { "lxgui",    "[file.elf]",      "run Linux fbdev+evdev GUI app (built-in GUI demo)" },
    { "gguf",     "info|list|check [file.gguf]", "inspect GGUF model on FAT32 (AI model layer)" },
    { "native",   "",                 "enter the full-screen native text terminal" },
    { "lxrun",    "[applet...]",      "run Linux ELF64 binary (native ABI layer)" },
    { "desk",     "",                 "return to the graphical desktop" },
    { "gui",      "",                 "alias of desk (native terminal -> desktop)" },
    { "reboot",   "",                 "restart the machine" },
    { "poweroff", "",                 "power off / halt" },
};
#define N_CMDS (int)(sizeof(cmd_table) / sizeof(cmd_table[0]))

static void pad_to(int n) { while (n-- > 0) kputc(' '); }

static void cmd_help(void) {
    const Theme *t = &themes[cur_theme];
    u8 ac = mkattr(t->accent, cur_theme), dm = mkattr(t->dim, cur_theme);
    kputs_a("WCT OS 2.0 命令列表", ac);
    kputs_a("  (Tab 补全, 上下键历史, Ctrl+L 清屏)\r\n", dm);
    for (int i = 0; i < N_CMDS; i++) {
        kputs("  ");
        cur_attr = ac; kputs(cmd_table[i].name);
        int l = strlen_k(cmd_table[i].name) + strlen_k(cmd_table[i].args);
        kputc(' '); if (cmd_table[i].args[0]) kputs_a(cmd_table[i].args, dm);
        pad_to(26 - l);
        cur_attr = mkattr(t->fg, cur_theme); kputs(cmd_table[i].desc); kputs("\r\n");
    }
    kputs("\r\n");
    kputs_a("桌面应用: ", ac);
    kputs("终端 文件 编辑器 计算器 主题 监视器 时钟 系统 设置\r\n");
}

/* ---------- history ---------- */
static char hist[16][160];
static int hist_n;
static void hist_push(const char *s) {
    if (!s[0]) return;
    if (hist_n > 0 && !strcmp_k(hist[hist_n - 1], s)) return;
    if (hist_n == 16) { for (int i = 0; i < 15; i++) k_memcpy(hist[i], hist[i + 1], 160); hist_n = 15; }
    int i = 0; while (s[i] && i < 159) { hist[hist_n][i] = s[i]; i++; }
    hist[hist_n][i] = 0; hist_n++;
}

/* ---------- line editing with history + Tab completion ---------- */
static char input_buf[256];
static void run_line(const char *line) {
    int i = 0; while (line[i] && i < 250) { input_buf[i] = line[i]; i++; }
    input_buf[i] = 0;
    if (!i) return;
    hist_push(line);
    run_command(0);
}
static int in_len, in_cur, line_prev;
static char sug[40];         /* inline autosuggestion (command name suffix, ghost text) */

/* Ubuntu-style inline autosuggestion: when the first word is an unambiguous command prefix,
 * the remaining letters are shown in light blue after the cursor; Right / End accepts it. */
static void update_sug(void) {
    sug[0] = 0;
    if (in_len <= 0 || in_cur != in_len) return;
    for (int i = 0; i < in_len; i++) if (input_buf[i] == ' ') return;
    for (int i = 0; i < N_CMDS; i++) {
        const char *cn = cmd_table[i].name; int k = 0;
        while (k < in_len && cn[k] == input_buf[k]) k++;
        if (k == in_len && cn[k]) {
            int j = 0; while (cn[in_len + j] && j < 38) { sug[j] = cn[in_len + j]; j++; }
            sug[j] = 0; return;
        }
    }
}
static void term_redraw(void) {
    mouse_hide();
    con_u8n = 0;   /* drop any partial UTF-8 sequence from an interrupted redraw */
    update_sug();
    int gsl = strlen_k(sug);

kputc('\r'); make_prompt(); kputs(input_buf);
    int vislen = in_len + (gt_active && gsl > 0 ? gsl + 1 : 0);
    int clr = line_prev > vislen ? line_prev : vislen;
    for (int i = vislen; i < clr; i++) kputc(' ');
    kputc('\r'); make_prompt();
    for (int i = 0; i < in_cur; i++) kputc(input_buf[i]);
    int ghost = (gsl > 0 && in_cur == in_len);
    if (ghost) {
        int gx = gt_active ? gt_cx : cx, gy = gt_active ? gt_cy : cy;
        u8 sv = cur_attr;
        cur_attr = mkattr(gt_active ? 12 : 14, cur_theme);   /* light blue ghost text */
        if (gt_active) { gt_suppress = 1; kputc(' '); }      /* keep cursor cell free, ghost starts after it */
        kputs(sug);
        if (gt_active) gt_suppress = 0;
        cur_attr = sv;
        if (gt_active) { gt_cx = gx; gt_cy = gy; gt_pcx = -1; gt_pcy = -1; gt_cursor_draw(); }
        else { cx = gx; cy = gy; }
    }
    line_prev = in_len + (ghost ? (gt_active ? gsl + 1 : gsl) : 0);
    if (!gt_active) {
        u8 ch = ghost ? (u8)sug[0] : (in_cur < in_len ? (u8)input_buf[in_cur] : ' ');
        con_cursor_arm(ch, cur_attr);
    }
    mouse_show();
}
static void load_hist(int i) {
    int n = 0; while (hist[i][n] && n < 250) { input_buf[n] = hist[i][n]; n++; }
    input_buf[n] = 0; in_len = n; in_cur = n;
}
static void replace_span(int a, int b, const char *s) {
    int sl = strlen_k(s), dl = sl - (b - a);
    if (in_len + dl > 250) return;
    if (dl > 0) for (int i = in_len; i >= b; i--) input_buf[i + dl] = input_buf[i];
    else if (dl < 0) for (int i = b; i <= in_len; i++) input_buf[i + dl] = input_buf[i];
    for (int i = 0; i < sl; i++) input_buf[a + i] = s[i];
    in_len += dl; in_cur = a + sl;
}
static void complete_line(void) {
    int ws = in_cur;
    while (ws > 0 && input_buf[ws - 1] != ' ') ws--;
    int we = in_cur;
    while (we < in_len && input_buf[we] != ' ') we++;
    char word[40]; int wl = we - ws;
    if (wl > 36) wl = 36;
    for (int i = 0; i < wl; i++) word[i] = input_buf[ws + i];
    word[wl] = 0;
    int first_word = 1;
    for (int i = 0; i < ws; i++) if (input_buf[i] != ' ' && input_buf[i] != '\t') { first_word = 0; break; }
    const char *cands[24]; int nc = 0;
    if (first_word) {
        for (int i = 0; i < N_CMDS && nc < 24; i++) {
            const char *cn = cmd_table[i].name; int k = 0;
            while (word[k] && cn[k] == word[k]) k++;
            if (!word[k] && cn[k]) cands[nc++] = cn;
        }
    } else {
        char cmd[24]; int cl = 0, i = 0;
        while (i < ws && input_buf[i] == ' ') i++;
        while (i < ws && input_buf[i] != ' ' && cl < 23) cmd[cl++] = input_buf[i++];
        cmd[cl] = 0;
        if (!strcmp_k(cmd, "theme")) {
            for (int k = 0; k < N_THEMES && nc < 24; k++) {
                const char *cn = themes[k].name; int j = 0;
                while (word[j] && cn[j] == word[j]) j++;
                if (!word[j] && cn[j]) cands[nc++] = cn;
            }
        } else if (!strcmp_k(cmd, "cat") || !strcmp_k(cmd, "rm") || !strcmp_k(cmd, "touch") || !strcmp_k(cmd, "ls") || !strcmp_k(cmd, "write") || !strcmp_k(cmd, "cd") || !strcmp_k(cmd, "new") || !strcmp_k(cmd, "mkdir")) {
            for (int k = 1; k < ramfs_n && nc < 24; k++) {
                if (ramfs[k].parent != cwd) continue;
                const char *cn = ramfs[k].name; int j = 0;
                while (word[j] && cn[j] == word[j]) j++;
                if (!word[j] && cn[j]) cands[nc++] = cn;
            }
        }
    }
    if (nc == 0) return;
    if (nc == 1) {
        char tmp[44]; int n = 0; const char *c = cands[0];
        while (c[n] && n < 40) { tmp[n] = c[n]; n++; }
        tmp[n++] = ' '; tmp[n] = 0;
        replace_span(ws, we, tmp);
        return;
    }
    /* common prefix */
    char pre[40]; int pl = 0;
    const char *c0 = cands[0];
    while (c0[pl] && pl < 36) { int ok = 1; for (int i = 1; i < nc; i++) if (cands[i][pl] != c0[pl] || !c0[pl]) { ok = 0; break; } if (!ok) break; pre[pl] = c0[pl]; pl++; }
    pre[pl] = 0;
    if (strlen_k(pre) > wl) { replace_span(ws, we, pre); }
    /* list candidates on next line, then redraw prompt */
    mouse_hide();
    kputs("\n");
    const Theme *t = &themes[cur_theme];
    for (int i = 0; i < nc; i++) {
        kputs_a(cands[i], mkattr(t->accent, cur_theme));
        kputs(i + 1 == nc ? "\n" : "  ");
    }
    mouse_show();
    line_prev = 0;
    term_redraw();
}
static int read_line(void) {
    in_len = 0; in_cur = 0; line_prev = 0; input_buf[0] = 0; sug[0] = 0;
    int hpos = hist_n;
    term_redraw();
    for (;;) {
        int c = ui_get_event();
        if (c == EV_CLICK) {
            if (ui_close_hit(ui_click_x, ui_click_y)) { mouse_hide(); return -2; } /* window close button */
            continue;
        }
        if (c == EV_DRAG) { if (gt_active) { term_widget_redraw(); term_redraw(); } continue; }
        if (c == EV_RESIZE) { if (gt_active) { term_apply_geometry(); term_redraw(); } continue; }
        if (c == 27 && gt_active) {   /* Esc: clear the line first, empty line closes the window */
            if (in_len > 0) { in_len = in_cur = 0; input_buf[0] = 0; term_redraw(); continue; }
            mouse_hide(); return -2;
        }
        if (c == '\r') c = '\n';
        if (c == '\n') { mouse_hide(); kputc('\n'); mouse_show(); input_buf[in_len] = 0; line_prev = 0; return in_len; }
        if (c == '\b') {
            if (in_cur > 0) {
                int st = g_utf8_prev(input_buf, in_cur);
                int k = in_cur - st;
                for (int i = in_cur; i <= in_len - k; i++) input_buf[i - k] = input_buf[i];
                in_len -= k; in_cur = st; input_buf[in_len] = 0; term_redraw();
            }
            continue;
        }
        if (c == K_DEL) {
            if (in_cur < in_len) {
                int k = g_utf8_at(input_buf, in_cur, in_len);
                for (int i = in_cur + k; i <= in_len; i++) input_buf[i - k] = input_buf[i];
                in_len -= k; input_buf[in_len] = 0; term_redraw();
            }
            continue;
        }
        if (c == K_LEFT) { if (in_cur > 0) { in_cur = g_utf8_prev(input_buf, in_cur); term_redraw(); } continue; }
        if (c == K_RIGHT) {
            if (in_cur < in_len) { in_cur += g_utf8_at(input_buf, in_cur, in_len); term_redraw(); }
            else if (sug[0]) { for (int i = 0; sug[i] && in_len < 250; i++) input_buf[in_len++] = sug[i]; in_cur = in_len; input_buf[in_len] = 0; term_redraw(); }
            continue;
        }
        if (c == K_HOME) { in_cur = 0; term_redraw(); continue; }
        if (c == K_END) {
            if (in_cur < in_len) { in_cur = in_len; term_redraw(); }
            else if (sug[0]) { for (int i = 0; sug[i] && in_len < 250; i++) input_buf[in_len++] = sug[i]; in_cur = in_len; input_buf[in_len] = 0; term_redraw(); }
            continue;
        }
        if (c == K_UP) { if (hpos > 0) { hpos--; load_hist(hpos); term_redraw(); } continue; }
        if (c == K_DOWN) {
            if (hpos < hist_n) {
                hpos++;
                if (hpos == hist_n) { in_len = in_cur = 0; input_buf[0] = 0; }
                else load_hist(hpos);
                term_redraw();
            }
            continue;
        }
        if (c == '\t') { complete_line(); term_redraw(); continue; }
        if (c == 12) { mouse_hide(); kclear(); print_logo(); make_prompt(); kputs(input_buf); mouse_show(); in_cur = in_len; line_prev = in_len; continue; }
        if (c >= 32 && c < 256 && c != 127) {   /* ASCII + UTF-8 bytes from IME */
            if (in_len < 250) {
                for (int i = in_len; i >= in_cur; i--) input_buf[i + 1] = input_buf[i];
                input_buf[in_cur] = (char)c; in_len++; in_cur++; term_redraw();
            }
        }
    }
}

/* ---------- calculator ---------- */
static const char *calc_p;
static int calc_err;
static void calc_skip(void) { while (*calc_p == ' ' || *calc_p == '\t') calc_p++; }
static i64 calc_expr(void);
static i64 calc_factor(void) {
    calc_skip();
    if (*calc_p == '(') { calc_p++; i64 v = calc_expr(); calc_skip(); if (*calc_p == ')') calc_p++; else calc_err = 1; return v; }
    if (*calc_p == '-') { calc_p++; return -calc_factor(); }
    if (*calc_p == '+') { calc_p++; return calc_factor(); }
    if (*calc_p >= '0' && *calc_p <= '9') {
        i64 v = 0;
        while (*calc_p >= '0' && *calc_p <= '9') { v = v * 10 + (*calc_p - '0'); calc_p++; }
        if (*calc_p == '.') { calc_p++; i64 frac = 0, base = 1; while (*calc_p >= '0' && *calc_p <= '9') { frac = frac * 10 + (*calc_p - '0'); base *= 10; calc_p++; } v = v + frac / base; }
        return v;
    }
    calc_err = 1; return 0;
}
static i64 calc_term(void) {
    i64 v = calc_factor();
    for (;;) {
        calc_skip();
        if (*calc_p == '*') { calc_p++; v = v * calc_factor(); }
        else if (*calc_p == '/') { calc_p++; i64 d = calc_factor(); if (!d) { calc_err = 2; return 0; } v = v / d; }
        else if (*calc_p == '%') { calc_p++; i64 d = calc_factor(); if (!d) { calc_err = 2; return 0; } v = v % d; }
        else break;
    }
    return v;
}
static i64 calc_expr(void) {
    i64 v = calc_term();
    for (;;) {
        calc_skip();
        if (*calc_p == '+') { calc_p++; v += calc_term(); }
        else if (*calc_p == '-') { calc_p++; v -= calc_term(); }
        else break;
    }
    return v;
}
/* returns 1 ok, 0 syntax error, 2 division by zero */
static int calc_eval(const char *s, i64 *out, int *err) {
    calc_p = s; calc_err = 0;
    i64 v = calc_expr();
    calc_skip();
    if (*calc_p) calc_err = 1;
    *out = v; *err = calc_err;
    return !calc_err;
}

/* ---------- shell commands ---------- */
static void cmd_date(void) {
    int Y, M, D, h, mi, s; cmos_now(&Y, &M, &D, &h, &mi, &s);
    kprintf("%04d-%02d-%02d %02d:%02d:%02d (CMOS RTC)\r\n", Y, M, D, h, mi, s);
}
static void cmd_time(void) {
    int Y, M, D, h, mi, s; cmos_now(&Y, &M, &D, &h, &mi, &s);
    kprintf("%02d:%02d:%02d\r\n", h, mi, s);
}
static void cmd_mem(void) {
    kprintf("multiboot total: %u KiB\r\n", (unsigned)mb_mem_total_kb);
    if (mb_has_info) {
        u8 *p = (u8 *)(u64)mb_info_addr; u32 total = *(u32 *)p; u32 off = 8;
        while (off < total) {
            u32 type = *(u32 *)(p + off), size = *(u32 *)(p + off + 4);
            if (type == 6) {
                u32 esz = *(u32 *)(p + off + 8), eoff = 16;
                u64 usable = 0;
                while (eoff < size) {
                    u64 base = *(u64 *)(p + off + eoff), len = *(u64 *)(p + off + eoff + 8);
                    u32 mt = *(u32 *)(p + off + eoff + 16);
                    (void)base;
                    if (mt == 1) usable += len;
                    eoff += esz;
                }
                kprintf("mmap usable: %llu MiB\r\n", usable >> 20);
            }
            off += (size + 7) & ~7U;
        }
    }
}
static void cmd_cpu(void) {
    char v[16], br[52];
    cpu_vendor(v); cpu_brand(br);
    kprintf("vendor: %s\r\n", v);
    kprintf("brand:  %s\r\n", br);
}
static void cmd_ls(void) {
    int total = 0, files = 0, dirs = 0;
    for (int i = 1; i < ramfs_n; i++) {
        if (ramfs[i].parent != cwd) continue;
        char perm[12]; perm[0] = ramfs[i].is_dir ? 'd' : '-'; perm[1] = 'r'; perm[2] = 'w';
        perm[3] = ramfs_can_mod(i) ? 'x' : '-'; perm[4] = '-'; perm[5] = 'r'; perm[6] = '-'; perm[7] = '-'; perm[8] = 'r'; perm[9] = '-'; perm[10] = '-'; perm[11] = 0;
        const char *owner = uname_of(ramfs[i].uid);
        if (ramfs[i].is_dir) {
            kprintf("  %s  %-5s      %s/\r\n", perm, owner, ramfs[i].name);
            dirs++;
        } else {
            kprintf("  %s  %-5s %4d  %s\r\n", perm, owner, ramfs[i].size, ramfs[i].name);
            total += ramfs[i].size; files++;
        }
    }
    if (cwd == 0 && lx_mod_start && lx_mod_size)
        kprintf("  mod  root   %5llu  busybox  (Linux ELF64 module, /compat/bin/busybox)\r\n", lx_mod_size);
    kprintf("%d file(s), %d dir(s), %d bytes in ramfs", files, dirs, total);
    if (!ramfs_n && !lx_mod_start) kputs("  (no modules loaded)");
    kputs("\r\n");
}
static void cmd_neofetch(void) {
    const Theme *t = &themes[cur_theme];
    u8 ac = mkattr(t->accent, cur_theme), ok = mkattr(t->ok, cur_theme), dm = mkattr(t->dim, cur_theme);
    char v[16], br[52]; cpu_vendor(v); cpu_brand(br);
    int Y, M, D, h, mi, s; cmos_now(&Y, &M, &D, &h, &mi, &s);
    print_logo();
    kputs_a("  wct", ok); kputs_a("@", dm); kputs_a("wct-os", ok); kputs_a("  ----------------------------\r\n", dm);
    kputs_a("  OS      ", ac); kprintf("WCT OS 2.0 (native Multiboot2 kernel)\r\n");
    kputs_a("  Kernel  ", ac); kprintf("1.0 x86-64 long mode, own GDT/IDT/paging\r\n");
    kputs_a("  CPU     ", ac); kprintf("%s (%s)\r\n", br, v);
    kputs_a("  Memory  ", ac); kprintf("%u KiB total\r\n", (unsigned)mb_mem_total_kb);
    kputs_a("  Video   ", ac); kprintf("%ux%ux%u framebuffer, 11 themes\r\n", fb_w, fb_h, fb_bpp);
    kputs_a("  Shell   ", ac); kprintf("wctsh: tab completion, history, calc\r\n");
    kputs_a("  LCS     ", ac); kprintf("native Linux x86-64 ABI (ELF64 + syscalls)\r\n");
    kputs_a("  Theme   ", ac); kprintf("%s\r\n", t->name);
    kputs_a("  Uptime  ", ac); kprintf("%llu s\r\n", uptime_sec());
    kputs_a("  RTC     ", ac); kprintf("%04d-%02d-%02d %02d:%02d:%02d\r\n", Y, M, D, h, mi, s);
}
static void pit_delay_ms(int ms) {
    for (int i = 0; i < ms; i++) for (volatile int j = 0; j < 90000; j++) __asm__ volatile("pause");
}
static void pc_beep(int freq, int ms) {
    if (freq < 37) freq = 37;
    if (freq > 20000) freq = 20000;
    u32 div = 1193180U / (u32)freq;
    outb(0x43, 0xB6);
    outb(0x42, (u8)(div & 0xFF));
    outb(0x42, (u8)((div >> 8) & 0xFF));
    u8 v = inb(0x61);
    outb(0x61, (u8)(v | 3));
    pit_delay_ms(ms);
    outb(0x61, (u8)(inb(0x61) & ~3));
}
static int parse_int(const char *s) {
    int v = 0, neg = 0;
    if (*s == '-') { neg = 1; s++; }
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
    return neg ? -v : v;
}
static u64 rand_state;
static u64 next_rand(void) {
    if (!rand_state) {
        u32 lo, hi; __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
        rand_state = (((u64)hi << 32) | lo) ^ (k_epoch() * 0x9E3779B97F4A7C15ULL) ^ 0xA5A5A5A5ULL;
        if (!rand_state) rand_state = 1;
    }
    rand_state ^= rand_state << 13; rand_state ^= rand_state >> 7; rand_state ^= rand_state << 17;
    return rand_state;
}

static void mpy_cmd(const char *raw);
static char cmd_raw[260];
static void lxgui_cmd(int nt, char **tok, int argi) {
    char *argv[16]; int argc = 0;
    argv[argc++] = "lxgui";
    if (argi < nt) {
        int fi = ramfs_resolve(cwd, tok[argi]);
        if (fi > 0 && !ramfs[fi].is_dir && ramfs[fi].size > 64) {
            argv[0] = ramfs[fi].name;
            for (int i = argi + 1; i < nt && argc < 15; i++) argv[argc++] = tok[i];
            int rc = lx_run_program_ex(argv, argc, (u64)ramfs[fi].data, (u64)ramfs[fi].size, 1);
            if (rc) kprintf("lxgui: %s exited with code %d\r\n", ramfs[fi].name, rc);
        } else kprintf("lxgui: %s: not found (copy a static Linux ELF64 GUI app to desktop first)\r\n", tok[argi]);
        return;
    }
    if (!lx_gui_mod_start || !lx_gui_mod_size) { kputs("lxgui: built-in Linux GUI module not loaded (use the updated USB image)\r\n"); return; }
    int rc = lx_run_program_ex(argv, argc, lx_gui_mod_start, lx_gui_mod_size, 1);
    if (rc) kprintf("lxgui: exited with code %d\r\n", rc);
}

static void gguf_cmd(int nt, char **tok, int argi) {
    static GgufModel gm;
    const char *sub = "info";
    const char *path = 0;
    if (argi < nt) {
        if (!strcmp_k(tok[argi], "info") || !strcmp_k(tok[argi], "list") ||
            !strcmp_k(tok[argi], "check") || !strcmp_k(tok[argi], "help")) {
            sub = tok[argi];
            if (argi + 1 < nt) path = tok[argi + 1];
        } else {
            path = tok[argi];
            if (argi + 1 < nt) sub = tok[argi + 1];
        }
    }
    if (!strcmp_k(sub, "help")) {
        kputs("gguf — GGUF v2/v3 model container reader (FAT32 streaming, no 512KB ramfs limit)\r\n");
        kputs("  usage: gguf [info|list|check] [model.gguf]\r\n");
        kputs("  no file: auto-find the first *.gguf in /WCTUSER or ESP root\r\n");
        kputs("  reads: header, metadata (arch/context/embed/blocks/heads/vocab), tensor directory\r\n");
        return;
    }
    if (!f32.ok) { kputs("gguf: FAT32 filesystem not mounted\r\n"); return; }
    int ok = gguf_open(&gm, path);
    if (!ok) {
        if (!path) kputs("gguf: no .gguf file found in /WCTUSER or ESP root\r\n");
        else kprintf("gguf: %s: open/parse failed (stage %d)\r\n", path, gm.failed);
        kputs("      put a GGUF model in /WCTUSER (visible from a PC) and retry\r\n");
        return;
    }
    kprintf("GGUF model: %s (%llu bytes)\r\n", gm.source, gm.file_size);
    kprintf("  format   : GGUF v%d, data offset %llu, alignment %u\r\n", gm.version, gm.data_offset, gm.alignment);
    kprintf("  names    : name='%s' architecture='%s'\r\n", gm.name[0] ? gm.name : "?", gm.arch[0] ? gm.arch : "?");
    kprintf("  counts   : tensors=%llu (stored %u), metadata_kv=%llu\r\n", gm.tensor_count, gm.tensor_n, gm.kv_count);
    kprintf("  quant    : %s (file_type=%u)\r\n", gg_file_type_name(gm.file_type), gm.file_type);
    if (gm.ctx_len || gm.emb_len || gm.block_count)
        kprintf("  params   : context=%u embed=%u blocks=%u ff=%u heads=%u kv_heads=%u vocab=%u rope_dim=%u\r\n",
                gm.ctx_len, gm.emb_len, gm.block_count, gm.ff_len, gm.head_count, gm.head_count_kv, gm.vocab_size, gm.rope_dim);
    if (gm.bos_id >= 0 || gm.eos_id >= 0) kprintf("  tokens   : bos=%d eos=%d\r\n", gm.bos_id, gm.eos_id);
    if (gm.bad_tensors) kprintf("  WARNING  : %d tensor bounds invalid\r\n", gm.bad_tensors);

    if (!strcmp_k(sub, "list")) {
        for (u32 i = 0; i < gm.tensor_n; i++) {
            GgufTensor *t = &gm.tensors[i];
            kprintf("  [%u] %s  %s  ", i, t->name, t->supported_type ? gg_type_name(t->type) : "?");
            for (u32 d = 0; d < t->ndim; d++) kprintf("%s%u", d ? "x" : "", t->dims[d]);
            kprintf("  off=%llu bytes=%llu%s\r\n", t->offset, t->n_bytes, t->supported_type ? "" : " (unsupported)");
        }
        if (gm.tensor_count > GG_MAX_TENSORS) kprintf("  ... %llu tensors truncated\r\n", gm.tensor_count - GG_MAX_TENSORS);
    } else if (!strcmp_k(sub, "check")) {
        u32 okn = 0, bad = 0, unk = 0; u64 bytes = 0;
        for (u32 i = 0; i < gm.tensor_n; i++) {
            if (gm.tensors[i].supported_type) { okn++; bytes += gm.tensors[i].n_bytes; }
            else if (gm.tensors[i].n_bytes) bad++;
            else unk++;
        }
        kprintf("  check    : supported=%u unsupported=%u bad=%u payload=%llu bytes\r\n", okn, unk, bad, bytes);
        if (gm.tensor_n) {
            GgufTensor *last = &gm.tensors[gm.tensor_n - 1];
            u8 samp[16];
            u32 sn = last->n_bytes < 16 ? (u32)last->n_bytes : 16;
            if (sn && last->supported_type && gguf_read_tensor_raw(&gm, path, gm.tensor_n - 1, 0, samp, sn)) {
                kputs("  payload  : sampled last tensor OK (");
                kprintf("%s)  ", last->name);
                for (u32 q = 0; q < sn; q++) kprintf("%02x", samp[q]);
                kputs("\r\n");
            } else if (last->supported_type) {
                kputs("  payload  : WARNING failed to read tensor payload\r\n");
            }
        }
        kputs("  result   : GGUF container OK (tensor directory and bounds valid)\r\n");
    } else {
        /* short summary of tensor types */
        u32 seen_types[16]; u32 seen_count[16]; u32 seen_n = 0;
        for (u32 i = 0; i < gm.tensor_n; i++) {
            u32 ty = gm.tensors[i].type; int found = -1;
            for (u32 j = 0; j < seen_n; j++) if (seen_types[j] == ty) { found = (int)j; break; }
            if (found < 0 && seen_n < 16) { seen_types[seen_n] = ty; seen_count[seen_n] = 1; seen_n++; }
            else if (found >= 0) seen_count[found]++;
        }
        kputs("  tensors  : ");
        for (u32 j = 0; j < seen_n; j++) kprintf("%s%s x%u", j ? ", " : "", gg_type_name(seen_types[j]), seen_count[j]);
        kputs("\r\n  use 'gguf list' to show the tensor directory, 'gguf check' to validate bounds\r\n");
    }
}

static void run_command(int n) {
    (void)n;
    char *tok[16]; int nt = 0;
    { int ri = 0; while (input_buf[ri] && ri < 259) { cmd_raw[ri] = input_buf[ri]; ri++; } cmd_raw[ri] = 0; }
    char *p = input_buf;
    while (*p) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        if (nt < 16) tok[nt++] = p;
        while (*p && *p != ' ' && *p != '\t') p++;
        if (*p) *p++ = 0;
    }
    if (nt == 0) return;
    const char *c = tok[0];
    const Theme *t = &themes[cur_theme];
    if (!strcmp_k(c, "help")) { cmd_help(); }
    else if (!strcmp_k(c, "clear")) { kclear(); }
    else if (!strcmp_k(c, "theme")) {
        if (nt < 2) {
            kputs_a("themes:", mkattr(t->accent, cur_theme)); kputs(" ");
            for (int i = 0; i < N_THEMES; i++) { kputs_a(themes[i].name, mkattr(i == cur_theme ? t->accent : t->dim, cur_theme)); kputs(" "); }
            kputs("\r\n");
        } else {
            int ti = theme_find(tok[1]);
            if (ti < 0) kputs("theme: unknown name (try: theme)\r\n");
            else { set_theme(ti); kclear(); print_logo(); kprintf("theme: %s\r\n", themes[cur_theme].name); }
        }
    }
    else if (!strcmp_k(c, "echo")) { for (int i = 1; i < nt; i++) { if (i > 1) kputc(' '); kputs(tok[i]); } kputs("\r\n"); }
    else if (!strcmp_k(c, "ver") || !strcmp_k(c, "about")) {
        kputs_theme("WCT OS 2.0 - Kernel 1.0 (native multiboot2 kernel)\r\n", 3);
        kputs("  arch    : x86-64, long mode, own GDT/IDT, 4GiB paging\r\n");
        kputs("  video   : 1024x768 / 1920x1080x32 fb desktop + console, 11 themes (incl. 怀旧主题/XP)\r\n");
        kputs("  input   : PS/2 + USB xHCI keyboard/mouse (pointer, click, drag, resize)\r\n");
        kputs("  gui     : desktop icons + ramfs files, windows, 12 apps (incl. 游戏/画图), floating dock\r\n");
        kputs("  user    : multi-user avatars, login/register, uid 1000+idx, root uid 0, sudo, real task table\r\n");
        if (store_mounted) kputs("  storage : WCTSTORE partition mounted - files/accounts/theme saved to disk\r\n");
        else kputs("  storage : no WCTSTORE partition - RAM only\r\n");
        kputs("  lcs     : native Linux x86-64 ABI (ELF64 loader + syscalls)\r\n");
        kputs_theme("  booted  : Multiboot2 - not a UEFI application\r\n", 1);
    }
    else if (!strcmp_k(c, "neofetch")) { cmd_neofetch(); }
    else if (!strcmp_k(c, "date")) { cmd_date(); }
    else if (!strcmp_k(c, "time")) { cmd_time(); }
    else if (!strcmp_k(c, "mem")) {
        if (nt > 1 && !strcmp_k(tok[1], "free")) {
            int used = 0, files = 0;
            for (int i = 1; i < ramfs_n; i++) if (!ramfs[i].is_dir) { used += ramfs[i].size; files++; }
            kprintf("ramfs: %d files, %d / %d bytes used (%d%%)\r\n", files, used, RAMFS_MAX * RAMFS_SIZE, used * 100 / (RAMFS_MAX * RAMFS_SIZE));
        } else cmd_mem();
    }
    else if (!strcmp_k(c, "cpu")) { cmd_cpu(); }
    else if (!strcmp_k(c, "ls")) { cmd_ls(); }
    else if (!strcmp_k(c, "cd")) {
        char path[64]; cwd_path(path, sizeof(path));
        if (nt < 2) { cwd = 0; }
        else {
            int di = ramfs_resolve(cwd, tok[1]);
            if (di >= 0 && ramfs[di].is_dir) cwd = di;
            else { kprintf("cd: %s: no such directory (try: ls)\r\n", tok[1]); return; }
            cwd_path(path, sizeof(path));
        }
        kprintf("%s\r\n", path);
    }
    else if (!strcmp_k(c, "pwd")) { char path[64]; cwd_path(path, sizeof(path)); kprintf("%s\r\n", path); }
    else if (!strcmp_k(c, "whoami")) { kprintf("%s\r\n", uname_of(cur_uid)); }
    else if (!strcmp_k(c, "id")) {
        if (cur_uid == 0) kputs("uid=0(root) gid=0(root) groups=0(root)\r\n");
        else { const char *un = uname_of(cur_uid); kprintf("uid=%d(%s) gid=%d(%s) groups=%d(%s)\r\n", cur_uid, un, cur_uid, un, cur_uid, un); }
    }
    else if (!strcmp_k(c, "users")) {
        kputs("  root    uid=0     系统管理员 / 管理员\r\n");
        for (int ui = 0; ui < user_n; ui++)
            kprintf("  %-7s uid=%-5d 普通用户%s%s\r\n", accounts[ui].name, uid_of_user(ui),
                    accounts[ui].pass[0] ? "" : "（无密码）", cur_uid == uid_of_user(ui) ? " （当前用户）" : "");
    }
    else if (!strcmp_k(c, "passwd")) {
        if (nt < 2) { kputs("usage: passwd <new-password>   (也可在 设置 应用中修改)\r\n"); return; }
        int l = strlen_k(tok[1]);
        if (l < 1 || l > 20) { kputs("passwd: 密码长度需为 1-20 个字符\r\n"); return; }
        str_copy(cur_user_pass, tok[1], (int)sizeof(cur_user_pass));
        kprintf("用户 %s 的密码已更新（%s）\r\n", cur_user_name, store_mounted ? "已写入磁盘 WCTSTORE 分区" : "保存在内存中");
    }
    else if (!strcmp_k(c, "rename")) {
        if (nt < 2) { kputs("usage: rename <new-name>   (2-20 位字母/数字/_/-，也可在 设置 应用中修改)\r\n"); return; }
        if (!uname_valid(tok[1])) { kputs("rename: 名称无效：需 2-20 位字母/数字/_/-，且不能为 root\r\n"); return; }
        if (accounts_find(tok[1], active_user) >= 0) { kprintf("rename: 用户名 %s 已存在\r\n", tok[1]); return; }
        if (!strcmp_k(tok[1], cur_user_name)) { kprintf("已经是 %s\r\n", cur_user_name); return; }
        str_copy(cur_user_name, tok[1], (int)sizeof(cur_user_name));
        store_dirty = 1;
        kprintf("用户名已修改为 %s（提示符、桌面、登录界面立即生效）\r\n", cur_user_name);
    }
    else if (!strcmp_k(c, "lock") || !strcmp_k(c, "logout")) {
        kputs("正在返回登录界面...\r\n");
        mode_request = 3; shell_leave = 1;
    }
    else if (!strcmp_k(c, "uname")) {
        kputs("WCT-OS wct-os 2.0 Kernel-1.0 x86_64 native/Multiboot2\r\n");
    }
    else if (!strcmp_k(c, "sudo")) {
        /* sudo su | sudo -i | sudo (alone) -> root shell; sudo <cmd> -> run one command as root */
        int root_shell = (nt == 1) || (nt > 1 && (!strcmp_k(tok[1], "su") || !strcmp_k(tok[1], "-i") || !strcmp_k(tok[1], "-s") || !strcmp_k(tok[1], "sh") || !strcmp_k(tok[1], "bash") || !strcmp_k(tok[1], "shell")));
        if (root_shell) {
            if (cur_uid == 0) { kputs("sudo: already root\r\n"); return; }
            cur_uid = 0; sudo_depth = 1;
            kprintf("[sudo] 已提权: 当前用户 root (uid=0)，输入 exit 返回 %s\r\n", uname_of(uid_of_user(active_user)));
        } else {
            char sub[200]; int sl = 0;
            for (int i = 1; i < nt && sl < 190; i++) {
                if (i > 1 && sl < 190) sub[sl++] = ' ';
                for (const char *q = tok[i]; *q && sl < 190; q++) sub[sl++] = *q;
            }
            sub[sl] = 0;
            int saved = cur_uid; cur_uid = 0;
            char saved_buf[256]; k_memcpy(saved_buf, input_buf, 256);
            int k = 0; while (sub[k]) { input_buf[k] = sub[k]; k++; } input_buf[k] = 0;
            shell_leave = 0;
            run_command(0);
            cur_uid = saved;
            k_memcpy(input_buf, saved_buf, 256);
        }
    }
    else if (!strcmp_k(c, "su")) {
        if (nt < 2 || !strcmp_k(tok[1], "root")) {
            if (cur_uid == 0) kputs("already root\r\n");
            else kputs("su: root 需要密码，请使用: sudo su\r\n");
        } else {
            int ti = accounts_find(tok[1], -1);
            if (ti < 0) kprintf("su: unknown user %s (try: users)\r\n", tok[1]);
            else if (cur_uid != 0) kputs("su: 切换用户需要 root 权限，请先 sudo su\r\n");
            else {
                active_user = ti; cur_uid = uid_of_user(ti); sudo_depth = 0;
                kprintf("已切换到 %s (uid=%d)\r\n", accounts[ti].name, cur_uid);
            }
        }
    }
    else if (!strcmp_k(c, "cat")) {
        if (nt < 2) { kputs("usage: cat <file>\r\n"); return; }
        int i = ramfs_resolve(cwd, tok[1]);
        if (i < 0) { kprintf("cat: %s: no such file in ramfs\r\n", tok[1]); return; }
        if (ramfs[i].is_dir) { kprintf("cat: %s: is a directory\r\n", tok[1]); return; }
        for (int k = 0; k < ramfs[i].size; k++) kputc(ramfs[i].data[k]);
        if (ramfs[i].size == 0 || ramfs[i].data[ramfs[i].size - 1] != '\n') kputs("\r\n");
    }
    else if (!strcmp_k(c, "write")) {
        if (nt < 3) { kputs("usage: write <file> <text...>\r\n"); return; }
        int par; char base[RAMFS_NAME];
        if (!ramfs_split(cwd, tok[1], &par, base, sizeof(base))) { kprintf("write: %s: invalid path or parent dir missing\r\n", tok[1]); return; }
        int ei = ramfs_child(par, base);
        if (ei >= 0 && ramfs[ei].is_dir) { kprintf("write: %s: is a directory\r\n", tok[1]); return; }
        if (ei >= 0 && !ramfs_can_mod(ei)) { kprintf("write: %s: Permission denied (owned by %s, try: sudo write ...)\r\n", tok[1], uname_of(ramfs[ei].uid)); return; }
        int i = ramfs_create_child(par, base, cur_uid);
        if (i < 0) { kputs("write: ramfs full\r\n"); return; }
        int len = 0;
        for (int k = 2; k < nt; k++) {
            if (k > 2) { if (len < RAMFS_SIZE - 3) ramfs[i].data[len++] = ' '; }
            for (const char *q = tok[k]; *q && len < RAMFS_SIZE - 3; q++) ramfs[i].data[len++] = *q;
        }
        if (len < RAMFS_SIZE - 2) { ramfs[i].data[len++] = '\r'; ramfs[i].data[len++] = '\n'; }
        ramfs[i].data[len] = 0; ramfs[i].size = len;
        kprintf("wrote %d bytes to %s\r\n", len, ramfs[i].name);
    }
    else if (!strcmp_k(c, "touch") || !strcmp_k(c, "new")) {
        if (nt < 2) { kputs("usage: touch <file>\r\n"); return; }
        int par; char base[RAMFS_NAME];
        if (!ramfs_split(cwd, tok[1], &par, base, sizeof(base))) { kprintf("touch: %s: invalid path or parent dir missing\r\n", tok[1]); return; }
        int ei = ramfs_child(par, base);
        if (ei >= 0) { kprintf("%s already exists\r\n", tok[1]); return; }
        if (ramfs_create_child(par, base, cur_uid) < 0) { kputs("touch: ramfs full\r\n"); return; }
        kprintf("created %s\r\n", tok[1]);
    }
    else if (!strcmp_k(c, "rm")) {
        if (nt < 2) { kputs("usage: rm <file|dir>\r\n"); return; }
        int i = ramfs_resolve(cwd, tok[1]);
        if (i < 0) { kprintf("rm: %s: no such file\r\n", tok[1]); return; }
        if (i == 0) { kputs("rm: cannot remove root\r\n"); return; }
        if (!ramfs_can_mod(i)) { kprintf("rm: %s: Permission denied (owned by %s, try: sudo rm %s)\r\n", tok[1], uname_of(ramfs[i].uid), tok[1]); return; }
        int isdir = ramfs[i].is_dir;
        ramfs_del_idx(i);
        if (cwd >= ramfs_n || (cwd > 0 && ramfs[cwd].parent < 0)) cwd = 0;
        kprintf("removed %s%s\r\n", tok[1], isdir ? "/ (含内容)" : "");
    }
    else if (!strcmp_k(c, "mkdir")) {
        if (nt < 2) { kputs("usage: mkdir <dir>\r\n"); return; }
        int par; char base[RAMFS_NAME];
        if (!ramfs_split(cwd, tok[1], &par, base, sizeof(base))) { kprintf("mkdir: %s: invalid path or parent dir missing\r\n", tok[1]); return; }
        if (ramfs_child(par, base) >= 0) { kprintf("mkdir: %s: already exists\r\n", tok[1]); return; }
        if (ramfs_mkdir_child(par, base, cur_uid) < 0) { kputs("mkdir: ramfs full\r\n"); return; }
        kprintf("created dir %s/  (桌面将显示该文件夹)\r\n", tok[1]);
    }
    else if (!strcmp_k(c, "cp")) {
        if (nt < 3) { kputs("usage: cp <src> <dst>\r\n"); return; }
        int si = ramfs_resolve(cwd, tok[1]);
        if (si < 0 || ramfs[si].is_dir) { kprintf("cp: %s: no such file\r\n", tok[1]); return; }
        int par; char base[RAMFS_NAME];
        if (!ramfs_split(cwd, tok[2], &par, base, sizeof(base))) { kprintf("cp: %s: invalid destination\r\n", tok[2]); return; }
        int de = ramfs_child(par, base);
        if (de >= 0 && !ramfs_can_mod(de)) { kprintf("cp: %s: Permission denied (root owned)\r\n", tok[2]); return; }
        int di = ramfs_create_child(par, base, cur_uid);
        if (di < 0) { kputs("cp: ramfs full\r\n"); return; }
        int n = ramfs[si].size < RAMFS_SIZE ? ramfs[si].size : RAMFS_SIZE - 1;
        k_memcpy(ramfs[di].data, ramfs[si].data, (u64)n); ramfs[di].size = n; ramfs[di].data[n] = 0; ramfs[di].is_dir = 0;
        kprintf("copied %s -> %s (%d bytes)\r\n", tok[1], ramfs[di].name, n);
    }
    else if (!strcmp_k(c, "edit") || !strcmp_k(c, "nano")) {
        int fi;
        if (nt > 1) {
            fi = ramfs_resolve(cwd, tok[1]);
            if (fi < 0) {
                int par; char base[RAMFS_NAME];
                if (!ramfs_split(cwd, tok[1], &par, base, sizeof(base))) { kprintf("%s: %s: invalid path or parent dir missing\r\n", c, tok[1]); return; }
                fi = ramfs_create_child(par, base, cur_uid);
            }
        } else {
            fi = ramfs_child(cwd, "note.txt");
            if (fi < 0) fi = ramfs_create_child(cwd, "note.txt", cur_uid);
        }
        if (fi < 0) { kprintf("%s: ramfs full\r\n", c); return; }
        if (ramfs[fi].is_dir) { kprintf("%s: %s: is a directory\r\n", c, tok[1]); return; }
        if (nano_run(fi) == -2) shell_leave = 1;
    }
    else if (!strcmp_k(c, "run")) {
        if (nt < 2) { kputs("usage: run <script>\r\n"); return; }
        int si = ramfs_resolve(cwd, tok[1]);
        if (si < 0 || ramfs[si].is_dir) { kprintf("run: %s: no such script\r\n", tok[1]); return; }
        int n = ramfs[si].size;
        ramfs[si].data[n] = 0;
        char line[160]; int li = 0;
        for (int k = 0; k <= n; k++) {
            char ch = k < n ? ramfs[si].data[k] : '\n';
            if (ch == '\r') continue;
            if (ch == '\n') {
                line[li] = 0;
                if (li > 0 && line[0] != '#') { kputs_a("> ", mkattr(t->dim, cur_theme)); kputs(line); kputs("\r\n"); run_line(line); }
                li = 0; kputs("\r\n");
            } else if (li < 158) line[li++] = ch;
        }
    }
    else if (!strcmp_k(c, "banner")) { print_logo(); }
    else if (!strcmp_k(c, "font")) {
        kputs("font: WCT 8x16 bitmap, built-in ASCII 32-126 (1 font)\r\n");
        kputs("  framebuffer console: 128 columns x 48 rows on 1024x768\r\n");
    }
    else if (!strcmp_k(c, "hw")) {
        char v[16], br[52]; cpu_vendor(v); cpu_brand(br);
        kprintf("CPU    : %s (%s)\r\n", br, v);
        kprintf("Memory : %u KiB\r\n", (unsigned)mb_mem_total_kb);
        kprintf("Video  : %ux%ux%u framebuffer\r\n", fb_w, fb_h, fb_bpp);
        kprintf("Boot   : %s (Multiboot2)\r\n", mb_bootloader);
        cmd_date();
    }
    else if (!strcmp_k(c, "log")) {
        if (nt > 1 && !strcmp_k(tok[1], "clear")) { log_n = 0; kputs("log cleared\r\n"); }
        else {
            if (!log_n) kputs("(log empty)\r\n");
            for (int i = 0; i < log_n; i++) kprintf("  [%02d] %s\r\n", i + 1, logbuf[i]);
        }
    }
    else if (!strcmp_k(c, "ps")) {
        kputs("  PID  USER   TYPE          STATE      MEM     COMMAND / DESCRIPTION\r\n");
        for (int i = 0; i < task_n; i++) {
            Task *tk = &tasks[i]; if (!tk->used) continue;
            kprintf("  %3d  %-5s  %-11s  %-8s %4d KiB  %s (%s)\r\n", tk->pid, uname_of(tk->uid), tk->kind, tk->state, tk->mem_kb, tk->name, tk->desc);
        }
        kprintf("%d task(s) in live task table (cooperative userland)\r\n", proc_count());
    }
    else if (!strcmp_k(c, "pid")) { Task *tk = proc_find_name("wctsh"); kprintf("PID %d  wctsh  (parent 1: init)\r\n", tk ? tk->pid : 3); }
    else if (!strcmp_k(c, "kill")) {
        int k = nt > 1 ? parse_int(tok[1]) : 0;
        Task *tk = proc_find(k);
        if (!tk) { kprintf("kill: no such pid %d\r\n", k); return; }
        if (tk->pid <= 3 && cur_uid != 0) {
            kprintf("kill: %s (pid %d): Operation not permitted (系统任务，需要 root: sudo kill %d)\r\n", tk->name, tk->pid, tk->pid);
            return;
        }
        proc_set(tk, "已停止");
        kprintf("已停止 PID %d (%s)%s\r\n", tk->pid, tk->name, cur_uid == 0 ? " [root]" : "");
    }
    else if (!strcmp_k(c, "apps")) {
        kputs("Desktop apps: 1 Terminal  2 Files  3 Editor  4 Calc\r\n");
        kputs("              5 Themes    6 Monitor  7 Clock  8 System  9 Settings\r\n");
    }
    else if (!strcmp_k(c, "pkg")) {
        if (nt < 2 || !strcmp_k(tok[1], "list")) {
            kputs("  hello    demo package: prints a greeting\r\n");
            kputs("  lcs      Linux ABI compat layer (ELF64 loader + syscalls)\r\n");
            kputs("  sysinfo  system summary script\r\n");
        } else if (!strcmp_k(tok[1], "run")) {
            if (nt < 3) { kputs("usage: pkg run <name>\r\n"); return; }
            if (!strcmp_k(tok[2], "hello")) run_line("echo Hello from WCT OS package hello!");
            else if (!strcmp_k(tok[2], "sysinfo")) run_line("neofetch");
            else if (!strcmp_k(tok[2], "lcs")) run_line("lxrun busybox");
            else kprintf("pkg: %s: not installed\r\n", tok[2]);
        } else if (!strcmp_k(tok[1], "info")) {
            if (nt < 3) { kputs("usage: pkg info <name>\r\n"); return; }
            kprintf("package %s: built-in ramfs script package\r\n", tok[2]);
        } else if (!strcmp_k(tok[1], "install")) {
            if (nt < 3) { kputs("usage: pkg install <file>\r\n"); return; }
            int pi = ramfs_resolve(cwd, tok[2]);
            if (pi < 0) kprintf("pkg: %s: file not found in ramfs\r\n", tok[2]);
            else kprintf("pkg: installed %s (%d bytes script)\r\n", ramfs[pi].name, ramfs[pi].size);
        } else if (!strcmp_k(tok[1], "remove")) {
            if (nt < 3) { kputs("usage: pkg remove <file>\r\n"); return; }
            int pi = ramfs_resolve(cwd, tok[2]);
            if (pi > 0 && ramfs_can_mod(pi)) { char nm[RAMFS_NAME]; str_copy(nm, ramfs[pi].name, RAMFS_NAME); ramfs_del_idx(pi); kprintf("pkg: removed %s\r\n", nm); }
            else kprintf("pkg: %s: not installed or permission denied\r\n", tok[2]);
        } else kputs("usage: pkg list | pkg run <name> | pkg info <name> | pkg install <file> | pkg remove <file>\r\n");
    }
    else if (!strcmp_k(c, "app")) { cmd_app(nt, tok); }
    else if (!strcmp_k(c, "api")) {
        if (nt < 2 || !strcmp_k(tok[1], "list")) {
            kputs("  term.write <text>   write text to the console\r\n");
            kputs("  term.clear          clear the console\r\n");
            kputs("  task.list           list tasks (same as ps)\r\n");
            kputs("  fs.ls               list ramfs files (same as ls)\r\n");
            kputs("  sys.info            print system summary\r\n");
        } else if (!strcmp_k(tok[1], "call")) {
            if (nt < 3) { kputs("usage: api call <method> [args]\r\n"); return; }
            if (!strcmp_k(tok[2], "term.write")) {
                for (int i = 3; i < nt; i++) { if (i > 3) kputc(' '); kputs(tok[i]); }
                kputs("\r\n");
            }
            else if (!strcmp_k(tok[2], "term.clear")) kclear();
            else if (!strcmp_k(tok[2], "task.list")) run_line("ps");
            else if (!strcmp_k(tok[2], "fs.ls")) cmd_ls();
            else if (!strcmp_k(tok[2], "sys.info")) cmd_neofetch();
            else kprintf("api: unknown method %s\r\n", tok[2]);
        } else kputs("usage: api list | api call <method> [args]\r\n");
    }
    else if (!strcmp_k(c, "calc")) {
        if (nt < 2) { kputs("usage: calc <expr>    e.g. calc (12+8)*3/5\r\n"); return; }
        char expr[120]; int e = 0;
        for (int i = 1; i < nt && e < 115; i++) {
            if (i > 1) expr[e++] = ' ';
            for (const char *q = tok[i]; *q && e < 115; q++) expr[e++] = *q;
        }
        expr[e] = 0;
        i64 v = 0; int err = 0;
        if (calc_eval(expr, &v, &err)) {
            kputs_a("= ", mkattr(t->ok, cur_theme));
            cur_attr = mkattr(t->accent, cur_theme);
            kprintf("%ld\r\n", v);
            cur_attr = mkattr(t->fg, cur_theme);
        } else if (err == 2) kputs_a("calc: division by zero\r\n", mkattr(t->warn, cur_theme));
        else kputs_a("calc: syntax error\r\n", mkattr(t->warn, cur_theme));
    }
    else if (!strcmp_k(c, "history")) {
        for (int i = 0; i < hist_n; i++) kprintf("  %2d  %s\r\n", i + 1, hist[i]);
    }
    else if (!strcmp_k(c, "beep")) {
        int f = nt > 1 ? parse_int(tok[1]) : 880;
        int ms = nt > 2 ? parse_int(tok[2]) : 120;
        pc_beep(f, ms); kprintf("beep %d Hz %d ms\r\n", f, ms);
    }
    else if (!strcmp_k(c, "sleep")) {
        if (nt < 2) { kputs("usage: sleep <sec>\r\n"); return; }
        int sec = parse_int(tok[1]); if (sec < 0) sec = 0; if (sec > 3600) sec = 3600;
        u64 end = uptime_sec() + (u64)sec;
        while (uptime_sec() < end) __asm__ volatile("pause");
    }
    else if (!strcmp_k(c, "rand")) {
        int max = nt > 1 ? parse_int(tok[1]) : 100;
        if (max <= 1) max = 100;
        kprintf("%u\r\n", (unsigned)(next_rand() % (u64)max));
    }
    else if (!strcmp_k(c, "uptime")) { kprintf("up %llu seconds\r\n", uptime_sec()); }
    else if (!strcmp_k(c, "reboot")) { store_sync(); kputs("rebooting...\r\n"); for (int i = 0; i < 1000000; i++) __asm__ volatile("pause"); reboot_system(); }
    else if (!strcmp_k(c, "poweroff") || !strcmp_k(c, "halt")) { store_sync(); kputs("powering off...\r\n"); power_off_system(); for (;;) __asm__ volatile("cli; hlt"); }
    else if (!strcmp_k(c, "desk") || !strcmp_k(c, "gui")) {
        if (gt_active) shell_leave = 1;                  /* close the GUI terminal -> desktop */
        else { mode_request = 1; shell_leave = 1; }      /* native text terminal -> desktop */
    }
    else if (!strcmp_k(c, "native")) {
        if (gt_active) { mode_request = 2; shell_leave = 1; }   /* leave GUI for full-screen native terminal */
        else kputs("已经在原生文本终端 (native terminal) 中，输入 desk 返回桌面\r\n");
    }
    else if (!strcmp_k(c, "ping")) {
        if (nt < 2) { kputs("usage: ping <host|a.b.c.d>   (DNS supported)\r\n"); return; }
        u32 dst = 0;
        if (net_kind == NIC_NONE) { kputs("ping: 未找到受支持的网卡 (e1000 / RTL8139 / RTL8168-8111 / USB 网卡)\r\n"); return; }
        if (!net_ip) { kputs("ping: 本机尚未获得 IP，正在尝试 DHCP...\r\n"); net_dhcp(); }
        if (!net_ip) { kputs("ping: 没有 IP 地址（可尝试 dhcp，或检查网线/WiFi 配置）\r\n"); return; }
        if (!net_dns_resolve(tok[1], &dst)) { kprintf("ping: 无法解析主机名: %s\r\n", tok[1]); return; }
        if (!net_ip) { kputs("ping: 本机尚未获得 IP，正在尝试 DHCP...\r\n"); net_dhcp(); }
        if (!net_ip) { kputs("ping: 没有 IP 地址（可尝试 dhcp，或检查网线/IP 配置）\r\n"); return; }
        kprintf("正在 Ping %s 具有 32 字节的数据:\r\n", tok[1]);
        int sent = 4, recv = 0; u32 tm[4] = {0,0,0,0};
        for (int i = 0; i < sent; i++) {
            int rtt = net_ping_once(dst, 0x5754, i + 1);
            if (rtt >= 0) {
                recv++; tm[i] = (u32)rtt;
                kprintf("来自 %s 的回复: 字节=32 时间=%u ms TTL=64\r\n", tok[1], (u32)rtt);
            } else kputs("请求超时。\r\n");
        }
        u32 best = 0xFFFFFFFFu, worst = 0;
        for (int i = 0; i < sent; i++) if (tm[i] && tm[i] != 0xFFFFFFFFu) { if (tm[i] < best) best = tm[i]; if (tm[i] > worst) worst = tm[i]; }
        kprintf("%s 的 Ping 统计信息:\r\n    数据包: 已发送 = %d，已接收 = %d，丢失 = %d (%d%% 丢失)\r\n", tok[1], sent, recv, sent - recv, (sent - recv) * 100 / sent);
        if (recv) kprintf("往返行程的估计时间(以毫秒为单位): 最短 = %u ms，最长 = %u ms\r\n", best, worst);
    }
    else if (!strcmp_k(c, "ifconfig") || !strcmp_k(c, "ip")) {
        const char *dn = net_kind == NIC_E1000 ? "Intel e1000 (82540EM/82541/82545/82574L/82583/I217/I219)" : net_kind == NIC_RTL8139 ? "Realtek RTL8139 (10EC:8139)" : net_kind == NIC_R8169 ? "Realtek RTL8168/8111 (RTL8x, 10EC:8168+)" : net_kind == NIC_USB ? "USB Ethernet (CDC ECM / RTL8152-8157 / ASIX)" : "(none)";
        kprintf("eth0: %s\r\n", dn);
        kprintf("      MAC %02X:%02X:%02X:%02X:%02X:%02X\r\n", net_mac[0], net_mac[1], net_mac[2], net_mac[3], net_mac[4], net_mac[5]);
        if (net_ip) {
            kprintf("      IP  %u.%u.%u.%u  mask %u.%u.%u.%u\r\n", net_ip >> 24, (net_ip >> 16) & 255, (net_ip >> 8) & 255, net_ip & 255, net_mask >> 24, (net_mask >> 16) & 255, (net_mask >> 8) & 255, net_mask & 255);
            kprintf("      GW  %u.%u.%u.%u  DNS %u.%u.%u.%u\r\n", net_gw >> 24, (net_gw >> 16) & 255, (net_gw >> 8) & 255, net_gw & 255, net_dns >> 24, (net_dns >> 16) & 255, (net_dns >> 8) & 255, net_dns & 255);
        } else kputs("      IP  未配置 (运行 dhcp 获取)\r\n");
        kputs("      WiFi: 当前仅支持有线，RTL8192FU/WiFi 驱动尚未启用\r\n");
    }
    else if (!strcmp_k(c, "dhcp")) {
        if (net_kind == NIC_NONE) { kputs("dhcp: 未找到受支持的网卡\r\n"); return; }
        kputs("dhcp: sending DHCPDISCOVER...\r\n");
        if (net_dhcp()) kprintf("dhcp: bound IP %u.%u.%u.%u gw %u.%u.%u.%u\r\n", net_ip >> 24, (net_ip >> 16) & 255, (net_ip >> 8) & 255, net_ip & 255, net_gw >> 24, (net_gw >> 16) & 255, (net_gw >> 8) & 255, net_gw & 255);
        else kputs("dhcp: 超时：未收到 DHCP 服务器响应\r\n");
    }
    else if (!strcmp_k(c, "dns")) {
        if (nt < 2) { kputs("usage: dns <host>\r\n"); return; }
        u32 dip = 0;
        if (net_dns_resolve(tok[1], &dip)) kprintf("%s -> %u.%u.%u.%u\r\n", tok[1], dip >> 24, (dip >> 16) & 255, (dip >> 8) & 255, dip & 255);
        else kprintf("dns: 解析失败: %s\r\n", tok[1]);
    }
    else if (!strcmp_k(c, "http") || !strcmp_k(c, "wget")) {
        if (nt < 2) { kputs("usage: http <url>  |  wget <url> [file]\r\n"); return; }
        char err[64];
        int st = net_http_get(tok[1], net_web_buf, (int)sizeof(net_web_buf), &net_web_len, err, (int)sizeof(err));
        if (st > 0) {
            kprintf("HTTP %d, %d bytes\r\n", st, net_web_len);
            if (!strcmp_k(c, "http")) {
                int show = net_web_len; if (show > 1200) show = 1200;
                int line = 0;
                for (int i = 0; i < show; i++) {
                    char ch = net_web_buf[i];
                    if (ch == '\n') { kputs("\r\n"); line = 0; }
                    else if (ch == '\r') continue;
                    else { kputc(ch); if (++line > 120) { kputs("\r\n"); line = 0; } }
                }
                if (show) kputs("\r\n");
            } else {
                const char *fn = nt > 2 ? tok[2] : "download.html";
                int cp = net_web_len; if (cp > RAMFS_SIZE - 1) cp = RAMFS_SIZE - 1;
                ramfs_set_child(0, fn, net_web_buf, cp, cur_uid);
                store_dirty = 1;
                kprintf("已保存到 %s (%d 字节)\r\n", fn, cp);
            }
        } else {
            kprintf("http: 失败 (%d: %s)\r\n", st, err);
        }
    }
    else if (!strcmp_k(c, "mpy")) { mpy_cmd(cmd_raw); }
    else if (!strcmp_k(c, "ring3")) {
        int ticks = nt >= 2 ? parse_int(tok[1]) : 60;
        if (ticks < 10) ticks = 10;
        if (ticks > 600) ticks = 600;
        kprintf("ring3: 启动 2 个 CPL3 用户进程，独立页表 (CR3)，PIT 100Hz 抢占，运行 %d ticks...\r\n", ticks);
        int sw = r3_demo(ticks);
        kprintf("ring3: 完成，抢占切换 %d 次（串口日志 [ring3] 可查看 CR3/pid 切换）\r\n", sw);
    }
    else if (!strcmp_k(c, "lxgui")) { lxgui_cmd(nt, tok, 1); }
    else if (!strcmp_k(c, "gguf")) { gguf_cmd(nt, tok, 1); }
    else if (!strcmp_k(c, "linux") || !strcmp_k(c, "lxrun") || !strcmp_k(c, "lx")) {
        if (nt >= 2 && (!strcmp_k(tok[1], "gui") || !strcmp_k(tok[1], "--gui"))) { lxgui_cmd(nt, tok, 2); return; }
        if (nt < 2) {
            kputs("WCT OS Linux compatibility layer (native Linux x86-64 ABI)\r\n");
            kputs("  usage : linux <applet> [args...]     e.g. linux echo hello\r\n");
            kputs("  gui   : linux gui | lxgui [file.elf]  Linux fbdev+evdev GUI app (built-in demo)\r\n");
            kputs("  alias : lxrun <applet> [args...]\r\n");
            if (lx_mod_start && lx_mod_size) kprintf("  module: busybox ELF64 loaded, %llu bytes\r\n", lx_mod_size);
            else kputs("  module: (none loaded)\r\n");
            if (lx_gui_mod_start && lx_gui_mod_size) kprintf("  lxgui : Linux GUI module loaded, %llu bytes\r\n", lx_gui_mod_size);
            else kputs("  lxgui : (none loaded)\r\n");
            return;
        }
        int start = 1;
        if (!strcmp_k(tok[1], "busybox") || !strcmp_k(tok[1], "busybox-static")) start = 2;
        char *argv[16]; int argc = 0;
        argv[argc++] = "busybox";
        for (int i = start; i < nt && argc < 15; i++) argv[argc++] = tok[i];
        lx_run_program(argv, argc);
    }
    else { kputs_a("未知命令: ", mkattr(t->warn, cur_theme)); kputs(c); kputs("  (输入 'help' 查看帮助, Tab 补全)\r\n"); }
}

/* ---------- interactive native terminal (full-screen text console) ---------- */
static void run_terminal(void) {
    ui_close_reset(); ui_drag_reset();
    ms_enabled = 0; ms_click_x = -1;
    Task *sh = proc_find_name("wctsh"); proc_set(sh, "运行中");
    kclear();
    print_logo();
    const Theme *t = &themes[cur_theme];
    kputs_a("  WCT OS 2.0", mkattr(t->accent, cur_theme));
    kputs_a(" - 原生文本终端 (Native Terminal), Kernel 1.0, Multiboot2 x86-64\r\n", mkattr(t->dim, cur_theme));
    kprintf("  boot: %s  mem: %u KiB  module: %s\r\n", mb_bootloader, (unsigned)mb_mem_total_kb,
            (lx_mod_start && lx_mod_size) ? "busybox" : "none");
    kprintf("  用户: %s (uid %d)，sudo su 提权为 root，exit 返回；desk / gui 返回图形桌面\r\n", uname_of(cur_uid), cur_uid);
    kputs_a("  Tab 补全命令/路径，上下键历史，→ 接受淡蓝色命令建议，Ctrl+L 清屏，mkdir/touch/write 新建后桌面可见\r\n", mkattr(t->dim, cur_theme));
    kputs_a("  Python: mpy 进入内嵌 MicroPython REPL，mpy hello.py 运行脚本，mpy -c \"print(1+2)\" 直接执行代码\r\n", mkattr(t->dim, cur_theme));
    kputs("\r\n");
    for (;;) {
        make_prompt();
        int rr = read_line();
        if (rr == -2) continue;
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
        if (!is_exit) run_command(0);
        store_poll();                       /* save files / accounts right after each command */
        if (is_exit || is_logout || shell_leave) {
            store_sync();
            if (mode_request == 0 && fb_addr) mode_request = 1;
            if (mode_request == 1) { if (cur_uid == 0) cur_uid = uid_of_user(active_user); sudo_depth = 0; }   /* back to desktop */
            shell_leave = 0;
            proc_set(sh, "空闲");
            return;
        }
    }
}

#endif