/* gguf.h — GGUF v2/v3 model container compatibility layer for WCT OS
 *
 * Reads GGUF files directly from the FAT32 filesystem (streaming over the FAT
 * cluster chain, bypassing the 512 KiB ramfs limit), parses metadata key/value
 * pairs and the tensor directory, validates tensor bounds, and prints model
 * information. This is the storage/format base for the embedded AI runtime.
 *
 * Supported format: GGUF magic "GGUF", version 2/3 (little endian).
 * No dynamic allocation; metadata strings are captured selectively, tensor
 * descriptors are stored in a fixed table. Tensor payloads are read on demand
 * through the same FAT32 streaming reader. */
#ifndef WCT_GGUF_H
#define WCT_GGUF_H

#define GG_ALIGN_DEFAULT 32u
#define GG_MAX_TENSORS   512
#define GG_NAME_MAX      56
#define GG_DIMS_MAX      4

/* GGML tensor element types (ggml_type enum) */
#define GG_T_F32   0
#define GG_T_F16   1
#define GG_T_Q4_0  2
#define GG_T_Q4_1  3
#define GG_T_Q5_0  6
#define GG_T_Q5_1  7
#define GG_T_Q8_0  8
#define GG_T_Q8_1  9
#define GG_T_Q2_K  10
#define GG_T_Q3_K  11
#define GG_T_Q4_K  12
#define GG_T_Q5_K  13
#define GG_T_Q6_K  14
#define GG_T_Q8_K  15
#define GG_T_IQ2_XXS 16
#define GG_T_IQ2_XS  17
#define GG_T_IQ3_XXS 18
#define GG_T_IQ1_S   19
#define GG_T_IQ4_NL  20
#define GG_T_IQ3_S   21
#define GG_T_IQ2_S   22
#define GG_T_IQ4_XS  23
#define GG_T_I8      24
#define GG_T_I16     25
#define GG_T_I32     26
#define GG_T_I64     27
#define GG_T_F64     28
#define GG_T_IQ1_M   29
#define GG_T_BF16    30
#define GG_T_TQ1_0   34
#define GG_T_TQ2_0   35

typedef struct {
    char name[GG_NAME_MAX];
    u32 dims[GG_DIMS_MAX];
    u32 ndim;
    u32 type;
    u64 offset;          /* relative to data_offset */
    u64 n_elements;
    u64 n_bytes;         /* 0 if type unsupported */
    int supported_type;
} GgufTensor;

typedef struct {
    int ok;
    int failed;
    int version;
    u64 tensor_count;
    u64 kv_count;
    u64 file_size;
    u64 data_offset;
    u32 alignment;
    u32 file_type;
    u32 ctx_len;
    u32 emb_len;
    u32 block_count;
    u32 ff_len;
    u32 head_count;
    u32 head_count_kv;
    u32 vocab_size;
    u32 rope_dim;
    int bos_id, eos_id;
    char name[64];
    char arch[32];
    char source[80];
    u32 tensor_n;
    int bad_tensors;
    GgufTensor tensors[GG_MAX_TENSORS];
} GgufModel;

