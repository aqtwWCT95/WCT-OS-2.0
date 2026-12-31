/* WCT-OS native kernel — multiboot2, freestanding, VGA text + PS/2 keyboard,
 * 10 color themes including rainbow, native Linux ABI layer (lxrun).
 * No UEFI firmware calls are used anywhere. */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
typedef long long i64; typedef unsigned long long size_t_k;
#include <stdarg.h>

#define VGA_W 80
#define VGA_H 25
#define VGA_MEM ((volatile u16 *)0xB8000)
#include "font8x16.h"
static u8 cur_attr;
static void boot_status(const char *s);   /* early framebuffer boot progress (defined below) */
static u64 fb_addr; static u32 fb_pitch, fb_w, fb_h, fb_bpp; static u8 fb_type; static int fb_cols, fb_rows;
/* physical framebuffer mode + logical UI scaling (UI stays a comfortable size on any real monitor) */
static u32 fb_pw, fb_ph, fb_sx, fb_sy;
static u8 fb_rpos = 16, fb_gpos = 8, fb_bpos = 0, fb_rsz = 8, fb_gsz = 8, fb_bsz = 8;
static int fb_direct_bgrx = 1;
static const u32 vga_rgb[16] = { 0x000000,0xAA0000,0x00AA00,0xAA5500,0x0000AA,0xAA00AA,0x00AAAA,0xAAAAAA,
                                 0x555555,0xFF5555,0x55FF55,0xFFFF55,0x5555FF,0xFF55FF,0x55FFFF,0xFFFFFF };
/* off-screen render target used by the window manager: when rt_buf != 0 all fb_pixel /
 * fb_fill drawing is redirected into that window's own canvas (no clipping artefacts on screen) */
static u32 *rt_buf; static int rt_x, rt_y, rt_w, rt_h;
static void rt_set(u32 *buf, int x, int y, int w, int h) { rt_buf = buf; rt_x = x; rt_y = y; rt_w = w; rt_h = h; }
static void rt_clear(void) { rt_buf = 0; }
/* screen-space dirty-rect clip: only used while compositing a partial region to the framebuffer */
static int fb_clip_on, fb_clip_x0, fb_clip_y0, fb_clip_x1, fb_clip_y1;
static void fb_set_clip(int x, int y, int w, int h) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    int x1 = x + w, y1 = y + h;
    if (x1 > (int)fb_w) x1 = (int)fb_w;
    if (y1 > (int)fb_h) y1 = (int)fb_h;
    if (x1 < x) x1 = x;
    if (y1 < y) y1 = y;
    fb_clip_x0 = x; fb_clip_y0 = y; fb_clip_x1 = x1; fb_clip_y1 = y1; fb_clip_on = 1;
}
static void fb_clear_clip(void) { fb_clip_on = 0; }
static void fb_clip_bounds(int *x0, int *y0, int *x1, int *y1) {
    if (fb_clip_on) { *x0 = fb_clip_x0; *y0 = fb_clip_y0; *x1 = fb_clip_x1; *y1 = fb_clip_y1; }
    else { *x0 = 0; *y0 = 0; *x1 = (int)fb_w; *y1 = (int)fb_h; }
}
static inline u32 fb_mapx(u32 x) { return (u32)(((u64)x * fb_sx) >> 16); }
static inline u32 fb_mapy(u32 y) { return (u32)(((u64)y * fb_sy) >> 16); }
static inline u32 fb_pack(u32 rgb) {
    if (fb_direct_bgrx) return rgb;
    u32 r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
    if (fb_rsz < 8) r >>= (8 - fb_rsz);
    if (fb_gsz < 8) g >>= (8 - fb_gsz);
    if (fb_bsz < 8) b >>= (8 - fb_bsz);
    return ((r & ((1u << fb_rsz) - 1)) << fb_rpos) |
           ((g & ((1u << fb_gsz) - 1)) << fb_gpos) |
           ((b & ((1u << fb_bsz) - 1)) << fb_bpos);
}
static inline void fb_phys_fill(u32 x0, u32 y0, u32 x1, u32 y1, u32 pix) {
    if (!fb_addr) return;
    if (x1 > fb_pw) x1 = fb_pw;
    if (y1 > fb_ph) y1 = fb_ph;
    if (x0 >= x1 || y0 >= y1) return;
    if (fb_bpp == 32) {
        for (u32 y = y0; y < y1; y++) {
            volatile u32 *row = (volatile u32 *)(fb_addr + (u64)y * fb_pitch);
            for (u32 x = x0; x < x1; x++) row[x] = pix;
        }
    } else if (fb_bpp == 24) {
        for (u32 y = y0; y < y1; y++) {
            volatile u8 *p = (volatile u8 *)(fb_addr + (u64)y * fb_pitch + (u64)x0 * 3);
            for (u32 x = x0; x < x1; x++) { p[0] = (u8)pix; p[1] = (u8)(pix >> 8); p[2] = (u8)(pix >> 16); p += 3; }
        }
    } else if (fb_bpp == 16) {
        for (u32 y = y0; y < y1; y++) {
            volatile u16 *row = (volatile u16 *)(fb_addr + (u64)y * fb_pitch);
            for (u32 x = x0; x < x1; x++) row[x] = (u16)pix;
        }
    }
}
static void fb_pixel(int x, int y, u32 rgb) {
    if (rt_buf) {
        int lx = x - rt_x, ly = y - rt_y;
        if (lx >= 0 && ly >= 0 && lx < rt_w && ly < rt_h) rt_buf[ly * rt_w + lx] = rgb;
        return;
    }
    if (fb_clip_on && (x < fb_clip_x0 || y < fb_clip_y0 || x >= fb_clip_x1 || y >= fb_clip_y1)) return;
    if (!fb_addr || x < 0 || y < 0 || (u32)x >= fb_w || (u32)y >= fb_h) return;
    u32 x0 = fb_mapx((u32)x), x1 = fb_mapx((u32)x + 1);
    u32 y0 = fb_mapy((u32)y), y1 = fb_mapy((u32)y + 1);
    if (x1 <= x0) x1 = x0 + 1;
    if (y1 <= y0) y1 = y0 + 1;
    fb_phys_fill(x0, y0, x1, y1, fb_pack(rgb));
}
static u32 fb_getpx(int x, int y) {
    if (rt_buf) {
        int lx = x - rt_x, ly = y - rt_y;
        if (lx >= 0 && ly >= 0 && lx < rt_w && ly < rt_h) return rt_buf[ly * rt_w + lx];
    }
    if (!fb_addr || x < 0 || y < 0 || (u32)x >= fb_w || (u32)y >= fb_h) return 0;
    u32 px = fb_mapx((u32)x), py = fb_mapy((u32)y);
    if (px >= fb_pw) px = fb_pw - 1;
    if (py >= fb_ph) py = fb_ph - 1;
    u32 v = 0;
    if (fb_bpp == 32) v = *(volatile u32 *)(fb_addr + (u64)py * fb_pitch + (u64)px * 4);
    else if (fb_bpp == 24) { volatile u8 *p = (volatile u8 *)(fb_addr + (u64)py * fb_pitch + (u64)px * 3); v = (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16); }
    else if (fb_bpp == 16) v = *(volatile u16 *)(fb_addr + (u64)py * fb_pitch + (u64)px * 2);
    if (fb_direct_bgrx) return v & 0xFFFFFF;
    u32 r = (v >> fb_rpos) & ((1u << fb_rsz) - 1);
    u32 g = (v >> fb_gpos) & ((1u << fb_gsz) - 1);
    u32 b = (v >> fb_bpos) & ((1u << fb_bsz) - 1);
    if (fb_rsz < 8) r = (r << (8 - fb_rsz)) | (r >> (2 * fb_rsz - 8));
    if (fb_gsz < 8) g = (g << (8 - fb_gsz)) | (g >> (2 * fb_gsz - 8));
    if (fb_bsz < 8) b = (b << (8 - fb_bsz)) | (b >> (2 * fb_bsz - 8));
    return ((r & 255) << 16) | ((g & 255) << 8) | (b & 255);
}
static void fb_fill(int x, int y, int w, int h, u32 rgb) {
    if (w <= 0 || h <= 0) return;
    if (rt_buf) {
        int x0 = x - rt_x, y0 = y - rt_y, x1 = x0 + w, y1 = y0 + h;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > rt_w) x1 = rt_w;
        if (y1 > rt_h) y1 = rt_h;
        for (int j = y0; j < y1; j++) { u32 *row = rt_buf + j * rt_w; for (int i = x0; i < x1; i++) row[i] = rgb; }
        return;
    }
    if (!fb_addr) return;
    if (fb_clip_on) {
        if (x < fb_clip_x0) { w -= fb_clip_x0 - x; x = fb_clip_x0; }
        if (y < fb_clip_y0) { h -= fb_clip_y0 - y; y = fb_clip_y0; }
        if (x + w > fb_clip_x1) w = fb_clip_x1 - x;
        if (y + h > fb_clip_y1) h = fb_clip_y1 - y;
        if (w <= 0 || h <= 0) return;
    }
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)fb_w) w = (int)fb_w - x;
    if (y + h > (int)fb_h) h = (int)fb_h - y;
    if (w <= 0 || h <= 0) return;
    u32 x0 = fb_mapx((u32)x), x1 = fb_mapx((u32)(x + w));
    u32 y0 = fb_mapy((u32)y), y1 = fb_mapy((u32)(y + h));
    if (x1 <= x0) x1 = x0 + 1;
    if (y1 <= y0) y1 = y0 + 1;
    fb_phys_fill(x0, y0, x1, y1, fb_pack(rgb));
}
/* blit an off-screen RGB buffer rectangle to the screen in one pass (double-buffer strip flush) */
static void fb_copy_rect(int x, int y, int w, int h, const u32 *src, int src_stride) {
    if (!fb_addr || w <= 0 || h <= 0) return;
    if (fb_bpp == 32 && fb_direct_bgrx && fb_pw == fb_w && fb_ph == fb_h) {
        for (int j = 0; j < h; j++) {
            int sy = y + j;
            if (sy < 0 || sy >= (int)fb_h) continue;
            int i0 = 0, i1 = w;
            if (x < 0) i0 = -x;
            if (x + w > (int)fb_w) i1 = (int)fb_w - x;
            if (i0 >= i1) continue;
            volatile u32 *dst = (volatile u32 *)(fb_addr + (u64)sy * fb_pitch + (u64)(x + i0) * 4);
            const u32 *s = src + j * src_stride + i0;
            for (int i = 0; i < i1 - i0; i++) dst[i] = s[i];
        }
        __asm__ volatile("mfence" ::: "memory");
        return;
    }
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) fb_pixel(x + i, y + j, src[j * src_stride + i]);
}
static void fb_glyph(int cx, int cy, u8 ch, u8 attr) {
    u32 fg = vga_rgb[attr & 15], bg = vga_rgb[(attr >> 4) & 15];
    if (ch < 32 || ch > 126) ch = ' ';
    const u8 *g = font8x16[ch - 32];
    for (int r = 0; r < 16; r++) { u8 bits = g[r]; for (int c = 0; c < 8; c++) fb_pixel(cx * 8 + c, cy * 16 + r, (bits & (0x80 >> c)) ? fg : bg); }
}
static void fb_scroll(void) {
    if (!fb_addr) return;
    u32 rows = fb_mapy(16);
    if (rows < 1) rows = 1;
    u64 lin = (u64)rows * fb_pitch, bytes = (u64)fb_pitch * fb_ph;
    volatile u8 *p = (volatile u8 *)fb_addr;
    for (u64 i = 0; i + lin < bytes; i++) p[i] = p[i + lin];
    u32 bg = fb_pack(vga_rgb[(cur_attr >> 4) & 15]);
    fb_phys_fill(0, fb_ph - rows, fb_pw, fb_ph, bg);
}


