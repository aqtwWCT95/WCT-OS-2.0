/* WCT-OS 2.0 FAT32 filesystem driver.
 * Reads/writes the real FAT32 ESP on the boot medium through disk.h.
 * User files live in the FAT32 directory /WCTUSER (visible from any PC);
 * ramfs stays as the in-memory working cache used by shell/GUI apps and is
 * synchronised back to FAT32 whenever it changes. */
#ifndef WCT_FAT32_H
#define WCT_FAT32_H

#include "disk.h"
#include "ramfs.h"

typedef struct {
    int ok;
    DkDev dev;
    u64 part_lba, fat_lba, data_lba;
    u32 bps, spc, reserved, nfats, fat_sz, root_clus, total_clus;
} Fat32Vol;
static Fat32Vol f32;
static u8 f32_iobuf[65536] __attribute__((aligned(16)));  /* up to 64 KiB clusters (spc=128) */
static u8 f32_fat_sec[512] __attribute__((aligned(16)));
static u64 f32_fat_sec_lba = (u64)-1;
static u32 f32_alloc_hint = 2;
static u32 f32_short_seq;

#define F32_EOC 0x0FFFFFFFu
#define F32_MAXENT 64

typedef struct {
    char name[64];
    u32 clus, size;
    u8 attr;
    u64 slot_lba;
    u16 slot_off;
} F32Ent;

static inline u32 f32_cbytes(void) { return f32.spc * 512u; }
static int f32_rdsec(u64 lba, void *buf) { return dk_read(f32.dev, lba, 1, buf); }
static int f32_wrsec(u64 lba, const void *buf) { return dk_write(f32.dev, lba, 1, buf); }
static u64 f32_clus_lba(u32 c) { return f32.data_lba + (u64)(c - 2) * f32.spc; }
static int f32_rdclus(u32 c, void *buf) {
    if (c < 2 || c >= f32.total_clus + 2) return 0;
    return dk_read(f32.dev, f32_clus_lba(c), f32.spc, buf);
}
static int f32_wrclus(u32 c, const void *buf) {
    if (c < 2 || c >= f32.total_clus + 2) return 0;
    return dk_write(f32.dev, f32_clus_lba(c), f32.spc, (void *)buf);
}
static int f32_zero_clus(u32 c) {
    u32 cb = f32_cbytes();
    if (cb > sizeof(f32_iobuf)) return 0;
    for (u32 i = 0; i < cb; i++) f32_iobuf[i] = 0;
    return f32_wrclus(c, f32_iobuf);
}
static u32 f32_next(u32 c) {
    if (c < 2 || c >= f32.total_clus + 2) return 0;
    u64 lba = f32.fat_lba + (u64)c * 4 / 512;
    u32 off = (c * 4) % 512;
    if (f32_fat_sec_lba != lba) {
        if (!f32_rdsec(lba, f32_fat_sec)) return 0;
        f32_fat_sec_lba = lba;
    }
    u32 v = *(u32 *)(f32_fat_sec + off) & 0x0FFFFFFFu;
    if (v >= 0x0FFFFFF8u || v < 2 || v >= f32.total_clus + 2) return 0;
    return v;
}
static int f32_set_entry(u32 c, u32 val) {
    if (c < 2 || c >= f32.total_clus + 2) return 0;
    u64 lba0 = f32.fat_lba + (u64)c * 4 / 512;
    u32 off = (c * 4) % 512;
    u8 b[512];
    f32_fat_sec_lba = (u64)-1;
    for (u32 f = 0; f < f32.nfats; f++) {
        u64 lba = lba0 + (u64)f * f32.fat_sz;
        if (!f32_rdsec(lba, b)) return 0;
        u32 old = *(u32 *)(b + off);
        *(u32 *)(b + off) = (old & 0xF0000000u) | (val & 0x0FFFFFFFu);
        if (!f32_wrsec(lba, b)) return 0;
    }
    return 1;
}
static void f32_free_chain(u32 c) {
    int guard = 0;
    while (c >= 2 && c < f32.total_clus + 2 && guard++ < 65536) {
        u32 nx = f32_next(c);
        f32_set_entry(c, 0);
        c = nx;
    }
}
static u32 f32_alloc_clus(void) {
    for (u32 c = f32_alloc_hint; c < f32.total_clus + 2; c++) {
        u64 lba = f32.fat_lba + (u64)c * 4 / 512;
        u32 off = (c * 4) % 512;
        if (f32_fat_sec_lba != lba) {
            if (!f32_rdsec(lba, f32_fat_sec)) return 0;
            f32_fat_sec_lba = lba;
        }
        u32 v = *(u32 *)(f32_fat_sec + off) & 0x0FFFFFFFu;
        if (v == 0) {
            if (!f32_set_entry(c, F32_EOC)) return 0;
            f32_alloc_hint = c + 1;
            return c;
        }
    }
    return 0;
}
static u32 f32_write_data(const char *data, u32 len) {
    if (len == 0) return 0;
    u32 first = 0, prev = 0, pos = 0;
    while (pos < len) {
        u32 c = f32_alloc_clus();
        if (!c) { if (first) f32_free_chain(first); return 0; }
        if (!first) first = c; else f32_set_entry(prev, c);
        u32 cb = f32_cbytes();
        u32 n = len - pos; if (n > cb) n = cb;
        for (u32 i = 0; i < cb; i++) f32_iobuf[i] = 0;
        for (u32 i = 0; i < n; i++) f32_iobuf[i] = (u8)data[pos + i];
        if (!f32_wrclus(c, f32_iobuf)) { f32_free_chain(first); return 0; }
        pos += n; prev = c;
    }
    return first;
}
static u32 f32_read_data(u32 c, u32 size, u8 *out, u32 cap) {
    u32 pos = 0;
    int guard = 0;
    while (c >= 2 && c < f32.total_clus + 2 && pos < size && pos < cap && guard++ < 4096) {
        if (!f32_rdclus(c, f32_iobuf)) break;
        u32 cb = f32_cbytes();
        u32 n = size - pos; if (n > cb) n = cb; if (n > cap - pos) n = cap - pos;
        for (u32 i = 0; i < n; i++) out[pos + i] = f32_iobuf[i];
        pos += n;
        if (pos >= size) break;
        c = f32_next(c);
    }
    return pos;
}

