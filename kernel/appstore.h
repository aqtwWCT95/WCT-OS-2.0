/* WCT App Store: HTTP download / install / manage self-designed .wctapp packages.
 * Independent repository: https://github.com/aqtwWCT95/WCT-OS-Apps
 * Because the WCT OS network stack is HTTP-only, the default feed is a pure-HTTP mirror
 * of the repository (raw.githack.com), with a secondary HTTP gateway fallback. Users can
 * point 'app source' at any HTTP mirror, e.g. a LAN server: app source http://192.168.1.5:8080/ */
#ifndef WCT_APPSTORE_H
#define WCT_APPSTORE_H

#include "wctmeta.h"

#define APPSTORE_DIR "apps"
#define APPSTORE_SRC_FILE "source.txt"
#define APPSTORE_DEFAULT_SOURCE "http://raw.githack.com/aqtwWCT95/WCT-OS-Apps/main/"
#define APPSTORE_FALLBACK_SOURCE "http://api.allorigins.win/raw?url=https%3A%2F%2FaqtwWCT95.github.io%2FWCT-OS-Apps%2F"
#define APPSTORE_MAX_ENTRIES 24
#define APPSTORE_MAX_PKG 491520

static int pending_app_run = -1;   /* set by 'app run' / Files, consumed by desktop_loop */

typedef struct {
    char id[24];
    char name[44];
    char version[16];
    char author[32];
    char desc[96];
    char file[64];
    int size;
    u32 fnv;
    char icon[8];
    char color[8];
    char tag[16];
} StoreEntry;

static int appstore_starts(const char *s, const char *pre) {
    while (*pre) { if (*s != *pre) return 0; s++; pre++; }
    return 1;
}

static int appstore_valid_id(const char *s) {
    if (!s || !s[0]) return 0;
    for (int i = 0; s[i]; i++) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
    }
    return 1;
}

static int appstore_atoi(const char *s) {
    int v = 0, neg = 0;
    if (*s == '-') { neg = 1; s++; }
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
    return neg ? -v : v;
}

static u32 appstore_hex(const char *s) {
    u32 v = 0;
    while (*s) {
        int h = wct_hexval(*s);
        if (h < 0) break;
        v = (v << 4) | (u32)h;
        s++;
    }
    return v;
}

static int appstore_dir(void) {
    int d = ramfs_child(0, APPSTORE_DIR);
    if (d >= 0) return ramfs[d].is_dir ? d : -1;
    return ramfs_mkdir_child(0, APPSTORE_DIR, cur_uid);
}

static void appstore_source(char *out, int cap) {
    str_copy(out, APPSTORE_DEFAULT_SOURCE, cap);
    int d = ramfs_child(0, APPSTORE_DIR);
    if (d < 0) return;
    int f = ramfs_child(d, APPSTORE_SRC_FILE);
    if (f < 0 || ramfs[f].is_dir || ramfs[f].size <= 0) return;
    int n = ramfs[f].size;
    if (n > cap - 1) n = cap - 1;
    int o = 0;
    for (int i = 0; i < n; i++) {
        char c = ramfs[f].data[i];
        if (c == '\r' || c == '\n' || c == ' ' || c == '\t') continue;
        out[o++] = c;
    }
    out[o] = 0;
    if (!out[0]) str_copy(out, APPSTORE_DEFAULT_SOURCE, cap);
}

static int appstore_source_is_default(const char *s) {
    return !strcmp_k(s, APPSTORE_DEFAULT_SOURCE);
}

static void appstore_build_url(const char *base, const char *rel, char *out, int cap) {
    int n = 0;
    while (base[n] && n < cap - 1) { out[n] = base[n]; n++; }
    if (n > 0 && out[n - 1] != '/') out[n++] = '/';
    while (*rel == '/') rel++;
    while (*rel && n < cap - 1) out[n++] = *rel++;
    out[n] = 0;
}

