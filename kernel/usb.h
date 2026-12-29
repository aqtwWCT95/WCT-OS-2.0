/* WCT-OS 2.0 USB input stack:
 *   - PCI/PCIe xHCI controller bring-up (polling, no interrupts required)
 *   - Root-port reset, slot/device/endpoint configuration
 *   - USB HID boot keyboard + boot mouse (incl. composite keyboard+mouse receivers)
 * PS/2 8042 handling stays in kernel.c / mouse.h as fallback for legacy machines.
 */
#ifndef WCT_USB_H
#define WCT_USB_H

#define XH_MAX_SLOTS  64
#define XH_MAX_HID    8
#define XH_CMD_N      256
#define XH_ER_N       256
#define XH_EP0_N      128
#define XH_HID_N      64

typedef struct { u32 *buf; int n, tail; u32 cycle; } XhRing;

static u64 xh_mmio;
static volatile u8 *xh_cap, *xh_op, *xh_rt;
static u64 xh_db;
static int xh_ports, xh_ready;
static int xh_csz = 32;          /* xHCI context size: 32 or 64 bytes (HCCPARAMS1.CSZ) */
static u8  xh_port_st[256];      /* root port state: 0 empty, 1 enumerated, 2 retry, 3 give up */
static u8  xh_port_tries[256];
static u64 xh_port_try[256];
static u64 xh_scan_next;
static int xh_scan_p;
static int xh_dbg_ccs, xh_dbg_fail, xh_dbg_last_err;
static int xh_dbg_rstfail, xh_dbg_enumfail, xh_dbg_stage, xh_dbg_ctl, xh_dbg_eval, xh_dbg_speed;
static int xh_last_final;   /* device class unsupported: never reset this port again */

static u32 xh_cmd_ring[XH_CMD_N * 4] __attribute__((aligned(64)));
static u32 xh_er_ring[XH_ER_N * 4] __attribute__((aligned(64)));
static u64 xh_erst[2] __attribute__((aligned(64)));
static u64 xh_dcbaa[256] __attribute__((aligned(64)));
static u8  xh_devctx[XH_MAX_SLOTS][2048] __attribute__((aligned(64)));
static u8  xh_inctx[4096] __attribute__((aligned(64)));
static u32 xh_ep0_ring_mem[XH_MAX_SLOTS][XH_EP0_N * 4] __attribute__((aligned(64)));
static u32 xh_hid_ring_mem[XH_MAX_HID][XH_HID_N * 4] __attribute__((aligned(64)));
static u8  xh_sp_pages[128][4096] __attribute__((aligned(4096)));
static u64 xh_sp_array[128] __attribute__((aligned(64)));

static XhRing xh_cmdr;
static XhRing xh_ep0_rings[XH_MAX_SLOTS];
static int xh_er_idx;
static u32 xh_er_cycle = 1;

struct XhHid {
    int used, type;              /* 1 keyboard, 2 mouse */
    int seen;
    int slot, dci, ep_num, maxpkt, interval, iface;
    XhRing ring;
    u8 buf[64];
    int armed;
    u8 prev_keys[6];
};
static struct XhHid xh_hid[XH_MAX_HID];
static int xh_hid_n;

/* USB Bulk-Only Transport mass storage (boot USB stick WCTSTORE persistence) */
#define XH_MAX_BOT 4
struct XhBot {
    int used, slot, iface;
    int dci_in, dci_out, ep_in, ep_out, maxin, maxout;
    int online, probed;
    u64 blocks;
    XhRing in, out;
};
static struct XhBot xh_bot[XH_MAX_BOT];
static int xh_bot_n;
static u32 xh_bot_in_mem[XH_MAX_BOT][64 * 4] __attribute__((aligned(64)));
static u32 xh_bot_out_mem[XH_MAX_BOT][64 * 4] __attribute__((aligned(64)));
static u8 xh_bot_cbw[32] __attribute__((aligned(32)));
static u8 xh_bot_csw[32] __attribute__((aligned(32)));
static u8 xh_bot_tmp[64] __attribute__((aligned(64)));
static u8 xh_bot_bounce[32768] __attribute__((aligned(4096)));
static u32 xh_bot_tag = 1;

/* USB Ethernet NICs: CDC ECM (QEMU usb-net), Realtek RTL8152/8153/8156,
 * ASIX AX88772/AX88179.  Bulk endpoints; frames are polled from net_poll(). */
#define XH_MAX_NET 2
#define XH_NET_RING_N 16
struct XhNet {
    int used, slot, kind, iface;
    int dci_in, dci_out, maxin, maxout;
    XhRing in, out;
    int rx_armed, rx_act;   /* rx_armed: 0 idle, 1 armed, 2 completed by event poll */
    u8 mac[6];
    u8 rxbuf[2048] __attribute__((aligned(64)));
    u8 txbuf[2048] __attribute__((aligned(64)));
};
static struct XhNet xh_net[XH_MAX_NET];
static int xh_net_n;
static u32 xh_net_in_mem[XH_MAX_NET][XH_NET_RING_N * 4] __attribute__((aligned(64)));
static u32 xh_net_out_mem[XH_MAX_NET][XH_NET_RING_N * 4] __attribute__((aligned(64)));
static u8 xh_net_rxout[2048];
static int xh_net_rxout_len;

static inline u32 xh_r32(u64 a) { return *(volatile u32 *)a; }
static inline void xh_w32(u64 a, u32 v) { *(volatile u32 *)a = v; }
static inline void xh_w64(u64 a, u64 v) { *(volatile u64 *)a = v; __asm__ volatile("mfence":::"memory"); }
static inline u64 xh_r64(u64 a) { return *(volatile u64 *)a; }

/* ---- boot timing: TSC calibrated by PIT channel 0 mode 2 (10 ms period) ----
 * Old code used PIT channel 2 OUT2 polling; on many modern UEFI boards that
 * output is not routed/keeps gating, turning every 1 ms delay into tens of
 * millions of port reads (very long black screen). PIT ch0 is always running
 * and is re-programmed to 100 Hz by the scheduler later anyway. */
static u64 boot_tsc_hz;
static inline u64 boot_rdtsc(void) { u32 lo, hi; __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi)); return ((u64)hi << 32) | lo; }
static inline u16 boot_pit_ch0(void) {
    outb(0x43, 0x00);                         /* latch channel 0 */
    u8 lo = inb(0x40), hi = inb(0x40);
    return (u16)lo | ((u16)hi << 8);
}
static void boot_time_init(void) {
    boot_tsc_hz = 0;
    outb(0x43, 0x34);                         /* ch0, lobyte/hibyte, mode 2, 1.193182 MHz */
    outb(0x40, 11932 & 0xFF);
    outb(0x40, (11932 >> 8) & 0xFF);
    u16 prev = boot_pit_ch0();
    u64 t0 = boot_rdtsc();
    int wraps = 0;
    for (u32 g = 0; g < 200000000u && wraps < 2; g++) {
        u16 c = boot_pit_ch0();
        if (c > (u16)(prev + 1000u)) wraps++;
        prev = c;
    }
    u64 t1 = boot_rdtsc();
    if (wraps >= 2 && t1 > t0) boot_tsc_hz = (t1 - t0) * 50ULL;   /* two 10 ms wraps */
    if (boot_tsc_hz < 100000000ULL || boot_tsc_hz > 20000000000ULL) boot_tsc_hz = 2500000000ULL;
    ser_s("TIME: tsc="); ser_h(boot_tsc_hz); ser_s("Hz\\n");
}
static void xh_delay_ms(u32 ms) {
    if (!boot_tsc_hz) boot_time_init();
    if (!ms) return;
    u64 ticks = (boot_tsc_hz / 1000ULL) * (u64)ms;
    u64 t0 = boot_rdtsc();
    while (boot_rdtsc() - t0 < ticks) __asm__ volatile("pause");
}
static inline int xh_timeout(u64 t0, u32 ms) {
    if (!boot_tsc_hz) boot_time_init();
    return boot_rdtsc() - t0 >= (boot_tsc_hz / 1000ULL) * (u64)ms;
}
static void xh_cat_str(char *out, int *n, const char *s, int cap) {
    while (*s && *n < cap - 1) out[(*n)++] = *s++;
    out[*n] = 0;
}
static void xh_cat_u32(char *out, int *n, const char *pre, u32 v, int cap) {
    xh_cat_str(out, n, pre, cap);
    char t[12]; int k = 0;
    if (!v) t[k++] = '0';
    while (v && k < 11) { t[k++] = (char)('0' + v % 10); v /= 10; }
    while (k > 0 && *n < cap - 1) out[(*n)++] = t[--k];
    out[*n] = 0;
}

/* Context helpers: CSZ=0 -> 32-byte contexts, CSZ=1 -> 64-byte contexts.
 * Input context: [Input Ctrl][Slot][EP0][EP1...] (slot is at context #1).
 * Output device context: [Slot][EP0][EP1...] (EP dci is at context #dci). */
static inline u8 *xh_in_slot(void) { return xh_inctx + xh_csz; }
static inline u8 *xh_in_ep(int dci) { return xh_inctx + (u64)xh_csz * (u64)(1 + dci); }
static inline u8 *xh_out_ep(int slot, int dci) { return xh_devctx[slot - 1] + (u64)xh_csz * (u64)dci; }

static void xh_ring_init(XhRing *r, u32 *buf, int n) {
    k_memset(buf, 0, (u64)n * 16);
    r->buf = buf; r->n = n; r->tail = 0; r->cycle = 1;
}
static void xh_ring_push(XhRing *r, u32 d0, u32 d1, u32 d2, u32 d3) {
    if (r->tail >= r->n - 1) {
        /* Link TRB back to the start of the ring, toggle consumer/producer cycle */
        u32 *l = r->buf + (r->n - 1) * 4;
        l[0] = (u32)(u64)r->buf; l[1] = (u32)((u64)r->buf >> 32); l[2] = 0;
        l[3] = (6u << 10) | (1u << 1) | r->cycle;
        r->tail = 0; r->cycle ^= 1;
    }
    u32 *t = r->buf + r->tail * 4;
    t[0] = d0; t[1] = d1; t[2] = d2; t[3] = (d3 & ~1u) | r->cycle;
    r->tail++;
}

/* Consume one event TRB if available. Returns 1 and fills ev[4] (dwords). */
static int xh_event_next(u32 ev[4]) {
    if (!xh_ready) return 0;
    for (int guard = 0; guard < 4; guard++) {
        volatile u32 *t = &xh_er_ring[xh_er_idx * 4];
        if ((t[3] & 1u) != xh_er_cycle) return 0;
        __asm__ volatile("":::"memory");
        ev[0] = t[0]; ev[1] = t[1]; ev[2] = t[2]; ev[3] = t[3];
        __asm__ volatile("":::"memory");
        xh_er_idx++;
        if (xh_er_idx >= XH_ER_N) { xh_er_idx = 0; xh_er_cycle ^= 1; }
        u64 deq = (u64)&xh_er_ring[xh_er_idx * 4];
        xh_w64((u64)xh_rt + 0x38, deq | 8u);   /* interrupter 0 ERDP, clear EHB */
        return 1;
    }
    return 0;
}
/* If a transfer event belongs to a USB NIC bulk-IN poll, stash its length so
 * other synchronous xHCI waits don't swallow the completion. */
static int xh_net_event(const u32 ev[4]) {
    int et = (int)((ev[3] >> 10) & 0x3F);
    if (et != 32) return 0;
    int es = (int)((ev[3] >> 24) & 0xFF);
    int ep = (int)((ev[3] >> 16) & 0x1F);
    for (int i = 0; i < xh_net_n; i++) {
        if (xh_net[i].used && xh_net[i].slot == es && xh_net[i].dci_in == ep) {
            int code = (int)((ev[2] >> 24) & 0xFF);
            int resid = (int)(ev[2] & 0xFFFFFF);
            xh_net[i].rx_act = (code == 1 || code == 13) ? (2048 - resid) : -1;
            xh_net[i].rx_armed = 2;
            return 1;
        }
    }
    return 0;
}
static void xh_handle_xfer_event(const u32 ev[4]);
static int xh_cmd_wait(u32 d0, u32 d1, u32 d2, u32 d3, u32 *out_slot) {
    xh_ring_push(&xh_cmdr, d0, d1, d2, d3);
    __asm__ volatile("mfence":::"memory");
    xh_w32((u64)xh_db, 0);
    u64 t0 = boot_rdtsc();
    while (!xh_timeout(t0, 3000)) {
        u32 ev[4];
        while (xh_event_next(ev)) {
            int et = (int)((ev[3] >> 10) & 0x3F);
            if (et == 33) {
                int code = (int)((ev[2] >> 24) & 0xFF);
                if (out_slot) *out_slot = (ev[3] >> 24) & 0xFF;
                return code;
            }
            if (et == 32) { if (!xh_net_event(ev)) xh_handle_xfer_event(ev); }   /* keep armed endpoints alive */
        }
        __asm__ volatile("pause");
    }
    ser_s("USB: command timeout type="); ser_h((u64)d3); ser_s("\n");
    return -1;
}
static int xh_cmd(u32 type, u32 slot, u64 param, u32 *out_slot) {
    return xh_cmd_wait((u32)param, (u32)(param >> 32), 0, (type << 10) | ((slot & 0xFF) << 24), out_slot);
}

static void xh_zero_inctx(void) { k_memset(xh_inctx, 0, sizeof(xh_inctx)); }
static void xh_build_slot_ctx_ex(u32 speed, u32 port, u32 ctx_entries, int from_devctx, int slot,
                                 u32 route, int parent_slot, int parent_port, int is_hub) {
    u8 *sc = xh_in_slot();
    if (from_devctx && slot >= 1 && slot <= XH_MAX_SLOTS) k_memcpy(sc, xh_devctx[slot - 1], (u64)xh_csz);
    else k_memset(sc, 0, (u64)xh_csz);
    u32 di = (u32)sc[0] | ((u32)sc[1] << 8) | ((u32)sc[2] << 16) | ((u32)sc[3] << 24);
    if (!from_devctx) {
        di &= ~0xFFFFFu; di |= (route & 0xFFFFFu);          /* Route String [19:0] */
        di &= ~(1u << 25);
        if (is_hub) di |= (1u << 25);                      /* Multi-TT for hubs */
        di &= ~(1u << 26);
        if (is_hub) di |= (1u << 26);                      /* HuB flag */
    }
    di &= ~(0x1Fu << 27);
    di |= (ctx_entries & 0x1F) << 27;
    di &= ~(0xFu << 20);
    di |= (speed & 0xF) << 20;
    *(u32 *)sc = di;
    u32 di2 = (u32)sc[4] | ((u32)sc[5] << 8) | ((u32)sc[6] << 16) | ((u32)sc[7] << 24);
    di2 = (di2 & ~(0xFFu << 16)) | ((port & 0xFF) << 16); /* Root Hub Port Number [23:16] */
    *(u32 *)(sc + 4) = di2;
    if (!from_devctx) {
        /* DWORD2: Parent Hub Slot ID [7:0], Parent Port Number [15:8] (zero for root devices) */
        *(u32 *)(sc + 8) = ((u32)(parent_slot & 0xFF)) | (((u32)(parent_port & 0xFF)) << 8);
    }
}
static void xh_build_slot_ctx(u32 speed, u32 port, u32 ctx_entries, int from_devctx, int slot) {
    xh_build_slot_ctx_ex(speed, port, ctx_entries, from_devctx, slot, 0, 0, 0, 0);
}
static void xh_ep0_ctx(u8 *ep, u32 maxpkt, u64 deq, u32 interval) {
    *(u32 *)(ep + 0) = (interval & 0xFF) << 16;
    *(u32 *)(ep + 4) = (4u << 3) | (3u << 1) | ((maxpkt & 0x7FFu) << 16);  /* Control endpoint */
    *(u32 *)(ep + 8) = (u32)deq; *(u32 *)(ep + 12) = (u32)(deq >> 32);
    *(u32 *)(ep + 16) = maxpkt;
}
static void xh_ep_ctx_type(u8 *ep, u32 maxpkt, u64 deq, u32 interval, u32 type) {
    *(u32 *)(ep + 0) = (interval & 0xFF) << 16;
    *(u32 *)(ep + 4) = (type << 3) | (3u << 1) | ((maxpkt & 0x7FFu) << 16);
    *(u32 *)(ep + 8) = (u32)deq; *(u32 *)(ep + 12) = (u32)(deq >> 32);
    *(u32 *)(ep + 16) = maxpkt;
}
static void xh_int_ep_ctx(u8 *ep, u32 dci, u32 maxpkt, u64 deq, u32 interval, int type, int ss) {
    (void)dci; (void)type;
    xh_ep_ctx_type(ep, maxpkt, deq, interval, 7);   /* Interrupt IN */
    /* tx_info: Average TRB Length; for SuperSpeed interrupt also Max ESIT Payload Lo */
    *(u32 *)(ep + 16) = (maxpkt & 0xFFFFu) | (ss ? ((maxpkt & 0xFFFFu) << 16) : 0u);
}

