/* WCT OS 2.0 MicroPython port glue.
 * Included at the end of kernel.c (same translation unit) so the runtime can
 * reuse kputc(), the PS/2 keyboard queue and ramfs directly. */

#include "py/mpconfig.h"
#include "py/misc.h"
#include "py/mphal.h"
#include "py/mperrno.h"
#include "py/builtin.h"
#include "py/runtime.h"
#include "py/gc.h"
#include "py/compile.h"
#include "py/lexer.h"
#include "py/repl.h"
#include "py/objmodule.h"
#include "py/mpstate.h"
#include "py/mpprint.h"
#include "py/stackctrl.h"
#include "shared/runtime/pyexec.h"
#include "genhdr/mpversion.h"

/* The linker only needs memcpy/memset/memmove/memcmp from kernel.c.  These are
 * the small libc helpers MicroPython's freestanding core expects. */
unsigned long long strlen(const char *s) { const char *p = s; while (*p) p++; return (unsigned long long)(p - s); }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (int)(unsigned char)*a - (int)(unsigned char)*b; }
int strncmp(const char *a, const char *b, unsigned long long n) { while (n && *a && *a == *b) { a++; b++; n--; } return n ? (int)(unsigned char)*a - (int)(unsigned char)*b : 0; }
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)) {} return r; }
char *strncpy(char *d, const char *s, unsigned long long n) { unsigned long long i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return d; }
char *strchr(const char *s, int c) { for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return 0; } }
char *strrchr(const char *s, int c) { const char *last = 0; for (;; s++) { if (*s == (char)c) last = s; if (!*s) return (char *)last; } }
char *strstr(const char *h, const char *n) { if (!*n) return (char *)h; for (; *h; h++) { const char *a = h, *b = n; while (*a && *b && *a == *b) { a++; b++; } if (!*b) return (char *)h; } return 0; }
void *memchr(const void *s, int c, unsigned long long n) { const unsigned char *p = s; while (n--) { if (*p == (unsigned char)c) return (void *)p; p++; } return 0; }
void abort(void) { kputs("\r\nMicroPython: abort()\r\n"); for (;;) __asm__ volatile("cli; hlt"); }

static char mp_heap[1024 * 1024] __attribute__((aligned(16)));
static char *mpy_stack_top;
static int mp_interrupt_char = -1;
static int mpy_inited;

void mp_hal_set_interrupt_char(int c) { mp_interrupt_char = c; }

void nlr_jump_fail(void *val) {
    (void)val;
    kputs("\r\nMicroPython: nlr_jump_fail\r\n");
    for (;;) __asm__ volatile("pause");
}
void NORETURN __fatal_error(const char *msg) {
    kputs("\r\nMicroPython fatal: "); kputs(msg ? msg : "?"); kputs("\r\n");
    for (;;) __asm__ volatile("cli; hlt");
}

void mpy_vm_hook(void) {
    static u32 ctr;
    if (((++ctr) & 63u) == 0 && mp_interrupt_char == 3) {
        input_poll();
        if (kqn && keyq[kqh] == 3) {
            keyq_pop();
            mp_sched_keyboard_interrupt();
        }
    }
}

void gc_collect(void) {
    volatile u64 dummy;
    gc_collect_start();
    gc_collect_root((void **)&dummy, ((mp_uint_t)mpy_stack_top - (mp_uint_t)&dummy) / sizeof(mp_uint_t));
    gc_collect_end();
}

mp_lexer_t *mp_lexer_new_from_file(qstr filename) {
    const char *name = qstr_str(filename);
    int idx = ramfs_resolve(cwd, name);
    if (idx < 0 || ramfs[idx].is_dir) {
        mp_raise_OSError(MP_ENOENT);
    }
    return mp_lexer_new_from_str_len(filename, ramfs[idx].data, (size_t)ramfs[idx].size, 0);
}

