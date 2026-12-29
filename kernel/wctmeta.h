/* WCT App package metadata (.wctapp) shared by the kernel app store and runtime.
 * Package layout (all plain text so every tool and the OS can inspect it):
 *   WCTAPP 1
 *   id=hello
 *   name=Hello WCT
 *   version=1.0.0
 *   author=aqtwWCT95
 *   desc=...
 *   icon=H
 *   color=38BDF8
 *   bg=0B1220
 *   ---
 *   <WCT App Script v1 body>
 */
#ifndef WCT_WCTMETA_H
#define WCT_WCTMETA_H

typedef struct {
    char id[24];
    char name[44];
    char version[16];
    char author[32];
    char desc[96];
    char icon[8];
    char color[8];
    char bg[8];
    int body_off;
} WctMeta;

static u32 wct_fnv1a(const char *p, int n) {
    u32 h = 2166136261u;
    for (int i = 0; i < n; i++) { h ^= (u8)p[i]; h *= 16777619u; }
    return h;
}

static int wct_hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* parse a six-digit hex colour; 0xFFFFFFFF means invalid */
static u32 wct_parse_hex6(const char *s) {
    if (!s) return 0xFFFFFFFFu;
    if (s[0] == '#') s++;
    u32 v = 0;
    for (int i = 0; i < 6; i++) {
        int h = wct_hexval(s[i]);
        if (h < 0) return 0xFFFFFFFFu;
        v = (v << 4) | (u32)h;
    }
    return v;
}

static void wct_copy_trim(char *dst, int cap, const char *s, int n) {
    while (n > 0 && (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')) { s++; n--; }
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) n--;
    int i = 0;
    while (i < n && i < cap - 1) { dst[i] = s[i]; i++; }
    dst[i] = 0;
}

static int wct_starts(const char *s, int n, const char *lit) {
    int i = 0;
    while (lit[i]) {
        if (i >= n || s[i] != lit[i]) return 0;
        i++;
    }
    return 1;
}

/* returns 0 ok, -1 not a WCTAPP 1 package, -2 missing body separator, -3 missing id */
static int wct_parse_meta(const char *data, int len, WctMeta *m) {
    if (!data || len < 8 || !m) return -1;
    k_memset(m, 0, sizeof(*m));
    str_copy(m->color, "38BDF8", sizeof(m->color));
    str_copy(m->bg, "0B1220", sizeof(m->bg));
    str_copy(m->icon, "A", sizeof(m->icon));
    str_copy(m->version, "1.0.0", sizeof(m->version));
    str_copy(m->author, "unknown", sizeof(m->author));
    int pos = 0, line_no = 0, found_sep = 0;
    while (pos < len) {
        int st = pos;
        while (pos < len && data[pos] != '\n') pos++;
        int en = pos;
        if (en > st && data[en - 1] == '\r') en--;
        if (line_no == 0) {
            if (!wct_starts(data + st, en - st, "WCTAPP 1")) return -1;
        } else {
            int l = en - st;
            if (l == 3 && data[st] == '-' && data[st + 1] == '-' && data[st + 2] == '-') {
                found_sep = 1;
                if (pos < len && data[pos] == '\n') pos++;
                m->body_off = pos;
                break;
            }
            int eq = -1;
            for (int i = st; i < en; i++) if (data[i] == '=') { eq = i; break; }
            if (eq > st) {
                char key[24];
                wct_copy_trim(key, sizeof(key), data + st, eq - st);
                const char *val = data + eq + 1;
                int vl = en - (eq + 1);
                if (!strcmp_k(key, "id")) wct_copy_trim(m->id, sizeof(m->id), val, vl);
                else if (!strcmp_k(key, "name")) wct_copy_trim(m->name, sizeof(m->name), val, vl);
                else if (!strcmp_k(key, "version")) wct_copy_trim(m->version, sizeof(m->version), val, vl);
                else if (!strcmp_k(key, "author")) wct_copy_trim(m->author, sizeof(m->author), val, vl);
                else if (!strcmp_k(key, "desc")) wct_copy_trim(m->desc, sizeof(m->desc), val, vl);
                else if (!strcmp_k(key, "icon")) wct_copy_trim(m->icon, sizeof(m->icon), val, vl);
                else if (!strcmp_k(key, "color")) wct_copy_trim(m->color, sizeof(m->color), val, vl);
                else if (!strcmp_k(key, "bg")) wct_copy_trim(m->bg, sizeof(m->bg), val, vl);
            }
        }
        line_no++;
        if (pos < len && data[pos] == '\n') pos++;
    }
    if (!found_sep) return -2;
    if (!m->id[0]) return -3;
    if (!m->name[0]) str_copy(m->name, m->id, sizeof(m->name));
    return 0;
}

#endif