/* ---- GGUF type trait table ---- */
static void gg_type_info(u32 type, u32 *blck, u32 *tsize) {
    switch (type) {
    case GG_T_F32:   *blck = 1;   *tsize = 4;  return;
    case GG_T_F16:   *blck = 1;   *tsize = 2;  return;
    case GG_T_BF16:  *blck = 1;   *tsize = 2;  return;
    case GG_T_F64:   *blck = 1;   *tsize = 8;  return;
    case GG_T_I8:    *blck = 1;   *tsize = 1;  return;
    case GG_T_I16:   *blck = 1;   *tsize = 2;  return;
    case GG_T_I32:   *blck = 1;   *tsize = 4;  return;
    case GG_T_I64:   *blck = 1;   *tsize = 8;  return;
    case GG_T_Q4_0:  *blck = 32;  *tsize = 18;  return;
    case GG_T_Q4_1:  *blck = 32;  *tsize = 20;  return;
    case GG_T_Q5_0:  *blck = 32;  *tsize = 22;  return;
    case GG_T_Q5_1:  *blck = 32;  *tsize = 24;  return;
    case GG_T_Q8_0:  *blck = 32;  *tsize = 34;  return;
    case GG_T_Q8_1:  *blck = 32;  *tsize = 36;  return;
    case GG_T_Q2_K:  *blck = 256; *tsize = 84;  return;
    case GG_T_Q3_K:  *blck = 256; *tsize = 110; return;
    case GG_T_Q4_K:  *blck = 256; *tsize = 144; return;
    case GG_T_Q5_K:  *blck = 256; *tsize = 176; return;
    case GG_T_Q6_K:  *blck = 256; *tsize = 210; return;
    case GG_T_Q8_K:  *blck = 256; *tsize = 292; return;
    case GG_T_IQ2_XXS: *blck = 256; *tsize = 66; return;
    case GG_T_IQ2_XS:  *blck = 256; *tsize = 74; return;
    case GG_T_IQ3_XXS: *blck = 256; *tsize = 98; return;
    case GG_T_IQ1_S:   *blck = 256; *tsize = 50; return;
    case GG_T_IQ4_NL:  *blck = 32;  *tsize = 18; return;
    case GG_T_IQ3_S:   *blck = 256; *tsize = 110; return;
    case GG_T_IQ2_S:   *blck = 256; *tsize = 82; return;
    case GG_T_IQ4_XS:  *blck = 256; *tsize = 136; return;
    case GG_T_IQ1_M:   *blck = 256; *tsize = 56; return;
    case GG_T_TQ1_0:   *blck = 256; *tsize = 54; return;
    case GG_T_TQ2_0:   *blck = 256; *tsize = 66; return;
    default: *blck = 0; *tsize = 0; return;
    }
}

static const char *gg_type_name(u32 type) {
    switch (type) {
    case GG_T_F32: return "F32";
    case GG_T_F16: return "F16";
    case GG_T_BF16: return "BF16";
    case GG_T_F64: return "F64";
    case GG_T_I8: return "I8";
    case GG_T_I16: return "I16";
    case GG_T_I32: return "I32";
    case GG_T_I64: return "I64";
    case GG_T_Q4_0: return "Q4_0";
    case GG_T_Q4_1: return "Q4_1";
    case GG_T_Q5_0: return "Q5_0";
    case GG_T_Q5_1: return "Q5_1";
    case GG_T_Q8_0: return "Q8_0";
    case GG_T_Q8_1: return "Q8_1";
    case GG_T_Q2_K: return "Q2_K";
    case GG_T_Q3_K: return "Q3_K";
    case GG_T_Q4_K: return "Q4_K";
    case GG_T_Q5_K: return "Q5_K";
    case GG_T_Q6_K: return "Q6_K";
    case GG_T_Q8_K: return "Q8_K";
    case GG_T_IQ2_XXS: return "IQ2_XXS";
    case GG_T_IQ2_XS: return "IQ2_XS";
    case GG_T_IQ3_XXS: return "IQ3_XXS";
    case GG_T_IQ1_S: return "IQ1_S";
    case GG_T_IQ4_NL: return "IQ4_NL";
    case GG_T_IQ3_S: return "IQ3_S";
    case GG_T_IQ2_S: return "IQ2_S";
    case GG_T_IQ4_XS: return "IQ4_XS";
    case GG_T_IQ1_M: return "IQ1_M";
    case GG_T_TQ1_0: return "TQ1_0";
    case GG_T_TQ2_0: return "TQ2_0";
    default: return "?";
    }
}

