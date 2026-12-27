/*
 * linuxabi.h -- WCT-LCS "Kios-style" native Linux ABI for WCT-OS.
 *
 * Unlike the VM bridge (lrun -> wct-request -> Linux VM), this layer runs
 * x86-64 Linux ELF binaries DIRECTLY inside the UEFI native shell:
 *   - own ELF64 loader (ET_EXEC, static, non-PIE, like kios64's elf64.c)
 *   - own GDT (flat 64-bit code 0x08 / data 0x10), SYSCALL via LSTAR
 *   - syscall dispatcher emulating the Linux x86-64 ABI on top of UEFI
 *     boot services (file I/O, console, memory, time, ...)
 *   - user program runs with ring0 privileges (same privilege level as the
 *     UEFI application), syscalls trap via SYSCALL and return via IRETQ.
 *
 * Reference ideas: H:\wctos\kios64 (docs/ref-notes.md, kernel/elf64.c,
 * kernel/linux_asm.S). No kios64 code is copied.
 */
#ifndef WCT_LINUXABI_H
#define WCT_LINUXABI_H

typedef long long INT64;
typedef int INT32;

/* ---- register / descriptor globals referenced from asm (do not make static) ---- */
UINT64 lx_saved_rsp;
UINT64 lx_gdt[16];
UINT64 lx_old_cs = 0, lx_old_ss = 0, lx_old_ds = 0, lx_old_es = 0;

typedef struct __attribute__((packed)) { UINT16 limit; UINT64 base; } LxDesc;
LxDesc lx_gdt_ptr;
LxDesc lx_old_gdt;

static UINT64 lx_rdmsr(UINT32 msr) {
    UINT32 lo, hi;
    __asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((UINT64)hi << 32) | lo;
}
static void lx_wrmsr(UINT32 msr, UINT64 v) {
    __asm__ volatile("wrmsr" :: "c"(msr), "a"((UINT32)v), "d"((UINT32)(v >> 32)));
}
static UINT64 lx_rdtsc(void) {
    UINT32 lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((UINT64)hi << 32) | lo;
}

/* enter: rdi = entry point, rsi = user stack pointer */
__attribute__((naked, used)) void lx_enter(UINT64 entry, UINT64 ursp) {
    __asm__ volatile(
        "pushq %rbx\n\t"
        "pushq %rbp\n\t"
        "pushq %r12\n\t"
        "pushq %r13\n\t"
        "pushq %r14\n\t"
        "pushq %r15\n\t"
        "movq %rsp, lx_saved_rsp(%rip)\n\t"
        "lgdt lx_gdt_ptr(%rip)\n\t"
        "pushq $0x48\n\t"
        "leaq 1f(%rip), %rax\n\t"
        "pushq %rax\n\t"
        "lretq\n\t"
        "1:\n\t"
        "movw $0x50, %ax\n\t"
        "movw %ax, %ss\n\t"
        "movw %ax, %ds\n\t"
        "movw %ax, %es\n\t"
        "cli\n\t"
        "movq %rdx, %rsp\n\t"
        "xorl %edx, %edx\n\t"
        "xorl %ebp, %ebp\n\t"
        "xorl %ebx, %ebx\n\t"
        "xorl %esi, %esi\n\t"
        "xorl %edi, %edi\n\t"
        "xorl %r8d, %r8d\n\t"
        "xorl %r9d, %r9d\n\t"
        "xorl %r10d, %r10d\n\t"
        "xorl %r11d, %r11d\n\t"
        "xorl %r12d, %r12d\n\t"
        "xorl %r13d, %r13d\n\t"
        "xorl %r14d, %r14d\n\t"
        "xorl %r15d, %r15d\n\t"
        "jmp *%rcx\n\t"
    );
}

/* leave: back to the loader with the original GDT / segments / stack / flags */
__attribute__((naked, used)) void lx_leave(void) {
    __asm__ volatile(
        "cli\n\t"
        "lgdt lx_old_gdt(%rip)\n\t"
        "pushq lx_old_cs(%rip)\n\t"
        "leaq 2f(%rip), %rax\n\t"
        "pushq %rax\n\t"
        "lretq\n\t"
        "2:\n\t"
        "movq lx_old_ss(%rip), %rax\n\t"
        "movw %ax, %ss\n\t"
        "movq lx_old_ds(%rip), %rax\n\t"
        "movw %ax, %ds\n\t"
        "movq lx_old_es(%rip), %rax\n\t"
        "movw %ax, %es\n\t"
        "movq lx_saved_rsp(%rip), %rsp\n\t"
        "popq %r15\n\t"
        "popq %r14\n\t"
        "popq %r13\n\t"
        "popq %r12\n\t"
        "popq %rbp\n\t"
        "popq %rbx\n\t"
        "sti\n\t"
        "ret\n\t"
    );
}

/* SYSCALL entry: frame at rdi = [rax,rdi,rsi,rdx,r10,r8,r9,rcx,r11,rbx] */
__attribute__((naked, used)) void lx_syscall_entry(void) {
    __asm__ volatile(
        "pushq %rbx\n\t"
        "pushq %r11\n\t"
        "pushq %rcx\n\t"
        "pushq %r9\n\t"
        "pushq %r8\n\t"
        "pushq %r10\n\t"
        "pushq %rdx\n\t"
        "pushq %rsi\n\t"
        "pushq %rdi\n\t"
        "pushq %rax\n\t"
        "movq %rsp, %rbx\n\t"
        "movq %rsp, %rcx\n\t"
        "andq $-16, %rsp\n\t"
        "subq $32, %rsp\n\t"
        "call lx_dispatch_frame\n\t"
        "movq %rbx, %rsp\n\t"
        "popq %rax\n\t"
        "popq %rdi\n\t"
        "popq %rsi\n\t"
        "popq %rdx\n\t"
        "popq %r10\n\t"
        "popq %r8\n\t"
        "popq %r9\n\t"
        "popq %rcx\n\t"
        "popq %r11\n\t"
        "popq %rbx\n\t"
        "pushq %r11\n\t"
        "popfq\n\t"
        "pushq $0x48\n\t"
        "pushq %rcx\n\t"
        "lretq\n\t"
    );
}

/* ---- linux types ---- */
#define LX_EPERM   1
#define LX_ENOENT  2
#define LX_EIO     5
#define LX_EBADF   9
#define LX_EAGAIN  11
#define LX_ENOMEM  12
#define LX_EACCES  13
#define LX_EEXIST  17
#define LX_ENOTDIR 20
#define LX_EISDIR  21
#define LX_EINVAL  22
#define LX_EMFILE  23
#define LX_ENOTTY  25
#define LX_ESPIPE  29
#define LX_ERANGE  34
#define LX_ENOSYS  38
#define LX_ENOTEMPTY 39
#define LX_ELOOP   40

#define LX_S_IFREG 0x8000
#define LX_S_IFDIR 0x4000
#define LX_S_IFCHR 0x2000

typedef struct {
    UINT64 st_dev, st_ino, st_nlink;
    UINT32 st_mode, st_uid, st_gid, __pad0;
    UINT64 st_rdev;
    INT64  st_size, st_blksize, st_blocks;
    UINT64 st_atime_s, st_atime_ns, st_mtime_s, st_mtime_ns, st_ctime_s, st_ctime_ns;
    INT64  __unused[3];
} LxStat;

typedef struct { UINT64 d_ino; INT64 d_off; UINT16 d_reclen; UINT8 d_type; char d_name[1]; } LxDirent64;

typedef struct {
    UINT32 mask, blksize; UINT64 attributes; UINT32 nlink, uid, gid; UINT16 mode; UINT16 spare0;
    UINT64 ino, size, blocks, attributes_mask;
    struct { INT64 sec; UINT32 nsec; INT32 pad; } atime, btime, ctime, mtime;
    UINT32 rdev_major, rdev_minor, dev_major, dev_minor;
    UINT64 mnt_id; UINT32 dio_mem_align, dio_offset_align;
    UINT64 spare[12];
} LxStatx;

