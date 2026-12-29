/* WCT-OS 2.0 nano-like terminal text editor for the `edit` / `nano` command.
 * Full-screen editor that works in both the GUI terminal (gterm) and the native
 * framebuffer text console (uses the same kputc/kclear output path). */
#ifndef WCT_NANO_H
#define WCT_NANO_H

#define NANO_CAP (RAMFS_SIZE - 1)

static char nano_buf[RAMFS_SIZE + 1];
static int nano_len, nano_pos, nano_fi, nano_top, nano_hscroll, nano_dirty, nano_ro;
static char nano_msg[96];
static int nano_modal;      /* 0 edit, 1 save-as prompt, 2 search prompt, 3 exit confirm, 4 help */
static char nano_prompt[96];
static int nano_plen, nano_pcur;
static char nano_cut[RAMFS_SIZE + 2];
static int nano_cut_len, nano_cut_valid;
static int nano_quit, nano_close_req, nano_saved_any;

static void nano_scopy(char *d, const char *s, int cap) {
    int i = 0;
    while (s[i] && i < cap - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}
static void nano_scat(char *d, int cap, const char *s) {
    int i = 0; while (d[i]) i++;
    while (*s && i < cap - 1) d[i++] = *s++;
    d[i] = 0;
}
static void nano_scat_int(char *d, int cap, int v) {
    char t[16]; int n = 0;
    if (v < 0) { nano_scat(d, cap, "-"); v = -v; }
    if (!v) t[n++] = '0';
    while (v > 0) { t[n++] = (char)('0' + v % 10); v /= 10; }
    while (n-- > 0) { char s[2]; s[0] = t[n]; s[1] = 0; nano_scat(d, cap, s); }
}
static void nano_setmsg(const char *s) { nano_scopy(nano_msg, s, sizeof(nano_msg)); }

/* byte index helpers (UTF-8 aware for cursor movement) */
static int nano_prev_pos(int p) {
    if (p <= 0) return 0;
    p--;
    while (p > 0 && ((u8)nano_buf[p] & 0xC0) == 0x80) p--;
    return p;
}
static int nano_next_pos(int p) {
    if (p >= nano_len) return nano_len;
    p++;
    while (p < nano_len && ((u8)nano_buf[p] & 0xC0) == 0x80) p++;
    return p;
}
static int nano_lstart_at(int p) {
    if (p < 0) p = 0; if (p > nano_len) p = nano_len;
    while (p > 0 && nano_buf[p - 1] != '\n') p--;
    return p;
}
static int nano_lend_at(int p) {
    if (p < 0) p = 0; if (p > nano_len) p = nano_len;
    while (p < nano_len && nano_buf[p] != '\n') p++;
    return p;
}
static int nano_line_of(int p) {
    int ln = 0;
    for (int i = 0; i < p && i < nano_len; i++) if (nano_buf[i] == '\n') ln++;
    return ln;
}
static int nano_lines(void) {
    int n = 1;
    for (int i = 0; i < nano_len; i++) if (nano_buf[i] == '\n') n++;
    return n;
}
static int nano_line_start_n(int ln) {
    int p = 0;
    while (ln > 0 && p < nano_len) {
        if (nano_buf[p] == '\n') ln--;
        p++;
    }
    return p;
}
static int nano_cp_cells(int cp) { return cp < 0x80 ? 1 : 2; }
static int nano_vcol(int ls, int p) {
    int col = 0, i = ls;
    while (i < p && i < nano_len) {
        const char *q = nano_buf + i; int adv;
        int cp = g_u8_next(&q);
        adv = (int)(q - (nano_buf + i)); if (adv < 1) adv = 1;
        if (cp == '\t') col += 4 - (col % 4);
        else if (cp >= 32) col += nano_cp_cells(cp);
        i += adv;
    }
    return col;
}
static int nano_pos_at_col(int ls, int le, int target) {
    int col = 0, i = ls;
    while (i < le) {
        const char *q = nano_buf + i; int adv;
        int cp = g_u8_next(&q);
        adv = (int)(q - (nano_buf + i)); if (adv < 1) adv = 1;
        int w = (cp == '\t') ? (4 - (col % 4)) : nano_cp_cells(cp);
        if (w < 1) w = 1;
        if (col + w > target) return i;
        i += adv; col += w;
    }
    return le;
}

/* editing primitives */
static void nano_insert_bytes(const char *s, int n) {
    if (n <= 0) return;
    if (nano_ro) { nano_setmsg("只读文件：属于 root（sudo 后编辑）"); return; }
    if (nano_len + n > NANO_CAP) { nano_setmsg("文件已满（ramfs 单文件上限 1023 字节）"); return; }
    for (int i = nano_len; i >= nano_pos; i--) nano_buf[i + n] = nano_buf[i];
    for (int i = 0; i < n; i++) nano_buf[nano_pos + i] = s[i];
    nano_len += n; nano_pos += n; nano_dirty = 1; nano_saved_any = 0; nano_msg[0] = 0;
}
static void nano_insert_ch(char ch) { nano_insert_bytes(&ch, 1); }
static void nano_del_range(int at, int n) {
    if (nano_ro) { nano_setmsg("只读文件：属于 root（sudo 后编辑）"); return; }
    if (at < 0 || at >= nano_len || n <= 0) return;
    if (at + n > nano_len) n = nano_len - at;
    for (int i = at; i + n <= nano_len; i++) nano_buf[i] = nano_buf[i + n];
    nano_len -= n; nano_dirty = 1; nano_saved_any = 0; nano_msg[0] = 0;
}
static void nano_backspace(void) {
    if (nano_pos <= 0) return;
    int pp = nano_prev_pos(nano_pos);
    if (nano_ro) { nano_setmsg("只读文件：属于 root（sudo 后编辑）"); return; }
    nano_del_range(pp, nano_pos - pp);
    nano_pos = pp;
}
static void nano_del_at(void) {
    if (nano_pos >= nano_len) return;
    int np = nano_next_pos(nano_pos);
    if (nano_ro) { nano_setmsg("只读文件：属于 root（sudo 后编辑）"); return; }
    nano_del_range(nano_pos, np - nano_pos);
}

static void nano_load(int fi) {
    nano_len = 0;
    if (fi >= 0 && fi < ramfs_n && !ramfs[fi].is_dir) {
        int n = ramfs[fi].size;
        if (n > NANO_CAP) n = NANO_CAP;
        if (n < 0) n = 0;
        for (int i = 0; i < n; i++) {
            char ch = ramfs[fi].data[i];
            if (ch == '\r') continue;
            if (nano_len < NANO_CAP) nano_buf[nano_len++] = ch;
        }
    }
    nano_buf[nano_len] = 0;
    nano_pos = 0; nano_top = 0; nano_hscroll = 0; nano_dirty = 0; nano_saved_any = 0;
    nano_ro = !ramfs_can_mod(fi);
    nano_msg[0] = 0;
}

static int nano_write_fi(int fi) {
    if (fi < 0 || fi >= ramfs_n || ramfs[fi].is_dir) { nano_setmsg("写入失败：无效文件"); return 0; }
    if (!ramfs_can_mod(fi)) { nano_setmsg("写入失败：只读文件（属于 root，sudo 后编辑）"); return 0; }
    for (int i = 0; i < nano_len; i++) ramfs[fi].data[i] = nano_buf[i];
    ramfs[fi].data[nano_len] = 0;
    ramfs[fi].size = nano_len;
    ramfs[fi].is_dir = 0;
    nano_fi = fi; nano_ro = 0; nano_dirty = 0; nano_saved_any = 1;
    char m[96]; nano_scopy(m, "已写入 ", sizeof(m));
    nano_scat(m, sizeof(m), ramfs[fi].name);
    nano_scat(m, sizeof(m), " (");
    nano_scat_int(m, sizeof(m), nano_len);
    nano_scat(m, sizeof(m), " 字节)");
    nano_setmsg(m);
    return 1;
}

static void nano_do_save(void) {
    if (nano_write_fi(nano_fi)) store_poll();
}

static void nano_trim_prompt(char *out, int cap) {
    int a = 0, b = nano_plen;
    while (a < b && (nano_prompt[a] == ' ' || nano_prompt[a] == '\t')) a++;
    while (b > a && (nano_prompt[b - 1] == ' ' || nano_prompt[b - 1] == '\t')) b--;
    int k = 0;
    for (int i = a; i < b && k < cap - 1; i++) out[k++] = nano_prompt[i];
    out[k] = 0;
}

static void nano_do_saveas(void) {
    char path[96];
    nano_trim_prompt(path, sizeof(path));
    if (!path[0]) {
        if (nano_fi >= 0 && nano_fi < ramfs_n) nano_scopy(path, ramfs[nano_fi].name, sizeof(path));
    }
    if (!path[0]) { nano_setmsg("另存失败：文件名为空"); return; }
    int fi2 = ramfs_resolve(cwd, path);
    if (fi2 >= 0) {
        if (ramfs[fi2].is_dir) { nano_setmsg("另存失败：目标是一个目录"); return; }
        if (!ramfs_can_mod(fi2)) { nano_setmsg("另存失败：目标只读（root 属主）"); return; }
    } else {
        int par; char base[RAMFS_NAME];
        if (!ramfs_split(cwd, path, &par, base, sizeof(base))) { nano_setmsg("另存失败：路径无效或父目录不存在"); return; }
        fi2 = ramfs_create_child(par, base, cur_uid);
        if (fi2 < 0) { nano_setmsg("另存失败：无法创建文件（ramfs 已满或同名目录）"); return; }
    }
    if (nano_write_fi(fi2)) store_poll();
}

static void nano_find_next(const char *pat) {
    int pl = 0; while (pat[pl] && pl < 88) pl++;
    if (!pl) { nano_msg[0] = 0; return; }
    if (pl > nano_len) { nano_setmsg("未找到匹配文本"); return; }
    int total = nano_len;
    for (int off = 1; off <= total; off++) {
        int idx = (nano_pos + off) % total;
        if (idx + pl > total) continue;
        int ok = 1;
        for (int j = 0; j < pl; j++) if (nano_buf[idx + j] != pat[j]) { ok = 0; break; }
        if (ok) {
            nano_pos = idx;
            nano_setmsg("已找到匹配文本（^W 继续查找）");
            return;
        }
    }
    nano_setmsg("未找到匹配文本");
}

static void nano_cut_line(void) {
    if (nano_ro) { nano_setmsg("只读文件：属于 root（sudo 后编辑）"); return; }
    int ls = nano_lstart_at(nano_pos), le = nano_lend_at(nano_pos);
    int has_nl = (le < nano_len);
    int clen = le - ls;
    if (clen > NANO_CAP) clen = NANO_CAP;
    int k = 0;
    if (!has_nl && ls > 0) nano_cut[k++] = '\n';
    for (int i = 0; i < clen && k < NANO_CAP + 1; i++) nano_cut[k++] = nano_buf[ls + i];
    if (has_nl && k < NANO_CAP + 1) nano_cut[k++] = '\n';
    nano_cut[k] = 0; nano_cut_len = k; nano_cut_valid = 1;
    int rstart = ls, rend = has_nl ? le + 1 : le;
    if (!has_nl && ls > 0) { rstart = ls - 1; rend = nano_len; }
    nano_del_range(rstart, rend - rstart);
    if (nano_pos > rstart) nano_pos = rstart;
    if (nano_pos > nano_len) nano_pos = nano_len;
    nano_setmsg("已剪切当前行（^U 粘贴）");
}
static void nano_paste(void) {
    if (!nano_cut_valid || nano_cut_len <= 0) { nano_setmsg("剪贴板为空（先用 ^K 剪切一行）"); return; }
    nano_insert_bytes(nano_cut, nano_cut_len);
    nano_setmsg("已粘贴剪切的行");
}

/* prompt line editing (save-as / search) */
static void nano_prompt_init(const char *s) {
    nano_plen = 0;
    if (s) while (s[nano_plen] && nano_plen < 88) { nano_prompt[nano_plen] = s[nano_plen]; nano_plen++; }
    nano_prompt[nano_plen] = 0;
    nano_pcur = nano_plen;
}
static void nano_prompt_ins(char ch) {
    if (nano_plen >= 86) return;
    for (int i = nano_plen; i >= nano_pcur; i--) nano_prompt[i + 1] = nano_prompt[i];
    nano_prompt[nano_pcur] = ch; nano_plen++; nano_pcur++;
}
static void nano_prompt_back(void) {
    if (nano_pcur <= 0) return;
    for (int i = nano_pcur - 1; i < nano_plen; i++) nano_prompt[i] = nano_prompt[i + 1];
    nano_plen--; nano_pcur--;
}
static void nano_prompt_del(void) {
    if (nano_pcur >= nano_plen) return;
    for (int i = nano_pcur; i < nano_plen; i++) nano_prompt[i] = nano_prompt[i + 1];
    nano_plen--;
}
static int nano_prompt_cells_prefix(int upto) {
    int col = 0, i = 0;
    while (i < upto && i < nano_plen) {
        const char *q = nano_prompt + i; int adv;
        int cp = g_u8_next(&q);
        adv = (int)(q - (nano_prompt + i)); if (adv < 1) adv = 1;
        if (i + adv > upto) break;
        col += nano_cp_cells(cp);
        i += adv;
    }
    return col;
}

static void nano_request_exit(int close_req) {
    if (nano_dirty) {
        nano_modal = 3;
        nano_close_req = close_req;
    } else {
        nano_close_req = close_req;
        nano_quit = 1;
    }
}

/* rendering helpers */
static int nano_print_clip(const char *s, int maxcells) {
    int col = 0; const char *p = s;
    while (*p && col < maxcells) {
        if (*p == '\n' || *p == '\r') { p++; continue; }
        const char *q = p;
        int cp = g_u8_next(&q);
        int w = nano_cp_cells(cp);
        if (col + w > maxcells) break;
        while (p < q) kputc(*p++);
        col += w;
    }
    return col;
}
static void nano_draw_segment(int ls, int le, int hs, int width) {
    int col = 0, i = ls;
    while (i < le) {
        const char *p = nano_buf + i, *q = p; int adv;
        int cp = g_u8_next(&q);
        adv = (int)(q - p); if (adv < 1) adv = 1;
        if (i + adv > le) break;
        if (cp == '\r') { i += adv; continue; }
        int w;
        if (cp == '\t') w = 4 - (col % 4);
        else if (cp < 32) w = 1;
        else w = nano_cp_cells(cp);
        if (col >= hs + width) break;
        if (col >= hs && col + w <= hs + width) {
            if (cp == '\t') { for (int j = 0; j < w; j++) kputc(' '); }
            else if (cp < 32 && cp != '\t') kputc('?');
            else { const char *r = p; while (r < q) kputc(*r++); }
        } else if (col < hs && col + w > hs) {
            int endc = col + w; if (endc > hs + width) endc = hs + width;
            for (int c = hs; c < endc; c++) kputc(' ');
        }
        col += w; i += adv;
    }
}
static const char *nano_help_lines[] = {
    "WCT nano 2.0 - 终端文本编辑器（取代旧的图形 edit 命令）",
    "",
    "  ^S  或 F2      保存当前文件",
    "  ^O             另存为 / 写出到指定路径",
    "  ^X             退出（有未保存修改时询问 Y/N/C）",
    "  ^G  或 F1      显示 / 关闭本帮助",
    "  ^K             剪切当前行       ^U  粘贴已剪切的行",
    "  ^W             向后搜索文本（循环查找，^W 可继续下一个）",
    "  ^C             取消当前提示 / 清除状态消息",
    "  方向键         移动光标（上下行按视觉列对齐，左右按字符）",
    "  Home / End     行首 / 行尾     Del  删除光标处字符",
    "  Backspace      删除前一个字符   Enter  换行",
    "  Tab            插入制表符（显示为 4 列空格）",
    "",
    "  只读文件（root 属主）可以查看和移动光标，修改需 sudo 后编辑。",
    "  按任意键返回编辑。",
};
static void nano_draw_help(int viewrows, int vieww) {
    int n = (int)(sizeof(nano_help_lines) / sizeof(nano_help_lines[0]));
    for (int r = 0; r < viewrows; r++) {
        if (r < n) nano_print_clip(nano_help_lines[r], vieww);
        kputc('\n');
    }
}

static void nano_place_cursor(int row, int col, char ch, u8 attr, int cols, int rows) {
    if (row < 0) row = 0; if (row >= rows) row = rows - 1;
    if (col < 0) col = 0; if (col >= cols) col = cols - 1;
    if (gt_active) {
        /* remove the cursor left at the end of the last printed line before moving it */
        if (gt_pcx >= 0 && gt_pcx < gt_cols && gt_pcy >= 0 && gt_pcy < gt_rows) gt_render_cell(gt_pcy, gt_pcx);
        gt_cx = col; gt_cy = row; gt_pcx = -1; gt_pcy = -1;
        gt_suppress = 0;
        gt_cursor_draw();
    } else if (fb_addr) {
        con_cur_x = col; con_cur_y = row;
        con_cur_ch = (ch == 0) ? ' ' : (u8)ch;
        con_cur_attr = attr; con_cur_armed = 1; con_cur_on = 0;
        con_cur_paint(1);
    } else {
        cx = col; cy = row; vga_cursor();
    }
}

static void nano_redraw(void) {
    const Theme *t = &themes[cur_theme];
    u8 ac = mkattr(t->accent, cur_theme), dm = mkattr(t->dim, cur_theme);
    u8 fg = mkattr(t->fg, cur_theme), okc = mkattr(t->ok, cur_theme), wc = mkattr(t->warn, cur_theme);
    int cols = gt_active ? gt_cols : (fb_addr ? fb_cols : VGA_W);
    int rows = gt_active ? gt_rows : (fb_addr ? fb_rows : VGA_H);
    if (cols < 24) cols = 24;
    if (rows < 10) rows = 10;
    int vieww = cols - 1;
    int viewrows = rows - 4;
    if (viewrows < 1) viewrows = 1;

    int cl = nano_line_of(nano_pos);
    int ls = nano_lstart_at(nano_pos), le = nano_lend_at(nano_pos);
    int ccol = nano_vcol(ls, nano_pos);
    int total = nano_lines();
    if (cl < nano_top) nano_top = cl;
    if (cl >= nano_top + viewrows) nano_top = cl - viewrows + 1;
    if (nano_top > total - 1) nano_top = total - 1;
    if (nano_top < 0) nano_top = 0;
    if (ccol < nano_hscroll) nano_hscroll = ccol;
    if (ccol >= nano_hscroll + vieww) nano_hscroll = ccol - vieww + 1;
    if (nano_hscroll < 0) nano_hscroll = 0;

    kclear();
    /* header row */
    char hdr[120];
    nano_scopy(hdr, "  WCT nano 2.0   ", sizeof(hdr));
    if (nano_fi >= 0 && nano_fi < ramfs_n) nano_scat(hdr, sizeof(hdr), ramfs[nano_fi].name);
    if (nano_ro) nano_scat(hdr, sizeof(hdr), "   [只读]");
    else if (nano_dirty) nano_scat(hdr, sizeof(hdr), "   [已修改]");
    else nano_scat(hdr, sizeof(hdr), "   [已保存]");
    cur_attr = ac;
    nano_print_clip(hdr, vieww);
    kputc('\n');
    cur_attr = dm;
    for (int i = 0; i < vieww; i++) kputc('-');
    kputc('\n');

    int cur_line_row = -1, cur_col_scr = 0;
    char cur_ch = ' ';
    if (nano_modal == 4) {
        cur_attr = fg;
        nano_draw_help(viewrows, vieww);
    } else {
        for (int r = 0; r < viewrows; r++) {
            int ln = nano_top + r;
            if (ln < total) {
                int lstart = nano_line_start_n(ln);
                int lend = nano_lend_at(lstart);
                if (ln == cl) cur_attr = fg; else cur_attr = fg;
                nano_draw_segment(lstart, lend, nano_hscroll, vieww);
                if (ln == cl) {
                    cur_line_row = 2 + r;
                    cur_col_scr = ccol - nano_hscroll;
                    if (nano_pos < lend) {
                        u8 b = (u8)nano_buf[nano_pos];
                        if (b >= 32 && b < 127 && b != '\t') cur_ch = (char)b;
                        else cur_ch = ' ';
                    } else cur_ch = ' ';
                }
            }
            kputc('\n');
        }
    }

    /* status / prompt / confirm row */
    int status_row = rows - 2, footer_row = rows - 1;
    int prompt_col = 0;
    if (nano_modal == 1) {
        cur_attr = ac;
        nano_print_clip("写出到文件: ", vieww);
        cur_attr = fg;
        nano_print_clip(nano_prompt, vieww);
        prompt_col = 10 + nano_prompt_cells_prefix(nano_pcur);
    } else if (nano_modal == 2) {
        cur_attr = ac;
        nano_print_clip("搜索: ", vieww);
        cur_attr = fg;
        nano_print_clip(nano_prompt, vieww);
        prompt_col = 6 + nano_prompt_cells_prefix(nano_pcur);
    } else if (nano_modal == 3) {
        cur_attr = wc;
        nano_print_clip("未保存修改：Y 保存并退出   N 丢弃修改   C 取消", vieww);
    } else {
        char st[200];
        nano_scopy(st, nano_ro ? "[只读] " : (nano_dirty ? "[已修改] " : "[已保存] "), sizeof(st));
        if (nano_fi >= 0 && nano_fi < ramfs_n) nano_scat(st, sizeof(st), ramfs[nano_fi].name);
        nano_scat(st, sizeof(st), "  |  行 ");
        nano_scat_int(st, sizeof(st), cl + 1);
        nano_scat(st, sizeof(st), "/");
        nano_scat_int(st, sizeof(st), total);
        nano_scat(st, sizeof(st), "  列 ");
        nano_scat_int(st, sizeof(st), ccol + 1);
        nano_scat(st, sizeof(st), "  ");
        nano_scat_int(st, sizeof(st), nano_len);
        nano_scat(st, sizeof(st), " 字节");
        if (nano_msg[0]) { nano_scat(st, sizeof(st), "  "); nano_scat(st, sizeof(st), nano_msg); }
        cur_attr = dm;
        nano_print_clip(st, vieww);
    }
    kputc('\n');
    cur_attr = ac;
    nano_print_clip("^S 保存  ^O 另存  ^X 退出  ^G 帮助  ^K 剪切  ^U 粘贴  ^W 搜索", vieww);

    if (nano_modal == 1 || nano_modal == 2) {
        int pc = prompt_col; if (pc > vieww - 1) pc = vieww - 1;
        nano_place_cursor(status_row, pc, ' ', fg, cols, rows);
    } else if (nano_modal == 0 && cur_line_row >= 0) {
        int cc = cur_col_scr; if (cc < 0) cc = 0; if (cc > vieww - 1) cc = vieww - 1;
        nano_place_cursor(cur_line_row, cc, cur_ch, fg, cols, rows);
    } else {
        nano_place_cursor(status_row, 0, ' ', fg, cols, rows);
    }
    (void)footer_row;
}

static void nano_edit_key(int c) {
    nano_msg[0] = 0;
    if (c == 19 || c == K_F2) { nano_do_save(); return; }
    if (c == 15) { nano_modal = 1; nano_prompt_init((nano_fi >= 0 && nano_fi < ramfs_n) ? ramfs[nano_fi].name : ""); return; }
    if (c == 24) { nano_request_exit(0); return; }
    if (c == 7 || c == K_F1) { nano_modal = 4; return; }
    if (c == 11) { nano_cut_line(); return; }
    if (c == 21) { nano_paste(); return; }
    if (c == 23) { nano_modal = 2; nano_prompt_init(""); return; }
    if (c == 3) {
        char m[72]; nano_scopy(m, "行 ", sizeof(m)); nano_scat_int(m, sizeof(m), nano_line_of(nano_pos) + 1);
        nano_scat(m, sizeof(m), " / "); nano_scat_int(m, sizeof(m), nano_lines());
        nano_scat(m, sizeof(m), "  列 "); nano_scat_int(m, sizeof(m), nano_vcol(nano_lstart_at(nano_pos), nano_pos) + 1);
        nano_setmsg(m);
        return;
    }
    if (c == 27) { nano_msg[0] = 0; return; }
    if (c == '\r') c = '\n';
    if (c == '\n') { nano_insert_ch('\n'); return; }
    if (c == '\t') { nano_insert_ch('\t'); return; }
    if (c == '\b') { nano_backspace(); return; }
    if (c == K_DEL) { nano_del_at(); return; }
    if (c == K_LEFT) { nano_pos = nano_prev_pos(nano_pos); return; }
    if (c == K_RIGHT) { nano_pos = nano_next_pos(nano_pos); return; }
    if (c == K_HOME) { nano_pos = nano_lstart_at(nano_pos); return; }
    if (c == K_END) { nano_pos = nano_lend_at(nano_pos); return; }
    if (c == K_UP || c == K_DOWN) {
        int ls0 = nano_lstart_at(nano_pos);
        int target_col = nano_vcol(ls0, nano_pos);
        if (c == K_UP) {
            if (ls0 <= 0) { nano_pos = 0; return; }
            int prev_start = nano_lstart_at(ls0 - 1);
            int prev_end = ls0 - 1;
            nano_pos = nano_pos_at_col(prev_start, prev_end, target_col);
        } else {
            int le0 = nano_lend_at(nano_pos);
            if (le0 >= nano_len) { nano_pos = le0; return; }
            int next_start = le0 + 1;
            int next_end = nano_lend_at(next_start);
            nano_pos = nano_pos_at_col(next_start, next_end, target_col);
        }
        return;
    }
    if (c >= 32 && c < 256 && c != 127) { nano_insert_ch((char)c); return; }
}

static void nano_prompt_key(int c, int which) {
    nano_msg[0] = 0;
    if (c == 27 || c == 3) { nano_modal = 0; nano_msg[0] = 0; return; }
    if (c == '\r') c = '\n';
    if (c == '\n') {
        if (which == 1) { nano_modal = 0; nano_do_saveas(); }
        else {
            char pat[96]; nano_trim_prompt(pat, sizeof(pat));
            nano_modal = 0; nano_msg[0] = 0;
            nano_find_next(pat);
        }
        return;
    }
    if (c == '\b') { nano_prompt_back(); return; }
    if (c == K_DEL) { nano_prompt_del(); return; }
    if (c == K_LEFT) { if (nano_pcur > 0) nano_pcur--; return; }
    if (c == K_RIGHT) { if (nano_pcur < nano_plen) nano_pcur++; return; }
    if (c == K_HOME) { nano_pcur = 0; return; }
    if (c == K_END) { nano_pcur = nano_plen; return; }
    if (c >= 32 && c < 256 && c != 127) { nano_prompt_ins((char)c); return; }
}

static void nano_confirm_key(int c) {
    if (c == 'y' || c == 'Y') {
        if (nano_write_fi(nano_fi)) { store_poll(); nano_modal = 0; nano_quit = 1; }
        else nano_modal = 0;
    } else if (c == 'n' || c == 'N') {
        nano_dirty = 0; nano_modal = 0; nano_quit = 1;
    } else if (c == 'c' || c == 'C' || c == 27 || c == 3) {
        nano_modal = 0; nano_close_req = 0; nano_msg[0] = 0;
    }
}

static int nano_run(int fi) {
    nano_fi = fi;
    nano_cut_len = 0; nano_cut_valid = 0;
    nano_modal = 0; nano_quit = 0; nano_close_req = 0;
    nano_load(fi);
    if (nano_ro) nano_setmsg("只读：属于 root（sudo 后编辑）");
    nano_redraw();
    while (!nano_quit) {
        int c = ui_get_event();
        if (c == EV_CLICK) {
            if (ui_close_hit(ui_click_x, ui_click_y)) { nano_request_exit(1); nano_redraw(); }
            continue;
        }
        if (c == EV_DRAG) {
            if (gt_active) term_widget_redraw();
            nano_redraw();
            continue;
        }
        if (c == EV_RESIZE) {
            if (gt_active) term_apply_geometry();
            nano_redraw();
            continue;
        }
        if (nano_modal == 3) nano_confirm_key(c);
        else if (nano_modal == 4) nano_modal = 0;
        else if (nano_modal == 1) nano_prompt_key(c, 1);
        else if (nano_modal == 2) nano_prompt_key(c, 2);
        else nano_edit_key(c);
        if (!nano_quit) nano_redraw();
    }
    const Theme *t = &themes[cur_theme];
    char em[100];
    if (nano_dirty) nano_scopy(em, "nano: 已放弃修改并退出", sizeof(em));
    else if (nano_saved_any) {
        nano_scopy(em, "nano: 已保存 ", sizeof(em));
        if (nano_fi >= 0 && nano_fi < ramfs_n) nano_scat(em, sizeof(em), ramfs[nano_fi].name);
        nano_scat(em, sizeof(em), " 并退出");
    } else nano_scopy(em, "nano: 已退出（无修改）", sizeof(em));
    if (gt_active) { gt_pcx = -1; gt_pcy = -1; }
    con_cursor_pre();
    kclear();
    cur_attr = mkattr(t->ok, cur_theme);
    nano_print_clip(em, (gt_active ? gt_cols : (fb_addr ? fb_cols : VGA_W)) - 1);
    cur_attr = mkattr(t->fg, cur_theme);
    kputs("\r\n");
    int rc = nano_close_req ? -2 : 0;
    nano_close_req = 0;
    return rc;
}

#endif