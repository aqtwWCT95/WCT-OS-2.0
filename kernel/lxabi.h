/* lxabi.h — WCT-OS kernel native Linux x86-64 ABI layer
 * Kios-style: our own ELF64 loader + SYSCALL dispatch, no VM, ring0.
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

struct lx_fd { int used; int dir; int idx; u64 off; };
static struct lx_fd lx_fds[32];

#define LX_ENOSYS 38
#define LX_ENOENT 2
#define LX_ENOTTY 25
#define LX_EBADF  9
#define LX_EINVAL 22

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
    for (int i = 3; i < 32; i++) if (!lx_fds[i].used) { lx_fds[i].used = 1; lx_fds[i].dir = dir; lx_fds[i].idx = idx; lx_fds[i].off = 0; return i; }
    return -1;
}
static int lx_is_busybox(const char *p) {
    if (!p) return 0;
    return (!strcmp_k(p, "/compat/bin/busybox") || !strcmp_k(p, "/bin/busybox") || !strcmp_k(p, "/bin/busybox.static") || !strcmp_k(p, "/proc/self/exe"));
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

void lx_dbg_print(u64 v) { ser_s("RET_RIP="); ser_h(v); ser_s(" RSP="); ser_h(lx_user_rsp); ser_s(" [rsp]="); ser_h(*(u64 *)lx_user_rsp); ser_s(" [+30]="); ser_h(*(u64 *)(lx_user_rsp + 0x30)); ser_s(" [+38]="); ser_h(*(u64 *)(lx_user_rsp + 0x38)); ser_s("\\n"); }
static i64 lx_sys_write(long fd, const char *buf, u64 len) {
    if (fd != 1 && fd != 2) return -LX_EBADF;
    ser_s("W0 ");
    for (u64 i = 0; i < len; i++) kputc(buf[i]);
    ser_s("W1 ");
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

static i64 lx_sys_mmap(u64 addr, u64 len, long fd, u64 off, u64 prot, u64 flags) { (void)fd; (void)off; (void)prot;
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
    ser_s("S "); ser_h(n); ser_s(" ["); ser_h(a1); ser_s(","); ser_h(a2); ser_s("]\\n");
    switch (n) {
    case 0: /* read */
        if (a1 == 0) return 0; /* EOF on console */
        { struct lx_fd *f = lx_fd_get(a1);
          if (!f) return -LX_EBADF;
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
    case 2: /* open */
        { const char *p = (const char *)a1;
          if (lx_is_dir(p)) return lx_fd_alloc(1, 0);
          if (lx_is_busybox(p)) return lx_fd_alloc(0, 0);
          if (p && (!strcmp_k(p, "/dev/null"))) return lx_fd_alloc(0, 1);
          return -LX_ENOENT; }
    case 257: /* openat */
        { const char *p = (const char *)a2;
          if (lx_is_dir(p)) return lx_fd_alloc(1, 0);
          if (lx_is_busybox(p)) return lx_fd_alloc(0, 0);
          if (p && (!strcmp_k(p, "/dev/null"))) return lx_fd_alloc(0, 1);
          return -LX_ENOENT; }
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
    case 9: return lx_sys_mmap((u64)a1, (u64)a2, a3, a4, a5, a6);
    case 10: case 11: case 28: case 24: return 0; /* mprotect,madvise,munmap,sched_yield */
    case 25: return -LX_ENOSYS; /* mremap */
    case 12: { /* brk */
        if (a1 == 0) return (long)lx_brk_cur;
        if ((u64)a1 < (u64)lx_brk_arena || (u64)a1 > (u64)(lx_brk_arena + sizeof(lx_brk_arena))) return (long)lx_brk_cur;
        if ((u64)a1 > lx_brk_cur) lx_memset((void *)lx_brk_cur, 0, (u64)a1 - lx_brk_cur);
        lx_brk_cur = (u64)a1; return (long)lx_brk_cur; }
    case 63: { struct lx_utsname *u = (struct lx_utsname *)a1;
        lx_memset(u, 0, sizeof(*u));
        const char *v[6] = { "Linux", "wct-os", "6.1.0-wct-kernel", "#1 WCT-OS native kernel (kios-style) x86_64", "x86_64", "(none)" };
        for (int i = 0; i < 6; i++) { int j = 0; while (v[i][j] && j < 64) { u->f[i][j] = v[i][j]; j++; } }
        return 0; }
    case 39: case 186: case 102: case 104: case 107: case 108: return 1; /* pid/tid/uid/gid/euid/egid */
    case 110: return 0; /* ppid */
    case 121: case 122: return 0; /* getpgid/setpgid */
    case 100: return 0; /* times */
    case 13: case 14: case 131: return 0; /* sigaction/sigprocmask/altstack */
    case 16: { /* ioctl */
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
        if (a2 == 1) return 0;          /* F_GETFD */
        if (a2 == 2) return 0;          /* F_SETFD */
        if (a2 == 3) return 0x8000;     /* F_GETFL O_RDONLY|O_LARGEFILE */
        if (a2 == 4) return 0;          /* F_SETFL */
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
    case 35: return 0; /* nanosleep */
    case 230: return 0; /* clock_nanosleep */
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
static int lx_run_program(char **argv, int argc) {
    u64 ep[2]; u64 phdr = 0; u16 phnum = 0, phent = 0;
    if (!lx_mod_start || !lx_mod_size) {
        kputs_a("lxrun: no Linux program module (boot with busybox module attached)\r\n", 0x0C);
        return 127;
    }
    u64 end = lx_load_elf(ep, &phdr, &phnum, &phent);
    if (!end) return 127;
    lx_heap_used = 0;
    lx_brk_cur = (u64)lx_brk_arena; lx_brk_end = (u64)lx_brk_arena + sizeof(lx_brk_arena);
    lx_fd_reset(); lx_syscall_count = 0; lx_unsup_n = 0; lx_exit_code = -1;
    lx_kstack_top = (u64)(lx_kstack + sizeof(lx_kstack));
    lx_kstack_top &= ~15ULL;
    kprintf("[lxrun] exec %s (entry %p, end %p)\r\n", argv[0] ? argv[0] : "?", (void *)ep[0], (void *)end);
    u64 sp = lx_build_stack(argv, argc, ep[0], phdr, phnum, phent, end);
    ser_s("ENTER "); ser_h(ep[0]); ser_s(" SP "); ser_h(sp); ser_s("\\n");
    int code = lx_enter((void *)ep[0], (void *)sp);
    ser_s("RETURNED\\n");
    if (lx_unsup_n) {
        kputs_a("[lxrun] unsupported syscalls:", 0x0E);
        for (int i = 0; i < lx_unsup_n; i++) kprintf(" %u", lx_unsup[i]);
        kputs("\r\n");
    }
    kprintf("[lxrun] exited, code %d, %u syscalls\r\n", code & 0xff, lx_syscall_count);
    return code & 0xff;
}

#endif