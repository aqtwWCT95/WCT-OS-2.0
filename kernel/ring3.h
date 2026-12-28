/* WCT-OS 2.0 ring3 preemptive user processes + isolated page tables.
 * Two tiny user programs run at CPL3 with per-process CR3 page tables (user region at 4 GiB,
 * kernel low mappings supervisor-only), preempted by PIT IRQ0 (100 Hz), syscalls via int 0x80. */
#ifndef WCT_RING3_H
#define WCT_RING3_H

#define R3_MAX 2
#define R3_VBASE 0x100000000ULL          /* 4 GiB: user virtual base */
#define R3_STACK_TOP (R3_VBASE + 0x10000ULL)
#define R3_PAGES 8

static const unsigned char r3_prog[] = {
    0xb8,0x02,0x00,0x00,0x00,0xcd,0x80,0x41,0x89,0xc4,0x48,0x8d,0x3d,0x23,0x00,0x00,
    0x00,0xbe,0x13,0x00,0x00,0x00,0xb8,0x01,0x00,0x00,0x00,0xcd,0x80,0x45,0x31,0xed,
    0x41,0xff,0xc5,0x41,0x81,0xfd,0x00,0xc2,0xeb,0x0b,0x72,0xf4,0x31,0xff,0x31,0xc0,
    0xcd,0x80,0xeb,0xfe,0x48,0x65,0x6c,0x6c,0x6f,0x20,0x66,0x72,0x6f,0x6d,0x20,0x52,
    0x49,0x4e,0x47,0x20,0x33,0x21,0x0a,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90
};

typedef struct {
    int used, alive, pid;
    u64 cr3;
    u64 ctx[20];
    u64 pml4[512] __attribute__((aligned(4096)));
    u64 pdpt[512] __attribute__((aligned(4096)));
    u64 pd[512]   __attribute__((aligned(4096)));
    u64 pt[512]   __attribute__((aligned(4096)));
} R3Proc;

static R3Proc r3_procs[R3_MAX];
static u8 r3_pages[R3_MAX][R3_PAGES * 4096] __attribute__((aligned(4096)));
static u8 r3_kstack[32768] __attribute__((aligned(16)));
static u64 r3_gdt[8] __attribute__((aligned(16)));
static u8 r3_tss[108] __attribute__((aligned(16)));
static u64 r3_idt[256][2] __attribute__((aligned(16)));
static int r3_ready;
static int r3_on;
static int r3_cur = -1;
static int r3_ticks, r3_budget, r3_switches, r3_finished;
static int r3_log_left;

extern u64 pdpt[];
extern void wct_gdt_load(void *gdtr);
extern void wct_enter_user(u64 *ctx);
extern void wct_irq0_stub(void);
extern void wct_syscall_stub(void);
extern void wct_exc_stub(void);

static inline void r3_cr3(u64 v) { __asm__ volatile("movq %0,%%cr3" ::"r"(v) : "memory"); }
static inline u64 r3_cr2(void) { u64 v; __asm__ volatile("movq %%cr2,%0" : "=r"(v)); return v; }
static void r3_ser_u64(u64 v) { for (int i = 60; i >= 0; i -= 4) { int d = (int)((v >> i) & 15); ser_c((char)(d < 10 ? '0' + d : 'a' + d - 10)); } }

static void r3_idt_gate(int vec, u64 fn, u8 attr) {
    u64 lo = (u64)(fn & 0xFFFF);
    u64 mid = (u64)((fn >> 16) & 0xFFFF);
    u64 hi = (u64)((fn >> 32) & 0xFFFFFFFFu);
    r3_idt[vec][0] = lo | (0x08ULL << 16) | ((u64)attr << 40) | (mid << 48);
    r3_idt[vec][1] = hi;
}

static void r3_cpu_init(void) {
    if (r3_ready) return;
    /* runtime GDT: 0 null, 0x08 kcode, 0x10 kdata, 0x18 udata, 0x20 ucode, 0x28 TSS */
    r3_gdt[0] = 0;
    r3_gdt[1] = 0x00AF9A000000FFFFULL;
    r3_gdt[2] = 0x00CF92000000FFFFULL;
    r3_gdt[3] = 0x00CFF2000000FFFFULL;
    r3_gdt[4] = 0x00AFFA000000FFFFULL;
    for (unsigned i = 0; i < sizeof(r3_tss); i++) r3_tss[i] = 0;
    *(u64 *)(r3_tss + 4) = (u64)(r3_kstack + sizeof(r3_kstack) - 32);   /* TSS.rsp0 */
    *(u16 *)(r3_tss + 102) = (u16)sizeof(r3_tss);                      /* iomap_base */
    u64 base = (u64)r3_tss;
    r3_gdt[5] = (103ULL & 0xFFFF) | ((base & 0xFFFFFFULL) << 16) | (0x89ULL << 40) |
                (((103ULL >> 16) & 0xFULL) << 48) | (((base >> 24) & 0xFFULL) << 56);
    r3_gdt[6] = base >> 32;
    struct { u16 lim; u64 base; } __attribute__((packed)) gdtr = { (u16)(sizeof(r3_gdt) - 1), (u64)r3_gdt };
    wct_gdt_load(&gdtr);
    /* IDT: CPU exceptions -> diagnostic stub, IRQ0 -> preemption, 0x80 -> user syscalls (DPL3) */
    for (int i = 0; i < 256; i++) { r3_idt[i][0] = 0; r3_idt[i][1] = 0; }
    for (int i = 0; i < 32; i++) r3_idt_gate(i, (u64)wct_exc_stub, 0x8E);
    r3_idt_gate(0x20, (u64)wct_irq0_stub, 0x8E);
    r3_idt_gate(0x80, (u64)wct_syscall_stub, 0xEE);
    struct { u16 lim; u64 base; } __attribute__((packed)) idtr = { (u16)(sizeof(r3_idt) - 1), (u64)r3_idt };
    __asm__ volatile("lidt %0" ::"m"(idtr));
    r3_ready = 1;
}