static int appstore_http_once(const char *url, int cap, int *outlen, char *why, int whycap) {
    char err[64]; err[0] = 0;
    int rc = net_http_get(url, net_web_buf, 1200000, outlen, err, sizeof(err));
    if (rc == -110) {
        str_copy(why, "需要 HTTPS，当前网络栈仅支持 HTTP（可换用 HTTP 镜像或代理）", whycap);
        return -1;
    }
    if (rc < 0) {
        if (err[0]) str_copy(why, err, whycap);
        else str_copy(why, "连接失败 / 超时", whycap);
        return -1;
    }
    if (rc != 200) {
        char b[8]; int p = 0, v = rc;
        char t[8]; int tn = 0;
        if (v == 0) t[tn++] = '0';
        while (v && tn < 7) { t[tn++] = (char)('0' + v % 10); v /= 10; }
        b[p++] = 'H'; b[p++] = 'T'; b[p++] = 'T'; b[p++] = 'P'; b[p++] = ' ';
        while (tn > 0) b[p++] = t[--tn];
        b[p] = 0;
        str_copy(why, b, whycap);
        return -1;
    }
    if (*outlen > cap) {
        str_copy(why, "文件过大", whycap);
        return -1;
    }
    return 0;
}

/* download a path relative to the configured source (with fallback for the default source) */
static int appstore_fetch_rel(const char *rel, int cap, int *outlen, char *why, int whycap) {
    char base[256], url[420];
    appstore_source(base, sizeof(base));
    appstore_build_url(base, rel, url, sizeof(url));
    if (appstore_http_once(url, cap, outlen, why, whycap) == 0) return 0;
    if (appstore_source_is_default(base)) {
        char u2[512];
        appstore_build_url(APPSTORE_FALLBACK_SOURCE, rel, u2, sizeof(u2));
        char why2[64]; why2[0] = 0;
        int len2 = 0;
        if (appstore_http_once(u2, cap, &len2, why2, sizeof(why2)) == 0) { *outlen = len2; return 0; }
        if (why2[0]) str_copy(why, why2, whycap);
    }
    return -1;
}

static int appstore_parse_index(char *buf, int len, StoreEntry *ents, int max) {
    if (len <= 0) return 0;
    buf[len] = 0;
    int n = 0, pos = 0, first = 1;
    while (pos < len && n < max) {
        int st = pos;
        while (pos < len && buf[pos] != '\n') pos++;
        int en = pos;
        if (pos < len) buf[pos++] = 0;
        if (en > st && buf[en - 1] == '\r') buf[en - 1] = 0;
        char *line = buf + st;
        if (!line[0]) continue;
        if (first) {
            first = 0;
            if (!appstore_starts(line, "WCTSTORE1")) return -1;
            continue;
        }
        if (!appstore_starts(line, "app|")) continue;
        char *f[16]; int fn = 0;
        f[fn++] = line;
        for (char *q = line; *q && fn < 16; q++) {
            if (*q == '|') { *q = 0; f[fn++] = q + 1; }
        }
        if (fn < 12) continue;
        StoreEntry *e = &ents[n];
        k_memset(e, 0, sizeof(*e));
        str_copy(e->id, f[1], sizeof(e->id));
        str_copy(e->name, f[2], sizeof(e->name));
        str_copy(e->version, f[3], sizeof(e->version));
        str_copy(e->author, f[4], sizeof(e->author));
        str_copy(e->desc, f[5], sizeof(e->desc));
        str_copy(e->file, f[6], sizeof(e->file));
        e->size = appstore_atoi(f[7]);
        e->fnv = appstore_hex(f[8]);
        str_copy(e->icon, f[9], sizeof(e->icon));
        str_copy(e->color, f[10], sizeof(e->color));
        str_copy(e->tag, f[11], sizeof(e->tag));
        if (e->id[0] && e->file[0] && appstore_valid_id(e->id)) n++;
    }
    return n;
}

static int appstore_fetch_index(StoreEntry *ents, int max) {
    int len = 0;
    char why[80]; why[0] = 0;
    if (appstore_fetch_rel("index.wct", 64000, &len, why, sizeof(why)) != 0) {
        kprintf("app: 获取应用索引失败: %s\r\n", why[0] ? why : "未知错误");
        kputs("     提示: 检查网络后重试；或用 app source <http://镜像地址/> 指定 HTTP 源\r\n");
        return -1;
    }
    int n = appstore_parse_index(net_web_buf, len, ents, max);
    if (n < 0) { kputs("app: 应用索引格式错误（需要 WCTSTORE1 头）\r\n"); return -1; }
    return n;
}