static const char *gg_file_type_name(u32 ft) {
    switch (ft) {
    case 0: return "ALL_F32";
    case 1: return "MOSTLY_F16";
    case 2: return "MOSTLY_Q4_0";
    case 3: return "MOSTLY_Q4_1";
    case 4: return "MOSTLY_Q4_1_SOME_F16";
    case 5: return "MOSTLY_Q8_0";
    case 6: return "MOSTLY_Q5_0";
    case 7: return "MOSTLY_Q5_1";
    case 8: return "MOSTLY_Q2_K";
    case 9: return "MOSTLY_Q3_K_S";
    case 10: return "MOSTLY_Q3_K_M";
    case 11: return "MOSTLY_Q3_K_L";
    case 12: return "MOSTLY_Q4_K_S";
    case 13: return "MOSTLY_Q4_K_M";
    case 14: return "MOSTLY_Q5_K_S";
    case 15: return "MOSTLY_Q5_K_M";
    case 16: return "MOSTLY_Q6_K";
    case 17: return "MOSTLY_IQ2_XXS";
    case 18: return "MOSTLY_IQ2_XS";
    case 19: return "MOSTLY_Q2_K_S";
    case 20: return "MOSTLY_IQ3_XS";
    case 21: return "MOSTLY_IQ3_XXS";
    case 22: return "MOSTLY_IQ1_S";
    case 23: return "MOSTLY_IQ4_NL";
    case 24: return "MOSTLY_IQ3_S";
    case 25: return "MOSTLY_IQ3_M";
    case 26: return "MOSTLY_IQ2_S";
    case 27: return "MOSTLY_IQ2_M";
    case 28: return "MOSTLY_IQ4_XS";
    case 29: return "MOSTLY_IQ1_M";
    case 30: return "MOSTLY_BF16";
    case 31: return "MOSTLY_Q4_0_4_4";
    case 32: return "MOSTLY_Q4_0_4_8";
    case 33: return "MOSTLY_Q4_0_8_8";
    case 34: return "MOSTLY_TQ1_0";
    case 35: return "MOSTLY_TQ2_0";
    default: return "UNKNOWN";
    }
}

/* ---- streaming reader over a FAT32 file's cluster chain ---- */
typedef struct {
    int ok;
    u32 start_clus;
    u32 size;
    u32 cur_clus;      /* cluster for cur_base */
    u64 cur_base;      /* file offset of cur_clus */
    u64 pos;           /* sequential cursor */
    u32 clus_bytes;
} GgufFile;

static int gg_fat_chain_valid(u32 c) {
    return c >= 2 && c < f32.total_clus + 2;
}

/* read n bytes at file offset off (random access, walks chain from start) */
static int gg_fat_read_at(GgufFile *f, u64 off, u8 *out, u32 n) {
    if (!f->ok) return 0;
    if (off > f->size || (u64)n > (u64)f->size - off) return 0;
    if (!n) return 1;
    /* try to reuse sequential cluster cursor when possible */
    u32 c = f->cur_clus;
    u64 base = f->cur_base;
    if (!gg_fat_chain_valid(c) || off < base) {
        c = f->start_clus; base = 0;
    }
    while (off >= base + f->clus_bytes) {
        u32 nx = f32_next(c);
        if (!gg_fat_chain_valid(nx)) return 0;
        c = nx; base += f->clus_bytes;
    }
    f->cur_clus = c; f->cur_base = base;
    u32 done = 0;
    static u8 gg_sec[512];
    while (done < n) {
        u64 fpos = off + done;
        if (fpos >= base + f->clus_bytes) {
            u32 nx = f32_next(c);
            if (!gg_fat_chain_valid(nx)) return 0;
            c = nx; base += f->clus_bytes;
            f->cur_clus = c; f->cur_base = base;
        }
        u64 clus_off = fpos - base;
        u32 sec_i = (u32)(clus_off / 512);
        u32 sec_o = (u32)(clus_off % 512);
        u64 lba = f32_clus_lba(c) + sec_i;
        if (!f32_rdsec(lba, gg_sec)) return 0;
        u32 avail = 512 - sec_o;
        u32 take = n - done; if (take > avail) take = avail;
        for (u32 i = 0; i < take; i++) out[done + i] = gg_sec[sec_o + i];
        done += take;
    }
    return 1;
}