static void r3_pic_pit_init(void) {
    /* remap 8259 PIC to 0x20/0x28, unmask only IRQ0, PIT channel 0 mode 2 @ 100 Hz */
    outb(0x20, 0x11); outb(0xA0, 0x11);
    outb(0x21, 0x20); outb(0xA1, 0x28);
    outb(0x21, 0x04); outb(0xA1, 0x02);
    outb(0x21, 0x01); outb(0xA1, 0x01);
    outb(0x21, 0xFE); outb(0xA1, 0xFF);
    outb(0x43, 0x34);
    outb(0x40, 11932 & 0xFF); outb(0x40, (11932 >> 8) & 0xFF);
}

void wct_exception_irq(u64 *f) {
    ser_s("EXC: vec/err="); r3_ser_u64(f[0]); ser_s(" rip="); r3_ser_u64(f[1]);
    ser_s(" cs="); r3_ser_u64(f[2]); ser_s(" rflags="); r3_ser_u64(f[3]);
    ser_s(" cr2="); r3_ser_u64(r3_cr2()); ser_s(" cur="); r3_ser_u64((u64)(r3_cur + 1)); ser_s("\n");
}

static void r3_task_update(void) {
    for (int i = 0; i < R3_MAX; i++) {
        if (!r3_procs[i].used) continue;
        Task *t = proc_find(r3_procs[i].pid);
        if (!t) continue;
        if (r3_on && i == r3_cur) proc_set(t, "运行中");
        else if (r3_procs[i].alive) proc_set(t, "就绪");
        else proc_set(t, "已退出");
    }
}

static void r3_proc_init(int i, int pid) {
    R3Proc *p = &r3_procs[i];
    for (int k = 0; k < 512; k++) { p->pml4[k] = 0; p->pdpt[k] = 0; p->pd[k] = 0; p->pt[k] = 0; }
    for (unsigned k = 0; k < sizeof(p->ctx) / sizeof(p->ctx[0]); k++) p->ctx[k] = 0;
    /* kernel mappings are copied supervisor-only: PML4[0] -> private PDPT, low 4 GiB entries copied */
    for (int k = 1; k < 512; k++) p->pml4[k] = ((u64 *)pml4)[k];
    p->pml4[0] = (u64)p->pdpt | 0x7ULL;
    for (int k = 0; k < 4; k++) p->pdpt[k] = pdpt[k];
    p->pdpt[4] = (u64)p->pd | 0x7ULL;        /* 4 GiB .. 6 GiB: private user space */
    p->pd[0] = (u64)p->pt | 0x7ULL;
    u8 *pool = r3_pages[i];
    for (int pg = 0; pg < R3_PAGES; pg++) for (int k = 0; k < 4096; k++) pool[pg * 4096 + k] = 0;
    /* user pages: code at +0, data at +0x1000, stack pages 12..15 (top +0x10000) */
    p->pt[0] = (u64)(pool + 0 * 4096) | 0x7ULL;
    p->pt[1] = (u64)(pool + 1 * 4096) | 0x7ULL;
    for (int pg = 0; pg < 4; pg++) p->pt[12 + pg] = (u64)(pool + (2 + pg) * 4096) | 0x7ULL;
    for (unsigned k = 0; k < sizeof(r3_prog) && k < 4096; k++) pool[k] = r3_prog[k];
    p->cr3 = (u64)p->pml4;
    p->ctx[15] = R3_VBASE;                   /* rip */
    p->ctx[16] = 0x23;                       /* user code selector */
    p->ctx[17] = 0x202;                      /* rflags: IF=1 */
    p->ctx[18] = R3_STACK_TOP - 8;           /* user rsp */
    p->ctx[19] = 0x1B;                       /* user data/ss selector */
    p->pid = pid; p->used = 1; p->alive = 1;
}

