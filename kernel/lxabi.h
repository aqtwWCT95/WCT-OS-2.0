/* lxabi.h — WCT-OS kernel native Linux x86-64 ABI layer
 * WCT OS 2.0 built-in Linux x86-64 ABI layer: own ELF64 loader + SYSCALL dispatch, no VM, ring0.
 * Executes static ELF64 (ET_EXEC) Linux binaries against kernel services. */
#ifndef WCT_LXABI_H
#define WCT_LXABI_H

extern int lx_enter(void *entry, void *ustack);
extern void lx_exit_trampoline(void);
extern void lx_syscall_entry(void);

/* imported from kernel.c */
extern void kputs(const char *s);
extern void kputs_a(const char *s, u8 attr);
extern void kprintf(const char *fmt, ...);
extern u64 k_epoch(void);

/* ---------------- state ---------------- */
u64 lx_kernel_rsp, lx_user_rsp, lx_kstack_top;
static u8 lx_kstack[64 * 1024] __attribute__((aligned(16)));
static u8 lx_ustack[1024 * 1024] __attribute__((aligned(4096)));
static u8 lx_heap[12 * 1024 * 1024] __attribute__((aligned(4096)));
static u8 lx_brk_arena[8 * 1024 * 1024] __attribute__((aligned(4096)));
static u64 lx_heap_used, lx_brk_cur, lx_brk_end;
int lx_exit_code;
static unsigned lx_syscall_count;
static unsigned lx_unsup[16]; static int lx_unsup_n;
static int lx_tid_ptr;
u64 lx_mod_start, lx_mod_end, lx_mod_size; /* set by kernel main from multiboot module */

struct lx_fd { int used; int dir; int idx; int kind; int nonblock; u64 off; };
static struct lx_fd lx_fds[32];

#define LX_ENOSYS 38
#define LX_ENOENT 2
#define LX_ENOTTY 25
#define LX_EBADF  9
#define LX_EINVAL 22
#define LX_EAGAIN 11
#define LX_EFAULT 14
#define LX_FK_FILE  0
#define LX_FK_FB    1
#define LX_FK_KBD   2
#define LX_FK_MOUSE 3

/* ---------------- Linux GUI compatibility: /dev/fb0 + /dev/input/event* ---------------- */
/* Real Linux ABI for static ELF64 framebuffer/evdev GUI programs: a shadow XRGB8888
 * framebuffer (mmap) and evdev input_event streams backed by the WCT compositor,
 * USB/PS2 HID input and physical framebuffer. */
#define LXGUI_MAX_W 2560
#define LXGUI_MAX_H 1440
#define LX_EVQ 256
struct lx_input_event { i64 sec, usec; u16 type, code; int value; };
static void lx_memset(void *d, int c, u64 n);
static void lx_memcpy(void *d, const void *s, u64 n);
static int lx_is_busybox(const char *p);
static int lx_is_dir(const char *p);
static u32 lxgui_mem[LXGUI_MAX_W * LXGUI_MAX_H];
static struct lx_input_event lx_evq[2][LX_EVQ];
static int lx_evh[2], lx_evt[2], lx_evn[2];
static int lx_gui_active, lx_gui_w, lx_gui_h, lx_gui_dirty;
static int lx_gui_dirty_full, lx_gui_rx0, lx_gui_ry0, lx_gui_rx1, lx_gui_ry1;
static int lx_gui_uses_wct_rect;   /* app uses WCTFB_FLUSH_RECT for partial updates */
static u32 *lx_gui_fb;
static u32 *lx_gui_saved_rt; static int lx_gui_saved_rx, lx_gui_saved_ry, lx_gui_saved_rw, lx_gui_saved_rh;
static int lx_gui_saved_ms_enabled, lx_gui_saved_ime_cn;
static int lx_gui_prev_x, lx_gui_prev_y, lx_gui_prev_btn, lx_gui_prev_wheel;
static void wm_repaint_all(void);

