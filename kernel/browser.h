/* WCT-OS 2.0 Browser app — standard HTML/CSS subset renderer (no JavaScript).
 * Features:
 *  - HTML parser into a DOM tree (tags, attributes, entities, comments, scripts/styles skipped)
 *  - CSS parser for <style> and linked <link rel=stylesheet>: tags, .class, #id,
 *    descendant / child selectors, inline style, common properties
 *  - Box/inline layout: block elements, headings, paragraphs, spans, links, lists,
 *    tables, forms/buttons/inputs, image placeholders, backgrounds, borders, alignment
 *  - Scrollable rendering to the window canvas with clickable links/buttons and downloads
 *  - HTTP/1.1 via net_tcp.h; HTTPS reports unsupported TLS honestly */
#ifndef WCT_BROWSER_H
#define WCT_BROWSER_H

#define BR_TEXT_MAX  262144
#define BR_RAW_MAX   1048576
#define BR_DOM_MAX   4096
#define BR_RULE_MAX  512
#define BR_DRAW_MAX  16000
#define BR_HIT_MAX   256
#define BR_RUN_MAX   256
#define BR_HREF_MAX  32768
#define BR_STR_MAX   131072
#define BR_CSS_LINKS 4

struct BrText { u32 off, len; };
typedef struct { u16 off, len; } BSpan;

enum {
    T_UNKNOWN = 0,
    T_HTML, T_HEAD, T_BODY, T_DIV, T_P, T_SPAN, T_A,
    T_H1, T_H2, T_H3, T_H4, T_H5, T_H6,
    T_UL, T_OL, T_LI,
    T_TABLE, T_THEAD, T_TBODY, T_TFOOT, T_TR, T_TD, T_TH,
    T_FORM, T_INPUT, T_BUTTON, T_TEXTAREA, T_SELECT, T_OPTION,
    T_IMG, T_BR, T_HR, T_PRE, T_CODE,
    T_B, T_STRONG, T_I, T_EM, T_U, T_S, T_SMALL, T_BIG, T_FONT, T_CENTER,
    T_HEADER, T_FOOTER, T_NAV, T_SECTION, T_ARTICLE, T_MAIN, T_ASIDE,
    T_LABEL, T_BLOCKQUOTE, T_DL, T_DT, T_DD,
    T_SCRIPT, T_STYLE, T_TITLE, T_META, T_LINK,
    T_IFRAME, T_SVG, T_CANVAS, T_VIDEO, T_AUDIO, T_NOSCRIPT
};

enum { D_INLINE = 0, D_BLOCK, D_NONE, D_INLINE_BLOCK, D_TABLE, D_ROW, D_CELL, D_LIST_ITEM };
enum { WM_SIZE_AUTO = 0, WM_SIZE_PX, WM_SIZE_PCT };

typedef struct {
    u32 color, bg, bcolor;
    int has_bg, bw, radius;
    int bsides;             /* bit0 top, bit1 right, bit2 bottom, bit3 left */
    int bold, underline, pre;
    int align;              /* 0 left, 1 center, 2 right */
    int disp;               /* D_* */
    int font_px, line_h;
    int mt, mr, mb, ml, pt, pr, pb, pl;
    int width, width_mode, max_w, height;
    int mauto_l, mauto_r;
} BrStyle;

struct BrNode {
    u16 parent, first, last, next;
    u16 tag;
    u8 kind;                /* 0 root, 1 element, 2 text */
    u8 flags;               /* bit0 download attr, bit1 self-closing */
    BSpan rawtag, style, id, cls, href, src, alt, val, type, action, ph;
    int attr_w, attr_h, attr_align;
    u8 attr_w_pct, attr_h_pct;
    struct BrText text;     /* text node: br_text slice */
    BrStyle cst;
};

struct BrRule { BSpan sel, decl; };

enum { BRD_RECT = 0, BRD_TEXT, BRD_LINE };
struct BrDraw {
    u16 type;
    u16 flags;              /* text: bit0 bold, bit1 underline */
    int x, y, w, h;
    u32 color, bg, bcolor;
    u16 text_off_hi;        /* unused, keep text offset in xoff */
    u32 toff, tlen;
    u16 bw, radius, has_bg, bsides, scale;
};

struct BrHit {
    int x, y, w, h;
    u32 href_off;
    u16 href_len;
    u8 download;
};

static char br_url[192] = "www.baidu.com";
static char br_raw[BR_RAW_MAX];
static int br_raw_len;
static char br_text[BR_TEXT_MAX];
static u32 br_text_n;
static char br_spool[BR_STR_MAX];
static int br_spool_n;
static struct BrNode br_nodes[BR_DOM_MAX];
static int br_node_n;
static struct BrRule br_rules[BR_RULE_MAX];
static int br_rule_n;
static struct BrDraw br_draws[BR_DRAW_MAX];
static int br_draw_n;
static struct BrHit br_hits[BR_HIT_MAX];
static int br_hit_n;
static char br_href[BR_HREF_MAX];
static int br_href_n;
static char br_link_css[BR_CSS_LINKS][192];
static int br_link_css_n;
static int br_doc_h, br_layout_cw, br_scroll;
static u32 br_body_bg = 0xFFFFFF; static int br_body_has_bg = 0;
static int br_status, br_loaded;
static char br_msg[128] = "输入网址后按 Enter 加载";
static int br_edit;
static int br_marker_ord_unused = -1;