#define LX_MAX_FD 24
typedef struct {
    EFI_FILE_PROTOCOL *f;
    int used;
    int kind;         /* 1=stdin 2=stdout 3=stderr 4=file 5=dir */
    char path[192];   /* absolute linux path (for dirfd joins) */
    int stash;        /* pending dirent name */
    UINT16 stash_type;
    UINT64 stash_ino;
    char stash_name[128];
} LxFd;

static LxFd lx_fds[LX_MAX_FD];
static char lx_lin_cwd[192] = "/";
static char lx_exe_lin[192] = "";
static UINT64 lx_ino_next = 100;
static UINT64 lx_syscalls = 0;
static int lx_exit_code = 0, lx_finished = 0;
static UINT32 lx_unknown[16];
static int lx_unknown_n = 0;
static UINT64 lx_msr_star, lx_msr_lstar, lx_msr_sfmask, lx_msr_fs, lx_msr_gs;
static UINT64 lx_brk_base = 0, lx_brk_cur = 0, lx_brk_end = 0;
static UINT64 lx_tsc_start = 0;

static EFI_GUID lx_file_info_guid = { 0x09576E92, 0x6D3F, 0x11D2, { 0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };

static void lx_zero(void *p, UINTN n) { volatile UINT8 *b = (volatile UINT8 *)p; while (n--) *b++ = 0; }
static UINTN lx_slen(const char *s) { UINTN n = 0; while (s && s[n]) ++n; return n; }
static int lx_seq(const char *a, const char *b) { while (*a && *a == *b) { ++a; ++b; } return (unsigned char)*a == (unsigned char)*b; }
static void lx_scopy(char *d, UINTN cap, const char *s) { UINTN i = 0; for (; s && s[i] && i + 1 < cap; ++i) d[i] = s[i]; d[i] = 0; }
static UINT64 lx_err(int e) { return (UINT64)(-(long)e); }

static void lx_msg(UINTN color, const char *s) { put_colored_ascii(color, s); outln(L""); }

/* ---- path handling: linux absolute paths -> normalized linux path -> FAT path ---- */
static void lx_norm_abs(const char *in, char *out, int cap) {
    char tmp[400];
    int n = 0;
    if (!in || in[0] != '/') {
        int c = (int)lx_slen(lx_lin_cwd);
        if (c > 380) c = 380;
        for (int i = 0; i < c; ++i) tmp[n++] = lx_lin_cwd[i];
        if (n == 0 || tmp[n - 1] != '/') tmp[n++] = '/';
        for (int i = 0; in && in[i] && n < 380; ++i) tmp[n++] = in[i];
        tmp[n] = 0;
        in = tmp;
    }
    /* component stack */
    int start[32], len[32], sp = 0;
    const char *p = in;
    while (*p) {
        while (*p == '/') ++p;
        const char *q = p;
        while (*q && *q != '/') ++q;
        int l = (int)(q - p);
        if (l > 0) {
            if (l == 1 && p[0] == '.') { /* skip */ }
            else if (l == 2 && p[0] == '.' && p[1] == '.') { if (sp > 0) --sp; }
            else if (sp < 32) { start[sp] = (int)(p - in); len[sp] = l; ++sp; }
        }
        p = q;
    }
    int o = 0;
    if (sp == 0) { out[0] = '/'; out[1] = 0; return; }
    for (int i = 0; i < sp && o < cap - 2; ++i) {
        out[o++] = '/';
        for (int k = 0; k < len[i] && o < cap - 1; ++k) out[o++] = in[start[i] + k];
    }
    out[o] = 0;
}

/* absolute normalized linux path -> FAT path (root-relative, backslashes);
 * "/fat/..." and "/fat" map to the FAT root, "/usbN/..." stays "\usbN\..." */
static void lx_to_fat(const char *lin, char *fat, int cap) {
    const char *p = lin;
    int o = 0;
    if (p[0] == '/' && p[1] == 'f' && p[2] == 'a' && p[3] == 't' && (p[4] == '/' || p[4] == 0))
        p += 4;
    fat[o++] = '\\';
    while (*p && o < cap - 2) {
        if (*p == '/') { if (o == 0 || fat[o - 1] != '\\') fat[o++] = '\\'; }
        else fat[o++] = *p;
        ++p;
    }
    if (o > 1 && fat[o - 1] == '\\') --o;
    fat[o] = 0;
}

static void lx_abs_to_wide(const char *lin, CHAR16 *w, int cap) {
    char fat[256];
    lx_to_fat(lin, fat, sizeof(fat));
    int i = 0;
    for (; fat[i] && i + 1 < cap; ++i) w[i] = (CHAR16)(unsigned char)fat[i];
    w[i] = 0;
}

/* read NUL-terminated user C string */
static int lx_cstr(UINT64 uptr, char *out, int cap) {
    if (!uptr) { out[0] = 0; return 0; }
    const char *s = (const char *)uptr;
    int i = 0;
    for (; s[i] && i + 1 < cap; ++i) out[i] = s[i];
    out[i] = 0;
    return i;
}

/* ---- fd helpers ---- */
static int lx_alloc_fd(void) {
    for (int i = 3; i < LX_MAX_FD; ++i) if (!lx_fds[i].used) return i;
    return -1;
}

static int lx_open_lin(const char *lin, UINT64 mode, int *out_kind) {
    char fat[256]; CHAR16 w[256];
    lx_to_fat(lin, fat, sizeof(fat));
    for (int i = 0; fat[i]; ++i) w[i] = (CHAR16)(unsigned char)fat[i];
    w[lx_slen(fat)] = 0;
    EFI_FILE_PROTOCOL *f = NULL;
    if (!open_path(w, &f, mode, 0) || !f) return -LX_ENOENT;
    int kind = 4;
    static UINT8 ibuf[512];
    UINTN isz = sizeof(ibuf);
    if (!EFI_IS_ERROR(f->GetInfo(f, &lx_file_info_guid, &isz, ibuf))) {
        EFI_FILE_INFO *fi = (EFI_FILE_INFO *)ibuf;
        if (fi->Attribute & EFI_FILE_DIRECTORY) kind = 5;
    }
    *out_kind = kind;
    /* out-param handle via static */
    extern EFI_FILE_PROTOCOL *lx_last_handle;
    lx_last_handle = f;
    return 0;
}
EFI_FILE_PROTOCOL *lx_last_handle = NULL;

static int lx_open_at(int dirfd, const char *upath, UINT64 flags, int *out_kind) {
    char lin[192], norm[192];
    if (upath[0] == '/') {
        lx_norm_abs(upath, norm, sizeof(norm));
    } else {
        char base[192];
        if (dirfd >= 3 && dirfd < LX_MAX_FD && lx_fds[dirfd].used && lx_fds[dirfd].path[0])
            lx_scopy(base, sizeof(base), lx_fds[dirfd].path);
        else
            lx_scopy(base, sizeof(base), lx_lin_cwd);
        int b = (int)lx_slen(base), j = 0;
        for (int i = 0; i < b && j < 180; ++i) lin[j++] = base[i];
        if (j == 0 || lin[j - 1] != '/') lin[j++] = '/';
        for (int i = 0; upath[i] && j < 190; ++i) lin[j++] = upath[i];
        lin[j] = 0;
        lx_norm_abs(lin, norm, sizeof(norm));
    }
    int acc = (int)(flags & 3); /* 0 RDONLY 1 WRONLY 2 RDWR */
    UINT64 mode = (acc == 0) ? EFI_FILE_MODE_READ : (EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE);
    if (flags & 0x40) { /* O_CREAT */
        mode |= EFI_FILE_MODE_CREATE;
        if (flags & 0x200) { /* O_TRUNC: delete first */
            char fat[256]; CHAR16 w[256];
            lx_to_fat(norm, fat, sizeof(fat));
            for (int i = 0; fat[i]; ++i) w[i] = (CHAR16)(unsigned char)fat[i];
            w[lx_slen(fat)] = 0;
            EFI_FILE_PROTOCOL *old = NULL;
            if (open_path(w, &old, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0) && old) {
                old->Delete(old);
            }
        }
    } else if (flags & 0x200) { /* O_TRUNC existing */
        char fat[256]; CHAR16 w[256];
        lx_to_fat(norm, fat, sizeof(fat));
        for (int i = 0; fat[i]; ++i) w[i] = (CHAR16)(unsigned char)fat[i];
        w[lx_slen(fat)] = 0;
        EFI_FILE_PROTOCOL *old = NULL;
        if (open_path(w, &old, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0) && old) {
            old->Delete(old);
        }
    }
    int kind = 4;
    int rc = lx_open_lin(norm, mode, &kind);
    if (rc < 0) return rc;
    int fd = lx_alloc_fd();
    if (fd < 0) { lx_last_handle->Close(lx_last_handle); return -LX_EMFILE; }
    lx_fds[fd].f = lx_last_handle;
    lx_fds[fd].used = 1;
    lx_fds[fd].kind = kind;
    lx_scopy(lx_fds[fd].path, sizeof(lx_fds[fd].path), norm);
    lx_fds[fd].stash = 0;
    return fd;
}

static void lx_close_fd(int fd) {
    if (fd >= 3 && fd < LX_MAX_FD && lx_fds[fd].used) {
        if (lx_fds[fd].f) lx_fds[fd].f->Close(lx_fds[fd].f);
        lx_fds[fd].used = 0;
        lx_fds[fd].f = NULL;
    }
}

/* EFI time -> unix seconds */
static INT64 lx_days_from_civil(INT64 y, unsigned m, unsigned d) {
    y -= m <= 2;
    INT64 era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (INT64)doe - 719468;
}
static INT64 lx_efi_unix(const EFI_TIME *t) {
    if (!t) return 0;
    INT64 days = lx_days_from_civil(t->Year, t->Month, t->Day);
    return days * 86400 + (INT64)t->Hour * 3600 + (INT64)t->Minute * 60 + t->Second;
}

static int lx_fill_stat(EFI_FILE_PROTOCOL *f, const char *lin, LxStat *st) {
    static UINT8 ibuf[640];
    UINTN isz = sizeof(ibuf);
    if (EFI_IS_ERROR(f->GetInfo(f, &lx_file_info_guid, &isz, ibuf))) return -LX_EIO;
    EFI_FILE_INFO *fi = (EFI_FILE_INFO *)ibuf;
    lx_zero(st, sizeof(*st));
    int isdir = (fi->Attribute & EFI_FILE_DIRECTORY) ? 1 : 0;
    st->st_dev = 0x57435401ULL;
    /* stable-ish inode from name */
    UINT64 h = 1469598103934665603ULL;
    for (const char *p = lin; p && *p; ++p) { h ^= (UINT8)*p; h *= 1099511628211ULL; }
    st->st_ino = h ? h : 1;
    st->st_nlink = isdir ? 2 : 1;
    st->st_mode = (isdir ? LX_S_IFDIR : LX_S_IFREG) | (isdir ? 0755 : 0755);
    st->st_size = (INT64)fi->FileSize;
    st->st_blksize = 4096;
    st->st_blocks = (INT64)((fi->FileSize + 511) / 512);
    INT64 mt = lx_efi_unix(&fi->ModificationTime);
    st->st_mtime_s = (UINT64)mt; st->st_ctime_s = (UINT64)mt; st->st_atime_s = (UINT64)mt;
    return 0;
}

static void lx_fill_statx(const LxStat *st, LxStatx *sx) {
    lx_zero(sx, sizeof(*sx));
    sx->mask = 0x7FF; /* TYPE|MODE|NLINK|UID|GID|ATIME|MTIME|CTIME|INO|SIZE|BLOCKS */
    sx->blksize = 4096;
    sx->nlink = (UINT32)st->st_nlink;
    sx->mode = (UINT16)st->st_mode;
    sx->ino = st->st_ino;
    sx->size = (UINT64)st->st_size;
    sx->blocks = (UINT64)st->st_blocks;
    sx->mtime.sec = (INT64)st->st_mtime_s; sx->ctime.sec = (INT64)st->st_ctime_s; sx->atime.sec = (INT64)st->st_atime_s;
    sx->btime.sec = (INT64)st->st_mtime_s;
    sx->dev_major = 0; sx->dev_minor = 0x101;
}

/* ---- console output with LF -> CRLF ---- */
static void lx_console_write(const char *buf, UINT64 len) {
    CHAR16 wb[128];
    int k = 0, esc = 0;
    for (UINT64 i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)buf[i];
        if (esc) { /* skip ANSI escape sequences */
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) esc = 0;
            continue;
        }
        if (c == 0x1B) { esc = 1; continue; }
        if (c == '\n') {
            wb[k++] = L'\r'; wb[k++] = L'\n';
        } else if (c == '\t') {
            for (int t = 0; t < 4 && k < 125; ++t) wb[k++] = L' ';
        } else if (c == '\r') {
            continue;
        } else if (c >= 0x20 && c < 0x7F) {
            wb[k++] = (CHAR16)c;
        } else if (c >= 0x80) {
            wb[k++] = L'?';
        }
        if (k >= 124) { wb[k] = 0; ST->ConOut->OutputString(ST->ConOut, wb); k = 0; }
    }
    if (k > 0) { wb[k] = 0; ST->ConOut->OutputString(ST->ConOut, wb); }
}