static int appstore_find_installed(const char *id) {
    if (!appstore_valid_id(id)) return -1;
    int d = ramfs_child(0, APPSTORE_DIR);
    if (d < 0 || !ramfs[d].is_dir) return -1;
    char fn[40]; int n = 0;
    while (id[n] && n < 20) { fn[n] = id[n]; n++; }
    const char *ext = ".wctapp";
    for (int i = 0; ext[i]; i++) fn[n++] = ext[i];
    fn[n] = 0;
    int fi = ramfs_child(d, fn);
    return (fi >= 0 && !ramfs[fi].is_dir) ? fi : -1;
}

static void appstore_save_pkg(int fi, const char *buf, int len) {
    int n = len;
    if (n > RAMFS_SIZE - 1) n = RAMFS_SIZE - 1;
    k_memcpy(ramfs[fi].data, buf, n);
    ramfs[fi].size = n;
    ramfs[fi].data[n] = 0;
    ramfs[fi].is_dir = 0;
}

static int appstore_install_mem(const char *buf, int len, const char *expect_id, int from_net) {
    WctMeta m;
    int pr = wct_parse_meta(buf, len, &m);
    if (pr != 0) {
        kputs("app: 安装失败：不是有效的 .wctapp 包（需要 WCTAPP 1 头、key=value 元数据和 --- 分隔）\r\n");
        return -1;
    }
    if (expect_id && strcmp_k(m.id, expect_id) != 0) {
        kprintf("app: 安装失败：包内 id (%s) 与请求的 %s 不一致\r\n", m.id, expect_id);
        return -1;
    }
    if (!appstore_valid_id(m.id)) { kputs("app: 安装失败：应用 id 非法\r\n"); return -1; }
    if (len > RAMFS_SIZE - 1) { kputs("app: 安装失败：应用包超过 ramfs 单文件上限\r\n"); return -1; }
    int d = appstore_dir();
    if (d < 0) { kputs("app: 安装失败：无法创建 apps 目录\r\n"); return -1; }
    char fn[40]; int n = 0;
    while (m.id[n] && n < 20) { fn[n] = m.id[n]; n++; }
    const char *ext = ".wctapp";
    for (int i = 0; ext[i]; i++) fn[n++] = ext[i];
    fn[n] = 0;
    int fi = ramfs_child(d, fn);
    if (fi >= 0) {
        if (ramfs[fi].is_dir) { kprintf("app: 安装失败：apps/%s 是目录\r\n", fn); return -1; }
        if (!ramfs_can_mod(fi)) { kprintf("app: 安装失败：apps/%s 无写入权限（试试 sudo）\r\n", fn); return -1; }
    } else {
        fi = ramfs_create_child(d, fn, cur_uid);
        if (fi < 0) { kputs("app: 安装失败：ramfs 空间不足\r\n"); return -1; }
    }
    appstore_save_pkg(fi, buf, len);
    u32 sum = wct_fnv1a(ramfs[fi].data, len);
    kprintf("app: 已安装 %s (%s v%s) — %d 字节，FNV-1a %08x%s\r\n",
            m.name, m.id, m.version, len, sum, from_net ? " [网络下载]" : " [本地]");
    kprintf("     位置: /%s/%s   启动: app run %s  或双击桌面/文件中的 .wctapp\r\n", APPSTORE_DIR, fn, m.id);
    return fi;
}

static int appstore_contains_ci(const char *hay, const char *needle) {
    if (!needle[0]) return 1;
    for (int i = 0; hay[i]; i++) {
        int j = 0;
        while (needle[j]) {
            char a = hay[i + j], b = needle[j];
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (!a || a != b) break;
            j++;
        }
        if (!needle[j]) return 1;
    }
    return 0;
}

static void appstore_usage(void) {
    kputs("WCT 应用商店 — 自研 .wctapp 应用包下载与管理\r\n");
    kputs("用法:\r\n");
    kputs("  app install <id|http://...>   从应用源下载并安装 .wctapp（也可直接给 HTTP URL）\r\n");
    kputs("  app search [关键词]           在线搜索应用目录\r\n");
    kputs("  app list                      列出已安装应用\r\n");
    kputs("  app info <id>                 查看已安装应用信息\r\n");
    kputs("  app run <id>                  运行已安装应用（打开 WCT App Runtime 窗口）\r\n");
    kputs("  app remove <id>               卸载应用\r\n");
    kputs("  app update                    从应用源更新全部已安装应用\r\n");
    kputs("  app source [url|default]      查看/修改 HTTP 应用源（支持本地 HTTP 镜像）\r\n");
    kputs("示例: app install hello ; app run hello ; app source http://192.168.1.5:8080/\r\n");
    kputs("格式: WCTAPP 1 元数据 + --- + WCT App Script v1；校验: 大小 + FNV-1a\r\n");
}

