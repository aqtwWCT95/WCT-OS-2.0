/* WCT-OS 2.0 disk layer: AHCI (SATA) + legacy ATA PIO sector read/write.
 * Used by store.h to persist files/accounts on the WCT-OS USB image's WCTSTORE partition.
 * No firmware services: pure PCI config + MMIO / port I/O polling. */
#ifndef WCT_DISK_H
#define WCT_DISK_H

static inline u32 dk_inl(u16 p) { u32 v; __asm__ volatile("inl %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static inline void dk_outl(u16 p, u32 v) { __asm__ volatile("outl %0,%1" ::"a"(v), "Nd"(p)); }
static inline u16 dk_inw(u16 p) { u16 v; __asm__ volatile("inw %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static inline void dk_outw(u16 p, u16 v) { __asm__ volatile("outw %0,%1" ::"a"(v), "Nd"(p)); }

static u32 dk_pci_read32(u8 bus, u8 dev, u8 fn, u16 off) {
    dk_outl(0xCF8, 0x80000000u | ((u32)bus << 16) | ((u32)dev << 11) | ((u32)fn << 8) | (off & 0xFC));
    return dk_inl(0xCFC);
}
static void dk_pci_write32(u8 bus, u8 dev, u8 fn, u16 off, u32 val) {
    dk_outl(0xCF8, 0x80000000u | ((u32)bus << 16) | ((u32)dev << 11) | ((u32)fn << 8) | (off & 0xFC));
    dk_outl(0xCFC, val);
}

/* ---- AHCI ---- */
#define DK_AHCI_PORTS 8
static u64 dk_abar;
static u8 dk_port_used[DK_AHCI_PORTS];
static u8 dk_clb[DK_AHCI_PORTS][1024] __attribute__((aligned(1024)));
static u8 dk_fb[DK_AHCI_PORTS][256] __attribute__((aligned(256)));
static u8 dk_ct[DK_AHCI_PORTS][256] __attribute__((aligned(128)));

static inline u32 dk_r32(volatile u8 *p) { return *(volatile u32 *)p; }
static inline void dk_w32(volatile u8 *p, u32 v) { *(volatile u32 *)p = v; }

static int dk_ahci_init(u64 abar) {
    dk_abar = abar;
    volatile u8 *g = (volatile u8 *)abar;
    dk_w32(g + 0x04, dk_r32(g + 0x04) | 0x80000000u);   /* GHC.AE */
    int n = 0;
    for (int p = 0; p < DK_AHCI_PORTS; p++) {
        volatile u8 *pb = (volatile u8 *)abar + 0x100 + 0x80 * p;
        u32 ssts = dk_r32(pb + 0x28);
        if ((ssts & 0xF) != 3) continue;                 /* DET: device present + comm */
        u32 sig = dk_r32(pb + 0x24);
        if (sig != 0x00000101u) continue;                /* ATA disk */
        u32 cmd = dk_r32(pb + 0x18);
        cmd &= ~1u; dk_w32(pb + 0x18, cmd);              /* stop */
        for (int t = 0; t < 1000000 && (dk_r32(pb + 0x18) & 0x8000); t++) __asm__ volatile("pause");
        cmd &= ~(1u << 4); dk_w32(pb + 0x18, cmd);       /* FRE off */
        for (int t = 0; t < 1000000 && (dk_r32(pb + 0x18) & 0x4000); t++) __asm__ volatile("pause");
        for (int i = 0; i < 1024; i++) dk_clb[p][i] = 0;
        for (int i = 0; i < 256; i++) dk_fb[p][i] = 0;
        u64 clba = (u64)dk_clb[p], fba = (u64)dk_fb[p];
        dk_w32(pb + 0x00, (u32)clba); dk_w32(pb + 0x04, (u32)(clba >> 32));
        dk_w32(pb + 0x08, (u32)fba); dk_w32(pb + 0x0C, (u32)(fba >> 32));
        dk_w32(pb + 0x10, 0xFFFFFFFFu);                  /* clear IS */
        dk_w32(pb + 0x14, 0);                            /* IE off */
        cmd |= (1u << 4); dk_w32(pb + 0x18, cmd);        /* FRE on */
        for (int t = 0; t < 1000000 && !(dk_r32(pb + 0x18) & 0x4000); t++) __asm__ volatile("pause");
        cmd |= 1u; dk_w32(pb + 0x18, cmd);              /* start */
        for (int t = 0; t < 1000000 && !(dk_r32(pb + 0x18) & 1u); t++) __asm__ volatile("pause");
        dk_port_used[p] = 1;
        n++;
    }
    return n;
}

static int dk_ahci_xfer(int p, int write, u64 lba, u32 count, void *buf) {
    if (p < 0 || p >= DK_AHCI_PORTS || !dk_port_used[p]) return 0;
    if (count == 0 || count > 128) return 0;
    volatile u8 *pb = (volatile u8 *)dk_abar + 0x100 + 0x80 * p;
    for (int t = 0; t < 40000000; t++) {
        u32 tfd = dk_r32(pb + 0x20);
        if (!(tfd & 0x88) && !(dk_r32(pb + 0x38) & 1u)) break;
        __asm__ volatile("pause");
    }
    u8 *ct = dk_ct[p];
    for (int i = 0; i < 256; i++) ct[i] = 0;
    ct[0] = 0x27; ct[1] = 0x80; ct[2] = write ? 0x35 : 0x25;   /* H2D register FIS, DMA EXT */
    ct[3] = 0;                                                 /* features low */
    /* SATA H2D FIS mirrors the shadow command block: LBA at bytes 4..10, sector count at 12..13 */
    ct[4] = (u8)(lba); ct[5] = (u8)(lba >> 8); ct[6] = (u8)(lba >> 16);
    ct[7] = 0x40;                                              /* device: LBA */
    ct[8] = (u8)(lba >> 24); ct[9] = (u8)(lba >> 32); ct[10] = (u8)(lba >> 40);
    ct[11] = 0;                                                /* features high */
    ct[12] = (u8)(count & 0xFF); ct[13] = (u8)((count >> 8) & 0xFF);
    ct[14] = 0; ct[15] = 0;
    u64 addr = (u64)buf; u32 bytes = count * 512;
    u8 *pr = ct + 0x80;
    *(u32 *)(pr + 0) = (u32)addr; *(u32 *)(pr + 4) = (u32)(addr >> 32); *(u32 *)(pr + 8) = 0;
    *(u32 *)(pr + 12) = ((bytes - 1) & 0x3FFFFFu) | 0x80000000u;   /* DBC is 0-based; I = interrupt on completion */
    u8 *h = dk_clb[p];
    for (int i = 0; i < 32; i++) h[i] = 0;
    *(u32 *)(h + 0) = 5u | (write ? (1u << 6) : 0) | (1u << 16);   /* CFL=5, W, PRDTL=1 */
    *(u32 *)(h + 4) = 0;
    u64 ctpa = (u64)ct;
    *(u32 *)(h + 8) = (u32)ctpa; *(u32 *)(h + 12) = (u32)(ctpa >> 32);
    __asm__ volatile("mfence" ::: "memory");
    dk_w32(pb + 0x10, 0xFFFFFFFFu);
    dk_w32(pb + 0x38, 1u);                         /* PxCI slot 0 */
    int ok = 0;
    for (int t = 0; t < 80000000; t++) {
        u32 is = dk_r32(pb + 0x10);
        if (is & 0x7E000000u) { ok = 0; break; }   /* INFS/IFS/HBDS/HFS/TFES */
        if (!(dk_r32(pb + 0x38) & 1u)) { ok = 1; break; }
        __asm__ volatile("pause");
    }
    if (ok) {
        u32 tfd = dk_r32(pb + 0x20);
        if (tfd & 0x21u) ok = 0;                   /* ERR or DF */
    }
    __asm__ volatile("mfence" ::: "memory");
    return ok;
}

/* ---- legacy ATA PIO fallback (primary/secondary master/slave, LBA28) ---- */
static const u16 dk_ata_io[4]   = { 0x1F0, 0x1F0, 0x170, 0x170 };
static const u16 dk_ata_ctl[4]  = { 0x3F6, 0x3F6, 0x376, 0x376 };
static const u8  dk_ata_slave[4]= { 0, 1, 0, 1 };
static u8 dk_ata_ok[4];

static int dk_ata_identify(int idx) {
    u16 io = dk_ata_io[idx], ctl = dk_ata_ctl[idx];
    u8 sel = dk_ata_slave[idx] ? 0xB0 : 0xA0;
    outb(ctl, 0x04);
    outb(io + 6, sel);
    for (int t = 0; t < 10000; t++) { inb(ctl); if (!(inb(io + 7) & 0x80)) break; }
    outb(io + 2, 0); outb(io + 3, 0); outb(io + 4, 0); outb(io + 5, 0);
    outb(io + 7, 0xEC);
    for (int t = 0; t < 1000000; t++) { if (!(inb(io + 7) & 0x80)) break; }
    u8 st = inb(io + 7);
    if (st == 0 || st == 0xFF) return 0;
    if (inb(io + 4) != 0 || inb(io + 5) != 0) return 0;   /* not plain ATA */
    if (!(st & 8)) return 0;
    for (int i = 0; i < 256; i++) (void)dk_inw(io);
    return 1;
}
static int dk_ata_xfer(int idx, int write, u64 lba, u32 count, void *buf) {
    if (!dk_ata_ok[idx] || count == 0 || count > 128 || lba >= 0x0FFFFFFFULL) return 0;
    u16 io = dk_ata_io[idx], ctl = dk_ata_ctl[idx];
    outb(ctl, 0x04);
    for (int t = 0; t < 1000000; t++) { if (!(inb(io + 7) & 0x80)) break; }
    u8 drv = (u8)(0xE0 | (dk_ata_slave[idx] ? 0x10 : 0) | ((lba >> 24) & 0x0F));
    outb(io + 6, drv);
    outb(io + 2, (u8)count); outb(io + 3, (u8)lba); outb(io + 4, (u8)(lba >> 8)); outb(io + 5, (u8)(lba >> 16));
    outb(io + 7, write ? 0x30 : 0x20);
    u16 *w = (u16 *)buf;
    for (u32 s = 0; s < count; s++) {
        int ready = 0;
        for (int t = 0; t < 40000000; t++) {
            u8 st = inb(io + 7);
            if (st & 0x80) continue;
            if (st & 0x01) return 0;
            if (st & 8) { ready = 1; break; }
        }
        if (!ready) return 0;
        if (write) { for (int i = 0; i < 256; i++) dk_outw(io, w[s * 256 + i]); }
        else { for (int i = 0; i < 256; i++) w[s * 256 + i] = dk_inw(io); }
        for (int t = 0; t < 1000000; t++) { if (!(inb(io + 7) & 0x80)) break; }
    }
    if (write) {
        outb(io + 7, 0xE7);
        for (int t = 0; t < 2000000; t++) { if (!(inb(io + 7) & 0x80)) break; }
    }
    return 1;
}

/* ---- unified device list ---- */
typedef struct { int kind; int idx; } DkDev;   /* kind 1 = AHCI port, 2 = legacy ATA */
static DkDev dk_devs[12];
static int dk_dev_n;
static DkDev dk_store_dev;
static u64 dk_store_lba;        /* first sector of the WCTSTORE data area (magic sector + 1) */
static int dk_store_ok;

static int dk_read(DkDev d, u64 lba, u32 cnt, void *buf) {
    while (cnt) {
        u32 n = cnt > 128 ? 128 : cnt;
        int ok = d.kind == 1 ? dk_ahci_xfer(d.idx, 0, lba, n, buf) : dk_ata_xfer(d.idx, 0, lba, n, buf);
        if (!ok) return 0;
        lba += n; buf = (u8 *)buf + n * 512; cnt -= n;
    }
    return 1;
}
static int dk_write(DkDev d, u64 lba, u32 cnt, const void *buf) {
    while (cnt) {
        u32 n = cnt > 128 ? 128 : cnt;
        int ok = d.kind == 1 ? dk_ahci_xfer(d.idx, 1, lba, n, (void *)buf) : dk_ata_xfer(d.idx, 1, lba, n, (void *)buf);
        if (!ok) return 0;
        lba += n; buf = (const u8 *)buf + n * 512; cnt -= n;
    }
    return 1;
}
static int dk_memeq(const u8 *a, const char *b, int n) {
    for (int i = 0; i < n; i++) if (a[i] != (u8)b[i]) return 0;
    return 1;
}
static int dk_find_store(void) {
    u8 sec[512];
    dk_store_ok = 0;
    for (int d = 0; d < dk_dev_n && !dk_store_ok; d++) {
        DkDev dv = dk_devs[d];
        if (!dk_read(dv, 1, 1, sec)) continue;
        if (!dk_memeq(sec, "EFI PART", 8)) continue;
        u64 elba = *(u64 *)(sec + 72);
        u32 nent = *(u32 *)(sec + 80);
        u32 esz = *(u32 *)(sec + 84);
        if (esz < 128 || esz > 512) esz = 128;
        if (nent > 16) nent = 16;
        u32 total = nent * esz;
        u8 ents[2048];
        u32 esec = (total + 511) / 512;
        if (esec > 4) esec = 4;
        if (!dk_read(dv, elba, esec, ents)) continue;
        for (u32 i = 0; i < nent && !dk_store_ok; i++) {
            u8 *e = ents + i * esz;
            int zero = 1;
            for (int k = 0; k < 16; k++) if (e[k]) { zero = 0; break; }
            if (zero) continue;
            u64 first = *(u64 *)(e + 32);
            u64 last = *(u64 *)(e + 40);
            if (first == 0 || last <= first) continue;
            u8 hdr[512];
            if (!dk_read(dv, first, 1, hdr)) continue;
            if (dk_memeq(hdr, "WCTSTORE2", 9)) {
                dk_store_dev = dv;
                dk_store_lba = first + 1;
                dk_store_ok = 1;
            }
        }
    }
    return dk_store_ok;
}
static void dk_init(void) {
    dk_dev_n = 0;
    for (int i = 0; i < DK_AHCI_PORTS; i++) dk_port_used[i] = 0;
    /* find AHCI controller (class 01 subclass 06) on PCI */
    u64 abar = 0;
    for (int bus = 0; bus < 8 && !abar; bus++)
        for (int dev = 0; dev < 32 && !abar; dev++)
            for (int fn = 0; fn < 8 && !abar; fn++) {
                u32 id = dk_pci_read32((u8)bus, (u8)dev, (u8)fn, 0x00);
                if (id == 0xFFFFFFFFu) { if (fn == 0) break; continue; }
                u32 cls = dk_pci_read32((u8)bus, (u8)dev, (u8)fn, 0x08);
                if ((cls >> 24) == 0x01 && ((cls >> 16) & 0xFF) == 0x06) {
                    u32 cmd = dk_pci_read32((u8)bus, (u8)dev, (u8)fn, 0x04);
                    dk_pci_write32((u8)bus, (u8)dev, (u8)fn, 0x04, cmd | 0x6);
                    u32 bar = dk_pci_read32((u8)bus, (u8)dev, (u8)fn, 0x24) & ~0xFu;
                    if (bar) abar = bar;
                }
            }
    if (abar) {
        int n = dk_ahci_init(abar);
        for (int p = 0; p < DK_AHCI_PORTS; p++)
            if (dk_port_used[p] && dk_dev_n < 12) { dk_devs[dk_dev_n].kind = 1; dk_devs[dk_dev_n].idx = p; dk_dev_n++; }
        (void)n;
    }
    /* legacy IDE ports */
    for (int i = 0; i < 4; i++) {
        dk_ata_ok[i] = 0;
        if (dk_ata_identify(i)) {
            dk_ata_ok[i] = 1;
            if (dk_dev_n < 12) { dk_devs[dk_dev_n].kind = 2; dk_devs[dk_dev_n].idx = i; dk_dev_n++; }
        }
    }
    dk_find_store();
}

#endif