/* ---- getdents64 ---- */
static int lx_getdents64(int fd, UINT64 ubuf, UINT64 count) {
    if (fd < 0 || fd >= LX_MAX_FD || !lx_fds[fd].used) return -LX_EBADF;
    LxFd *e = &lx_fds[fd];
    if (e->kind != 5) return -LX_ENOTDIR;
    UINT64 pos = 0;
    static UINT8 dibuf[1024];
    int guard = 0;
    while (pos + 32 <= count && guard++ < 4096) {
        char name[128]; int dtype = 8;
        if (e->stash) {
            lx_scopy(name, sizeof(name), e->stash_name);
            dtype = e->stash_type;
            e->stash = 0;
        } else {
            UINTN sz = sizeof(dibuf);
            if (EFI_IS_ERROR(e->f->Read(e->f, &sz, dibuf)) || sz == 0) break;
            EFI_FILE_INFO *fi = (EFI_FILE_INFO *)dibuf;
            if (!fi->FileName[0]) break;
            int j = 0;
            while (fi->FileName[j] && j < 120) { name[j] = (char)fi->FileName[j]; ++j; }
            name[j] = 0;
            if (lx_seq(name, ".") || lx_seq(name, "..")) continue;
            if (fi->Attribute & EFI_FILE_DIRECTORY) dtype = 4;
        }
        int nl = (int)lx_slen(name);
        UINT16 reclen = (UINT16)((19 + nl + 1 + 7) & ~7);
        if (pos + reclen > count) {
            if (!e->stash) {
                e->stash = 1; e->stash_type = (UINT16)dtype;
                lx_scopy(e->stash_name, sizeof(e->stash_name), name);
            }
            break;
        }
        LxDirent64 *d = (LxDirent64 *)(ubuf + pos);
        d->d_ino = ++lx_ino_next;
        d->d_off = (INT64)(pos + reclen);
        d->d_reclen = reclen;
        d->d_type = (UINT8)dtype;
        for (int i = 0; i <= nl; ++i) d->d_name[i] = name[i];
        pos += reclen;
    }
    return (int)pos;
}

/* ---- random ---- */
static UINT64 lx_rng_state = 0x9E3779B97F4A7C15ULL;
static UINT64 lx_rand64(void) {
    UINT64 x = lx_rng_state ^ lx_rdtsc();
    x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
    lx_rng_state = x;
    return x * 2685821657736338717ULL;
}