static void lx_ev_push(int kind, u16 type, u16 code, int value) {
    if (lx_evn[kind] >= LX_EVQ) return;
    int t = lx_evt[kind];
    lx_evq[kind][t].sec = (i64)k_epoch(); lx_evq[kind][t].usec = 0;
    lx_evq[kind][t].type = type; lx_evq[kind][t].code = code; lx_evq[kind][t].value = value;
    lx_evt[kind] = (t + 1) % LX_EVQ; lx_evn[kind]++;
}
static const u8 lx_alpha_codes[26] = {
    30,48,46,32,18,33,34,35,23,36,37,38,50,49,24,25,16,19,31,20,22,47,17,45,21,44
};
static int lx_key_code(int k, int *shift) {
    *shift = 0;
    if (k >= 'a' && k <= 'z') return lx_alpha_codes[k - 'a'];
    if (k >= 'A' && k <= 'Z') { *shift = 1; return lx_alpha_codes[k - 'A']; }
    if (k >= '1' && k <= '9') return 2 + (k - '1');
    if (k == '0') return 11;
    switch (k) {
    case ' ': return 57; case '\n': case '\r': return 28; case '\b': return 14; case '\t': return 15;
    case 27: return 1; case '-': return 12; case '=': return 13; case '[': return 26; case ']': return 27;
    case ';': return 39; case '\'': return 40; case '`': return 41; case '\\': return 43;
    case ',': return 51; case '.': return 52; case '/': return 53;
    default: break;
    }
    if (k == K_UP) return 103; if (k == K_DOWN) return 108; if (k == K_LEFT) return 105; if (k == K_RIGHT) return 106;
    if (k == K_DEL) return 111; if (k == K_HOME) return 102; if (k == K_END) return 107;
    if (k == K_F1) return 59; if (k == K_F2) return 60;
    return 0;
}
static void lx_kbd_event(int k) {
    /* Linux evdev: EV_KEY=1, EV_SYN=0, KEY_LEFTSHIFT=42 */
    if (!k) return;
    if (k == K_IME_TOGGLE) return;
    int shift = 0;
    int code = lx_key_code(k, &shift);
    if (!code) return;
    if (shift) lx_ev_push(0, 1, 42, 1);
    lx_ev_push(0, 1, (u16)code, 1);
    lx_ev_push(0, 1, (u16)code, 0);
    if (shift) lx_ev_push(0, 1, 42, 0);
    lx_ev_push(0, 0, 0, 0);
}
static void lx_gui_pump(void) {
    if (!lx_gui_active) return;
    input_poll();
    while (kqn > 0) { int k = keyq_pop(); lx_kbd_event(k); }
    int any = 0;
    int dx = ms_x - lx_gui_prev_x, dy = ms_y - lx_gui_prev_y;
    if (dx || dy) {
        lx_ev_push(1, 2, 0, dx);           /* EV_REL / REL_X */
        lx_ev_push(1, 2, 1, dy);           /* EV_REL / REL_Y */
        lx_gui_prev_x = ms_x; lx_gui_prev_y = ms_y; any = 1;
    }
    int diff = ms_btn ^ lx_gui_prev_btn;
    if (diff) {
        for (int b = 0; b < 3; b++) if (diff & (1 << b))
            lx_ev_push(1, 1, (u16)(272 + b), (ms_btn & (1 << b)) ? 1 : 0); /* BTN_LEFT/RIGHT/MIDDLE */
        lx_gui_prev_btn = ms_btn; any = 1;
    }
    int wh = ms_wheel - lx_gui_prev_wheel;
    if (wh) { lx_ev_push(1, 2, 8, wh); lx_gui_prev_wheel = ms_wheel; any = 1; } /* REL_WHEEL */
    if (any) lx_ev_push(1, 0, 0, 0);       /* EV_SYN / SYN_REPORT */
    ms_click_x = -1;
}
static void lx_gui_mark_rect(int x, int y, int w, int h) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > lx_gui_w) w = lx_gui_w - x;
    if (y + h > lx_gui_h) h = lx_gui_h - y;
    if (w <= 0 || h <= 0) return;
    if (!lx_gui_dirty) { lx_gui_dirty = 1; lx_gui_dirty_full = 0; lx_gui_rx0 = x; lx_gui_ry0 = y; lx_gui_rx1 = x + w; lx_gui_ry1 = y + h; return; }
    if (lx_gui_dirty_full) return;
    if (x < lx_gui_rx0) lx_gui_rx0 = x;
    if (y < lx_gui_ry0) lx_gui_ry0 = y;
    if (x + w > lx_gui_rx1) lx_gui_rx1 = x + w;
    if (y + h > lx_gui_ry1) lx_gui_ry1 = y + h;
}
static void lx_gui_flush(void) {
    if (!lx_gui_active || !lx_gui_fb || !lx_gui_dirty) return;
    int x0 = 0, y0 = 0, x1 = lx_gui_w, y1 = lx_gui_h;
    if (!lx_gui_dirty_full) {
        x0 = lx_gui_rx0; y0 = lx_gui_ry0; x1 = lx_gui_rx1; y1 = lx_gui_ry1;
        if (x0 >= x1 || y0 >= y1) { lx_gui_dirty = 0; return; }
    }
    lx_gui_dirty = 0; lx_gui_dirty_full = 0;
    mouse_hide();
    fb_copy_rect(x0, y0, x1 - x0, y1 - y0, lx_gui_fb + y0 * lx_gui_w + x0, lx_gui_w);
    mouse_show();
}
static int lx_gui_enter(void) {
    if (lx_gui_active) return 0;
    if (!fb_addr || fb_w < 320 || fb_h < 200 || fb_w > LXGUI_MAX_W || fb_h > LXGUI_MAX_H) return -1;
    lx_gui_saved_rt = rt_buf; lx_gui_saved_rx = rt_x; lx_gui_saved_ry = rt_y;
    lx_gui_saved_rw = rt_w; lx_gui_saved_rh = rt_h;
    lx_gui_saved_ms_enabled = ms_enabled; lx_gui_saved_ime_cn = ime_cn;
    rt_clear(); fb_clear_clip(); mouse_hide(); ms_enabled = 1; ms_click_x = -1;
    ime_cn = 0; ime_clear(); ime_inject = 0;
    lx_gui_w = (int)fb_w; lx_gui_h = (int)fb_h; lx_gui_fb = lxgui_mem;
    lx_memset(lx_gui_fb, 0, (u64)lx_gui_w * (u64)lx_gui_h * 4);
    for (int i = 0; i < 2; i++) { lx_evh[i] = lx_evt[i] = lx_evn[i] = 0; }
    lx_gui_prev_x = lx_gui_w / 2; lx_gui_prev_y = lx_gui_h / 2;
    lx_gui_prev_btn = ms_btn; lx_gui_prev_wheel = ms_wheel;
    lx_gui_active = 1; lx_gui_dirty = 1; lx_gui_dirty_full = 1; lx_gui_uses_wct_rect = 0;
    lx_gui_flush();
    return 0;
}
static void lx_gui_leave(void) {
    if (!lx_gui_active) return;
    lx_gui_active = 0;
    mouse_hide(); rt_clear(); fb_clear_clip();
    if (wm_active) { ms_enabled = 1; wm_repaint_all(); }
    else fb_fill(0, 0, (int)fb_w, (int)fb_h, 0x0B1220);
    if (lx_gui_saved_rt) rt_set(lx_gui_saved_rt, lx_gui_saved_rx, lx_gui_saved_ry, lx_gui_saved_rw, lx_gui_saved_rh);
    ms_enabled = lx_gui_saved_ms_enabled;
    ime_cn = lx_gui_saved_ime_cn; ime_clear(); ime_inject = 0;
}
static void lx_gui_wait_ms(int ms) {
    if (ms <= 0) { if (lx_gui_active) { lx_gui_pump(); lx_gui_flush(); } return; }
    if (!lx_gui_active) return;
    u64 hz = boot_tsc_hz ? boot_tsc_hz : 2500000000ULL;
    u64 ticks = (hz / 1000ULL) * (u64)ms;
    u64 t0 = boot_rdtsc(), nextp = t0;
    while (boot_rdtsc() - t0 < ticks) {
        input_poll();
        u64 now = boot_rdtsc();
        if (now >= nextp) { lx_gui_pump(); nextp = now + hz / 120ULL; }
        __asm__ volatile("pause");
    }
    lx_gui_pump();
    if (!lx_gui_uses_wct_rect) { lx_gui_dirty_full = 1; lx_gui_dirty = 1; lx_gui_flush(); }
}
static i64 lx_gui_read_ev(int kind, u8 *out, u64 len, int nonblock) {
    if (len < sizeof(struct lx_input_event)) return -LX_EINVAL;
    u64 maxev = len / sizeof(struct lx_input_event);
    struct lx_input_event *ov = (struct lx_input_event *)out;
    for (;;) {
        lx_gui_pump(); lx_gui_flush();
        if (lx_evn[kind] > 0) {
            u64 n = 0;
            while (n < maxev && lx_evn[kind] > 0) {
                ov[n++] = lx_evq[kind][lx_evh[kind]];
                lx_evh[kind] = (lx_evh[kind] + 1) % LX_EVQ; lx_evn[kind]--;
            }
            return (i64)(n * sizeof(struct lx_input_event));
        }
        if (nonblock) return -LX_EAGAIN;
        for (;;) {
            input_poll();
            lx_gui_pump();
            lx_gui_flush();
            if (lx_evn[kind] > 0) break;
            __asm__ volatile("pause");
        }
    }
}
static void lx_fb_varinfo(u8 *v) {
    lx_memset(v, 0, 164);
    *(u32 *)(v + 0) = (u32)lx_gui_w; *(u32 *)(v + 4) = (u32)lx_gui_h;
    *(u32 *)(v + 8) = (u32)lx_gui_w; *(u32 *)(v + 12) = (u32)lx_gui_h;
    *(u32 *)(v + 24) = 32;             /* bits_per_pixel */
    *(u32 *)(v + 32) = 16; *(u32 *)(v + 36) = 8;   /* red */
    *(u32 *)(v + 44) = 8;  *(u32 *)(v + 48) = 8;   /* green */
    *(u32 *)(v + 56) = 0;  *(u32 *)(v + 60) = 8;   /* blue */
    *(u32 *)(v + 68) = 24; *(u32 *)(v + 72) = 8;   /* transp */
}
static void lx_fb_fixinfo(u8 *f) {
    lx_memset(f, 0, 80);
    const char *id = "wct-fb0"; for (int i = 0; id[i] && i < 15; i++) f[i] = (u8)id[i];
    *(u64 *)(f + 16) = 0;                                  /* smem_start */
    *(u32 *)(f + 24) = (u32)((u64)lx_gui_w * (u64)lx_gui_h * 4); /* smem_len */
    *(u32 *)(f + 28) = 0;                                  /* FB_TYPE_PACKED_PIXELS */
    *(u32 *)(f + 36) = 2;                                  /* FB_VISUAL_TRUECOLOR */
    *(u32 *)(f + 48) = (u32)(lx_gui_w * 4);                /* line_length */
}
static i64 lx_evdev_ioctl(int kind, u64 req, u64 arg) {
    u32 nr = (u32)(req & 0xff), sz = (u32)((req >> 16) & 0x3fff);
    if (((req >> 8) & 0xff) != 'E') return -LX_ENOTTY;
    if (nr == 0x01) { if (arg) *(int *)arg = 0x010001; return 0; } /* EVIOCGVERSION */
    if (nr == 0x02) { /* EVIOCGID */
        if (!arg) return -LX_EFAULT;
        u16 *id = (u16 *)arg; id[0] = 0x03; id[1] = 0x1d6b; id[2] = kind ? 0x0002 : 0x0001; id[3] = 0x0100; return 0;
    }
    if (nr == 0x06) { const char *nm = kind ? "wct-linux-mouse" : "wct-linux-keyboard"; u32 l = 0; while (nm[l]) l++; if (l + 1 > sz) l = sz - 1; if (arg && sz) { for (u32 i = 0; i < l; i++) ((char *)arg)[i] = nm[i]; ((char *)arg)[l] = 0; } return (i64)(l + 1); }
    if (nr >= 0x20 && nr < 0x40) { /* EVIOCGBIT(ev, len) */
        if (!arg || !sz) return 0;
        u8 *b = (u8 *)arg; for (u32 i = 0; i < sz; i++) b[i] = 0;
        u32 ev = nr - 0x20;
        if (ev == 0) { b[0] = (u8)((1u << 0) | (1u << 1) | (kind ? (1u << 2) : 0)); }
        else if (ev == 1) { for (u32 i = 0; i < sz; i++) b[i] = (kind ? 0 : 0xff); if (kind) { for (int c = 272; c <= 274; c++) if (c / 8 < (int)sz) b[c / 8] |= (u8)(1u << (c & 7)); } }
        else if (ev == 3) return 0;
        else if (ev == 2 && kind) { b[0] |= (1u << 0) | (1u << 1) | (1u << 8); }
        return (i64)sz;
    }
    if (nr == 0x18) { /* EVIOCGKEY(len): current key state */
        if (!arg || !sz) return 0;
        u8 *b = (u8 *)arg; for (u32 i = 0; i < sz; i++) b[i] = 0;
        if (kind) for (int c = 272; c <= 274; c++) if (ms_btn & (1 << (c - 272))) if (c / 8 < (int)sz) b[c / 8] |= (u8)(1u << (c & 7));
        return (i64)sz;
    }
    return -LX_ENOTTY;
}

