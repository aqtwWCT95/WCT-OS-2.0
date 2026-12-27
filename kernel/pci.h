/* PCI / PCIe configuration-space access (legacy 0xCF8/0xCFC mechanism).
 * Works for conventional PCI and PCIe endpoints on every x86-64 UEFI/BIOS machine
 * (first 256 bytes of config space; enough for BARs, class codes, command/status). */
#ifndef WCT_PCI_H
#define WCT_PCI_H
static inline u32 pc_inl(u16 p) { u32 v; __asm__ volatile("inl %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static inline void pc_outl(u16 p, u32 v) { __asm__ volatile("outl %0,%1" ::"a"(v), "Nd"(p)); }
static inline u32 pc_rd(u8 bus, u8 dev, u8 fn, u16 off) {
    pc_outl(0xCF8, 0x80000000u | ((u32)bus << 16) | ((u32)dev << 11) | ((u32)fn << 8) | (off & 0xFCu));
    return pc_inl(0xCFC);
}
static inline void pc_wr(u8 bus, u8 dev, u8 fn, u16 off, u32 val) {
    pc_outl(0xCF8, 0x80000000u | ((u32)bus << 16) | ((u32)dev << 11) | ((u32)fn << 8) | (off & 0xFCu));
    pc_outl(0xCFC, val);
}
static inline u16 pc_rd16(u8 bus, u8 dev, u8 fn, u16 off) {
    u32 v = pc_rd(bus, dev, fn, off);
    return (u16)((v >> ((off & 2) * 8)) & 0xFFFFu);
}
static inline u8 pc_rd8(u8 bus, u8 dev, u8 fn, u16 off) {
    u32 v = pc_rd(bus, dev, fn, off);
    return (u8)((v >> ((off & 3) * 8)) & 0xFFu);
}
static inline u32 pc_class(u8 b, u8 d, u8 f) { return pc_rd(b, d, f, 8); }
static inline u16 pc_vendor(u8 b, u8 d, u8 f) { return pc_rd16(b, d, f, 0); }
static inline u16 pc_device(u8 b, u8 d, u8 f) { return pc_rd16(b, d, f, 2); }
static inline void pc_enable(u8 b, u8 d, u8 f) {
    u32 v = pc_rd(b, d, f, 4);
    v = (v | 0x6u) & ~0x400u;          /* memory space + bus master, no INTx */
    pc_wr(b, d, f, 4, v);
}
/* 32-bit or 64-bit memory BAR (does not support I/O BARs) */
static inline u64 pc_bar_mem(u8 b, u8 d, u8 f, int off) {
    u32 lo = pc_rd(b, d, f, (u16)off);
    if (lo & 1u) return 0;
    if ((lo & 6u) == 4u) {
        /* PCI memory BAR type bits [2:1] == 10b: 64-bit BAR,
         * the upper 32 bits live in the next BAR slot */
        u64 hi = (u64)pc_rd(b, d, f, (u16)(off + 4));
        return (hi << 32) | (u64)(lo & ~0xFu);
    }
    return (u64)(lo & ~0xFu);
}
static inline int pc_find_class(u8 cls, u8 sub, u8 prog, int start_bus, int *ob, int *od, int *of) {
    for (int b = start_bus; b < 256; b++) {
        for (int d = 0; d < 32; d++) {
            for (int f = 0; f < 8; f++) {
                u32 id = pc_rd((u8)b, (u8)d, (u8)f, 0);
                if ((id & 0xFFFFu) == 0xFFFFu) { if (f == 0) break; continue; }
                u32 cc = pc_class((u8)b, (u8)d, (u8)f);
                if (((cc >> 24) & 0xFF) == cls && ((cc >> 16) & 0xFF) == sub &&
                    (prog == 0xFF || ((cc >> 8) & 0xFF) == prog)) {
                    *ob = b; *od = d; *of = f;
                    return 1;
                }
                if (f == 0 && ((pc_rd((u8)b, (u8)d, 0, 0x0C) >> 16) & 0x80) == 0) break; /* not multifunction */
            }
        }
    }
    return 0;
}
static inline void pc_log_devices(void) {
    /* compact serial log of important PCI/PCIe devices (for real-hardware diagnostics) */
    for (int b = 0; b < 256; b++) {
        for (int d = 0; d < 32; d++) {
            for (int f = 0; f < 8; f++) {
                u32 id = pc_rd((u8)b, (u8)d, (u8)f, 0);
                if ((id & 0xFFFFu) == 0xFFFFu) { if (f == 0) break; continue; }
                u32 cc = pc_class((u8)b, (u8)d, (u8)f) >> 8;
                u8 cls = (u8)(cc >> 16), sub = (u8)(cc >> 8);
                if (cls == 1 || cls == 2 || cls == 0x0C) {
                    ser_s("PCI "); ser_h((u64)b); ser_s(":"); ser_h((u64)d); ser_s("."); ser_h((u64)f);
                    ser_s(" ID="); ser_h(id & 0xFFFF); ser_s(":"); ser_h(id >> 16);
                    ser_s(" CLS="); ser_h(cls); ser_s("/"); ser_h(sub); ser_s("\\n");
                }
                if (f == 0 && ((pc_rd((u8)b, (u8)d, 0, 0x0C) >> 16) & 0x80) == 0) break;
            }
        }
    }
}
#endif