/* ---- syscall dispatcher ---- */
static UINT64 lx_dispatch(UINT64 n, UINT64 a0, UINT64 a1, UINT64 a2, UINT64 a3, UINT64 a4, UINT64 a5) {
    (void)a5;
    switch (n) {
    case 0: { /* read */
        int fd = (int)a0;
        if (fd == 0) return 0; /* stdin EOF (no keyboard bridge yet) */
        if (fd < 3 || fd >= LX_MAX_FD || !lx_fds[fd].used) return lx_err(LX_EBADF);
        UINTN sz = (UINTN)a2;
        if (EFI_IS_ERROR(lx_fds[fd].f->Read(lx_fds[fd].f, &sz, (VOID *)a1))) return lx_err(LX_EIO);
        return sz;
    }
    case 1: { /* write */
        int fd = (int)a0;
        if (fd == 1 || fd == 2) { lx_console_write((const char *)a1, a2); return a2; }
        if (fd < 3 || fd >= LX_MAX_FD || !lx_fds[fd].used) return lx_err(LX_EBADF);
        UINTN sz = (UINTN)a2;
        if (EFI_IS_ERROR(lx_fds[fd].f->Write(lx_fds[fd].f, &sz, (VOID *)a1))) return lx_err(LX_EIO);
        return sz;
    }
    case 20: { /* writev */
        const UINT64 *iov = (const UINT64 *)a1;
        UINT64 total = 0;
        for (UINT64 i = 0; i < a2; ++i) {
            total += lx_dispatch(1, a0, iov[i * 2], iov[i * 2 + 1], 0, 0, 0);
        }
        return total;
    }
    case 2: { /* open */
        char p[192];
        lx_cstr(a0, p, sizeof(p));
        int kind = 4;
        int rc = lx_open_at(-1, p, a1, &kind);
        return rc < 0 ? (UINT64)rc : (UINT64)rc;
    }
    case 257: { /* openat */
        char p[192];
        lx_cstr(a1, p, sizeof(p));
        int kind = 4;
        int rc = lx_open_at((int)a0, p, a2, &kind);
        return rc < 0 ? (UINT64)rc : (UINT64)rc;
    }
    case 3: lx_close_fd((int)a0); return 0;
    case 8: { /* lseek */
        int fd = (int)a0;
        if (fd < 3 || fd >= LX_MAX_FD || !lx_fds[fd].used) return lx_err(LX_EBADF);
        EFI_FILE_PROTOCOL *f = lx_fds[fd].f;
        if (a2 == 0) { /* SET */
            if (EFI_IS_ERROR(f->SetPosition(f, a1))) return lx_err(LX_EINVAL);
        } else if (a2 == 1) { /* CUR */
            UINT64 cur = 0;
            f->GetPosition(f, &cur);
            cur = (UINT64)((INT64)cur + (INT64)a1);
            if (EFI_IS_ERROR(f->SetPosition(f, cur))) return lx_err(LX_EINVAL);
        } else { /* END */
            static UINT8 ibuf[640]; UINTN isz = sizeof(ibuf);
            UINT64 size = 0;
            if (!EFI_IS_ERROR(f->GetInfo(f, &lx_file_info_guid, &isz, ibuf))) size = ((EFI_FILE_INFO *)ibuf)->FileSize;
            INT64 np = (INT64)size + (INT64)a1;
            if (np < 0) np = 0;
            if (EFI_IS_ERROR(f->SetPosition(f, (UINT64)np))) return lx_err(LX_EINVAL);
        }
        UINT64 pos = 0; f->GetPosition(f, &pos);
        return pos;
    }
    case 4: case 5: case 6: { /* stat / fstat / lstat */
        LxStat st; lx_zero(&st, sizeof(st));
        if (n == 5) {
            int fd = (int)a0;
            if (fd < 3 || fd >= LX_MAX_FD || !lx_fds[fd].used) {
                if (fd >= 0 && fd <= 2) { st.st_mode = LX_S_IFCHR | 0600; st.st_nlink = 1; st.st_dev = 0x57435401ULL; st.st_ino = 1 + fd; lx_zero((void *)a1, sizeof(LxStat)); memcpy((void *)a1, &st, sizeof(st)); return 0; }
                return lx_err(LX_EBADF);
            }
            if (lx_fill_stat(lx_fds[fd].f, lx_fds[fd].path, &st) < 0) return lx_err(LX_EIO);
            memcpy((void *)a1, &st, sizeof(st));
            return 0;
        }
        char p[192], norm[192]; lx_cstr(a0, p, sizeof(p));
        lx_norm_abs(p, norm, sizeof(norm));
        int kind; int rc = lx_open_lin(norm, EFI_FILE_MODE_READ, &kind);
        if (rc < 0) return (UINT64)rc;
        EFI_FILE_PROTOCOL *f = lx_last_handle;
        if (lx_fill_stat(f, norm, &st) < 0) { f->Close(f); return lx_err(LX_EIO); }
        f->Close(f);
        memcpy((void *)a1, &st, sizeof(st));
        return 0;
    }
    case 262: { /* newfstatat(dirfd, path, stat, flags) */
        char p[192];
        if (a3 & 0x1000) { /* AT_EMPTY_PATH -> fstat on fd */
            return lx_dispatch(5, a0, a2, 0, 0, 0, 0);
        }
        lx_cstr(a1, p, sizeof(p));
        if (!p[0]) {
            return lx_dispatch(5, a0, a2, 0, 0, 0, 0);
        }
        char lin[192], norm[192];
        if (p[0] == '/') lx_norm_abs(p, norm, sizeof(norm));
        else {
            char base[192];
            if ((int)a0 >= 3 && (int)a0 < LX_MAX_FD && lx_fds[(int)a0].used) lx_scopy(base, sizeof(base), lx_fds[(int)a0].path);
            else lx_scopy(base, sizeof(base), lx_lin_cwd);
            int b = (int)lx_slen(base), j = 0;
            for (int i = 0; i < b && j < 180; ++i) lin[j++] = base[i];
            if (j == 0 || lin[j - 1] != '/') lin[j++] = '/';
            for (int i = 0; p[i] && j < 190; ++i) lin[j++] = p[i];
            lin[j] = 0;
            lx_norm_abs(lin, norm, sizeof(norm));
        }
        int kind; int rc = lx_open_lin(norm, EFI_FILE_MODE_READ, &kind);
        if (rc < 0) return (UINT64)rc;
        EFI_FILE_PROTOCOL *f = lx_last_handle;
        LxStat st;
        if (lx_fill_stat(f, norm, &st) < 0) { f->Close(f); return lx_err(LX_EIO); }
        f->Close(f);
        memcpy((void *)a2, &st, sizeof(st));
        return 0;
    }
    case 332: { /* statx(dirfd, path, flags, mask, statxbuf) */
        LxStat st; lx_zero(&st, sizeof(st));
        char p[192];
        lx_cstr(a1, p, sizeof(p));
        char lin[192], norm[192];
        if (p[0] == '/') lx_norm_abs(p, norm, sizeof(norm));
        else {
            char base[192];
            lx_scopy(base, sizeof(base), lx_lin_cwd);
            int b = (int)lx_slen(base), j = 0;
            for (int i = 0; i < b && j < 180; ++i) lin[j++] = base[i];
            if (j == 0 || lin[j - 1] != '/') lin[j++] = '/';
            for (int i = 0; p[i] && j < 190; ++i) lin[j++] = p[i];
            lin[j] = 0;
            lx_norm_abs(lin, norm, sizeof(norm));
        }
        int kind; int rc = lx_open_lin(norm, EFI_FILE_MODE_READ, &kind);
        if (rc < 0) return (UINT64)rc;
        EFI_FILE_PROTOCOL *f = lx_last_handle;
        if (lx_fill_stat(f, norm, &st) < 0) { f->Close(f); return lx_err(LX_EIO); }
        f->Close(f);
        LxStatx sx; lx_fill_statx(&st, &sx);
        memcpy((void *)a4, &sx, sizeof(sx));
        return 0;
    }
    case 9: { /* mmap */
        if ((a3 & 0x20) || a4 == (UINT64)-1) { /* MAP_ANONYMOUS */
            UINT64 pages = (a1 + 4095) / 4096;
            if (pages == 0) pages = 1;
            EFI_PHYSICAL_ADDRESS addr = 0;
            if (EFI_IS_ERROR(ST->BootServices->AllocatePages(0, 0, (UINTN)pages, &addr))) return lx_err(LX_ENOMEM);
            lx_zero((void *)addr, pages * 4096);
            return (UINT64)addr;
        }
        return lx_err(LX_ENOSYS);
    }
    case 10: case 11: case 28: case 221: return 0; /* mprotect / munmap / madvise / fadvise */
    case 12: { /* brk */
        if (a0 == 0) return lx_brk_cur;
        if (a0 >= lx_brk_base && a0 <= lx_brk_end) { lx_brk_cur = a0; return lx_brk_cur; }
        return lx_brk_cur;
    }
    case 13: case 14: case 131: return 0; /* rt_sigaction / rt_sigprocmask / sigaltstack */
    case 16: { /* ioctl */
        UINT64 req = a1;
        if (req == 0x5413) { /* TIOCGWINSZ */
            UINT16 *ws = (UINT16 *)a2;
            ws[0] = 25; ws[1] = 80; ws[2] = 0; ws[3] = 0;
            return 0;
        }
        if (req == 0x540F || req == 0x5410 || req == 0x5411) return 0; /* pgrp */
        return lx_err(LX_ENOTTY);
    }
    case 17: { /* pread64 */
        int fd = (int)a0;
        if (fd < 3 || fd >= LX_MAX_FD || !lx_fds[fd].used) return lx_err(LX_EBADF);
        EFI_FILE_PROTOCOL *f = lx_fds[fd].f;
        UINT64 save = 0; f->GetPosition(f, &save);
        if (EFI_IS_ERROR(f->SetPosition(f, a3))) return lx_err(LX_EINVAL);
        UINTN sz = (UINTN)a2;
        EFI_STATUS s = f->Read(f, &sz, (VOID *)a1);
        f->SetPosition(f, save);
        return EFI_IS_ERROR(s) ? lx_err(LX_EIO) : (UINT64)sz;
    }
    case 21: { /* access */
        char p[192], norm[192]; lx_cstr(a0, p, sizeof(p));
        lx_norm_abs(p, norm, sizeof(norm));
        int kind; int rc = lx_open_lin(norm, EFI_FILE_MODE_READ, &kind);
        if (rc < 0) return (UINT64)rc;
        lx_last_handle->Close(lx_last_handle);
        return 0;
    }
    case 269: { /* faccessat */
        char p[192], norm[192]; lx_cstr(a1, p, sizeof(p));
        lx_norm_abs(p, norm, sizeof(norm));
        int kind; int rc = lx_open_lin(norm, EFI_FILE_MODE_READ, &kind);
        if (rc < 0) return (UINT64)rc;
        lx_last_handle->Close(lx_last_handle);
        return 0;
    }
    case 24: return 0; /* sched_yield */
    case 35: { /* nanosleep(req, rem) */
        if (a0) {
            const INT64 *ts = (const INT64 *)a0;
            UINT64 us = (UINT64)(ts[0] * 1000000 + ts[1] / 1000);
            UINT64 cycles = us * 2400; /* ~2.4GHz rough */
            UINT64 t0 = lx_rdtsc();
            while (lx_rdtsc() - t0 < cycles) { /* spin */ }
        }
        return 0;
    }
    case 230: { /* clock_nanosleep */
        if (a2) {
            const INT64 *ts = (const INT64 *)a2;
            UINT64 us = (UINT64)(ts[0] * 1000000 + ts[1] / 1000);
            UINT64 cycles = us * 2400;
            UINT64 t0 = lx_rdtsc();
            while (lx_rdtsc() - t0 < cycles) { }
        }
        return 0;
    }
    case 39: case 186: return 1337; /* getpid / gettid */
    case 110: return 1336;           /* getppid */
    case 111: return 1337;           /* getpgrp */
    case 102: case 107: case 104: case 108: return 0; /* uid/gid */
    case 115: return 0;              /* getgroups */
    case 60: /* exit */
    case 231: { /* exit_group */
        lx_exit_code = (int)(a0 & 0xFF);
        lx_finished = 1;
        return 0;
    }
    case 63: { /* uname */
        char *u = (char *)a0;
        lx_zero(u, 6 * 65);
        lx_scopy(u + 0, 65, "Linux");
        lx_scopy(u + 65, 65, "wct-os");
        lx_scopy(u + 130, 65, "6.1.0-wct-linuxabi");
        lx_scopy(u + 195, 65, "#1 WCT-LCS native Linux ABI (kios-style)");
        lx_scopy(u + 260, 65, "x86_64");
        lx_scopy(u + 325, 65, "(none)");
        return 0;
    }
    case 72: { /* fcntl */
        if (a1 == 1 || a1 == 2 || a1 == 3) return 0; /* F_GETFD/F_SETFD/F_GETFL */
        return 0;
    }
    case 79: { /* getcwd */
        UINT64 size = a1; char *buf = (char *)a0;
        UINTN l = lx_slen(lx_lin_cwd) + 1;
        if (l > size) return lx_err(LX_ERANGE);
        memcpy(buf, lx_lin_cwd, l);
        return (UINT64)a0;
    }
    case 80: { /* chdir */
        char p[192], norm[192]; lx_cstr(a0, p, sizeof(p));
        lx_norm_abs(p, norm, sizeof(norm));
        int kind; int rc = lx_open_lin(norm, EFI_FILE_MODE_READ, &kind);
        if (rc < 0) return (UINT64)rc;
        if (kind != 5) { lx_last_handle->Close(lx_last_handle); return lx_err(LX_ENOTDIR); }
        lx_last_handle->Close(lx_last_handle);
        lx_scopy(lx_lin_cwd, sizeof(lx_lin_cwd), norm);
        return 0;
    }
    case 89: { /* readlink */
        char p[192], norm[192]; lx_cstr(a0, p, sizeof(p));
        lx_norm_abs(p, norm, sizeof(norm));
        if (lx_seq(norm, "/proc/self/exe")) {
            UINTN l = lx_slen(lx_exe_lin);
            if ((UINT64)l > a2) l = (UINTN)a2;
            memcpy((void *)a1, lx_exe_lin, l);
            return l;
        }
        return lx_err(LX_EINVAL);
    }
    case 267: { /* readlinkat */
        char p[192], norm[192]; lx_cstr(a1, p, sizeof(p));
        lx_norm_abs(p, norm, sizeof(norm));
        if (lx_seq(norm, "/proc/self/exe")) {
            UINTN l = lx_slen(lx_exe_lin);
            if ((UINT64)l > a3) l = (UINTN)a3;
            memcpy((void *)a2, lx_exe_lin, l);
            return l;
        }
        return lx_err(LX_EINVAL);
    }
    case 96: { /* gettimeofday */
        EFI_TIME t; lx_zero(&t, sizeof(t));
        wct_get_time(&t); { 
            INT64 sec = lx_efi_unix(&t);
            if (a0) { ((INT64 *)a0)[0] = sec; ((INT64 *)a0)[1] = 0; }
        }
        return 0;
    }
    case 97: { /* getrlimit */
        UINT64 *rl = (UINT64 *)a1;
        if (!rl) return lx_err(LX_EINVAL);
        if (a0 == 3) { rl[0] = rl[1] = 8 * 1024 * 1024; }      /* RLIMIT_STACK */
        else if (a0 == 7) { rl[0] = rl[1] = 1024; }            /* RLIMIT_NOFILE */
        else { rl[0] = rl[1] = 0xFFFFFFFFFFFFFFFFULL; }
        return 0;
    }
    case 302: { /* prlimit64 */
        if (a3) {
            UINT64 *rl = (UINT64 *)a3;
            if (a1 == 3) { rl[0] = rl[1] = 8 * 1024 * 1024; }
            else if (a1 == 7) { rl[0] = rl[1] = 1024; }
            else { rl[0] = rl[1] = 0xFFFFFFFFFFFFFFFFULL; }
        }
        return 0;
    }
    case 99: { /* sysinfo */
        struct { INT64 uptime; UINT64 loads[3]; UINT64 totalram, freeram, sharedram, bufferram, totalswap, freeswap; UINT16 procs, pad; UINT32 pad2; UINT32 mem_unit; char pad3[20]; } *si;
        si = (void *)a0;
        lx_zero(si, sizeof(*si) + 20);
        si->uptime = (INT64)((lx_rdtsc() - lx_tsc_start) / 2400000000ULL);
        if (si->uptime < 1) si->uptime = 1;
        si->totalram = 512ULL * 1024 * 1024;
        si->freeram = 384ULL * 1024 * 1024;
        si->procs = 1;
        si->mem_unit = 1;
        return 0;
    }
    case 100: { /* times */
        UINT64 *tp = (UINT64 *)a0;
        if (tp) { tp[0] = 100; tp[1] = 0; tp[2] = 0; tp[3] = 0; }
        return 100;
    }
    case 158: { /* arch_prctl */
        if (a0 == 0x1002) { lx_wrmsr(0xC0000100, a1); return 0; }          /* ARCH_SET_FS */
        if (a0 == 0x1001) { lx_wrmsr(0xC0000101, a1); return 0; }          /* ARCH_SET_GS */
        if (a0 == 0x1003) { *(UINT64 *)a1 = lx_rdmsr(0xC0000100); return 0; } /* ARCH_GET_FS */
        if (a0 == 0x1004) { *(UINT64 *)a1 = lx_rdmsr(0xC0000101); return 0; }
        return lx_err(LX_EINVAL);
    }
    case 202: { /* futex */
        if (a1 == 1 || a1 == 129) return 0; /* WAKE */
        return lx_err(LX_EAGAIN);
    }
    case 204: { /* sched_getaffinity */
        lx_zero((void *)a2, 8);
        ((UINT8 *)a2)[0] = 1;
        return 8;
    }
    case 217: return lx_getdents64((int)a0, a1, a2);
    case 218: return 1337; /* set_tid_address */
    case 228: { /* clock_gettime */
        INT64 out[2] = { 0, 0 };
        if (a0 == 0 || a0 == 5) {
            EFI_TIME t; lx_zero(&t, sizeof(t));
            wct_get_time(&t); out[0] = lx_efi_unix(&t);
        } else {
            UINT64 cyc = lx_rdtsc() - lx_tsc_start;
            out[0] = (INT64)(cyc / 2400000000ULL);
            out[1] = (INT64)((cyc % 2400000000ULL) * 1000ULL / 2400000000ULL * 1000000ULL);
            if (out[1] > 999999999) out[1] = 0;
        }
        if (a1) { ((INT64 *)a1)[0] = out[0]; ((INT64 *)a1)[1] = out[1]; }
        return 0;
    }
    case 229: { /* clock_getres */
        if (a1) { ((INT64 *)a1)[0] = 0; ((INT64 *)a1)[1] = 1000000; }
        return 0;
    }
    case 273: return 0; /* set_robust_list */
    case 157: return 0; /* prctl */
    case 318: { /* getrandom */
        UINT8 *b = (UINT8 *)a0;
        for (UINT64 i = 0; i < a1; ++i) b[i] = (UINT8)(lx_rand64() >> ((i & 7) * 8));
        return a1;
    }
    case 324: case 334: return lx_err(LX_ENOSYS); /* membarrier / rseq */
    case 281: case 270: case 271: case 22: case 293: case 32: case 33:
    case 137: case 319: case 322: case 435:
        return lx_err(LX_ENOSYS);
    default:
        if (lx_unknown_n < 16) lx_unknown[lx_unknown_n++] = (UINT32)n;
        return lx_err(LX_ENOSYS);
    }
}