static void r3_ensure_tasks(void) {
    for (int i = 0; i < R3_MAX; i++) {
        char nm[12]; nm[0] = 'u'; nm[1] = 'p'; nm[2] = 'r'; nm[3] = 'o'; nm[4] = 'c'; nm[5] = (char)('1' + i); nm[6] = 0;
        Task *t = proc_find_name(nm);
        if (!t) t = proc_spawn(nm, 1000, "RING3", "抢占式用户进程 (CPL3 + 独立页表)", 64, "就绪");
        if (t) r3_procs[i].pid = t->pid;
    }
}

static void r3_init(void) {
    r3_cpu_init();
    r3_pic_pit_init();
    r3_ensure_tasks();
}

static int r3_pick_next(int cur) {
    for (int d = 1; d <= R3_MAX; d++) {
        int j = (cur + d) % R3_MAX;
        if (r3_procs[j].used && r3_procs[j].alive) return j;
    }
    return -1;
}

/* timer IRQ0: save current user ctx, round-robin next, switch CR3; return 0 to exit to kernel */
u64 *wct_timer_irq(u64 *f) {
    outb(0x20, 0x20);
    if (!r3_on || r3_cur < 0) return f;
    R3Proc *p = &r3_procs[r3_cur];
    for (int i = 0; i < 20; i++) p->ctx[i] = f[i];
    r3_ticks++;
    if (r3_ticks >= r3_budget) {
        r3_finished = 1; r3_on = 0; r3_cur = -1; r3_task_update();
        r3_cr3((u64)pml4);
        return 0;
    }
    int nx = r3_pick_next(r3_cur);
    if (nx < 0) {
        r3_finished = 1; r3_on = 0; r3_cur = -1; r3_task_update();
        r3_cr3((u64)pml4);
        return 0;
    }
    if (nx != r3_cur) {
        r3_switches++;
        if (r3_log_left > 0) {
            r3_log_left--;
            ser_s("[ring3] tick="); r3_ser_u64((u64)r3_ticks);
            ser_s(" switch -> pid "); r3_ser_u64((u64)r3_procs[nx].pid);
            ser_s(" cr3="); r3_ser_u64(r3_procs[nx].cr3); ser_s("\n");
        }
    }
    r3_cur = nx;
    R3Proc *q = &r3_procs[nx];
    for (int i = 0; i < 20; i++) f[i] = q->ctx[i];
    r3_cr3(q->cr3);
    r3_task_update();
    return f;
}

/* int 0x80 syscalls: 0 exit, 1 write serial, 2 getpid, 3 yield */
u64 *wct_syscall_irq(u64 *f) {
    if (!r3_on || r3_cur < 0) return f;
    R3Proc *p = &r3_procs[r3_cur];
    u64 nr = f[0], a1 = f[6], a2 = f[5];
    if (nr == 1) {
        if (a1 >= R3_VBASE && a1 < R3_VBASE + 4096 && a2 < 4096) {
            const char *s = (const char *)a1;
            for (u64 i = 0; i < a2; i++) ser_c(s[i]);
            f[0] = a2;
        } else f[0] = (u64)-1;
        p->ctx[0] = f[0];
        return f;
    }
    if (nr == 2) { f[0] = (u64)p->pid; p->ctx[0] = f[0]; return f; }
    if (nr == 0 || nr == 3) {
        for (int i = 0; i < 20; i++) p->ctx[i] = f[i];
        if (nr == 0) { p->alive = 0; p->ctx[15] = 0; }
        int nx = r3_pick_next(r3_cur);
        if (nx < 0) { r3_finished = 1; r3_on = 0; r3_cur = -1; r3_task_update(); r3_cr3((u64)pml4); return 0; }
        r3_cur = nx;
        R3Proc *q = &r3_procs[nx];
        for (int i = 0; i < 20; i++) f[i] = q->ctx[i];
        r3_cr3(q->cr3);
        r3_task_update();
        return f;
    }
    f[0] = (u64)-1;
    return f;
}

static int r3_demo(int budget_ticks) {
    if (!r3_ready) r3_init();
    r3_ensure_tasks();
    for (int i = 0; i < R3_MAX; i++) {
        Task *t = proc_find(r3_procs[i].pid);
        r3_proc_init(i, t ? t->pid : r3_procs[i].pid);
    }
    r3_ticks = 0; r3_budget = budget_ticks > 0 ? budget_ticks : 60;
    r3_switches = 0; r3_finished = 0; r3_log_left = 16;
    r3_on = 1; r3_cur = 0;
    r3_cr3(r3_procs[0].cr3);
    r3_task_update();
    wct_enter_user(r3_procs[0].ctx);
    /* returned from scheduler: restore kernel address space and quiet the timer */
    r3_cr3((u64)pml4);
    outb(0x21, 0xFF);
    r3_on = 0; r3_cur = -1; r3_task_update();
    for (int i = 0; i < R3_MAX; i++) r3_procs[i].alive = 0;
    r3_task_update();
    return r3_switches;
}

#endif