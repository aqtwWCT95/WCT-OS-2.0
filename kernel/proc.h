/* WCT-OS 2.0 process table + user accounts (userland layer).
 * The kernel is single-threaded & cooperative, but every subsystem (init, desktop, wctsh,
 * GUI apps, lxrun) and every user process registered here is a real entry in this table;
 * `ps` and the Monitor GUI read the same live table.
 * Multiple local users are supported: each account has a name, password (empty = passwordless)
 * and a preset avatar. uid = 1000 + account index; root is always uid 0. */
#ifndef WCT_PROC_H
#define WCT_PROC_H

#define TASK_MAX 16
#define USER_MAX 8
#define AVATAR_PRESETS 6
#define AVATAR_ROOT 6
#define AVATAR_CUSTOM 7
#define AVATAR_PIX 24

typedef struct {
    char name[24];
    char pass[24];
    int avatar;                       /* 0..5 preset, 6 root, 7 user-drawn pixel avatar */
    unsigned char avatar_px[AVATAR_PIX * AVATAR_PIX];   /* palette index 0..15, row-major */
} UserAccount;

typedef struct {
    int used;
    int pid, ppid;
    int uid;                 /* 0 = root, 1000 + account index = normal user */
    char name[16];
    char kind[10];           /* 内核 / 用户态 */
    char state[16];          /* 运行中 / 就绪 / 空闲 / 已停止 / 已退出 */
    char desc[48];
    int mem_kb;
} Task;

static Task tasks[TASK_MAX];
static int task_n;
static int next_pid = 1;
static int cur_uid = 1000;       /* current logged-in user: root (0) or uid_of_user(active_user) */
static int sudo_depth;           /* root shell entered through sudo -> exit returns to normal user */
/* ---- multi-user accounts (kept in RAM, persisted to the WCTSTORE disk partition when present) ---- */
static UserAccount accounts[USER_MAX];
static int user_n = 1;
static int active_user = 0;      /* index of the currently logged-in normal account */
#define cur_user_name (accounts[active_user].name)
#define cur_user_pass (accounts[active_user].pass)
#define ROOT_PASS "root"         /* root (uid 0) password */

static void str_copy(char *d, const char *s, int cap) {
    int i = 0; while (s && s[i] && i < cap - 1) { d[i] = s[i]; i++; } d[i] = 0;
}
static int uid_of_user(int idx) { return (idx >= 0 && idx < user_n) ? 1000 + idx : 1000; }
static int user_of_uid(int uid) {
    if (uid < 1000) return -1;
    int i = uid - 1000;
    return (i >= 0 && i < user_n) ? i : -1;
}
static const char *uname_of(int uid) {
    if (uid == 0) return "root";
    int i = user_of_uid(uid);
    return i >= 0 ? accounts[i].name : "user";
}
static int accounts_find(const char *name, int except_idx) {
    for (int i = 0; i < user_n; i++)
        if (i != except_idx && strcmp_k(accounts[i].name, name) == 0) return i;
    return -1;
}
static int uname_valid(const char *n) {
    int l = 0; while (n[l]) l++;
    if (l < 2 || l > 20) return 0;
    if (!strcmp_k(n, "root")) return 0;
    for (int i = 0; i < l; i++) {
        char c = n[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
    }
    return 1;
}
static void avatar_px_default(unsigned char *px) {
    int i;
    if (!px) return;
    for (i = 0; i < AVATAR_PIX * AVATAR_PIX; i++) px[i] = 0;
    for (int y = 0; y < AVATAR_PIX; y++)
        for (int x = 0; x < AVATAR_PIX; x++) {
            int dx = x - 11, dy = y - 11;
            if (dx * dx + dy * dy <= 76) px[y * AVATAR_PIX + x] = 5;      /* yellow face */
        }
    int eyes[4][2] = { {8, 9}, {9, 9}, {14, 9}, {15, 9} };
    for (i = 0; i < 4; i++) px[eyes[i][1] * AVATAR_PIX + eyes[i][0]] = 1;
    for (int x = 8; x <= 15; x++) px[14 * AVATAR_PIX + x] = 13;
    px[13 * AVATAR_PIX + 7] = 13; px[13 * AVATAR_PIX + 16] = 13;
    px[12 * AVATAR_PIX + 7] = 13; px[12 * AVATAR_PIX + 16] = 13;
}
static int account_add(const char *name, const char *pass, int avatar, const unsigned char *px) {
    if (user_n >= USER_MAX || !uname_valid(name)) return -1;
    if (accounts_find(name, -1) >= 0) return -1;
    int i = user_n++;
    str_copy(accounts[i].name, name, (int)sizeof(accounts[i].name));
    str_copy(accounts[i].pass, pass ? pass : "", (int)sizeof(accounts[i].pass));
    if (!(avatar >= 0 && avatar < AVATAR_PRESETS) && avatar != AVATAR_CUSTOM) avatar = 0;
    accounts[i].avatar = avatar;
    if (px) {
        for (int k = 0; k < AVATAR_PIX * AVATAR_PIX; k++) accounts[i].avatar_px[k] = (unsigned char)(px[k] & 15);
    } else avatar_px_default(accounts[i].avatar_px);
    return i;
}
static void accounts_init(void) {
    for (int i = 0; i < USER_MAX; i++) {
        accounts[i].name[0] = 0; accounts[i].pass[0] = 0; accounts[i].avatar = 0;
        avatar_px_default(accounts[i].avatar_px);
    }
    user_n = 1; active_user = 0;
    str_copy(accounts[0].name, "user", (int)sizeof(accounts[0].name));
    accounts[0].pass[0] = 0;            /* default user is passwordless: boot goes straight to desktop */
    accounts[0].avatar = 0;
}
/* show the graphical login page at boot when more than one account exists or any password is set */
static int accounts_need_login(void) {
    if (user_n > 1) return 1;
    for (int i = 0; i < user_n; i++) if (accounts[i].pass[0]) return 1;
    return 0;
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
    task_n = 0; next_pid = 1;
    accounts_init();
    cur_uid = uid_of_user(active_user); sudo_depth = 0;
    proc_spawn("init", 0, "内核", "内核初始化 / init 进程", 64, "运行中");
    proc_spawn("desktop", cur_uid, "用户态", "桌面环境 (帧缓冲 GUI)", 512, "运行中");
    proc_spawn("wctsh", cur_uid, "用户态", "命令行 shell: Tab 补全 历史", 128, "空闲");
    proc_spawn("lxrun", cur_uid, "用户态", "Linux 兼容层 ELF64 加载器", 256, "就绪");
}

#endif