static void lx_finish_and_leave(void);
void lx_dispatch_frame(UINT64 *f) {
    lx_syscalls++;
    UINT64 r = lx_dispatch(f[0], f[1], f[2], f[3], f[4], f[5], f[6]);
    f[0] = r;
    if (lx_finished) lx_finish_and_leave(); /* never returns */
}

/* exit from user program: restore MSRs + GDT and jump back to loader */
static void lx_finish_and_leave(void) {
    lx_wrmsr(0xC0000081, lx_msr_star);
    lx_wrmsr(0xC0000082, lx_msr_lstar);
    lx_wrmsr(0xC0000084, lx_msr_sfmask);
    lx_wrmsr(0xC0000100, lx_msr_fs);
    lx_wrmsr(0xC0000101, lx_msr_gs);
    lx_leave();
}

/* ---- ELF64 loader ---- */
typedef struct {
    unsigned char e_ident[16];
    UINT16 e_type, e_machine;
    UINT32 e_version;
    UINT64 e_entry, e_phoff, e_shoff;
    UINT32 e_flags;
    UINT16 e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx;
} LxEhdr;
typedef struct {
    UINT32 p_type, p_flags;
    UINT64 p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align;
} LxPhdr;

#define LX_ENOEXEC_DYN    (-100)
#define LX_ENOEXEC_INTERP (-101)
#define LX_ENOEXEC_BAD    (-103)
#define LX_ENOEXEC_ADDR   (-104)