/* old PIT channel-2 delay removed; xh_delay_ms is TSC based (see top of file) */

/* Linux xhci_port_state_to_neutral(): preserve RO bits (CCS, OCA, speed,
 * device removable) and RWS bits (PLS, PP, PIC, wake enables).  In particular
 * PLS must NOT be cleared: a connected USB2 port is typically in RxDetect(5)
 * and writing PLS=U0 before Port Reset wedges the link on Intel PCH xHCs. */
#define XH_NEUTRAL_MASK ((1u<<0)|(1u<<3)|(0xFu<<10)|(1u<<30)|(0xFu<<5)|(1u<<9)|(3u<<14)|(7u<<25))
static int xh_port_reset(int port, u32 *speed) {
    u64 reg = (u64)xh_op + 0x400 + (u64)(port - 1) * 0x10;
    const u32 chg = (1u << 17) | (1u << 18) | (1u << 19) | (1u << 20) |
                    (1u << 21) | (1u << 22) | (1u << 23);
    for (int attempt = 0; attempt < 4; attempt++) {
        u32 v = xh_r32(reg);
        if (!(v & 1u)) { xh_dbg_stage = 13; return 0; }
        /* Linux xhci-hub.c: make sure the port is powered before resetting.
         * If PPC=1 and PP was off, power it, wait for the PHY, then re-read. */
        if (!(v & (1u << 9))) {
            xh_w32(reg, (v & XH_NEUTRAL_MASK) | (1u << 9) | chg);
            xh_delay_ms(80);
            v = xh_r32(reg);
            if (!(v & 1u)) return 0;
        }
        /* Clear stale change bits first, then give the debounce state machine
         * a moment before requesting reset. */
        xh_w32(reg, (v & XH_NEUTRAL_MASK) | (1u << 9) | chg);
        xh_delay_ms(10);
        v = xh_r32(reg);
        if (!(v & 1u)) return 0;
        /* Request Port Reset.  Do not clear change bits in this write: some
         * Intel PCH xHCs ignore PR when RW1C bits are mixed in the same write. */
        xh_w32(reg, (v & XH_NEUTRAL_MASK) | (1u << 9) | (1u << 4));
        u64 t0 = boot_rdtsc();
        int pr_ok = 0;
        while (!xh_timeout(t0, 2000)) {
            v = xh_r32(reg);
            if (!(v & (1u << 4))) { pr_ok = 1; break; }
            __asm__ volatile("pause");
        }
        if (!pr_ok) {
            xh_dbg_stage = 10;
            ser_s("USB: port "); ser_h((u64)port); ser_s(" PR timeout psc="); ser_h((u64)v); ser_s("\n");
            xh_delay_ms(100);
            continue;
        }
        /* Wait for PED; full/low-speed devices can take a while to enable. */
        t0 = boot_rdtsc();
        for (;;) {
            v = xh_r32(reg);
            if (v & 2u) break;
            if (!(v & 1u)) break;                 /* device vanished during reset */
            if (xh_timeout(t0, 1500)) break;
            __asm__ volatile("pause");
        }
        /* Clear reset/connect change bits, keep port powered. */
        xh_w32(reg, (v & XH_NEUTRAL_MASK) | (1u << 9) | chg);
        if ((v & 2u) && (v & 1u)) {
            *speed = (v >> 10) & 0xF;
            if (*speed == 0) {
                xh_dbg_stage = 12;
                ser_s("USB: port "); ser_h((u64)port); ser_s(" bad speed psc="); ser_h((u64)v); ser_s("\n");
                xh_delay_ms(50);
                continue;
            }
            /* USB2 reset recovery is 10ms min; USB3 needs 100ms. */
            xh_delay_ms(*speed == 4 ? 120 : 40);
            return 1;
        }
        xh_dbg_stage = 11;
        ser_s("USB: port "); ser_h((u64)port); ser_s(" PED timeout psc="); ser_h((u64)v); ser_s("\n");
        xh_delay_ms(100);
    }
    return 0;
}

static int xh_control(int slot, u8 reqtype, u8 req, u16 val, u16 idx, void *buf, int len, int dir_in) {
    if (slot < 1 || slot > XH_MAX_SLOTS) return 0;
    xh_dbg_ctl = 0;
    XhRing *ring = &xh_ep0_rings[slot - 1];
    if (!ring->buf) return 0;
    u32 trt = len == 0 ? 0 : (dir_in ? 3u : 2u);
    u32 setup0 = (u32)reqtype | ((u32)req << 8) | ((u32)val << 16);
    u32 setup1 = (u32)idx | ((u32)len << 16);
    /* Exact Linux xhci_queue_ctrl_tx() flags:
     * - Setup: Setup type + IDT + TRT, NO Chain bit.
     * - Data: Data type + ISP (IN, interrupt-on-short-packet) + DIR_IN,
     *   NO Chain bit (xHC 1.0 knows a control TD has setup/data/status).
     * - Status: Status type + IOC, direction opposite to data stage.
     * Intel PCH xHCs can silently swallow the TD if Chain is set on
     * Setup/Data, which showed up as the 2nd control transfer timing out. */
    xh_ring_push(ring, setup0, setup1, 8,
                 (2u << 10) | (1u << 6) | (trt << 16));   /* Setup, IDT */
    if (len > 0) {
        u64 a = (u64)buf;
        xh_ring_push(ring, (u32)a, (u32)(a >> 32), (u32)len,
                     (3u << 10) | (1u << 2) | (dir_in ? (1u << 16) : 0u)); /* Data, ISP */
    }
    xh_ring_push(ring, 0, 0, 0,
                 (4u << 10) | (1u << 5) | (dir_in ? 0u : (1u << 16)));     /* Status, IOC */
    __asm__ volatile("mfence":::"memory");
    xh_w32((u64)xh_db + 4 * slot, 1);   /* DCI 1 = EP0 */
    u64 t0 = boot_rdtsc();
    while (!xh_timeout(t0, 3000)) {
        u32 ev[4];
        while (xh_event_next(ev)) {
            int et = (int)((ev[3] >> 10) & 0x3F);
            if (et == 32) {             /* Transfer Event */
                int eslot = (int)((ev[3] >> 24) & 0xFF);
                int epid = (int)((ev[3] >> 16) & 0x1F);
                int code = (int)((ev[2] >> 24) & 0xFF);
                if (eslot == slot && epid == 1) {
                    if (code != 1 && code != 13) { xh_dbg_ctl = 100 + code; return 0; }
                    if (dir_in && len > 0 && (int)(ev[2] & 0xFFFFFF) >= len) { xh_dbg_ctl = 200 + code; return 0; }
                    xh_dbg_ctl = 1;
                    return 1;
                }
                xh_handle_xfer_event(ev);    /* keep other HID endpoints armed */
            }
            if (et == 33) { /* stale command completion during enumeration: ignore */ }
        }
        __asm__ volatile("pause");
    }
    xh_dbg_ctl = 99;
    return 0;
}
/* ep0 rings live in xh_ep0_rings[] (declared above) */
static int xh_get_devdesc(int slot, u8 *buf, int len) {
    return xh_control(slot, 0x80, 6, (1 << 8), 0, buf, len, 1);
}
static int xh_get_cfgdesc(int slot, u8 *buf, int len, u8 idx) {
    return xh_control(slot, 0x80, 6, (2 << 8) | idx, 0, buf, len, 1);
}
static int xh_set_config(int slot, u8 cfgval) {
    return xh_control(slot, 0x00, 9, cfgval, 0, 0, 0, 0);
}
static int xh_set_boot_proto(int slot, u8 iface) {
    /* SET_PROTOCOL(boot=0), then SET_IDLE(0) */
    int ok = xh_control(slot, 0x21, 0x0B, 0, iface, 0, 0, 0);
    (void)xh_control(slot, 0x21, 0x0A, 0, iface, 0, 0, 0);
    return ok;
}
static void xh_kbd_set_leds(int slot, u8 iface, u8 leds) {
    u8 b = leds;
    (void)xh_control(slot, 0x21, 0x09, 0x0200, (u16)iface, &b, 1, 0);   /* SET_REPORT LED */
}

static void xh_arm_hid(struct XhHid *h) {
    if (!h->used || h->armed) return;
    u64 a = (u64)h->buf;
    int len = h->maxpkt > 0 ? h->maxpkt : 8;
    if (len > 64) len = 64;
    xh_ring_push(&h->ring, (u32)a, (u32)(a >> 32), (u32)len, (1u << 10) | (1u << 5)); /* Normal, IOC */
    __asm__ volatile("mfence":::"memory");
    xh_w32((u64)xh_db + 4 * h->slot, (u32)h->dci);
    h->armed = 1;
}

/* generic (non-boot) HID: guess keyboard/mouse from the HID report descriptor */
static int xh_hid_guess_type(int slot, int iface, int maxpkt) {
    static u8 rd[256];
    k_memset(rd, 0, sizeof(rd));
    if (xh_control(slot, 0x81, 6, (0x22 << 8), (u16)iface, rd, 256, 1)) {
        for (int i = 0; i + 2 < 256; i++) {
            if (rd[i] == 0x05 && rd[i + 1] == 0x01) {        /* Generic Desktop page */
                for (int j = i + 2; j + 1 < 256 && j < i + 24; j++) {
                    if (rd[j] == 0x09) {
                        if (rd[j + 1] == 0x02) return 2;       /* Mouse */
                        if (rd[j + 1] == 0x06) return 1;       /* Keyboard */
                        if (rd[j + 1] == 0x01 || rd[j + 1] == 0x05) break;
                    }
                }
            }
            if (rd[i] == 0x05 && rd[i + 1] == 0x07 && i == 0) return 1; /* Keyboard/Keypad page */
        }
    }
    /* fallback: 8-byte reports are usually keyboards, 3-4 bytes usually mice */
    return maxpkt >= 8 ? 1 : 2;
}

static void xh_kbd_report(struct XhHid *h, const u8 *r, int len) {
    if (len < 3) return;
    u8 mod = r[0];
    kbd_shift = (mod & (1u << 1)) || (mod & (1u << 5));
    kbd_ctrl  = (mod & (1u << 0)) || (mod & (1u << 4));
    static const u8 hid2set1[0x80] = {
        [0x04]=0x1E,[0x05]=0x30,[0x06]=0x2E,[0x07]=0x20,[0x08]=0x12,[0x09]=0x21,[0x0A]=0x22,[0x0B]=0x23,
        [0x0C]=0x17,[0x0D]=0x24,[0x0E]=0x25,[0x0F]=0x26,[0x10]=0x32,[0x11]=0x31,[0x12]=0x18,[0x13]=0x19,
        [0x14]=0x10,[0x15]=0x13,[0x16]=0x1F,[0x17]=0x14,[0x18]=0x16,[0x19]=0x2F,[0x1A]=0x11,[0x1B]=0x2D,
        [0x1C]=0x15,[0x1D]=0x2C,
        [0x1E]=0x02,[0x1F]=0x03,[0x20]=0x04,[0x21]=0x05,[0x22]=0x06,[0x23]=0x07,[0x24]=0x08,[0x25]=0x09,
        [0x26]=0x0A,[0x27]=0x0B,
        [0x2A]=0x0E,[0x2B]=0x0F,[0x2C]=0x39,[0x28]=0x1C,[0x29]=0x01,
        [0x2D]=0x0C,[0x2E]=0x0D,[0x2F]=0x1A,[0x30]=0x1B,[0x31]=0x2B,
        [0x33]=0x27,[0x34]=0x28,[0x35]=0x29,[0x36]=0x33,[0x37]=0x34,[0x38]=0x35,
        [0x3A]=0x3B,[0x3B]=0x3C,
    };
    u8 keys[6] = {0};
    for (int i = 0; i < 6 && (2 + i) < len; i++) keys[i] = r[2 + i];
    /* release keys not present anymore (keeps prev_keys accurate for rollover) */
    for (int i = 0; i < 6; i++) {
        u8 u = keys[i];
        if (!u) continue;
        int was = 0;
        for (int j = 0; j < 6; j++) if (h->prev_keys[j] == u) { was = 1; break; }
        if (was) continue;
        if (u == 0x4F) { kbd_byte(0xE0); kbd_byte(0x4D); }
        else if (u == 0x50) { kbd_byte(0xE0); kbd_byte(0x4B); }
        else if (u == 0x51) { kbd_byte(0xE0); kbd_byte(0x50); }
        else if (u == 0x52) { kbd_byte(0xE0); kbd_byte(0x48); }
        else if (u == 0x4A) { kbd_byte(0xE0); kbd_byte(0x47); }
        else if (u == 0x4D) { kbd_byte(0xE0); kbd_byte(0x4F); }
        else if (u == 0x4C) { kbd_byte(0xE0); kbd_byte(0x53); }
        else if (u < 0x80 && hid2set1[u]) kbd_byte(hid2set1[u]);
    }
    for (int i = 0; i < 6; i++) h->prev_keys[i] = keys[i];
}
static void xh_mouse_report(struct XhHid *h, const u8 *r, int len) {
    (void)h;
    if (len < 3) return;
    int nb = r[0] & 7;
    int dx = (int)(signed char)r[1];
    int dy = (int)(signed char)r[2];
    mouse_report(nb, dx, dy);   /* HID boot mouse: dy positive = down */
    if (len >= 4 && r[3]) mouse_wheel_report((int)(signed char)r[3]);
}

static void xh_handle_xfer_event(const u32 ev[4]) {
    int slot = (int)((ev[3] >> 24) & 0xFF);
    int epid = (int)((ev[3] >> 16) & 0x1F);
    int code = (int)((ev[2] >> 24) & 0xFF);
    int resid = (int)(ev[2] & 0xFFFFFF);
    for (int i = 0; i < xh_hid_n; i++) {
        struct XhHid *h = &xh_hid[i];
        if (!h->used || h->slot != slot || h->dci != epid) continue;
        int reqlen = h->maxpkt > 0 ? h->maxpkt : 8;
        if (reqlen > 64) reqlen = 64;
        int len = reqlen - resid;
        if (len > 64) len = 64;
        if (len < 0) len = 0;
        if ((code == 1 || code == 13) && len >= 3) {
            if (!h->seen) {
                h->seen = 1;
                ser_s(h->type == 1 ? "USB: first keyboard report len=" : "USB: first mouse report len=");
                ser_h((u64)len); ser_s("\\n");
            }
            if (h->type == 1) xh_kbd_report(h, h->buf, len);
            else if (h->type == 2) xh_mouse_report(h, h->buf, len);
        }
        h->armed = 0;
        xh_arm_hid(h);
        break;
    }
}

/* Synchronous single-TRB bulk transfer on xHCI (used by USB mass storage BOT) */
static int xh_bulk_wait(int slot, int dci, XhRing *ring, u64 addr, u32 len, int *actual) {
    if (!ring || !ring->buf) return 0;
    xh_ring_push(ring, (u32)addr, (u32)(addr >> 32), len, (1u << 10) | (1u << 5)); /* Normal, IOC */
    __asm__ volatile("mfence":::"memory");
    xh_w32((u64)xh_db + 4 * slot, (u32)dci);
    u64 t0 = boot_rdtsc();
    while (!xh_timeout(t0, 3000)) {
        u32 ev[4];
        while (xh_event_next(ev)) {
            int et = (int)((ev[3] >> 10) & 0x3F);
            if (et == 32) {
                int es = (int)((ev[3] >> 24) & 0xFF);
                int ep = (int)((ev[3] >> 16) & 0x1F);
                if (es == slot && ep == dci) {
                    int code = (int)((ev[2] >> 24) & 0xFF);
                    int resid = (int)(ev[2] & 0xFFFFFF);
                    if (actual) *actual = (int)len - resid;
                    return (code == 1 || code == 13) ? 1 : 0;
                }
                if (!xh_net_event(ev)) xh_handle_xfer_event(ev);
            }
        }
        __asm__ volatile("pause");
    }
    return 0;
}