/* ---------------- ELF64 ---------------- */
typedef struct {
    u8 ident[16]; u16 type, machine; u32 version; u64 entry, phoff, shoff;
    u32 flags; u16 ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
} LxEhdr;
typedef struct {
    u32 type, flags; u64 offset, vaddr, paddr, filesz, memsz, align;
} LxPhdr;

static void lx_memset(void *d, int c, u64 n) { u8 *p = d; while (n--) *p++ = (u8)c; }
static void lx_memcpy(void *d, const void *s, u64 n) { u8 *a = d; const u8 *b = s; while (n--) *a++ = *b++; }

static u64 lx_load_elf(u64 entry_out[2], u64 *phdr_out, u16 *phnum, u16 *phent) {
    /* returns highest loaded address (end), or 0 on error */
    LxEhdr *eh;
    u64 maxend = 0, phdr_addr = 0;
    if (!lx_mod_start || lx_mod_size < sizeof(LxEhdr)) { kputs_a("lxrun: no program module loaded\r\n", 0x0C); return 0; }
    eh = (LxEhdr *)lx_mod_start;
    if (eh->ident[0] != 0x7F || eh->ident[1] != 'E' || eh->ident[2] != 'L' || eh->ident[3] != 'F') {
        kputs_a("lxrun: not an ELF file\r\n", 0x0C); return 0;
    }
    if (eh->ident[4] != 2 || eh->machine != 62) { kputs_a("lxrun: only ELF64 x86-64 supported\r\n", 0x0C); return 0; }
    if (eh->type == 3) {
        kputs_a("lxrun: static-PIE (ET_DYN) not supported; rebuild with -no-pie\r\n", 0x0E); return 0;
    }
    if (eh->type != 2) { kputs_a("lxrun: not an executable (ET_EXEC)\r\n", 0x0C); return 0; }
    for (u16 i = 0; i < eh->phnum; i++) {
        LxPhdr *ph = (LxPhdr *)(lx_mod_start + eh->phoff + (u64)i * eh->phentsize);
        if (ph->type == 3) { /* PT_INTERP */
            kputs_a("lxrun: dynamically linked ELF needs Linux loader (use WCT-LCS VM)\r\n", 0x0E);
            return 0;
        }
        if (ph->type != 1) continue;
        if (ph->vaddr < 0x10000 || ph->memsz > 0x400000 || ph->vaddr + ph->memsz > 0x800000) {
            kputs_a("lxrun: segment outside user area\r\n", 0x0C); return 0;
        }
        if (ph->filesz && ph->offset + ph->filesz > lx_mod_size) { kputs_a("lxrun: truncated ELF\r\n", 0x0C); return 0; }
        if (ph->filesz) lx_memcpy((void *)ph->vaddr, (const void *)(lx_mod_start + ph->offset), ph->filesz);
        if (ph->memsz > ph->filesz) lx_memset((void *)(ph->vaddr + ph->filesz), 0, ph->memsz - ph->filesz);
        if (ph->vaddr + ph->memsz > maxend) maxend = ph->vaddr + ph->memsz;
        if (!phdr_addr && eh->phoff >= ph->offset && eh->phoff < ph->offset + ph->filesz)
            phdr_addr = ph->vaddr + (eh->phoff - ph->offset);
    }
    entry_out[0] = eh->entry; entry_out[1] = maxend;
    *phdr_out = phdr_addr; *phnum = eh->phnum; *phent = eh->phentsize;
    return maxend;
}

