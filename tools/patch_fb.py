# -*- coding: utf-8 -*-
import io, os
root = r"H:\wctos\wctos-multicolor-lcs\kernel"
c = io.open(os.path.join(root, "kernel.c"), encoding="utf-8").read()

fb_code = r'''#define VGA_MEM ((volatile u16 *)0xB8000)
#include "font8x16.h"
static u64 fb_addr; static u32 fb_pitch, fb_w, fb_h, fb_bpp; static u8 fb_type; static int fb_cols, fb_rows;
static const u32 vga_rgb[16] = { 0x000000,0xAA0000,0x00AA00,0xAA5500,0x0000AA,0xAA00AA,0x00AAAA,0xAAAAAA,
                                 0x555555,0xFF5555,0x55FF55,0xFFFF55,0x5555FF,0xFF55FF,0x55FFFF,0xFFFFFF };
static void fb_pixel(int x, int y, u32 rgb) {
    if (!fb_addr || x < 0 || y < 0 || (u32)x >= fb_w || (u32)y >= fb_h) return;
    if (fb_bpp == 32) *(volatile u32 *)(fb_addr + (u64)y * fb_pitch + (u64)x * 4) = rgb;
    else if (fb_bpp == 24) { volatile u8 *p = (volatile u8 *)(fb_addr + (u64)y * fb_pitch + (u64)x * 3); p[0] = (u8)rgb; p[1] = (u8)(rgb >> 8); p[2] = (u8)(rgb >> 16); }
    else if (fb_bpp == 16) *(volatile u16 *)(fb_addr + (u64)y * fb_pitch + (u64)x * 2) = (u16)(((rgb >> 19) << 11) | (((rgb >> 10) & 0x3F) << 5) | ((rgb >> 3) & 0x1F));
}
static void fb_fill(int x, int y, int w, int h, u32 rgb) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) fb_pixel(x + i, y + j, rgb); }
static void fb_glyph(int cx, int cy, u8 ch, u8 attr) {
    u32 fg = vga_rgb[attr & 15], bg = vga_rgb[(attr >> 4) & 15];
    if (ch < 32 || ch > 126) ch = ' ';
    const u8 *g = font8x16[ch - 32];
    for (int r = 0; r < 16; r++) { u8 bits = g[r]; for (int c = 0; c < 8; c++) fb_pixel(cx * 8 + c, cy * 16 + r, (bits & (0x80 >> c)) ? fg : bg); }
}
static void fb_scroll(void) {
    if (!fb_addr) return;
    u64 lin = 16ULL * fb_pitch, bytes = (u64)fb_pitch * fb_h;
    volatile u8 *p = (volatile u8 *)fb_addr;
    for (u64 i = 0; i + lin < bytes; i++) p[i] = p[i + lin];
    fb_fill(0, (int)fb_h - 16, (int)fb_w, 16, vga_rgb[(cur_attr >> 4) & 15]);
}
'''
assert c.count("#define VGA_MEM ((volatile u16 *)0xB8000)") == 1
c = c.replace("#define VGA_MEM ((volatile u16 *)0xB8000)", fb_code)

a = "static void vga_cursor(void) {\n    int pos = cy * VGA_W + cx;"
assert a in c
c = c.replace(a, "static void vga_cursor(void) {\n    if (fb_addr) return;\n    int pos = cy * VGA_W + cx;")

a = "static void kclear(void) {\n    u16 a = mkattr(themes[cur_theme].fg, cur_theme);"
assert a in c
c = c.replace(a, a + "\n    if (fb_addr) { fb_fill(0, 0, (int)fb_w, (int)fb_h, vga_rgb[(a >> 4) & 15]); cx = cy = 0; cur_attr = (u8)a; return; }")

a = "void kputc(char ch) {\n    if (ch == '\\n') { cx = 0; cy++; }"
assert a in c
fbputc = r'''void kputc(char ch) {
    if (fb_addr) {
        if (ch == '\n') { cx = 0; cy++; }
        else if (ch == '\r') { cx = 0; }
        else if (ch == '\b') { if (cx > 0) cx--; else if (cy > 0) { cy--; cx = fb_cols - 1; } fb_glyph(cx, cy, ' ', cur_attr); return; }
        else if (ch == '\t') { for (int i = 0; i < 4; i++) kputc(' '); return; }
        else { fb_glyph(cx, cy, (u8)ch, cur_attr); cx++; if (cx >= fb_cols) { cx = 0; cy++; } }
        if (cy >= fb_rows) { fb_scroll(); cy = fb_rows - 1; }
        return;
    }
    if (ch == '\n') { cx = 0; cy++; }'''
c = c.replace(a, fbputc)

a = "                } else if (type == 4) {\n                    mb_mem_total_kb = 1024ULL + *(u32 *)(p + off + 12);\n                }"
assert a in c
c = c.replace(a, a + """
                else if (type == 8) {
                    fb_addr = *(u64 *)(p + off + 8);
                    fb_pitch = *(u32 *)(p + off + 16);
                    fb_w = *(u32 *)(p + off + 20);
                    fb_h = *(u32 *)(p + off + 24);
                    fb_bpp = *(u8 *)(p + off + 28);
                    fb_type = *(u8 *)(p + off + 32);
                    fb_cols = (int)(fb_w / 8); fb_rows = (int)(fb_h / 16);
                    if (fb_w < 320 || fb_h < 200 || fb_pitch < fb_w * (fb_bpp / 8)) { fb_addr = 0; fb_cols = fb_rows = 0; }
                }""")

a = "    vga_mode3();\n    idt_setup();"
assert a in c
c = c.replace(a, "    if (!fb_addr) vga_mode3();\n    idt_setup();")
io.open(os.path.join(root, "kernel.c"), "w", encoding="utf-8", newline="\n").write(c)

b = io.open(os.path.join(root, "boot.S"), encoding="utf-8").read()
old = "    .align 8\n    .word 0, 0\n    .long 8\nmb2_end:"
assert old in b
b = b.replace(old, "    .align 8\n    .word 5, 0\n    .long 20\n    .long 1024, 768, 32\n    .align 8\n    .word 0, 0\n    .long 8\nmb2_end:")
io.open(os.path.join(root, "boot.S"), "w", encoding="utf-8", newline="\n").write(b)
print("patched OK")