static int lx_load_elf(const char *lin, UINT64 *out_entry, UINT64 *out_phdr, UINT64 *out_phnum)
{
    int kind = 4;
    int rc = lx_open_lin(lin, EFI_FILE_MODE_READ, &kind);
    if (rc < 0) return rc;
    EFI_FILE_PROTOCOL *f = lx_last_handle;
    static UINT8 ibuf[640]; UINTN isz = sizeof(ibuf);
    UINT64 fsize = 0;
    if (!EFI_IS_ERROR(f->GetInfo(f, &lx_file_info_guid, &isz, ibuf))) fsize = ((EFI_FILE_INFO *)ibuf)->FileSize;
    if (fsize < 64) { f->Close(f); return -LX_ENOEXEC_BAD; }
    UINT64 pages = (fsize + 4095) / 4096;
    EFI_PHYSICAL_ADDRESS buf = 0;
    if (EFI_IS_ERROR(ST->BootServices->AllocatePages(0, 0, (UINTN)pages, &buf))) { f->Close(f); return -LX_ENOMEM; }
    UINT64 got = 0;
    while (got < fsize) {
        UINTN chunk = (UINTN)((fsize - got) > 0x100000 ? 0x100000 : (fsize - got));
        if (EFI_IS_ERROR(f->Read(f, &chunk, (VOID *)(UINTN)(buf + got))) || chunk == 0) break;
        got += chunk;
    }
    f->Close(f);
    LxEhdr *eh = (LxEhdr *)(UINTN)buf;
    if (eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' || eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F' ||
        eh->e_ident[4] != 2 || eh->e_machine != 62) return -LX_ENOEXEC_BAD;
    if (eh->e_type != 2) return -LX_ENOEXEC_DYN; /* ET_EXEC only (PIE / shared objects not supported) */
    if (eh->e_phnum == 0 || eh->e_phoff + (UINT64)eh->e_phnum * sizeof(LxPhdr) > fsize) return -LX_ENOEXEC_BAD;
    LxPhdr *ph = (LxPhdr *)(UINTN)(buf + eh->e_phoff);
    for (int i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type == 3) return -LX_ENOEXEC_INTERP; /* PT_INTERP: dynamically linked */
    }
    UINT64 phdr_va = 0;
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < eh->e_phnum; ++i) {
            LxPhdr *p = &ph[i];
            if (p->p_type != 1) continue; /* PT_LOAD */
            if (pass == 0) {
                UINT64 vstart = p->p_vaddr & ~0xFFFULL;
                UINT64 vend = (p->p_vaddr + p->p_memsz + 0xFFFULL) & ~0xFFFULL;
                UINT64 npages = (vend > vstart) ? (vend - vstart) / 4096 : 0;
                if (npages == 0) continue;
                EFI_PHYSICAL_ADDRESS addr = vstart;
                if (EFI_IS_ERROR(ST->BootServices->AllocatePages(2 /*AllocateAddress*/, 1 /*EfiLoaderCode*/, (UINTN)npages, &addr)))
                    return -LX_ENOEXEC_ADDR;
                lx_zero((void *)(UINTN)vstart, (UINTN)(vend - vstart));
                if (p->p_filesz > 0 && p->p_offset + p->p_filesz <= fsize)
                    memcpy((void *)(UINTN)p->p_vaddr, (const void *)(UINTN)(buf + p->p_offset), (size_t)p->p_filesz);
            } else {
                if (eh->e_phoff >= p->p_offset && eh->e_phoff < p->p_offset + p->p_filesz)
                    phdr_va = p->p_vaddr + (eh->e_phoff - p->p_offset);
            }
        }
    }
    *out_entry = eh->e_entry;
    *out_phdr = phdr_va;
    *out_phnum = eh->e_phnum;
    return 0;
}