mp_import_stat_t mp_import_stat(const char *path) {
    int idx = ramfs_resolve(cwd, path);
    if (idx >= 0 && !ramfs[idx].is_dir) return MP_IMPORT_STAT_FILE;
    return MP_IMPORT_STAT_NO_EXIST;
}

uintptr_t mp_hal_stdio_poll(uintptr_t poll_flags) { (void)poll_flags; return 0; }
mp_uint_t mp_hal_ticks_ms(void) { return (mp_uint_t)(uptime_sec() * 1000ULL); }
mp_uint_t mp_hal_ticks_us(void) { return (mp_uint_t)(uptime_sec() * 1000000ULL); }
mp_uint_t mp_hal_ticks_cpu(void) { return (mp_uint_t)uptime_sec(); }
uint64_t mp_hal_time_ns(void) { return 0; }
void mp_hal_delay_us(mp_uint_t us) { for (volatile mp_uint_t i = 0; i < us * 4; i++) __asm__ volatile("pause"); }
void mp_hal_delay_ms(mp_uint_t ms) { for (volatile mp_uint_t i = 0; i < ms; i++) mp_hal_delay_us(1000); }

mp_uint_t mp_hal_stdout_tx_strn(const char *str, size_t len) {
    for (size_t i = 0; i < len; i++) kputc(str[i]);
    return (mp_uint_t)len;
}
void mp_hal_move_cursor_back(mp_uint_t n) { while (n--) kputc('\b'); }
void mp_hal_erase_line_from_cursor(mp_uint_t n) {
    for (mp_uint_t i = 0; i < n; i++) kputc(' ');
    for (mp_uint_t i = 0; i < n; i++) kputc('\b');
}

/* keyboard -> REPL input: map extended keys to VT100 sequences and Enter to CR
 * (MicroPython's readline expects CR, while the PS/2 table yields LF). */
static int mpy_wait_key(void) {
    if (wm_active) {
        /* Cooperate with the WM: yield so it composites our terminal canvas and
         * resumes this coroutine when a key arrives (same path as read_line). */
        for (;;) {
            int k = ui_get_event();
            if (k == EV_DRAG) { if (gt_active) term_widget_redraw(); continue; }
            if (k == EV_RESIZE) { if (gt_active) term_apply_geometry(); continue; }
            if (k == EV_CLICK || k == EV_TICK) continue;
            return k;
        }
    }
    for (;;) {
        input_poll();
        if (kqn) return keyq_pop();
        if (ms_click_x >= 0) ms_click_x = -1;
        __asm__ volatile("pause");
    }
}

int mp_hal_stdin_rx_chr(void) {
    static int pend[8]; static int pn, pi;
    for (;;) {
        if (pi < pn) {
            int c = pend[pi++];
            if (pi == pn) pi = pn = 0;
            return c;
        }
        int k = mpy_wait_key();
        if (k == '\n') return '\r';
        if (k == K_UP)    { pend[0] = 27; pend[1] = '['; pend[2] = 'A'; pn = 3; pi = 0; continue; }
        if (k == K_DOWN)  { pend[0] = 27; pend[1] = '['; pend[2] = 'B'; pn = 3; pi = 0; continue; }
        if (k == K_RIGHT) { pend[0] = 27; pend[1] = '['; pend[2] = 'C'; pn = 3; pi = 0; continue; }
        if (k == K_LEFT)  { pend[0] = 27; pend[1] = '['; pend[2] = 'D'; pn = 3; pi = 0; continue; }
        if (k == K_HOME)  { pend[0] = 27; pend[1] = '['; pend[2] = 'H'; pn = 3; pi = 0; continue; }
        if (k == K_END)   { pend[0] = 27; pend[1] = '['; pend[2] = 'F'; pn = 3; pi = 0; continue; }
        if (k == K_DEL)   { pend[0] = 27; pend[1] = '['; pend[2] = '3'; pend[3] = '~'; pn = 4; pi = 0; continue; }
        if (k == K_F1 || k == K_F2) continue;
        return k;
    }
}