/* Non-blocking bulk IN poll: arm once, then inspect transfer events. */
static int xh_bulk_arm(int slot, int dci, XhRing *ring, u64 addr, u32 len) {
    if (!ring || !ring->buf) return 0;
    xh_ring_push(ring, (u32)addr, (u32)(addr >> 32), len, (1u << 10) | (1u << 5));
    __asm__ volatile("mfence":::"memory");
    xh_w32((u64)xh_db + 4 * slot, (u32)dci);
    return 1;
}
static int xh_bulk_poll(int slot, int dci, u32 len, int *actual) {
    u32 ev[4];
    while (xh_event_next(ev)) {
        int et = (int)((ev[3] >> 10) & 0x3F);
        if (et == 32) {
            int es = (int)((ev[3] >> 24) & 0xFF);
            int ep = (int)((ev[3] >> 16) & 0x1F);
            if (es == slot && ep == dci) {
                int code = (int)((ev[2] >> 24) & 0xFF);
                int resid = (int)(ev[2] & 0xFFFFFF);
                if (actual) *actual = (int)len - resid;
                return (code == 1 || code == 13) ? 1 : -1;
            }
            if (!xh_net_event(ev)) xh_handle_xfer_event(ev);
        }
    }
    return 0;
}

/* ---- USB Ethernet NIC drivers (CDC ECM, RTL8152/53/56, ASIX AX88772/88179) ---- */
enum { USB_NET_CDC = 1, USB_NET_RTL8152, USB_NET_AX88772, USB_NET_AX88179 };
static int usb_mac_valid(const u8 *m) {
    if (!m) return 0;
    if (m[0] & 1) return 0;                       /* multicast */
    if (m[0] == 0 && m[1] == 0 && m[2] == 0 && m[3] == 0 && m[4] == 0 && m[5] == 0) return 0;
    if (m[0] == 0xFF && m[1] == 0xFF && m[2] == 0xFF && m[3] == 0xFF && m[4] == 0xFF && m[5] == 0xFF) return 0;
    return 1;
}
/* Realtek RTL8152/8153/8155/8157/8053 vendor register access (Linux r8152 bRequest 0x05).
 * wValue = 16-bit register address, wIndex = type (0x0100 PLA, 0x0000 USB) | byte enables. */
static u32 usb_rtl_r32(int slot, u16 type, u16 addr) {
    u32 v = 0xFFFFFFFFu;
    (void)xh_control(slot, 0xC0, 0x05, (u16)(addr & 0xFFFCu), type, &v, 4, 1);
    return v;
}
static int usb_rtl_w32(int slot, u16 type, u16 addr, u32 v) {
    u32 t = v;
    return xh_control(slot, 0x40, 0x05, (u16)(addr & 0xFFFCu), (u16)(type | 0xFF00u), &t, 4, 0);
}
static void usb_rtl_setup(int slot, u8 *mac) {
    const u16 PLA = 0x0100;
    /* PLA_CRWECR = CRWECR_CONFIG (0xc0) opens PLA_IDR (0xc000) for MAC updates */
    u32 crw = usb_rtl_r32(slot, PLA, 0xE81Cu);
    (void)usb_rtl_w32(slot, PLA, 0xE81Cu, (crw & 0xFFFFFF00u) | 0xC0u);
    u8 id[8]; for (int i = 0; i < 8; i++) id[i] = 0xFF;
    if (xh_control(slot, 0xC0, 0x05, 0xC000, PLA, id, 8, 1) && usb_mac_valid(id)) {
        for (int i = 0; i < 6; i++) mac[i] = id[i];
    }
    if (usb_mac_valid(mac)) {
        u32 lo = (u32)mac[0] | ((u32)mac[1] << 8) | ((u32)mac[2] << 16) | ((u32)mac[3] << 24);
        u32 hi = usb_rtl_r32(slot, PLA, 0xC004u);
        hi = (hi & 0xFFFF0000u) | (u32)mac[4] | ((u32)mac[5] << 8);
        (void)usb_rtl_w32(slot, PLA, 0xC000u, lo);
        (void)usb_rtl_w32(slot, PLA, 0xC004u, hi);
    }
    (void)usb_rtl_w32(slot, PLA, 0xE81Cu, crw);
    /* reset MAC (PLA_CR at 0xe813, bit4), wait, configure RX/TX FIFOs, frame size and MAC address */
    u32 cr = usb_rtl_r32(slot, PLA, 0xE810u);
    (void)usb_rtl_w32(slot, PLA, 0xE810u, cr | 0x10000000u);
    xh_delay_ms(30);
    u32 rms = usb_rtl_r32(slot, PLA, 0xC014u);
    (void)usb_rtl_w32(slot, PLA, 0xC014u, (rms & 0xFFFF0000u) | 0x05F2u); /* 1518 + FCS */
    (void)usb_rtl_w32(slot, PLA, 0xC010u, 0x0000000Fu);                   /* AAP|APM|AM|AB */
    (void)usb_rtl_w32(slot, PLA, 0xC0A0u, 0x00080002u);
    (void)usb_rtl_w32(slot, PLA, 0xC0A4u, 0x000000A0u);
    (void)usb_rtl_w32(slot, PLA, 0xC0A8u, 0x00000110u);
    (void)usb_rtl_w32(slot, PLA, 0xE618u, 0x00400008u);
    /* clear RXDV gated (PLA_MISC_1 bit3), then RE|TE */
    u32 misc = usb_rtl_r32(slot, PLA, 0xE858u);
    (void)usb_rtl_w32(slot, PLA, 0xE858u, misc & ~0x00080000u);
    cr = usb_rtl_r32(slot, PLA, 0xE810u);
    (void)usb_rtl_w32(slot, PLA, 0xE810u, cr | 0x0C000000u); /* CR_RE | CR_TE */
    xh_delay_ms(10);
}
/* ASIX AX88772 / AX88179 vendor commands (Linux asix.h): bRequest = command, wValue = value,
 * wIndex = index, optional data stage. */
static int usb_asix_read(int slot, u8 cmd, u16 val, u16 idx, void *buf, int n) {
    return xh_control(slot, 0xC0, cmd, val, idx, buf, n, 1);
}
static int usb_asix_write(int slot, u8 cmd, u16 val, u16 idx, const void *buf, int n) {
    return xh_control(slot, 0x40, cmd, val, idx, (void *)buf, n, 0);
}
static void usb_asix_setup(int slot, int kind, u8 *mac) {
    if (kind != USB_NET_AX88772) return;   /* AX88179 uses a different 2-byte command set */
    (void)usb_asix_write(slot, 0x20, 0, 0, 0, 0);   /* AX_CMD_SW_RESET */
    xh_delay_ms(160);
    u8 id[6]; for (int i = 0; i < 6; i++) id[i] = 0xFF;
    if (usb_asix_read(slot, 0x13, 0, 0, id, 6) && usb_mac_valid(id)) {
        for (int i = 0; i < 6; i++) mac[i] = id[i];
        (void)usb_asix_write(slot, 0x14, 0, 0, mac, 6);             /* WRITE_NODE_ID */
    }
    /* medium = FD | PS | AC | RE = 0x0306; RX_CTL = SO | AB | AM = 0x0098 */
    (void)usb_asix_write(slot, 0x1B, 0x0306, 0, 0, 0);  /* WRITE_MEDIUM_MODE */
    (void)usb_asix_write(slot, 0x10, 0x0098, 0, 0, 0);  /* WRITE_RX_CTL */
    xh_delay_ms(10);
}
static int usb_net_add(int kind, int slot, int iface, int dci_in, int dci_out, int maxin, int maxout, u16 vid, u16 pid) {
    if (xh_net_n >= XH_MAX_NET) return 0;
    int idx = xh_net_n;
    struct XhNet *n = &xh_net[idx];
    k_memset(n, 0, sizeof(*n));
    n->used = 1; n->slot = slot; n->kind = kind; n->iface = iface;
    n->dci_in = dci_in; n->dci_out = dci_out; n->maxin = maxin; n->maxout = maxout;
    /* stable locally-administered MAC derived from VID/PID (CDC ECM may report one via control) */
    n->mac[0] = 0x52; n->mac[1] = 0x54; n->mac[2] = 0x00;
    n->mac[3] = (u8)(vid ^ (pid >> 8)); n->mac[4] = (u8)pid;
    n->mac[5] = (u8)(0x57 + idx);
    if (kind == USB_NET_CDC) {
        /* CDC Ethernet: accept directed/broadcast/multicast frames, assert DTR/RTS */
        (void)xh_control(slot, 0x21, 0x43, 0x000E, 0, 0, 0, 0);
        (void)xh_control(slot, 0x21, 0x22, 0x0003, 0, 0, 0, 0);
    } else if (kind == USB_NET_RTL8152) {
        usb_rtl_setup(slot, n->mac);
    } else if (kind == USB_NET_AX88772) {
        usb_asix_setup(slot, kind, n->mac);
    }
    /* (Re)initialize rings after the control transfers above; memset at the top cleared them. */
    xh_ring_init(&n->in, xh_net_in_mem[idx], XH_NET_RING_N);
    xh_ring_init(&n->out, xh_net_out_mem[idx], XH_NET_RING_N);
    xh_net_n++;
    ser_s("USB-NET: kind="); ser_h((u64)kind); ser_s(" slot="); ser_h((u64)slot);
    ser_s(" vid="); ser_h((u64)vid); ser_s(" pid="); ser_h((u64)pid);
    ser_s(" maxin="); ser_h((u64)maxin); ser_s(" maxout="); ser_h((u64)maxout);
    ser_s(" mac="); ser_h(((u64)n->mac[0] << 40) | ((u64)n->mac[1] << 32) | (n->mac[2] << 24) | (n->mac[3] << 16) | (n->mac[4] << 8) | n->mac[5]);
    ser_s("\\n");
    return 1;
}
static int usb_net_send(const u8 *p, int len) {
    if (len < 14 || len > 1514) return 0;
    for (int i = 0; i < xh_net_n; i++) {
        struct XhNet *n = &xh_net[i];
        if (!n->used) continue;
        int flen = len; if (flen < 60) flen = 60;
        int hl = 0;
        if (n->kind == USB_NET_RTL8152) {
            /* RTL8152/8153 TX: 8-byte tx_desc {opts1, opts2}; opts1 = len | TX_FS | TX_LS */
            u32 o1 = (u32)flen | 0xC0000000u;
            for (int k = 0; k < 8; k++) n->txbuf[k] = 0;
            n->txbuf[0] = (u8)o1; n->txbuf[1] = (u8)(o1 >> 8); n->txbuf[2] = (u8)(o1 >> 16); n->txbuf[3] = (u8)(o1 >> 24);
            hl = 8;
        } else if (n->kind == USB_NET_AX88179) {
            for (int k = 0; k < 8; k++) n->txbuf[k] = 0;
            n->txbuf[0] = (u8)flen; n->txbuf[1] = (u8)(flen >> 8);
            hl = 8;
        } else if (n->kind == USB_NET_AX88772) {
            for (int k = 0; k < 4; k++) n->txbuf[k] = 0;
            n->txbuf[0] = (u8)flen; n->txbuf[1] = (u8)(flen >> 8);
            hl = 4;
        }
        for (int k = 0; k < flen; k++) n->txbuf[hl + k] = (k < len) ? p[k] : 0;
        int tot = hl + flen;
        if (tot > 2048) tot = 2048;
        int wr = xh_bulk_wait(n->slot, n->dci_out, &n->out, (u64)n->txbuf, (u32)tot, 0);
        if (!wr) return 0;
        return 1;
    }
    return 0;
}
/* returns 1 and Ethernet frame in out; polls non-blocking bulk IN */
static int usb_net_recv(u8 *out, int *len) {
    if (xh_net_rxout_len > 0) {
        int n = xh_net_rxout_len; if (n > 1600) n = 1600;
        for (int i = 0; i < n; i++) out[i] = xh_net_rxout[i];
        *len = n; xh_net_rxout_len = 0; return 1;
    }
    for (int i = 0; i < xh_net_n; i++) {
        struct XhNet *n = &xh_net[i];
        if (!n->used) continue;
        if (!n->rx_armed) n->rx_armed = xh_bulk_arm(n->slot, n->dci_in, &n->in, (u64)n->rxbuf, 2048);
        if (!n->rx_armed) continue;
        int act = 0;
        if (n->rx_armed == 1) {
            int r = xh_bulk_poll(n->slot, n->dci_in, 2048, &act);
            if (r == 0) continue;
            if (r < 0) { n->rx_armed = 0; continue; }
            n->rx_act = act; n->rx_armed = 2;
        }
        act = n->rx_act;
        n->rx_armed = 0;
        if (act <= 0) continue;
        if (act > 2048) act = 2048;
        int off = 0, flen = act;
        if (n->kind == USB_NET_RTL8152) {
            /* RTL8152/8153 RX: 24-byte rx_desc (opts1 low 15 bits = length incl. FCS), then frame */
            if (act < 24) continue;
            u32 o1 = (u32)n->rxbuf[0] | ((u32)n->rxbuf[1] << 8) | ((u32)n->rxbuf[2] << 16) | ((u32)n->rxbuf[3] << 24);
            flen = (int)(o1 & 0x7FFFu); off = 24;
            if (flen > 4) flen -= 4; /* strip Ethernet FCS */
        } else if (n->kind == USB_NET_AX88179) {
            if (act < 8) continue;
            int plen = (int)(((u32)n->rxbuf[0] | ((u32)n->rxbuf[1] << 8)) & 0xFFFF);
            flen = plen; off = 8;
        } else if (n->kind == USB_NET_AX88772) {
            if (act < 4) continue;
            int plen = (int)(n->rxbuf[0] | ((u32)n->rxbuf[1] << 8) | ((u32)n->rxbuf[2] << 16));
            flen = (plen & 0xFFFF) - 4; off = 4;
        }
        if (off + flen > act) flen = act - off;
        if (flen > 0 && flen < 1600) {
            for (int k = 0; k < flen; k++) xh_net_rxout[k] = n->rxbuf[off + k];
            xh_net_rxout_len = flen;
            /* re-arm immediately so the next packet can arrive while host parses this one */
            n->rx_armed = xh_bulk_arm(n->slot, n->dci_in, &n->in, (u64)n->rxbuf, 2048);
            for (int k = 0; k < flen; k++) out[k] = xh_net_rxout[k];
            *len = flen; xh_net_rxout_len = 0; return 1;
        }
    }
    return 0;
}
static int usb_net_present(int *kind, u8 *mac) {
    for (int i = 0; i < xh_net_n; i++) if (xh_net[i].used) {
        if (kind) *kind = xh_net[i].kind;
        if (mac) for (int k = 0; k < 6; k++) mac[k] = xh_net[i].mac[k];
        return 1;
    }
    return 0;
}

static inline u32 xh_be32(const u8 *p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
}

/* BOT: CBW (31 B OUT) -> optional data -> CSW (13 B IN) */
static int xh_bot_scsi(struct XhBot *b, const u8 *cdb, int cdb_len, int dir_in, void *data, int len) {
    if (!b || !b->used || !b->in.buf || !b->out.buf) return 0;
    u32 tag = ++xh_bot_tag;
    if (!tag) tag = ++xh_bot_tag;
    for (int i = 0; i < 32; i++) xh_bot_cbw[i] = 0;
    *(u32 *)(xh_bot_cbw + 0) = 0x43425355u;   /* USBC */
    *(u32 *)(xh_bot_cbw + 4) = tag;
    *(u32 *)(xh_bot_cbw + 8) = (u32)len;
    xh_bot_cbw[12] = dir_in ? 0x80 : 0x00;
    xh_bot_cbw[13] = 0;
    xh_bot_cbw[14] = (u8)(cdb_len > 16 ? 16 : cdb_len);
    for (int i = 0; i < cdb_len && i < 16; i++) xh_bot_cbw[15 + i] = cdb[i];
    if (!xh_bulk_wait(b->slot, b->dci_out, &b->out, (u64)xh_bot_cbw, 31, 0)) return 0;
    if (len > 0 && data) {
        if (len > 131000) return 0;
        int act = 0;
        if (!xh_bulk_wait(b->slot, dir_in ? b->dci_in : b->dci_out,
                          dir_in ? &b->in : &b->out, (u64)data, (u32)len, &act)) return 0;
        if (dir_in && act != len) return 0;
    }
    for (int i = 0; i < 16; i++) xh_bot_csw[i] = 0;
    int act = 0;
    if (!xh_bulk_wait(b->slot, b->dci_in, &b->in, (u64)xh_bot_csw, 13, &act)) return 0;
    if (*(u32 *)(xh_bot_csw + 0) != 0x53425355u) return 0;   /* USBS */
    if (*(u32 *)(xh_bot_csw + 4) != tag) return 0;
    if (xh_bot_csw[12] != 0) return 0;
    return 1;
}