static UINT64 lx_stack_str(UINT64 *sp, const char *s)
{
    UINTN l = lx_slen(s) + 1;
    *sp -= l;
    memcpy((void *)(UINTN)*sp, s, l);
    return *sp;
}

static UINT64 lx_build_stack(UINT64 top, char (*argv)[128], int argc, UINT64 phdr, UINT64 phnum,
                             UINT64 entry, const char *execfn)
{
    UINT64 sp = top & ~0xFULL;
    UINT64 argvp[20];
    if (argc > 19) argc = 19;
    /* random bytes */
    sp -= 16;
    for (int i = 0; i < 16; i += 8) { UINT64 r = lx_rand64(); memcpy((void *)(UINTN)(sp + i), &r, 8); }
    UINT64 rnd_ptr = sp;
    UINT64 plat_ptr = lx_stack_str(&sp, "x86_64");
    UINT64 exe_ptr = lx_stack_str(&sp, execfn);
    for (int i = 0; i < argc; ++i) argvp[i] = lx_stack_str(&sp, argv[i]);
    const char *envs[5] = { "PATH=/", "HOME=/", "TERM=linux", "LANG=C", "PWD=/" };
    int envc = 5;
    UINT64 envp[5];
    for (int i = 0; i < envc; ++i) envp[i] = lx_stack_str(&sp, envs[i]);

    UINT64 aux[38];
    int k = 0;
#define LX_AUX(t, v) do { aux[k++] = (t); aux[k++] = (v); } while (0)
    LX_AUX(3, phdr);
    LX_AUX(4, sizeof(LxPhdr));
    LX_AUX(5, phnum);
    LX_AUX(6, 4096);
    LX_AUX(7, 0);
    LX_AUX(8, 0);
    LX_AUX(9, entry);
    LX_AUX(12, 0);
    LX_AUX(13, 0);
    LX_AUX(14, 0);
    LX_AUX(11, 0);
    LX_AUX(15, plat_ptr);
    LX_AUX(16, 0);
    LX_AUX(17, 100);
    LX_AUX(23, 0);
    LX_AUX(25, rnd_ptr);
    LX_AUX(26, 0);
    LX_AUX(31, exe_ptr);
    LX_AUX(0, 0);
#undef LX_AUX
    /* pad so final sp is 16-byte aligned: qwords pushed = 38 + (envc+1) + (argc+1) + 1 */
    int total = k + (envc + 1) + (argc + 1) + 1;
    if (total & 1) { sp -= 8; *(UINT64 *)(UINTN)sp = 0; }
    for (int i = k - 1; i >= 0; --i) { sp -= 8; *(UINT64 *)(UINTN)sp = aux[i]; }
    sp -= 8; *(UINT64 *)(UINTN)sp = 0; /* envp NULL */
    for (int i = envc - 1; i >= 0; --i) { sp -= 8; *(UINT64 *)(UINTN)sp = envp[i]; }
    sp -= 8; *(UINT64 *)(UINTN)sp = 0; /* argv NULL */
    for (int i = argc - 1; i >= 0; --i) { sp -= 8; *(UINT64 *)(UINTN)sp = argvp[i]; }
    sp -= 8; *(UINT64 *)(UINTN)sp = (UINT64)argc;
    return sp;
}

static void lx_restore_and_leave(void)
{
    lx_wrmsr(0xC0000081, lx_msr_star);
    lx_wrmsr(0xC0000082, lx_msr_lstar);
    lx_wrmsr(0xC0000084, lx_msr_sfmask);
    lx_wrmsr(0xC0000100, lx_msr_fs);
    lx_wrmsr(0xC0000101, lx_msr_gs);
    lx_leave();
}

/* ---- interrupt quiescing during a Linux run ----
 * Firmware BootServices calls may re-enable interrupts; a firmware ISR firing
 * inside our syscall handler corrupts OVMF's TPL state (leaves IF=0 afterwards).
 * So mask the interrupt sources (PIC, IOAPIC redirection entries, LAPIC TPR)
 * for the whole session and restore them on return. */
