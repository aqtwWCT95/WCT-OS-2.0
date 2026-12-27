/* WCT-OS 2.0 process table + user accounts (userland layer).
 * The kernel is single-threaded & cooperative, but every subsystem (init, desktop, wctsh,
 * GUI apps, lxrun) and every user process registered here is a real entry in this table;
 * `ps` and the Monitor GUI read the same live table. */
#ifndef WCT_PROC_H
#define WCT_PROC_H

#define TASK_MAX 16

typedef struct {
    int used;
    int pid, ppid;
    int uid;                 /* 0 = root, 1000 = wct95 */
    char name[16];
    char kind[10];           /* 内核 / 用户态 */
    char state[16];          /* 运行中 / 就绪 / 空闲 / 已停止 / 已退出 */
    char desc[48];
    int mem_kb;
} Task;

static Task tasks[TASK_MAX];
static int task_n;
static int next_pid = 1;
static int cur_uid = 1000;       /* current logged-in user: wct95 (uid 1000) */
static int sudo_depth;           /* root shell entered through sudo -> exit returns to wct95 */
/* ---- user accounts (kept in RAM, persisted to the WCTSTORE disk partition when present) ---- */
static char user_name[24] = "user";    /* default normal user (uid 1000); no password until set */
static char user_pass[24] = "";        /* empty = no password -> boot goes straight to the desktop */
#define ROOT_PASS "root"                /* root (uid 0) password */

static void str_copy(char *d, const char *s, int cap) {
    int i = 0; while (s && s[i] && i < cap - 1) { d[i] = s[i]; i++; } d[i] = 0;
}
static const char *uname_of(int uid) { return uid == 0 ? "root" : user_name; }
static int uname_valid(const char *n) {
    int l = 0; while (n[l]) l++;
    if (l < 2 || l > 16) return 0;
    if (!strcmp_k(n, "root")) return 0;
    for (int i = 0; i < l; i++) {
        char c = n[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
    }
    return 1;
}
static Task *proc_spawn(const char *name, int uid, const char *kind, const char *desc, int mem_kb, const char *state) {
    if (task_n >= TASK_MAX) return 0;
    Task *t = &tasks[task_n++];
    t->used = 1; t->pid = next_pid++; t->ppid = 1; t->uid = uid; t->mem_kb = mem_kb;
    str_copy(t->name, name, (int)sizeof(t->name));
    str_copy(t->kind, kind, (int)sizeof(t->kind));
    str_copy(t->state, state, (int)sizeof(t->state));
    str_copy(t->desc, desc, (int)sizeof(t->desc));
    return t;
}
static Task *proc_find(int pid) {
    for (int i = 0; i < task_n; i++) if (tasks[i].used && tasks[i].pid == pid) return &tasks[i];
    return 0;
}
static Task *proc_find_name(const char *name) {
    for (int i = 0; i < task_n; i++) if (tasks[i].used && !strcmp_k(tasks[i].name, name)) return &tasks[i];
    return 0;
}
static void proc_set(Task *t, const char *state) { if (t) str_copy(t->state, state, (int)sizeof(t->state)); }
/* register a running GUI app as a user process; returns pid (or 0) */
static int proc_app_start(const char *name, const char *desc, int mem_kb) {
    Task *t = proc_spawn(name, cur_uid, "用户态", desc, mem_kb, "运行中");
    return t ? t->pid : 0;
}
static void proc_app_end(int pid) {
    Task *t = proc_find(pid); if (!t) return;
    /* compact the table so exited apps disappear (like reaped children) */
    int idx = (int)(t - tasks);
    for (int i = idx; i < task_n - 1; i++) tasks[i] = tasks[i + 1];
    task_n--;
}
static int proc_count(void) {
    int n = 0; for (int i = 0; i < task_n; i++) if (tasks[i].used) n++;
    return n;
}
/* drop every task whose name matches (a closed GUI window, e.g. via right-click menu) */
static void proc_kill_name(const char *name) {
    int k = 0;
    for (int i = 0; i < task_n; i++) {
        if (!tasks[i].used) continue;
        if (strcmp_k(tasks[i].name, name) == 0) continue;
        if (k != i) tasks[k] = tasks[i];
        k++;
    }
    task_n = k;
}
/* drop all GUI-app tasks (used when the desktop closes every window on logout / native switch) */
static void proc_cleanup_apps(void) {
    int k = 0;
    for (int i = 0; i < task_n; i++) {
        Task *t = &tasks[i];
        if (!t->used) continue;
        if (strcmp_k(t->name, "init") == 0 || strcmp_k(t->name, "desktop") == 0 ||
            strcmp_k(t->name, "wctsh") == 0 || strcmp_k(t->name, "lxrun") == 0) {
            if (k != i) tasks[k] = *t;
            k++;
        }
    }
    task_n = k;
    for (int i = 0; i < task_n; i++) tasks[i].used = 1;
}
static void proc_init(void) {
    task_n = 0; next_pid = 1; cur_uid = 1000; sudo_depth = 0;
    proc_spawn("init", 0, "内核", "内核初始化 / init 进程", 64, "运行中");
    proc_spawn("desktop", 1000, "用户态", "桌面环境 (帧缓冲 GUI)", 512, "运行中");
    proc_spawn("wctsh", 1000, "用户态", "命令行 shell: Tab 补全 历史", 128, "空闲");
    proc_spawn("lxrun", 1000, "用户态", "Linux 兼容层 ELF64 加载器", 256, "就绪");
}

#endif