/* ---------------- argument/auxv stack ---------------- */
static u64 lx_build_stack(char **argv, int argc, u64 entry, u64 phdr, u16 phnum, u16 phent, u64 img_end) {
    u8 *top = lx_ustack + sizeof(lx_ustack);
    u64 sp = (u64)top;
    u64 argv_ptr[16];
    static u8 rand16[16];
    u64 rnd;
    __asm__ volatile("rdtsc" : "=a"(*(u32 *)&rnd), "=d"(*((u32 *)&rnd + 1)));
    for (int i = 0; i < 16; i++) rand16[i] = (u8)((rnd >> ((i & 7) * 8)) ^ (0x5A + i * 7));
    /* strings */
    for (int i = argc - 1; i >= 0; i--) {
        u64 l = 0; while (argv[i][l]) l++;
        sp -= l + 1; lx_memcpy((void *)sp, argv[i], l + 1); argv_ptr[i] = sp;
    }
    sp -= 16; lx_memcpy((void *)sp, rand16, 16); u64 rand_ptr = sp;
    /* envp: one entry PATH=/bin */
    {
        const char *env = "PATH=/bin:/compat/bin";
        u64 l = 0; while (env[l]) l++;
        sp -= l + 1; lx_memcpy((void *)sp, env, l + 1); u64 envp0 = sp;
        { u64 need = (sp - 8 * (u64)(argc + 2)) & 15ULL; sp -= need; }
        /* auxv array */
        u64 aux[32]; int n = 0;
        aux[n++] = 3; aux[n++] = phdr;            /* AT_PHDR */
        aux[n++] = 4; aux[n++] = phent;           /* AT_PHENT */
        aux[n++] = 5; aux[n++] = phnum;           /* AT_PHNUM */
        aux[n++] = 6; aux[n++] = 4096;            /* AT_PAGESZ */
        aux[n++] = 9; aux[n++] = entry;           /* AT_ENTRY */
        aux[n++] = 25; aux[n++] = rand_ptr;       /* AT_RANDOM */
        aux[n++] = 11; aux[n++] = 0;              /* AT_UID */
        aux[n++] = 12; aux[n++] = 0;              /* AT_EUID */
        aux[n++] = 13; aux[n++] = 0;              /* AT_GID */
        aux[n++] = 14; aux[n++] = 0;              /* AT_EGID */
        aux[n++] = 16; aux[n++] = 0;              /* AT_HWCAP */
        aux[n++] = 17; aux[n++] = 100;            /* AT_CLKTCK */
        aux[n++] = 23; aux[n++] = 0;              /* AT_SECURE */
        aux[n++] = 31; aux[n++] = argv_ptr[0];    /* AT_EXECFN */
        aux[n++] = 0; aux[n++] = 0;
        sp -= (u64)n * 8; lx_memcpy((void *)sp, aux, (u64)n * 8);
        /* envp: [envp0, NULL] */
        sp -= 16; *(u64 *)(sp + 0) = envp0; *(u64 *)(sp + 8) = 0;
        /* argv pointers + NULL + argc */
        u64 argc_pos = sp - 8 * (argc + 2);
        sp = argc_pos;
        *(u64 *)sp = (u64)argc;
        for (int i = 0; i < argc; i++) *(u64 *)(sp + 8 * (i + 1)) = argv_ptr[i];
        *(u64 *)(sp + 8 * (argc + 1)) = 0;
        (void)img_end;
        return sp;
    }
}

