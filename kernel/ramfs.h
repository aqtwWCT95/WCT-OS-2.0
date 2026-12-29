/* WCT-OS 2.0 in-RAM filesystem (ramfs): hierarchical directories, per-file owner (uid),
 * shared by the shell and the GUI apps.  Index 0 is the root directory "/". */
#ifndef WCT_RAMFS_H
#define WCT_RAMFS_H

#define RAMFS_MAX 24
#define RAMFS_NAME 32
#define RAMFS_SIZE 524288

typedef struct {
    char name[RAMFS_NAME];
    char data[RAMFS_SIZE];
    int size;
    int is_dir;
    int parent;      /* index of parent dir, root's parent is -1 */
    int uid;         /* owner: 0 = root, 1000 = wct95 */
} RamFile;
static RamFile ramfs[RAMFS_MAX];
static int ramfs_n;

static int ramfs_is_bmp_name(const char *nm) {
    int n = 0; while (nm[n]) n++;
    if (n < 4) return 0;
    const char *e = nm + n - 4;
    return e[0] == '.' && (e[1] == 'b' || e[1] == 'B') && (e[2] == 'm' || e[2] == 'M') && (e[3] == 'p' || e[3] == 'P');
}
static int ramfs_is_wctapp_name(const char *nm) {
    int n = 0; while (nm[n]) n++;
    if (n < 7) return 0;
    const char *e = nm + n - 7;
    const char *x = ".wctapp";
    for (int i = 0; i < 7; i++) {
        char c = e[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if (c != x[i]) return 0;
    }
    return 1;
}
static int ramfs_is_wctapp(int i) {
    return i >= 0 && i < ramfs_n && !ramfs[i].is_dir && ramfs_is_wctapp_name(ramfs[i].name);
}
static int ramfs_is_bmp(int i) {
    return i > 0 && i < ramfs_n && !ramfs[i].is_dir && ramfs_is_bmp_name(ramfs[i].name);
}
/* find direct child `name` of dir (index), -1 if not found */
static int ramfs_child(int dir, const char *name) {
    for (int i = 1; i < ramfs_n; i++)
        if (ramfs[i].parent == dir && !strcmp_k(ramfs[i].name, name)) return i;
    return -1;
}
/* resolve an absolute/relative path starting at cwd; returns index (0 = root) or -1 */
static int ramfs_resolve(int cwd, const char *path) {
    if (!path || !path[0]) return cwd;
    int cur = (path[0] == '/' || path[0] == '\\') ? 0 : cwd;
    const char *p = path;
    while (*p == '/' || *p == '\\') p++;
    while (*p) {
        char part[RAMFS_NAME]; int j = 0;
        while (*p && *p != '/' && *p != '\\' && j < RAMFS_NAME - 1) part[j++] = *p++;
        part[j] = 0;
        while (*p == '/' || *p == '\\') p++;
        if (!part[0] || !strcmp_k(part, ".")) continue;
        if (!strcmp_k(part, "..")) { if (cur > 0 && ramfs[cur].parent >= 0) cur = ramfs[cur].parent; continue; }
        int nx = ramfs_child(cur, part);
        if (nx < 0) return -1;
        cur = nx;
    }
    return cur;
}
/* split a path into parent dir index + final component; returns 1 on success */
static int ramfs_split(int cwd, const char *path, int *par, char *base, int cap) {
    if (!path || !path[0]) return 0;
    int cur = (path[0] == '/' || path[0] == '\\') ? 0 : cwd;
    const char *p = path;
    while (*p == '/' || *p == '\\') p++;
    if (!*p) return 0;
    for (;;) {
        char part[RAMFS_NAME]; int j = 0;
        while (*p && *p != '/' && *p != '\\' && j < RAMFS_NAME - 1) part[j++] = *p++;
        part[j] = 0;
        if (*p) {
            while (*p == '/' || *p == '\\') p++;
            if (!strcmp_k(part, "..")) { if (cur > 0 && ramfs[cur].parent >= 0) cur = ramfs[cur].parent; }
            else if (strcmp_k(part, ".")) {
                int nx = ramfs_child(cur, part);
                if (nx < 0 || !ramfs[nx].is_dir) return 0;
                cur = nx;
            }
            if (!*p) return 0;
            continue;
        }
        if (!strcmp_k(part, ".") || !strcmp_k(part, "..")) return 0;
        int k = 0; while (part[k] && k < cap - 1) { base[k] = part[k]; k++; }
        base[k] = 0;
        *par = cur;
        return 1;
    }
}
static int ramfs_new(int dir, const char *name, int is_dir, int uid) {
    if (ramfs_n >= RAMFS_MAX || !name || !name[0]) return -1;
    int i = ramfs_n++;
    int j = 0; while (name[j] && j < RAMFS_NAME - 1) { ramfs[i].name[j] = name[j]; j++; }
    ramfs[i].name[j] = 0; ramfs[i].size = 0; ramfs[i].data[0] = 0;
    ramfs[i].is_dir = is_dir; ramfs[i].parent = dir; ramfs[i].uid = uid;
    return i;
}
static int ramfs_mkdir_child(int dir, const char *name, int uid) {
    int e = ramfs_child(dir, name);
    if (e >= 0) return e;
    return ramfs_new(dir, name, 1, uid);
}
static int ramfs_create_child(int dir, const char *name, int uid) {
    int e = ramfs_child(dir, name);
    if (e >= 0) return ramfs[e].is_dir ? -2 : e;
    return ramfs_new(dir, name, 0, uid);
}
static void ramfs_set_child(int dir, const char *name, const char *text, int len, int uid) {
    int i = ramfs_create_child(dir, name, uid);
    if (i < 0) return;
    if (len > RAMFS_SIZE - 1) len = RAMFS_SIZE - 1;
    for (int j = 0; j < len; j++) ramfs[i].data[j] = text[j];
    ramfs[i].data[len] = 0; ramfs[i].size = len;
}
static void ramfs_puts_child(int dir, const char *name, const char *text, int uid) {
    int l = 0; while (text[l]) l++;
    ramfs_set_child(dir, name, text, l, uid);
}
static int ramfs_can_mod(int idx) {
    if (idx <= 0) return 0;
    return cur_uid == 0 || ramfs[idx].uid == cur_uid;
}
static void ramfs_del_idx(int idx) {
    if (idx <= 0 || idx >= ramfs_n) return;
    for (int again = 1; again;) {
        again = 0;
        for (int i = 1; i < ramfs_n; i++) if (ramfs[i].parent == idx) { ramfs_del_idx(i); again = 1; break; }
    }
    if (idx >= 0 && idx < ramfs_n) {
        for (int j = idx; j < ramfs_n - 1; j++) ramfs[j] = ramfs[j + 1];
        ramfs_n--;
    }
}
/* legacy name-only helpers (root directory) */
static int ramfs_find(const char *name) { return ramfs_child(0, name); }
static int ramfs_create(const char *name) { return ramfs_create_child(0, name, cur_uid); }
static int ramfs_mkdir(const char *name) { return ramfs_mkdir_child(0, name, cur_uid); }
static void ramfs_del(const char *name) { int i = ramfs_find(name); if (i > 0 && ramfs_can_mod(i)) ramfs_del_idx(i); }

static void ramfs_init(void) {
    ramfs_n = 0;
    /* index 0 = root directory */
    ramfs[0].name[0] = '/'; ramfs[0].name[1] = 0; ramfs[0].size = 0; ramfs[0].is_dir = 1;
    ramfs[0].parent = -1; ramfs[0].uid = 0; ramfs_n = 1;
    ramfs_mkdir_child(0, "home", 0);
    ramfs_mkdir_child(0, "docs", 0);
    ramfs_puts_child(0, "readme.txt",
        "欢迎使用 WCT OS 2.0！\r\n"
        "用户文件保存在真实 FAT32 分区的 /WCTUSER 目录中（属于 root 的示例只读）。\r\n"
        "\r\n"
        "桌面：单击图标打开应用，拖动标题栏移动窗口，右上角 × 关闭。\r\n"
        "终端：mkdir / touch / write 新建的文件夹和文件会出现在桌面上。\r\n"
        "用户：默认 wct95，输入 sudo su 提权为 root，exit 返回。\r\n", 0);
    ramfs_puts_child(0, "hello.txt", "Hello from WCT OS 2.0 ramfs!\r\n", 1000);
    ramfs_puts_child(0, "note.txt", "WCT OS 2.0 记事本\r\n在这里输入文字，F2 保存。\r\n", 1000);
    ramfs_puts_child(0, "hello.py",
        "# WCT OS 2.0 embedded MicroPython demo\r\n"
        "def fib(n):\r\n"
        "    a, b = 0, 1\r\n"
        "    for _ in range(n):\r\n"
        "        print(a, end=' ')\r\n"
        "        a, b = b, a + b\r\n"
        "    print()\r\n"
        "print('Hello from MicroPython on WCT OS 2.0!')\r\n"
        "print('中文输出测试：你好，WCT OS 2.0！')\r\n"
        "fib(10)\r\n", 1000);
}

#endif