/* ---- UTF-8 <-> UTF-16LE (BMP) helpers ---- */
static int f32_u8_to_u16(const char *s, u16 *out, int cap) {
    int n = 0; const u8 *p = (const u8 *)s;
    while (*p && n < cap) {
        u32 cp = *p++;
        if (cp >= 0xF0) { if (!*p) break; cp = ((cp & 7) << 18) | ((*p++ & 3) << 12); if (!*p) break; cp |= ((*p++ & 3) << 6); if (!*p) break; cp |= (*p++ & 3); if (cp > 0xFFFF) cp = '?'; }
        else if (cp >= 0xE0) { cp = (cp & 15) << 12; if (!*p) break; cp |= (*p++ & 63) << 6; if (!*p) break; cp |= *p++ & 63; }
        else if (cp >= 0xC0) { cp = (cp & 31) << 6; if (!*p) break; cp |= *p++ & 63; }
        out[n++] = (u16)cp;
    }
    return n;
}
static void f32_u16_to_u8(const u16 *u, int un, char *out, int cap) {
    int j = 0;
    for (int i = 0; i < un && j < cap - 1; i++) {
        u32 cp = u[i];
        if (cp == 0 || cp == 0xFFFF) break;
        if (cp < 0x80) out[j++] = (char)cp;
        else if (cp < 0x800) {
            if (j + 1 >= cap - 1) break;
            out[j++] = (char)(0xC0 | (cp >> 6));
            out[j++] = (char)(0x80 | (cp & 63));
        } else {
            if (j + 2 >= cap - 1) break;
            out[j++] = (char)(0xE0 | (cp >> 12));
            out[j++] = (char)(0x80 | ((cp >> 6) & 63));
            out[j++] = (char)(0x80 | (cp & 63));
        }
    }
    out[j] = 0;
}
static int f32_streqi(const char *a, const char *b) {
    int i = 0;
    for (;; i++) {
        char x = a[i], y = b[i];
        if (x >= 'a' && x <= 'z') x = (char)(x - 32);
        if (y >= 'a' && y <= 'z') y = (char)(y - 32);
        if (x != y) return 0;
        if (!x) return 1;
    }
}
static int f32_strcasecmp(const char *a, const char *b) {
    int i = 0;
    for (;; i++) {
        char x = a[i], y = b[i];
        if (x >= 'a' && x <= 'z') x = (char)(x - 32);
        if (y >= 'a' && y <= 'z') y = (char)(y - 32);
        if (x != y) return (u8)x - (u8)y;
        if (!x) return 0;
    }
}
static void f32_name_copy(char *dst, int cap, const char *src) {
    int i = 0;
    while (src[i] && i < cap - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

/* ---- directory listing (LFN aware) ---- */
static int f32_list_dir(u32 dir_clus, F32Ent *out, int max) {
    int n = 0;
    u16 lfn[260];
    int lfn_max = 0;
    u32 c = dir_clus;
    int guard = 0;
    while (c >= 2 && c < f32.total_clus + 2 && guard++ < 4096) {
        if (!f32_rdclus(c, f32_iobuf)) break;
        u32 slots = f32_cbytes() / 32;
        for (u32 s = 0; s < slots; s++) {
            u8 *e = f32_iobuf + s * 32;
            if (e[0] == 0x00) { c = 0; break; }
            if (e[0] == 0xE5) { lfn_max = 0; continue; }
            if (e[11] == 0x0F) {
                int ord = e[0] & 0x1F;
                if (e[0] & 0x40) { for (int k = 0; k < 260; k++) lfn[k] = 0; lfn_max = ord; }
                if (ord >= 1 && ord <= 20 && lfn_max >= ord) {
                    int base = (ord - 1) * 13;
                    static const u8 lf_off[13] = {1,3,5,7,9,14,16,18,20,22,24,26,28};
                    for (int k = 0; k < 13; k++) lfn[base + k] = (u16)(e[lf_off[k]] | (e[lf_off[k] + 1] << 8));
                }
                continue;
            }
            int is_vol = (e[11] & 0x08) != 0;
            int is_dir = (e[11] & 0x10) != 0;
            char nm[64];
            if (!is_vol) {
                if (lfn_max > 0) {
                    f32_u16_to_u8(lfn, lfn_max * 13, nm, (int)sizeof(nm));
                } else {
                    int j = 0;
                    for (int k = 0; k < 8 && e[k] != ' '; k++) {
                        char ch = (char)e[k];
                        if (e[12] & 0x08) { if (ch >= 'A' && ch <= 'Z') ch = (char)(ch + 32); }
                        if (j < 60) nm[j++] = ch;
                    }
                    int el = 0; while (el < 3 && e[8 + el] != ' ') el++;
                    if (el) {
                        nm[j++] = '.';
                        for (int k = 0; k < el; k++) {
                            char ch = (char)e[8 + k];
                            if (e[12] & 0x10) { if (ch >= 'A' && ch <= 'Z') ch = (char)(ch + 32); }
                            if (j < 62) nm[j++] = ch;
                        }
                    }
                    nm[j] = 0;
                }
            }
            lfn_max = 0;
            if (is_vol) continue;
            if (!nm[0]) continue;
            if (!strcmp_k(nm, ".") || !strcmp_k(nm, "..")) continue;
            if (n < max) {
                F32Ent *o = &out[n++];
                f32_name_copy(o->name, (int)sizeof(o->name), nm);
                u32 hi = *(u16 *)(e + 20), lo = *(u16 *)(e + 26);
                o->clus = (hi << 16) | lo;
                o->size = *(u32 *)(e + 28);
                o->attr = e[11];
                o->slot_lba = f32_clus_lba(c) + (s * 32) / 512;
                o->slot_off = (u16)((s * 32) % 512);
                o->attr = (u8)((o->attr & 0x10) ? 0x10 : 0x20);
            }
        }
        if (!c) break;
        c = f32_next(c);
    }
    return n;
}
static int f32_find_root_entry(const char *name, F32Ent *res) {
    F32Ent ents[F32_MAXENT];
    int n = f32_list_dir(f32.root_clus, ents, F32_MAXENT);
    for (int i = 0; i < n; i++) if (f32_streqi(ents[i].name, name)) { *res = ents[i]; return 1; }
    return 0;
}
static void f32_write_slot(const F32Ent *ent, const u8 e[32]) {
    u8 sec[512];
    if (!f32_rdsec(ent->slot_lba, sec)) return;
    memcpy(sec + ent->slot_off, e, 32);
    f32_wrsec(ent->slot_lba, sec);
}
static void f32_patch_cluster(const F32Ent *ent, u32 clus, u32 size) {
    u8 sec[512];
    if (!f32_rdsec(ent->slot_lba, sec)) return;
    u8 *e = sec + ent->slot_off;
    *(u16 *)(e + 20) = (u16)(clus >> 16);
    *(u16 *)(e + 26) = (u16)(clus & 0xFFFF);
    *(u32 *)(e + 28) = size;
    e[11] = (u8)((e[11] & ~0x08) | 0x10);
    f32_wrsec(ent->slot_lba, sec);
}
static int f32_dir_append(u32 dir_clus, const u8 ent[32]) {
    u32 c = dir_clus, last = dir_clus;
    int guard = 0;
    while (c >= 2 && c < f32.total_clus + 2 && guard++ < 4096) {
        last = c;
        u32 slots = f32_cbytes() / 32;
        for (u32 s = 0; s < slots; s++) {
            u64 lba = f32_clus_lba(c) + (s * 32) / 512;
            u32 off = (s * 32) % 512;
            u8 sec[512];
            if (!f32_rdsec(lba, sec)) return 0;
            if (sec[off] == 0x00 || sec[off] == 0xE5) {
                memcpy(sec + off, ent, 32);
                return f32_wrsec(lba, sec);
            }
        }
        c = f32_next(c);
    }
    u32 nc = f32_alloc_clus();
    if (!nc) return 0;
    f32_set_entry(last, nc);
    f32_zero_clus(nc);
    u8 sec[512];
    if (!f32_rdsec(f32_clus_lba(nc), sec)) return 0;
    memcpy(sec, ent, 32);
    return f32_wrsec(f32_clus_lba(nc), sec);
}

/* ---- short 8.3 names + LFN generation ---- */
static int f32_valid83(char c) {
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return 1;
    for (const char *p = "$%'-_@~`!(){}^#&"; *p; p++) if (*p == c) return 1;
    return 0;
}
static int f32_direct83(const char *name, u8 short11[11]) {
    if (!name || !name[0]) return 0;
    int dot = -1, len = 0;
    while (name[len]) {
        char c = name[len];
        if (c == '.') { if (dot >= 0) return 0; dot = len; }
        else if (!f32_valid83(c)) return 0;
        len++;
    }
    int bl = dot >= 0 ? dot : len;
    int el = dot >= 0 ? len - dot - 1 : 0;
    if (bl < 1 || bl > 8 || el > 3) return 0;
    for (int i = 0; i < 11; i++) short11[i] = ' ';
    for (int i = 0; i < bl; i++) short11[i] = (u8)name[i];
    if (el) { if (name[dot + 1] == '.') return 0; for (int i = 0; i < el; i++) short11[8 + i] = (u8)name[dot + 1 + i]; }
    return 1;
}
static u8 f32_lfn_csum(const u8 *s) {
    u8 sum = 0;
    for (int i = 0; i < 11; i++) sum = (u8)(((sum & 1) << 7) + (sum >> 1) + s[i]);
    return sum;
}
static int f32_short_for(const char *name, u8 short11[11]) {
    if (f32_direct83(name, short11)) return 1;
    for (int i = 0; i < 11; i++) short11[i] = ' ';
    u32 seq = ++f32_short_seq;
    const char *hex = "0123456789ABCDEF";
    char tmp[16]; int j = 0;
    tmp[j++] = 'W';
    tmp[j++] = hex[(seq >> 12) & 15]; tmp[j++] = hex[(seq >> 8) & 15];
    tmp[j++] = hex[(seq >> 4) & 15]; tmp[j++] = hex[seq & 15];
    tmp[j++] = '~'; tmp[j++] = '1';
    for (int i = 0; i < j && i < 8; i++) short11[i] = (u8)tmp[i];
    /* extension: copy up to 3 valid uppercase ASCII chars after last dot */
    int dot = -1, ln = 0; while (name[ln]) { if (name[ln] == '.') dot = ln; ln++; }
    if (dot >= 0) {
        int e = 0;
        for (int i = dot + 1; name[i] && e < 3; i++) {
            char ch = name[i];
            if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
            if (f32_valid83(ch)) short11[8 + e++] = (u8)ch;
        }
    }
    return 0;
}
static void f32_short_entry(const u8 s11[11], u8 attr, u32 clus, u32 size, u8 out[32]) {
    for (int i = 0; i < 32; i++) out[i] = 0;
    for (int i = 0; i < 11; i++) out[i] = s11[i];
    out[11] = attr;
    /* 2026-12-28 12:00:00 */
    const u16 date = (u16)(((2026 - 1980) << 9) | (12 << 5) | 28);
    const u16 time = (u16)((12 << 11) | (0 << 5) | 0);
    *(u16 *)(out + 14) = time; *(u16 *)(out + 16) = date; *(u16 *)(out + 18) = date;
    *(u16 *)(out + 20) = (u16)(clus >> 16); *(u16 *)(out + 22) = time; *(u16 *)(out + 24) = date;
    *(u16 *)(out + 26) = (u16)(clus & 0xFFFF); *(u32 *)(out + 28) = size;
}

typedef struct { u32 first, cur, slot; } FatDw;
static int f32_dw_emit(FatDw *d, const u8 e[32]) {
    u32 slots = f32_cbytes() / 32;
    if (d->slot >= slots) {
        u32 nc = f32_alloc_clus();
        if (!nc) return 0;
        if (!f32_set_entry(d->cur, nc)) return 0;
        if (!f32_zero_clus(nc)) return 0;   /* directory clusters must start empty (no stale LFN slots) */
        d->cur = nc; d->slot = 0;
    }
    u64 lba = f32_clus_lba(d->cur) + (d->slot * 32) / 512;
    u32 off = (d->slot * 32) % 512;
    u8 sec[512];
    if (!f32_rdsec(lba, sec)) return 0;
    memcpy(sec + off, e, 32);
    if (!f32_wrsec(lba, sec)) return 0;
    d->slot++;
    return 1;
}
static int f32_dw_begin(FatDw *d) {
    u32 c = f32_alloc_clus();
    if (!c) return 0;
    if (!f32_zero_clus(c)) return 0;
    d->first = d->cur = c; d->slot = 0;
    return 1;
}
static int f32_dw_named(FatDw *d, const char *name, u8 attr, u32 clus, u32 size) {
    u8 s11[11]; int direct = f32_short_for(name, s11);
    if (!direct) {
        u16 u[130];
        int ul = f32_u8_to_u16(name, u, 120);
        u[ul] = 0;
        int chunks = (ul + 1 + 12) / 13;
        if (chunks < 1) chunks = 1;
        u8 cs = f32_lfn_csum(s11);
        static const u8 loff[13] = {1,3,5,7,9,14,16,18,20,22,24,26,28};
        for (int ci = chunks - 1; ci >= 0; ci--) {
            u8 e[32]; for (int k = 0; k < 32; k++) e[k] = 0;
            e[0] = (u8)((ci + 1) | (ci == chunks - 1 ? 0x40 : 0));
            e[11] = 0x0F; e[13] = cs;
            for (int k = 0; k < 13; k++) {
                int idx = ci * 13 + k;
                u16 v = idx < ul ? u[idx] : (idx == ul ? 0 : 0xFFFF);
                e[loff[k]] = (u8)(v & 0xFF); e[loff[k] + 1] = (u8)(v >> 8);
            }
            if (!f32_dw_emit(d, e)) return 0;
        }
    }
    u8 se[32]; f32_short_entry(s11, attr, clus, size, se);
    return f32_dw_emit(d, se);
}
static int f32_dw_dot(FatDw *d, const char *dotname, u32 clus) {
    u8 s11[11]; for (int i = 0; i < 11; i++) s11[i] = ' ';
    for (int i = 0; dotname[i] && i < 11; i++) s11[i] = (u8)dotname[i];
    u8 e[32]; f32_short_entry(s11, 0x10, clus, 0, e);
    return f32_dw_emit(d, e);
}

/* ---- load FAT32 /WCTUSER into ramfs ---- */
static void f32_load_tree(u32 dir_clus, int parent_ri) {
    F32Ent ents[F32_MAXENT];
    int n = f32_list_dir(dir_clus, ents, F32_MAXENT);
    for (int i = 0; i < n; i++) {
        F32Ent *e = &ents[i];
        if (e->attr & 0x10) {
            if (e->clus < 2) continue;
            int ri = ramfs_new(parent_ri, e->name, 1, 1000);
            if (ri < 0) continue;
            f32_load_tree(e->clus, ri);
        } else {
            if (e->size > (u32)(RAMFS_SIZE - 1)) continue;
            int ri = ramfs_new(parent_ri, e->name, 0, 1000);
            if (ri < 0) continue;
            ramfs[ri].size = (int)e->size;
            ramfs[ri].data[0] = 0;
            if (e->size > 0) f32_read_data(e->clus, e->size, (u8 *)ramfs[ri].data, (u32)(RAMFS_SIZE - 1));
            ramfs[ri].data[ramfs[ri].size] = 0;
        }
    }
}

/* ---- write ramfs to FAT32 /WCTUSER ---- */
static void f32_free_tree(u32 dir_clus) {
    F32Ent ents[F32_MAXENT];
    int n = f32_list_dir(dir_clus, ents, F32_MAXENT);
    for (int i = 0; i < n; i++) {
        if (ents[i].clus < 2) continue;
        if (ents[i].attr & 0x10) f32_free_tree(ents[i].clus);
        else f32_free_chain(ents[i].clus);
    }
    f32_free_chain(dir_clus);
}
static int f32_build_dir(u32 parent_clus, int ram_idx, u32 *out_clus) {
    FatDw d;
    if (!f32_dw_begin(&d)) return 0;
    if (!f32_dw_dot(&d, ".", d.first)) return 0;
    if (!f32_dw_dot(&d, "..", parent_clus)) return 0;
    for (int i = 1; i < ramfs_n; i++) {
        if (ramfs[i].parent != ram_idx) continue;
        if (ramfs[i].is_dir) {
            u32 sub = 0;
            if (!f32_build_dir(d.first, i, &sub)) return 0;
            if (!f32_dw_named(&d, ramfs[i].name, 0x10, sub, 0)) return 0;
        } else {
            u32 sz = (u32)ramfs[i].size; if (sz > (u32)(RAMFS_SIZE - 1)) sz = RAMFS_SIZE - 1;
            u32 fc = f32_write_data(ramfs[i].data, sz);
            if (!f32_dw_named(&d, ramfs[i].name, 0x20, fc, sz)) return 0;
        }
    }
    *out_clus = d.first;
    return 1;
}
static int fat32_sync_user(void) {
    if (!f32.ok) return 0;
    F32Ent old;
    int have_old = f32_find_root_entry("WCTUSER", &old);
    if (have_old) {
        if (old.clus >= 2) {
            if (old.attr & 0x10) f32_free_tree(old.clus);
            else f32_free_chain(old.clus);
        }
    }
    f32_short_seq = 0;
    f32_alloc_hint = 2; f32_fat_sec_lba = (u64)-1;   /* reuse freed clusters first */
    u32 nroot = 0;
    if (!f32_build_dir(0, 0, &nroot)) {
        ser_s("FAT32: sync build failed\n"); return 0;
    }
    if (have_old) {
        f32_patch_cluster(&old, nroot, 0);
    } else {
        u8 s11[11]; for (int i = 0; i < 11; i++) s11[i] = ' ';
        const char *nm = "WCTUSER"; for (int i = 0; i < 7; i++) s11[i] = (u8)nm[i];
        u8 e[32]; f32_short_entry(s11, 0x10, nroot, 0, e);
        if (!f32_dir_append(f32.root_clus, e)) { ser_s("FAT32: append WCTUSER failed\n"); return 0; }
    }
    ser_s("FAT32: synced WCTUSER entries="); ser_h((u64)ramfs_n); ser_s(" rootclus="); ser_h(nroot); ser_s("\n");
    return 1;
}

/* ---- small root-level config file (WCTRES.CFG) read/written by Settings ---- */
static int fat32_write_res_pref(int idx) {
    if (!f32.ok) return 0;
    if (idx < 0) idx = 0;
    if (idx > 5) idx = 5;
    char txt[32];
    const char *p = "set wct_default=";
    int n = 0;
    while (p[n] && n < 30) { txt[n] = p[n]; n++; }
    txt[n++] = (char)('0' + idx);
    txt[n++] = '\n';
    f32_short_seq = 0; f32_fat_sec_lba = (u64)-1;
    F32Ent e;
    int have = f32_find_root_entry("WCTRES.CFG", &e);
    if (have && e.clus >= 2) f32_free_chain(e.clus);
    u32 clus = f32_write_data(txt, (u32)n);
    if (!clus) return 0;
    if (have) {
        u8 sec[512];
        if (!f32_rdsec(e.slot_lba, sec)) return 0;
        u8 *d = sec + e.slot_off;
        d[11] = 0x20;
        *(u16 *)(d + 20) = (u16)(clus >> 16);
        *(u16 *)(d + 26) = (u16)(clus & 0xFFFF);
        *(u32 *)(d + 28) = (u32)n;
        if (!f32_wrsec(e.slot_lba, sec)) return 0;
    } else {
        u8 s11[11];
        for (int i = 0; i < 11; i++) s11[i] = ' ';
        const char *a = "WCTRES", *b = "CFG";
        for (int i = 0; a[i] && i < 8; i++) s11[i] = (u8)a[i];
        for (int i = 0; b[i] && i < 3; i++) s11[8 + i] = (u8)b[i];
        u8 ent[32];
        f32_short_entry(s11, 0x20, clus, (u32)n, ent);
        if (!f32_dir_append(f32.root_clus, ent)) { f32_free_chain(clus); return 0; }
    }
    ser_s("FAT32: WCTRES.CFG -> "); ser_h((u64)idx); ser_s("\n");
    return 1;
}
static int fat32_read_res_pref(void) {
    if (!f32.ok) return 0;
    F32Ent e;
    if (!f32_find_root_entry("WCTRES.CFG", &e)) return 0;
    if ((e.attr & 0x10) || e.clus < 2) return 0;
    char b[32];
    u32 sz = e.size;
    if (sz > 31) sz = 31;
    if (sz == 0) return 0;
    for (u32 i = 0; i < 32; i++) b[i] = 0;
    f32_read_data(e.clus, sz, (u8 *)b, 31);
    int val = 0;
    for (u32 i = 0; i < sz; i++) {
        if (b[i] == '=') {
            u32 j = i + 1;
            while (j < sz && (b[j] == ' ' || b[j] == '\t')) j++;
            if (j < sz && b[j] >= '0' && b[j] <= '9') val = b[j] - '0';
            break;
        }
    }
    if (val < 0 || val > 5) val = 0;
    return val;
}

/* ---- mount FAT32 partition from the GPT and load /WCTUSER ---- */
static int fat32_mount_part(DkDev dv) {
    u8 sec[512];
    if (!dk_read(dv, 1, 1, sec)) return 0;
    if (!dk_memeq(sec, "EFI PART", 8)) return 0;
    u64 elba = *(u64 *)(sec + 72);
    u32 nent = *(u32 *)(sec + 80), esz = *(u32 *)(sec + 84);
    if (esz < 128 || esz > 512) esz = 128;
    if (nent > 16) nent = 16;
    u32 esec = (nent * esz + 511) / 512; if (esec > 4) esec = 4;
    u8 ents[2048];
    if (!dk_read(dv, elba, esec, ents)) return 0;
    for (u32 i = 0; i < nent; i++) {
        u8 *e = ents + i * esz;
        int zero = 1; for (int k = 0; k < 16; k++) if (e[k]) { zero = 0; break; }
        if (zero) continue;
        u64 first = *(u64 *)(e + 32);
        u32 np = 0;
        if (!dk_read(dv, first, 1, sec)) continue;
        if (sec[510] != 0x55 || sec[511] != 0xAA) continue;
        u32 bps = *(u16 *)(sec + 11);
        u32 spc = sec[13];
        u32 reserved = *(u16 *)(sec + 14);
        u32 nfats = sec[16];
        u32 fatsz = *(u32 *)(sec + 36);
        u32 root = *(u32 *)(sec + 44);
        u32 total16 = *(u16 *)(sec + 19);
        u32 psec = *(u32 *)(sec + 32);
        if (bps != 512) continue;
        if (!(sec[82] == 'F' && sec[83] == 'A' && sec[84] == 'T' && sec[85] == '3' && sec[86] == '2')) continue;
        if (spc == 0 || (spc & (spc - 1)) || spc > 128) continue;
        if (total16 != 0 || reserved == 0 || nfats < 1 || nfats > 4 || fatsz == 0 || root < 2) continue;
        if (psec == 0) continue;
        u32 data_sec = reserved + nfats * fatsz;
        if (psec <= data_sec) continue;
        u32 tclus = (psec - data_sec) / spc;
        if (tclus < 100 || root >= tclus + 2) continue;
        f32.ok = 1; f32.dev = dv; f32.part_lba = first;
        f32.bps = bps; f32.spc = spc; f32.reserved = reserved; f32.nfats = nfats;
        f32.fat_sz = fatsz; f32.root_clus = root; f32.total_clus = tclus;
        f32.fat_lba = first + reserved;
        f32.data_lba = first + reserved + (u64)nfats * fatsz;
        f32_fat_sec_lba = (u64)-1; f32_alloc_hint = 2;
        ser_s("FAT32: partition lba="); ser_h(first); ser_s(" spc="); ser_h(spc);
        ser_s(" fatsz="); ser_h(fatsz); ser_s(" clusters="); ser_h(tclus);
        ser_s(" root="); ser_h(root); ser_s("\n");
        return 1;
    }
    return 0;
}
static int fat32_init(void) {
    f32.ok = 0;
    int mounted = 0;
    for (int d = 0; d < dk_dev_n && !mounted; d++) {
        if (fat32_mount_part(dk_devs[d])) mounted = 1;
    }
    if (!mounted) { ser_s("FAT32: no FAT32 partition found\n"); return 0; }
    F32Ent ent;
    if (f32_find_root_entry("WCTUSER", &ent)) {
        if ((ent.attr & 0x10) && ent.clus >= 2) {
            ramfs_n = 1;   /* keep root entry, drop in-memory defaults */
            f32_load_tree(ent.clus, 0);
            ser_s("FAT32: loaded WCTUSER entries="); ser_h((u64)ramfs_n); ser_s("\n");
        } else {
            fat32_sync_user();
        }
    } else {
        ser_s("FAT32: WCTUSER missing, creating from defaults\n");
        fat32_sync_user();
    }
    return 1;
}

#endif