static int gg_fat_read(GgufFile *f, u8 *out, u32 n) {
    if (!gg_fat_read_at(f, f->pos, out, n)) return 0;
    f->pos += n;
    return 1;
}
static int gg_fat_skip(GgufFile *f, u64 n) {
    if (f->pos + n > f->size) return 0;
    /* move cursor cluster lazily; next read_at will advance it */
    f->pos += n;
    return 1;
}

static int gg_find_gguf(const char *want, GgufFile *f, char *out_name, int out_cap) {
    F32Ent ents[F32_MAXENT];
    F32Ent use;
    int found = 0;
    if (!f32.ok) return 0;
    /* 1) /WCTUSER (normal user file directory) */
    F32Ent wu;
    if (f32_find_root_entry("WCTUSER", &wu) && (wu.attr & 0x10) && wu.clus >= 2) {
        int n = f32_list_dir(wu.clus, ents, F32_MAXENT);
        for (int i = 0; i < n; i++) {
            if (ents[i].attr & 0x10) continue;
            if (want && want[0]) { if (f32_streqi(ents[i].name, want)) { use = ents[i]; found = 1; break; } }
            else { int nl = 0; while (ents[i].name[nl]) nl++; if (nl >= 5 && f32_strcasecmp(ents[i].name + nl - 5, ".gguf") == 0) { use = ents[i]; found = 1; break; } }
        }
    }
    /* 2) ESP root (also lets tests/models sit next to BOOTX64.EFI) */
    if (!found) {
        int n = f32_list_dir(f32.root_clus, ents, F32_MAXENT);
        for (int i = 0; i < n; i++) {
            if (ents[i].attr & 0x10) continue;
            if (want && want[0]) { if (f32_streqi(ents[i].name, want)) { use = ents[i]; found = 1; break; } }
            else { int nl = 0; while (ents[i].name[nl]) nl++; if (nl >= 5 && f32_strcasecmp(ents[i].name + nl - 5, ".gguf") == 0) { use = ents[i]; found = 1; break; } }
        }
    }
    if (!found) return 0;
    f->ok = 1; f->start_clus = use.clus; f->size = use.size;
    f->cur_clus = 0; f->cur_base = 0; f->pos = 0;
    f->clus_bytes = f32.spc * 512u;
    if (f->clus_bytes == 0 || f->clus_bytes > 65536) return 0;
    if (out_name) f32_name_copy(out_name, out_cap, use.name);
    return 1;
}

static int gg_ok(GgufFile *f) { return f->ok; }

/* little-endian readers */
static u16 gg_u16(const u8 *p) { return (u16)(p[0] | ((u16)p[1] << 8)); }
static u32 gg_u32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static u64 gg_u64(const u8 *p) { return (u64)gg_u32(p) | ((u64)gg_u32(p + 4) << 32); }

/* read a GGUF string into dst (truncated, NUL-terminated); skip remainder */
static int gg_read_str(GgufFile *f, char *dst, int cap, u64 *out_len) {
    u8 b[8];
    if (!gg_fat_read(f, b, 8)) return 0;
    u64 n = gg_u64(b);
    if (out_len) *out_len = n;
    int copy = 0;
    if (dst && cap > 1) {
        copy = (int)(n < (u64)(cap - 1) ? n : (u64)(cap - 1));
        if (copy > 0 && !gg_fat_read(f, (u8 *)dst, (u32)copy)) return 0;
        dst[copy] = 0;
    }
    if (n > (u64)copy) { if (!gg_fat_skip(f, n - (u64)copy)) return 0; }
    return 1;
}