/* Extend the identity map with 2 MiB pages on demand (for real hardware where UEFI
 * places the framebuffer or 64-bit PCIe MMIO BARs above the initial 4 GiB identity
 * window, e.g. xHCI BAR at 32 GiB on q35/OVMF). */
extern u64 pml4[];
static u64 mm_dyn_pages[24][512] __attribute__((aligned(4096)));
static int mm_dyn_n;
static int mm_ensure_mapped(u64 phys, u64 size) {
    if (!phys || !size) return 0;
    u64 start = phys & ~0x1FFFFFULL;
    u64 end = (phys + size + 0x1FFFFFULL) & ~0x1FFFFFULL;
    if (end <= start) end = start + 0x200000ULL;
    u64 *p4 = (u64 *)pml4;
    for (u64 a = start; a < end; a += 0x200000ULL) {
        int i0 = (int)((a >> 39) & 0x1FF);
        int i1 = (int)((a >> 30) & 0x1FF);
        int i2 = (int)((a >> 21) & 0x1FF);
        if (!(p4[i0] & 1u)) {
            if (mm_dyn_n >= 24) return 0;
            u64 *pg = mm_dyn_pages[mm_dyn_n++];
            for (int i = 0; i < 512; i++) pg[i] = 0;
            p4[i0] = ((u64)pg) | 3u;
        }
        u64 *pdptp = (u64 *)(p4[i0] & ~0xFFFULL);
        if (!(pdptp[i1] & 1u)) {
            if (mm_dyn_n >= 24) return 0;
            u64 *pg = mm_dyn_pages[mm_dyn_n++];
            for (int i = 0; i < 512; i++) pg[i] = 0;
            pdptp[i1] = ((u64)pg) | 3u;
        }
        u64 *pd = (u64 *)(pdptp[i1] & ~0xFFFULL);
        if (!(pd[i2] & 1u)) pd[i2] = a | 0x87u;
        __asm__ volatile("invlpg (%0)" ::"r"(a) : "memory");
    }
    return 1;
}
/* Map an MMIO range and force PCD+PWT (uncached) on the covering 2 MiB pages.
 * The boot page tables identity-map the first 4 GiB as write-back; PCIe MMIO BARs
 * below 4 GiB (e.g. Intel PCH xHCI/AHCI) must not be accessed through a WB mapping
 * on real hardware, otherwise register reads/writes can stay in cache. */