/* ---------------- fd helpers ---------------- */
static void lx_fd_reset(void) { lx_memset(lx_fds, 0, sizeof(lx_fds)); }
static struct lx_fd *lx_fd_get(long fd) {
    if (fd < 3 || fd >= 32) return 0;
    if (!lx_fds[fd].used) return 0;
    return &lx_fds[fd];
}
static int lx_fd_alloc(int dir, int idx) {
    for (int i = 3; i < 32; i++) if (!lx_fds[i].used) { lx_fds[i].used = 1; lx_fds[i].dir = dir; lx_fds[i].idx = idx; lx_fds[i].off = 0; lx_fds[i].kind = LX_FK_FILE; lx_fds[i].nonblock = 0; return i; }
    return -1;
}
static int lx_fd_new(int kind, int dir, int idx, int nonblock) {
    int fd = lx_fd_alloc(dir, idx);
    if (fd >= 0) { lx_fds[fd].kind = kind; lx_fds[fd].nonblock = nonblock; }
    return fd;
}
static int lx_open_path(const char *p, u64 flags) {
    if (!p) return -LX_EFAULT;
    int nb = (flags & 0x800) ? 1 : 0;   /* O_NONBLOCK */
    if (lx_is_dir(p)) return lx_fd_alloc(1, 0);
    if (lx_is_busybox(p)) return lx_fd_new(LX_FK_FILE, 0, 0, nb);
    if (!strcmp_k(p, "/dev/null")) return lx_fd_new(LX_FK_FILE, 0, 1, nb);
    if (!strcmp_k(p, "/dev/fb0") || !strcmp_k(p, "/dev/fb")) {
        if (!lx_gui_active) return -LX_ENOENT;
        return lx_fd_new(LX_FK_FB, 0, 0, nb);
    }
    if (!strcmp_k(p, "/dev/input/event0") || !strcmp_k(p, "/dev/input/event1") || !strcmp_k(p, "/dev/input/mice")) {
        if (!lx_gui_active) return -LX_ENOENT;
        int mouse = (!strcmp_k(p, "/dev/input/event1") || !strcmp_k(p, "/dev/input/mice") || !strcmp_k(p, "/dev/input/event2"));
        return lx_fd_new(mouse ? LX_FK_MOUSE : LX_FK_KBD, 0, 0, nb);
    }
    if (!strcmp_k(p, "/dev/input/event2")) { if (!lx_gui_active) return -LX_ENOENT; return lx_fd_new(LX_FK_MOUSE, 0, 0, nb); }
    return -LX_ENOENT;
}
static int lx_is_busybox(const char *p) {
    if (!p) return 0;
    return (!strcmp_k(p, "/busybox") || !strcmp_k(p, "/compat/bin/busybox") || !strcmp_k(p, "/bin/busybox") || !strcmp_k(p, "/bin/busybox.static") || !strcmp_k(p, "/proc/self/exe"));
}
static int lx_is_dir(const char *p) {
    return (p && (!strcmp_k(p, "/") || !strcmp_k(p, "/bin") || !strcmp_k(p, "/compat") || !strcmp_k(p, "/compat/bin") || !strcmp_k(p, ".")));
}

/* ---------------- syscalls ---------------- */
struct lx_utsname { char f[6][65]; };
struct lx_timespec { i64 sec, nsec; };
struct lx_timeval { i64 sec, usec; };
struct lx_iovec { void *base; u64 len; };
struct lx_win { u16 row, col, xp, yp; };

static i64 lx_sys_write(long fd, const char *buf, u64 len) {
    if (fd != 1 && fd != 2) return -LX_EBADF;
    for (u64 i = 0; i < len; i++) kputc(buf[i]);
    return (long)len;
}

/* struct stat (x86-64 glibc layout) */
struct lx_stat {
    u64 st_dev; u64 st_ino; u64 st_nlink; u32 st_mode; u32 st_uid; u32 st_gid;
    u32 __pad0; u64 st_rdev; i64 st_size; i64 st_blksize; i64 st_blocks;
    u64 st_atime; u64 st_atime_nsec; u64 st_mtime; u64 st_mtime_nsec;
    u64 st_ctime; u64 st_ctime_nsec; i64 __unused[3];
};

static void lx_fill_stat(struct lx_stat *st, int dir, i64 size) {
    lx_memset(st, 0, sizeof(*st));
    st->st_ino = dir ? 2 : 3; st->st_nlink = dir ? 2 : 1;
    st->st_mode = dir ? (0040755) : (0100755);
    st->st_size = size; st->st_blksize = 4096; st->st_blocks = (size + 511) / 512;
    st->st_dev = 1;
}