static void appstore_list_installed(void) {
    int d = ramfs_child(0, APPSTORE_DIR);
    int count = 0;
    if (d >= 0 && ramfs[d].is_dir) {
        for (int i = 1; i < ramfs_n; i++) {
            if (ramfs[i].parent != d || ramfs[i].is_dir) continue;
            WctMeta m;
            if (wct_parse_meta(ramfs[i].data, ramfs[i].size, &m) != 0) continue;
            kprintf("  %-10s %s v%s  %d B  [%s]\r\n", m.id, m.name, m.version, ramfs[i].size, m.author);
            count++;
        }
    }
    if (!count) kputs("  (还没有安装应用) 试试: app install hello\r\n");
    else kprintf("共 %d 个应用，位于 /%s/\r\n", count, APPSTORE_DIR);
}

static void appstore_info(const char *id) {
    int fi = appstore_find_installed(id);
    if (fi < 0) { kprintf("app: %s 未安装\r\n", id); return; }
    WctMeta m;
    if (wct_parse_meta(ramfs[fi].data, ramfs[fi].size, &m) != 0) { kputs("app: 包元数据损坏\r\n"); return; }
    kprintf("  名称: %s\r\n  ID: %s\r\n  版本: %s\r\n  作者: %s\r\n  简介: %s\r\n", m.name, m.id, m.version, m.author, m.desc);
    kprintf("  文件: /%s/%s\r\n  大小: %d 字节\r\n  校验: FNV-1a %08x\r\n", APPSTORE_DIR, ramfs[fi].name, ramfs[fi].size, wct_fnv1a(ramfs[fi].data, ramfs[fi].size));
}

static void appstore_install(const char *arg) {
    if (appstore_starts(arg, "https://")) {
        kputs("app: 当前网络栈仅支持 HTTP，不能直接下载 HTTPS 包；请使用应用源或 HTTP 镜像\r\n");
        return;
    }
    if (appstore_starts(arg, "http://")) {
        int len = 0; char why[80]; why[0] = 0;
        kprintf("app: 正在下载 %s ...\r\n", arg);
        if (appstore_http_once(arg, APPSTORE_MAX_PKG, &len, why, sizeof(why)) != 0) {
            kprintf("app: 下载失败: %s\r\n", why[0] ? why : "未知错误");
            return;
        }
        appstore_install_mem(net_web_buf, len, 0, 1);
        return;
    }
    if (!appstore_valid_id(arg)) { kprintf("app: 无效应用 id: %s\r\n", arg); return; }
    StoreEntry ents[APPSTORE_MAX_ENTRIES];
    int n = appstore_fetch_index(ents, APPSTORE_MAX_ENTRIES);
    if (n < 0) return;
    int idx = -1;
    for (int i = 0; i < n; i++) if (!strcmp_k(ents[i].id, arg)) { idx = i; break; }
    if (idx < 0) {
        kprintf("app: 应用目录里没有 %s；运行 app search 查看可用应用\r\n", arg);
        return;
    }
    int len = 0; char why[80]; why[0] = 0;
    kprintf("app: 正在下载 %s v%s (%d 字节)...\r\n", ents[idx].name, ents[idx].version, ents[idx].size);
    if (appstore_fetch_rel(ents[idx].file, APPSTORE_MAX_PKG, &len, why, sizeof(why)) != 0) {
        kprintf("app: 下载失败: %s\r\n", why[0] ? why : "未知错误");
        return;
    }
    if (ents[idx].size > 0 && len != ents[idx].size) {
        kprintf("app: 下载校验失败：大小 %d != 索引 %d\r\n", len, ents[idx].size);
        return;
    }
    u32 sum = wct_fnv1a(net_web_buf, len);
    if (ents[idx].fnv != 0 && sum != ents[idx].fnv) {
        kprintf("app: 下载校验失败：FNV-1a %08x != 索引 %08x\r\n", sum, ents[idx].fnv);
        return;
    }
    appstore_install_mem(net_web_buf, len, ents[idx].id, 1);
}