static int mm_ensure_uncached(u64 phys, u64 size) {
    if (!mm_ensure_mapped(phys, size)) return 0;
    u64 start = phys & ~0x1FFFFFULL;
    u64 end = (phys + size + 0x1FFFFFULL) & ~0x1FFFFFULL;
    u64 *p4 = (u64 *)pml4;
    for (u64 a = start; a < end; a += 0x200000ULL) {
        int i0 = (int)((a >> 39) & 0x1FF);
        int i1 = (int)((a >> 30) & 0x1FF);
        int i2 = (int)((a >> 21) & 0x1FF);
        if (!(p4[i0] & 1u)) continue;
        u64 *pdptp = (u64 *)(p4[i0] & ~0xFFFULL);
        if (!(pdptp[i1] & 1u)) continue;
        u64 *pd = (u64 *)(pdptp[i1] & ~0xFFFULL);
        pd[i2] = (a & ~0x1FFFFFULL) | 0x9Fu;   /* P|RW|US|PWT|PCD|PS (2MiB, uncached) */
        __asm__ volatile("invlpg (%0)" ::"r"(a) : "memory");
    }
    return 1;
}

/* ---------- port I/O ---------- */
static inline u8 inb(u16 p) { u8 v; __asm__ volatile("inb %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static inline void outb(u16 p, u8 v) { __asm__ volatile("outb %0,%1" ::"a"(v), "Nd"(p)); }
static inline void outw(u16 p, u16 v) { __asm__ volatile("outw %0,%1" ::"a"(v), "Nd"(p)); }
static void ser_c(char c){ outb(0x3F8,c); }
static void ser_s(const char *t){ while(*t) ser_c(*t++); }
static void ser_h(u64 v){ for(int i=60;i>=0;i-=4){ int d=(int)((v>>i)&15); ser_c((char)(d<10?'0'+d:'a'+d-10)); } }

void wrmsr64(u32 msr, u64 val) { __asm__ volatile("wrmsr" ::"c"(msr), "a"((u32)val), "d"((u32)(val >> 32))); }
u64 rdmsr64(u32 msr) { u32 lo, hi; __asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr)); return ((u64)hi << 32) | lo; }
static int strcmp_k(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (int)(u8)*a - (int)(u8)*b; }
static int strlen_k(const char *s) { int n = 0; while (s[n]) n++; return n; }
void *k_memset(void *d, int c, u64 n) { u8 *p = d; while (n--) *p++ = (u8)c; return d; }
static void *k_memcpy(void *d, const void *s, u64 n) { u8 *a = d; const u8 *b = s; while (n--) *a++ = *b++; return d; }
/* freestanding runtime helpers the compiler may emit for struct copies/clears */
void *memcpy(void *d, const void *s, unsigned long long n) { u8 *a = d; const u8 *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, unsigned long long n) { u8 *p = d; while (n--) *p++ = (u8)c; return d; }
void *memmove(void *d, const void *s, unsigned long long n) { u8 *a = d; const u8 *b = s; if (a < b) { while (n--) *a++ = *(u8 *)b++; } else { a += n; b += n; while (n--) *--a = *((u8 *)--b); } return d; }
int memcmp(const void *a, const void *b, unsigned long long n) { const u8 *x = a, *y = b; while (n--) { if (*x != *y) return (int)*x - (int)*y; x++; y++; } return 0; }
#include "pci.h"       /* PCI / PCIe config space, BARs, class-code scan */
#include "proc.h"      /* user accounts, live task table (needs cur_uid for ramfs ownership) */
#include "ring3.h"     /* CPL3 user processes, per-process page tables, PIT preemptive scheduler */
#include "disk.h"      /* AHCI / legacy IDE / xHCI sector IO + GPT partition scan */
#include "ramfs.h"
#include "fat32.h"     /* real FAT32 filesystem: /WCTUSER holds all user files */
#include "gguf.h"      /* GGUF v2/v3 model container reader + tensor directory (AI storage layer) */
#include "store.h"     /* persistent snapshot: ramfs files, accounts, theme, wall paper, icon layout */
#include "gfx.h"
#include "gterm.h"

/* ---------- themes ---------- */
typedef struct { const char *name; u8 bg, fg, accent, dim, ok, warn, rainbow; } Theme;
static const Theme themes[] = {
    { "ubuntu",  0, 7,  13, 8, 10, 14, 0 },
    { "wct",     0, 15, 11, 7, 10, 14, 0 },
    { "matrix",  0, 10, 10, 2, 10, 14, 0 },
    { "amber",   0, 14, 14, 6, 14, 15, 0 },
    { "ice",     0, 11, 15, 7, 11, 14, 0 },
    { "paper",   7, 0,  1,  8, 2,  4,  0 },
    { "rainbow", 0, 15, 13, 8, 10, 14, 1 },
    { "neon",    0, 13, 11, 5, 10, 14, 0 },
    { "sunset",  0, 12, 14, 6, 10, 13, 0 },
    { "candy",   0, 15, 13, 7, 11, 14, 0 },
    { "怀旧主题", 1, 15, 14, 7, 10, 12, 0 },   /* Windows XP "Luna" look: blue title bars, green start button, Bliss wallpaper */
};
#define N_THEMES (int)(sizeof(themes) / sizeof(themes[0]))
#define THEME_XP 10
static int cur_theme = 6; /* rainbow by default */
static int ui_wp;         /* current wallpaper mode (defined here so set_theme can pair XP with its Bliss wallpaper) */
static const u8 rb_cycle[8] = { 12, 14, 10, 11, 9, 13, 15, 12 };
static int rb_pos;

static int theme_find(const char *n) {
    for (int i = 0; i < N_THEMES; i++) if (!strcmp_k(themes[i].name, n)) return i;
    if (!strcmp_k(n, "怀旧") || !strcmp_k(n, "xp") || !strcmp_k(n, "luna") || !strcmp_k(n, "nostalgia")) return THEME_XP;
    return -1;
}
static u8 mkattr(u8 c, int t) { return (u8)((c & 15) | ((themes[t].bg & 7) << 4)); }
static void set_theme(int t) {
    if (t < 0 || t >= N_THEMES) return;
    cur_theme = t; rb_pos = 0; cur_attr = mkattr(themes[t].fg, t);
    /* XP theme is a complete look: switching to it selects the Bliss wallpaper, leaving it restores a normal one */
    if (t == THEME_XP) ui_wp = 3;
    else if (ui_wp == 3) ui_wp = 0;
}
static u8 accent_attr(void) {
    const Theme *th = &themes[cur_theme];
    if (th->rainbow) return mkattr(rb_cycle[(rb_pos++) & 7], cur_theme);
    return mkattr(th->accent, cur_theme);
}