static i64 lx_sys_mmap(u64 addr, u64 len, long fd, u64 off, u64 prot, u64 flags) {
    (void)prot;
    if (fd >= 0 && fd < 32 && lx_fds[fd].used && lx_fds[fd].kind == LX_FK_FB) {
        if (!lx_gui_active) return -LX_EBADF;
        if (len > (u64)lx_gui_w * (u64)lx_gui_h * 4) return -LX_EINVAL;
        return (long)lx_gui_fb + (long)(off & ~4095ULL);
    }
    len = (len + 4095) & ~4095ULL;
    if (len == 0) return -LX_EINVAL;
    if ((flags & 0x10) && addr && addr >= 0x10000 && addr + len <= 0x800000) { lx_memset((void *)addr, 0, len); return (long)addr; }
    if (lx_heap_used + len > sizeof(lx_heap)) return -12; /* ENOMEM */
    u64 r = (u64)(lx_heap + lx_heap_used);
    lx_memset((void *)r, 0, len);
    lx_heap_used += len;
    return (long)r;
}

i64 lx_syscall(u64 n, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 a6) {
    lx_syscall_count++;
    switch (n) {
    case 0: /* read */
        if (a1 == 0) return 0; /* EOF on console */
        { struct lx_fd *f = lx_fd_get(a1);
          if (!f) return -LX_EBADF;
          if (f->kind == LX_FK_KBD) return lx_gui_read_ev(0, (u8 *)a2, a3, f->nonblock);
          if (f->kind == LX_FK_MOUSE) return lx_gui_read_ev(1, (u8 *)a2, a3, f->nonblock);
          if (f->kind == LX_FK_FB) return -LX_EINVAL;
          if (f->dir) return -21; /* EISDIR */
          if (f->off >= lx_mod_size) return 0;
          u64 avail = lx_mod_size - f->off; if ((u64)a3 < avail) avail = (u64)a3;
          lx_memcpy((void *)a2, (const void *)(lx_mod_start + f->off), avail);
          f->off += avail; return (long)avail; }
    case 1: return lx_sys_write((long)a1, (const char *)a2, a3);
    case 20: { /* writev */
        struct lx_iovec *v = (struct lx_iovec *)a2; long tot = 0;
        for (long i = 0; i < a3; i++) { i64 r = lx_sys_write((long)a1, (const char *)v[i].base, v[i].len); if (r < 0) return r; tot += r; }
        return tot; }
    case 19: { /* readv */
        if (a1 == 0) return 0;
        return -LX_EBADF; }
    case 2: /* open(path, flags, mode) */
        return lx_open_path((const char *)a1, a2);
    case 257: /* openat */
        return lx_open_path((const char *)a2, a3);
    case 3: /* close */
        if (a1 >= 3 && a1 < 32) lx_fds[a1].used = 0;
        return 0;
    case 8: { /* lseek */
        struct lx_fd *f = lx_fd_get(a1); if (!f) return -LX_EBADF;
        i64 base = 0;
        if (a3 == 0) base = 0; else if (a3 == 1) base = (i64)f->off; else if (a3 == 2) base = (i64)lx_mod_size;
        i64 np = base + a2; if (np < 0) return -LX_EINVAL; f->off = (u64)np; return np; }
    case 5: { /* fstat */
        struct lx_fd *f = lx_fd_get(a1);
        if (a1 >= 0 && a1 <= 2) { lx_fill_stat((struct lx_stat *)a2, 0, 0); return 0; }
        if (!f) return -LX_EBADF;
        lx_fill_stat((struct lx_stat *)a2, f->dir, f->dir ? 0 : (i64)lx_mod_size); return 0; }
    case 4: case 6: { /* stat / lstat */
        const char *p = (const char *)a1;
        if (lx_is_dir(p)) { lx_fill_stat((struct lx_stat *)a2, 1, 0); return 0; }
        if (lx_is_busybox(p)) { lx_fill_stat((struct lx_stat *)a2, 0, (i64)lx_mod_size); return 0; }
        return -LX_ENOENT; }
    case 262: { /* newfstatat */
        const char *p = (const char *)a2;
        struct lx_stat *st = (struct lx_stat *)a3;
        if (p && p[0] == 0) { struct lx_fd *f = lx_fd_get(a1); if (f) { lx_fill_stat(st, f->dir, f->dir ? 0 : (i64)lx_mod_size); return 0; } }
        if (lx_is_dir(p)) { lx_fill_stat(st, 1, 0); return 0; }
        if (lx_is_busybox(p)) { lx_fill_stat(st, 0, (i64)lx_mod_size); return 0; }
        return -LX_ENOENT; }
    case 332: { /* statx(dirfd, path, flags, mask, statxbuf) */
        u8 *sx = (u8 *)a5; const char *p = (const char *)a2; int dir = 0; i64 size = 0;
        if (lx_is_dir(p)) dir = 1; else if (lx_is_busybox(p)) { dir = 0; size = (i64)lx_mod_size; } else return -LX_ENOENT;
        lx_memset(sx, 0, 256);
        *(u32 *)(sx + 0) = 0x7ff;              /* stx_mask */
        *(u32 *)(sx + 4) = 4096;               /* blksize */
        *(u32 *)(sx + 16) = dir ? 2 : 1;       /* nlink */
        *(u16 *)(sx + 28) = dir ? 040755 : 0100755;
        *(u32 *)(sx + 20) = 0; *(u32 *)(sx + 24) = 0; /* uid,gid */
        *(u16 *)(sx + 30) = 0;                 /* mode high */
        *(u64 *)(sx + 32) = dir ? 2 : 3;       /* ino */
        *(u64 *)(sx + 40) = (u64)size;         /* size */
        return 0; }
    case 9: return lx_sys_mmap((u64)a1, (u64)a2, (long)a5, a6, a3, a4);
    case 10: case 11: case 28: case 24: return 0; /* mprotect,madvise,munmap,sched_yield */
    case 25: return -LX_ENOSYS; /* mremap */
    case 12: { /* brk */
        if (a1 == 0) return (long)lx_brk_cur;
        if ((u64)a1 < (u64)lx_brk_arena || (u64)a1 > (u64)(lx_brk_arena + sizeof(lx_brk_arena))) return (long)lx_brk_cur;
        if ((u64)a1 > lx_brk_cur) lx_memset((void *)lx_brk_cur, 0, (u64)a1 - lx_brk_cur);
        lx_brk_cur = (u64)a1; return (long)lx_brk_cur; }
    case 63: { struct lx_utsname *u = (struct lx_utsname *)a1;
        lx_memset(u, 0, sizeof(*u));
        const char *v[6] = { "Linux", "wct-os", "6.1.0-wct-kernel", "#1 WCT-OS native kernel x86_64", "x86_64", "(none)" };
        for (int i = 0; i < 6; i++) { int j = 0; while (v[i][j] && j < 64) { u->f[i][j] = v[i][j]; j++; } }
        return 0; }
    case 105: case 106: return 0; /* setuid / setgid */
    case 115: return 0; /* getgroups: no supplementary groups */
    case 39: case 186: case 102: case 104: case 107: case 108: return 1; /* pid/tid/uid/gid/euid/egid */
    case 110: return 0; /* ppid */
    case 121: case 122: return 0; /* getpgid/setpgid */
    case 100: return 0; /* times */
    case 13: case 14: case 131: return 0; /* sigaction/sigprocmask/altstack */
    case 16: { /* ioctl */
        if (a1 >= 3 && a1 < 32 && lx_fds[a1].used) {
            struct lx_fd *f = &lx_fds[a1];
            if (f->kind == LX_FK_FB) {
                if (a2 == 0x4600) { lx_fb_varinfo((u8 *)a3); return 0; }      /* FBIOGET_VSCREENINFO */
                if (a2 == 0x4601) return 0;                                  /* FBIOPUT_VSCREENINFO */
                if (a2 == 0x4602) { lx_fb_fixinfo((u8 *)a3); return 0; }      /* FBIOGET_FSCREENINFO */
                if (a2 == 0x4606 || a2 == 0x4611 || a2 == 0x40044620) { lx_gui_dirty = 1; lx_gui_dirty_full = 1; lx_gui_flush(); return 0; } /* PAN/BLANK/VSYNC */
                if (a2 == 0x40105701 && a3) { /* WCTFB_FLUSH_RECT: {x,y,w,h} */
                    int *r = (int *)a3;
                    lx_gui_uses_wct_rect = 1;
                    lx_gui_mark_rect(r[0], r[1], r[2], r[3]);
                    lx_gui_flush(); return 0;
                }
                return -LX_ENOTTY;
            }
            if (f->kind == LX_FK_KBD || f->kind == LX_FK_MOUSE)
                return lx_evdev_ioctl(f->kind == LX_FK_MOUSE, a2, a3);
        }
        if (a2 == 0x5413 && a3) { struct lx_win *w = (struct lx_win *)a3; w->row = 25; w->col = 80; w->xp = 0; w->yp = 0; return 0; }
        if (a2 == 0x541B) { *(int *)a3 = 0; return 0; }
        return -LX_ENOTTY; }
    case 17: { /* pread64 */
        struct lx_fd *f = lx_fd_get(a1); if (!f) return -LX_EBADF;
        if ((u64)a4 >= lx_mod_size) return 0;
        u64 avail = lx_mod_size - (u64)a4; if ((u64)a3 < avail) avail = (u64)a3;
        lx_memcpy((void *)a2, (const void *)(lx_mod_start + a4), avail); return (long)avail; }
    case 21: case 269: { /* access / faccessat */
        const char *p = (const char *)(n == 21 ? a1 : a2);
        if (lx_is_busybox(p) || lx_is_dir(p)) return 0;
        return -LX_ENOENT; }
    case 72: { /* fcntl */
        struct lx_fd *f = (a1 >= 3 && a1 < 32 && lx_fds[a1].used) ? &lx_fds[a1] : 0;
        if (a2 == 1) return 0;          /* F_GETFD */
        if (a2 == 2) return 0;          /* F_SETFD */
        if (a2 == 3) return 0x8000 | (f && f->nonblock ? 0x800 : 0); /* F_GETFL */
        if (a2 == 4) { if (f) f->nonblock = (a3 & 0x800) ? 1 : 0; return 0; } /* F_SETFL */
        return 0; }
    case 79: { char *b = (char *)a1; if (!b) return -14; b[0] = '/'; b[1] = 0; return 2; }
    case 80: return 0; /* chdir */
    case 89: case 267: { /* readlink / readlinkat */
        const char *p = (const char *)(n == 89 ? a1 : a2); char *b = (char *)(n == 89 ? a2 : a3); u64 sz = (u64)(n == 89 ? a3 : a4);
        if (lx_is_busybox(p)) { const char *t = "/compat/bin/busybox"; u64 l = 19; if (sz < l) l = sz; lx_memcpy(b, t, l); return (long)l; }
        return -LX_EINVAL; }
    case 96: { struct lx_timeval *tv = (struct lx_timeval *)a1; u64 t = k_epoch(); if (tv) { tv->sec = (i64)t; tv->usec = 0; } if (a2) { *(struct lx_timeval *)a2 = (struct lx_timeval){0, 0}; } return 0; }
    case 228: { /* clock_gettime */
        u64 t = k_epoch(); struct lx_timespec *ts = (struct lx_timespec *)a2; if (ts) { ts->sec = (i64)t; ts->nsec = 0; } return 0; }
    case 229: { struct lx_timespec *ts = (struct lx_timespec *)a2; if (ts) { ts->sec = 0; ts->nsec = 1000000; } return 0; }
    case 35: case 230: { /* nanosleep / clock_nanosleep */
        if (lx_gui_active) {
            struct lx_timespec *ts = (struct lx_timespec *)(n == 35 ? a1 : a2);
            int ms = 0;
            if (ts) { i64 t = ts->sec * 1000 + ts->nsec / 1000000; if (t > 1000) t = 1000; if (t < 0) t = 0; ms = (int)t; }
            lx_gui_wait_ms(ms); return 0;
        }
        return 0; }
    case 97: { /* getrlimit */
        u64 *rl = (u64 *)a2; u64 lim = (a1 == 7) ? 1024 : 8 * 1024 * 1024; if (rl) { rl[0] = lim; rl[1] = lim; } return 0; }
    case 302: { /* prlimit64 */
        u64 *rl = (u64 *)a4; if (rl) { rl[0] = 8 * 1024 * 1024; rl[1] = 8 * 1024 * 1024; } return 0; }
    case 99: { /* sysinfo */
        u8 *si = (u8 *)a1; if (!si) return -14; lx_memset(si, 0, 112);
        *(i64 *)(si + 0) = (i64)(k_epoch() & 0xffffff);
        *(u64 *)(si + 32) = 256ULL * 1024 * 1024; /* totalram */
        *(u64 *)(si + 40) = 128ULL * 1024 * 1024; /* freeram */
        *(u16 *)(si + 88) = 1; *(u32 *)(si + 104) = 1; return 0; }
    case 231: case 60: ((void (*)(int))lx_exit_trampoline)((int)(a1 & 0xff)); return 0; /* exit / exit_group */
    case 157: return 0; /* prctl */
    case 158: { /* arch_prctl */
        if (a1 == 0x1002) { wrmsr64(0xC0000100, (u64)a2); return 0; }
        if (a1 == 0x1003) { wrmsr64(0xC0000101, (u64)a2); return 0; }
        if (a1 == 0x1001) { *(u64 *)a2 = rdmsr64(0xC0000100); return 0; }
        if (a1 == 0x1004) { *(u64 *)a2 = rdmsr64(0xC0000101); return 0; }
        return -LX_EINVAL; }
    case 202: return 0; /* futex */
    case 218: if (a1) *(int *)a1 = 1; return 1; /* set_tid_address */
    case 273: return 0; /* set_robust_list */
    case 315: { u64 *m = (u64 *)a3; if (!m || a2 < 8) return -LX_EINVAL; m[0] = 1; if (a2 > 8) lx_memset((u8 *)m + 8, 0, (u64)a2 - 8); return 8; }
    case 318: { u8 *b = (u8 *)a1; u64 l = (u64)a2; u64 r; __asm__ volatile("rdtsc" : "=a"(*(u32 *)&r), "=d"(*((u32 *)&r + 1)));
        for (u64 i = 0; i < l; i++) b[i] = (u8)((r >> ((i & 7) * 8)) ^ (i * 37 + 11)); return (long)l; }
    case 334: return -LX_ENOSYS; /* rseq */
    case 324: return -LX_ENOSYS; /* membarrier */
    case 217: { /* getdents64 */
        struct lx_fd *f = lx_fd_get(a1); if (!f || !f->dir) return -LX_EBADF;
        struct { u64 ino; i64 off; u16 reclen; u8 type; char name[]; } __attribute__((packed));
        const char *names[3]; int n = 0; u64 inos[3];
        names[0] = "."; names[1] = ".."; names[2] = "busybox"; inos[0] = 2; inos[1] = 2; inos[2] = 3; n = 3;
        u8 *out = (u8 *)a2; u64 cap = (u64)a3, used = 0;
        while (f->idx < n) {
            const char *nm = names[f->idx]; u64 nl = 0; while (nm[nl]) nl++;
            u64 reclen = (19 + nl + 1 + 7) & ~7ULL;
            if (used + reclen > cap) break;
            u8 *d = out + used; lx_memset(d, 0, reclen);
            *(u64 *)(d + 0) = inos[f->idx]; *(i64 *)(d + 8) = (i64)(f->idx + 1);
            *(u16 *)(d + 16) = (u16)reclen; d[18] = (f->idx == 2) ? 8 : 4; /* DT_REG / DT_DIR */
            lx_memcpy(d + 19, nm, nl + 1);
            used += reclen; f->idx++;
        }
        return (long)used; }
    default:
        for (int i = 0; i < lx_unsup_n; i++) if (lx_unsup[i] == (unsigned)n) return -LX_ENOSYS;
        if (lx_unsup_n < 16) lx_unsup[lx_unsup_n++] = (unsigned)n;
        return -LX_ENOSYS;
    }
    return -LX_ENOSYS;
}