static int usb_msc_init_dev(int idx) {
    if (idx < 0 || idx >= xh_bot_n) return 0;
    struct XhBot *b = &xh_bot[idx];
    if (!b->used) return 0;
    if (b->probed) return b->online;
    b->probed = 1;
    /* GET_MAX_LUN(0) is optional; ignore failure */
    xh_control(b->slot, 0xA1, 0xFE, 0, (u16)b->iface, xh_bot_tmp, 1, 1);
    u8 inq[36];
    for (int i = 0; i < 36; i++) inq[i] = 0;
    u8 cdb[10];
    for (int i = 0; i < 10; i++) cdb[i] = 0;
    cdb[0] = 0x12; cdb[4] = 36;                /* INQUIRY */
    if (!xh_bot_scsi(b, cdb, 6, 1, inq, 36)) {
        ser_s("USB-MSC: INQUIRY failed\\n");
        return 0;
    }
    for (int i = 0; i < 10; i++) cdb[i] = 0;
    cdb[0] = 0x00;                             /* TEST UNIT READY */
    for (int r = 0; r < 5; r++) {
        if (xh_bot_scsi(b, cdb, 6, 0, 0, 0)) break;
    }
    u8 cap[8];
    for (int i = 0; i < 8; i++) cap[i] = 0;
    for (int i = 0; i < 10; i++) cdb[i] = 0;
    cdb[0] = 0x25;                             /* READ CAPACITY(10) */
    if (!xh_bot_scsi(b, cdb, 10, 1, cap, 8)) {
        ser_s("USB-MSC: READ CAPACITY failed\\n");
        return 0;
    }
    u32 last = xh_be32(cap), bs = xh_be32(cap + 4);
    b->blocks = (u64)last + 1;
    b->online = (bs == 512 && b->blocks > 2) ? 1 : 0;
    ser_s("USB-MSC: blocks="); ser_h(b->blocks); ser_s(" sector="); ser_h((u64)bs);
    ser_s(b->online ? " online\\n" : " NOT 512-byte sectors\\n");
    return b->online;
}
static int usb_msc_rw(int idx, int write, u64 lba, u32 cnt, void *buf) {
    if (idx < 0 || idx >= xh_bot_n) return 0;
    struct XhBot *b = &xh_bot[idx];
    if (!b->used || !b->online || cnt == 0 || lba > 0xFFFFFFFFULL) return 0;
    u8 *p = (u8 *)buf;
    while (cnt) {
        u32 n = cnt > 32 ? 32 : cnt;       /* <= 16 KiB, aligned bounce buffer */
        if (write) k_memcpy(xh_bot_bounce, p, (u64)n * 512ULL);
        u8 cdb[10];
        for (int i = 0; i < 10; i++) cdb[i] = 0;
        cdb[0] = write ? 0x2A : 0x28;              /* WRITE(10) / READ(10) */
        cdb[2] = (u8)(lba >> 24); cdb[3] = (u8)(lba >> 16); cdb[4] = (u8)(lba >> 8); cdb[5] = (u8)lba;
        cdb[7] = (u8)(n >> 8); cdb[8] = (u8)n;
        if (!xh_bot_scsi(b, cdb, 10, write ? 0 : 1, xh_bot_bounce, (int)(n * 512))) return 0;
        if (!write) k_memcpy(p, xh_bot_bounce, (u64)n * 512ULL);
        lba += n; p += (u64)n * 512ULL; cnt -= n;
    }
    return 1;
}

/* Parse configuration descriptor; finds boot keyboards/mice. Returns number found. */
struct XhHidCand { int type, iface, ep_num, dci, maxpkt, interval, sub, proto; };
static int xh_parse_config(const u8 *cfg, int tlen, struct XhHidCand *out, int maxout) {
    int n = 0, cur_iface = -1, cur_cls = 0, cur_sub = 0, cur_proto = 0;
    for (int p = 0; p + 2 <= tlen;) {
        int blen = cfg[p], btype = cfg[p + 1];
        if (blen < 2 || p + blen > tlen) break;
        if (btype == 4 && blen >= 9) {
            cur_iface = cfg[p + 2]; cur_cls = cfg[p + 5]; cur_sub = cfg[p + 6]; cur_proto = cfg[p + 7];
        } else if (btype == 5 && blen >= 7) {
            u8 addr = cfg[p + 2], attr = cfg[p + 3];
            int maxpkt = (int)(cfg[p + 4] | ((cfg[p + 5] & 0x07) << 8));
            int interval = cfg[p + 6];
            if (cur_cls == 3 && (addr & 0x80) && ((attr & 3) == 3)) {
                int htype = 0;
                if (cur_proto == 1) htype = 1;          /* boot keyboard */
                else if (cur_proto == 2) htype = 2;     /* boot mouse */
                else if (cur_proto == 0) htype = 0;     /* generic HID: inspect report descriptor later */
                if (n < maxout) {
                    out[n].type = htype;
                    out[n].iface = cur_iface;
                    out[n].ep_num = addr & 0x0F;
                    out[n].dci = 2 * (addr & 0x0F) + 1;
                    out[n].maxpkt = maxpkt;
                    out[n].interval = interval;
                    out[n].sub = cur_sub;
                    out[n].proto = cur_proto;
                    n++;
                }
            }
        }
        p += blen;
    }
    return n;
}

struct XhBotCand { int ok, iface, ep_in, ep_out, dci_in, dci_out, maxin, maxout; };
static int xh_parse_bot(const u8 *cfg, int tlen, struct XhBotCand *b) {
    k_memset(b, 0, sizeof(*b));
    b->iface = -1;
    int cur_cls = 0, cur_sub = 0, cur_proto = 0, cur_iface = -1, in_msc = 0;
    for (int p = 0; p + 2 <= tlen;) {
        int blen = cfg[p], btype = cfg[p + 1];
        if (blen < 2 || p + blen > tlen) break;
        if (btype == 4 && blen >= 9) {
            cur_iface = cfg[p + 2]; cur_cls = cfg[p + 5]; cur_sub = cfg[p + 6]; cur_proto = cfg[p + 7];
            in_msc = (cur_cls == 8 && cur_sub == 6 && cur_proto == 0x50);
            if (in_msc) b->iface = cur_iface;
        } else if (btype == 5 && blen >= 7 && in_msc) {
            u8 addr = cfg[p + 2], attr = cfg[p + 3];
            if ((attr & 3) == 2) {   /* bulk endpoint */
                int maxpkt = (int)(cfg[p + 4] | ((cfg[p + 5] & 0x07) << 8));
                int epn = addr & 0x0F;
                if (addr & 0x80) {
                    b->ep_in = epn; b->dci_in = 2 * epn + 1; b->maxin = maxpkt;
                } else {
                    b->ep_out = epn; b->dci_out = 2 * epn; b->maxout = maxpkt;
                }
            }
        }
        p += blen;
    }
    b->ok = (b->iface >= 0 && b->ep_in && b->ep_out && b->dci_in && b->dci_out) ? 1 : 0;
    return b->ok;
}

/* Parse CDC ECM / RTL815x / ASIX USB Ethernet configuration. */
struct XhNetCand { int ok, kind, iface, alt, ep_in, ep_out, dci_in, dci_out, maxin, maxout; };
static int xh_parse_net(const u8 *cfg, int tlen, u16 vid, u16 pid, struct XhNetCand *nc) {
    k_memset(nc, 0, sizeof(*nc)); nc->iface = -1;
    int kind = 0;
    if (vid == 0x0bda && (pid == 0x8152 || pid == 0x8153 || pid == 0x8154 || pid == 0x8155 || pid == 0x8156 || pid == 0x8157 || pid == 0x8053 || pid == 0x8055)) kind = USB_NET_RTL8152;
    else if (vid == 0x0b95 && (pid == 0x7720 || pid == 0x772a || pid == 0x772b || pid == 0x7e2a)) kind = USB_NET_AX88772;
    else if (vid == 0x0b95 && (pid == 0x1790 || pid == 0x178a || pid == 0x1790)) kind = USB_NET_AX88179;
    int cur_cls = 0, cur_sub = 0, cur_if = -1, in_data = 0;
    for (int p = 0; p + 2 <= tlen;) {
        int blen = cfg[p], btype = cfg[p + 1];
        if (blen < 2 || p + blen > tlen) break;
        if (btype == 4 && blen >= 9) {
            cur_if = cfg[p + 2]; cur_cls = cfg[p + 5]; cur_sub = cfg[p + 6];
            in_data = 0;
            if (kind && cur_cls == 0xff) { nc->kind = kind; nc->iface = cur_if; nc->alt = cfg[p + 3]; in_data = 1; }
            else if (cur_cls == 0x0a) { nc->kind = USB_NET_CDC; nc->iface = cur_if; nc->alt = cfg[p + 3]; in_data = 1; } /* CDC data */
        } else if (btype == 5 && blen >= 7 && in_data) {
            u8 addr = cfg[p + 2], attr = cfg[p + 3];
            if ((attr & 3) == 2) {
                int maxpkt = (int)(cfg[p + 4] | ((cfg[p + 5] & 0x07) << 8));
                int epn = addr & 0x0F;
                if (addr & 0x80) { nc->ep_in = epn; nc->dci_in = 2 * epn + 1; nc->maxin = maxpkt; }
                else { nc->ep_out = epn; nc->dci_out = 2 * epn; nc->maxout = maxpkt; }
            }
        }
        p += blen;
    }
    nc->ok = (nc->kind && nc->iface >= 0 && nc->ep_in && nc->ep_out && nc->dci_in && nc->dci_out) ? 1 : 0;
    return nc->ok;
}