/* ---------- VGA text console ---------- */
static int cx, cy;
static u8 con_u8[4]; static int con_u8n, con_u8need;   /* UTF-8 decoder state for console output */
static void kputc_wide(int cp);
void kputc(char ch);
/* blinking block cursor for the native framebuffer console (armed by shell read_line) */
static int con_cur_armed, con_cur_on, con_cur_x, con_cur_y;
static u8 con_cur_ch, con_cur_attr;
static void con_cursor_pre(void);
static void vga_cursor(void) {
    if (fb_addr) return;
    int pos = cy * VGA_W + cx;
    outb(0x3D4, 0x0F); outb(0x3D5, (u8)(pos & 0xFF));
    outb(0x3D4, 0x0E); outb(0x3D5, (u8)((pos >> 8) & 0xFF));
}
static void vga_scroll(void) {
    for (int r = 1; r < VGA_H; r++)
        for (int c = 0; c < VGA_W; c++) VGA_MEM[(r - 1) * VGA_W + c] = VGA_MEM[r * VGA_W + c];
    u16 blank = (u16)(' ' | (cur_attr << 8));
    for (int c = 0; c < VGA_W; c++) VGA_MEM[(VGA_H - 1) * VGA_W + c] = blank;
    cy = VGA_H - 1;
}
static void kclear(void) {
    u16 a = mkattr(themes[cur_theme].fg, cur_theme);
    con_u8n = 0;
    con_cur_armed = 0; con_cur_on = 0;
    if (gt_active) { cur_attr = (u8)a; cx = cy = 0; gt_clear(); return; }
    if (fb_addr) { fb_fill(0, 0, (int)fb_w, (int)fb_h, vga_rgb[(a >> 4) & 15]); cx = cy = 0; cur_attr = (u8)a; return; }
    u16 blank = (u16)(' ' | (a << 8));
    for (int i = 0; i < VGA_W * VGA_H; i++) VGA_MEM[i] = blank;
    cx = cy = 0; vga_cursor();
    cur_attr = a;
}
static void kputc_wide(int cp) {
    if (gt_active) { gt_put_cp(cp); return; }
    if (fb_addr) {
        u32 fg = vga_rgb[cur_attr & 15], bg = vga_rgb[(cur_attr >> 4) & 15];
        if (cx + 2 > fb_cols) { cx = 0; cy++; }
        if (cy >= fb_rows) { fb_scroll(); cy = fb_rows - 1; }
        fb_fill(cx * 8, cy * 16, 16, 16, bg);
        g_wide16(cx * 8, cy * 16, cp, fg);
        cx += 2;
        if (cx >= fb_cols) { cx = 0; cy++; }
        if (cy >= fb_rows) { fb_scroll(); cy = fb_rows - 1; }
        return;
    }
    kputc('?'); kputc('?');   /* classic VGA text mode has no CJK glyphs */
}
void kputc(char ch) {
    u8 b = (u8)ch;
    if (!gt_active && fb_addr && con_cur_armed) con_cursor_pre();
    if (b >= 0x80) {   /* UTF-8 multi-byte sequence only; ASCII/control never joins a pending sequence */
        if (b < 0xC0) {
            if (con_u8n == 0 || con_u8n >= con_u8need) { con_u8n = 0; return; } /* stray continuation */
            con_u8[con_u8n++] = b;
        } else {
            con_u8need = (b >= 0xF0) ? 4 : (b >= 0xE0) ? 3 : 2;
            con_u8n = 0;
            con_u8[con_u8n++] = b;
        }
        if (con_u8n < con_u8need) return;
        u8 *p = con_u8; int cp = 0;
        if (con_u8need == 2) cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F);
        else if (con_u8need == 3) cp = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
        else cp = ((p[0] & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F);
        con_u8n = 0;
        if (cp >= 0x80) kputc_wide(cp);
        return;
    }
    con_u8n = 0;   /* an ASCII / control char cancels any unfinished sequence */
    if (gt_active) { gt_putc(ch); return; }
    if (fb_addr) {
        if (ch == '\n') { cx = 0; cy++; }
        else if (ch == '\r') { cx = 0; }
        else if (ch == '\b') { if (cx > 0) cx--; else if (cy > 0) { cy--; cx = fb_cols - 1; } fb_glyph(cx, cy, ' ', cur_attr); return; }
        else if (ch == '\t') { for (int i = 0; i < 4; i++) kputc(' '); return; }
        else { fb_glyph(cx, cy, (u8)ch, cur_attr); cx++; if (cx >= fb_cols) { cx = 0; cy++; } }
        if (cy >= fb_rows) { fb_scroll(); cy = fb_rows - 1; }
        return;
    }
    if (ch == '\n') { cx = 0; cy++; }
    else if (ch == '\r') { cx = 0; }
    else if (ch == '\b') { if (cx > 0) cx--; else if (cy > 0) { cy--; cx = VGA_W - 1; } VGA_MEM[cy * VGA_W + cx] = (u16)(' ' | (cur_attr << 8)); }
    else if (ch == '\t') { for (int i = 0; i < 4; i++) kputc(' '); return; }
    else { VGA_MEM[cy * VGA_W + cx] = (u16)((u8)ch | (cur_attr << 8)); cx++; if (cx >= VGA_W) { cx = 0; cy++; } }
    if (cy >= VGA_H) vga_scroll();
    vga_cursor();
}
void kputs(const char *s) { while (*s) kputc(*s++); }
void kputs_a(const char *s, u8 attr) { u8 old = cur_attr; cur_attr = attr; kputs(s); cur_attr = old; }
static void kputs_theme(const char *s, int role) {
    const Theme *t = &themes[cur_theme]; u8 col = t->fg;
    if (role == 1) col = t->accent; else if (role == 2) col = t->dim; else if (role == 3) col = t->ok; else if (role == 4) col = t->warn;
    if (t->rainbow && (role == 1 || role == 3)) {
        while (*s) { cur_attr = (role == 1) ? accent_attr() : mkattr(rb_cycle[(rb_pos++) & 7], cur_theme); kputc(*s++); }
        cur_attr = mkattr(t->fg, cur_theme); return;
    }
    kputs_a(s, mkattr(col, cur_theme));
}
static void kprint_u64(u64 v, int base) {
    char tmp[24]; int n = 0;
    if (!v) tmp[n++] = '0';
    while (v) { int d = (int)(v % (u64)base); tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v /= (u64)base; }
    while (n--) kputc(tmp[n]);
}
static void kprint_u64_pad(u64 v, int base, int width) {
    char tmp[24]; int n = 0;
    if (!v) tmp[n++] = '0';
    while (v) { int d = (int)(v % (u64)base); tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v /= (u64)base; }
    while (n < width && n < 23) tmp[n++] = '0';
    while (n--) kputc(tmp[n]);
}
static int kputs_vis(const char *s) { int w = 0; const char *p = s; while (*p) { int cp = g_u8_next(&p); w += g_uwidth(cp); } kputs(s); return w; }
void kprintf(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    while (*fmt) {
        if (*fmt != '%') { kputc(*fmt++); continue; }
        fmt++;
        int left = 0, zero = 0, width = 0;
        if (*fmt == '-') { left = 1; fmt++; }
        if (*fmt == '0') { zero = 1; fmt++; }
        while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); fmt++; }
        int is_long = 0; while (*fmt == 'l') { is_long++; fmt++; }
        char c = *fmt++;
        if (c == 's') {
            const char *s = va_arg(ap, const char *); if (!s) s = "(null)";
            int w = kputs_vis(s); if (width > w) { int pad = width - w; if (!left) { /* already printed: left pad impossible, keep simple */ } while (pad-- > 0) kputc(' '); }
        }
        else if (c == 'c') { char ch = (char)va_arg(ap, int); kputc(ch); if (width > 1) for (int i = 1; i < width; i++) kputc(' '); }
        else if (c == 'd' || c == 'u' || c == 'x') {
            u64 v; int neg = 0;
            if (c == 'd') { i64 sv = is_long ? va_arg(ap, i64) : (i64)va_arg(ap, int); if (sv < 0) { neg = 1; sv = -sv; } v = (u64)sv; }
            else v = is_long ? va_arg(ap, u64) : (u64)va_arg(ap, unsigned int);
            char tmp[32]; int n = 0;
            if (!v) tmp[n++] = '0';
            while (v) { int d = (int)(v % (c == 'x' ? 16u : 10u)); tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v /= (c == 'x' ? 16u : 10u); }
            int total = n + neg;
            if (!left && !zero && width > total) for (int i = total; i < width; i++) kputc(' ');
            if (neg) kputc('-');
            if (zero && width > total) for (int i = total; i < width; i++) kputc('0');
            while (n--) kputc(tmp[n]);
            if (left && width > total) for (int i = total; i < width; i++) kputc(' ');
        }
        else if (c == 'p') { kputs("0x"); kprint_u64((u64)va_arg(ap, void *), 16); }
        else if (c == '%') kputc('%');
    }
    va_end(ap);
}