static int gg_skip_value(GgufFile *f, u32 type, u64 count) {
    u8 b[8];
    if (type == 8) { /* STRING array */
        for (u64 i = 0; i < count; i++) {
            if (!gg_fat_read(f, b, 8)) return 0;
            u64 n = gg_u64(b);
            if (!gg_fat_skip(f, n)) return 0;
        }
        return 1;
    }
    if (type == 9) return 0; /* nested arrays are not used by GGUF */
    u32 sz = 1;
    switch (type) {
    case 0: case 1: case 7: sz = 1; break;
    case 2: case 3: sz = 2; break;
    case 4: case 5: case 6: sz = 4; break;
    case 10: case 11: case 12: sz = 8; break;
    default: return 0;
    }
    return gg_fat_skip(f, count * (u64)sz);
}

static int gg_read_scalar_u64(GgufFile *f, u32 type, u64 *out) {
    u8 b[8];
    if (type == 7) { if (!gg_fat_read(f, b, 1)) return 0; *out = b[0] ? 1 : 0; return 1; }
    if (type == 0) { if (!gg_fat_read(f, b, 1)) return 0; *out = b[0]; return 1; }
    if (type == 1) { if (!gg_fat_read(f, b, 1)) return 0; *out = (u64)(i64)(signed char)b[0]; return 1; }
    if (type == 2) { if (!gg_fat_read(f, b, 2)) return 0; *out = gg_u16(b); return 1; }
    if (type == 3) { if (!gg_fat_read(f, b, 2)) return 0; *out = (u64)(i64)(short)gg_u16(b); return 1; }
    if (type == 4) { if (!gg_fat_read(f, b, 4)) return 0; *out = gg_u32(b); return 1; }
    if (type == 5) { if (!gg_fat_read(f, b, 4)) return 0; *out = (u64)(i64)(int)gg_u32(b); return 1; }
    if (type == 10) { if (!gg_fat_read(f, b, 8)) return 0; *out = gg_u64(b); return 1; }
    if (type == 11) { if (!gg_fat_read(f, b, 8)) return 0; *out = gg_u64(b); return 1; }
    if (type == 6) { if (!gg_fat_read(f, b, 4)) return 0; *out = gg_u32(b); return 1; } /* raw float bits */
    if (type == 12) { if (!gg_fat_read(f, b, 8)) return 0; *out = gg_u64(b); return 1; }
    return 0;
}

static int gg_key_endswith(const char *key, const char *suf) {
    int kl = 0, sl = 0;
    while (key[kl]) kl++;
    while (suf[sl]) sl++;
    if (sl > kl) return 0;
    return strcmp_k(key + kl - sl, suf) == 0;
}

