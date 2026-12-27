/* WCT-OS 2.0 in-window terminal emulator (gterm): 2D cell grid rendered in true color.
 * When gt_active is set, kputc()/kclear() are routed here so the whole shell works inside the GUI window.
 * Supports double-width CJK cells: gt_wcp[r][c] = codepoint for the left half, 0xFFFF marks the right half. */
#ifndef WCT_GTERM_H
#define WCT_GTERM_H

#define GT_MAXR 64
#define GT_MAXC 240
static int gt_active;
static int gt_cols, gt_rows, gt_cx, gt_cy;
static int gt_ox, gt_oy;
static int gt_pcx = -1, gt_pcy = -1;
static u32 gt_bg, gt_fg = 0xEEEEEC;
static int gt_suppress;      /* suppress cursor painting while ghost suggestion is printed */
static char gt_ch[GT_MAXR][GT_MAXC];
static u32 gt_col[GT_MAXR][GT_MAXC];
static u16 gt_wcp[GT_MAXR][GT_MAXC];

/* Ubuntu Tango-inspired colours for VGA attribute codes */
static u32 gt_vga_rgb(u8 c) {
    switch (c & 15) {
    case 0:  return gt_bg;
    case 1:  return 0xEF2929;
    case 2:  return 0x8AE234;
    case 3:  return 0xFCE94F;
    case 4:  return 0x729FCF;
    case 5:  return 0xAD7FA8;
    case 6:  return 0x34E2E2;
    case 7:  return 0xEEEEEC;
    case 8:  return 0x8C8C8C;
    case 9:  return 0xEF2929;
    case 10: return 0x8AE234;
    case 11: return 0x729FCF;
    case 12: return 0x729FCF;
    case 13: return 0xAD7FA8;
    case 14: return 0xFCE94F;
    case 15: return 0xFFFFFF;
    }
    return gt_fg;
}
static void gt_render_cell(int r, int c) {
    int x = gt_ox + c * 8, y = gt_oy + r * 16;
    u16 w = gt_wcp[r][c];
    if (w == 0xFFFF) {            /* right half of a wide glyph: repaint the whole glyph via its left half */
        if (c > 0 && gt_wcp[r][c - 1] != 0 && gt_wcp[r][c - 1] != 0xFFFF) { gt_render_cell(r, c - 1); return; }
        fb_fill(x, y, 8, 16, gt_bg); return;
    }
    if (w != 0) {
        fb_fill(x, y, 16, 16, gt_bg);
        g_wide16(x, y, (int)w, gt_col[r][c]);
        return;
    }
    char ch = gt_ch[r][c];
    fb_fill(x, y, 8, 16, gt_bg);
    if (ch != ' ') g_char(x, y, (u8)ch, gt_col[r][c]);
}
static void gt_cursor_draw(void) {
    if (gt_suppress) return;
    if (gt_pcx >= 0 && gt_pcx < gt_cols && (gt_pcx != gt_cx || gt_pcy != gt_cy)) gt_render_cell(gt_pcy, gt_pcx);
    if (gt_cy >= 0 && gt_cy < gt_rows && gt_cx >= 0 && gt_cx < gt_cols) {
        int c = gt_cx;
        if (gt_wcp[gt_cy][c] == 0xFFFF && c > 0) c--;
        int x = gt_ox + c * 8, y = gt_oy + gt_cy * 16;
        if (gt_wcp[gt_cy][c] != 0) {
            fb_fill(x, y, 16, 16, 0xDEDEDE);
            g_wide16(x, y, (int)gt_wcp[gt_cy][c], gt_bg);
        } else {
            fb_fill(x, y, 8, 16, 0xDEDEDE);
            char ch = gt_ch[gt_cy][c];
            if (ch != ' ') g_char(x, y, (u8)ch, gt_bg);
        }
    }
    gt_pcx = gt_cx; gt_pcy = gt_cy;
}
static void gt_clear(void) {
    for (int r = 0; r < gt_rows; r++)
        for (int c = 0; c < gt_cols; c++) { gt_ch[r][c] = ' '; gt_col[r][c] = gt_fg; gt_wcp[r][c] = 0; }
    gt_cx = 0; gt_cy = 0; gt_pcx = -1; gt_pcy = -1;
    fb_fill(gt_ox, gt_oy, gt_cols * 8, gt_rows * 16, gt_bg);
}
static void gt_render_all(void) {
    fb_fill(gt_ox, gt_oy, gt_cols * 8, gt_rows * 16, gt_bg);
    for (int r = 0; r < gt_rows; r++)
        for (int c = 0; c < gt_cols; c++) {
            u16 w = gt_wcp[r][c];
            if (w == 0xFFFF) continue;
            if (w != 0) g_wide16(gt_ox + c * 8, gt_oy + r * 16, (int)w, gt_col[r][c]);
            else if (gt_ch[r][c] != ' ') g_char(gt_ox + c * 8, gt_oy + r * 16, (u8)gt_ch[r][c], gt_col[r][c]);
        }
    gt_pcx = -1; gt_pcy = -1;
    gt_cursor_draw();
}
static void gt_resize(int cols, int rows, int ox, int oy, u32 bg) {
    if (cols < 1) cols = 1;
    if (cols > GT_MAXC) cols = GT_MAXC;
    if (rows < 1) rows = 1;
    if (rows > GT_MAXR) rows = GT_MAXR;
    int oc = gt_cols, orows = gt_rows;
    /* clear cells that become newly visible; stale hidden cells never reappear */
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++)
            if (r >= orows || c >= oc) { gt_ch[r][c] = ' '; gt_col[r][c] = gt_fg; gt_wcp[r][c] = 0; }
    gt_cols = cols; gt_rows = rows; gt_ox = ox; gt_oy = oy; gt_bg = bg;
    if (gt_cx >= cols) gt_cx = cols - 1;
    if (gt_cy >= rows) gt_cy = rows - 1;
    if (gt_cx < 0) gt_cx = 0;
    if (gt_cy < 0) gt_cy = 0;
    gt_pcx = -1; gt_pcy = -1;
    gt_render_all();
}
static void gt_scroll(void) {
    for (int r = 1; r < gt_rows; r++)
        for (int c = 0; c < gt_cols; c++) { gt_ch[r - 1][c] = gt_ch[r][c]; gt_col[r - 1][c] = gt_col[r][c]; gt_wcp[r - 1][c] = gt_wcp[r][c]; }
    for (int c = 0; c < gt_cols; c++) { gt_ch[gt_rows - 1][c] = ' '; gt_col[gt_rows - 1][c] = gt_fg; gt_wcp[gt_rows - 1][c] = 0; }
    gt_cy = gt_rows - 1;
    gt_render_all();
}
/* unlink any wide glyph covering cell (r,c) */
static void gt_unlink(int r, int c) {
    if (c < 0 || c >= gt_cols) return;
    u16 w = gt_wcp[r][c];
    if (w == 0xFFFF) { gt_wcp[r][c - 1] = 0; gt_ch[r][c - 1] = ' '; }
    else if (w != 0) { gt_wcp[r][c] = 0; if (c + 1 < gt_cols) gt_wcp[r][c + 1] = 0; }
}
static void gt_putc(char ch) {
    if (ch == '\n') { gt_cx = 0; gt_cy++; }
    else if (ch == '\r') { gt_cx = 0; }
    else if (ch == '\b') {
        if (gt_cx > 0) {
            gt_cx--;
            gt_unlink(gt_cy, gt_cx);
            gt_ch[gt_cy][gt_cx] = ' '; gt_col[gt_cy][gt_cx] = gt_fg; gt_render_cell(gt_cy, gt_cx);
        }
    } else if (ch == '\t') {
        for (int i = 0; i < 4; i++) gt_putc(' ');
        return;
    } else {
        if (gt_cx >= gt_cols) { gt_cx = 0; gt_cy++; }
        if (gt_cy >= gt_rows) gt_scroll();
        gt_unlink(gt_cy, gt_cx);
        gt_ch[gt_cy][gt_cx] = ch;
        gt_col[gt_cy][gt_cx] = gt_vga_rgb(cur_attr & 15);
        gt_render_cell(gt_cy, gt_cx);
        gt_cx++;
        if (gt_cx >= gt_cols) { gt_cx = 0; gt_cy++; }
    }
    while (gt_cy >= gt_rows) gt_scroll();
    gt_cursor_draw();
}
/* wide (CJK) character cell: occupies two columns */
static void gt_put_cp(int cp) {
    if (gt_cx + 2 > gt_cols) { gt_cx = 0; gt_cy++; if (gt_cy >= gt_rows) gt_scroll(); }
    gt_unlink(gt_cy, gt_cx);
    gt_unlink(gt_cy, gt_cx + 1);
    u32 col = gt_vga_rgb(cur_attr & 15);
    gt_wcp[gt_cy][gt_cx] = (u16)cp; gt_ch[gt_cy][gt_cx] = ' '; gt_col[gt_cy][gt_cx] = col;
    gt_wcp[gt_cy][gt_cx + 1] = 0xFFFF; gt_ch[gt_cy][gt_cx + 1] = ' '; gt_col[gt_cy][gt_cx + 1] = col;
    gt_render_cell(gt_cy, gt_cx);
    gt_cx += 2;
    if (gt_cx >= gt_cols) { gt_cx = 0; gt_cy++; }
    while (gt_cy >= gt_rows) gt_scroll();
    gt_cursor_draw();
}
/* blink the block cursor: show=1 paints it, show=0 restores the cell underneath */
static void gt_blink(int show) {
    if (show) {
        if (gt_pcx < 0 && gt_cy >= 0 && gt_cy < gt_rows && gt_cx >= 0 && gt_cx < gt_cols) { gt_pcx = -1; gt_pcy = -1; gt_cursor_draw(); }
    } else {
        if (gt_pcx >= 0 && gt_pcx < gt_cols && gt_pcy >= 0 && gt_pcy < gt_rows) { gt_render_cell(gt_pcy, gt_pcx); gt_pcx = -1; }
    }
}
static void gt_init(int cols, int rows, int ox, int oy, u32 bg) {
    gt_cols = cols > GT_MAXC ? GT_MAXC : cols;
    gt_rows = rows > GT_MAXR ? GT_MAXR : rows;
    gt_ox = ox; gt_oy = oy; gt_bg = bg;
    gt_clear();
}

#endif