/* ---------- native console block cursor (inverse video, blinking in read_line) ---------- */
static void con_cur_paint(int on) {
    if (!fb_addr || gt_active || con_cur_x < 0 || con_cur_y < 0) return;
    u32 fg = vga_rgb[con_cur_attr & 15], bg = vga_rgb[(con_cur_attr >> 4) & 15];
    int x = con_cur_x * 8, y = con_cur_y * 16;
    if (on) { fb_fill(x, y, 8, 16, fg); if (con_cur_ch != ' ' && con_cur_ch) g_char(x, y, con_cur_ch, bg); }
    else { fb_fill(x, y, 8, 16, bg); if (con_cur_ch != ' ' && con_cur_ch) g_char(x, y, con_cur_ch, fg); }
    con_cur_on = on;
}
static void con_cursor_pre(void) {
    if (con_cur_on) con_cur_paint(0);
    con_cur_armed = 0; con_cur_on = 0;
}
/* arm & draw the cursor at the current console cell; ch = character under the cursor */
static void con_cursor_arm(u8 ch, u8 attr) {
    if (!fb_addr || gt_active) return;
    con_cur_x = cx; con_cur_y = cy; con_cur_ch = (ch == 0) ? ' ' : ch; con_cur_attr = attr;
    con_cur_armed = 1; con_cur_on = 0;
    con_cur_paint(1);
}
static void con_cursor_toggle(void) {
    if (!fb_addr || gt_active || !con_cur_armed) return;
    con_cur_paint(!con_cur_on);
}
static int con_blink_sec = -1;

/* ---------- CMOS RTC ---------- */
static u8 cmos_read(u8 reg) { outb(0x70, reg); return inb(0x71); }
static u8 bcd2bin(u8 v) { return (u8)((v & 0x0F) + ((v >> 4) * 10)); }
static void cmos_now(int *Y, int *M, int *D, int *h, int *mi, int *s) {
    for (int tries = 0; tries < 200000 && (cmos_read(0x0A) & 0x80); tries++) {}
    u8 b = cmos_read(0x0B);
    u8 ss = cmos_read(0x00), mm = cmos_read(0x02), hh = cmos_read(0x04), dd = cmos_read(0x07), mo = cmos_read(0x08), yy = cmos_read(0x09);
    if (!(b & 0x04)) { ss = bcd2bin(ss); mm = bcd2bin(mm); hh = (u8)(bcd2bin((u8)(hh & 0x7F)) | (hh & 0x80)); dd = bcd2bin(dd); mo = bcd2bin(mo); yy = bcd2bin(yy); }
    if (!(b & 0x02)) { if (hh & 0x80) hh = (u8)(((hh & 0x7F) + 12) % 24); }
    *Y = 2000 + yy; *M = mo; *D = dd; *h = hh & 0x7F; *mi = mm; *s = ss;
}
static int days_from_civil(int y, int m, int d) {
    y -= m <= 2; int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int)doe - 719468;
}
u64 k_epoch(void) {
    int Y, M, D, h, mi, s; cmos_now(&Y, &M, &D, &h, &mi, &s);
    i64 days = days_from_civil(Y, M, D);
    return (u64)(days * 86400 + h * 3600 + mi * 60 + s);
}