static void appstore_search(const char *kw) {
    StoreEntry ents[APPSTORE_MAX_ENTRIES];
    int n = appstore_fetch_index(ents, APPSTORE_MAX_ENTRIES);
    if (n < 0) return;
    int shown = 0;
    kprintf("WCT 应用目录 (%d 个应用) 源: ", n);
    char src[200]; appstore_source(src, sizeof(src)); kputs(src); kputs("\r\n");
    for (int i = 0; i < n; i++) {
        StoreEntry *e = &ents[i];
        if (kw && kw[0] && !appstore_contains_ci(e->id, kw) && !appstore_contains_ci(e->name, kw) &&
            !appstore_contains_ci(e->desc, kw) && !appstore_contains_ci(e->tag, kw)) continue;
        kprintf("  %s  %s v%s  [%s]  %d B\r\n", e->id, e->name, e->version, e->tag, e->size);
        kprintf("      %s\r\n", e->desc);
        shown++;
    }
    if (!shown) kputs("  (没有匹配的应用)\r\n");
    else kputs("安装: app install <id>   然后 app run <id>\r\n");
}

static void appstore_remove(const char *id) {
    int fi = appstore_find_installed(id);
    if (fi < 0) { kprintf("app: %s 未安装\r\n", id); return; }
    if (!ramfs_can_mod(fi)) { kputs("app: 无删除权限（试试 sudo）\r\n"); return; }
    char nm[RAMFS_NAME];
    str_copy(nm, ramfs[fi].name, sizeof(nm));
    if (pending_app_run == fi) pending_app_run = -1;
    ramfs_del_idx(fi);
    kprintf("app: 已卸载 %s\r\n", nm);
}

static void appstore_run(const char *id) {
    int fi = appstore_find_installed(id);
    if (fi < 0) { kprintf("app: %s 未安装，先运行 app install %s\r\n", id, id); return; }
    WctMeta m;
    if (wct_parse_meta(ramfs[fi].data, ramfs[fi].size, &m) != 0) { kputs("app: 应用包损坏，无法运行\r\n"); return; }
    pending_app_run = fi;
    kprintf("app: 正在启动 %s v%s ...\r\n", m.name, m.version);
}

static void appstore_update(void) {
    int d = ramfs_child(0, APPSTORE_DIR);
    if (d < 0 || !ramfs[d].is_dir) { kputs("app: 尚未安装任何应用\r\n"); return; }
    StoreEntry ents[APPSTORE_MAX_ENTRIES];
    int n = appstore_fetch_index(ents, APPSTORE_MAX_ENTRIES);
    if (n < 0) return;
    int updated = 0, latest = 0, failed = 0;
    for (int i = 1; i < ramfs_n; i++) {
        if (ramfs[i].parent != d || ramfs[i].is_dir) continue;
        WctMeta m;
        if (wct_parse_meta(ramfs[i].data, ramfs[i].size, &m) != 0) continue;
        int idx = -1;
        for (int k = 0; k < n; k++) if (!strcmp_k(ents[k].id, m.id)) { idx = k; break; }
        if (idx < 0) { kprintf("  %s: 远程目录已无此应用，跳过\r\n", m.id); continue; }
        if (!strcmp_k(ents[idx].version, m.version)) {
            kprintf("  %s: 已是最新 v%s\r\n", m.id, m.version);
            latest++;
            continue;
        }
        int len = 0; char why[80]; why[0] = 0;
        kprintf("  %s: v%s -> v%s 下载中...\r\n", m.id, m.version, ents[idx].version);
        if (appstore_fetch_rel(ents[idx].file, APPSTORE_MAX_PKG, &len, why, sizeof(why)) != 0) {
            kprintf("  %s: 更新失败: %s\r\n", m.id, why[0] ? why : "未知错误");
            failed++;
            continue;
        }
        if ((ents[idx].size > 0 && len != ents[idx].size) ||
            (ents[idx].fnv != 0 && wct_fnv1a(net_web_buf, len) != ents[idx].fnv)) {
            kprintf("  %s: 校验失败，跳过更新\r\n", m.id);
            failed++;
            continue;
        }
        if (appstore_install_mem(net_web_buf, len, ents[idx].id, 1) >= 0) updated++;
        else failed++;
    }
    kprintf("app: 更新完成 — 更新 %d，已最新 %d，失败 %d\r\n", updated, latest, failed);
}

