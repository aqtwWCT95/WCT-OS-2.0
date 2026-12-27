# -*- coding: utf-8 -*-
import io, os
root = r"H:\wctos\wctos-multicolor-lcs"
p = os.path.join(root, "kernel", "kernel.c")
s = io.open(p, "r", encoding="utf-8", newline="").read()

def rep(old, new):
    global s
    assert old in s, "NOT FOUND: " + old[:60]
    s = s.replace(old, new, 1)

# 1) ver/about strings
rep('kputs_theme("WCT-OS Kernel 1.0 (native multiboot2 kernel)\\r\\n", 3);',
    'kputs_theme("WCT OS 2.0 - Kernel 1.0 (native multiboot2 kernel)\\r\\n", 3);')
rep('kputs("  video   : VGA text 80x25, 10 color themes\\r\\n");',
    'kputs("  video   : 1024x768x32 fb desktop + console, 10 themes\\r\\n");')

# 2) help: add desk command
rep('"  uptime               seconds since boot",',
    '"  desk                 back to the graphical desktop",\n        "  uptime               seconds since boot",')

# 3) insert desktop code before kernel entry
desktop = r'''
/* ---------- graphical desktop ---------- */
static void fb_text(int col, int row, const char *s, u8 attr) {
    for (int i = 0; s[i]; i++) fb_glyph(col + i, row, (u8)s[i], attr);
}
static void draw_about_panel(void) {
    const Theme *t = &themes[cur_theme];
    int x0 = 232, y0 = 176, w = 560, h = 400;
    u8 ta = (u8)(15 | ((t->accent & 15) << 4));
    u8 a = mkattr(t->fg, cur_theme), ac = mkattr(t->accent, cur_theme), dm = mkattr(t->dim, cur_theme);
    fb_fill(x0 - 4, y0 - 4, w + 8, h + 8, vga_rgb[t->accent]);
    fb_fill(x0, y0, w, h, vga_rgb[t->bg]);
    fb_fill(x0, y0, w, 32, vga_rgb[t->accent]);
    fb_text(x0 / 8 + 2, y0 / 16 + 1, "About WCT OS 2.0", ta);
    int c = x0 / 8 + 3, r = y0 / 16 + 4;
    fb_text(c, r, "WCT OS 2.0", ac); r += 2;
    fb_text(c, r, "Kernel  : 1.0 (native Multiboot2 x86-64 kernel)", a); r++;
    fb_text(c, r, "Boot    : GRUB2 -> Multiboot2, not a UEFI application", a); r++;
    fb_text(c, r, "Video   : 1024x768x32 linear framebuffer, 8x16 font", a); r++;
    fb_text(c, r, "Console : 10 color themes, rainbow logo and prompt", a); r++;
    fb_text(c, r, "Input   : PS/2 keyboard, CMOS RTC clock", a); r++;
    fb_text(c, r, "LCS     : native Linux x86-64 ABI (ELF64 + syscalls)", a); r += 2;
    fb_text(c, r, "Press any key to return to the desktop", dm);
}
static void draw_desktop(void) {
    const Theme *t = &themes[cur_theme];
    u32 accent = vga_rgb[t->accent];
    /* wallpaper: vertical blue gradient */
    for (u32 y = 0; y < fb_h; y++) {
        u32 r0 = 8 + (y * 20) / (fb_h ? fb_h : 1);
        u32 g0 = 14 + (y * 36) / (fb_h ? fb_h : 1);
        u32 b0 = 36 + (y * 76) / (fb_h ? fb_h : 1);
        u32 col = (r0 << 16) | (g0 << 8) | b0;
        u32 *row = (u32 *)(fb_addr + (u64)y * fb_pitch);
        for (u32 x = 0; x < fb_w; x++) row[x] = col;
    }
    /* top panel */
    u8 ta = (u8)(15 | ((t->accent & 15) << 4));
    fb_fill(0, 0, (int)fb_w, 40, accent);
    fb_text(2, 1, "WCT OS 2.0", ta);
    fb_text((int)fb_w / 8 - 20, 1, "Kernel 1.0  x86-64", ta);
    /* centered window */
    int x0 = 232, y0 = 144, w = 560, h = 336;
    u8 a = mkattr(t->fg, cur_theme), ac = mkattr(t->accent, cur_theme), dm = mkattr(t->dim, cur_theme);
    fb_fill(x0 - 4, y0 - 4, w + 8, h + 8, accent);
    fb_fill(x0, y0, w, h, vga_rgb[t->bg]);
    fb_fill(x0, y0, w, 32, accent);
    fb_text(x0 / 8 + 2, y0 / 16 + 1, "WCT OS 2.0 Desktop", ta);
    int c = x0 / 8 + 3, r = y0 / 16 + 4;
    fb_text(c, r, "[1] Terminal", ac); fb_text(c + 18, r, "Open the command-line shell", a); r += 2;
    fb_text(c, r, "[2] About", ac);    fb_text(c + 18, r, "System information panel", a); r += 2;
    fb_text(c, r, "[T] Theme", ac);    fb_text(c + 18, r, "Switch color theme (10 themes)", a); r += 3;
    fb_text(c, r, "WCT OS 2.0 / Kernel 1.0 - native Multiboot2 operating system", dm);
    /* footer bar */
    u8 fa = (u8)(15 | ((t->dim & 15) << 4));
    int fr = (int)fb_h / 16 - 1;
    fb_fill(0, (int)fb_h - 24, (int)fb_w, 24, vga_rgb[t->dim]);
    const char *f1 = " WCT OS 2.0  |  Kernel 1.0  |  native Multiboot2 kernel  |  theme: ";
    fb_text(0, fr, f1, fa);
    int fl = 0; while (f1[fl]) fl++;
    fb_text(fl, fr, t->name, fa);
    fb_text((int)fb_w / 8 - 38, fr, "1/Enter: Terminal   T: Theme", fa);
}
static void run_terminal(void) {
    kclear();
    print_logo();
    const Theme *t = &themes[cur_theme];
    kputs_a("  WCT OS 2.0", mkattr(t->accent, cur_theme));
    kputs_a(" - Kernel 1.0, native Multiboot2 x86-64 kernel (not a UEFI app)\r\n", mkattr(t->dim, cur_theme));
    kputs_a("  Multi-color framebuffer console + native Linux ABI (kios-style lxrun)\r\n", mkattr(t->dim, cur_theme));
    kprintf("  boot: %s  mem: %u KiB  module: %s\r\n", mb_bootloader, (unsigned)mb_mem_total_kb,
            (lx_mod_start && lx_mod_size) ? "busybox" : "none");
    kputs_a("  type 'help' for commands, 'desk' to return to the desktop\r\n", mkattr(t->dim, cur_theme));
    kputs("\r\n");
    for (;;) {
        make_prompt();
        read_line();
        if (!strcmp_k(input_buf, "desk") || !strcmp_k(input_buf, "exit")) return;
        run_command(0);
    }
}
static void desktop_loop(void) {
    for (;;) {
        draw_desktop();
        char c = kbd_getc();
        if (c == '\n' || c == '\r' || c == '1') { run_terminal(); }
        else if (c == '2') { draw_about_panel(); kbd_getc(); }
        else if (c == 't' || c == 'T') { set_theme((cur_theme + 1) % N_THEMES); }
    }
}
'''
marker = "/* ---------- kernel entry ---------- */"
assert marker in s
s = s.replace(marker, desktop + "\n" + marker, 1)