/* ---------- PS/2 keyboard (polled) ---------- */
static const char kbd_lower[0x3A] = {
    0, 27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0, '\\',
    'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0, '*', 0, ' '
};
static const char kbd_upper[0x3A] = {
    0, 27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
    '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~', 0, '|',
    'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0, '*', 0, ' '
};
static int kbd_shift, kbd_ctrl;
static int kbd_wait_in(void) { for (int i = 0; i < 200000; i++) if (!(inb(0x64) & 2)) return 1; return 0; }
static int kbd_wait_out(void) { for (int i = 0; i < 200000; i++) if (inb(0x64) & 1) return 1; return 0; }
static void kbd_init(void) {
    /* mask all PIC IRQs: keyboard is polled, firmware leftovers must not fire */
    outb(0x21, 0xFF); outb(0xA1, 0xFF);
    /* flush pending output bytes */
    for (int i = 0; i < 64 && (inb(0x64) & 1); i++) inb(0x60);
    /* disable keyboard port, read command byte, enable IRQ1 + clock + translation */
    kbd_wait_in(); outb(0x64, 0xAD);
    kbd_wait_in(); outb(0x64, 0x20);
    if (kbd_wait_out()) {
        u8 cb = inb(0x60);
        cb |= 0x43;    /* bit0 = IRQ1 enable, bit1 = IRQ12 (aux/mouse), bit6 = xlate */
        cb &= (u8)~0x30; /* bit4/bit5 = 0: keyboard and aux clocks enabled */
        kbd_wait_in(); outb(0x64, 0x60);
        kbd_wait_in(); outb(0x60, cb);
    }
    kbd_wait_in(); outb(0x64, 0xAE);   /* enable keyboard interface */
    /* enable scanning (0xF4), drain until ACK 0xFA */
    for (int tries = 0; tries < 3; tries++) {
        kbd_wait_in(); outb(0x60, 0xF4);
        if (kbd_wait_out() && inb(0x60) == 0xFA) break;
    }
    for (int i = 0; i < 64 && (inb(0x64) & 1); i++) inb(0x60);
}
/* extended key codes returned by kbd_getc() (normal keys are ASCII 0..127) */
#define K_UP    0x101
#define K_DOWN  0x102
#define K_LEFT  0x103
#define K_RIGHT 0x104
#define K_DEL   0x105
#define K_HOME  0x106
#define K_END   0x107
#define K_F1    0x108
#define K_F2    0x109
#define K_IME_TOGGLE 0x110   /* Ctrl+Space: switch English / Chinese Pinyin */
/* ---------- PS/2 mouse module + unified input queue (polled) ---------- */
#include "mouse.h"
#define KEYQ 32
static int keyq[KEYQ]; static int kqh, kqt, kqn;
static int kbd_e0;
#define EV_CLICK 0x300
#define EV_DRAG  0x301
#define EV_TICK  0x302
#define EV_RESIZE 0x303
static int ui_drag_run(int cx, int cy);   /* defined in widgets.h */
static int ui_click_x, ui_click_y;
static int ime_filter(int k);   /* defined in ime.h below */
static int keyq_push_raw(int k) { if (kqn < KEYQ) { keyq[kqt] = k; kqt = (kqt + 1) % KEYQ; kqn++; return 1; } return 0; }
static void keyq_push(int k) { (void)keyq_push_raw(k); }
static int keyq_pop(void) {
    for (;;) {
        int k = keyq[kqh]; kqh = (kqh + 1) % KEYQ; kqn--;
        int r = ime_filter(k);
        if (r) return r;
        if (kqn) continue;
        return 0;
    }
}
#include "ime.h"
static void kbd_byte(u8 sc) {
    if (sc == 0xE0) { kbd_e0 = 1; return; }
    if (kbd_e0) {
        kbd_e0 = 0;
        if (sc & 0x80) return;
        if (sc == 0x48) keyq_push(K_UP);
        else if (sc == 0x50) keyq_push(K_DOWN);
        else if (sc == 0x4B) keyq_push(K_LEFT);
        else if (sc == 0x4D) keyq_push(K_RIGHT);
        else if (sc == 0x53) keyq_push(K_DEL);
        else if (sc == 0x47) keyq_push(K_HOME);
        else if (sc == 0x4F) keyq_push(K_END);
        else if (sc == 0x1C) keyq_push('\n');
        return;
    }
    if (sc == 0x2A || sc == 0x36) { kbd_shift = 1; return; }
    if (sc == 0xAA || sc == 0xB6) { kbd_shift = 0; return; }
    if (sc == 0x1D) { kbd_ctrl = 1; return; }
    if (sc == 0x9D) { kbd_ctrl = 0; return; }
    if (sc & 0x80) return;
    if (sc == 0x3B) { keyq_push(K_F1); return; }
    if (sc == 0x3C) { keyq_push(K_F2); return; }
    if (sc == 0x38) return; /* alt */
    if (sc == 0x39 && kbd_ctrl) { keyq_push(K_IME_TOGGLE); return; }   /* Ctrl+Space IME toggle */
    if (sc < 0x3A) {
        char c = kbd_shift ? kbd_upper[sc] : kbd_lower[sc];
        if (kbd_ctrl) {
            if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 1);
            else if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 1);
        }
        if (c) keyq_push((unsigned char)c);
    }
}
#include "usb.h"          /* xHCI + USB HID boot keyboard/mouse (USB input on real hardware) */
static void input_poll(void) {
    usb_poll();
    for (int guard = 0; guard < 512; guard++) {
        u8 st = inb(0x64);
        if (!(st & 1)) break;
        u8 d = inb(0x60);
        if (st & 0x20) mouse_byte(d);   /* aux port: mouse packet byte */
        else kbd_byte(d);               /* keyboard scancode */
    }
}
static int kbd_ready(void) { input_poll(); return kqn > 0; }
static int kbd_getc(void) {
    for (;;) {
        input_poll();
        if (kqn) return keyq_pop();
        __asm__ volatile("pause");
    }
}
/* Wait for the next UI event: key code (ASCII or K_*) or EV_CLICK with ui_click_x/y set. */
static int ui_wait_spin;
static void ui_wait_tick(void) {
    if (++ui_wait_spin < 4000) return;
    ui_wait_spin = 0;
    int Y, M, D, h, mi, s; cmos_now(&Y, &M, &D, &h, &mi, &s);
    (void)Y; (void)M; (void)D; (void)h; (void)mi;
    if (con_blink_sec < 0) con_blink_sec = s;
    else if (s != con_blink_sec) { con_blink_sec = s; con_cursor_toggle(); }
}
static int ui_get_event(void) {
    if (wm_active) return wm_yield_event();
    for (;;) {
        input_poll();
        if (kqn) return keyq_pop();
        if (ms_click_x >= 0) {
            int cx = ms_click_x, cy = ms_click_y;
            ms_click_x = -1;
            /* press on a window title bar (not the close button) starts a drag */
            if (ui_drag_hit(cx, cy) && !ui_close_hit(cx, cy)) return ui_drag_run(cx, cy);
            ui_click_x = cx; ui_click_y = cy;
            return EV_CLICK;
        }
        ui_wait_tick();
        __asm__ volatile("pause");
    }
}

/* ---------- multiboot2 info ---------- */
u64 lx_mod_start = 0, lx_mod_end = 0, lx_mod_size = 0;
u64 lx_gui_mod_start = 0, lx_gui_mod_end = 0, lx_gui_mod_size = 0; /* second module: Linux GUI app/demo */
static u32 mb_info_addr;
static int mb_has_info;
static const char *mb_bootloader = "unknown";
static u64 mb_acpi_rsdp;
static u8 mb_acpi_rsdp_copy[36] __attribute__((aligned(16)));
static u64 mb_mem_total_kb;

#define OS_ATTR 0x0F