void mpy_init_runtime(void) {
    volatile u64 stack_dummy;
    mpy_stack_top = (char *)&stack_dummy;
    k_memset(&mp_state_ctx, 0, sizeof(mp_state_ctx));
    gc_init(mp_heap, mp_heap + sizeof(mp_heap));
    mp_stack_ctrl_init();
    mp_stack_set_limit(220 * 1024);
    mp_init();
    mp_interrupt_char = -1;
    mpy_inited = 1;
}

void mpy_deinit_runtime(void) {
    if (mpy_inited) { mp_deinit(); mpy_inited = 0; }
}

int mpy_run_repl(void) {
    mpy_init_runtime();
    kputs("MicroPython " MICROPY_VERSION_STRING " on WCT OS 2.0 (x86-64 embedded)\r\n");
    kputs("Ctrl+D 退出 REPL，Ctrl+C 中断正在运行的代码\r\n");
    int r = pyexec_friendly_repl();
    mpy_deinit_runtime();
    if (r & PYEXEC_FORCED_EXIT) kputs("MicroPython: 已退出 REPL\r\n");
    return 0;
}

int mpy_run_str(const char *src) {
    mpy_init_runtime();
    int ok = 0;
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        mp_lexer_t *lex = mp_lexer_new_from_str_len(MP_QSTR__lt_stdin_gt_, src, strlen(src), 0);
        qstr source_name = lex->source_name;
        mp_parse_tree_t parse_tree = mp_parse(lex, MP_PARSE_FILE_INPUT);
        mp_obj_t fun = mp_compile(&parse_tree, source_name, false);
        mp_hal_set_interrupt_char(3);
        mp_call_function_0(fun);
        mp_hal_set_interrupt_char(-1);
        nlr_pop();
        ok = 1;
    } else {
        mp_hal_set_interrupt_char(-1);
        if (!mp_obj_is_subclass_fast(MP_OBJ_FROM_PTR(((mp_obj_base_t *)nlr.ret_val)->type), MP_OBJ_FROM_PTR(&mp_type_SystemExit))) {
            mp_obj_print_exception(&mp_plat_print, MP_OBJ_FROM_PTR(nlr.ret_val));
        }
    }
    mpy_deinit_runtime();
    return ok;
}

int mpy_run_file(const char *path) {
    mpy_init_runtime();
    int r = pyexec_file(path);
    mpy_deinit_runtime();
    if (!r) kprintf("mpy: %s: Python 脚本执行失败\r\n", path);
    return r;
}

static void mpy_cmd(const char *raw) {
    const char *p = raw;
    while (*p && *p != ' ' && *p != '\t') p++;   /* skip the "mpy" command word */
    while (*p == ' ' || *p == '\t') p++;
    if (!*p) { mpy_run_repl(); return; }
    if (p[0] == '-' && p[1] == 'c' && (p[2] == 0 || p[2] == ' ' || p[2] == '\t')) {
        p += 2; while (*p == ' ' || *p == '\t') p++;
        char code[250]; int n = 0;
        while (*p && n < 249) code[n++] = *p++;
        while (n > 0 && (code[n - 1] == ' ' || code[n - 1] == '\t')) n--;
        if (n >= 2 && (code[0] == '"' || code[0] == '\'') && code[n - 1] == code[0]) {
            for (int i = 1; i < n - 1; i++) code[i - 1] = code[i];
            n -= 2;
        }
        code[n] = 0;
        mpy_run_str(code);
        return;
    }
    char path[128]; int n = 0;
    while (*p && *p != ' ' && *p != '\t' && n < 127) path[n++] = *p++;
    while (n > 0 && (path[n - 1] == ' ' || path[n - 1] == '\t')) n--;
    if (n >= 2 && (path[0] == '"' || path[0] == '\'') && path[n - 1] == path[0]) {
        for (int i = 1; i < n - 1; i++) path[i - 1] = path[i];
        n -= 2;
    }
    path[n] = 0;
    mpy_run_file(path);
}