# 4) replace kernel_main tail
old_tail = '''    kclear();
    print_logo();
    const Theme *t = &themes[cur_theme];
    kputs_a("  WCT-OS Kernel 1.0", mkattr(t->accent, cur_theme));
    kputs_a(" - native Multiboot2 kernel (not a UEFI app)\\r\\n", mkattr(t->dim, cur_theme));
    kputs_a("  Multi-color VGA console + native Linux ABI (kios-style lxrun)\\r\\n", mkattr(t->dim, cur_theme));
    kprintf("  boot: %s  mem: %u KiB  module: %s\\r\\n", mb_bootloader, (unsigned)mb_mem_total_kb,
            (lx_mod_start && lx_mod_size) ? "busybox" : "none");
    /* enable SYSCALL: LSTAR/STAR/EFER.SCE */
    wrmsr64(0xC0000082, (u64)lx_syscall_entry);
    wrmsr64(0xC0000081, ((u64)0x08) << 32);
    wrmsr64(0xC0000080, rdmsr64(0xC0000080) | 1);
    kputs_a("  type 'help' for commands, 'lxrun uname -a' to run Linux binary\\r\\n", mkattr(t->dim, cur_theme));
    kputs("\\r\\n");
    for (;;) {
        make_prompt();
        read_line();
        run_command(0);
    }
}'''
new_tail = '''    /* enable SYSCALL: LSTAR/STAR/EFER.SCE */
    wrmsr64(0xC0000082, (u64)lx_syscall_entry);
    wrmsr64(0xC0000081, ((u64)0x08) << 32);
    wrmsr64(0xC0000080, rdmsr64(0xC0000080) | 1);
    if (fb_addr) desktop_loop();   /* graphical desktop -> press 1/Enter for terminal */
    run_terminal();
}'''
rep(old_tail, new_tail)

io.open(p, "w", encoding="utf-8", newline="").write(s)
print("kernel.c patched, lines:", s.count("\n"))

# 5) grub.cfg + README version strings
gp = os.path.join(root, "boot_k", "grub.cfg")
g = io.open(gp, "r", encoding="utf-8", newline="").read()
g = g.replace('menuentry "WCT-OS Kernel 1.0 (native multiboot2)"', 'menuentry "WCT OS 2.0 (Kernel 1.0, native multiboot2)"')
io.open(gp, "w", encoding="utf-8", newline="").write(g)
rp = os.path.join(root, "kernel", "README.md")
r = io.open(rp, "r", encoding="utf-8", newline="").read()
r = r.replace("# WCT-OS Kernel 1.0 (native, Multiboot2)", "# WCT OS 2.0 (Kernel 1.0, native Multiboot2)")
io.open(rp, "w", encoding="utf-8", newline="").write(r)
print("grub.cfg / README updated")