/* ---------- small span / string helpers ---------- */
static int br_lower(int c) { return (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c; }
static int br_name_is(const char *s, int n, const char *name) {
    int i = 0;
    while (i < n && name[i]) { if (br_lower((unsigned char)s[i]) != name[i]) return 0; i++; }
    return i == n && !name[i];
}
static BSpan br_intern_n(const char *s, int len) {
    BSpan b; b.off = 0; b.len = 0;
    if (len < 0) len = 0;
    if (br_spool_n + len > BR_STR_MAX - 1) return b;
    b.off = (u16)br_spool_n; b.len = (u16)len;
    for (int i = 0; i < len; i++) br_spool[br_spool_n++] = s[i];
    br_spool[br_spool_n] = 0;
    return b;
}
static BSpan br_intern_lower(const char *s, int len) {
    char t[64]; int n = 0;
    while (n < len && n < 62) { t[n] = (char)br_lower((unsigned char)s[n]); n++; }
    t[n] = 0;
    return br_intern_n(t, n);
}
static void br_span_to(BSpan b, char *out, int cap) {
    int n = b.len; if (n > cap - 1) n = cap - 1;
    if (n < 0) n = 0;
    for (int i = 0; i < n; i++) out[i] = br_spool[b.off + i];
    out[n] = 0;
}
static int br_span_eq(BSpan b, const char *s) {
    int n = strlen_k(s);
    if (n != (int)b.len) return 0;
    for (int i = 0; i < n; i++) if (br_spool[b.off + i] != s[i]) return 0;
    return 1;
}
static int br_span_contains(BSpan b, const char *needle) {
    int nl = strlen_k(needle);
    if (nl <= 0 || (int)b.len < nl) return 0;
    for (int i = 0; i + nl <= (int)b.len; i++) {
        int ok = 1;
        for (int j = 0; j < nl; j++) if (br_lower((unsigned char)br_spool[b.off + i + j]) != br_lower((unsigned char)needle[j])) { ok = 0; break; }
        if (ok) return 1;
    }
    return 0;
}
static int br_href_put(const char *s, int len) {
    if (!s || len <= 0) return 0;
    if (len < 0) len = strlen_k(s);
    if (br_href_n < 1) br_href_n = 1;
    if (br_href_n + len + 1 >= BR_HREF_MAX) return 0;
    int off = br_href_n;
    for (int i = 0; i < len; i++) br_href[br_href_n++] = s[i];
    br_href[br_href_n++] = 0;
    return off;
}
static void br_text_putc(int c) {
    if (br_text_n < BR_TEXT_MAX - 1) br_text[br_text_n++] = (char)c;
}
static void br_text_putcp(u32 cp) {
    char tmp[4];
    if (cp < 0x80) { br_text_putc((int)cp); }
    else if (cp < 0x800) { br_text_putc((int)(0xC0 | (cp >> 6))); br_text_putc((int)(0x80 | (cp & 63))); }
    else if (cp < 0x10000) { br_text_putc((int)(0xE0 | (cp >> 12))); br_text_putc((int)(0x80 | ((cp >> 6) & 63))); br_text_putc((int)(0x80 | (cp & 63))); }
    else { (void)tmp; br_text_putc('?'); }
}

/* URL resolution relative to current page */
static void br_resolve(const char *base, const char *rel, char *out, int outsz) {
    int r = 0; while (rel[r] == ' ' || rel[r] == '\t') r++;
    const char *p = rel + r; int o = 0;
    int scheme = 0, host_s = 0;
    for (int i = 0; base[i]; i++) if (base[i] == ':' && base[i+1] == '/' && base[i+2] == '/') { scheme = 1; break; }
    if (scheme) { while (base[host_s] && !(base[host_s] == ':' && base[host_s+1] == '/' && base[host_s+2] == '/')) host_s++; host_s += 3; }
    if ((p[0]=='h'||p[0]=='H') && (p[1]=='t'||p[1]=='t') && (p[2]=='t'||p[2]=='T') && (p[3]=='p'||p[3]=='P')) {
        while (*p && o < outsz - 1) out[o++] = *p++;
    } else if (p[0] == '/' && p[1] == '/') {
        const char *pre = "http:"; while (*pre && o < outsz - 1) out[o++] = *pre++;
        while (*p && o < outsz - 1) out[o++] = *p++;
    } else if (p[0] == '/') {
        if (scheme) { int e = host_s; while (base[e] && base[e] != '/') e++; for (int i = 0; i < e && o < outsz - 1; i++) out[o++] = base[i]; }
        else { const char *pre = "http://"; while (*pre && o < outsz - 1) out[o++] = *pre++; int e = 0; while (base[e] && base[e] != '/') e++; for (int i = 0; i < e && o < outsz - 1; i++) out[o++] = base[i]; }
        while (*p && o < outsz - 1) out[o++] = *p++;
    } else {
        int last = -1;
        for (int i = host_s; base[i]; i++) if (base[i] == '/') last = i;
        const char *pre = "http://"; while (*pre && o < outsz - 1) out[o++] = *pre++;
        if (scheme) { int e = last >= 0 ? last + 1 : (int)strlen_k(base); for (int i = host_s; i < e && o < outsz - 1; i++) out[o++] = base[i]; if (last < 0 && o < outsz - 1) out[o++] = '/'; }
        else { for (int i = 0; base[i] && o < outsz - 1; i++) out[o++] = base[i]; if (o < outsz - 1) out[o++] = '/'; }
        while (*p && o < outsz - 1) out[o++] = *p++;
    }
    out[o] = 0;
}

/* ---------- HTML entity decoding ---------- */
static const struct { const char *n; const char *v; } br_ents[] = {
    {"amp","&"},{"lt","<"},{"gt",">"},{"quot","\""},{"apos","'"},{"nbsp"," "},
    {"copy","(c)"},{"reg","(R)"},{"trade","TM"},{"hellip","..."},{"mdash","-"},{"ndash","-"},
    {"bull","*"},{"middot","."},{"laquo","<<"},{"raquo",">>"},{"times","x"},{"divide","/"},
    {"deg","o"},{"euro","EUR"},{"pound","GBP"},{"yen","JPY"},{"ensp"," "},{"emsp"," "},{"thinsp"," "}
};
static void br_entity_decode(int *pp, int rawlen) {
    int p = *pp + 1;
    if (p >= rawlen) { br_text_putc('&'); *pp = *pp + 1; return; }
    if (br_raw[p] == '#') {
        int q = p + 1, v = 0, digits = 0, hex = 0;
        if (q < rawlen && (br_raw[q] == 'x' || br_raw[q] == 'X')) { hex = 1; q++; }
        while (q < rawlen) {
            char c = br_raw[q];
            if (hex && c >= '0' && c <= '9') { v = v * 16 + (c - '0'); q++; digits++; }
            else if (hex && c >= 'a' && c <= 'f') { v = v * 16 + (c - 'a' + 10); q++; digits++; }
            else if (hex && c >= 'A' && c <= 'F') { v = v * 16 + (c - 'A' + 10); q++; digits++; }
            else if (!hex && c >= '0' && c <= '9') { v = v * 10 + (c - '0'); q++; digits++; }
            else break;
            if (v > 0x10FFFF) break;
        }
        if (digits && q < rawlen && br_raw[q] == ';') { if (v > 0) br_text_putcp((u32)v); *pp = q + 1; return; }
        br_text_putc('&'); *pp = *pp + 1; return;
    }
    int ns = p, ne = p;
    while (ne < rawlen && ne - ns < 12 && ((br_raw[ne] >= 'a' && br_raw[ne] <= 'z') || (br_raw[ne] >= 'A' && br_raw[ne] <= 'Z') || (br_raw[ne] >= '0' && br_raw[ne] <= '9'))) ne++;
    if (ne < rawlen && br_raw[ne] == ';') {
        int nlen = ne - ns;
        for (unsigned i = 0; i < sizeof(br_ents)/sizeof(br_ents[0]); i++) {
            int l = strlen_k(br_ents[i].n);
            if (l != nlen) continue;
            int ok = 1;
            for (int k = 0; k < l; k++) if (br_lower((unsigned char)br_raw[ns + k]) != br_ents[i].n[k]) { ok = 0; break; }
            if (ok) { const char *v = br_ents[i].v; while (*v) br_text_putc(*v++); *pp = ne + 1; return; }
        }
    }
    br_text_putc('&'); *pp = *pp + 1;
}
static BSpan br_decode_attr_val(const char *s, int len) {
    /* decode entities into a temporary buffer (no recursive DOM state) */
    char tmp[512]; int n = 0;
    for (int i = 0; i < len && n < 500; i++) {
        if (s[i] == '&') {
            int j = i + 1, found = 0;
            while (j < len && j - i < 12 && s[j] != ';') j++;
            if (j < len && s[j] == ';') {
                int el = j - i - 1;
                char ent[16]; if (el < 15) { for (int k = 0; k < el; k++) ent[k] = s[i + 1 + k]; ent[el] = 0; }
                else ent[0] = 0;
                if (ent[0] == '#') {
                    int v = 0, hex = 0, q = 1;
                    if (ent[q] == 'x' || ent[q] == 'X') { hex = 1; q++; }
                    int any = 0;
                    for (; ent[q]; q++) {
                        char c = ent[q];
                        if (c >= '0' && c <= '9') { v = v * (hex ? 16 : 10) + (c - '0'); any = 1; }
                        else if (hex && c >= 'a' && c <= 'f') { v = v * 16 + (c - 'a' + 10); any = 1; }
                        else if (hex && c >= 'A' && c <= 'F') { v = v * 16 + (c - 'A' + 10); any = 1; }
                        else { any = 0; break; }
                    }
                    if (any && v > 0 && v < 128) { tmp[n++] = (char)v; found = 1; }
                    else if (any && v >= 128) { tmp[n++] = '?'; found = 1; }
                } else {
                    for (unsigned e = 0; e < sizeof(br_ents)/sizeof(br_ents[0]); e++) {
                        int l = strlen_k(br_ents[e].n);
                        if (l == el && br_name_is(ent, el, br_ents[e].n)) { const char *v = br_ents[e].v; while (*v && n < 500) tmp[n++] = *v++; found = 1; break; }
                    }
                }
                if (found) { i = j; continue; }
            }
        }
        tmp[n++] = s[i];
    }
    return br_intern_n(tmp, n);
}

/* ---------- tags ---------- */
static int br_tag_id(const char *s, int n) {
    struct { const char *n; int id; } tabs[] = {
        {"html",T_HTML},{"head",T_HEAD},{"body",T_BODY},{"div",T_DIV},{"p",T_P},{"span",T_SPAN},{"a",T_A},
        {"h1",T_H1},{"h2",T_H2},{"h3",T_H3},{"h4",T_H4},{"h5",T_H5},{"h6",T_H6},
        {"ul",T_UL},{"ol",T_OL},{"li",T_LI},
        {"table",T_TABLE},{"thead",T_THEAD},{"tbody",T_TBODY},{"tfoot",T_TFOOT},{"tr",T_TR},{"td",T_TD},{"th",T_TH},
        {"form",T_FORM},{"input",T_INPUT},{"button",T_BUTTON},{"textarea",T_TEXTAREA},{"select",T_SELECT},{"option",T_OPTION},
        {"img",T_IMG},{"br",T_BR},{"hr",T_HR},{"pre",T_PRE},{"code",T_CODE},
        {"b",T_B},{"strong",T_STRONG},{"i",T_I},{"em",T_EM},{"u",T_U},{"s",T_S},{"small",T_SMALL},{"big",T_BIG},{"font",T_FONT},{"center",T_CENTER},
        {"header",T_HEADER},{"footer",T_FOOTER},{"nav",T_NAV},{"section",T_SECTION},{"article",T_ARTICLE},{"main",T_MAIN},{"aside",T_ASIDE},
        {"label",T_LABEL},{"blockquote",T_BLOCKQUOTE},{"dl",T_DL},{"dt",T_DT},{"dd",T_DD},
        {"script",T_SCRIPT},{"style",T_STYLE},{"title",T_TITLE},{"meta",T_META},{"link",T_LINK},
        {"iframe",T_IFRAME},{"svg",T_SVG},{"canvas",T_CANVAS},{"video",T_VIDEO},{"audio",T_AUDIO},{"noscript",T_NOSCRIPT}
    };
    for (unsigned i = 0; i < sizeof(tabs)/sizeof(tabs[0]); i++)
        if (br_name_is(s, n, tabs[i].n)) return tabs[i].id;
    return T_UNKNOWN;
}
static int br_is_void_tag(int tag) {
    return tag == T_IMG || tag == T_BR || tag == T_HR || tag == T_INPUT || tag == T_META || tag == T_LINK;
}
static int br_tag_is_block(int tag) {
    switch (tag) {
    case T_HTML: case T_BODY: case T_DIV: case T_P: case T_H1: case T_H2: case T_H3: case T_H4: case T_H5: case T_H6:
    case T_UL: case T_OL: case T_LI: case T_TABLE: case T_THEAD: case T_TBODY: case T_TFOOT: case T_TR: case T_TD: case T_TH:
    case T_FORM: case T_HR: case T_PRE: case T_CENTER: case T_HEADER: case T_FOOTER: case T_NAV: case T_SECTION:
    case T_ARTICLE: case T_MAIN: case T_ASIDE: case T_BLOCKQUOTE: case T_DL: case T_DT: case T_DD:
        return 1;
    default: return 0;
    }
}

/* ---------- CSS ---------- */
static int br_parse_hex1(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static int br_color_parse(const char *s, int len, u32 *out) {
    while (len > 0 && (*s == ' ' || *s == '\t')) { s++; len--; }
    while (len > 0 && (s[len-1] == ' ' || s[len-1] == '\t' || s[len-1] == ';')) len--;
    if (len <= 0) return 0;
    if (s[0] == '#') {
        int n = len - 1;
        if (n == 3) {
            int r = br_parse_hex1(s[1]), g = br_parse_hex1(s[2]), b = br_parse_hex1(s[3]);
            if (r < 0 || g < 0 || b < 0) return 0;
            *out = ((u32)r * 17 << 16) | ((u32)g * 17 << 8) | (u32)b * 17; return 1;
        }
        if (n == 6) {
            int v = 0, ok = 1;
            for (int i = 0; i < 6; i++) { int h = br_parse_hex1(s[1 + i]); if (h < 0) { ok = 0; break; } v = v * 16 + h; }
            if (!ok) return 0;
            *out = (u32)v; return 1;
        }
        return 0;
    }
    if (br_name_is(s, len, "transparent") || br_name_is(s, len, "none") || br_name_is(s, len, "inherit") || br_name_is(s, len, "initial")) return 0;
    if (len > 4 && (br_lower((unsigned char)s[0]) == 'r') && (br_lower((unsigned char)s[1]) == 'g') && (br_lower((unsigned char)s[2]) == 'b')) {
        int p = 3; while (p < len && (s[p] == '(' || s[p] == ' ')) p++;
        int v[3] = {0,0,0}, vi = 0;
        while (p < len && vi < 3) {
            if (s[p] >= '0' && s[p] <= '9') { int n = 0; while (p < len && s[p] >= '0' && s[p] <= '9') { n = n * 10 + (s[p] - '0'); p++; } v[vi++] = n > 255 ? 255 : n; }
            else if (s[p] == ',') p++;
            else break;
        }
        if (vi >= 3) { *out = ((u32)v[0] << 16) | ((u32)v[1] << 8) | (u32)v[2]; return 1; }
        return 0;
    }
    static const struct { const char *n; u32 c; } names[] = {
        {"black",0x000000},{"white",0xFFFFFF},{"red",0xFF0000},{"green",0x008000},{"lime",0x00FF00},
        {"blue",0x0000FF},{"yellow",0xFFFF00},{"orange",0xFFA500},{"gray",0x808080},{"grey",0x808080},
        {"silver",0xC0C0C0},{"maroon",0x800000},{"olive",0x808000},{"purple",0x800080},{"teal",0x008080},
        {"navy",0x000080},{"aqua",0x00FFFF},{"fuchsia",0xFF00FF},{"pink",0xFFC0CB},{"brown",0xA52A2A},
        {"cyan",0x00FFFF},{"magenta",0xFF00FF},{"gold",0xFFD700},{"beige",0xF5F5DC},{"ivory",0xFFFFF0},
        {"lightgray",0xD3D3D3},{"lightgrey",0xD3D3D3},{"darkgray",0xA9A9A9},{"whitesmoke",0xF5F5F5},
        {"aliceblue",0xF0F8FF},{"steelblue",0x4682B4},{"darkblue",0x00008B},{"darkgreen",0x006400},
        {"darkred",0x8B0000},{"crimson",0xDC143C},{"salmon",0xFA8072},{"coral",0xFF7F50},{"tomato",0xFF6347},
        {"turquoise",0x40E0D0},{"violet",0xEE82EE},{"indigo",0x4B0082},{"khaki",0xF0E68C},{"plum",0xDDA0DD}
    };
    for (unsigned i = 0; i < sizeof(names)/sizeof(names[0]); i++)
        if (br_name_is(s, len, names[i].n)) { *out = names[i].c; return 1; }
    return 0;
}
static int br_len_px(const char *s, int len, int base, int *pct) {
    if (pct) *pct = 0;
    while (len > 0 && (*s == ' ' || *s == '\t')) { s++; len--; }
    while (len > 0 && (s[len-1] == ' ' || s[len-1] == '\t')) len--;
    if (len <= 0) return 0;
    if (br_name_is(s, len, "auto") || br_name_is(s, len, "none")) return 0;
    int sign = 1, i = 0, v = 0, got = 0;
    if (s[0] == '-') { sign = -1; i++; }
    while (i < len && s[i] >= '0' && s[i] <= '9') { v = v * 10 + (s[i] - '0'); i++; got = 1; }
    while (i < len && (s[i] == ' ' || s[i] == '\t')) i++;
    if (!got) {
        if (br_name_is(s, len, "small")) return 14;
        if (br_name_is(s, len, "large")) return 20;
        if (br_name_is(s, len, "bold")) return 1;
        return 0;
    }
    int unit = len - i;
    if (unit >= 2 && (br_lower((unsigned char)s[i]) == 'p') && (br_lower((unsigned char)s[i+1]) == 'x')) return sign * v;
    if (unit >= 2 && (br_lower((unsigned char)s[i]) == 'e') && (br_lower((unsigned char)s[i+1]) == 'm')) return sign * v * 16;
    if (unit >= 1 && s[i] == '%') { if (pct) *pct = 1; return sign * v; }
    if (unit == 0) return sign * v;
    return sign * v;
}
static void br_trim_span(const char **ps, int *plen) {
    const char *s = *ps; int len = *plen;
    while (len > 0 && (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')) { s++; len--; }
    while (len > 0 && (s[len-1] == ' ' || s[len-1] == '\t' || s[len-1] == '\r' || s[len-1] == '\n')) len--;
    *ps = s; *plen = len;
}
static void br_apply_decls(BrStyle *st, const char *d, int len) {
    int i = 0;
    while (i < len) {
        while (i < len && (d[i] == ';' || d[i] == ' ' || d[i] == '\t' || d[i] == '\r' || d[i] == '\n')) i++;
        if (i >= len) break;
        int ps = i;
        while (i < len && d[i] != ':') i++;
        if (i >= len) break;
        const char *prop = d + ps; int plen = i - ps; i++;
        int vs = i;
        while (i < len && d[i] != ';') i++;
        const char *val = d + vs; int vlen = i - vs;
        if (i < len && d[i] == ';') i++;
        br_trim_span(&prop, &plen); while (plen > 0 && (*prop == ' ' || *prop == '\t')) { prop++; plen--; }
        br_trim_span(&val, &vlen);
        /* strip CSS !important suffix */
        for (int q = 0; q < vlen; q++) if (val[q] == '!') { vlen = q; break; }
        while (vlen > 0 && (val[vlen-1] == ' ' || val[vlen-1] == '\t')) vlen--;
        if (plen <= 0 || vlen <= 0) continue;
        u32 col;
        if (br_name_is(prop, plen, "color")) { if (br_color_parse(val, vlen, &col)) st->color = col; }
        else if (br_name_is(prop, plen, "background-color") || br_name_is(prop, plen, "background")) {
            if (br_name_is(val, vlen, "none") || br_name_is(val, vlen, "transparent")) { st->has_bg = 0; }
            else if (br_color_parse(val, vlen, &col)) { st->bg = col; st->has_bg = 1; }
            else {
                /* background shorthand: find first color token */
                int q = 0;
                while (q < vlen) {
                    while (q < vlen && (val[q] == ' ' || val[q] == '\t')) q++;
                    int ts = q; while (q < vlen && val[q] != ' ' && val[q] != '\t') q++;
                    if (q > ts && br_color_parse(val + ts, q - ts, &col)) { st->bg = col; st->has_bg = 1; break; }
                }
            }
        }
        else if (br_name_is(prop, plen, "font-size")) {
            int pct = 0; int v = br_len_px(val, vlen, st->font_px, &pct);
            if (br_name_is(val, vlen, "small")) v = 13;
            else if (br_name_is(val, vlen, "large")) v = 20;
            else if (br_name_is(val, vlen, "x-large")) v = 26;
            else if (br_name_is(val, vlen, "xx-large")) v = 32;
            else if (pct) v = st->font_px * v / 100;
            if (v < 9) v = 9; if (v > 48) v = 48;
            st->font_px = v; if (st->line_h < v + 3) st->line_h = v + 3;
        }
        else if (br_name_is(prop, plen, "line-height")) {
            int pct = 0; int v = br_len_px(val, vlen, st->font_px, &pct);
            if (v > 0) st->line_h = pct ? st->font_px * v / 100 : v;
        }
        else if (br_name_is(prop, plen, "font-weight")) {
            if (br_name_is(val, vlen, "bold") || br_name_is(val, vlen, "bolder")) st->bold = 1;
            else if (br_name_is(val, vlen, "normal") || br_name_is(val, vlen, "lighter")) st->bold = 0;
            else if (vlen > 0 && val[0] >= '6') st->bold = 1;
        }
        else if (br_name_is(prop, plen, "text-decoration") || br_name_is(prop, plen, "text-decoration-line")) {
            if (br_span_contains(br_intern_n(val, vlen), "underline")) st->underline = 1;
            else if (br_name_is(val, vlen, "none")) st->underline = 0;
        }
        else if (br_name_is(prop, plen, "text-align")) {
            if (br_name_is(val, vlen, "center")) st->align = 1;
            else if (br_name_is(val, vlen, "right")) st->align = 2;
            else if (br_name_is(val, vlen, "left") || br_name_is(val, vlen, "justify")) st->align = 0;
        }
        else if (br_name_is(prop, plen, "display")) {
            if (br_name_is(val, vlen, "none")) st->disp = D_NONE;
            else if (br_name_is(val, vlen, "block") || br_name_is(val, vlen, "flex") || br_name_is(val, vlen, "grid")) st->disp = D_BLOCK;
            else if (br_name_is(val, vlen, "inline-block") || br_name_is(val, vlen, "inline-flex")) st->disp = D_INLINE_BLOCK;
            else if (br_name_is(val, vlen, "inline")) st->disp = D_INLINE;
            else if (br_name_is(val, vlen, "table")) st->disp = D_TABLE;
            else if (br_name_is(val, vlen, "table-row")) st->disp = D_ROW;
            else if (br_name_is(val, vlen, "table-cell")) st->disp = D_CELL;
            else if (br_name_is(val, vlen, "list-item")) st->disp = D_LIST_ITEM;
        }
        else if (br_name_is(prop, plen, "visibility")) {
            if (br_name_is(val, vlen, "hidden") || br_name_is(val, vlen, "collapse")) st->disp = D_NONE;
        }
        else if (br_name_is(prop, plen, "white-space")) {
            if (br_name_is(val, vlen, "pre") || br_name_is(val, vlen, "pre-wrap")) st->pre = 1;
            else if (br_name_is(val, vlen, "normal") || br_name_is(val, vlen, "nowrap")) st->pre = 0;
        }
        else if (br_name_is(prop, plen, "width") || br_name_is(prop, plen, "max-width") || br_name_is(prop, plen, "min-width")) {
            if (br_name_is(val, vlen, "auto")) { if (br_name_is(prop, plen, "width")) st->width_mode = WM_SIZE_AUTO; }
            else {
                int pct = 0; int v = br_len_px(val, vlen, 800, &pct);
                if (v > 0 && v < 4096) {
                    if (br_name_is(prop, plen, "max-width")) st->max_w = v;
                    else if (br_name_is(prop, plen, "min-width")) { if (st->width_mode == WM_SIZE_AUTO) { st->width = v; st->width_mode = WM_SIZE_PX; } }
                    else { st->width_mode = pct ? WM_SIZE_PCT : WM_SIZE_PX; st->width = v; }
                }
            }
        }
        else if (br_name_is(prop, plen, "height")) {
            int pct = 0; int v = br_len_px(val, vlen, 600, &pct);
            if (v > 0 && v < 4096) st->height = v;
        }
        else if (br_name_is(prop, plen, "border-radius")) {
            int pct = 0; int v = br_len_px(val, vlen, 16, &pct);
            if (v >= 0) { if (v > 32) v = 32; st->radius = v; }
        }
        else if (br_name_is(prop, plen, "border") || br_name_is(prop, plen, "border-top") || br_name_is(prop, plen, "border-bottom") ||
                 br_name_is(prop, plen, "border-left") || br_name_is(prop, plen, "border-right")) {
            int sides = 15;
            if (plen > 6) {
                if (br_name_is(prop, plen, "border-top")) sides = 1;
                else if (br_name_is(prop, plen, "border-right")) sides = 2;
                else if (br_name_is(prop, plen, "border-bottom")) sides = 4;
                else if (br_name_is(prop, plen, "border-left")) sides = 8;
            }
            int q = 0, bw = 0, has_col = 0; u32 bc = st->bcolor;
            while (q < vlen) {
                while (q < vlen && (val[q] == ' ' || val[q] == '\t')) q++;
                int ts = q; while (q < vlen && val[q] != ' ' && val[q] != '\t') q++;
                if (q <= ts) break;
                int tl = q - ts;
                if (br_name_is(val + ts, tl, "none") || br_name_is(val + ts, tl, "hidden")) bw = 0;
                else if (br_color_parse(val + ts, tl, &col)) { bc = col; has_col = 1; }
                else { int pct = 0; int v = br_len_px(val + ts, tl, 16, &pct); bw = v; }
            }
            if (bw > 0) {
                st->bw = bw > 8 ? 8 : bw;
                if (has_col) st->bcolor = bc;
                if (st->bcolor == 0) st->bcolor = 0x94A3B8;
                st->bsides |= sides;
            } else {
                st->bsides &= ~sides;
                if (st->bsides == 0) st->bw = 0;
            }
        }
        else if (br_name_is(prop, plen, "margin") || br_name_is(prop, plen, "padding")) {
            int vals[4] = {0,0,0,0}, autos[4] = {0,0,0,0}, n = 0, q = 0;
            int is_margin = br_name_is(prop, plen, "margin");
            while (q < vlen && n < 4) {
                while (q < vlen && (val[q] == ' ' || val[q] == '\t')) q++;
                int ts = q; while (q < vlen && val[q] != ' ' && val[q] != '\t') q++;
                if (q <= ts) break;
                if (is_margin && br_name_is(val + ts, q - ts, "auto")) { autos[n] = 1; vals[n] = 0; }
                else { int pct = 0; int v = br_len_px(val + ts, q - ts, 800, &pct); vals[n] = v; }
                n++;
            }
            if (n > 0) {
                int t = vals[0], r = n > 1 ? vals[1] : vals[0], b = n > 2 ? vals[2] : vals[0], l = n > 3 ? vals[3] : r;
                if (is_margin) {
                    int at = autos[0], ar = n > 1 ? autos[1] : autos[0], ab = n > 2 ? autos[2] : autos[0], al = n > 3 ? autos[3] : ar;
                    st->mt = t; st->mr = r; st->mb = b; st->ml = l;
                    st->mauto_l = al; st->mauto_r = ar;
                    (void)at; (void)ab;
                } else { st->pt = t; st->pr = r; st->pb = b; st->pl = l; }
            }
        }
        else if (br_name_is(prop, plen, "margin-left") || br_name_is(prop, plen, "margin-right") ||
                 br_name_is(prop, plen, "margin-top") || br_name_is(prop, plen, "margin-bottom")) {
            int isauto = br_name_is(val, vlen, "auto");
            int pct = 0; int v = isauto ? 0 : br_len_px(val, vlen, 800, &pct);
            if (br_name_is(prop, plen, "margin-left")) { if (isauto) st->mauto_l = 1; else { st->mauto_l = 0; st->ml = v; } }
            else if (br_name_is(prop, plen, "margin-right")) { if (isauto) st->mauto_r = 1; else { st->mauto_r = 0; st->mr = v; } }
            else if (br_name_is(prop, plen, "margin-top")) st->mt = v;
            else st->mb = v;
        }
        else if (br_name_is(prop, plen, "padding-left") || br_name_is(prop, plen, "padding-right") ||
                 br_name_is(prop, plen, "padding-top") || br_name_is(prop, plen, "padding-bottom")) {
            int pct = 0; int v = br_len_px(val, vlen, 800, &pct);
            if (br_name_is(prop, plen, "padding-left")) st->pl = v;
            else if (br_name_is(prop, plen, "padding-right")) st->pr = v;
            else if (br_name_is(prop, plen, "padding-top")) st->pt = v;
            else st->pb = v;
        }
    }
}
static void br_parse_css(const char *s, int len) {
    int i = 0;
    while (i < len) {
        while (i < len) {
            if (s[i] == '/' && i + 1 < len && s[i+1] == '*') { i += 2; while (i + 1 < len && !(s[i] == '*' && s[i+1] == '/')) i++; i += 2; continue; }
            if (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n' || s[i] == ';') { i++; continue; }
            break;
        }
        if (i >= len) break;
        if (s[i] == '@') {
            /* skip at-rule: either to ; or balanced braces */
            while (i < len && s[i] != ';' && s[i] != '{') i++;
            if (i < len && s[i] == '{') {
                int depth = 0;
                while (i < len) { if (s[i] == '{') depth++; else if (s[i] == '}') { depth--; i++; if (depth <= 0) break; continue; } i++; }
            } else if (i < len) i++;
            continue;
        }
        int ss = i;
        while (i < len && s[i] != '{') {
            if (s[i] == '/' && i + 1 < len && s[i+1] == '*') { i += 2; while (i + 1 < len && !(s[i] == '*' && s[i+1] == '/')) i++; i += 2; continue; }
            i++;
        }
        if (i >= len) break;
        int se = i; i++;
        int ds = i, depth = 0;
        while (i < len) {
            if (s[i] == '{') depth++;
            else if (s[i] == '}') { if (depth == 0) break; depth--; }
            i++;
        }
        int de = i; if (i < len && s[i] == '}') i++;
        const char *sp = s + ss; int sl = se - ss; br_trim_span(&sp, &sl);
        const char *dp = s + ds; int dl = de - ds; br_trim_span(&dp, &dl);
        if (sl > 0 && dl > 0 && br_rule_n < BR_RULE_MAX) {
            br_rules[br_rule_n].sel = br_intern_n(sp, sl > 180 ? 180 : sl);
            br_rules[br_rule_n].decl = br_intern_n(dp, dl > 1500 ? 1500 : dl);
            br_rule_n++;
        }
    }
}

/* selector matching: tag, .class, #id, descendants and direct children */
static int br_cls_has(BSpan cls, const char *name, int nl) {
    if (!cls.len) return 0;
    int i = 0;
    while (i < (int)cls.len) {
        while (i < (int)cls.len && (br_spool[cls.off + i] == ' ' || br_spool[cls.off + i] == '\t')) i++;
        int s = i;
        while (i < (int)cls.len && br_spool[cls.off + i] != ' ' && br_spool[cls.off + i] != '\t') i++;
        if (i - s == nl) {
            int ok = 1;
            for (int k = 0; k < nl; k++) if (br_lower((unsigned char)br_spool[cls.off + s + k]) != br_lower((unsigned char)name[k])) { ok = 0; break; }
            if (ok) return 1;
        }
    }
    return 0;
}
static int br_match_simple(const char *s, int len, int nid) {
    if (nid < 0 || nid >= br_node_n) return 0;
    struct BrNode *nd = &br_nodes[nid];
    if (!nd->kind) return 0;
    int i = 0;
    while (i < len) {
        char c = s[i];
        if (c == '*') { i++; continue; }
        if (c == '.') {
            i++; int st = i;
            while (i < len && s[i] != '.' && s[i] != '#' && s[i] != ':' && s[i] != '[') i++;
            if (i <= st || !br_cls_has(nd->cls, s + st, i - st)) return 0;
        } else if (c == '#') {
            i++; int st = i;
            while (i < len && s[i] != '.' && s[i] != '#' && s[i] != ':' && s[i] != '[') i++;
            if (i <= st) return 0;
            int il = i - st;
            if ((int)nd->id.len != il) return 0;
            for (int k = 0; k < il; k++) if (br_spool[nd->id.off + k] != s[st + k]) return 0;
        } else if (c == ':' || c == '[') {
            return 0;   /* pseudo/attribute selector unsupported */
        } else {
            int st = i;
            while (i < len && s[i] != '.' && s[i] != '#' && s[i] != ':' && s[i] != '[') i++;
            int nl = i - st;
            if (nl > 0) {
                int j = 0;
                if ((int)nd->rawtag.len != nl) return 0;
                for (; j < nl; j++) if (br_lower((unsigned char)br_spool[nd->rawtag.off + j]) != br_lower((unsigned char)s[st + j])) return 0;
            }
        }
    }
    return 1;
}
static int br_match_selector(const char *s, int len, int nid) {
    /* comma-separated selector list */
    int start = 0;
    while (start < len) {
        int end = start;
        while (end < len && s[end] != ',') end++;
        const char *p = s + start; int pl = end - start; br_trim_span(&p, &pl);
        if (pl > 0) {
            int bad = 0;
            for (int i = 0; i < pl; i++) if (p[i] == ':' || p[i] == '[' || p[i] == '+' || p[i] == '~') { bad = 1; break; }
            if (!bad) {
                /* tokenize by whitespace and '>' */
                char toks[8][48]; int tlen[8], comb[8]; int nt = 0;
                int i = 0; comb[0] = 0;
                while (i < pl && nt < 8) {
                    while (i < pl && (p[i] == ' ' || p[i] == '\t')) { comb[nt] = 0; i++; }
                    if (i < pl && p[i] == '>') { comb[nt] = 1; i++; while (i < pl && (p[i] == ' ' || p[i] == '\t')) i++; }
                    int ts = i;
                    while (i < pl && p[i] != ' ' && p[i] != '\t' && p[i] != '>') i++;
                    if (i > ts) {
                        int l = i - ts; if (l > 46) l = 46;
                        for (int k = 0; k < l; k++) toks[nt][k] = p[ts + k];
                        toks[nt][l] = 0; tlen[nt] = l;
                        nt++;
                    }
                }
                if (nt > 0) {
                    int cur = nid, ok = br_match_simple(toks[nt-1], tlen[nt-1], cur);
                    for (int t = nt - 2; ok && t >= 0; t--) {
                        int want_child = comb[t + 1];
                        int anc = br_nodes[cur].parent;
                        if (want_child) {
                            ok = (anc > 0 && br_match_simple(toks[t], tlen[t], anc));
                            cur = anc;
                        } else {
                            int found = 0;
                            while (anc > 0) { if (br_match_simple(toks[t], tlen[t], anc)) { found = 1; break; } anc = br_nodes[anc].parent; }
                            ok = found; cur = anc > 0 ? anc : cur;
                        }
                    }
                    if (ok) return 1;
                }
            }
        }
        if (end >= len) break;
        start = end + 1;
    }
    return 0;
}
static int br_sel_spec(BSpan sel) {
    int sp = 0;
    for (int i = 0; i < (int)sel.len; i++) {
        char c = br_spool[sel.off + i];
        if (c == '#') sp += 100;
        else if (c == '.') sp += 10;
        else if (c == ' ' || c == '>' || c == ',') continue;
        else if ((i == 0 || br_spool[sel.off + i - 1] == ' ' || br_spool[sel.off + i - 1] == '>' || br_spool[sel.off + i - 1] == ',') &&
                 br_lower((unsigned char)c) >= 'a' && br_lower((unsigned char)c) <= 'z') sp += 1;
    }
    return sp;
}

/* ---------- DOM building ---------- */
static void br_doc_reset(void) {
    br_node_n = 1; br_rule_n = 0; br_spool_n = 0; br_text_n = 0;
    br_draw_n = 0; br_hit_n = 0; br_href_n = 1; br_href[0] = 0;
    br_link_css_n = 0; br_doc_h = 0; br_layout_cw = 0; br_scroll = 0;
    k_memset(br_nodes, 0, sizeof(br_nodes));
    br_nodes[0].parent = 0; br_nodes[0].first = 0; br_nodes[0].last = 0; br_nodes[0].next = 0;
    br_nodes[0].kind = 0;
}
static int br_node_new(int kind, int tag, int parent) {
    if (br_node_n >= BR_DOM_MAX) return -1;
    int id = br_node_n++;
    struct BrNode *n = &br_nodes[id];
    k_memset(n, 0, sizeof(*n));
    n->kind = (u8)kind; n->tag = (u16)tag; n->parent = (u16)parent; n->first = 0; n->last = 0; n->next = 0;
    struct BrNode *p = &br_nodes[parent];
    if (p->last) br_nodes[p->last].next = (u16)id; else p->first = (u16)id;
    p->last = (u16)id;
    return id;
}
static void br_attr_scan(const char *raw, int ts, int gt, int *pos) {
    /* advance to next attribute name; returns in *pos */
    while (*pos < gt && (raw[*pos] <= ' ' || raw[*pos] == '/')) (*pos)++;
}
static int br_read_attrs(const char *raw, int ts, int gt, struct BrNode *nd) {
    int i = ts;
    int is_input = (nd->tag == T_INPUT);
    while (i < gt) {
        while (i < gt && (raw[i] <= ' ' || raw[i] == '/')) i++;
        if (i >= gt) break;
        int ns = i;
        while (i < gt && raw[i] > ' ' && raw[i] != '=' && raw[i] != '>') i++;
        int nl = i - ns;
        if (nl <= 0) { i++; continue; }
        while (i < gt && raw[i] <= ' ') i++;
        int vs = i, vl = 0;
        if (i < gt && raw[i] == '=') {
            i++;
            while (i < gt && raw[i] <= ' ') i++;
            int quote = 0;
            if (i < gt && (raw[i] == '"' || raw[i] == '\'')) { quote = raw[i]; i++; }
            vs = i;
            while (i < gt && ((quote && raw[i] != quote) || (!quote && raw[i] > ' ' && raw[i] != '>'))) i++;
            vl = i - vs;
            if (quote && i < gt && raw[i] == quote) i++;
        } else {
            vs = ns; vl = 0;
        }
        const char *an = raw + ns;
        #define AN(s) br_name_is(an, nl, s)
        if (AN("id")) nd->id = br_decode_attr_val(raw + vs, vl);
        else if (AN("class")) nd->cls = br_decode_attr_val(raw + vs, vl);
        else if (AN("style")) nd->style = br_decode_attr_val(raw + vs, vl);
        else if (AN("href")) nd->href = br_decode_attr_val(raw + vs, vl);
        else if (AN("src")) nd->src = br_decode_attr_val(raw + vs, vl);
        else if (AN("alt")) nd->alt = br_decode_attr_val(raw + vs, vl);
        else if (AN("value")) nd->val = br_decode_attr_val(raw + vs, vl);
        else if (AN("placeholder")) nd->ph = br_decode_attr_val(raw + vs, vl);
        else if (AN("type")) nd->type = br_decode_attr_val(raw + vs, vl);
        else if (AN("action")) nd->action = br_decode_attr_val(raw + vs, vl);
        else if (AN("download")) nd->flags |= 1;
        else if (AN("width")) { int p = 0; nd->attr_w = br_len_px(raw + vs, vl, 100, &p); nd->attr_w_pct = (u8)(p ? 1 : 0); }
        else if (AN("height")) { int p = 0; nd->attr_h = br_len_px(raw + vs, vl, 100, &p); nd->attr_h_pct = (u8)(p ? 1 : 0); }
        else if (AN("align")) {
            if (br_name_is(raw + vs, vl, "center")) nd->attr_align = 1;
            else if (br_name_is(raw + vs, vl, "right")) nd->attr_align = 2;
            else nd->attr_align = 0;
        }
        else if (AN("rel") || AN("name") || AN("cellpadding") || AN("cellspacing") || AN("border") || AN("colspan") || AN("rowspan") ||
                 AN("target") || AN("title") || AN("lang") || AN("charset") || AN("http-equiv") || AN("content")) { /* ignored */ }
        #undef AN
        (void)is_input;
        if (i == ns) i++;
    }
    return 1;
}
static int br_find_tag_end(const char *raw, int start, int rawlen, int *out_selfclose) {
    int i = start, quote = 0;
    while (i < rawlen) {
        char c = raw[i];
        if (quote) { if (c == quote) quote = 0; }
        else if (c == '"' || c == '\'') quote = c;
        else if (c == '>') {
            int j = i - 1; while (j > start && raw[j] <= ' ') j--;
            if (out_selfclose) *out_selfclose = (j > start && raw[j] == '/');
            return i;
        }
        i++;
    }
    return rawlen;
}
static int br_find_close_tag(const char *raw, int start, int rawlen, const char *name) {
    int nl = strlen_k(name);
    int i = start;
    while (i + 2 + nl < rawlen) {
        if (raw[i] == '<' && raw[i+1] == '/') {
            int j = i + 2;
            while (j < rawlen && raw[j] <= ' ') j++;
            if (br_name_is(raw + j, nl, name) && (j + nl >= rawlen || raw[j + nl] == '>' || raw[j + nl] <= ' ')) {
                while (j < rawlen && raw[j] != '>') j++;
                return j < rawlen ? j + 1 : rawlen;
            }
        }
        i++;
    }
    return rawlen;
}
static void br_parse_html(int rawlen) {
    br_doc_reset();
    int stack[96], sp = 1;
    stack[0] = 0;
    int p = 0;
    while (p < rawlen) {
        char c = br_raw[p];
        if (c == '<') {
            if (p + 3 < rawlen && br_raw[p+1] == '!' && br_raw[p+2] == '-' && br_raw[p+3] == '-') {
                p += 4; while (p + 2 < rawlen && !(br_raw[p] == '-' && br_raw[p+1] == '-' && br_raw[p+2] == '>')) p++;
                p += (p + 2 < rawlen) ? 3 : 0; continue;
            }
            if (p + 1 < rawlen && (br_raw[p+1] == '!' || br_raw[p+1] == '?')) { while (p < rawlen && br_raw[p] != '>') p++; if (p < rawlen) p++; continue; }
            int close = 0, q = p + 1;
            if (q < rawlen && br_raw[q] == '/') { close = 1; q++; }
            while (q < rawlen && br_raw[q] <= ' ') q++;
            int ts = q;
            while (q < rawlen && (br_raw[q] > ' ' && br_raw[q] != '>' && br_raw[q] != '/')) q++;
            int te = q;
            int selfcl = 0;
            int gt = br_find_tag_end(br_raw, te, rawlen, &selfcl);
            int tn = te - ts;
            int tag = br_tag_id(br_raw + ts, tn);
            if (tn <= 0) { p = gt < rawlen ? gt + 1 : rawlen; continue; }
            if (!close) {
                if (tag == T_SCRIPT) { p = br_find_close_tag(br_raw, gt < rawlen ? gt + 1 : rawlen, rawlen, "script"); continue; }
                if (tag == T_STYLE) {
                    int cs = gt < rawlen ? gt + 1 : rawlen;
                    int ce = cs;
                    while (ce < rawlen) {
                        if (br_raw[ce] == '<' && ce + 1 < rawlen && br_raw[ce+1] == '/') {
                            int j = ce + 2; while (j < rawlen && br_raw[j] <= ' ') j++;
                            if (br_name_is(br_raw + j, 5, "style")) break;
                        }
                        ce++;
                    }
                    br_parse_css(br_raw + cs, ce - cs);
                    p = ce; while (p < rawlen && br_raw[p] != '>') p++; if (p < rawlen) p++;
                    continue;
                }
                if (tag == T_TITLE) { p = br_find_close_tag(br_raw, gt < rawlen ? gt + 1 : rawlen, rawlen, "title"); continue; }
                if (tag == T_SVG || tag == T_CANVAS || tag == T_IFRAME) {
                    /* skip embedded content so its fallback text does not pollute layout */
                    const char *nm = tag == T_SVG ? "svg" : (tag == T_CANVAS ? "canvas" : "iframe");
                    p = br_find_close_tag(br_raw, gt < rawlen ? gt + 1 : rawlen, rawlen, nm); continue;
                }
                /* implicit close rules */
                if (tag == T_P && sp > 0 && br_nodes[stack[sp-1]].tag == T_P) sp--;
                if (tag == T_LI) { while (sp > 1 && br_nodes[stack[sp-1]].tag == T_LI) sp--; }
                if (tag == T_OPTION && sp > 0 && br_nodes[stack[sp-1]].tag == T_OPTION) sp--;
                if (tag == T_TR) { while (sp > 1) { int tt = br_nodes[stack[sp-1]].tag; if (tt == T_TABLE || tt == T_THEAD || tt == T_TBODY || tt == T_TFOOT) break; sp--; } }
                if (tag == T_TD || tag == T_TH) { while (sp > 1 && br_nodes[stack[sp-1]].tag != T_TR && br_nodes[stack[sp-1]].tag != T_TABLE) sp--; }
                int parent = sp > 0 ? stack[sp-1] : 0;
                int nid = br_node_new(1, tag, parent);
                if (nid >= 0) {
                    br_nodes[nid].rawtag = br_intern_lower(br_raw + ts, tn);
                    br_nodes[nid].flags = (u8)((selfcl ? 2 : 0));
                    br_read_attrs(br_raw, te, gt, &br_nodes[nid]);
                    if (tag == T_LINK && br_nodes[nid].href.len && br_name_is(br_raw + te, gt - te, "x")) { /* never */ }
                    if (tag == T_LINK && br_nodes[nid].href.len) {
                        char hv[192]; br_span_to(br_nodes[nid].href, hv, sizeof(hv));
                        int is_css = 0;
                        /* rel attr wasn't stored; re-scan quickly */
                        int ri = te;
                        while (ri < gt) {
                            while (ri < gt && (br_raw[ri] <= ' ' || br_raw[ri] == '/')) ri++;
                            int rs = ri; while (ri < gt && br_raw[ri] > ' ' && br_raw[ri] != '=' && br_raw[ri] != '>') ri++;
                            int rl = ri - rs;
                            while (ri < gt && br_raw[ri] <= ' ') ri++;
                            if (ri < gt && br_raw[ri] == '=') {
                                ri++; while (ri < gt && br_raw[ri] <= ' ') ri++;
                                int qt = 0; if (ri < gt && (br_raw[ri] == '"' || br_raw[ri] == '\'')) { qt = br_raw[ri]; ri++; }
                                int vv = ri; while (ri < gt && ((qt && br_raw[ri] != qt) || (!qt && br_raw[ri] > ' ' && br_raw[ri] != '>'))) ri++;
                                int vlen2 = ri - vv;
                                if (qt && ri < gt && br_raw[ri] == qt) ri++;
                                if (rl == 3 && br_name_is(br_raw + rs, rl, "rel")) {
                                    for (int k = 0; k + 9 < vlen2; k++) if (br_name_is(br_raw + vv + k, 10, "stylesheet")) is_css = 1;
                                    /* also tolerate shorter substring 'style' */
                                    for (int k = 0; k + 4 < vlen2; k++) if (br_name_is(br_raw + vv + k, 5, "style")) is_css = 1;
                                }
                            }
                        }
                        if (is_css && br_link_css_n < BR_CSS_LINKS) {
                            char abs[192]; br_resolve(br_url, hv, abs, sizeof(abs));
                            str_copy(br_link_css[br_link_css_n++], abs, 192);
                        }
                    }
                    if (!br_is_void_tag(tag) && !selfcl && sp < 95) stack[sp++] = nid;
                }
                p = gt < rawlen ? gt + 1 : rawlen;
                continue;
            } else {
                /* closing tag: pop to matching tag */
                int found = -1;
                for (int k = sp - 1; k >= 1; k--) {
                    if (br_nodes[stack[k]].tag == tag) { found = k; break; }
                }
                if (found >= 0) sp = found;
                p = gt < rawlen ? gt + 1 : rawlen;
                continue;
            }
        }
        /* text run */
        u32 start = br_text_n;
        while (p < rawlen && br_raw[p] != '<') {
            if (br_raw[p] == '&') { br_entity_decode(&p, rawlen); continue; }
            br_text_putc((unsigned char)br_raw[p]); p++;
        }
        if (br_text_n > start && sp > 0) {
            int parent = stack[sp-1];
            int tn = br_node_new(2, T_UNKNOWN, parent);
            if (tn >= 0) { br_nodes[tn].text.off = start; br_nodes[tn].text.len = br_text_n - start; }
        }
    }
}

/* ---------- style computation ---------- */
static void br_style_reset(BrStyle *s, const BrStyle *parent) {
    k_memset(s, 0, sizeof(*s));
    s->color = parent ? parent->color : 0x1F2937;
    s->font_px = parent ? parent->font_px : 16;
    s->line_h = parent ? parent->line_h : 19;
    s->bold = parent ? parent->bold : 0;
    s->underline = parent ? parent->underline : 0;
    s->align = parent ? parent->align : 0;
    s->pre = parent ? parent->pre : 0;
    s->bg = 0xFFFFFF; s->has_bg = 0; s->bcolor = 0x94A3B8; s->bw = 0; s->radius = 0;
    s->disp = D_INLINE; s->width_mode = WM_SIZE_AUTO;
}
static void br_style_tag_default(BrStyle *s, int tag) {
    switch (tag) {
    case T_HTML: case T_BODY: s->disp = D_BLOCK; if (tag == T_BODY && !s->has_bg) { s->bg = 0xFFFFFF; s->has_bg = 1; } break;
    case T_HEAD: case T_TITLE: case T_META: case T_LINK: case T_SCRIPT: case T_STYLE: s->disp = D_NONE; break;
    case T_DIV: case T_SECTION: case T_ARTICLE: case T_HEADER: case T_FOOTER: case T_NAV: case T_MAIN: case T_ASIDE:
    case T_FORM: case T_DL: case T_DT: case T_DD: s->disp = D_BLOCK; break;
    case T_P: s->disp = D_BLOCK; s->mt = 8; s->mb = 8; break;
    case T_H1: s->disp = D_BLOCK; s->font_px = 30; s->line_h = 34; s->bold = 1; s->mt = 12; s->mb = 8; break;
    case T_H2: s->disp = D_BLOCK; s->font_px = 26; s->line_h = 30; s->bold = 1; s->mt = 10; s->mb = 8; break;
    case T_H3: s->disp = D_BLOCK; s->font_px = 22; s->line_h = 26; s->bold = 1; s->mt = 8; s->mb = 6; break;
    case T_H4: s->disp = D_BLOCK; s->font_px = 19; s->line_h = 23; s->bold = 1; s->mt = 8; s->mb = 5; break;
    case T_H5: s->disp = D_BLOCK; s->font_px = 17; s->line_h = 21; s->bold = 1; s->mt = 6; s->mb = 4; break;
    case T_H6: s->disp = D_BLOCK; s->font_px = 16; s->line_h = 20; s->bold = 1; s->mt = 6; s->mb = 4; break;
    case T_A: s->color = 0x2563EB; s->underline = 1; break;
    case T_UL: case T_OL: s->disp = D_BLOCK; s->mt = 8; s->mb = 8; s->pl = 26; break;
    case T_LI: s->disp = D_LIST_ITEM; s->mt = 2; s->mb = 2; break;
    case T_TABLE: s->disp = D_TABLE; s->mt = 4; s->mb = 4; break;
    case T_THEAD: case T_TBODY: case T_TFOOT: s->disp = D_BLOCK; break;
    case T_TR: s->disp = D_ROW; break;
    case T_TD: s->disp = D_CELL; s->pt = 5; s->pb = 5; s->pl = 8; s->pr = 8; break;
    case T_TH: s->disp = D_CELL; s->pt = 5; s->pb = 5; s->pl = 8; s->pr = 8; s->bold = 1; s->align = 1; break;
    case T_BR: break;
    case T_HR: s->disp = D_BLOCK; s->height = 2; s->bg = 0xE2E8F0; s->has_bg = 1; s->mt = 8; s->mb = 8; break;
    case T_PRE: s->disp = D_BLOCK; s->pre = 1; s->bg = 0xF1F5F9; s->has_bg = 1; s->pt = 8; s->pb = 8; s->pl = 10; s->pr = 10; s->mt = 8; s->mb = 8; break;
    case T_CODE: s->bg = 0xF1F5F9; s->has_bg = 1; break;
    case T_B: case T_STRONG: s->bold = 1; break;
    case T_U: s->underline = 1; break;
    case T_SMALL: s->font_px = 13; s->line_h = 17; break;
    case T_BIG: s->font_px = 20; s->line_h = 23; break;
    case T_CENTER: s->disp = D_BLOCK; s->align = 1; break;
    case T_BLOCKQUOTE: s->disp = D_BLOCK; s->ml = 12; s->pl = 12; s->bg = 0xF8FAFC; s->has_bg = 1; s->mt = 8; s->mb = 8; break;
    case T_INPUT: s->disp = D_INLINE_BLOCK; break;
    case T_BUTTON: s->disp = D_INLINE_BLOCK; break;
    case T_TEXTAREA: s->disp = D_INLINE_BLOCK; break;
    case T_SELECT: s->disp = D_INLINE_BLOCK; break;
    case T_IMG: s->disp = D_INLINE_BLOCK; break;
    case T_LABEL: s->disp = D_INLINE; break;
    default: break;
    }
}
static void br_apply_html_attrs(struct BrNode *nd, BrStyle *s) {
    if (nd->attr_w > 0) { s->width_mode = nd->attr_w_pct ? WM_SIZE_PCT : WM_SIZE_PX; s->width = nd->attr_w; }
    if (nd->attr_h > 0) s->height = nd->attr_h;
    if (nd->attr_align == 1) s->align = 1;
    else if (nd->attr_align == 2) s->align = 2;
    if (nd->tag == T_FONT) {
        /* color attr quick parse from pool: stored nowhere separately; skip complex */
    }
}
static void br_apply_rules(int nid, BrStyle *s) {
    int idx[32], spec[32], n = 0;
    for (int r = 0; r < br_rule_n; r++) {
        char sel[192]; br_span_to(br_rules[r].sel, sel, sizeof(sel));
        if (br_match_selector(sel, strlen_k(sel), nid)) {
            int sp = br_sel_spec(br_rules[r].sel);
            if (n < 32) {
                int k = n++;
                while (k > 0 && spec[k-1] > sp) { idx[k] = idx[k-1]; spec[k] = spec[k-1]; k--; }
                idx[k] = r; spec[k] = sp;
            } else if (sp > spec[31]) {
                int k = 31;
                while (k > 0 && spec[k-1] > sp) { idx[k] = idx[k-1]; spec[k] = spec[k-1]; k--; }
                idx[k] = r; spec[k] = sp;
            }
        }
    }
    for (int i = 0; i < n; i++) {
        char decl[1600]; br_span_to(br_rules[idx[i]].decl, decl, sizeof(decl));
        br_apply_decls(s, decl, strlen_k(decl));
    }
}
static void br_compute_styles(int nid, const BrStyle *parent) {
    if (nid < 0 || nid >= br_node_n) return;
    struct BrNode *nd = &br_nodes[nid];
    if (nd->kind == 2) {
        if (parent) nd->cst = *parent;
        return;
    }
    BrStyle s; br_style_reset(&s, parent);
    if (nid != 0) {
        br_style_tag_default(&s, nd->tag);
        br_apply_html_attrs(nd, &s);
        br_apply_rules(nid, &s);
        if (nd->style.len) {
            char decl[1600]; br_span_to(nd->style, decl, sizeof(decl));
            br_apply_decls(&s, decl, strlen_k(decl));
        }
        if (nd->tag == T_LI) { if (s.disp == D_INLINE) s.disp = D_LIST_ITEM; }
        if (nd->tag == T_TD || nd->tag == T_TH) s.disp = D_CELL;
        if (nd->tag == T_TR) { if (s.disp == D_INLINE) s.disp = D_ROW; }
        if (nd->tag == T_TABLE) { if (s.disp == D_INLINE) s.disp = D_TABLE; }
    } else {
        s.disp = D_BLOCK;
    }
    nd->cst = s;
    if (s.disp == D_NONE) return;
    for (int c = nd->first; c; c = br_nodes[c].next) br_compute_styles(c, &s);
}
static int br_find_body(int nid) {
    for (int c = br_nodes[nid].first; c; c = br_nodes[c].next) {
        if (br_nodes[c].tag == T_BODY) return c;
        int r = br_find_body(c);
        if (r) return r;
    }
    return 0;
}

/* ---------- layout engine ---------- */
enum { BRK_TEXT = 0, BRK_BOX };
struct BrRun {
    int x, w;
    u32 toff; u16 tlen;
    u32 color, bg, bcolor;
    u16 href_off, href_len;
    u8 kind, bold, underline, download, boxkind, scale;
    int box_h, bak;
    u16 bw, radius;
};
struct BrFlow { int x0, width, y, cur_w, line_h, align, pre, last_space; };
static struct BrRun br_runs[BR_RUN_MAX];
static int br_run_n;

static int br_draw_push(int type) {
    if (br_draw_n >= BR_DRAW_MAX) return -1;
    struct BrDraw *d = &br_draws[br_draw_n];
    k_memset(d, 0, sizeof(*d));
    d->type = (u16)type;
    return br_draw_n++;
}
static int br_add_rect(int x, int y, int w, int h, u32 bg, int has_bg, u32 bcolor, int bw, int radius) {
    int i = br_draw_push(BRD_RECT);
    if (i < 0) return -1;
    struct BrDraw *d = &br_draws[i];
    d->x = x; d->y = y; d->w = w; d->h = h; d->bg = bg; d->has_bg = (u16)(has_bg ? 1 : 0);
    d->bcolor = bcolor; d->bw = (u16)(bw > 0 ? bw : 0); d->radius = (u16)(radius > 0 ? radius : 0);
    d->bsides = 15;
    return i;
}
static int br_add_text(int x, int y, u32 off, int len, u32 color, int bold, int underline, int bg, int has_bg, int scale) {
    if (len <= 0) return -1;
    if (has_bg) br_add_rect(x, y, 0, 0, (u32)bg, 1, 0, 0, 0); /* placeholder replaced below */
    int i = br_draw_push(BRD_TEXT);
    if (i < 0) return -1;
    struct BrDraw *d = &br_draws[i];
    d->x = x; d->y = y; d->w = 0; d->h = (u16)(16 * (scale > 1 ? scale : 1)); d->color = color; d->toff = off; d->tlen = (u32)len;
    d->flags = (u16)((bold ? 1 : 0) | (underline ? 2 : 0));
    d->bg = (u32)bg; d->has_bg = (u16)(has_bg ? 1 : 0); d->scale = (u16)(scale > 1 ? scale : 1);
    return i;
}
static void br_add_hit(int x, int y, int w, int h, u32 hover, int hlen, int dl) {
    if (!hover || hlen <= 0 || br_hit_n >= BR_HIT_MAX) return;
    struct BrHit *h0 = &br_hits[br_hit_n++];
    h0->x = x; h0->y = y; h0->w = w; h0->h = h; h0->href_off = hover; h0->href_len = (u16)hlen; h0->download = (u8)(dl ? 1 : 0);
}
static int br_measure_text(u32 off, int len) {
    int w = 0; int i = 0;
    while (i < len) {
        unsigned char c = (unsigned char)br_text[off + i];
        if (c < 0x80) { w += 8; i++; }
        else { w += 16; int n = 1; if ((c & 0xE0) == 0xC0) n = 2; else if ((c & 0xF0) == 0xE0) n = 3; else if ((c & 0xF8) == 0xF0) n = 4; i += n; }
    }
    return w;
}
static void br_flow_init(struct BrFlow *f, int x0, int y, int width, int align, int pre) {
    f->x0 = x0; f->width = width < 20 ? 20 : width; f->y = y; f->cur_w = 0; f->line_h = 0;
    f->align = align; f->pre = pre; f->last_space = 0;
    br_run_n = 0;
}
static void br_flow_flush(struct BrFlow *f) {
    if (br_run_n <= 0) { f->cur_w = 0; f->line_h = 0; f->last_space = 0; return; }
    int total = f->cur_w;
    int add = 0;
    if (f->align == 1) add = (f->width - total) / 2;
    else if (f->align == 2) add = f->width - total;
    if (add < 0) add = 0;
    int lh = f->line_h; if (lh < 18) lh = 18;
    int base_y = f->y;
    for (int i = 0; i < br_run_n; i++) {
        struct BrRun *r = &br_runs[i];
        int x = f->x0 + add + r->x;
        if (r->kind == BRK_TEXT) {
            int sc = r->scale > 0 ? r->scale : 1;
            int th = 16 * sc;
            int ty = base_y + (lh > th ? (lh - th) / 2 : 0);
            if (r->bg != 0 && r->bak) {
                int bi = br_draw_push(BRD_RECT);
                if (bi >= 0) { br_draws[bi].x = x; br_draws[bi].y = ty; br_draws[bi].w = r->w; br_draws[bi].h = th; br_draws[bi].bg = r->bg; br_draws[bi].has_bg = 1; }
            }
            br_add_text(x, ty, r->toff, r->tlen, r->color, r->bold, r->underline, 0, 0, sc);
            if (r->underline) {
                int li = br_draw_push(BRD_LINE);
                if (li >= 0) { br_draws[li].x = x; br_draws[li].y = ty + th; br_draws[li].w = r->w; br_draws[li].h = 1; br_draws[li].color = r->color; }
            }
            br_add_hit(x, ty, r->w, th, r->href_off, r->href_len, r->download);
        } else {
            int bh = r->box_h > 0 ? r->box_h : lh;
            int by = base_y + (lh > bh ? (lh - bh) / 2 : 0);
            int bgcol = r->bg; if (r->bak == 0) bgcol = 0xF1F5F9;
            if (r->bw > 0) {
                int bi = br_draw_push(BRD_RECT);
                if (bi >= 0) { br_draws[bi].x = x; br_draws[bi].y = by; br_draws[bi].w = r->w; br_draws[bi].h = bh; br_draws[bi].bg = bgcol; br_draws[bi].has_bg = 1; br_draws[bi].bcolor = r->bcolor; br_draws[bi].bw = r->bw; br_draws[bi].radius = r->radius; br_draws[bi].bsides = 15; }
            } else {
                int bi = br_draw_push(BRD_RECT);
                if (bi >= 0) { br_draws[bi].x = x; br_draws[bi].y = by; br_draws[bi].w = r->w; br_draws[bi].h = bh; br_draws[bi].bg = bgcol; br_draws[bi].has_bg = 1; br_draws[bi].bcolor = r->bcolor; br_draws[bi].bw = 0; br_draws[bi].radius = r->radius; br_draws[bi].bsides = 15; }
            }
            if (r->tlen > 0) {
                int tlen2 = (int)r->tlen;
                int max_w = r->w - 10; if (max_w < 8) max_w = 8;
                while (tlen2 > 0 && br_measure_text(r->toff, tlen2) > max_w) {
                    tlen2--;
                    while (tlen2 > 0 && (((unsigned char)br_text[r->toff + tlen2]) & 0xC0) == 0x80) tlen2--;
                }
                if (tlen2 > 0) {
                    int tw = br_measure_text(r->toff, tlen2);
                    int tx = x + (r->w - tw) / 2; if (tx < x + 4) tx = x + 4;
                    int ty = by + (bh > 16 ? (bh - 16) / 2 : 0);
                    br_add_text(tx, ty, r->toff, tlen2, r->color, r->bold, 0, 0, 0, 1);
                }
                br_add_hit(x, by, r->w, bh, r->href_off, r->href_len, r->download);
            } else {
                br_add_hit(x, by, r->w, bh, r->href_off, r->href_len, r->download);
            }
        }
    }
    f->y = base_y + lh;
    f->cur_w = 0; f->line_h = 0; f->last_space = 0; br_run_n = 0;
}
static struct BrRun *br_run_new(void) {
    if (br_run_n >= BR_RUN_MAX) return 0;
    struct BrRun *r = &br_runs[br_run_n++];
    k_memset(r, 0, sizeof(*r));
    r->x = 0; r->w = 0;
    return r;
}
static void br_flow_split(struct BrFlow *f) { br_flow_flush(f); }
static void br_flow_add_text(struct BrFlow *f, u32 off, int len, const BrStyle *st, u32 hoff, int hlen, int dl) {
    int i = 0;
    int sc = (st->font_px >= 28) ? 2 : 1;
    int min_lh = 16 * sc + 4;
    while (i < len) {
        unsigned char c = (unsigned char)br_text[off + i];
        int n = 1, cp = c, cw = 8 * sc;
        if (c >= 0x80) {
            int k = 2;
            if ((c & 0xF0) == 0xE0) k = 3; else if ((c & 0xF8) == 0xF0) k = 4;
            if (k > len - i) k = len - i;
            n = k; cw = 16 * sc;
            cp = c;
        }
        if (cp == '\r') { i += n; continue; }
        if (cp == '\n') {
            if (st->pre) { br_flow_flush(f); i += n; continue; }
            cp = ' ';
        }
        if (cp == '\t') cp = ' ';
        if (!st->pre && cp == ' ') {
            if (f->cur_w == 0) { i += n; continue; }
            if (f->last_space) { i += n; continue; }
        }
        if (f->cur_w + cw > f->width && f->cur_w > 0) {
            br_flow_flush(f);
            if (!st->pre && cp == ' ') { i += n; continue; }
        }
        struct BrRun *r = 0;
        if (br_run_n > 0) {
            struct BrRun *pr = &br_runs[br_run_n - 1];
            if (pr->kind == BRK_TEXT && pr->color == st->color && pr->bg == st->bg && pr->bak == st->has_bg &&
                pr->bold == st->bold && pr->underline == st->underline && pr->href_off == hoff && pr->href_len == hlen &&
                pr->download == dl && pr->scale == sc && pr->toff + pr->tlen == off + (u32)i) r = pr;
        }
        if (!r) r = br_run_new();
        if (!r) { i += n; continue; }
        if (r->tlen == 0) {
            r->x = f->cur_w; r->kind = BRK_TEXT; r->toff = off + (u32)i; r->color = st->color;
            r->bg = st->bg; r->bak = st->has_bg; r->bold = (u8)st->bold; r->underline = (u8)st->underline;
            r->href_off = (u16)hoff; r->href_len = (u16)hlen; r->download = (u8)(dl ? 1 : 0);
            r->scale = (u8)sc;
        }
        r->tlen = (u16)(r->tlen + n); r->w += cw; f->cur_w += cw;
        int lh = st->line_h; if (lh < 18) lh = 18; if (lh < min_lh) lh = min_lh;
        if (f->line_h < lh) f->line_h = lh;
        f->last_space = (cp == ' ');
        i += n;
    }
}
static void br_flow_add_box(struct BrFlow *f, int w, int h, u32 bg, int has_bg, u32 bcolor, int bw, int radius,
                            u32 toff, int tlen, u32 color, int bold, u32 hoff, int hlen, int dl) {
    if (w < 8) w = 8;
    if (w > f->width) w = f->width;
    if (f->cur_w + w > f->width && f->cur_w > 0) br_flow_flush(f);
    struct BrRun *r = br_run_new();
    if (!r) return;
    r->kind = BRK_BOX; r->x = f->cur_w; r->w = w; r->box_h = h; r->bg = bg; r->bak = has_bg;
    r->bcolor = bcolor; r->bw = (u16)(bw > 0 ? bw : 0); r->radius = (u16)(radius > 0 ? radius : 0);
    r->toff = toff; r->tlen = (u16)tlen; r->color = color; r->bold = (u8)bold;
    r->href_off = (u16)hoff; r->href_len = (u16)hlen; r->download = (u8)(dl ? 1 : 0);
    f->cur_w += w;
    if (f->line_h < h) f->line_h = h;
    f->last_space = 0;
}
static void br_flow_box_kind(struct BrFlow *f, int w, int h, u32 bg, int has_bg, u32 bcolor, int bw, int radius,
                             u32 toff, int tlen, u32 color, int bold, u32 hoff, int hlen, int dl) {
    br_flow_add_box(f, w, h, bg, has_bg, bcolor, bw, radius, toff, tlen, color, bold, hoff, hlen, dl);
}
static void br_text_append(const char *s, u32 *off, int *len) {
    *off = br_text_n; *len = 0;
    while (*s && br_text_n < BR_TEXT_MAX - 1) { br_text[br_text_n++] = *s++; (*len)++; }
}
static void br_flow_gather_text(int nid, char *out, int cap, int *n) {
    for (int c = br_nodes[nid].first; c; c = br_nodes[c].next) {
        struct BrNode *ch = &br_nodes[c];
        if (ch->kind == 2) {
            for (u32 i = 0; i < ch->text.len && *n < cap - 1; i++) {
                char q = br_text[ch->text.off + i];
                if (q == '\r' || q == '\n' || q == '\t') q = ' ';
                out[(*n)++] = q;
            }
        } else if (ch->tag != T_BR && ch->tag != T_SCRIPT && ch->tag != T_STYLE) {
            br_flow_gather_text(c, out, cap, n);
        }
    }
    out[*n] = 0;
}
static int br_find_form_action(int nid) {
    int p = br_nodes[nid].parent;
    while (p > 0) {
        if (br_nodes[p].tag == T_FORM) {
            if (br_nodes[p].action.len) {
                char a[192], abs[192]; br_span_to(br_nodes[p].action, a, sizeof(a));
                br_resolve(br_url, a, abs, sizeof(abs));
                return br_href_put(abs, strlen_k(abs));
            }
            return 0;
        }
        p = br_nodes[p].parent;
    }
    return 0;
}
static int br_link_for_node(int nid, int base_h, int *hlen, int *dl) {
    if (br_nodes[nid].tag == T_A && br_nodes[nid].href.len) {
        char h[192], abs[192]; br_span_to(br_nodes[nid].href, h, sizeof(h));
        br_resolve(br_url, h, abs, sizeof(abs));
        int off = br_href_put(abs, strlen_k(abs));
        *hlen = strlen_k(abs); *dl = (br_nodes[nid].flags & 1) ? 1 : 0;
        return off;
    }
    *hlen = 0; *dl = 0; return base_h;
}
static int br_layout_block(int nid, int x, int y, int avail_w, int marker_ord);
static void br_layout_table(int nid, int x, int y, int avail_w, int *out_bottom);

static void br_flow_control(struct BrFlow *f, int nid, int base_h, int hlen, int dl) {
    struct BrNode *nd = &br_nodes[nid];
    BrStyle *st = &nd->cst;
    int tag = nd->tag;
    char lab[128]; int ln = 0;
    char tmp[128]; int tn = 0;
    int hoff = base_h, hl = hlen, ddl = dl;
    if (tag == T_A) { hlen = 0; hoff = base_h; }
    if (tag == T_IMG) {
        char alt[64]; br_span_to(nd->alt, alt, sizeof(alt));
        if (!alt[0]) str_copy(alt, "图片", sizeof(alt));
        for (int i = 0; alt[i] && ln < 120; i++) lab[ln++] = alt[i];
        int w;
        if (nd->attr_w > 0) w = nd->attr_w_pct ? f->width * nd->attr_w / 100 : nd->attr_w;
        else if (st->width_mode == WM_SIZE_PX) w = st->width;
        else if (st->width_mode == WM_SIZE_PCT) w = f->width * st->width / 100;
        else w = 120;
        int h = nd->attr_h > 0 ? nd->attr_h : (st->height > 0 ? st->height : 60);
        if (w < 24) w = 24; if (w > f->width) w = f->width; if (h < 20) h = 20; if (h > 260) h = 260;
        u32 to = 0; int tl = 0; br_text_append(lab, &to, &tl);
        if (nd->src.len) {
            char s2[192], abs[192]; br_span_to(nd->src, s2, sizeof(s2));
            br_resolve(br_url, s2, abs, sizeof(abs));
            hoff = br_href_put(abs, strlen_k(abs)); hl = strlen_k(abs); ddl = 1;
        }
        br_flow_box_kind(f, w, h, 0xF1F5F9, 1, 0x94A3B8, 1, 0, to, tl, 0x64748B, 0, hoff, hl, ddl);
        return;
    }
    if (tag == T_INPUT) {
        char typ[32]; br_span_to(nd->type, typ, sizeof(typ));
        int is_btn = br_name_is(typ, strlen_k(typ), "submit") || br_name_is(typ, strlen_k(typ), "button") || br_name_is(typ, strlen_k(typ), "reset");
        if (br_name_is(typ, strlen_k(typ), "hidden")) return;
        if (is_btn) {
            br_span_to(nd->val, lab, sizeof(lab)); if (!lab[0]) str_copy(lab, "提交", sizeof(lab));
            int w = strlen_k(lab) * 8 + 28; if (w < 76) w = 76;
            u32 to = 0; int tl = 0; br_text_append(lab, &to, &tl);
            int fa = br_find_form_action(nid); if (fa) { hoff = fa; hl = strlen_k(br_href + fa); ddl = 0; }
            br_flow_box_kind(f, w, 32, 0x2563EB, 1, 0, 0, 6, to, tl, 0xFFFFFF, 1, hoff, hl, ddl);
            return;
        }
        br_span_to(nd->ph, lab, sizeof(lab)); if (!lab[0]) br_span_to(nd->val, lab, sizeof(lab)); if (!lab[0]) str_copy(lab, "输入框", sizeof(lab));
        int w = nd->attr_w > 0 ? nd->attr_w : (st->width_mode == WM_SIZE_PX ? st->width : 220);
        if (w < 60) w = 60; if (w > f->width) w = f->width;
        u32 to = 0; int tl = 0; br_text_append(lab, &to, &tl);
        br_flow_box_kind(f, w, 32, 0xFFFFFF, 1, 0xCBD5E1, 1, 4, to, tl, 0x94A3B8, 0, 0, 0, 0);
        return;
    }
    if (tag == T_TEXTAREA) {
        br_span_to(nd->ph, lab, sizeof(lab)); if (!lab[0]) str_copy(lab, "多行输入", sizeof(lab));
        int w = nd->attr_w > 0 ? nd->attr_w : 260; if (w > f->width) w = f->width;
        u32 to = 0; int tl = 0; br_text_append(lab, &to, &tl);
        br_flow_box_kind(f, w, 68, 0xFFFFFF, 1, 0xCBD5E1, 1, 4, to, tl, 0x94A3B8, 0, 0, 0, 0);
        return;
    }
    if (tag == T_SELECT) {
        int c = nd->first;
        while (c && br_nodes[c].tag != T_OPTION) c = br_nodes[c].next;
        if (c) br_flow_gather_text(c, lab, sizeof(lab), &ln); else str_copy(lab, "选择", sizeof(lab));
        int w = 160; if (w > f->width) w = f->width;
        u32 to = 0; int tl = 0; br_text_append(lab, &to, &tl);
        br_flow_box_kind(f, w, 32, 0xFFFFFF, 1, 0xCBD5E1, 1, 4, to, tl, 0x334155, 0, 0, 0, 0);
        return;
    }
    if (tag == T_BUTTON) {
        br_flow_gather_text(nid, lab, sizeof(lab), &ln);
        if (!lab[0]) br_span_to(nd->val, lab, sizeof(lab));
        if (!lab[0]) str_copy(lab, "按钮", sizeof(lab));
        int w = st->width_mode == WM_SIZE_PX && st->width > 0 ? st->width : (strlen_k(lab) * 8 + 32);
        if (w < 76) w = 76; if (w > f->width) w = f->width;
        u32 bg = st->has_bg ? st->bg : 0x2563EB;
        u32 fg = st->color != 0x1F2937 ? st->color : 0xFFFFFF;
        u32 to = 0; int tl = 0; br_text_append(lab, &to, &tl);
        int fa = br_find_form_action(nid); if (fa) { hoff = fa; hl = strlen_k(br_href + fa); ddl = 0; }
        br_flow_box_kind(f, w, 34, bg, 1, st->bcolor, st->bw > 0 ? st->bw : 0, st->radius ? st->radius : 6, to, tl, fg, 1, hoff, hl, ddl);
        (void)tmp; (void)tn;
    }
}

static void br_flow_node(int nid, struct BrFlow *f, u32 href_off, int href_len, int dl);
static void br_flow_inline_children(int nid, struct BrFlow *f, u32 href_off, int href_len, int dl) {
    for (int c = br_nodes[nid].first; c; c = br_nodes[c].next) br_flow_node(c, f, href_off, href_len, dl);
}
static void br_flow_node(int nid, struct BrFlow *f, u32 href_off, int href_len, int dl) {
    if (nid <= 0 || nid >= br_node_n) return;
    struct BrNode *nd = &br_nodes[nid];
    if (nd->kind == 2) {
        br_flow_add_text(f, nd->text.off, (int)nd->text.len, &nd->cst, href_off, href_len, dl);
        return;
    }
    BrStyle *st = &nd->cst;
    if (st->disp == D_NONE) return;
    int tag = nd->tag;
    if (tag == T_BR) { br_flow_flush(f); return; }
    if (tag == T_HR) { br_flow_flush(f); int end = br_layout_block(nid, f->x0, f->y, f->width, -1); f->y = end; return; }
    if (tag == T_IMG || tag == T_INPUT || tag == T_BUTTON || tag == T_TEXTAREA || tag == T_SELECT) {
        br_flow_control(f, nid, (int)href_off, href_len, dl);
        return;
    }
    u32 myhoff = href_off; int myhlen = href_len, mydl = dl;
    if (tag == T_A) { myhoff = (u32)br_link_for_node(nid, (int)href_off, &myhlen, &mydl); }
    int force_inline = (st->disp == D_INLINE);
    int is_block = 0;
    if (st->disp == D_BLOCK || st->disp == D_TABLE || st->disp == D_ROW || st->disp == D_CELL) is_block = 1;
    else if (!force_inline && st->disp != D_INLINE_BLOCK && br_tag_is_block(tag)) is_block = 1;
    if (is_block) {
        br_flow_flush(f);
        int ord = -1;
        if (tag == T_LI) {
            int pnode = nd->parent;
            if (pnode > 0 && br_nodes[pnode].tag == T_OL) {
                /* count preceding li siblings */
                int cnt = 0;
                for (int c = br_nodes[pnode].first; c && c != nid; c = br_nodes[c].next) if (br_nodes[c].tag == T_LI) cnt++;
                ord = cnt + 1;
            } else ord = 0;
        }
        int end = br_layout_block(nid, f->x0, f->y, f->width, ord);
        f->y = end;
        return;
    }
    if (st->disp == D_INLINE_BLOCK) {
        /* styled inline-block: render text-only widgets like CSS buttons as a box */
        char g[160]; int gn = 0; br_flow_gather_text(nid, g, sizeof(g), &gn);
        if ((st->has_bg || st->bw > 0 || st->pt > 0 || st->pl > 0) && gn > 0) {
            int tw = br_measure_text(0, 0);
            (void)tw;
            int lw = 0;
            for (int i = 0; i < gn; ) {
                unsigned char cc = (unsigned char)g[i];
                lw += cc < 0x80 ? 8 : 16;
                i += cc < 0x80 ? 1 : ((cc & 0xE0) == 0xC0 ? 2 : ((cc & 0xF0) == 0xE0 ? 3 : 4));
            }
            int w = st->width_mode == WM_SIZE_PX && st->width > 0 ? st->width : lw + st->pl + st->pr + 8;
            int h = st->height > 0 ? st->height : (st->line_h + st->pt + st->pb + 4);
            if (w < 24) w = 24;
            u32 to = 0; int tl = 0; br_text_append(g, &to, &tl);
            u32 bg = st->has_bg ? st->bg : 0xF8FAFC;
            br_flow_box_kind(f, w, h, bg, 1, st->bcolor, st->bw, st->radius, to, tl, st->color, st->bold, myhoff, myhlen, mydl);
            return;
        }
    }
    /* normal inline container */
    br_flow_inline_children(nid, f, myhoff, myhlen, mydl);
}

static void br_flow_children(int nid, struct BrFlow *f) {
    int is_ol = (br_nodes[nid].tag == T_OL);
    int li_cnt = 0;
    for (int c = br_nodes[nid].first; c; c = br_nodes[c].next) {
        int tag = br_nodes[c].tag;
        if (br_nodes[c].kind == 1 && tag == T_LI) {
            br_flow_flush(f);
            int ord;
            if (is_ol) { li_cnt++; ord = li_cnt; } else ord = 0;
            int end = br_layout_block(c, f->x0, f->y, f->width, ord);
            f->y = end;
            continue;
        }
        br_flow_node(c, f, 0, 0, 0);
    }
}

static void br_collect_rows(int nid, int *rows, int *rn, int max) {
    for (int c = br_nodes[nid].first; c; c = br_nodes[c].next) {
        if (br_nodes[c].kind != 1) continue;
        int tag = br_nodes[c].tag;
        if (tag == T_TR) { if (*rn < max) rows[(*rn)++] = c; }
        else if (tag == T_THEAD || tag == T_TBODY || tag == T_TFOOT) br_collect_rows(c, rows, rn, max);
        else if (tag == T_TABLE) continue;
    }
}
static void br_layout_table(int nid, int x, int y, int avail_w, int *out_bottom) {
    struct BrNode *nd = &br_nodes[nid];
    BrStyle *st = &nd->cst;
    int w = avail_w;
    if (st->width_mode == WM_SIZE_PX && st->width > 0 && st->width < w) w = st->width;
    else if (st->width_mode == WM_SIZE_PCT && st->width > 0) { w = w * st->width / 100; if (w < 40) w = 40; }
    if (st->max_w > 0 && w > st->max_w) w = st->max_w;
    x += st->ml;
    if (st->mauto_l && st->mauto_r && w < avail_w) x += (avail_w - w) / 2;
    y += st->mt;
    int dx = -1;
    if (st->has_bg || st->bw > 0) { dx = br_add_rect(x, y, w, 0, st->has_bg ? st->bg : 0xFFFFFF, st->has_bg ? 1 : 0, st->bcolor, st->bw, st->radius); if (dx >= 0) br_draws[dx].bsides = (u16)(st->bsides ? st->bsides : 15); }
    int ix = x + st->pl, iy = y + st->pt, iw = w - st->pl - st->pr; if (iw < 20) iw = 20;
    int rows[128], rn = 0;
    br_collect_rows(nid, rows, &rn, 128);
    int cy = iy;
    for (int r = 0; r < rn; r++) {
        int row = rows[r];
        int cells[24], cn = 0;
        for (int c = br_nodes[row].first; c; c = br_nodes[c].next) {
            if (br_nodes[c].kind == 1 && (br_nodes[c].tag == T_TD || br_nodes[c].tag == T_TH) && cn < 24) cells[cn++] = c;
        }
        if (cn <= 0) continue;
        int colw = iw / cn; if (colw < 20) colw = 20;
        BrStyle *rs = &br_nodes[row].cst;
        int rdx = -1;
        if (rs->has_bg || rs->bw > 0) { rdx = br_add_rect(ix, cy, iw, 0, rs->has_bg ? rs->bg : 0xFFFFFF, rs->has_bg ? 1 : 0, rs->bcolor, rs->bw, rs->radius); if (rdx >= 0) br_draws[rdx].bsides = (u16)(rs->bsides ? rs->bsides : 15); }
        int row_bottom = cy;
        for (int c = 0; c < cn; c++) {
            int cell = cells[c];
            int cb = br_layout_block(cell, ix + c * colw, cy, colw, -1);
            if (cb > row_bottom) row_bottom = cb;
        }
        if (row_bottom <= cy) row_bottom = cy + 20;
        if (rdx >= 0) br_draws[rdx].h = row_bottom - cy;
        cy = row_bottom;
    }
    int h = cy - y + st->pb;
    if (h < 8) h = 8;
    if (st->height > 0 && h < st->height) h = st->height;
    if (dx >= 0) br_draws[dx].h = h;
    *out_bottom = y + h + st->mb;
}

static int br_layout_block(int nid, int x, int y, int avail_w, int marker_ord) {
    if (nid <= 0 || nid >= br_node_n) return y;
    struct BrNode *nd = &br_nodes[nid];
    BrStyle *st = &nd->cst;
    if (st->disp == D_NONE) return y;
    if (nd->tag == T_HR && st->height <= 0) { st->height = 2; if (!st->has_bg) { st->has_bg = 1; st->bg = 0xE2E8F0; } }
    if (nd->tag == T_TABLE) {
        int bottom = y;
        /* apply margins/bg inside br_layout_table */
        br_layout_table(nid, x, y, avail_w, &bottom);
        return bottom;
    }
    int w = avail_w;
    if (st->width_mode == WM_SIZE_PX && st->width > 0 && st->width < w) w = st->width;
    else if (st->width_mode == WM_SIZE_PCT && st->width > 0) { w = w * st->width / 100; if (w < 20) w = 20; }
    if (st->max_w > 0 && w > st->max_w) w = st->max_w;
    x += st->ml;
    if (st->mauto_l && st->mauto_r) { int freew = avail_w - st->ml - st->mr; if (w < freew) x += (freew - w) / 2; }
    y += st->mt;
    int dx = -1;
    if (st->has_bg || st->bw > 0) { dx = br_add_rect(x, y, w, 0, st->has_bg ? st->bg : 0xFFFFFF, st->has_bg ? 1 : 0, st->bcolor, st->bw, st->radius); if (dx >= 0) br_draws[dx].bsides = (u16)(st->bsides ? st->bsides : 15); }
    int ix = x + st->pl, iy = y + st->pt, iw = w - st->pl - st->pr; if (iw < 20) iw = 20;
    int end_y = iy;
    if (nd->tag == T_HR) {
        if (dx >= 0) br_draws[dx].h = st->height > 0 ? st->height : 2;
        end_y = iy + (st->height > 0 ? st->height : 2);
    } else if (nd->tag == T_BODY && !nd->first) {
        end_y = iy;
    } else {
        struct BrFlow f; br_flow_init(&f, ix, iy, iw, st->align, st->pre);
        if (marker_ord >= 0 && nd->tag == T_LI) {
            char mb[24]; int mn = 0;
            if (marker_ord == 0) { mb[0] = '-'; mn = 1; } /* ASCII bullet (font lacks U+2022 glyph) */
            else { int v = marker_ord; char t[16]; int tn = 0; while (v > 0) { t[tn++] = (char)('0' + v % 10); v /= 10; } while (tn > 0) mb[mn++] = t[--tn]; mb[mn++] = '.'; }
            u32 to = 0; int tl = 0;
            for (int i = 0; i < mn; i++) { if (br_text_n < BR_TEXT_MAX - 1) br_text[br_text_n++] = mb[i]; }
            to = br_text_n - (u32)mn; tl = mn;
            int mx = ix - 18; if (mx < 2) mx = 2;
            br_add_text(mx, iy + (st->line_h > 16 ? (st->line_h - 16) / 2 : 0), to, tl, st->color, st->bold, 0, 0, 0, 1);
        }
        br_flow_children(nid, &f);
        br_flow_flush(&f);
        end_y = f.y;
    }
    int content_bottom = end_y + st->pb;
    int h = content_bottom - y;
    if (h < 0) h = 0;
    if (st->height > 0 && h < st->height) h = st->height;
    if (dx >= 0) br_draws[dx].h = h;
    return y + h + st->mb;
}
static void br_layout_all(int content_w) {
    br_draw_n = 0; br_hit_n = 0; br_run_n = 0; br_scroll = 0;
    if (content_w < 120) content_w = 120;
    br_layout_cw = content_w;
    int body = br_find_body(0);
    if (!body) body = 0;
    if (body == 0) {
        /* layout root children via synthetic flow */
        struct BrFlow f; br_flow_init(&f, 0, 0, content_w, 0, 0);
        for (int c = br_nodes[0].first; c; c = br_nodes[c].next) br_flow_node(c, &f, 0, 0, 0);
        br_flow_flush(&f);
        br_doc_h = f.y;
    } else {
        br_doc_h = br_layout_block(body, 0, 0, content_w, -1);
    }
    if (br_doc_h < 100) br_doc_h = 100;
}

/* ---------- network load & download ---------- */
static int br_is_file_url(const char *u) {
    int last_slash = -1, last_dot = -1;
    for (int i = 0; u[i]; i++) {
        if (u[i] == '?' || u[i] == '#') break;
        if (u[i] == '/') { last_slash = i; last_dot = -1; }
        else if (u[i] == '.') last_dot = i;
    }
    if (last_dot <= last_slash) return 0;
    const char *e = u + last_dot + 1;
    if (br_name_is(e, strlen_k(e), "htm") || br_name_is(e, strlen_k(e), "html") || br_name_is(e, strlen_k(e), "php") ||
        br_name_is(e, strlen_k(e), "asp") || br_name_is(e, strlen_k(e), "aspx") || br_name_is(e, strlen_k(e), "jsp")) return 0;
    return strlen_k(e) >= 1 && strlen_k(e) <= 5;
}
static void br_file_name(const char *url, char *out, int outsz) {
    int s = 0, e = 0;
    for (int i = 0; url[i] && url[i] != '?' && url[i] != '#'; i++) {
        if (url[i] == '/') { s = i + 1; e = s; }
        else e = i + 1;
    }
    char raw[64]; int n = 0;
    for (int i = s; i < e && n < 48; i++) {
        char c = url[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-') raw[n++] = c;
    }
    raw[n] = 0;
    if (!n) { str_copy(out, "download.bin", outsz); return; }
    char name[16]; int k = 0, dot = -1;
    for (int i = 0; i < n; i++) if (raw[i] == '.') dot = i;
    int base_n = dot > 0 ? dot : n;
    int ext_n = dot > 0 ? n - dot - 1 : 0;
    if (base_n > 8) base_n = 8;
    for (int i = 0; i < base_n && k < 10; i++) name[k++] = raw[i];
    if (ext_n > 0) { if (ext_n > 3) ext_n = 3; name[k++] = '.'; for (int i = 0; i < ext_n && k < 14; i++) name[k++] = raw[dot + 1 + i]; }
    name[k] = 0;
    str_copy(out, name, outsz);
}
static int br_save_file(const char *name, const char *data, int len) {
    if (len < 0) len = 0;
    if (len > RAMFS_SIZE - 2) len = RAMFS_SIZE - 2;
    int fi = ramfs_child(0, name);
    if (fi < 0) fi = ramfs_create_child(0, name, cur_uid);
    if (fi < 0 || ramfs[fi].is_dir) return -1;
    for (int i = 0; i < len; i++) ramfs[fi].data[i] = data[i];
    ramfs[fi].size = len; ramfs[fi].data[len] = 0;
    store_sync();
    return fi;
}
static void br_saved_msg(const char *name, int len) {
    char tb[128]; int k = 0;
    const char *a = "已保存到桌面: "; while (*a) tb[k++] = *a++;
    for (int i = 0; name[i] && k < 100; i++) tb[k++] = name[i];
    a = " ("; while (*a && k < 116) tb[k++] = *a++;
    char num[16]; int nn = 0, v = len; if (!v) num[nn++] = '0';
    while (v > 0) { num[nn++] = (char)('0' + v % 10); v /= 10; }
    while (nn > 0 && k < 120) tb[k++] = num[--nn];
    a = " 字节)"; while (*a && k < 126) tb[k++] = *a++;
    tb[k] = 0; str_copy(br_msg, tb, sizeof(br_msg));
}
static void br_download_current(void) {
    if (!br_loaded || br_raw_len <= 0) { str_copy(br_msg, "没有可下载的页面", sizeof(br_msg)); return; }
    int fi = br_save_file("download.htm", br_raw, br_raw_len);
    if (fi < 0) str_copy(br_msg, "保存失败：文件系统空间不足", sizeof(br_msg));
    else br_saved_msg("download.htm", br_raw_len);
}
static void br_download_url(const char *url) {
    int len = 0; char err[80]; err[0] = 0;
    int code = net_http_get(url, net_web_buf, (int)sizeof(net_web_buf), &len, err, (int)sizeof(err));
    br_status = code;
    if (code < 200 || code >= 400 || len <= 0) { str_copy(br_msg, err[0] ? err : "下载失败", sizeof(br_msg)); return; }
    if (len > (int)sizeof(net_web_buf) - 1) len = (int)sizeof(net_web_buf) - 1;
    net_web_buf[len] = 0;
    char name[20]; br_file_name(url, name, sizeof(name));
    int fi = br_save_file(name, net_web_buf, len);
    if (fi < 0) str_copy(br_msg, "保存失败：文件空间不足", sizeof(br_msg));
    else br_saved_msg(name, len);
}
static void br_load(const char *url) {
    br_msg[0] = 0; br_loaded = 1;
    br_doc_reset();
    char err[80]; err[0] = 0;
    int len = 0;
    int code = net_http_get(url, net_web_buf, (int)sizeof(net_web_buf), &len, err, (int)sizeof(err));
    br_status = code;
    if (code >= 200 && code < 400 && len > 0) {
        if (len > (int)sizeof(net_web_buf) - 1) len = (int)sizeof(net_web_buf) - 1;
        net_web_buf[len] = 0;
        br_raw_len = len > BR_RAW_MAX - 1 ? BR_RAW_MAX - 1 : len;
        for (int i = 0; i < br_raw_len; i++) br_raw[i] = net_web_buf[i];
        br_raw[br_raw_len] = 0;
        br_parse_html(br_raw_len);
        /* fetch linked stylesheets (up to BR_CSS_LINKS) */
        if (br_link_css_n > 0) {
            char saved_msg[128]; str_copy(saved_msg, br_msg, sizeof(saved_msg));
            for (int i = 0; i < br_link_css_n; i++) {
                char e2[64]; e2[0] = 0; int l2 = 0;
                int c2 = net_http_get(br_link_css[i], net_web_buf, (int)sizeof(net_web_buf), &l2, e2, (int)sizeof(e2));
                if (c2 >= 200 && c2 < 400 && l2 > 0) {
                    if (l2 > 180000) l2 = 180000;
                    net_web_buf[l2] = 0;
                    br_parse_css(net_web_buf, l2);
                }
            }
            str_copy(br_msg, saved_msg, sizeof(br_msg));
        }
        BrStyle root; k_memset(&root, 0, sizeof(root));
        root.color = 0x1F2937; root.font_px = 16; root.line_h = 19;
        br_compute_styles(0, &root);
        br_body_has_bg = 0; br_body_bg = 0xFFFFFF;
        int bid = br_find_body(0);
        if (bid > 0 && br_nodes[bid].cst.has_bg) { br_body_has_bg = 1; br_body_bg = br_nodes[bid].cst.bg; }
        br_layout_cw = 0; br_doc_h = 0; br_scroll = 0;
        char tb[128]; int k = 0;
        const char *m = "HTTP "; while (*m) tb[k++] = *m++;
        if (code >= 1000) tb[k++] = (char)('0' + code / 1000 % 10);
        if (code >= 100) tb[k++] = (char)('0' + code / 100 % 10);
        if (code >= 10) tb[k++] = (char)('0' + code / 10 % 10);
        tb[k++] = (char)('0' + code % 10);
        m = " OK  "; while (*m && k < 90) tb[k++] = *m++;
        int v = len; char num[16]; int nn = 0;
        if (v == 0) num[nn++] = '0';
        while (v > 0) { num[nn++] = (char)('0' + v % 10); v /= 10; }
        while (nn > 0 && k < 105) tb[k++] = num[--nn];
        m = " bytes"; while (*m && k < 125) tb[k++] = *m++;
        tb[k] = 0; str_copy(br_msg, tb, sizeof(br_msg));
    } else {
        str_copy(br_msg, err[0] ? err : "加载失败", sizeof(br_msg));
        if (code > 0) {
            char tb[40]; int k = 0;
            tb[k++] = 'H'; tb[k++] = 'T'; tb[k++] = 'T'; tb[k++] = 'P'; tb[k++] = ' ';
            if (code >= 100) tb[k++] = (char)('0' + code / 100 % 10);
            if (code >= 10) tb[k++] = (char)('0' + code / 10 % 10);
            tb[k++] = (char)('0' + code % 10); tb[k++] = ' '; tb[k] = 0;
            char full[100]; int j = 0;
            for (int x = 0; tb[x] && j < 90; x++) full[j++] = tb[x];
            for (int x = 0; br_msg[x] && j < 94; x++) full[j++] = br_msg[x];
            full[j] = 0; str_copy(br_msg, full, sizeof(br_msg));
        }
    }
}

/* ---------- rendering ---------- */
static void br_blend_scaled_px(int px, int py, int a, int sc, u32 fg) {
    for (int dy = 0; dy < sc; dy++)
        for (int dx = 0; dx < sc; dx++) {
            u32 bg = fb_getpx(px + dx, py + dy);
            fb_pixel(px + dx, py + dy, mixc(bg, fg, a * 17));
        }
}
static void br_draw_cp_scaled(int x, int y, int cp, int sc, u32 fg) {
    if (cp >= 32 && cp <= 126) {
        const u8 *g = font8x16_aa[cp - 32];
        for (int r = 0; r < 16; r++) {
            for (int c = 0; c < 8; c++) {
                u8 v = g[r * 4 + c / 2];
                int a = (c & 1) ? (v & 15) : (v >> 4);
                if (a > 1) br_blend_scaled_px(x + c * sc, y + r * sc, a, sc, fg);
            }
        }
    } else {
        int idx = zh_lookup((unsigned short)cp);
        if (idx < 0) { br_draw_cp_scaled(x + 8 * (sc - 1), y, '?', sc, fg); return; }
        const unsigned char *g = &zh_aa[idx * 128];
        for (int r = 0; r < 16; r++)
            for (int c = 0; c < 16; c++) {
                u8 v = g[r * 8 + c / 2];
                int a = (c & 1) ? (v & 15) : (v >> 4);
                if (a > 1) br_blend_scaled_px(x + c * sc, y + r * sc, a, sc, fg);
            }
    }
}
static void br_draw_text_scaled(int x, int y, const char *buf, u32 color, int bold, int sc) {
    const char *s = buf;
    int cx = x;
    while (*s) {
        int cp = g_u8_next(&s);
        if (bold) br_draw_cp_scaled(cx + 1, y, cp, sc, color);
        br_draw_cp_scaled(cx, y, cp, sc, color);
        cx += g_uwidth(cp) * sc;
    }
}
static void br_draw_text_slice(int x, int y, u32 off, int len, u32 color, int bold, int underline, int scale, int clip_y0, int clip_y1) {
    if (len <= 0) return;
    int sc = scale > 1 ? scale : 1;
    int th = 16 * sc;
    if (y + th < clip_y0 || y >= clip_y1) return;
    char buf[768];
    int n = len; if (n > 700) n = 700;
    for (int i = 0; i < n; i++) buf[i] = br_text[off + i];
    buf[n] = 0;
    if (sc > 1) br_draw_text_scaled(x, y, buf, color, bold, sc);
    else {
        if (bold) g_text(x + 1, y, buf, color);
        g_text(x, y, buf, color);
    }
    if (underline) g_line(x, y + th, x + g_len(buf) * sc, y + th, color, 1);
}
static void br_render(int cx, int cy, int cw, int ch) {
    g_round(cx, cy, cw, ch, 8, 0xFFFFFF);
    g_fill(cx + 2, cy + 2, cw - 4, ch - 4, 0xFFFFFF);
    if (br_body_has_bg) g_fill(cx + 4, cy + 4, cw - 8, ch - 8, br_body_bg);
    int content_w = cw - 24;
    if (content_w < 120) content_w = 120;
    if (br_layout_cw != content_w) br_layout_all(content_w);
    int maxscroll = br_doc_h - (ch - 16);
    if (maxscroll < 0) maxscroll = 0;
    if (br_scroll > maxscroll) br_scroll = maxscroll;
    if (br_scroll < 0) br_scroll = 0;
    int ox = cx + 8, oy = cy + 6 - br_scroll;
    int clip0 = cy + 4, clip1 = cy + ch - 4;
    for (int i = 0; i < br_draw_n; i++) {
        struct BrDraw *d = &br_draws[i];
        int sx = ox + d->x, sy = oy + d->y;
        if (d->type == BRD_RECT) {
            if (d->h <= 0 || d->w <= 0) continue;
            int y0 = sy, y1 = sy + d->h;
            if (y1 < clip0 || y0 > clip1) continue;
            int bg = d->has_bg ? (int)d->bg : -1;
            int bw = d->bw;
            int full = (y0 >= clip0 && y1 <= clip1);
            if (full && bw > 0 && d->bsides == 15) {
                g_round(sx, sy, d->w, d->h, d->radius, d->bcolor);
                int inner_w = d->w - 2 * bw, inner_h = d->h - 2 * bw;
                if (inner_w > 0 && inner_h > 0) g_round(sx + bw, sy + bw, inner_w, inner_h, d->radius > bw ? d->radius - bw : 0, bg >= 0 ? (u32)bg : 0xFFFFFF);
            } else {
                int cy0 = y0 < clip0 ? clip0 : y0;
                int cy1 = y1 > clip1 ? clip1 : y1;
                if (bg >= 0) g_fill(sx, cy0, d->w, cy1 - cy0, (u32)bg);
                else if (bw > 0 && d->bsides == 15) g_fill(sx, cy0, d->w, cy1 - cy0, 0xFFFFFF);
                if (bw > 0 && d->bsides) {
                    u32 bc = d->bcolor;
                    if (d->bsides & 1) { int a = sy, b = sy + bw; if (b > clip0 && a < clip1) { if (a < clip0) a = clip0; if (b > clip1) b = clip1; if (b > a) g_fill(sx, a, d->w, b - a, bc); } }
                    if (d->bsides & 4) { int a = sy + d->h - bw, b = sy + d->h; if (b > clip0 && a < clip1) { if (a < clip0) a = clip0; if (b > clip1) b = clip1; if (b > a) g_fill(sx, a, d->w, b - a, bc); } }
                    if (d->bsides & 2) { g_fill(sx + d->w - bw, cy0, bw, cy1 - cy0, bc); }
                    if (d->bsides & 8) { g_fill(sx, cy0, bw, cy1 - cy0, bc); }
                }
            }
        } else if (d->type == BRD_TEXT) {
            if (sy + 16 * (d->scale > 1 ? d->scale : 1) < clip0 || sy > clip1) continue;
            br_draw_text_slice(sx, sy, d->toff, (int)d->tlen, d->color, (d->flags & 1) != 0, (d->flags & 2) != 0, d->scale > 1 ? (int)d->scale : 1, clip0, clip1);
        } else if (d->type == BRD_LINE) {
            if (sy < clip0 || sy > clip1) continue;
            int x1 = sx + d->w; if (x1 > cx + cw - 4) x1 = cx + cw - 4;
            if (x1 > sx) g_line(sx, sy, x1, sy, d->color, 1);
        }
    }
    /* scrollbar */
    if (br_doc_h > ch - 16) {
        int bx = cx + cw - 10, by = cy + 4, bh = ch - 12;
        g_round(bx, by, 6, bh, 3, 0xE2E8F0);
        int thumb = bh * (ch - 16) / br_doc_h; if (thumb < 24) thumb = 24; if (thumb > bh) thumb = bh;
        int ty = by + (bh - thumb) * br_scroll / (maxscroll > 0 ? maxscroll : 1);
        g_round(bx, ty, 6, thumb, 3, 0x94A3B8);
    }
}

static void app_browser(void) {
    int done = 0;
    if (!wm_active) { win_x = 36; win_y = 18; win_w = 1000; win_h = 660; }
    int tp = proc_app_start("browser", "浏览器 (HTML/CSS)", 72);
    br_edit = 0;
    while (!done) {
        const Pal *p = pal();
        int wx = win_x, wy = win_y, ww = win_w, wh = win_h, bx, by;
        char title[64];
        app_title_cat(title, 64, "浏览器 - ", br_loaded ? "WCT Web" : "就绪");
        mouse_hide();
        ui_window(wx, wy, ww, wh, title, &bx, &by);
        int aw = ww - 56, ah = wh - 62 - 32;
        int tx = bx + 10, ty = by + 10;
        g_round(tx, ty, aw - 20, 34, 8, p->panel);
        int ux = tx + 68, uw = aw - 68 - 224; if (uw < 120) uw = 120;
        g_round(ux, ty + 4, uw, 26, 6, p->w1);
        char ub[200]; int ul = 0;
        for (int i = 0; br_url[i] && ul < 190; i++) ub[ul++] = br_url[i];
        if (br_edit && (wm_tick_sec & 1)) ub[ul++] = '_';
        ub[ul] = 0;
        g_text(ux + 8, ty + 9, ub, 0xFFFFFF);
        int gx = ux + uw + 8;
        g_round(gx, ty + 5, 62, 24, 6, p->accent);
        g_text(gx + 8, ty + 9, "前往", 0xFFFFFF);
        g_round(gx + 68, ty + 5, 62, 24, 6, p->w2);
        g_text(gx + 76, ty + 9, "刷新", p->text);
        g_round(gx + 136, ty + 5, 78, 24, 6, 0x16A34A);
        g_text(gx + 152, ty + 9, "下载", 0xFFFFFF);
        int cx = bx + 12, cy = by + 52, cw = aw - 24, ch = ah - 52;
        if (br_loaded && br_status >= 200 && br_status < 400) br_render(cx, cy, cw, ch);
        else {
            g_round(cx, cy, cw, ch, 8, 0xFFFFFF);
            g_text(cx + 18, cy + 18, br_msg, 0x475569);
        }
        if (br_loaded && br_msg[0]) {
            int tw = g_len(br_msg);
            if (tw > cw - 60) tw = cw - 60;
            int tyto = cy + ch - 34;
            g_round(cx + 18, tyto, tw + 24, 26, 8, 0x0F172A);
            if (br_status >= 200 && br_status < 400) g_round(cx + 18, tyto, 4, 26, 2, 0x22C55E);
            else g_round(cx + 18, tyto, 4, 26, 2, 0xEF4444);
            g_text(cx + 30, tyto + 6, br_msg, 0xFFFFFF);
        }
        char hint[180]; int k = 0;
        const char *m = "标准 HTML/CSS 渲染 | 点击链接/按钮 | 上下键滚动 | Enter 打开网址 | Esc 关闭"; while (*m && k < 160) hint[k++] = *m++;
        hint[k] = 0;
        if (br_edit) { str_copy(hint, "地址栏编辑中（Enter 加载，Esc 取消）", sizeof(hint)); }
        ui_hint(bx, wy + wh - 28, hint);
        mouse_show();
        int ev = ui_get_event();
        if (ev == EV_DRAG || ev == EV_RESIZE) continue;
        if (ev == EV_CLICK) {
            int mx = ui_click_x, my = ui_click_y, btn = ms_click_btn;
            if (ui_close_hit(mx, my)) { done = 1; continue; }
            if (!(btn & 1)) continue;
            if (mx >= ux && mx < ux + uw && my >= ty + 4 && my < ty + 30) { br_edit = 1; continue; }
            if (mx >= gx && mx < gx + 62 && my >= ty + 5 && my < ty + 29) { br_edit = 0; br_load(br_url); continue; }
            if (mx >= gx + 68 && mx < gx + 130 && my >= ty + 5 && my < ty + 29) { br_edit = 0; br_load(br_url); continue; }
            if (mx >= gx + 136 && mx < gx + 214 && my >= ty + 5 && my < ty + 29) { br_download_current(); continue; }
            int clicked = 0;
            if (br_loaded) {
                int docx = mx - (cx + 8), docy = my - cy + br_scroll - 6;
                for (int h = 0; h < br_hit_n; h++) {
                    struct BrHit *ht = &br_hits[h];
                    if (docx >= ht->x && docx < ht->x + ht->w && docy >= ht->y && docy < ht->y + ht->h) {
                        clicked = 1;
                        char target[192]; int tl = 0;
                        for (int q = 0; q < ht->href_len && q < 190 && br_href[ht->href_off + q]; q++) target[tl++] = br_href[ht->href_off + q];
                        target[tl] = 0;
                        if (ht->download || br_is_file_url(target)) br_download_url(target);
                        else { str_copy(br_url, target, sizeof(br_url)); br_edit = 0; br_load(br_url); }
                        break;
                    }
                }
            }
            if (clicked) continue;
            if (mx >= cx && mx < cx + cw && my >= cy && my < cy + ch) {
                int page = ch - 30; if (page < 80) page = 80;
                if (my < cy + 40) br_scroll -= page;
                else if (my > cy + ch - 40) br_scroll += page;
                if (br_scroll < 0) br_scroll = 0;
            }
            continue;
        }
        if (br_edit) {
            if (ev == 27) { br_edit = 0; continue; }
            if (ev == '\b') { int l = strlen_k(br_url); g_utf8_back(br_url, &l); continue; }
            if (ev == '\n' || ev == '\r') { br_edit = 0; br_load(br_url); continue; }
            if (ev >= 32 && ev < 256 && ev != 127) {
                int l = strlen_k(br_url);
                if (l < (int)sizeof(br_url) - 2) { br_url[l] = (char)ev; br_url[l + 1] = 0; }
            }
            continue;
        }
        if (ev == 27) { done = 1; continue; }
        if (ev == K_UP) { br_scroll -= 48; if (br_scroll < 0) br_scroll = 0; continue; }
        if (ev == K_DOWN) { br_scroll += 48; continue; }
        if (ev == K_HOME) { br_scroll = 0; continue; }
        if (ev == K_END) { br_scroll = br_doc_h; continue; }
        if (ev == 'r' || ev == 'R') { br_load(br_url); continue; }
        if (ev == 'l' || ev == 'L') { br_edit = 1; br_url[0] = 0; continue; }
        if (ev == '\n' || ev == '\r') { br_load(br_url); continue; }
    }
    proc_app_end(tp);
    ui_close_reset();
    ui_drag_reset();
}

#endif