/* ---------- linux abi layer ---------- */
#include "lxabi.h"
#include "net.h"
#include "net_tcp.h"     /* TCP/UDP/DNS/HTTP client stack */

/* ---------- modular OS parts ---------- */
#include "palette.h"   /* true-color UI palettes per theme */
#include "power.h"     /* ACPI S5 power management */
#include "appstore.h"  /* WCT App Store: HTTP download/install/manage .wctapp packages */
#include "shell.h"     /* wctsh: commands, completion, history, calc */
#include "desktop.h"   /* wallpaper, icons, windows, GUI apps */
#include "mp/mp_port.inc" /* embedded MicroPython runtime (mpy command) */

/* Force classic 80x25 VGA text mode (works after firmware/GRUB left GOP graphics) */
static void vga_mode3(void) {
    static const u8 seq[5] = { 0x03, 0x00, 0x03, 0x00, 0x02 };
    static const u8 crtc[25] = { 0x5F,0x4F,0x50,0x82,0x55,0x81,0xBF,0x1F,0x00,0x4F,0x0D,0x0E,0x00,0x00,0x00,0x00,
                                 0x9C,0x8E,0x8F,0x28,0x1F,0x96,0xB9,0xA3,0xFF };
    static const u8 gc[9] = { 0x00,0x00,0x00,0x00,0x00,0x10,0x0E,0x00,0xFF };
    outw(0x1CE, 4); outw(0x1CF, 0); /* QEMU/Bochs VBE: disable linear mode */
    outb(0x3C2, 0x67); /* misc output: color, 25 lines */
    outb(0x3C4, 0x00); outb(0x3C5, 0x01); /* synchronous reset */
    for (int i = 0; i < 5; i++) { outb(0x3C4, (u8)i); outb(0x3C5, seq[i]); }
    outb(0x3D4, 0x11); outb(0x3D5, inb(0x3D5) & 0x7F); /* unlock CR0-CR7 */
    for (int i = 0; i < 25; i++) { outb(0x3D4, (u8)i); outb(0x3D5, crtc[i]); }
    for (int i = 0; i < 9; i++) { outb(0x3CE, (u8)i); outb(0x3CF, gc[i]); }
    (void)inb(0x3DA);
    for (int i = 0; i < 16; i++) { outb(0x3C0, (u8)(i | 0x20)); outb(0x3C0, (u8)i); }
    outb(0x3C0, 0x20 | 0x11); outb(0x3C0, 0x00); outb(0x3C0, 0x20 | 0x12); outb(0x3C0, 0x0F);
    outb(0x3C0, 0x20 | 0x13); outb(0x3C0, 0x00); outb(0x3C0, 0x20 | 0x14); outb(0x3C0, 0x00);
    outb(0x3C0, 0x20);
}

/* ---------- kernel entry ---------- */
static void fb_setup_layout(void) {
    /* Native 1:1 UI on any framebuffer at least 1024x720 (crisp 1280x720/1366x768/1920x1080 etc.);
     * only smaller panels (e.g. 800x600) use the scaled 1024x768 logical canvas. */
    if (fb_pw >= 1024 && fb_ph >= 720) {
        fb_w = fb_pw;
        fb_h = fb_ph;
    } else if ((u64)fb_pw * 3 >= (u64)fb_ph * 4) {
        fb_h = 768;
        fb_w = (u32)(((u64)fb_pw * 768 + fb_ph / 2) / fb_ph);
        if (fb_w < 1024) fb_w = 1024;
    } else {
        fb_w = 1024;
        fb_h = (u32)(((u64)fb_ph * 1024 + fb_pw / 2) / fb_pw);
        if (fb_h < 768) fb_h = 768;
    }
    fb_sx = (u32)(((u64)fb_pw << 16) / fb_w);
    fb_sy = (u32)(((u64)fb_ph << 16) / fb_h);
    if (fb_sx < 1) fb_sx = 1;
    if (fb_sy < 1) fb_sy = 1;
    fb_cols = (int)(fb_w / 8); fb_rows = (int)(fb_h / 16);
}
static int boot_ui_active, boot_ui_row;
static void boot_text_px(int x, int y, const char *s, u32 fg) {
    for (; *s; s++, x += 16) {
        u8 ch = (u8)*s;
        if (ch < 32 || ch > 126) ch = ' ';
        const u8 *g = font8x16[ch - 32];
        for (int r = 0; r < 16; r++) {
            u8 bits = g[r];
            for (int c = 0; c < 8; c++)
                if (bits & (0x80 >> c)) fb_fill(x + c * 2, y + r * 2, 2, 2, fg);
        }
    }
}
static void boot_screen_begin(void) {
    if (!fb_addr) return;
    rt_buf = 0; fb_clip_on = 0;
    fb_fill(0, 0, (int)fb_w, (int)fb_h, 0x0B1220);
    boot_text_px(48, 40, "WCT OS 2.0", 0x7DD3FC);
    boot_text_px(48, 78, "aqtwWCT95  /  booting...", 0x94A3B8);
    boot_ui_active = 1; boot_ui_row = 0;
}
static void boot_status(const char *s) {
    if (!boot_ui_active || boot_ui_row >= 18) return;
    boot_text_px(48, 132 + boot_ui_row * 28, s, 0xE5E7EB);
    boot_ui_row++;
}
static void boot_screen_end(void) { boot_ui_active = 0; }