static void appstore_source_cmd(const char *arg) {
    char cur[256]; appstore_source(cur, sizeof(cur));
    if (!arg || !arg[0]) {
        kprintf("当前应用源: %s\r\n", cur);
        kprintf("默认应用源: %s\r\n", APPSTORE_DEFAULT_SOURCE);
        kputs("说明: 仅支持 HTTP；可改为局域网/自有 HTTP 镜像 (结尾带 /)，例如 http://192.168.1.5:8080/\r\n");
        kprintf("源类型: %s\r\n", appstore_source_is_default(cur) ? "默认在线源（含 HTTP 网关回退）" : "自定义 HTTP 源");
        return;
    }
    int d = appstore_dir();
    if (d < 0) { kputs("app: 无法创建 apps 目录\r\n"); return; }
    int f = ramfs_child(d, APPSTORE_SRC_FILE);
    if (!arg || !arg[0] || !strcmp_k(arg, "default") || !strcmp_k(arg, "reset")) {
        if (f >= 0 && !ramfs[f].is_dir) {
            if (!ramfs_can_mod(f)) { kputs("app: 无写入权限（试试 sudo）\r\n"); return; }
            ramfs_del_idx(f);
        }
        kprintf("应用源已恢复默认: %s\r\n", APPSTORE_DEFAULT_SOURCE);
        return;
    }
    if (appstore_starts(arg, "https://")) {
        kputs("app: 仅支持 HTTP 源；HTTPS 需要 TLS，当前网络栈不支持\r\n");
        return;
    }
    if (!appstore_starts(arg, "http://")) { kputs("用法: app source [http://host:port/path/ | default]\r\n"); return; }
    char nb[256]; int n = 0;
    while (arg[n] && n < 250) { nb[n] = arg[n]; n++; }
    if (n > 0 && nb[n - 1] != '/') nb[n++] = '/';
    nb[n] = 0;
    if (f >= 0 && !ramfs[f].is_dir) {
        if (!ramfs_can_mod(f)) { kputs("app: 无写入权限（试试 sudo）\r\n"); return; }
    } else {
        f = ramfs_create_child(d, APPSTORE_SRC_FILE, cur_uid);
        if (f < 0) { kputs("app: 无法保存应用源\r\n"); return; }
    }
    if (n > RAMFS_SIZE - 1) n = RAMFS_SIZE - 1;
    k_memcpy(ramfs[f].data, nb, n); ramfs[f].data[n] = 0; ramfs[f].size = n; ramfs[f].is_dir = 0;
    kprintf("应用源已设置为: %s\r\n", nb);
    kputs("提示: 变更将在下一次 app search / install / update 生效\r\n");
}

static void cmd_app(int argc, char **argv) {
    if (argc < 2 || !strcmp_k(argv[1], "help") || !strcmp_k(argv[1], "-h")) { appstore_usage(); return; }
    const char *sub = argv[1];
    if (!strcmp_k(sub, "source")) { appstore_source_cmd(argc >= 3 ? argv[2] : 0); return; }
    if (!strcmp_k(sub, "list") || !strcmp_k(sub, "installed")) { appstore_list_installed(); return; }
    if (!strcmp_k(sub, "search") || !strcmp_k(sub, "find")) { appstore_search(argc >= 3 ? argv[2] : 0); return; }
    if (!strcmp_k(sub, "install") || !strcmp_k(sub, "add")) {
        if (argc < 3) { kputs("usage: app install <id|http://...>\r\n"); return; }
        appstore_install(argv[2]);
        return;
    }
    if (!strcmp_k(sub, "remove") || !strcmp_k(sub, "uninstall") || !strcmp_k(sub, "rm")) {
        if (argc < 3) { kputs("usage: app remove <id>\r\n"); return; }
        appstore_remove(argv[2]);
        return;
    }
    if (!strcmp_k(sub, "info")) {
        if (argc < 3) { kputs("usage: app info <id>\r\n"); return; }
        appstore_info(argv[2]);
        return;
    }
    if (!strcmp_k(sub, "run") || !strcmp_k(sub, "start")) {
        if (argc < 3) { kputs("usage: app run <id>\r\n"); return; }
        appstore_run(argv[2]);
        return;
    }
    if (!strcmp_k(sub, "update") || !strcmp_k(sub, "upgrade")) { appstore_update(); return; }
    kprintf("app: 未知子命令 %s\r\n", sub);
    appstore_usage();
}

#endif