/* ---------------- public entry ---------------- */
static int lx_run_program_ex(char **argv, int argc, u64 base, u64 size, int gui) {
    if (!base || !size) {
        kputs_a("lxrun: no Linux program module (boot with busybox module attached)\r\n", 0x0C);
        return 127;
    }
    u64 old_start = lx_mod_start, old_size = lx_mod_size;
    lx_mod_start = base; lx_mod_size = size;
    if (gui && lx_gui_enter() != 0) {
        lx_mod_start = old_start; lx_mod_size = old_size;
        kputs_a("lxgui: graphical framebuffer mode is required for Linux GUI apps\r\n", 0x0C);
        return 127;
    }
    u64 ep[2]; u64 phdr = 0; u16 phnum = 0, phent = 0;
    u64 end = lx_load_elf(ep, &phdr, &phnum, &phent);
    if (!end) { if (gui) lx_gui_leave(); lx_mod_start = old_start; lx_mod_size = old_size; return 127; }
    lx_heap_used = 0;
    lx_brk_cur = (u64)lx_brk_arena; lx_brk_end = (u64)lx_brk_arena + sizeof(lx_brk_arena);
    lx_fd_reset(); lx_syscall_count = 0; lx_unsup_n = 0; lx_exit_code = -1;
    lx_kstack_top = (u64)(lx_kstack + sizeof(lx_kstack));
    lx_kstack_top &= ~15ULL;
    u64 sp = lx_build_stack(argv, argc, ep[0], phdr, phnum, phent, end);
    int code = lx_enter((void *)ep[0], (void *)sp);
    if (gui) lx_gui_leave();
    lx_mod_start = old_start; lx_mod_size = old_size;
    return code & 0xff;
}
static int lx_run_program(char **argv, int argc) {
    return lx_run_program_ex(argv, argc, lx_mod_start, lx_mod_size, 0);
}

#endif