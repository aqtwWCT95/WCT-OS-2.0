/* WCT-OS 2.0 network stack: PCI NIC drivers (Intel e1000 family, Realtek RTL8139, RTL8168/8111 "RTL8x"),
   ARP + IPv4 + ICMP echo + DHCP client.  USB WiFi (RTL8192FU) needs xHCI + firmware + WPA and is NOT implemented here. */
#ifndef WCT_NET_H
#define WCT_NET_H

static inline void nt_o8(u16 p, u8 v) { __asm__ volatile("outb %0,%1" :: "a"(v), "Nd"(p)); }
static inline u8 nt_i8(u16 p) { u8 v; __asm__ volatile("inb %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static inline void nt_o32(u16 p, u32 v) { __asm__ volatile("outl %0,%1" :: "a"(v), "Nd"(p)); }
static inline u32 nt_i32(u16 p) { u32 v; __asm__ volatile("inl %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static inline void nt_o16(u16 p, u16 v) { __asm__ volatile("outw %0,%1" :: "a"(v), "Nd"(p)); }
static inline u16 nt_i16(u16 p) { u16 v; __asm__ volatile("inw %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static inline u64 nt_rdtsc(void) { u32 a, d; __asm__ volatile("rdtsc" : "=a"(a), "=d"(d)); return ((u64)d << 32) | a; }

static u32 pci_rd(u8 bus, u8 dev, u8 fn, u8 off) {
    u32 a = 0x80000000u | ((u32)bus << 16) | ((u32)dev << 11) | ((u32)fn << 8) | (off & 0xFC);
    nt_o32(0xCF8, a); return nt_i32(0xCFC);
}
static void pci_wr(u8 bus, u8 dev, u8 fn, u8 off, u32 v) {
    u32 a = 0x80000000u | ((u32)bus << 16) | ((u32)dev << 11) | ((u32)fn << 8) | (off & 0xFC);
    nt_o32(0xCF8, a); nt_o32(0xCFC, v);
}

/* ---- interface state ---- */
enum { NIC_NONE = 0, NIC_E1000, NIC_RTL8139, NIC_R8169, NIC_USB };
static int net_kind;
static u8  net_mac[6];
static int net_up;
static u32 net_ip, net_mask = 0xFFFFFF00u, net_gw, net_dns;
static u32 net_tsc_ms;           /* TSC cycles per millisecond */
static u8  net_pkt[1600];        /* rx scratch */
static u8  net_txpkt[1600];      /* tx scratch */

static u32 net_rd32(u64 b, u32 r) { return *(volatile u32 *)(b + r); }
static void net_wr32(u64 b, u32 r, u32 v) { *(volatile u32 *)(b + r) = v; }

static u32 net_ms(void) { return net_tsc_ms ? (u32)(nt_rdtsc() / net_tsc_ms) : 0; }

/* ---- Intel e1000 (82540EM / 82541 / 82545 / 82574L / 82583 … legacy descriptor path) ---- */
#define E1000_RX_N 32
#define E1000_TX_N 16
struct __attribute__((packed)) e1000_rxd { u64 addr; u16 len; u16 csum; u8 status; u8 err; u16 spec; };
struct __attribute__((packed)) e1000_txd { u64 addr; u16 len; u8 cso; u8 cmd; u8 status; u8 css; u16 spec; };
static struct e1000_rxd e1000_rx[E1000_RX_N] __attribute__((aligned(4096)));
static struct e1000_txd e1000_tx[E1000_TX_N] __attribute__((aligned(4096)));
static u8 e1000_rxbuf[E1000_RX_N][2048] __attribute__((aligned(16)));
static u8 e1000_txbuf[E1000_TX_N][1600] __attribute__((aligned(16)));
static u64 e1000_mmio;
static int e1000_rxcur, e1000_txcur;
static int e1000_ext;   /* 1 = e1000e extended RX descriptors (82574/I217/I219) */

/* Intel e1000e family device IDs (extended RX descriptor writeback at offset 8). */
static int e1000_is_ext(u16 did) {
    switch (did) {
    case 0x10D3: case 0x150C:                         /* 82574L, 82583V */
    case 0x153A: case 0x153B:                         /* I217-LM / I217-V */
    case 0x1559: case 0x155A:                         /* I218-LM / I218-V */
    case 0x15A0: case 0x15A1: case 0x15A2: case 0x15A3:
    case 0x15B8: case 0x15BC: case 0x15BD: case 0x15D6: case 0x15D8:
    case 0x15E0: case 0x15E1: case 0x15E2: case 0x15E3: case 0x15F4:
    case 0x0D4C: case 0x0D4D: case 0x0D4E: case 0x0D4F:  /* Comet Lake I219 LM10/11/12, V10/11/12 */
    case 0x0D53: case 0x0D55: case 0x0DC8:
    case 0x1A1D: case 0x1A1E: case 0x1A1F:
    case 0x550A: case 0x550B: case 0x550C: case 0x550D: case 0x550E: case 0x550F: case 0x5510: case 0x5511:
    case 0x57A0: case 0x57A1: case 0x57B3: case 0x57B4: case 0x57B7: case 0x57B8: case 0x57B9: case 0x57BA:
        return 1;
    default:
        return 0;
    }
}

static int e1000_init(u8 bus, u8 dev, u8 fn) {
    u32 bar = pci_rd(bus, dev, fn, 0x10) & ~0xFu;
    if (!bar) return 0;
    u16 did = (u16)(pci_rd(bus, dev, fn, 0x00) >> 16);
    e1000_ext = e1000_is_ext(did);
    pci_wr(bus, dev, fn, 0x04, pci_rd(bus, dev, fn, 0x04) | 0x6);   /* MEM + bus master */
    (void)mm_ensure_uncached((u64)bar, 0x20000ULL);
    e1000_mmio = bar;
    net_wr32(e1000_mmio, 0x00D8, 0xFFFFFFFFu);                      /* IMC: no interrupts */
    /* stop RX/TX before reprogramming rings (required by I219/e1000e) */
    net_wr32(e1000_mmio, 0x0100, 0); net_wr32(e1000_mmio, 0x0400, 0);
    for (volatile int i = 0; i < 200000; i++) __asm__ volatile("pause");
    net_wr32(e1000_mmio, 0x0000, net_rd32(e1000_mmio, 0x0000) | (1u << 26));
    for (volatile int i = 0; i < 1000000; i++) if (!(net_rd32(e1000_mmio, 0x0000) & (1u << 26))) break;
    net_wr32(e1000_mmio, 0x0000, (net_rd32(e1000_mmio, 0x0000) & ~(1u << 26)) | (1u << 6)); /* SLU: link up */
    net_wr32(e1000_mmio, 0x00D8, 0xFFFFFFFFu);
    u32 ral = net_rd32(e1000_mmio, 0x5400), rah = net_rd32(e1000_mmio, 0x5404);
    u16 ew[3] = {0,0,0};
    for (int i = 0; i < 3; i++) {
        net_wr32(e1000_mmio, 0x0014, (u32)((i << 8) | 1));
        for (volatile int w = 0; w < 100000; w++) { u32 v = net_rd32(e1000_mmio, 0x0014); if (v & 0x10) { ew[i] = (u16)(v >> 16); break; } }
    }
    if (ew[0] || ew[1] || ew[2]) {
        net_mac[0] = (u8)ew[0]; net_mac[1] = (u8)(ew[0] >> 8);
        net_mac[2] = (u8)ew[1]; net_mac[3] = (u8)(ew[1] >> 8);
        net_mac[4] = (u8)ew[2]; net_mac[5] = (u8)(ew[2] >> 8);
    } else if (ral || rah) {
        for (int i = 0; i < 6; i++) net_mac[i] = (u8)((i < 4 ? ral : rah) >> (8 * (i < 4 ? i : i - 4)));
    } else {
        net_mac[0] = 0x52; net_mac[1] = 0x54; net_mac[2] = 0x00; net_mac[3] = 0x12; net_mac[4] = 0x34; net_mac[5] = 0x56;
    }
    net_wr32(e1000_mmio, 0x5400, (u32)net_mac[0] | ((u32)net_mac[1] << 8) | ((u32)net_mac[2] << 16) | ((u32)net_mac[3] << 24));
    net_wr32(e1000_mmio, 0x5404, 0x80000000u | net_mac[4] | ((u32)net_mac[5] << 8));
    net_wr32(e1000_mmio, 0x0100, 0); net_wr32(e1000_mmio, 0x0400, 0);
    for (int i = 0; i < E1000_RX_N; i++) {
        e1000_rx[i].addr = (u64)(u64)e1000_rxbuf[i];
        e1000_rx[i].len = 0; e1000_rx[i].csum = 0; e1000_rx[i].status = 0; e1000_rx[i].err = 0; e1000_rx[i].spec = 0;
    }
    net_wr32(e1000_mmio, 0x2800, (u32)(u64)e1000_rx);
    net_wr32(e1000_mmio, 0x2804, (u32)((u64)e1000_rx >> 32));
    net_wr32(e1000_mmio, 0x2808, sizeof(e1000_rx));
    net_wr32(e1000_mmio, 0x2810, 0); net_wr32(e1000_mmio, 0x2818, E1000_RX_N - 1);
    e1000_rxcur = 0;
    if (e1000_ext) {
        /* Extended RX status mode used by e1000e (82574L / I217 / I218 / I219):
         * RFCTL.EXTEN = 0x5008 bit15 (0x8000); RXDCTL.ENABLE (bit25) */
        net_wr32(e1000_mmio, 0x5008, net_rd32(e1000_mmio, 0x5008) | 0x00008000u);
        net_wr32(e1000_mmio, 0x2828, (1u << 25) | (1u << 8) | 0x1Fu);
    }
    net_wr32(e1000_mmio, 0x0100, (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4) | (1u << 15) | (1u << 26));
    net_wr32(e1000_mmio, 0x2818, E1000_RX_N - 1);   /* kick RX tail after RCTL.EN */
    for (int i = 0; i < E1000_TX_N; i++) e1000_tx[i].status = 1;
    net_wr32(e1000_mmio, 0x3800, (u32)(u64)e1000_tx);
    net_wr32(e1000_mmio, 0x3804, (u32)((u64)e1000_tx >> 32));
    net_wr32(e1000_mmio, 0x3808, sizeof(e1000_tx));
    net_wr32(e1000_mmio, 0x3810, 0); net_wr32(e1000_mmio, 0x3818, 0);
    e1000_txcur = 0;
    if (e1000_ext) net_wr32(e1000_mmio, 0x3828, (1u << 25) | (1u << 8) | 0x1Fu);
    net_wr32(e1000_mmio, 0x0410, 0x0060200Au);
    net_wr32(e1000_mmio, 0x0400, (1u << 1) | (1u << 3) | (0x10u << 4) | (0x40u << 12) | (e1000_ext ? (1u << 24) : 0u));
    ser_s("E1000: did="); ser_h((u64)did); ser_s(" ext="); ser_h((u64)e1000_ext); ser_s("\\n");
    net_kind = NIC_E1000;
    return 1;
}
static int e1000_send(const u8 *p, int len) {
    if (len > 1514) return 0;
    for (int i = 0; i < E1000_TX_N; i++) {
        int t = (e1000_txcur + i) % E1000_TX_N;
        if (((volatile struct e1000_txd *)&e1000_tx[t])->status & 1) {
            for (int k = 0; k < len; k++) e1000_txbuf[t][k] = p[k];
            if (len < 60) { for (int k = len; k < 60; k++) e1000_txbuf[t][k] = 0; len = 60; }
            e1000_tx[t].addr = (u64)e1000_txbuf[t]; e1000_tx[t].len = (u16)len;
            e1000_tx[t].cmd = 0x0B; e1000_tx[t].status = 0;
            e1000_txcur = (t + 1) % E1000_TX_N;
            net_wr32(e1000_mmio, 0x3818, (u32)e1000_txcur);
            for (volatile int w = 0; w < 1000000 && !(((volatile struct e1000_txd *)&e1000_tx[t])->status & 1); w++) {}
            return 1;
        }
    }
    return 0;
}
static int e1000_recv(u8 *out, int *len) {
    volatile struct e1000_rxd *d = (volatile struct e1000_rxd *)&e1000_rx[e1000_rxcur];
    int n = 0;
    if (e1000_ext) {
        /* e1000e extended RX writeback: status_error at +8 (DD bit0, EOP bit1), length at +12 */
        volatile u32 *stp = (volatile u32 *)((volatile u8 *)d + 8);
        u32 st = *stp;
        if (!(st & 1u)) return 0;
        n = (int)(*(volatile u16 *)((volatile u8 *)d + 12));
        if (!(st & 2u)) n = 0;               /* not end of packet -> drop */
        if (st & 0x97000000u) n = 0;         /* CE|SE|SEQ|CXE|RXE frame errors are bits 24..31 */
        if (n > 1600) n = 1600;
        volatile u8 *src = (volatile u8 *)e1000_rxbuf[e1000_rxcur];
        for (int i = 0; i < n; i++) out[i] = src[i];
        /* hardware overwrote the whole descriptor; restore buffer address and clear status */
        for (int k = 0; k < 16; k++) ((volatile u8 *)d)[k] = 0;
        d->addr = (u64)e1000_rxbuf[e1000_rxcur];
    } else {
        if (!(d->status & 1)) return 0;
        n = d->len; if (n > 1600) n = 1600;
        if (d->err) n = 0;
        volatile u8 *src = (volatile u8 *)e1000_rxbuf[e1000_rxcur];
        for (int i = 0; i < n; i++) out[i] = src[i];
        d->status = 0; d->err = 0;
    }
    net_wr32(e1000_mmio, 0x2818, (u32)e1000_rxcur);
    e1000_rxcur = (e1000_rxcur + 1) % E1000_RX_N;
    *len = n; return n > 0;
}

/* ---- Realtek RTL8139 (10EC:8139, IO port) ---- */
static u16 r8139_io;
static u8  r8139_rxbuf[65536 + 16] __attribute__((aligned(16)));
static u8  r8139_txbuf[4][1600] __attribute__((aligned(16)));
static int r8139_rxoff, r8139_txcur;
static int r8139_init(u8 bus, u8 dev, u8 fn) {
    u32 bar = pci_rd(bus, dev, fn, 0x10);
    if (!(bar & 1)) return 0;
    r8139_io = (u16)(bar & ~3u);
    pci_wr(bus, dev, fn, 0x04, pci_rd(bus, dev, fn, 0x04) | 0x5);
    nt_o8(r8139_io + 0x37, 0x10); while (nt_i8(r8139_io + 0x37) & 0x10) {}
    for (int i = 0; i < 6; i++) net_mac[i] = nt_i8(r8139_io + i);
    nt_o8(r8139_io + 0x3C, 0);                       /* IMR */
    nt_o32(r8139_io + 0x30, (u32)(u64)r8139_rxbuf);  /* RBSTART */
    nt_o8(r8139_io + 0x44, 0x0F);                    /* RCR: AAP|AB|AM|APM, 8K+16 */
    nt_o8(r8139_io + 0x37, 0x0C);                    /* RE|TE */
    r8139_rxoff = 0; r8139_txcur = 0; net_kind = NIC_RTL8139;
    return 1;
}
static int r8139_send(const u8 *p, int len) {
    if (len > 1514) return 0;
    if (len < 60) len = 60;
    int t = r8139_txcur; r8139_txcur = (t + 1) & 3;
    for (int i = 0; i < len; i++) r8139_txbuf[t][i] = i < len ? p[i] : 0;
    nt_o32(r8139_io + 0x20 + t * 4, (u32)(u64)r8139_txbuf[t]);
    nt_o32(r8139_io + 0x10 + t * 4, (u32)len);
    for (volatile int w = 0; w < 1000000 && !(nt_i32(r8139_io + 0x10 + t * 4) & 0x8000); w++) {}
    return 1;
}
static int r8139_recv(u8 *out, int *len) {
    u16 isr = nt_i16(r8139_io + 0x3E);
    if (!(isr & 0x01)) return 0;
    nt_o16(r8139_io + 0x3E, 0x0001);              /* ack ROK */
    u8 *b = r8139_rxbuf + r8139_rxoff;
    u16 stat = *(u16 *)(b), n = *(u16 *)(b + 2);
    r8139_rxoff = (r8139_rxoff + n + 4 + 3) & ~3;
    if (r8139_rxoff >= 65536) r8139_rxoff -= 65536;
    u16 capr = (u16)(r8139_rxoff - 16);
    nt_o16(r8139_io + 0x38, capr);
    if (!(stat & 1) || n < 14 || n > 1600) return 0;
    for (int i = 0; i < n; i++) out[i] = b[i + 4];
    *len = n; return 1;
}

/* ---- Realtek RTL8168/8111/8101/8102/8105/8169 (RTL8x PCIe, MMIO BAR2) ---- */
#define R8169_RX_N 32
#define R8169_TX_N 16
struct __attribute__((packed)) rtl_desc { u64 addr; u32 opts1; u32 opts2; };
static struct rtl_desc r8169_rx[R8169_RX_N] __attribute__((aligned(256)));
static struct rtl_desc r8169_tx[R8169_TX_N] __attribute__((aligned(256)));
static u8 r8169_rxbuf[R8169_RX_N][2048] __attribute__((aligned(16)));
static u8 r8169_txbuf[R8169_TX_N][1600] __attribute__((aligned(16)));
static u64 r8169_mmio;
static int r8169_rxcur, r8169_txcur;
static int r8169_init(u8 bus, u8 dev, u8 fn) {
    u32 lo = pci_rd(bus, dev, fn, 0x18) & ~0xFu, hi = pci_rd(bus, dev, fn, 0x1C);
    u64 mm = (u64)lo | ((u64)hi << 32);
    if (!mm) { mm = pci_rd(bus, dev, fn, 0x10) & ~0xFu; }
    if (!mm) return 0;
    pci_wr(bus, dev, fn, 0x04, pci_rd(bus, dev, fn, 0x04) | 0x6);
    (void)mm_ensure_uncached(mm, 0x1000ULL);
    r8169_mmio = mm;
    for (int i = 0; i < 6; i++) net_mac[i] = *(volatile u8 *)(mm + i);
    net_wr32(mm, 0x37, 0x10); for (volatile int i = 0; i < 1000000 && (net_rd32(mm, 0x37) & 0x10); i++) {}
    net_wr32(mm, 0x50, 0xC0);                       /* unlock config */
    net_wr32(mm, 0x44, 0x0000000F);                 /* RxConfig: accept all */
    net_wr32(mm, 0x40, 0x03000700);                 /* TxConfig */
    net_wr32(mm, 0x3C, 0);                          /* IMR */
    for (int i = 0; i < R8169_RX_N; i++) { r8169_rx[i].addr = (u64)r8169_rxbuf[i]; r8169_rx[i].opts1 = (1u << 31) | ((i == R8169_RX_N - 1) ? (1u << 30) : 0) | (1536u << 16); r8169_rx[i].opts2 = 0; }
    net_wr32(mm, 0xE4, (u32)(u64)r8169_rx); net_wr32(mm, 0xE8, (u32)((u64)r8169_rx >> 32));
    for (int i = 0; i < R8169_TX_N; i++) { r8169_tx[i].addr = (u64)r8169_txbuf[i]; r8169_tx[i].opts1 = 0; r8169_tx[i].opts2 = 0; }
    net_wr32(mm, 0x20, (u32)(u64)r8169_tx); net_wr32(mm, 0x24, (u32)((u64)r8169_tx >> 32));
    net_wr32(mm, 0x50, 0x00);                       /* lock config */
    net_wr32(mm, 0x00, 0); net_wr32(mm, 0x02, 0);   /* clear intr status */
    net_wr32(mm, 0x37, 0x0D);                       /* BUFE|RE|TE */
    r8169_rxcur = 0; r8169_txcur = 0; net_kind = NIC_R8169;
    return 1;
}
static int r8169_send(const u8 *p, int len) {
    if (len > 1514) return 0;
    if (len < 60) len = 60;
    int t = r8169_txcur; r8169_txcur = (t + 1) % R8169_TX_N;
    for (int i = 0; i < len; i++) r8169_txbuf[t][i] = p[i];
    r8169_tx[t].opts2 = 0;
    r8169_tx[t].opts1 = (1u << 31) | (1u << 29) | (1u << 28) | (u32)len | (t == R8169_TX_N - 1 ? (1u << 30) : 0);
    net_wr32(r8169_mmio, 0x38, 0x40);               /* TxPoll */
    for (volatile int w = 0; w < 1000000 && (r8169_tx[t].opts1 & (1u << 31)); w++) {}
    return 1;
}
static int r8169_recv(u8 *out, int *len) {
    struct rtl_desc *d = &r8169_rx[r8169_rxcur];
    if (d->opts1 & (1u << 31)) return 0;
    int n = (int)(d->opts1 & 0x1FFF);
    if (n > 1600) n = 1600;
    for (int i = 0; i < n; i++) out[i] = r8169_rxbuf[r8169_rxcur][i];
    d->opts1 = (1u << 31) | ((r8169_rxcur == R8169_RX_N - 1) ? (1u << 30) : 0) | (1536u << 16);
    net_wr32(r8169_mmio, 0xDA, 0xFFF0);             /* let hardware refill ring */
    r8169_rxcur = (r8169_rxcur + 1) % R8169_RX_N;
    *len = n; return n > 0;
}

/* ---- generic driver wrappers ---- */
static int net_send(const u8 *p, int len) {
    if (net_kind == NIC_NONE) return 0;
    if (net_kind == NIC_E1000) return e1000_send(p, len);
    if (net_kind == NIC_RTL8139) return r8139_send(p, len);
    if (net_kind == NIC_R8169) return r8169_send(p, len);
    if (net_kind == NIC_USB) return usb_net_send(p, len);
    return 0;
}
static int net_hw_recv(u8 *out, int *len) {
    if (net_kind == NIC_E1000) return e1000_recv(out, len);
    if (net_kind == NIC_RTL8139) return r8139_recv(out, len);
    if (net_kind == NIC_R8169) return r8169_recv(out, len);
    if (net_kind == NIC_USB) return usb_net_recv(out, len);
    return 0;
}

/* ---- byte order / checksum ---- */
static u16 net_rd16(const u8 *p) { return (u16)((p[0] << 8) | p[1]); }
static void net_wr16(u8 *p, u16 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
static u32 net_rd32b(const u8 *p) { return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3]; }
static void net_wr32b(u8 *p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static u16 net_csum(const u8 *p, int n) {
    u32 s = 0;
    for (int i = 0; i + 1 < n; i += 2) s += net_rd16(p + i);
    if (n & 1) s += (u32)p[n - 1] << 8;
    while (s >> 16) s = (s & 0xFFFF) + (s >> 16);
    return (u16)~s;
}

/* ---- ARP cache ---- */
struct net_arp { u32 ip; u8 mac[6]; int ok; };
static struct net_arp arp_tbl[8];
static int arp_find(u32 ip, u8 *mac) {
    for (int i = 0; i < 8; i++) if (arp_tbl[i].ok && arp_tbl[i].ip == ip) { for (int k = 0; k < 6; k++) mac[k] = arp_tbl[i].mac[k]; return 1; }
    return 0;
}
static void arp_add(u32 ip, const u8 *mac) {
    int slot = 0;
    for (int i = 0; i < 8; i++) { if (arp_tbl[i].ok && arp_tbl[i].ip == ip) { slot = i; goto fill; } if (!arp_tbl[i].ok) { slot = i; break; } }
fill:
    arp_tbl[slot].ip = ip; arp_tbl[slot].ok = 1; for (int k = 0; k < 6; k++) arp_tbl[slot].mac[k] = mac[k];
}

static int ping_wait, ping_id, ping_seq, ping_got;
static u32 ping_from;
static void netstack_udp_input(u32 src, u32 dst, const u8 *ud, int ul);
static void netstack_tcp_input(u32 src, u32 dst, const u8 *ip, const u8 *th, int tl);
static void netstack_poll(void);
static int dhcp_state; static u32 dhcp_offer_ip, dhcp_srv, dhcp_mask, dhcp_gw, dhcp_dns;

static void net_send_arp_request(u32 ip) {
    u8 p[60]; for (int i = 0; i < 60; i++) p[i] = 0;
    for (int i = 0; i < 6; i++) { p[i] = 0xFF; p[6 + i] = net_mac[i]; }
    net_wr16(p + 12, 0x0806);
    net_wr16(p + 14, 1); net_wr16(p + 16, 0x0800); p[18] = 6; p[19] = 4; net_wr16(p + 20, 1);
    for (int i = 0; i < 6; i++) p[22 + i] = net_mac[i];
    net_wr32b(p + 28, net_ip); net_wr32b(p + 38, ip);
    net_send(p, 60);
}

static void net_rx_frame(const u8 *p, int n) {
    if (n < 14) return;
    u16 et = net_rd16(p + 12);
    if (et == 0x0806 && n >= 42) {
        u16 op = net_rd16(p + 20);
        const u8 *sm = p + 22; u32 sip = net_rd32b(p + 28), tip = net_rd32b(p + 38);
        arp_add(sip, sm);
        if (op == 1 && net_ip && tip == net_ip) {
            u8 r[60]; for (int i = 0; i < 60; i++) r[i] = 0;
            for (int i = 0; i < 6; i++) { r[i] = sm[i]; r[6 + i] = net_mac[i]; }
            net_wr16(r + 12, 0x0806); net_wr16(r + 14, 1); net_wr16(r + 16, 0x0800); r[18] = 6; r[19] = 4; net_wr16(r + 20, 2);
            for (int i = 0; i < 6; i++) r[22 + i] = net_mac[i];
            net_wr32b(r + 28, net_ip); net_wr32b(r + 38, sip);
            net_send(r, 60);
        }
        return;
    }
    if (et != 0x0800 || n < 34) return;
    int ihl = (p[14] & 15) * 4; if (ihl < 20 || 14 + ihl > n) return;
    u32 src = net_rd32b(p + 26), dst = net_rd32b(p + 30);
    u8 proto = p[23];
    if (proto == 1) {
        const u8 *ic = p + 14 + ihl; int icl = n - 14 - ihl;
        if (icl < 8) return;
        if (ic[0] == 0 && ping_wait && src == ping_from && net_rd16(ic + 4) == (u16)ping_id && net_rd16(ic + 6) == (u16)ping_seq) { ping_got = 1; return; }
        if (dst == net_ip && ic[0] == 8) {          /* answer incoming echo request */
            u8 r[1600]; int tot = 14 + ihl + icl; if (tot > 1500) tot = 1500;
            for (int i = 0; i < tot; i++) r[i] = 0;
            for (int i = 0; i < 6; i++) { r[i] = p[6 + i]; r[6 + i] = net_mac[i]; }
            net_wr16(r + 12, 0x0800);
            u8 *ip = r + 14; ip[0] = 0x45; ip[1] = 0; net_wr16(ip + 2, (u16)(ihl + icl)); ip[8] = 64; ip[9] = 1;
            for (int i = 0; i < 4; i++) { ip[12 + i] = p[30 + i]; ip[16 + i] = p[26 + i]; }
            net_wr16(ip + 10, net_csum(ip, ihl));
            for (int i = 0; i < icl; i++) ip[ihl + i] = ic[i];
            ip[ihl] = 0; net_wr16(ip + ihl + 2, 0); net_wr16(ip + ihl + 6, net_rd16(ip + ihl + 6) + 1);
            net_wr16(ip + ihl + 2, net_csum(ip + ihl, icl));
            net_send(r, tot); return;
        }
    } else if (proto == 17 && n >= 14 + ihl + 8) {
        const u8 *ud = p + 14 + ihl; int ul = n - 14 - ihl;
        int sp = net_rd16(ud), dp = net_rd16(ud + 2);
        const u8 *dh = ud + 8; int dl = ul - 8;
        if (sp == 67 && dp == 68 && dl >= 240 && dh[236] == 99 && dh[237] == 130 && dh[238] == 83 && dh[239] == 99) {
            u8 op = dh[0]; u32 yi = net_rd32b(dh + 16);
            u8 msgtype = 0;
            for (int o = 240; o + 1 < dl;) {
                u8 c = dh[o]; if (c == 0) { o++; continue; } if (c == 255) break;
                int l = dh[o + 1]; if (o + 2 + l > dl) break;
                if (c == 53 && l >= 1) msgtype = dh[o + 2];
                else if (c == 1 && l >= 4) dhcp_mask = net_rd32b(dh + o + 2);
                else if (c == 3 && l >= 4) dhcp_gw = net_rd32b(dh + o + 2);
                else if (c == 6 && l >= 4) dhcp_dns = net_rd32b(dh + o + 2);
                else if (c == 54 && l >= 4) dhcp_srv = net_rd32b(dh + o + 2);
                o += 2 + l;
            }
            if (op == 2 && msgtype == 2 && dhcp_state == 1) { dhcp_offer_ip = yi; dhcp_state = 2; }
            else if (op == 2 && msgtype == 5 && dhcp_state == 3) { if (yi) net_ip = yi; dhcp_state = 4; }
        }
        netstack_udp_input(src, dst, ud, ul);
    } else if (proto == 6 && n >= 14 + ihl + 20 && dst == net_ip) {
        netstack_tcp_input(src, dst, p + 14, p + 14 + ihl, n - 14 - ihl);
    }
}

static int net_poll(void) {
    int got = 0, len = 0, budget = 128;
    while (budget-- > 0 && net_hw_recv(net_pkt, &len)) { net_rx_frame(net_pkt, len); got = 1; len = 0; }
    netstack_poll();
    return got;
}

static void net_send_dhcp(int msg) {
    u8 p[400]; for (int i = 0; i < 400; i++) p[i] = 0;
    for (int i = 0; i < 6; i++) p[i] = 0xFF;
    for (int i = 0; i < 6; i++) p[6 + i] = net_mac[i];
    net_wr16(p + 12, 0x0800);
    u8 *ip = p + 14; ip[0] = 0x45; net_wr16(ip + 2, (u16)(20 + 8 + 300)); ip[8] = 64; ip[9] = 17;
    net_wr32b(ip + 12, msg == 3 ? net_ip : 0); net_wr32b(ip + 16, 0xFFFFFFFFu);
    net_wr16(ip + 10, net_csum(ip, 20));
    u8 *ud = ip + 20; net_wr16(ud, 68); net_wr16(ud + 2, 67); net_wr16(ud + 4, 308);
    u8 *dh = ud + 8; dh[0] = 1; dh[1] = 1; dh[2] = 6; net_wr32b(dh + 4, 0x12345678u); net_wr32b(dh + 8, 0); dh[10] = 0x80; /* broadcast flag */
    net_wr32b(dh + 12, 0); net_wr32b(dh + 16, 0);
    for (int i = 0; i < 6; i++) dh[28 + i] = net_mac[i];
    dh[236] = 99; dh[237] = 130; dh[238] = 83; dh[239] = 99;
    int o = 240; dh[o++] = 53; dh[o++] = 1; dh[o++] = (u8)msg;
    dh[o++] = 55; dh[o++] = 3; dh[o++] = 1; dh[o++] = 3; dh[o++] = 6;
    if (msg == 3) { dh[o++] = 50; dh[o++] = 4; net_wr32b(dh + o, dhcp_offer_ip); o += 4; }
    dh[o++] = 12; dh[o++] = 4; dh[o++] = 'w'; dh[o++] = 'c'; dh[o++] = 't'; dh[o++] = '0';
    if (msg == 3 && dhcp_srv) { dh[o++] = 54; dh[o++] = 4; net_wr32b(dh + o, dhcp_srv); o += 4; }
    dh[o++] = 255;
    net_send(p, 14 + 20 + 8 + 300);
}

static int net_dhcp(void) {
    dhcp_state = 1; dhcp_srv = 0; dhcp_mask = 0; dhcp_gw = 0; dhcp_dns = 0;
    net_send_dhcp(1);
    if (net_kind == NIC_E1000) { ser_s("TX tdh="); ser_h(net_rd32(e1000_mmio, 0x3810)); ser_s(" tdt="); ser_h(net_rd32(e1000_mmio, 0x3818)); ser_s(" st="); ser_h(e1000_tx[0].status); ser_s(" rdh="); ser_h(net_rd32(e1000_mmio, 0x2810)); ser_s(" rdt="); ser_h(net_rd32(e1000_mmio, 0x2818)); ser_s(" rdl="); ser_h(net_rd32(e1000_mmio, 0x2808)); ser_s(" rst="); ser_h(e1000_rx[0].status); ser_s(" rctl="); ser_h(net_rd32(e1000_mmio, 0x0100)); ser_s(" status="); ser_h(net_rd32(e1000_mmio, 0x0008)); ser_s(" rdbal="); ser_h(net_rd32(e1000_mmio, 0x2800)); ser_s(" rdlen="); ser_h(net_rd32(e1000_mmio, 0x2808)); ser_s(" d0="); ser_h(e1000_rx[0].addr); ser_s(" icr="); ser_h(net_rd32(e1000_mmio, 0x00C0)); ser_s("\\n"); }
    u32 t0 = net_ms(), last = t0; int polls = 0;
    while (net_ms() - t0 < 4000) {
        net_poll(); polls++;
        if (dhcp_state == 2) { dhcp_state = 3; net_send_dhcp(3); last = net_ms(); }
        if (dhcp_state == 4) {
            if (dhcp_mask) net_mask = dhcp_mask; net_gw = dhcp_gw; net_dns = dhcp_dns;
            net_up = 1; return 1;
        }
        if (dhcp_state == 1 && net_ms() - last > 500) { net_send_dhcp(1); last = net_ms(); }
    }
    ser_s("DHCP end state="); ser_h((u64)dhcp_state); ser_s(" polls="); ser_h((u64)polls); ser_s(" elapsed="); ser_h(net_ms() - t0);
    if (net_kind == NIC_E1000) { ser_s(" rx0="); ser_h(e1000_rx[0].status); ser_s(" tdt="); ser_h(net_rd32(e1000_mmio, 0x3818)); ser_s(" tdh="); ser_h(net_rd32(e1000_mmio, 0x3810)); ser_s(" txst="); ser_h(e1000_tx[0].status); }
    ser_s("\\n");
    dhcp_state = 0; return 0;
}

static void net_set_ip(u32 ip, u32 mask, u32 gw) { net_ip = ip; net_mask = mask; net_gw = gw; net_up = 1; }

static void net_init(void) {
    /* TSC calendar: reuse boot_time_init() calibration (avoids PIT channel 2 quirks). */
    net_tsc_ms = boot_tsc_hz ? (u32)(boot_tsc_hz / 1000ULL) : 2500000u;
    if (!net_tsc_ms) net_tsc_ms = 2500000u;
    /* USB Ethernet NICs first (RTL8152/8153/8156, ASIX, CDC ECM) */
    int setup = 0;
    int uk = 0; u8 umac[6];
    if (usb_net_present(&uk, umac)) {
        net_kind = NIC_USB;
        for (int i = 0; i < 6; i++) net_mac[i] = umac[i];
        setup = 1;
        ser_s("USB-NET selected kind="); ser_h((u64)uk); ser_s("\\n");
    }
    /* scan PCI for supported Ethernet controllers */
    for (int bus = 0; bus < 8 && !setup; bus++)
        for (int dev = 0; dev < 32 && !setup; dev++) {
            u32 id = pci_rd((u8)bus, (u8)dev, 0, 0); if (id == 0xFFFFFFFFu) continue;
            u16 ven = (u16)id, dvc = (u16)(id >> 16);
            int cls = (int)((pci_rd((u8)bus, (u8)dev, 0, 8) >> 24) & 0xFF);
            if (cls != 2) continue;
            if (ven == 0x8086) {
                if (e1000_init((u8)bus, (u8)dev, 0)) setup = 1;   /* 82540EM/82541/82545/82574L/82583/I217/I219 best effort */
            } else if (ven == 0x10EC) {
                if (dvc == 0x8139) { if (r8139_init((u8)bus, (u8)dev, 0)) setup = 1; }
                else if (r8169_init((u8)bus, (u8)dev, 0)) setup = 1;  /* 8168/8111/8101/8102/8105/8125/8169 */
            }
        }
    if (!setup) { net_kind = NIC_NONE; net_up = 0; return; }
    net_up = 0;
    net_dhcp();
    ser_s("NET kind="); ser_h((u64)net_kind); ser_s(" mac="); ser_h(((u64)net_mac[0] << 40) | ((u64)net_mac[1] << 32) | (net_mac[2] << 24) | (net_mac[3] << 16) | (net_mac[4] << 8) | net_mac[5]); ser_s(" ip="); ser_h(net_ip); ser_s(" gw="); ser_h(net_gw); ser_s(" tscms="); ser_h(net_tsc_ms); ser_s(" dhcp="); ser_h((u64)dhcp_state); ser_s("\\n");
}

/* ping by IPv4 (network byte order in u32); returns RTT ms or -1 */
static u32 net_now_ms(void) { return net_ms(); }
static int net_ping_once(u32 dst, int id, int seq) {
    u8 mac[6];
    if (!net_ip) return -1;
    u32 nh = (net_gw && net_mask && (((dst ^ net_ip) & net_mask) != 0)) ? net_gw : dst;
    if (!arp_find(nh, mac)) {
        net_send_arp_request(nh);
        u32 t0 = net_ms(); int tries = 0;
        while (net_ms() - t0 < 1500) { net_poll(); if (arp_find(nh, mac)) break; if (tries++ == 2000) { net_send_arp_request(nh); tries = 0; } }
        if (!arp_find(nh, mac)) return -1;
    }
    ping_id = id; ping_seq = seq; ping_from = dst; ping_got = 0; ping_wait = 1;
    u8 p[60]; for (int i = 0; i < 60; i++) p[i] = 0;
    for (int i = 0; i < 6; i++) { p[i] = mac[i]; p[6 + i] = net_mac[i]; }
    net_wr16(p + 12, 0x0800);
    u8 *ip = p + 14; ip[0] = 0x45; net_wr16(ip + 2, 28 + 32); ip[8] = 64; ip[9] = 1;
    net_wr32b(ip + 12, net_ip); net_wr32b(ip + 16, dst); net_wr16(ip + 10, net_csum(ip, 20));
    u8 *ic = ip + 20; ic[0] = 8; ic[1] = 0; net_wr16(ic + 4, (u16)id); net_wr16(ic + 6, (u16)seq);
    for (int i = 0; i < 32; i++) ic[8 + i] = (u8)('a' + i % 26);
    net_wr16(ic + 2, net_csum(ic, 40));
    u32 t0 = net_ms();
    net_send(p, 60);
    while (net_ms() - t0 < 1500) { net_poll(); if (ping_got) { ping_wait = 0; return (int)(net_ms() - t0); } }
    ping_wait = 0; return -1;
}

#endif