static int xh_enumerate_port(int port, u32 speed) {
    u32 slot = 0;
    if (xh_cmd(9, 0, 0, &slot) != 1 || slot < 1 || slot > XH_MAX_SLOTS) {
        return 0;
    }
    int si = (int)slot - 1;
    k_memset(xh_devctx[si], 0, sizeof(xh_devctx[si]));
    xh_dcbaa[slot] = (u64)xh_devctx[si];
    __asm__ volatile("mfence":::"memory");
    xh_zero_inctx();
    *(u32 *)xh_inctx = 0;
    *(u32 *)(xh_inctx + 4) = 3u;   /* add slot + EP0 */
    xh_build_slot_ctx(speed, (u32)port, 1, 0, 0);
    u32 maxpkt0 = (speed == 4) ? 512u : ((speed == 3) ? 64u : 8u);
    XhRing *ep0 = &xh_ep0_rings[si];
    xh_ring_init(ep0, xh_ep0_ring_mem[si], XH_EP0_N);
    xh_ep0_ctx(xh_in_ep(1), maxpkt0, (u64)ep0->buf | 1u, 0);
    if (xh_cmd(11, slot, (u64)xh_inctx, 0) != 1) {
        (void)xh_cmd(10, slot, 0, 0);  /* disable slot */
        return 0;
    }
    /* read first 8 bytes of device descriptor, then adjust EP0 max packet if needed */
    u8 devdesc[18];
    k_memset(devdesc, 0, sizeof(devdesc));
    if (!xh_get_devdesc((int)slot, devdesc, 8)) {
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    u8 bMaxPkt0 = devdesc[7];
    if (speed < 3 && bMaxPkt0 && bMaxPkt0 != maxpkt0) {
        /* Evaluate Context: update EP0 max packet size (full/low-speed devices can report 8/16/32/64) */
        xh_zero_inctx();
        *(u32 *)(xh_inctx + 4) = 3u;
        xh_build_slot_ctx(speed, (u32)port, 1, 1, (int)slot);
        u64 deq = *(volatile u64 *)(xh_out_ep((int)slot, 1) + 8);
        if (!deq) deq = (u64)ep0->buf | 1u;
        xh_ep0_ctx(xh_in_ep(1), bMaxPkt0, deq, 0);
        (void)xh_cmd(13, slot, (u64)xh_inctx, 0);
    }
    if (!xh_get_devdesc((int)slot, devdesc, 18)) {
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    u8 devcls = devdesc[4];
    if (devcls == 9) {
        ser_s("USB: hub on port "); ser_h((u64)port); ser_s(" skipped\\n");
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    u8 cfghead[9];
    if (!xh_get_cfgdesc((int)slot, cfghead, 9, 0)) {
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    int tlen = (int)(cfghead[2] | (cfghead[3] << 8));
    if (tlen < 9) tlen = 64;
    if (tlen > 512) tlen = 512;
    u8 cfg[512];
    k_memset(cfg, 0, sizeof(cfg));
    int got_len = tlen;
    if (!xh_get_cfgdesc((int)slot, cfg, got_len, 0)) {
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    struct XhHidCand cand[XH_MAX_HID];
    int nc = xh_parse_config(cfg, got_len, cand, XH_MAX_HID);
    struct XhBotCand bot;
    int nb = xh_parse_bot(cfg, got_len, &bot);
    u16 dev_vid = (u16)(devdesc[8] | (devdesc[9] << 8));
    u16 dev_pid = (u16)(devdesc[10] | (devdesc[11] << 8));
    struct XhNetCand netc;
    int nnet = xh_parse_net(cfg, got_len, dev_vid, dev_pid, &netc);
    if (nc <= 0 && !nb && !nnet) {
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    u8 cfgval = cfg[5];
    if (!xh_set_config((int)slot, cfgval)) {
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    if (nnet && nb == 0 && nc == 0) {
        /* USB Ethernet NIC: bulk IN + bulk OUT (CDC ECM / RTL8152 / ASIX) */
        if (xh_net_n >= XH_MAX_NET) { (void)xh_cmd(10, slot, 0, 0); return 0; }
        int maxdci = netc.dci_in > netc.dci_out ? netc.dci_in : netc.dci_out;
        xh_zero_inctx();
        *(u32 *)(xh_inctx + 0) = 0;
        *(u32 *)(xh_inctx + 4) = 1u | (1u << netc.dci_in) | (1u << netc.dci_out);
        xh_build_slot_ctx(speed, (u32)port, (u32)maxdci, 1, (int)slot);
        int ni = xh_net_n;
        struct XhNet *un = &xh_net[ni];
        k_memset(un, 0, sizeof(*un));
        un->used = 1; un->slot = (int)slot;
        xh_ring_init(&un->in, xh_net_in_mem[ni], XH_NET_RING_N);
        xh_ring_init(&un->out, xh_net_out_mem[ni], XH_NET_RING_N);
        u8 *epo = xh_in_ep(netc.dci_out);
        u8 *epi = xh_in_ep(netc.dci_in);
        xh_ep_ctx_type(epo, (u32)netc.maxout, (u64)un->out.buf | 1u, 0, 2);   /* Bulk OUT */
        xh_ep_ctx_type(epi, (u32)netc.maxin, (u64)un->in.buf | 1u, 0, 6);     /* Bulk IN */
        int cfgr = xh_cmd(12, slot, (u64)xh_inctx, 0);
        if (cfgr != 1) {
            ser_s("USB-NET: configure failed code="); ser_h((u64)(unsigned)cfgr); ser_s("\\n");
            un->used = 0;
            (void)xh_cmd(10, slot, 0, 0);
            return 0;
        }
        usb_net_add(netc.kind, (int)slot, netc.iface, netc.dci_in, netc.dci_out, netc.maxin, netc.maxout, dev_vid, dev_pid);
        return 1;
    }
    if (nb && nc == 0) {
        /* USB mass storage (Bulk-Only Transport): configure bulk IN + bulk OUT */
        if (xh_bot_n >= XH_MAX_BOT) { (void)xh_cmd(10, slot, 0, 0); return 0; }
        int maxdci = bot.dci_in > bot.dci_out ? bot.dci_in : bot.dci_out;
        xh_zero_inctx();
        *(u32 *)(xh_inctx + 0) = 0;
        *(u32 *)(xh_inctx + 4) = 1u | (1u << bot.dci_in) | (1u << bot.dci_out);
        xh_build_slot_ctx(speed, (u32)port, (u32)maxdci, 1, (int)slot);
        struct XhBot *b = &xh_bot[xh_bot_n];
        k_memset(b, 0, sizeof(*b));
        b->used = 1; b->slot = (int)slot; b->iface = bot.iface;
        b->ep_in = bot.ep_in; b->ep_out = bot.ep_out;
        b->dci_in = bot.dci_in; b->dci_out = bot.dci_out;
        b->maxin = bot.maxin; b->maxout = bot.maxout;
        xh_ring_init(&b->in, xh_bot_in_mem[xh_bot_n], 64);
        xh_ring_init(&b->out, xh_bot_out_mem[xh_bot_n], 64);
        u8 *epo = xh_in_ep(b->dci_out);
        u8 *epi = xh_in_ep(b->dci_in);
        xh_ep_ctx_type(epo, (u32)b->maxout, (u64)b->out.buf | 1u, 0, 2);   /* Bulk OUT */
        xh_ep_ctx_type(epi, (u32)b->maxin, (u64)b->in.buf | 1u, 0, 6);     /* Bulk IN */
        int cfgr = xh_cmd(12, slot, (u64)xh_inctx, 0);
        if (cfgr != 1) {
            ser_s("USB: storage configure failed code="); ser_h((u64)(unsigned)cfgr); ser_s("\\n");
            b->used = 0;
            (void)xh_cmd(10, slot, 0, 0);
            return 0;
        }
        xh_bot_n++;
        ser_s("USB: port "); ser_h((u64)port); ser_s(" slot "); ser_h((u64)slot);
        ser_s(" BULK STORAGE dci_in="); ser_h((u64)b->dci_in); ser_s(" dci_out="); ser_h((u64)b->dci_out);
        ser_s(" maxin="); ser_h((u64)b->maxin); ser_s(" maxout="); ser_h((u64)b->maxout); ser_s("\\n");
        return 1;
    }
    for (int i = 0; i < nc; i++) (void)xh_set_boot_proto((int)slot, (u8)cand[i].iface);

    /* Configure Endpoint: add only the interrupt IN endpoints we need */
    int maxdci = 1;
    for (int i = 0; i < nc; i++) if (cand[i].dci > maxdci) maxdci = cand[i].dci;
    xh_zero_inctx();
    u32 add = 1u;   /* slot context */
    for (int i = 0; i < nc; i++) add |= 1u << cand[i].dci;
    *(u32 *)(xh_inctx + 0) = 0;
    *(u32 *)(xh_inctx + 4) = add;
    xh_build_slot_ctx(speed, (u32)port, (u32)maxdci, 1, (int)slot);
    int base_hid = xh_hid_n;
    int alloc = 0;
    for (int i = 0; i < nc; i++) {
        if (xh_hid_n >= XH_MAX_HID) break;
        struct XhHid *h = &xh_hid[xh_hid_n];
        k_memset(h, 0, sizeof(*h));
        h->used = 1; h->slot = (int)slot; h->dci = cand[i].dci; h->ep_num = cand[i].ep_num;
        h->type = cand[i].type; h->maxpkt = cand[i].maxpkt; h->interval = cand[i].interval;
        h->iface = cand[i].iface;
        xh_ring_init(&h->ring, xh_hid_ring_mem[xh_hid_n], XH_HID_N);
        int interval = 1;
        if (speed >= 3) interval = cand[i].interval > 0 ? (cand[i].interval - 1) : 0;
        else {
            int bi = cand[i].interval > 0 ? cand[i].interval : 10;
            int lg = 0; while ((1 << (lg + 1)) <= bi && lg < 8) lg++;
            interval = lg + 3;
        }
        if (interval < 0) interval = 0;
        if (interval > 255) interval = 255;
        u8 *ep = xh_in_ep(cand[i].dci);
        xh_int_ep_ctx(ep, (u32)cand[i].dci, (u32)cand[i].maxpkt, (u64)h->ring.buf | 1u, (u32)interval, 1, speed == 4 ? 1 : 0);
        xh_hid_n++; alloc++;
    }
    (void)base_hid;
    int cfgr = xh_cmd(12, slot, (u64)xh_inctx, 0);
    if (cfgr != 1) {
        ser_s("USB: configure endpoint failed code="); ser_h((u64)(unsigned)cfgr); ser_s("\\n");
        for (int i = base_hid; i < xh_hid_n; i++) xh_hid[i].used = 0;
        xh_hid_n = base_hid;
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    for (int i = base_hid; i < xh_hid_n; i++) {
        struct XhHid *h = &xh_hid[i];
        xh_arm_hid(h);
        ser_s("USB: port "); ser_h((u64)port); ser_s(" slot "); ser_h((u64)slot);
        ser_s(h->type == 1 ? " BOOT KEYBOARD dci=" : " BOOT MOUSE dci="); ser_h((u64)h->dci);
        ser_s(" maxpkt="); ser_h((u64)h->maxpkt); ser_s("\\n");
    }
    (void)alloc;
    return 1;
}

static void xh_spin(int loops) { for (volatile int i = 0; i < loops; i++) __asm__ volatile("pause"); }
static int xh_hub_status(int slot, int port, u16 *st, u16 *ch) {
    u8 b[4] = {0, 0, 0, 0};
    if (!xh_control(slot, 0xA3, 0, 0, (u16)port, b, 4, 1)) return 0;
    if (st) *st = (u16)(b[0] | (b[1] << 8));
    if (ch) *ch = (u16)(b[2] | (b[3] << 8));
    return 1;
}
static int xh_hub_feat(int slot, int port, int feat, int clear) {
    return xh_control(slot, 0x23, clear ? 0x01 : 0x03, (u16)feat, (u16)port, 0, 0, 0);
}
static int xh_enumerate_device(int port, u32 route, int tier, int parent_slot, int parent_port, int speed, int depth);
static void xh_setup_hub(int hslot, int rootport, u32 route, int tier, int depth) {
    if (depth >= 5 || tier >= 5) return;
    u8 hd[16];
    k_memset(hd, 0, sizeof(hd));
    if (!xh_control(hslot, 0xA0, 6, (0x29 << 8), 0, hd, 16, 1)) {
        ser_s("USB: hub descriptor read failed\\n");
        return;
    }
    int nports = hd[2] & 0xFF, pgood = hd[5] & 0xFF;
    if (nports > 15) nports = 15;
    ser_s("USB: HUB slot="); ser_h((u64)hslot); ser_s(" ports="); ser_h((u64)nports);
    ser_s(" pwr2good="); ser_h((u64)pgood); ser_s("\\n");
    for (int p = 1; p <= nports; p++) {
        (void)xh_hub_feat(hslot, p, 8, 0);            /* PORT_POWER */
    }
    if (pgood < 2) pgood = 2;
    xh_delay_ms((u32)pgood + 20u);
    for (int p = 1; p <= nports; p++) {
        u16 st = 0, ch = 0;
        if (!xh_hub_status(hslot, p, &st, &ch)) continue;
        if (!(st & 1u)) continue;
        ser_s("USB: hub port "); ser_h((u64)p); ser_s(" connected st="); ser_h((u64)st); ser_s("\\n");
        (void)xh_hub_feat(hslot, p, 16, 1);           /* clear C_PORT_CONNECTION */
        (void)xh_hub_feat(hslot, p, 20, 1);           /* clear C_PORT_RESET */
        (void)xh_hub_feat(hslot, p, 4, 0);            /* PORT_RESET */
        xh_delay_ms(25);
        for (int g = 0; g < 50; g++) {
            xh_delay_ms(10);
            if (!xh_hub_status(hslot, p, &st, &ch)) break;
            if (!(st & 0x10u) && (st & 2u)) break;    /* reset done + enabled */
        }
        (void)xh_hub_feat(hslot, p, 20, 1);
        if (!(st & 2u)) {
            ser_s("USB: hub port "); ser_h((u64)p); ser_s(" not enabled st="); ser_h((u64)st); ser_s("\\n");
            continue;
        }
        /* xHCI Port Speed encoding: 1=Full, 2=Low, 3=High, 4=SuperSpeed */
        int cspeed = (st & (1u << 9)) ? 2 : ((st & (1u << 10)) ? 3 : 1);
        u32 croute = route | ((u32)(p & 0xF) << (4 * tier));
        ser_s("USB: hub child route="); ser_h((u64)croute); ser_s(" speed="); ser_h((u64)cspeed); ser_s("\\n");
        (void)xh_enumerate_device(rootport, croute, tier + 1, hslot, p, cspeed, depth + 1);
    }
}

static int xh_enumerate_device(int port, u32 route, int tier, int parent_slot, int parent_port, int speed, int depth) {
    (void)tier;
    if (depth > 5 || port < 1 || port > 255) return 0;
    xh_last_final = 0;
    xh_dbg_speed = speed; xh_dbg_eval = 0;
    u32 slot = 0;
    xh_dbg_stage = 1;
    int est = xh_cmd(9, 0, 0, &slot);
    if (est != 1 || slot < 1 || slot > XH_MAX_SLOTS) {
        ser_s("USB: enable slot failed code="); ser_h((u64)(unsigned)est);
        ser_s(" slot="); ser_h((u64)slot); ser_s(" port="); ser_h((u64)port); ser_s("\n");
        return 0;
    }
    int si = (int)slot - 1;
    k_memset(xh_devctx[si], 0, sizeof(xh_devctx[si]));
    xh_dcbaa[slot] = (u64)xh_devctx[si];
    __asm__ volatile("mfence":::"memory");
    xh_zero_inctx();
    *(u32 *)xh_inctx = 0;
    *(u32 *)(xh_inctx + 4) = 3u;   /* add slot + EP0 */
    xh_build_slot_ctx_ex(speed, (u32)port, 1, 0, 0, route, parent_slot, parent_port, 0);
    u32 maxpkt0 = (speed == 4) ? 512u : ((speed == 3) ? 64u : 8u);
    XhRing *ep0 = &xh_ep0_rings[si];
    xh_ring_init(ep0, xh_ep0_ring_mem[si], XH_EP0_N);
    xh_ep0_ctx(xh_in_ep(1), maxpkt0, (u64)ep0->buf | 1u, 0);
    xh_dbg_stage = 2;
    int adst = xh_cmd(11, slot, (u64)xh_inctx, 0);
    if (adst != 1) {
        ser_s("USB: address device failed code="); ser_h((u64)(unsigned)adst);
        ser_s(" slot="); ser_h((u64)slot); ser_s(" speed="); ser_h((u64)speed);
        ser_s(" port="); ser_h((u64)port); ser_s("\n");
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    xh_delay_ms(5);   /* USB SET_ADDRESS recovery before first control transfer */
    u8 devdesc[18];
    k_memset(devdesc, 0, sizeof(devdesc));
    xh_dbg_stage = 3;
    if (!xh_get_devdesc((int)slot, devdesc, 8)) {
        ser_s("USB: EP0 devdesc(8) failed slot="); ser_h((u64)slot); ser_s(" route="); ser_h((u64)route); ser_s("\\n");
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    u8 bMaxPkt0 = devdesc[7];
    if (speed < 3 && bMaxPkt0 && bMaxPkt0 != maxpkt0) {
        /* Linux xhci_check_ep0_maxpacket(): Evaluate Context takes EP0_FLAG
         * only (A0=0, A1=1), copies the output EP0 context, clears EP state
         * and updates Max Packet Size.  Setting SLOT_FLAG here makes Intel
         * controllers reject the command and the next GET_DESCRIPTOR fails. */
        xh_zero_inctx();
        k_memcpy(xh_in_slot(), xh_devctx[slot - 1], (u64)xh_csz);   /* valid slot context, A0=0 */
        *(u32 *)(xh_inctx + 4) = 2u;   /* add EP0 only */
        u64 deq = *(volatile u64 *)(xh_out_ep((int)slot, 1) + 8);
        if (!deq) deq = (u64)ep0->buf | 1u;
        xh_ep0_ctx(xh_in_ep(1), bMaxPkt0, deq, 0);
        int evres = xh_cmd(13, slot, (u64)xh_inctx, 0);
        xh_dbg_eval = evres;
        ser_s("USB: eval ep0 maxpkt="); ser_h((u64)bMaxPkt0); ser_s(" code="); ser_h((u64)(unsigned)evres); ser_s("\n");
    }
    xh_dbg_stage = 4;
    if (!xh_get_devdesc((int)slot, devdesc, 18)) {
        xh_dbg_stage = 400 + xh_dbg_ctl;
        ser_s("USB: EP0 devdesc(18) failed slot="); ser_h((u64)slot);
        ser_s(" ctl="); ser_h((u64)(unsigned)xh_dbg_ctl); ser_s("\\n");
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    u8 devcls = devdesc[4];
    u16 early_vid = (u16)(devdesc[8] | (devdesc[9] << 8));
    u16 early_pid = (u16)(devdesc[10] | (devdesc[11] << 8));
    /* QEMU usb-net: config[0] is RNDIS, config[1] is CDC ECM (raw Ethernet) */
    u8 cfg_idx = (early_vid == 0x0525 && (early_pid == 0xa4a2 || early_pid == 0xa4a1)) ? 1 : 0;
    xh_dbg_stage = 5;
    u8 cfghead[9];
    k_memset(cfghead, 0, sizeof(cfghead));
    if (!xh_get_cfgdesc((int)slot, cfghead, 9, cfg_idx)) {
        ser_s("USB: EP0 cfghead failed slot="); ser_h((u64)slot); ser_s("\\n");
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    int tlen = (int)(cfghead[2] | (cfghead[3] << 8));
    if (tlen < 9) tlen = 64;
    if (tlen > 512) tlen = 512;
    u8 cfg[512];
    k_memset(cfg, 0, sizeof(cfg));
    xh_dbg_stage = 6;
    if (!xh_get_cfgdesc((int)slot, cfg, tlen, cfg_idx)) {
        ser_s("USB: EP0 cfgdesc failed slot="); ser_h((u64)slot); ser_s("\\n");
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    u8 cfgval = cfg[5];
    if (devcls == 9) {
        if (!xh_set_config((int)slot, cfgval)) {
            ser_s("USB: hub set_config failed slot="); ser_h((u64)slot); ser_s("\\n");
            (void)xh_cmd(10, slot, 0, 0);
            return 0;
        }
        ser_s("USB: HUB port="); ser_h((u64)port); ser_s(" route="); ser_h((u64)route); ser_s(" slot="); ser_h((u64)slot); ser_s("\\n");
        xh_setup_hub((int)slot, port, route, tier, depth);
        return 1;
    }
    struct XhHidCand cand[XH_MAX_HID];
    int nc = xh_parse_config(cfg, tlen, cand, XH_MAX_HID);
    struct XhBotCand bot;
    int nb = xh_parse_bot(cfg, tlen, &bot);
    u16 dev_vid = (u16)(devdesc[8] | (devdesc[9] << 8));
    u16 dev_pid = (u16)(devdesc[10] | (devdesc[11] << 8));
    struct XhNetCand netc;
    int nnet = xh_parse_net(cfg, tlen, dev_vid, dev_pid, &netc);
    if (nc <= 0 && !nb && !nnet) {
        ser_s("USB: unsupported device cls="); ser_h((u64)devcls); ser_s(" port="); ser_h((u64)port);
        ser_s(" route="); ser_h((u64)route); ser_s("\\n");
        xh_last_final = 1;   /* recognized but not HID/net/MSC: don't keep resetting it */
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    xh_dbg_stage = 7;
    if (!xh_set_config((int)slot, cfgval)) {
        ser_s("USB: set_config failed slot="); ser_h((u64)slot); ser_s("\\n");
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    if (nnet && nb == 0 && nc == 0) {
        if (netc.kind == USB_NET_CDC && netc.alt > 0)
            (void)xh_control((int)slot, 0x01, 0x0B, (u16)netc.alt, (u16)netc.iface, 0, 0, 0);
        /* USB Ethernet NIC: bulk IN + bulk OUT (CDC ECM / RTL8152 / ASIX) */
        if (xh_net_n >= XH_MAX_NET) { (void)xh_cmd(10, slot, 0, 0); return 0; }
        int maxdci = netc.dci_in > netc.dci_out ? netc.dci_in : netc.dci_out;
        xh_zero_inctx();
        *(u32 *)(xh_inctx + 0) = 0;
        *(u32 *)(xh_inctx + 4) = 1u | (1u << netc.dci_in) | (1u << netc.dci_out);
        xh_build_slot_ctx_ex(speed, (u32)port, (u32)maxdci, 1, (int)slot, route, parent_slot, parent_port, 0);
        int ni = xh_net_n;
        struct XhNet *un = &xh_net[ni];
        k_memset(un, 0, sizeof(*un));
        un->used = 1; un->slot = (int)slot;
        xh_ring_init(&un->in, xh_net_in_mem[ni], XH_NET_RING_N);
        xh_ring_init(&un->out, xh_net_out_mem[ni], XH_NET_RING_N);
        u8 *epo = xh_in_ep(netc.dci_out);
        u8 *epi = xh_in_ep(netc.dci_in);
        xh_ep_ctx_type(epo, (u32)netc.maxout, (u64)un->out.buf | 1u, 0, 2);   /* Bulk OUT */
        xh_ep_ctx_type(epi, (u32)netc.maxin, (u64)un->in.buf | 1u, 0, 6);     /* Bulk IN */
        int cfgr = xh_cmd(12, slot, (u64)xh_inctx, 0);
        if (cfgr != 1) {
            ser_s("USB-NET: configure failed code="); ser_h((u64)(unsigned)cfgr); ser_s("\\n");
            un->used = 0;
            (void)xh_cmd(10, slot, 0, 0);
            return 0;
        }
        usb_net_add(netc.kind, (int)slot, netc.iface, netc.dci_in, netc.dci_out, netc.maxin, netc.maxout, dev_vid, dev_pid);
        return 1;
    }
    if (nb && nc == 0) {
        if (xh_bot_n >= XH_MAX_BOT) { (void)xh_cmd(10, slot, 0, 0); return 0; }
        int maxdci = bot.dci_in > bot.dci_out ? bot.dci_in : bot.dci_out;
        xh_zero_inctx();
        *(u32 *)(xh_inctx + 0) = 0;
        *(u32 *)(xh_inctx + 4) = 1u | (1u << bot.dci_in) | (1u << bot.dci_out);
        xh_build_slot_ctx(speed, (u32)port, (u32)maxdci, 1, (int)slot);
        struct XhBot *b = &xh_bot[xh_bot_n];
        k_memset(b, 0, sizeof(*b));
        b->used = 1; b->slot = (int)slot; b->iface = bot.iface;
        b->ep_in = bot.ep_in; b->ep_out = bot.ep_out;
        b->dci_in = bot.dci_in; b->dci_out = bot.dci_out;
        b->maxin = bot.maxin; b->maxout = bot.maxout;
        xh_ring_init(&b->in, xh_bot_in_mem[xh_bot_n], 64);
        xh_ring_init(&b->out, xh_bot_out_mem[xh_bot_n], 64);
        u8 *epo = xh_in_ep(b->dci_out);
        u8 *epi = xh_in_ep(b->dci_in);
        xh_ep_ctx_type(epo, (u32)b->maxout, (u64)b->out.buf | 1u, 0, 2);
        xh_ep_ctx_type(epi, (u32)b->maxin, (u64)b->in.buf | 1u, 0, 6);
        int cfgr = xh_cmd(12, slot, (u64)xh_inctx, 0);
        if (cfgr != 1) {
            ser_s("USB: storage configure failed code="); ser_h((u64)(unsigned)cfgr); ser_s("\\n");
            (void)xh_cmd(10, slot, 0, 0);
            return 0;
        }
        xh_bot_n++;
        ser_s("USB: port "); ser_h((u64)port); ser_s(" slot "); ser_h((u64)slot);
        ser_s(" BULK STORAGE dci_in="); ser_h((u64)b->dci_in); ser_s(" dci_out="); ser_h((u64)b->dci_out);
        ser_s(" maxin="); ser_h((u64)b->maxin); ser_s(" maxout="); ser_h((u64)b->maxout); ser_s("\\n");
        return 1;
    }
    int valid = 0;
    for (int i = 0; i < nc; i++) {
        if (cand[i].type == 0) cand[i].type = xh_hid_guess_type((int)slot, cand[i].iface, cand[i].maxpkt);
        if (cand[i].type == 1 || cand[i].type == 2) {
            if (cand[i].sub == 1 && (cand[i].proto == 1 || cand[i].proto == 2)) (void)xh_set_boot_proto((int)slot, (u8)cand[i].iface);
            else (void)xh_control((int)slot, 0x21, 0x0A, 0, (u16)cand[i].iface, 0, 0, 0);
            cand[i].dci = 2 * cand[i].ep_num + 1;
            valid++;
        }
    }
    if (valid == 0) { (void)xh_cmd(10, slot, 0, 0); return 0; }
    int maxdci = 1;
    for (int i = 0; i < nc; i++) if ((cand[i].type == 1 || cand[i].type == 2) && cand[i].dci > maxdci) maxdci = cand[i].dci;
    xh_zero_inctx();
    u32 add = 1u;
    for (int i = 0; i < nc; i++) if (cand[i].type == 1 || cand[i].type == 2) add |= 1u << cand[i].dci;
    *(u32 *)(xh_inctx + 0) = 0;
    *(u32 *)(xh_inctx + 4) = add;
    xh_build_slot_ctx(speed, (u32)port, (u32)maxdci, 1, (int)slot);
    int base_hid = xh_hid_n;
    for (int i = 0; i < nc; i++) {
        if (!(cand[i].type == 1 || cand[i].type == 2)) continue;
        if (xh_hid_n >= XH_MAX_HID) break;
        struct XhHid *h = &xh_hid[xh_hid_n];
        k_memset(h, 0, sizeof(*h));
        h->used = 1; h->slot = (int)slot; h->dci = cand[i].dci; h->ep_num = cand[i].ep_num;
        h->type = cand[i].type; h->maxpkt = cand[i].maxpkt; h->interval = cand[i].interval;
        h->iface = cand[i].iface;
        xh_ring_init(&h->ring, xh_hid_ring_mem[xh_hid_n], XH_HID_N);
        int interval = 1;
        if (speed >= 3) interval = cand[i].interval > 0 ? (cand[i].interval - 1) : 0;
        else {
            int bi = cand[i].interval > 0 ? cand[i].interval : 10;
            int lg = 0; while ((1 << (lg + 1)) <= bi && lg < 8) lg++;
            interval = lg + 3;
        }
        if (interval < 0) interval = 0;
        if (interval > 255) interval = 255;
        u8 *ep = xh_in_ep(cand[i].dci);
        xh_int_ep_ctx(ep, (u32)cand[i].dci, (u32)cand[i].maxpkt, (u64)h->ring.buf | 1u, (u32)interval, 1, speed == 4 ? 1 : 0);
        xh_hid_n++;
    }
    xh_dbg_stage = 8;
    int cfgr = xh_cmd(12, slot, (u64)xh_inctx, 0);
    if (cfgr != 1) {
        ser_s("USB: configure endpoint failed code="); ser_h((u64)(unsigned)cfgr);
        ser_s(" slot="); ser_h((u64)slot); ser_s(" route="); ser_h((u64)route); ser_s("\\n");
        for (int i = base_hid; i < xh_hid_n; i++) xh_hid[i].used = 0;
        xh_hid_n = base_hid;
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    for (int i = base_hid; i < xh_hid_n; i++) {
        struct XhHid *h = &xh_hid[i];
        xh_arm_hid(h);
        if (h->type == 1) xh_kbd_set_leds((int)slot, (u8)h->iface, 1);
        ser_s("USB: port "); ser_h((u64)port); ser_s(" slot "); ser_h((u64)slot);
        ser_s(h->type == 1 ? " KEYBOARD dci=" : " MOUSE dci="); ser_h((u64)h->dci);
        ser_s(" maxpkt="); ser_h((u64)h->maxpkt); ser_s("\\n");
    }
    return 1;
}

/* Periodic root-port rescan: recovers devices that only finish connecting after
 * port power-on (some USB2 keyboards/receivers need >150 ms), devices plugged in
 * after boot, and ports whose first reset/enumeration timed out. */
static void xh_rescan_tick(void) {
    if (!xh_ready || xh_ports <= 0) return;
    u64 now = boot_rdtsc();
    if (xh_scan_next && now < xh_scan_next) return;
    if (!xh_scan_next) xh_scan_next = now;
    for (int k = 0; k < 4; k++) {
        xh_scan_p++;
        if (xh_scan_p > xh_ports) xh_scan_p = 1;
        int p = xh_scan_p;
        if (xh_port_st[p] == 1 || xh_port_st[p] == 3) continue;   /* done or gave up: never touch */
        u64 preg = (u64)xh_op + 0x400 + (u64)(p - 1) * 0x10;
        u32 psc = xh_r32(preg);
        if (!(psc & 1u)) { xh_port_st[p] = 0; xh_port_tries[p] = 0; continue; }
        /* A device that still fails after 2 rescans is left alone.  Continuously
         * resetting a port keeps the device (and a boot USB stick!) re-enumerating,
         * which looks exactly like USB power being cut after boot. */
        if (xh_port_tries[p] >= 2) { xh_port_st[p] = 3; continue; }
        /* Wake a USB2 link from U2/U3 and keep port power on. */
        u32 pls = (psc >> 5) & 0xFu;
        if (pls >= 2 && pls <= 4) {
            xh_w32(preg, (psc & XH_NEUTRAL_MASK & ~(0xFu << 5)) | (1u << 9));
            xh_delay_ms(20);
            psc = xh_r32(preg);
        }
        if (!(psc & (1u << 9))) {
            xh_w32(preg, (psc & XH_NEUTRAL_MASK) | (1u << 9) | (1u << 17) | (1u << 18));
            xh_delay_ms(20);
            psc = xh_r32(preg);
            if (!(psc & 1u)) continue;
        }
        u64 backoff = boot_tsc_hz * (xh_port_tries[p] == 0 ? 2ULL : 5ULL);
        if (xh_port_st[p] == 2 && xh_port_try[p] && (now - xh_port_try[p]) < backoff) continue;
        ser_s("USB: rescan root port "); ser_h((u64)p); ser_s(" psc="); ser_h((u64)psc); ser_s("\\n");
        u32 speed = 0;
        if (!xh_port_reset(p, &speed)) {
            xh_port_try[p] = boot_rdtsc(); xh_port_tries[p]++;
            xh_port_st[p] = (xh_port_tries[p] >= 2) ? 3 : 2;
            continue;
        }
        ser_s("USB: rescan reset ok port="); ser_h((u64)p); ser_s(" speed="); ser_h((u64)speed); ser_s("\\n");
        int ok = xh_enumerate_device(p, 0, 0, 0, 0, (int)speed, 0);
        xh_port_st[p] = ok ? 1 : (xh_last_final ? 3 : 2);
        xh_port_try[p] = boot_rdtsc(); xh_port_tries[p]++;
        if (!ok && !xh_last_final && xh_port_tries[p] >= 2) xh_port_st[p] = 3;
        if (ok && xh_hid_n) ser_s("USB: HID ready after rescan\\n");
    }
    xh_scan_next = boot_rdtsc() + boot_tsc_hz / 4ULL;   /* 250 ms */
}
/* Boot-time controller discovery: don't assume a fixed board or BAR index.
 * Probe every memory BAR of a PCI class 0C/03/30 device and validate the xHCI
 * capability signature (CAPLENGTH + HCIVERSION + HCSPARAMS1 + DBOFF/RTSOFF)
 * before mapping/using it. Works for Intel/AMD/ASMedia/Etron/VIA/Renesas/Fresco
 * xHCI controllers on any PCI/PCIe bus. */
static int xh_bar_looks_valid(u64 bar) {
    if (!bar || (bar & 0xFu)) return 0;
    if (!mm_ensure_uncached(bar, 0x20000ULL)) return 0;
    u32 cap = xh_r32(bar);
    u32 caplen = cap & 0xFFu;
    u32 ver = (cap >> 16) & 0xFFFFu;
    if (caplen < 0x10u || caplen > 0x100u || (caplen & 3u)) return 0;
    if (ver < 0x0090u || ver > 0x0200u) return 0;          /* xHCI 0.96 .. 2.0 */
    u32 hcs1 = xh_r32(bar + 0x04);
    u32 maxports = (hcs1 >> 24) & 0xFFu;
    u32 maxslots = hcs1 & 0xFFu;
    if (maxports < 1 || maxports > 255 || maxslots < 1) return 0;
    u32 dboff = xh_r32(bar + 0x14);
    u32 rtsoff = xh_r32(bar + 0x18);
    if (dboff < 0x400u || rtsoff < 0x400u || dboff > 0x100000u || rtsoff > 0x100000u) return 0;
    if ((dboff & 3u) || (rtsoff & 3u)) return 0;
    return 1;
}
static u64 xh_find_bar(u8 bus, u8 dev, u8 fn, int *out_off) {
    for (int off = 0x10; off <= 0x24; off += 4) {
        u32 lo = pc_rd(bus, dev, fn, (u16)off);
        if (lo == 0xFFFFFFFFu) continue;                   /* unimplemented BAR */
        if (lo & 1u) continue;                             /* I/O BAR */
        u32 type = lo & 6u;
        if (type != 0u && type != 4u) continue;            /* 32-bit or 64-bit memory */
        if (type == 4u) {
            if (off + 4 > 0x24) continue;
            u32 hi = pc_rd(bus, dev, fn, (u16)(off + 4));
            u64 bar = ((u64)hi << 32) | (u64)(lo & ~0xFu);
            if (xh_bar_looks_valid(bar)) { if (out_off) *out_off = off; return bar; }
            off += 4;                                      /* skip upper half */
        } else {
            u64 bar = (u64)(lo & ~0xFu);
            if (xh_bar_looks_valid(bar)) { if (out_off) *out_off = off; return bar; }
        }
    }
    return 0;
}

static int xh_bringup(int *dev_found) {
    if (!boot_tsc_hz) boot_time_init();
    k_memset(xh_hid, 0, sizeof(xh_hid));
    xh_hid_n = 0;
    k_memset(xh_bot, 0, sizeof(xh_bot));
    xh_bot_n = 0;
    xh_ready = 0;
    int found = 0;
    for (int bus = 0; bus < 256 && !found; bus++) {
        for (int dev = 0; dev < 32 && !found; dev++) {
            for (int fn = 0; fn < 8 && !found; fn++) {
                u32 id = pc_rd((u8)bus, (u8)dev, (u8)fn, 0);
                if ((id & 0xFFFFu) == 0xFFFFu) { if (fn == 0) break; continue; }
                u32 cc = pc_class((u8)bus, (u8)dev, (u8)fn);
                if (((cc >> 24) & 0xFF) == 0x0C && ((cc >> 16) & 0xFF) == 0x03 &&
                    ((cc >> 8) & 0xFF) == 0x30) {
                    ser_s("USB: xHCI PCI "); ser_h((u64)bus); ser_s(":"); ser_h((u64)dev); ser_s("."); ser_h((u64)fn);
                    ser_s(" ID="); ser_h((u64)pc_vendor((u8)bus,(u8)dev,(u8)fn)); ser_s(":"); ser_h((u64)pc_device((u8)bus,(u8)dev,(u8)fn)); ser_s("\\n");
                    u8 b8 = (u8)bus, d8 = (u8)dev, f8 = (u8)fn;
                    /* Older Intel PCHs (Panther/Lynx/Wildcat Point) have EHCI companions;
                     * route all USB2/USB3 ports to xHCI using the firmware mask registers. */
                    if (pc_vendor(b8, d8, f8) == 0x8086) {
                        u16 did = pc_device(b8, d8, f8);
                        if (did == 0x1E31 || did == 0x1E26 || did == 0x8C31 ||
                            did == 0x9C31 || did == 0x9CB1) {
                            u32 m2 = pc_rd(b8, d8, f8, 0xD4);
                            if (m2 != 0xFFFFFFFFu && m2) pc_wr(b8, d8, f8, 0xD0, m2);
                            u32 m3 = pc_rd(b8, d8, f8, 0xDC);
                            if (m3 != 0xFFFFFFFFu && m3) pc_wr(b8, d8, f8, 0xD8, m3);
                            ser_s("USB: Intel PCH port routing applied\n");
                        }
                    }
                    /* Force PCI power state D0 (firmware may leave xHC runtime suspended). */
                    {
                        u8 cap = (u8)(pc_rd(b8, d8, f8, 0x34) & 0xFCu);
                        for (int cg = 0; cg < 48 && cap >= 0x40; cg++) {
                            u32 cw = pc_rd(b8, d8, f8, cap);
                            if ((cw & 0xFFu) == 0x01u) {
                                u16 pmoff = (u16)(cap + 4u);
                                u32 pm = pc_rd(b8, d8, f8, pmoff);
                                pc_wr(b8, d8, f8, pmoff, (pm & ~3u) | 0u);
                                break;
                            }
                            cap = (u8)((cw >> 8) & 0xFCu);
                        }
                    }
                    pc_enable(b8, d8, f8);
                    ser_s("USB: cfg cmd="); ser_h((u64)pc_rd(b8, d8, f8, 0x04)); ser_s("\n");
                    int baroff = -1;
                    u64 bar = xh_find_bar(b8, d8, f8, &baroff);
                    ser_s("USB: xHCI BAR found at cfg 0x"); ser_h((u64)(baroff >= 0 ? baroff : 0));
                    ser_s(" = "); ser_h(bar); ser_s("\n");
                    if (!bar) {
                        ser_s("USB: no valid xHCI MMIO BAR (invalid signature)\n");
                        continue;
                    }
                    if (!mm_ensure_uncached(bar, 16ULL * 1024 * 1024)) {
                        ser_s("USB: xHCI BAR map failed\n");
                        continue;
                    }
                    xh_mmio = bar;
                    xh_cap = (volatile u8 *)bar;
                    u8 caplen = *xh_cap;
                    if (caplen < 0x20u || caplen > 0xC0u) {
                        ser_s("USB: bad CAPLENGTH "); ser_h((u64)caplen); ser_s("\n");
                        continue;
                    }
                    xh_op = xh_cap + caplen;
                    u32 dboff = xh_r32(bar + 0x14), rtsoff = xh_r32(bar + 0x18);
                    if (!dboff || !rtsoff || dboff > 0x100000u || rtsoff > 0x100000u) {
                        ser_s("USB: bad DBOFF/RTSOFF\n");
                        continue;
                    }
                    xh_db = bar + (u64)dboff;
                    xh_rt = (volatile u8 *)(bar + rtsoff);
                    ser_s("USB: caps caplen="); ser_h((u64)caplen);
                    ser_s(" ver="); ser_h((u64)((xh_r32(bar) >> 16) & 0xFFFFu));
                    ser_s(" dboff="); ser_h((u64)dboff); ser_s(" rtsoff="); ser_h((u64)rtsoff); ser_s("\n");
                    u32 hcc1 = xh_r32(bar + 0x10);
                    xh_csz = (hcc1 & (1u << 2)) ? 64 : 32;      /* HCCPARAMS1.CSZ */
                    u32 ecp = ((hcc1 >> 16) & 0xFFFFu) * 4u;
                    if (ecp >= 0x100000u) ecp = 0;
                    ser_s("USB: HCCPARAMS1="); ser_h((u64)hcc1); ser_s(" CSZ="); ser_h((u64)xh_csz);
                    ser_s(" xECP="); ser_h((u64)ecp); ser_s("\n");
                    /* xHCI extended capabilities: USB Legacy Support has ID 1 (NOT 2;
                     * ID 2 is Supported Protocol).  Assert OS ownership, wait for
                     * BIOSOWNED to clear, disable the four SMI enables and clear all
                     * pending SMI status bits (upper 16 bits are RW1C).  Leaving SMI
                     * enabled lets firmware SMM steal/power down USB after boot. */
                    for (int guard = 0; ecp && guard < 64; guard++) {
                        u32 capd = xh_r32(bar + (u64)ecp);
                        u8 capid = (u8)(capd & 0xFFu);
                        u8 nxt = (u8)((capd >> 8) & 0xFFu);
                        if (capid == 1) {
                            u32 legsup = xh_r32(bar + (u64)ecp);
                            if (legsup != 0xFFFFFFFFu) {
                                u32 bios = (legsup & (1u << 16)) ? 1u : 0u;
                                xh_w32(bar + (u64)ecp, legsup | (1u << 24));   /* OSOWNED=1 */
                                if (bios) {
                                    u64 th = boot_rdtsc();
                                    while ((xh_r32(bar + (u64)ecp) & (1u << 16)) && !xh_timeout(th, 1000)) {
                                        __asm__ volatile("pause");
                                    }
                                }
                                u32 ctl = xh_r32(bar + (u64)ecp + 4u);
                                ctl = (ctl & ~0x0000000Fu) | 0xFFFF0000u;      /* SMI off + clear events */
                                xh_w32(bar + (u64)ecp + 4u, ctl);
                                ser_s("USB: LEGSUP "); ser_s(bios ? "BIOS->OS handoff\n" : "OS owned\n");
                                if (xh_r32(bar + (u64)ecp) & (1u << 16)) ser_s("USB: LEGSUP BIOSOWNED still set\n");
                            }
                        }
                        if (!nxt) break;
                        ecp += (u32)nxt * 4u;
                    }
                    /* Wait for CNR=0, halt, reset.  Intel xHCI needs >=1 ms after
                     * asserting HCRST before the next HC register read. */
                    u64 th = boot_rdtsc();
                    while ((xh_r32((u64)xh_op + 0x04) & (1u << 11)) && !xh_timeout(th, 500)) __asm__ volatile("pause");
                    u32 cmd = xh_r32((u64)xh_op + 0x00);
                    xh_w32((u64)xh_op + 0x00, cmd & ~(1u | 4u));
                    th = boot_rdtsc();
                    while (!(xh_r32((u64)xh_op + 0x04) & 1u) && !xh_timeout(th, 200)) __asm__ volatile("pause");
                    xh_w32((u64)xh_op + 0x00, 2u);                 /* HCRST with RS=0 */
                    xh_delay_ms(1);
                    int rst_ok = 0;
                    th = boot_rdtsc();
                    while (!xh_timeout(th, 500)) {
                        if (!(xh_r32((u64)xh_op + 0x00) & 2u)) { rst_ok = 1; break; }
                        __asm__ volatile("pause");
                    }
                    int cnr_ok = 0;
                    th = boot_rdtsc();
                    while (!xh_timeout(th, 1000)) {
                        if (!(xh_r32((u64)xh_op + 0x04) & (1u << 11))) { cnr_ok = 1; break; }
                        __asm__ volatile("pause");
                    }
                    ser_s("USB: reset "); ser_s(rst_ok ? "ok" : "HCRST-timeout");
                    ser_s(cnr_ok ? " ready\n" : " CNR-timeout\n");
                    boot_status(cnr_ok ? "USB: xHCI reset ok" : "USB: xHCI reset timeout");
                    if (!cnr_ok) continue;
                    u32 hcs1 = xh_r32(bar + 0x04);
                    xh_ports = (int)((hcs1 >> 24) & 0xFF);
                    if (xh_ports > 255) xh_ports = 255;
                    u32 maxslots = hcs1 & 0xFFu;
                    if (maxslots == 0) maxslots = 1;
                    if (maxslots > 64) maxslots = 64;
                    /* scratchpad buffers (only when controller declares them) */
                    u32 hcs2 = xh_r32(bar + 0x08);
                    int nsp = (int)((hcs2 & 0x1Fu) | (((hcs2 >> 21) & 0x1Fu) << 5));
                    k_memset(xh_dcbaa, 0, sizeof(xh_dcbaa));
                    if (nsp > 0) {
                        if (nsp > 128) nsp = 128;
                        for (int i = 0; i < nsp; i++) xh_sp_array[i] = (u64)xh_sp_pages[i];
                        xh_dcbaa[0] = (u64)xh_sp_array;
                    }
                    ser_s("USB: scratchpads="); ser_h((u64)nsp); ser_s(" ports="); ser_h((u64)xh_ports);
                    ser_s(" maxslots="); ser_h((u64)maxslots); ser_s("\n");
                    /* Program CONFIG, DCBAA, command ring, event ring, interrupter */
                    xh_w32((u64)xh_op + 0x38, maxslots);            /* CONFIG.MaxSlotsEn */
                    xh_w64((u64)xh_op + 0x30, (u64)xh_dcbaa);       /* DCBAAP */
                    xh_ring_init(&xh_cmdr, xh_cmd_ring, XH_CMD_N);
                    k_memset(xh_er_ring, 0, sizeof(xh_er_ring));
                    xh_er_idx = 0; xh_er_cycle = 1;
                    xh_erst[0] = (u64)xh_er_ring;
                    xh_erst[1] = (u64)XH_ER_N;
                    __asm__ volatile("mfence":::"memory");
                    /* runtime interrupter 0 starts at RTSOFF + 0x20 */
                    xh_w32((u64)xh_rt + 0x20, 1);                   /* IMAN: clear IP, IE=0 */
                    xh_w32((u64)xh_rt + 0x24, 0);                   /* IMOD */
                    xh_w32((u64)xh_rt + 0x28, 1);                   /* ERSTSZ */
                    xh_w64((u64)xh_rt + 0x30, (u64)xh_erst);        /* ERSTBA */
                    xh_w64((u64)xh_rt + 0x38, (u64)xh_er_ring | 8u);/* ERDP */
                    xh_w64((u64)xh_op + 0x18, (u64)xh_cmdr.buf | 1u);/* CRCR, RCS=1 */
                    __asm__ volatile("mfence":::"memory");
                    cmd = xh_r32((u64)xh_op + 0x00);
                    xh_w32((u64)xh_op + 0x00, (cmd & ~4u) | 1u);    /* RS=1, INTE=0 */
                    int run_ok = 0;
                    th = boot_rdtsc();
                    while (!xh_timeout(th, 500)) {
                        if (!(xh_r32((u64)xh_op + 0x04) & 1u)) { run_ok = 1; break; }
                        __asm__ volatile("pause");
                    }
                    ser_s("USB: run "); ser_s(run_ok ? "ok" : "HALT-timeout"); ser_s("\n");
                    boot_status(run_ok ? "USB: xHCI running, scanning ports" : "USB: xHCI failed to run");
                    if (!run_ok) continue;
                    xh_delay_ms(10);
                    xh_ready = 1;
                    xh_dbg_ccs = 0; xh_dbg_fail = 0; xh_dbg_last_err = 0;
                    xh_dbg_rstfail = 0; xh_dbg_enumfail = 0; xh_dbg_stage = 0;
                    xh_dbg_ctl = 0; xh_dbg_eval = 0; xh_dbg_speed = 0;
                    /* Pass 1: ensure every root port is powered (PP=1) and let
                     * USB2 PHYs settle.  Do NOT turn PP off first: on boards
                     * with per-port power switches a 100ms off-pulse makes the
                     * device drop off the bus and some keyboards never recover
                     * by the time we reset the port. */
                    const u32 pscan_chg = (1u << 17) | (1u << 18) | (1u << 19) |
                                          (1u << 20) | (1u << 21) | (1u << 22) | (1u << 23);
                    const u32 pkeep = XH_NEUTRAL_MASK;
                    for (int p = 1; p <= xh_ports; p++) {
                        u64 preg = (u64)xh_op + 0x400 + (u64)(p - 1) * 0x10;
                        u32 psc = xh_r32(preg);
                        xh_w32(preg, (psc & pkeep) | (1u << 9) | pscan_chg);
                    }
                    xh_delay_ms(250);
                    for (int p = 1; p <= xh_ports; p++) {
                        u64 preg = (u64)xh_op + 0x400 + (u64)(p - 1) * 0x10;
                        if (xh_r32(preg) & 1u) xh_dbg_ccs++;
                    }
                    if (xh_dbg_ccs == 0) {
                        /* Some USB2 devices only finish connect debounce later. */
                        xh_delay_ms(1200);
                        for (int p = 1; p <= xh_ports; p++) {
                            u64 preg = (u64)xh_op + 0x400 + (u64)(p - 1) * 0x10;
                            if (xh_r32(preg) & 1u) xh_dbg_ccs++;
                        }
                    }
                    ser_s("USB: ports="); ser_h((u64)xh_ports); ser_s(" ccs="); ser_h((u64)xh_dbg_ccs);
                    ser_s(" ppc="); ser_h((u64)((xh_r32(bar + 0x10) >> 3) & 1u)); ser_s("\n");
                    for (int p = 1; p <= xh_ports; p++) {
                        u64 preg = (u64)xh_op + 0x400 + (u64)(p - 1) * 0x10;
                        ser_s("USB: P"); ser_h((u64)p); ser_s("="); ser_h((u64)xh_r32(preg)); ser_s("\n");
                    }
                    k_memset(xh_port_st, 0, sizeof(xh_port_st));
                    k_memset(xh_port_tries, 0, sizeof(xh_port_tries));
                    k_memset(xh_port_try, 0, sizeof(xh_port_try));
                    xh_scan_next = 0; xh_scan_p = 0;
                    /* Pass 2: reset and enumerate connected ports */
                    for (int p = 1; p <= xh_ports; p++) {
                        u64 preg = (u64)xh_op + 0x400 + (u64)(p - 1) * 0x10;
                        u32 psc = xh_r32(preg);
                        if (!(psc & 1u)) continue;
                        ser_s("USB: device on root port "); ser_h((u64)p);
                        ser_s(" psc="); ser_h((u64)psc); ser_s("\n");
                        u32 speed = 0;
                        if (!xh_port_reset(p, &speed)) {
                            ser_s("USB: port reset failed psc="); ser_h((u64)xh_r32(preg)); ser_s("\n");
                            xh_port_st[p] = 2; xh_port_try[p] = boot_rdtsc(); xh_port_tries[p] = 1;
                            xh_dbg_fail++; xh_dbg_rstfail++; continue;
                        }
                        ser_s("USB: port reset ok speed="); ser_h((u64)speed); ser_s("\n");
                        int ok = xh_enumerate_device(p, 0, 0, 0, 0, (int)speed, 0);
                        xh_port_st[p] = ok ? 1 : (xh_last_final ? 3 : 2);
                        xh_port_try[p] = boot_rdtsc(); xh_port_tries[p] = 1;
                        if (!ok) { xh_dbg_fail++; xh_dbg_enumfail++; }
                    }
                    if (xh_hid_n) boot_status("USB: HID keyboard/mouse detected");
                    else {
                        char st[96]; int sn = 0; st[0] = 0;
                        xh_cat_u32(st, &sn, "USB: no HID p=", (u32)xh_ports, sizeof(st));
                        xh_cat_u32(st, &sn, " c=", (u32)xh_dbg_ccs, sizeof(st));
                        xh_cat_u32(st, &sn, " r=", (u32)xh_dbg_rstfail, sizeof(st));
                        xh_cat_u32(st, &sn, " e=", (u32)xh_dbg_enumfail, sizeof(st));
                        xh_cat_u32(st, &sn, " s=", (u32)xh_dbg_stage, sizeof(st));
                        xh_cat_u32(st, &sn, " v=", (u32)xh_dbg_speed, sizeof(st));
                        xh_cat_u32(st, &sn, " ev=", (u32)(xh_dbg_eval & 0xFFFF), sizeof(st));
                        boot_status(st);
                    }
                    found = 1;
                }
                if (fn == 0 && ((pc_rd((u8)bus, (u8)dev, 0, 0x0C) >> 16) & 0x80) == 0) break;
            }
        }
    }
    if (xh_bot_n > 0) {
        ser_s("USB: mass storage devices="); ser_h((u64)xh_bot_n); ser_s("\\n");
        dk_usb_init_dev = usb_msc_init_dev;
        dk_usb_rw = usb_msc_rw;
    }
    if (xh_hid_n > 0 || xh_bot_n > 0) ser_s("USB: devices active\\n");
    else ser_s("USB: no HID/storage device enumerated (PS/2 fallback only)\\n");
    *dev_found = xh_hid_n + xh_bot_n;
    return found;
}

/* ============================================================================
 * EHCI (USB 2.0) companion controller — high-speed HID fallback for boards
 * whose firmware routes USB2 ports to EHCI instead of xHCI.
 * Implements synchronous async-QH control transfers and periodic interrupt
 * QHs for boot-protocol keyboards/mice. High-speed devices only (EHCI does
 * not directly handle full/low-speed devices; those need UHCI/OHCI or xHCI).
 * ========================================================================== */
struct eh_qtd { u32 next, alt, token, buf[5]; };
struct eh_qh  { u32 horiz, info1, info2, cur, next, alt, token, buf[5]; };
static struct eh_qtd eh_ctrl_qtd[3] __attribute__((aligned(32)));
static struct eh_qh  eh_ctrl_qh __attribute__((aligned(32)));
static u8 eh_setup_buf[8] __attribute__((aligned(16)));
static u8 eh_cbuf[512] __attribute__((aligned(16)));
static u32 eh_periodic[1024] __attribute__((aligned(4096)));
static struct eh_qh  eh_intr_qh[4] __attribute__((aligned(32)));
static struct eh_qtd eh_intr_qtd[4] __attribute__((aligned(32)));
static u8 eh_intr_buf[4][64] __attribute__((aligned(16)));
static u8 eh_prev_keys[4][6];
static int eh_hid_used[4], eh_hid_type[4], eh_hid_addr[4], eh_hid_ep[4], eh_hid_maxpkt[4], eh_hid_toggle[4], eh_hid_seen[4];
static u64 eh_mmio;
static int eh_ready, eh_hid_n, eh_nports, eh_next_addr;

static u32 eh_r32(u32 off) { return *(volatile u32 *)(eh_mmio + off); }
static void eh_w32(u32 off, u32 v) { *(volatile u32 *)(eh_mmio + off) = v; __asm__ volatile("mfence" ::: "memory"); }
static void eh_spin_ms(int ms) {
    if (!boot_tsc_hz) boot_time_init();
    u64 t = boot_rdtsc() + (boot_tsc_hz / 1000ULL) * (u64)ms;
    while (boot_rdtsc() < t) __asm__ volatile("pause");
}
static u32 eh_qtd_addr(struct eh_qtd *q) { return (u32)(u64)q; }
static u32 eh_qh_addr(struct eh_qh *q) { return (u32)(u64)q; }

/* One synchronous control transfer on EHCI async schedule (high-speed EP0). */
static int eh_control(int addr, u8 bm, u8 req, u16 val, u16 idx, u16 wlen, u8 *data) {
    if (!eh_ready || addr < 0 || addr > 127) return -1;
    eh_setup_buf[0] = bm; eh_setup_buf[1] = req;
    eh_setup_buf[2] = (u8)val; eh_setup_buf[3] = (u8)(val >> 8);
    eh_setup_buf[4] = (u8)idx; eh_setup_buf[5] = (u8)(idx >> 8);
    eh_setup_buf[6] = (u8)wlen; eh_setup_buf[7] = (u8)(wlen >> 8);
    for (int i = 0; i < 3; i++) { eh_ctrl_qtd[i].next = 1; eh_ctrl_qtd[i].alt = 1; eh_ctrl_qtd[i].token = 0; for (int k = 0; k < 5; k++) eh_ctrl_qtd[i].buf[k] = 0; }
    struct eh_qtd *q = eh_ctrl_qtd;
    int qi = 0;
    /* SETUP stage */
    q[0].next = eh_qtd_addr(&q[1]); q[0].alt = 1;
    q[0].token = (8u << 16) | (2u << 8) | (3u << 10) | 0x80u;   /* PID SETUP, toggle 0, active */
    q[0].buf[0] = (u32)(u64)eh_setup_buf;
    if (wlen > 0) {
        u32 pid = (bm & 0x80u) ? 1u : 0u;                        /* IN or OUT */
        q[1].next = eh_qtd_addr(&q[2]); q[1].alt = 1;
        q[1].token = ((u32)wlen << 16) | (pid << 8) | (3u << 10) | 0x80u | 0x80000000u;
        q[1].buf[0] = (u32)(u64)(data ? data : eh_cbuf);
        q[2].next = 1; q[2].alt = 1;
        q[2].token = ((pid ? 0u : 1u) << 8) | (3u << 10) | 0x80u | 0x80000000u; /* status opposite dir */
        qi = 2;
    } else {
        q[1].next = 1; q[1].alt = 1;
        q[1].token = (1u << 8) | (3u << 10) | 0x80u | 0x80000000u;  /* status IN, toggle 1 */
        qi = 1;
    }
    /* async QH points at the first qTD; info1 device addr, ep0, high-speed */
    eh_ctrl_qh.horiz = eh_qh_addr(&eh_ctrl_qh) | 2u;
    eh_ctrl_qh.info1 = (u32)(addr & 0x7F) | (2u << 12) | (1u << 15);
    eh_ctrl_qh.info2 = 0;
    eh_ctrl_qh.cur = 0;
    eh_ctrl_qh.next = eh_qtd_addr(&q[0]); eh_ctrl_qh.alt = 1;
    eh_ctrl_qh.token = q[0].token; eh_ctrl_qh.buf[0] = q[0].buf[0];
    for (int k = 1; k < 5; k++) eh_ctrl_qh.buf[k] = 0;
    eh_w32(0x38, eh_qh_addr(&eh_ctrl_qh));
    __asm__ volatile("mfence" ::: "memory");
    u64 t0 = boot_rdtsc(), lim = (boot_tsc_hz ? boot_tsc_hz : 1000000ULL) / 3ULL; /* 330 ms max */
    while (q[qi].token & 0x80u) { if (boot_rdtsc() - t0 > lim) return -2; __asm__ volatile("pause"); }
    for (int i = 0; i <= qi; i++) if (q[i].token & 0x78u) return -3;  /* halt/dbe/babble/xact/mmf */
    int rem = (int)((q[1].token >> 16) & 0x7FFFu);
    if (wlen > 0) return (int)wlen - rem;
    return 0;
}

static int ehci_bringup(int *dev_found) {
    if (!boot_tsc_hz) boot_time_init();
    eh_ready = 0; eh_hid_n = 0; eh_next_addr = 1;
    k_memset(eh_hid_used, 0, sizeof(eh_hid_used));
    for (int bus = 0; bus < 256 && !eh_ready; bus++) {
        for (int dev = 0; dev < 32 && !eh_ready; dev++) {
            for (int fn = 0; fn < 8 && !eh_ready; fn++) {
                u32 id = pc_rd((u8)bus, (u8)dev, (u8)fn, 0);
                if ((id & 0xFFFFu) == 0xFFFFu) { if (fn == 0) break; continue; }
                u32 cc = pc_class((u8)bus, (u8)dev, (u8)fn);
                if (((cc >> 24) & 0xFF) != 0x0C || ((cc >> 16) & 0xFF) != 0x03 || ((cc >> 8) & 0xFF) != 0x20) continue;
                u8 b8 = (u8)bus, d8 = (u8)dev, f8 = (u8)fn;
                pc_enable(b8, d8, f8);
                u32 bar = pc_rd(b8, d8, f8, 0x10) & ~0xFu;
                if (!bar) continue;
                if (!mm_ensure_uncached((u64)bar, 0x1000ULL)) continue;
                eh_mmio = (u64)bar;
                ser_s("EHCI PCI "); ser_h((u64)b8); ser_s(":"); ser_h((u64)d8); ser_s("."); ser_h((u64)f8); ser_s(" BAR="); ser_h((u64)bar); ser_s("\n");
                eh_w32(0x28, 0);                                    /* USBINTR = 0 (polling) */
                if (eh_r32(0x20) & 1u) { eh_w32(0x20, eh_r32(0x20) & ~1u); eh_spin_ms(20); }
                eh_w32(0x20, 2u);                                   /* HCRESET */
                u64 th = boot_rdtsc();
                while (eh_r32(0x20) & 2u) { if (boot_rdtsc() - th > (boot_tsc_hz ? boot_tsc_hz / 5ULL : 2000000ULL)) break; __asm__ volatile("pause"); }
                eh_spin_ms(5);
                u32 hcs = eh_r32(0x04);
                eh_nports = (int)(hcs & 0xFu); if (!eh_nports) eh_nports = 1;
                int ncc = (int)((hcs >> 12) & 0xFu);
                k_memset(eh_periodic, 0, sizeof(eh_periodic));
                for (int i = 0; i < 1024; i++) eh_periodic[i] = 1u;
                eh_ctrl_qh.horiz = eh_qh_addr(&eh_ctrl_qh) | 2u;
                eh_ctrl_qh.info1 = 1u << 15; eh_ctrl_qh.info2 = 0; eh_ctrl_qh.cur = 0;
                eh_ctrl_qh.next = 1; eh_ctrl_qh.alt = 1; eh_ctrl_qh.token = 0;
                for (int k = 0; k < 5; k++) eh_ctrl_qh.buf[k] = 0;
                eh_w32(0x34, (u32)(u64)eh_periodic);                /* PERIODICLISTBASE */
                eh_w32(0x38, eh_qh_addr(&eh_ctrl_qh));              /* ASYNCLISTADDR */
                eh_w32(0x40, 1u);                                   /* CONFIGFLAG: route ports to EHCI */
                eh_w32(0x20, (8u << 16) | (1u << 5) | 1u);          /* ITC=8, ASE=1, PSE=0, RS=1 */
                eh_spin_ms(15);
                ser_s("EHCI: ports="); ser_h((u64)eh_nports); ser_s(" companions="); ser_h((u64)ncc); ser_s(" sts="); ser_h((u64)eh_r32(0x24)); ser_s("\n");
                eh_ready = 1;
                /* Enable port power on every root port first (CCS may only become valid after PP). */
                for (int p = 1; p <= eh_nports; p++) {
                    u32 pr = 0x44u + (u32)(p - 1) * 4u;
                    u32 psc = eh_r32(pr);
                    if (!(psc & (1u << 12))) eh_w32(pr, (psc & (1u << 12)) | (1u << 12) | 2u);
                }
                eh_spin_ms(30);
                /* Reset connected ports and enumerate high-speed devices. */
                for (int p = 1; p <= eh_nports; p++) {
                    u32 pr = 0x44u + (u32)(p - 1) * 4u;
                    u32 psc = eh_r32(pr);
                    if (!(psc & 1u)) continue;
                    if (!(psc & (1u << 12))) { eh_w32(pr, (psc & (1u << 12)) | (1u << 12) | 2u); eh_spin_ms(25); psc = eh_r32(pr); }
                    ser_s("EHCI: port "); ser_h((u64)p); ser_s(" connected psc="); ser_h((u64)psc); ser_s("\n");
                    eh_w32(pr, (psc & (1u << 12)) | (1u << 8) | 2u); /* PR=1, PP, clear CSC */
                    eh_spin_ms(60);
                    u32 q = eh_r32(pr);
                    eh_w32(pr, (q & (1u << 12)) | 2u);                /* clear PR, clear CSC */
                    eh_spin_ms(8);
                    u32 f = eh_r32(pr);
                    int hs = (f & (1u << 2)) ? 1 : 0;
                    ser_s("EHCI: port "); ser_h((u64)p); ser_s(" psc="); ser_h((u64)f); ser_s(" high_speed="); ser_h((u64)hs); ser_s("\n");
                    if (!hs) continue;                                 /* full/low-speed needs companion or xHCI */
                    int addr = eh_next_addr++;
                    if (addr > 7) break;
                    k_memset(eh_cbuf, 0, 64);
                    int r = eh_control(0, 0x80, 6, 0x0100, 0, 18, eh_cbuf);
                    if (r < 8) { ser_s("EHCI: GET_DESC failed r="); ser_h((u64)(r < 0 ? -r : r)); ser_s("\n"); continue; }
                    u16 vid = (u16)(eh_cbuf[8] | (eh_cbuf[9] << 8)), pid = (u16)(eh_cbuf[10] | (eh_cbuf[11] << 8));
                    ser_s("EHCI: device "); ser_h((u64)vid); ser_s(":"); ser_h((u64)pid); ser_s("\n");
                    (void)eh_control(0, 0x00, 5, (u16)addr, 0, 0, 0); /* SET_ADDRESS */
                    eh_spin_ms(5);
                    r = eh_control(addr, 0x80, 6, 0x0200, 0, 9, eh_cbuf);
                    if (r < 9) { ser_s("EHCI: CFG header failed\n"); continue; }
                    int total = eh_cbuf[2] | (eh_cbuf[3] << 8); if (total > 255) total = 255;
                    r = eh_control(addr, 0x80, 6, 0x0200, 0, (u16)total, eh_cbuf);
                    if (r < 9) continue;
                    u8 cfgval = eh_cbuf[5];
                    int found_hid = 0, iface = 0, htype = 0, hep = 0, hmax = 0;
                    int pos = 0, cur_iface = -1, cur_class = 0, cur_sub = 0, cur_proto = 0;
                    while (pos + 2 <= total) {
                        int dl = eh_cbuf[pos], dt = eh_cbuf[pos + 1];
                        if (dl < 2 || pos + dl > total) break;
                        if (dt == 4 && dl >= 9) { cur_iface = eh_cbuf[pos + 2]; cur_class = eh_cbuf[pos + 5]; cur_sub = eh_cbuf[pos + 6]; cur_proto = eh_cbuf[pos + 7]; }
                        else if (dt == 5 && dl >= 7 && cur_class == 3 && cur_sub == 1 && (cur_proto == 1 || cur_proto == 2)) {
                            int ea = eh_cbuf[pos + 2], attr = eh_cbuf[pos + 3];
                            int mp = eh_cbuf[pos + 4] | (eh_cbuf[pos + 5] << 8);
                            if ((attr & 3) == 3 && (ea & 0x80) && mp > 0 && mp <= 64) { found_hid = 1; iface = cur_iface; htype = cur_proto; hep = ea & 0x0F; hmax = mp; break; }
                        }
                        pos += dl;
                    }
                    if (!found_hid) { ser_s("EHCI: non-HID high-speed device, skipped\n"); continue; }
                    (void)eh_control(addr, 0x00, 9, (u16)cfgval, 0, 0, 0); /* SET_CONFIGURATION */
                    eh_spin_ms(10);
                    (void)eh_control(addr, 0x21, 0x0B, 0, (u16)iface, 0, 0); /* SET_PROTOCOL boot */
                    (void)eh_control(addr, 0x21, 0x0A, 0, (u16)iface, 0, 0); /* SET_IDLE 0 */
                    if (eh_hid_n >= 4) continue;
                    int hi = eh_hid_n++;
                    eh_hid_used[hi] = 1; eh_hid_type[hi] = htype; eh_hid_addr[hi] = addr; eh_hid_ep[hi] = hep;
                    eh_hid_maxpkt[hi] = hmax; eh_hid_toggle[hi] = 0; eh_hid_seen[hi] = 0;
                    k_memset(eh_prev_keys[hi], 0, 6);
                    k_memset(&eh_intr_qh[hi], 0, sizeof(eh_intr_qh[hi]));
                    k_memset(&eh_intr_qtd[hi], 0, sizeof(eh_intr_qtd[hi]));
                    eh_intr_qh[hi].info1 = (u32)addr | ((u32)hep << 8) | (2u << 12); /* HS, DTC=0 (sw toggle) */
                    eh_intr_qh[hi].info2 = 0x01u;                                   /* S-mask uframe 0 */
                    ser_s("EHCI: HID "); ser_s(htype == 1 ? "keyboard" : "mouse"); ser_s(" addr="); ser_h((u64)addr); ser_s(" ep="); ser_h((u64)hep); ser_s(" maxpkt="); ser_h((u64)hmax); ser_s("\n");
                    (void)vid; (void)pid;
                }
                /* Build periodic QH chain and frame list, then start PSE. */
                for (int i = 0; i < eh_hid_n; i++) {
                    int hi = i;
                    eh_intr_qh[hi].horiz = (i + 1 < eh_hid_n) ? (eh_qh_addr(&eh_intr_qh[i + 1]) | 2u) : 1u;
                    eh_intr_qtd[hi].next = 1; eh_intr_qtd[hi].alt = 1;
                    u32 tok = ((u32)eh_hid_maxpkt[hi] << 16) | (1u << 8) | (3u << 10) | 0x80u | ((u32)eh_hid_toggle[hi] << 31);
                    eh_intr_qtd[hi].token = tok; eh_intr_qtd[hi].buf[0] = (u32)(u64)eh_intr_buf[hi];
                    eh_intr_qh[hi].next = eh_qtd_addr(&eh_intr_qtd[hi]); eh_intr_qh[hi].alt = 1;
                    eh_intr_qh[hi].token = tok; eh_intr_qh[hi].buf[0] = eh_intr_qtd[hi].buf[0];
                }
                if (eh_hid_n > 0) {
                    u32 head = eh_qh_addr(&eh_intr_qh[0]) | 2u;
                    for (int i = 0; i < 1024; i++) eh_periodic[i] = head;
                    __asm__ volatile("mfence" ::: "memory");
                    eh_w32(0x34, (u32)(u64)eh_periodic);
                    eh_w32(0x20, eh_r32(0x20) | (1u << 4));      /* PSE=1 */
                    eh_spin_ms(10);
                }
                *dev_found += eh_hid_n;
                if (eh_hid_n > 0) boot_status("USB: EHCI HID keyboard/mouse detected");
            }
        }
    }
    return eh_ready;
}

static void ehci_poll(void) {
    if (!eh_ready || eh_hid_n == 0) return;
    for (int i = 0; i < eh_hid_n; i++) {
        if (!eh_hid_used[i]) continue;
        struct eh_qtd *q = &eh_intr_qtd[i];
        u32 tok = q->token;
        if (tok & 0x80u) continue;                 /* still active */
        int err = (int)(tok & 0x78u);
        int rem = (int)((tok >> 16) & 0x7FFFu);
        int len = eh_hid_maxpkt[i] - rem;
        if (!err && len >= 3) {
            if (!eh_hid_seen[i]) { eh_hid_seen[i] = 1; ser_s(eh_hid_type[i] == 1 ? "USB: EHCI first keyboard report len=" : "USB: EHCI first mouse report len="); ser_h((u64)len); ser_s("\n"); }
            if (eh_hid_type[i] == 1) {
                struct XhHid kh; k_memset(&kh, 0, sizeof(kh));
                for (int k = 0; k < 6; k++) kh.prev_keys[k] = eh_prev_keys[i][k];
                xh_kbd_report(&kh, eh_intr_buf[i], len);
                for (int k = 0; k < 6; k++) eh_prev_keys[i][k] = kh.prev_keys[k];
            } else if (eh_hid_type[i] == 2) xh_mouse_report(0, eh_intr_buf[i], len);
        }
        if (!err) eh_hid_toggle[i] ^= 1;
        else eh_hid_toggle[i] = 0;
        u32 nt = ((u32)eh_hid_maxpkt[i] << 16) | (1u << 8) | (3u << 10) | 0x80u | ((u32)eh_hid_toggle[i] << 31);
        q->token = nt;
        struct eh_qh *qh = &eh_intr_qh[i];
        qh->next = eh_qtd_addr(q); qh->alt = 1; qh->token = nt; qh->buf[0] = q->buf[0];
        __asm__ volatile("mfence" ::: "memory");
    }
}

static int usb_init(void) {
    int n = 0, e = 0;
    (void)xh_bringup(&n);
    (void)ehci_bringup(&e);
    return n + e;
}

static void usb_poll(void) {
    ehci_poll();
    if (!xh_ready) return;
    xh_rescan_tick();
    if (xh_hid_n == 0) return;
    for (int guard = 0; guard < 64; guard++) {
        u32 ev[4];
        if (!xh_event_next(ev)) break;
        int et = (int)((ev[3] >> 10) & 0x3F);
        if (et != 32) continue;   /* Transfer Event */
        xh_handle_xfer_event(ev);
    }
}
#endif