static int gguf_parse(GgufModel *m, GgufFile *f) {
    for (u32 i = 0; i < sizeof(*m); i++) ((u8 *)m)[i] = 0;
    m->alignment = GG_ALIGN_DEFAULT;
    m->bos_id = -1; m->eos_id = -1;
    m->file_size = f->size;
    f->pos = 0;
    u8 b[16];
    if (!gg_fat_read(f, b, 4) || b[0] != 'G' || b[1] != 'G' || b[2] != 'U' || b[3] != 'F') { m->failed = 1; return 0; }
    if (!gg_fat_read(f, b, 4)) { m->failed = 2; return 0; }
    m->version = (int)gg_u32(b);
    if (m->version < 2 || m->version > 3) { m->failed = 3; return 0; }
    if (!gg_fat_read(f, b, 8)) { m->failed = 4; return 0; }
    m->tensor_count = gg_u64(b);
    if (!gg_fat_read(f, b, 8)) { m->failed = 4; return 0; }
    m->kv_count = gg_u64(b);
    if (m->tensor_count > 100000 || m->kv_count > 100000) { m->failed = 5; return 0; }

    char key[96];
    for (u64 i = 0; i < m->kv_count; i++) {
        u64 klen = 0;
        if (!gg_read_str(f, key, (int)sizeof(key), &klen)) { m->failed = 10; return 0; }
        if (!gg_fat_read(f, b, 4)) { m->failed = 11; return 0; }
        u32 vt = gg_u32(b);
        if (vt == 8) {
            /* string value */
            int capture = (!strcmp_k(key, "general.architecture") || !strcmp_k(key, "general.name"));
            char tmp[64];
            char *dst = capture ? tmp : 0;
            int cap = capture ? (int)sizeof(tmp) : 0;
            if (!gg_read_str(f, dst, cap, 0)) { m->failed = 12; return 0; }
            if (capture) {
                if (!strcmp_k(key, "general.architecture")) f32_name_copy(m->arch, (int)sizeof(m->arch), tmp);
                else f32_name_copy(m->name, (int)sizeof(m->name), tmp);
            }
        } else if (vt == 9) {
            /* array: u32 elem type, u64 count, values */
            if (!gg_fat_read(f, b, 12)) { m->failed = 13; return 0; }
            u32 et = gg_u32(b);
            u64 cnt = gg_u64(b + 4);
            if (cnt > 50000000ULL) { m->failed = 14; return 0; }
            if (!gg_skip_value(f, et, cnt)) { m->failed = 15; return 0; }
        } else if (vt == 0 || vt == 1 || vt == 2 || vt == 3 || vt == 4 || vt == 5 ||
                   vt == 6 || vt == 7 || vt == 10 || vt == 11 || vt == 12) {
            u64 v = 0;
            if (!gg_read_scalar_u64(f, vt, &v)) { m->failed = 16; return 0; }
            if (!strcmp_k(key, "general.alignment")) m->alignment = (u32)v;
            else if (!strcmp_k(key, "general.file_type")) m->file_type = (u32)v;
            else if (gg_key_endswith(key, ".context_length")) m->ctx_len = (u32)v;
            else if (gg_key_endswith(key, ".embedding_length")) m->emb_len = (u32)v;
            else if (gg_key_endswith(key, ".block_count")) m->block_count = (u32)v;
            else if (gg_key_endswith(key, ".feed_forward_length")) m->ff_len = (u32)v;
            else if (gg_key_endswith(key, ".attention.head_count")) m->head_count = (u32)v;
            else if (gg_key_endswith(key, ".attention.head_count_kv")) m->head_count_kv = (u32)v;
            else if (gg_key_endswith(key, ".vocab_size")) m->vocab_size = (u32)v;
            else if (gg_key_endswith(key, ".rope.dimension_count")) m->rope_dim = (u32)v;
            else if (!strcmp_k(key, "tokenizer.ggml.bos_token_id")) m->bos_id = (int)(i64)v;
            else if (!strcmp_k(key, "tokenizer.ggml.eos_token_id")) m->eos_id = (int)(i64)v;
        } else {
            m->failed = 17; return 0;
        }
    }

    if (m->alignment < 1 || m->alignment > 4096) m->alignment = GG_ALIGN_DEFAULT;
    /* tensor directory */
    m->tensor_n = 0;
    for (u64 i = 0; i < m->tensor_count; i++) {
        char tname[GG_NAME_MAX];
        u64 nlen = 0;
        if (!gg_read_str(f, tname, (int)sizeof(tname), &nlen)) { m->failed = 20; return 0; }
        if (!gg_fat_read(f, b, 4)) { m->failed = 21; return 0; }
        u32 nd = gg_u32(b);
        if (nd < 1 || nd > 8) { m->failed = 22; return 0; }
        GgufTensor t;
        for (u32 q = 0; q < sizeof(t); q++) ((u8 *)&t)[q] = 0;
        f32_name_copy(t.name, (int)sizeof(t.name), tname);
        t.ndim = nd > GG_DIMS_MAX ? GG_DIMS_MAX : nd;
        for (u32 q = 0; q < nd; q++) {
            if (!gg_fat_read(f, b, 8)) { m->failed = 23; return 0; }
            u64 dv = gg_u64(b);
            if (q < GG_DIMS_MAX) t.dims[q] = (u32)(dv > 0xFFFFFFFFULL ? 0xFFFFFFFFULL : dv);
        }
        if (!gg_fat_read(f, b, 12)) { m->failed = 24; return 0; }
        t.type = gg_u32(b);
        t.offset = gg_u64(b + 4);
        u64 ne = 1;
        for (u32 q = 0; q < nd; q++) {
            u32 dv = q < GG_DIMS_MAX ? t.dims[q] : 1;
            if (dv == 0) { ne = 0; break; }
            if (ne > 0xFFFFFFFFFFFFFFFFULL / dv) { ne = 0; break; }
            ne *= dv;
        }
        t.n_elements = ne;
        u32 blck = 0, tsz = 0;
        gg_type_info(t.type, &blck, &tsz);
        if (blck > 0 && tsz > 0) {
            t.supported_type = 1;
            u64 nb = (ne + blck - 1) / blck;
            t.n_bytes = nb * (u64)tsz;
        } else {
            t.supported_type = 0; t.n_bytes = 0;
        }
        if (m->tensor_n < GG_MAX_TENSORS) m->tensors[m->tensor_n++] = t;
    }

    u64 pos = f->pos;
    u64 al = m->alignment;
    u64 data_off = (pos + al - 1) & ~(al - 1);
    if (data_off > f->size) { m->failed = 30; return 0; }
    m->data_offset = data_off;
    m->bad_tensors = 0;
    for (u32 i = 0; i < m->tensor_n; i++) {
        GgufTensor *t = &m->tensors[i];
        if (!t->supported_type) continue;
        if (t->offset > f->size - data_off || t->n_bytes > f->size - data_off - t->offset) {
            m->bad_tensors++;
            t->supported_type = 0;
        }
    }
    m->ok = 1;
    return 1;
}