static void idt_setup(void) { /* own IDT: install minimal to avoid firmware leftovers */
    static u64 idt[256] __attribute__((aligned(16)));
    static struct { u16 lim; u64 base; } __attribute__((packed)) idtr;
    k_memset(idt, 0, sizeof(idt));
    idtr.lim = sizeof(idt) - 1; idtr.base = (u64)idt;
    __asm__ volatile("lidt %0" ::"m"(idtr));
}
void kernel_main(u64 magic, u64 info) {
    (void)magic; mb_info_addr = (u32)info;
    mb_has_info = 0;
    if (info) {
        u8 *p = (u8 *)info; u32 total = *(u32 *)p;
        if (total > 8 && total < 1024 * 1024) {
            mb_has_info = 1; u32 off = 8;
            while (off < total) {
                u32 type = *(u32 *)(p + off), size = *(u32 *)(p + off + 4);
                if (size < 8) break;
                ser_s("TAG "); ser_h(type); ser_s(" SZ "); ser_h(size); ser_s("\\n");
                if (type == 2) mb_bootloader = (const char *)(p + off + 8);
                else if (type == 3) {
                    u32 ms = *(u32 *)(p + off + 8), me = *(u32 *)(p + off + 12);
                    if (!lx_mod_start) { lx_mod_start = ms; lx_mod_end = me; lx_mod_size = (u64)me - ms; }
                    else if (!lx_gui_mod_start) { lx_gui_mod_start = ms; lx_gui_mod_end = me; lx_gui_mod_size = (u64)me - ms; }
                } else if (type == 4) {
                    mb_mem_total_kb = 1024ULL + *(u32 *)(p + off + 12);
                }
                else if ((type == 14 || type == 15) && size >= 28) {
                    /* ACPI old/new RSDP tags carry a copy of the RSDP structure itself */
                    const u8 *q = p + off + 8;
                    u32 dl = size - 8; if (dl > 36) dl = 36;
                    for (u32 k = 0; k < dl; k++) mb_acpi_rsdp_copy[k] = q[k];
                    mb_acpi_rsdp = (u64)mb_acpi_rsdp_copy;
                }
                else if (type == 8) {
                    u64 addr = *(u64 *)(p + off + 8);
                    u32 pitch = *(u32 *)(p + off + 16);
                    u32 pw = *(u32 *)(p + off + 20), ph = *(u32 *)(p + off + 24);
                    u8 bpp = *(u8 *)(p + off + 28), ft = *(u8 *)(p + off + 29);
                    /* Multiboot2 framebuffer info: colour fields start at +32 (not +32 for type!) */
                    u32 *ci = (u32 *)(p + off + 32);
                    if (ft == 1 && (bpp == 32 || bpp == 24 || bpp == 16) && pw >= 320 && ph >= 200 &&
                        pitch >= pw * (u32)(bpp / 8) && addr) {
                        fb_addr = addr; fb_pitch = pitch; fb_pw = pw; fb_ph = ph; fb_bpp = bpp; fb_type = ft;
                        fb_rpos = (u8)(ci[0] & 255); fb_rsz = (u8)(ci[1] & 255);
                        fb_gpos = (u8)(ci[2] & 255); fb_gsz = (u8)(ci[3] & 255);
                        fb_bpos = (u8)(ci[4] & 255); fb_bsz = (u8)(ci[5] & 255);
                        if (!(fb_rsz >= 1 && fb_rsz <= 8 && fb_gsz >= 1 && fb_gsz <= 8 && fb_bsz >= 1 && fb_bsz <= 8 &&
                              fb_rpos + fb_rsz <= bpp && fb_gpos + fb_gsz <= bpp && fb_bpos + fb_bsz <= bpp)) {
                            fb_rpos = 16; fb_gpos = 8; fb_bpos = 0; fb_rsz = fb_gsz = fb_bsz = 8;
                        }
                        fb_direct_bgrx = (bpp == 32 && fb_rpos == 16 && fb_gpos == 8 && fb_bpos == 0 &&
                                          fb_rsz == 8 && fb_gsz == 8 && fb_bsz == 8);
                        fb_setup_layout();
                    } else {
                        fb_addr = 0; fb_cols = fb_rows = 0;
                    }
                }
                off += (size + 7) & ~7U;
            }
        }
    }
    if (fb_addr) mm_ensure_mapped(fb_addr, (u64)fb_pitch * fb_ph);
    ser_s("FB=" ); ser_h(fb_addr); ser_s(" PHYS="); ser_h(fb_pw); ser_s("x"); ser_h(fb_ph);
    ser_s(" LOGIC="); ser_h(fb_w); ser_s("x"); ser_h(fb_h);
    ser_s(" BPP="); ser_h(fb_bpp); ser_s(" PITCH="); ser_h(fb_pitch);
    ser_s(" RGBPOS="); ser_h(fb_rpos); ser_s(","); ser_h(fb_gpos); ser_s(","); ser_h(fb_bpos); ser_s("\\n");
    if (!fb_addr) vga_mode3();
    boot_screen_begin();
    boot_status("Initializing CPU / input ...");
    idt_setup();
    kbd_init();
    mouse_init();
    ms_enabled = 0;
    boot_status("Scanning PCI / USB (xHCI) ...");
    pc_log_devices();
    boot_status("Bringing up USB xHCI controller ...");
    {
        int uh = usb_init();
        if (uh > 0) {
            ser_s("USB: HID ready\\n");
            boot_status("USB: keyboard / mouse ready");
        } else {
            boot_status("USB: no HID yet (will keep rescanning)");
        }
    }
    set_theme(cur_theme);
    boot_status("Starting userland / filesystem ...");
    proc_init();
    r3_init();          /* runtime GDT/TSS/IDT, PIT 100Hz, CPL3 preemptive process slots */
    ramfs_init();
    boot_epoch = k_epoch();
    ui_wp = 0; desk_sel = 0;
    log_add("WCT OS 2.0 - Kernel 1.0 (native Multiboot2)");
    boot_status("Mounting FAT32 /WCTUSER ...");
    store_boot_load();          /* load FAT32 /WCTUSER + accounts / theme / icon layout from disk if present */
    store_ramfs_seen = store_ramfs_hash();
    power_probe();
    ser_s("STORE: mounted="); ser_h(store_mounted ? 1u : 0u); ser_s("\\n");
    boot_status("Initializing network ...");
    net_init();
    if (net_kind == NIC_NONE) log_add("network: no supported wired NIC found (e1000 / RTL8139 / RTL8168-8111)");
    else if (net_ip) log_add("network: link up, DHCP lease acquired");
    else log_add("network: NIC detected, waiting for configuration (run dhcp)");
    if (store_mounted) log_add("storage: WCTSTORE partition mounted, changes are saved to disk");
    else log_add("storage: no WCTSTORE partition found, running from RAM only");
    log_add("userland: multi-user avatar accounts, default user (uid 1000), root (uid 0), 4 tasks");
    log_add("multi-window desktop + floating dock + Settings + 12 apps (games + paint)");
    /* enable SYSCALL: LSTAR/STAR/EFER.SCE */
    wrmsr64(0xC0000082, (u64)lx_syscall_entry);
    wrmsr64(0xC0000081, ((u64)0x08) << 32);
    wrmsr64(0xC0000080, rdmsr64(0xC0000080) | 1);
    boot_status("Starting desktop ...");
    boot_screen_end();
    /* login screen (skipped on boot while no password is set) -> GUI desktop <-> native text terminal */
    if (!fb_addr) { run_terminal(); for (;;) __asm__ volatile("cli; hlt"); }
    int need_login = accounts_need_login();
    for (;;) {
        if (need_login) {
            int u = login_screen();             /* graphical multi-user avatar login: normal user or root */
            cur_uid = u; sudo_depth = 0;
        } else { cur_uid = uid_of_user(active_user); sudo_depth = 0; }
        mouse_hide(); ms_enabled = 1;
        for (;;) {
            mode_request = 0;
            int r = desktop_loop();             /* 1 = native terminal, 3 = logout / lock */
            mode_request = 0;
            if (r == 3) { need_login = 1; break; }  /* back to login screen */
            run_terminal();                     /* full-screen native terminal; returns on desk/gui/exit */
            if (mode_request == 3) { mode_request = 0; need_login = 1; break; }
            mode_request = 0;
        }
    }
}