static UINT8 lx_pic1_saved, lx_pic2_saved;
static UINT32 lx_ioapic_redir[24];
static int lx_ioapic_n = 0;
static UINT32 lx_lapic_tpr_saved = 0;
static int lx_irq_state = 0;
static inline UINT8 lx_inb(UINT16 port) { UINT8 v; __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static inline void lx_outb(UINT16 port, UINT8 v) { __asm__ volatile("outb %0, %1" :: "a"(v), "Nd"(port)); }
static UINT32 lx_ioapic_r(UINT8 reg) {
    volatile UINT32 *sel = (volatile UINT32 *)0xFEC00000ULL;
    volatile UINT32 *win = (volatile UINT32 *)0xFEC00010ULL;
    *sel = reg; return *win;
}
static void lx_ioapic_w(UINT8 reg, UINT32 val) {
    volatile UINT32 *sel = (volatile UINT32 *)0xFEC00000ULL;
    volatile UINT32 *win = (volatile UINT32 *)0xFEC00010ULL;
    *sel = reg; *win = val;
}
static void lx_mask_irqs(void) {
    lx_irq_state = 0;
    lx_pic1_saved = lx_inb(0x21); lx_pic2_saved = lx_inb(0xA1);
    lx_outb(0x21, 0xFF); lx_outb(0xA1, 0xFF);
    lx_ioapic_n = 0;
    UINT32 ver = lx_ioapic_r(0x01);
    if (ver != 0xFFFFFFFFu) {
        int n = ((int)((ver >> 16) & 0xFF) + 1);
        if (n > 24) n = 24;
        for (int i = 0; i < n; ++i) {
            UINT32 lo = lx_ioapic_r((UINT8)(0x10 + i * 2));
            lx_ioapic_redir[i] = lo;
            lx_ioapic_w((UINT8)(0x10 + i * 2), lo | (1u << 16));
        }
        lx_ioapic_n = n;
    }
    volatile UINT32 *lapic = (volatile UINT32 *)0xFEE00000ULL;
    lx_lapic_tpr_saved = lapic[0x80 / 4];
    lapic[0x80 / 4] = 0xFF;
    lx_irq_state = 1;
}
static void lx_unmask_irqs(void) {
    if (!lx_irq_state) return;
    volatile UINT32 *lapic = (volatile UINT32 *)0xFEE00000ULL;
    lapic[0x80 / 4] = lx_lapic_tpr_saved;
    for (int i = 0; i < lx_ioapic_n; ++i) lx_ioapic_w((UINT8)(0x10 + i * 2), lx_ioapic_redir[i]);
    lx_outb(0x21, lx_pic1_saved); lx_outb(0xA1, lx_pic2_saved);
    lx_irq_state = 0;
}

static int lx_run_program(const char *lin, char (*argv)[128], int argc)
{
    UINT64 entry = 0, phdr = 0, phnum = 0;
    int rc = lx_load_elf(lin, &entry, &phdr, &phnum);
    if (rc < 0) return rc;

    /* user stack: 128 pages = 512 KiB */
    EFI_PHYSICAL_ADDRESS stk = 0;
    if (EFI_IS_ERROR(ST->BootServices->AllocatePages(0, 0, 128, &stk))) return -LX_ENOMEM;
    UINT64 sp = lx_build_stack((UINT64)stk + 128 * 4096, argv, argc, phdr, phnum, entry, lin);

    /* brk arena: 32 MiB */
    EFI_PHYSICAL_ADDRESS arena = 0;
    if (!EFI_IS_ERROR(ST->BootServices->AllocatePages(0, 0, 8192, &arena))) {
        lx_brk_base = arena; lx_brk_cur = arena; lx_brk_end = arena + 8192ULL * 4096;
    } else { lx_brk_base = lx_brk_cur = lx_brk_end = 0; }

    /* fd table */
    for (int i = 0; i < LX_MAX_FD; ++i) { lx_fds[i].used = 0; lx_fds[i].f = NULL; lx_fds[i].kind = 0; lx_fds[i].stash = 0; }
    lx_fds[0].used = 1; lx_fds[0].kind = 1;
    lx_fds[1].used = 1; lx_fds[1].kind = 2;
    lx_fds[2].used = 1; lx_fds[2].kind = 3;
    lx_lin_cwd[0] = '/'; lx_lin_cwd[1] = 0;
    lx_ino_next = 100;
    lx_syscalls = 0; lx_unknown_n = 0; lx_finished = 0; lx_exit_code = 0;
    lx_tsc_start = lx_rdtsc();

    /* save firmware state */
    lx_msr_star = lx_rdmsr(0xC0000081);
    lx_msr_lstar = lx_rdmsr(0xC0000082);
    lx_msr_sfmask = lx_rdmsr(0xC0000084);
    lx_msr_fs = lx_rdmsr(0xC0000100);
    lx_msr_gs = lx_rdmsr(0xC0000101);
    UINT64 efer = lx_rdmsr(0xC0000080);
    __asm__ volatile("sgdt %0" : "=m"(lx_old_gdt));
    UINT16 cs, ss, ds, es;
    __asm__ volatile("mov %%cs, %0" : "=r"(cs));
    __asm__ volatile("mov %%ss, %0" : "=r"(ss));
    __asm__ volatile("mov %%ds, %0" : "=r"(ds));
    __asm__ volatile("mov %%es, %0" : "=r"(es));
    lx_old_cs = cs; lx_old_ss = ss; lx_old_ds = ds; lx_old_es = es;

    /* GDT: copy the firmware GDT (so firmware IRQ handlers keep working),
     * append our own flat ring0 segments: 0x48 = 64-bit code, 0x50 = data */
    for (int gi = 0; gi < 16; ++gi) lx_gdt[gi] = 0;
    {
        UINTN gl = (UINTN)lx_old_gdt.limit + 1;
        if (gl > 72) gl = 72;
        memcpy((void *)&lx_gdt[0], (const void *)(UINTN)lx_old_gdt.base, gl);
    }
    lx_gdt[9] = 0x00AF9A000000FFFFULL;
    lx_gdt[10] = 0x00CF92000000FFFFULL;
    lx_gdt_ptr.limit = 87;
    lx_gdt_ptr.base = (UINT64)(UINTN)&lx_gdt[0];

    /* program the syscall MSRs */
    lx_wrmsr(0xC0000080, efer | 1); /* EFER.SCE */
    lx_wrmsr(0xC0000081, ((UINT64)0x48) << 32);
    lx_wrmsr(0xC0000082, (UINT64)(UINTN)lx_syscall_entry);
    lx_wrmsr(0xC0000084, 0x40700);

    lx_mask_irqs();
    lx_enter(entry, sp);
    /* only reached through lx_leave() inside a syscall exit */
    lx_unmask_irqs();
    lx_wrmsr(0xC0000080, efer);
    __asm__ volatile("sti" ::: "memory");
    (void)lx_restore_and_leave;
    return lx_exit_code;
}

static int lx_to_fat_exists(const char *lin)
{
    int kind = 4;
    int rc = lx_open_lin(lin, EFI_FILE_MODE_READ, &kind);
    if (rc < 0) return 0;
    lx_last_handle->Close(lx_last_handle);
    return kind == 4;
}

/* ---- shell command: lxrun ---- */
static void cmd_lxrun(CHAR16 *args)
{
    const Theme *t = theme();
    if (!args[0]) {
        outc(t->accent, L"lxrun PROG [ARGS...]");
        outc(t->text, L"  run a static x86-64 Linux ELF directly (Kios-style native Linux ABI)");
        outln(L"");
        outc(t->dim, L"  no VM: own ELF loader + syscall table on top of UEFI (ring0 SYSCALL/IRETQ)");
        outln(L"");
        outc(t->dim, L"  examples: ");
        outc(t->ok, L"lxrun busybox uname -a");
        outc(t->dim, L" | ");
        outc(t->ok, L"lxrun busybox ls /fat/compat");
        outln(L"");
        outc(t->dim, L"  short names are looked up in \\compat\\bin first; dynamic ELFs still use ");
        outc(t->hint, L"lrun");
        outln(L"");
        return;
    }
    /* tokenize */
    static char tok[20][128];
    int nt = 0;
    UINTN i = 0;
    while (args[i] && nt < 20) {
        while (args[i] == L' ') ++i;
        if (!args[i]) break;
        int j = 0;
        while (args[i] && args[i] != L' ' && j < 127) {
            CHAR16 c = args[i++];
            tok[nt][j++] = (c >= 0x20 && c <= 0x7E) ? (char)c : '?';
        }
        tok[nt][j] = 0;
        ++nt;
    }
    if (nt == 0) return;
    /* resolve program */
    char cand[192], lin[192];
    int has_slash = 0;
    for (int k = 0; tok[0][k]; ++k) if (tok[0][k] == '/' || tok[0][k] == '\\') has_slash = 1;
    int found = 0;
    if (has_slash) {
        char tmp[192];
        int k = 0;
        for (; tok[0][k] && k < 190; ++k) tmp[k] = (tok[0][k] == '\\') ? '/' : tok[0][k];
        tmp[k] = 0;
        lx_norm_abs(tmp, lin, sizeof(lin));
        found = lx_to_fat_exists(lin);
    } else {
        lx_norm_abs(tok[0], lin, sizeof(lin));
        found = lx_to_fat_exists(lin);
        if (!found) {
            int n = 0;
            const char *pre = "/compat/bin/";
            for (int k = 0; pre[k]; ++k) cand[n++] = pre[k];
            for (int k = 0; tok[0][k] && n < 190; ++k) cand[n++] = tok[0][k];
            cand[n] = 0;
            lx_norm_abs(cand, lin, sizeof(lin));
            found = lx_to_fat_exists(lin);
        }
    }
    if (!found) {
        outc(t->error, L"lxrun: file not found: ");
        out_ascii_colored(t->warn, tok[0]);
        outln(L"");
        outc(t->dim, L"  static ELFs live in \\compat\\bin (e.g. busybox); for dynamic ELFs try: lrun ...");
        outln(L"");
        return;
    }
    outc(t->info, L"  [LX-ABI] ");
    outc(t->text, L"native Linux ELF: ");
    out_ascii_colored(t->hint, lin);
    outln(L"");
    int rc = lx_run_program(lin, tok, nt);
    if (rc == LX_ENOEXEC_DYN) {
        lx_msg(t->warn, "  [LX-ABI] this ELF is position-independent (ET_DYN/PIE) - rebuild with -no-pie, or run it in the VM: lrun <cmd>");
        return;
    }
    if (rc == LX_ENOEXEC_INTERP) {
        lx_msg(t->warn, "  [LX-ABI] this ELF is dynamically linked (needs glibc ld.so) - use the VM bridge: lrun <cmd>");
        return;
    }
    if (rc == LX_ENOEXEC_ADDR) {
        lx_msg(t->error, "  [LX-ABI] cannot reserve the ELF's load address (memory range occupied by firmware)");
        return;
    }
    if (rc < 0) {
        lx_msg(t->error, "  [LX-ABI] ELF load failed");
        return;
    }
    /* footer */
    outc(t->ok, L"  [LX-ABI] ");
    outc(t->text, L"exit code: ");
    put_colored_int(t->value, (UINT64)(rc & 0xFF));
    outc(t->dim, L"   syscalls: ");
    put_colored_int(t->info, lx_syscalls);
    if (lx_unknown_n > 0) {
        outc(t->warn, L"   unsupported: ");
        for (int u = 0; u < lx_unknown_n; ++u) {
            if (u) put_colored_ascii(t->dim, ",");
            put_colored_int(t->warn, lx_unknown[u]);
        }
    }
    outln(L"");
    __asm__ volatile("sti" ::: "memory");
}

#endif /* WCT_LINUXABI_H */