static int gguf_open(GgufModel *m, const char *path) {
    GgufFile f; char nm[80];
    for (u32 i = 0; i < sizeof(f); i++) ((u8 *)&f)[i] = 0;
    const char *want = path && path[0] ? path : 0;
    /* accept "/WCTUSER/x.gguf" or "x.gguf" by using basename */
    if (want) {
        const char *base = want;
        for (const char *p = want; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
        want = base;
    }
    if (!gg_find_gguf(want, &f, nm, (int)sizeof(nm))) return 0;
    int r = gguf_parse(m, &f);
    if (r) f32_name_copy(m->source, (int)sizeof(m->source), nm);
    return r;
}

static int gguf_tensor_index(const GgufModel *m, const char *name) {
    for (u32 i = 0; i < m->tensor_n; i++)
        if (!strcmp_k(m->tensors[i].name, name)) return (int)i;
    return -1;
}

/* Read raw tensor payload bytes (relative to tensor start) directly from disk. */
static int gguf_read_tensor_raw(GgufModel *m, const char *path, u32 tensor_idx, u64 rel_off, u8 *out, u32 n) {
    GgufFile f; char nm[80];
    (void)nm;
    const char *want = path && path[0] ? path : 0;
    if (want) { const char *base = want; for (const char *p = want; *p; p++) if (*p == '/' || *p == '\\') base = p + 1; want = base; }
    if (!gg_find_gguf(want, &f, nm, (int)sizeof(nm))) return 0;
    if (tensor_idx >= m->tensor_n) return 0;
    GgufTensor *t = &m->tensors[tensor_idx];
    if (!t->supported_type || rel_off > t->n_bytes || n > t->n_bytes - rel_off) return 0;
    return gg_fat_read_at(&f, m->data_offset + t->offset + rel_off, out, n);
}

#endif
