/* WCT-OS 2.0 USB input stack:
 *   - PCI/PCIe xHCI controller bring-up (polling, no interrupts required)
 *   - Root-port reset, slot/device/endpoint configuration
 *   - USB HID boot keyboard + boot mouse (incl. composite keyboard+mouse receivers)
 * PS/2 8042 handling stays in kernel.c / mouse.h as fallback for legacy machines.
 */
#ifndef WCT_USB_H
#define WCT_USB_H

#define XH_MAX_SLOTS  16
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

static u32 xh_cmd_ring[XH_CMD_N * 4] __attribute__((aligned(64)));
static u32 xh_er_ring[XH_ER_N * 4] __attribute__((aligned(64)));
static u64 xh_erst[2] __attribute__((aligned(64)));
static u64 xh_dcbaa[256] __attribute__((aligned(64)));
static u8  xh_devctx[XH_MAX_SLOTS][1024] __attribute__((aligned(64)));
static u8  xh_inctx[4096] __attribute__((aligned(64)));
static u32 xh_ep0_ring_mem[XH_MAX_SLOTS][XH_EP0_N * 4] __attribute__((aligned(64)));
static u32 xh_hid_ring_mem[XH_MAX_HID][XH_HID_N * 4] __attribute__((aligned(64)));
static u8  xh_sp_pages[64][4096] __attribute__((aligned(4096)));
static u64 xh_sp_array[64] __attribute__((aligned(64)));

static XhRing xh_cmdr;
static XhRing xh_ep0_rings[XH_MAX_SLOTS];
static int xh_er_idx;
static u32 xh_er_cycle = 1;

struct XhHid {
    int used, type;              /* 1 keyboard, 2 mouse */
    int seen;
    int slot, dci, ep_num, maxpkt, interval, iface;
    XhRing ring;
    u8 buf[8];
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
static u32 xh_bot_tag = 1;

static inline u32 xh_r32(u64 a) { return *(volatile u32 *)a; }
static inline void xh_w32(u64 a, u32 v) { *(volatile u32 *)a = v; }
static inline void xh_w64(u64 a, u64 v) { *(volatile u32 *)a = (u32)v; *(volatile u32 *)(a + 4) = (u32)(v >> 32); }
static inline u64 xh_r64(u64 a) { return (u64)xh_r32(a) | ((u64)xh_r32(a + 4) << 32); }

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

static int xh_cmd_wait(u32 d0, u32 d1, u32 d2, u32 d3, u32 *out_slot) {
    xh_ring_push(&xh_cmdr, d0, d1, d2, d3);
    __asm__ volatile("mfence":::"memory");
    xh_w32((u64)xh_db, 0);
    for (int guard = 0; guard < 60000000; guard++) {
        u32 ev[4];
        while (xh_event_next(ev)) {
            int et = (int)((ev[3] >> 10) & 0x3F);
            if (et == 33) {
                int code = (int)((ev[2] >> 24) & 0xFF);
                if (out_slot) *out_slot = (ev[3] >> 24) & 0xFF;
                return code;
            }
        }
        __asm__ volatile("pause");
    }
    return -1;
}
static int xh_cmd(u32 type, u32 slot, u64 param, u32 *out_slot) {
    return xh_cmd_wait((u32)param, (u32)(param >> 32), 0, (type << 10) | ((slot & 0xFF) << 24), out_slot);
}

static void xh_zero_inctx(void) { k_memset(xh_inctx, 0, sizeof(xh_inctx)); }
static void xh_build_slot_ctx(u32 speed, u32 port, u32 ctx_entries, int from_devctx, int slot) {
    u8 *sc = xh_inctx + 0x20;
    if (from_devctx && slot >= 1 && slot <= XH_MAX_SLOTS) k_memcpy(sc, xh_devctx[slot - 1], 32);
    else k_memset(sc, 0, 32);
    u32 di = (u32)sc[0] | ((u32)sc[1] << 8) | ((u32)sc[2] << 16) | ((u32)sc[3] << 24);
    di &= ~(0x1Fu << 27);
    di |= (ctx_entries & 0x1F) << 27;
    di &= ~(0xFu << 20);
    di |= (speed & 0xF) << 20;
    *(u32 *)sc = di;
    u32 di2 = (u32)sc[4] | ((u32)sc[5] << 8) | ((u32)sc[6] << 16) | ((u32)sc[7] << 24);
    di2 = (di2 & ~(0xFFu << 16)) | ((port & 0xFF) << 16);
    *(u32 *)(sc + 4) = di2;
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
static void xh_int_ep_ctx(u8 *ep, u32 dci, u32 maxpkt, u64 deq, u32 interval, int type) {
    (void)dci; (void)type;
    xh_ep_ctx_type(ep, maxpkt, deq, interval, 7);   /* Interrupt IN */
}

static int xh_port_reset(int port, u32 *speed) {
    u64 reg = (u64)xh_op + 0x400 + (u64)(port - 1) * 0x10;
    u32 v = xh_r32(reg);
    if (!(v & 1u)) return 0;
    u32 keep = (v & ((1u << 9) | (3u << 14) | (7u << 25)));
    u32 chg = (1u << 17) | (1u << 18) | (1u << 19) | (1u << 20) | (1u << 21) | (1u << 22) | (1u << 23);
    xh_w32(reg, keep | (1u << 4) | chg);      /* PR + clear change bits */
    for (int g = 0; g < 40000000; g++) {
        v = xh_r32(reg);
        if (!(v & (1u << 4))) break;          /* PR self clears */
        __asm__ volatile("pause");
    }
    for (int g = 0; g < 10000000; g++) {
        v = xh_r32(reg);
        if (v & 2u) break;                    /* PED set */
        __asm__ volatile("pause");
    }
    v = xh_r32(reg);
    xh_w32(reg, (v & keep) | chg);            /* clear change bits again */
    if (!(v & 2u)) return 0;
    *speed = (v >> 10) & 0xF;
    return 1;
}

static int xh_control(int slot, u8 reqtype, u8 req, u16 val, u16 idx, void *buf, int len, int dir_in) {
    if (slot < 1 || slot > XH_MAX_SLOTS) return 0;
    XhRing *ring = &xh_ep0_rings[slot - 1];
    if (!ring->buf) return 0;
    u32 trt = len == 0 ? 0 : (dir_in ? 3u : 2u);
    u32 setup0 = (u32)reqtype | ((u32)req << 8) | ((u32)val << 16);
    u32 setup1 = (u32)idx | ((u32)len << 16);
    xh_ring_push(ring, setup0, setup1, 8,
                 (2u << 10) | (1u << 4) | (1u << 6) | (trt << 16));   /* Setup, CH, IDT */
    if (len > 0) {
        u64 a = (u64)buf;
        xh_ring_push(ring, (u32)a, (u32)(a >> 32), (u32)len,
                     (3u << 10) | (1u << 4) | (dir_in ? (1u << 16) : 0u)); /* Data, CH */
    }
    xh_ring_push(ring, 0, 0, 0,
                 (4u << 10) | (1u << 5) | (dir_in ? 0u : (1u << 16)));     /* Status, IOC */
    __asm__ volatile("mfence":::"memory");
    xh_w32((u64)xh_db + 4 * slot, 1);   /* DCI 1 = EP0 */
    for (int g = 0; g < 100000000; g++) {
        u32 ev[4];
        while (xh_event_next(ev)) {
            int et = (int)((ev[3] >> 10) & 0x3F);
            if (et == 32) {             /* Transfer Event */
                int eslot = (int)((ev[3] >> 24) & 0xFF);
                int epid = (int)((ev[3] >> 16) & 0x1F);
                int code = (int)((ev[2] >> 24) & 0xFF);
                if (eslot == slot && epid == 1) return (code == 1 || code == 13) ? 1 : 0;
            }
            if (et == 33) { /* stale command completion during enumeration: ignore */ }
        }
        __asm__ volatile("pause");
    }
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

static void xh_arm_hid(struct XhHid *h) {
    if (!h->used || h->armed) return;
    u64 a = (u64)h->buf;
    int len = h->maxpkt > 0 ? h->maxpkt : 8;
    if (len > 8) len = 8;
    xh_ring_push(&h->ring, (u32)a, (u32)(a >> 32), (u32)len, (1u << 10) | (1u << 5)); /* Normal, IOC */
    __asm__ volatile("mfence":::"memory");
    xh_w32((u64)xh_db + 4 * h->slot, (u32)h->dci);
    h->armed = 1;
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
}

static void xh_handle_xfer_event(const u32 ev[4]) {
    int slot = (int)((ev[3] >> 24) & 0xFF);
    int epid = (int)((ev[3] >> 16) & 0x1F);
    int code = (int)((ev[2] >> 24) & 0xFF);
    int resid = (int)(ev[2] & 0xFFFFFF);
    for (int i = 0; i < xh_hid_n; i++) {
        struct XhHid *h = &xh_hid[i];
        if (!h->used || h->slot != slot || h->dci != epid) continue;
        int len = (h->maxpkt > 0 ? h->maxpkt : 8) - resid;
        if (len > 8) len = 8;
        if (len < 0) len = 0;
        if (code == 1 || code == 13) {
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
    for (int g = 0; g < 120000000; g++) {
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
                xh_handle_xfer_event(ev);
            }
        }
        __asm__ volatile("pause");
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
    if (!b->used || !b->online || cnt == 0 || cnt > 128 || lba > 0xFFFFFFFFULL) return 0;
    u8 cdb[10];
    for (int i = 0; i < 10; i++) cdb[i] = 0;
    cdb[0] = write ? 0x2A : 0x28;              /* WRITE(10) / READ(10) */
    cdb[2] = (u8)(lba >> 24); cdb[3] = (u8)(lba >> 16); cdb[4] = (u8)(lba >> 8); cdb[5] = (u8)lba;
    cdb[7] = (u8)(cnt >> 8); cdb[8] = (u8)cnt;
    return xh_bot_scsi(b, cdb, 10, write ? 0 : 1, buf, (int)(cnt * 512));
}

/* Parse configuration descriptor; finds boot keyboards/mice. Returns number found. */
struct XhHidCand { int type, iface, ep_num, dci, maxpkt, interval; };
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
            if (cur_cls == 3 && (addr & 0x80) && ((attr & 3) == 3) && cur_sub == 1 &&
                (cur_proto == 1 || cur_proto == 2)) {
                if (n < maxout) {
                    out[n].type = (cur_proto == 1) ? 1 : 2;
                    out[n].iface = cur_iface;
                    out[n].ep_num = addr & 0x0F;
                    out[n].dci = 2 * (addr & 0x0F) + 1;
                    out[n].maxpkt = maxpkt;
                    out[n].interval = interval;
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
    xh_ep0_ctx(xh_inctx + 0x40, maxpkt0, (u64)ep0->buf | 1u, 0);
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
        u64 deq = *(volatile u64 *)(xh_devctx[si] + 0x28);
        if (!deq) deq = (u64)ep0->buf | 1u;
        xh_ep0_ctx(xh_inctx + 0x40, bMaxPkt0, deq, 0);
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
    if (nc <= 0 && !nb) {
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
    }
    u8 cfgval = cfg[5];
    if (!xh_set_config((int)slot, cfgval)) {
        (void)xh_cmd(10, slot, 0, 0);
        return 0;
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
        u8 *epo = xh_inctx + 0x40 + 0x20 * (b->dci_out - 1);
        u8 *epi = xh_inctx + 0x40 + 0x20 * (b->dci_in - 1);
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
        u8 *ep = xh_inctx + 0x40 + 0x20 * (cand[i].dci - 1);
        xh_int_ep_ctx(ep, (u32)cand[i].dci, (u32)cand[i].maxpkt, (u64)h->ring.buf | 1u, (u32)interval, 1);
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

static int xh_bringup(int *dev_found) {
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
                    /* Intel Panther Point PCH quirk: route all ports to xHCI */
                    if (pc_vendor((u8)bus,(u8)dev,(u8)fn) == 0x8086) {
                        u16 did = pc_device((u8)bus,(u8)dev,(u8)fn);
                        if (did == 0x1E31 || did == 0x1E26) {
                            u32 v = pc_rd((u8)bus,(u8)dev,(u8)fn,0xD0);
                            if (v != 0xFFFFFFFFu) pc_wr((u8)bus,(u8)dev,(u8)fn,0xD0, v | 0x0000FF00u);
                            v = pc_rd((u8)bus,(u8)dev,(u8)fn,0xD8);
                            if (v != 0xFFFFFFFFu) pc_wr((u8)bus,(u8)dev,(u8)fn,0xD8, v | 0x000000FFu);
                        }
                    }
                    pc_enable((u8)bus, (u8)dev, (u8)fn);
                    ser_s("USB: cfg cmd="); ser_h((u64)pc_rd((u8)bus,(u8)dev,(u8)fn,0x04));
                    ser_s(" bar0="); ser_h((u64)pc_rd((u8)bus,(u8)dev,(u8)fn,0x10));
                    ser_s(" bar1="); ser_h((u64)pc_rd((u8)bus,(u8)dev,(u8)fn,0x14)); ser_s("\\n");
                    u64 bar = pc_bar_mem((u8)bus, (u8)dev, (u8)fn, 0x10);
                    ser_s("USB: xHCI BAR="); ser_h(bar); ser_s("\\n");
                    if (!bar) {
                        ser_s("USB: xHCI BAR unset\\n");
                        continue;
                    }
                    if (!mm_ensure_mapped(bar, 16ULL * 1024 * 1024)) {
                        ser_s("USB: xHCI BAR map failed\\n");
                        continue;
                    }
                    xh_mmio = bar;
                    xh_cap = (volatile u8 *)bar;
                    u8 caplen = *xh_cap;
                    xh_op = xh_cap + caplen;
                    u32 dboff = xh_r32(bar + 0x14), rtsoff = xh_r32(bar + 0x18);
                    xh_db = bar + (u64)dboff;
                    xh_rt = (volatile u8 *)(bar + rtsoff);
                    /* xHCI extended capabilities: LEGSUP (ID 2) USB 2.0 BIOS/OS handoff.
                       Firmware may keep port ownership until the OS asserts OS-owned. */
                    u32 ecp = (xh_r32(bar + 0x04) >> 16) & 0xFFFFu;
                    for (int guard = 0; ecp && guard < 64; guard++) {
                        u32 capd = xh_r32(bar + (u64)ecp);
                        u8 capid = (u8)(capd & 0xFFu);
                        u8 nxt = (u8)((capd >> 8) & 0xFFu);
                        if (capid == 2) {
                            u32 sem = xh_r32(bar + (u64)ecp + 4u);
                            if (sem & (1u << 16)) {
                                xh_w32(bar + (u64)ecp + 4u, sem | (1u << 24));
                                for (int w = 0; w < 5000000; w++) {
                                    if (!(xh_r32(bar + (u64)ecp + 4u) & (1u << 16))) break;
                                    __asm__ volatile("pause");
                                }
                                ser_s("USB: LEGSUP handoff\\n");
                            }
                        }
                        if (!nxt) break;
                        ecp += (u32)nxt * 4u;
                    }
                    /* halt + reset controller */
                    u32 cmd = xh_r32((u64)xh_op + 0x00);
                    xh_w32((u64)xh_op + 0x00, cmd & ~1u);
                    for (int g = 0; g < 5000000; g++) { if (xh_r32((u64)xh_op + 0x04) & 1u) break; __asm__ volatile("pause"); }
                    xh_w32((u64)xh_op + 0x00, cmd | 2u);
                    for (int g = 0; g < 20000000; g++) { if (!(xh_r32((u64)xh_op + 0x00) & 2u)) break; __asm__ volatile("pause"); }
                    for (int g = 0; g < 50000000; g++) { if (!(xh_r32((u64)xh_op + 0x04) & (1u << 11))) break; __asm__ volatile("pause"); }
                    /* scratchpad buffers: DCBAA[0] array; size from HCSPARAMS2 (lo bits 4:0, hi bits 25:21) */
                    u32 hcs2 = xh_r32(bar + 0x08);
                    int nsp = (int)((hcs2 & 0x1Fu) | ((hcs2 >> 21) & 0x1Fu) << 5);
                    if (nsp > 64) nsp = 64;
                    if (nsp < 1) nsp = 1;
                    for (int i = 0; i < nsp; i++) xh_sp_array[i] = (u64)xh_sp_pages[i];
                    k_memset(xh_dcbaa, 0, sizeof(xh_dcbaa));
                    xh_dcbaa[0] = (u64)xh_sp_array;
                    ser_s("USB: scratchpads="); ser_h((u64)nsp); ser_s("\\n");
                    xh_w64((u64)xh_op + 0x30, (u64)xh_dcbaa);          /* DCBAAP */
                    xh_ring_init(&xh_cmdr, xh_cmd_ring, XH_CMD_N);
                    k_memset(xh_er_ring, 0, sizeof(xh_er_ring));
                    xh_er_idx = 0; xh_er_cycle = 1;
                    xh_erst[0] = (u64)xh_er_ring;
                    xh_erst[1] = (u64)XH_ER_N;
                    __asm__ volatile("mfence":::"memory");
                    /* runtime interrupter 0 register set starts at RTSOFF + 0x20 */
                    xh_w32((u64)xh_rt + 0x20, 2);                       /* IMAN: clear IP, IE=0 */
                    xh_w32((u64)xh_rt + 0x24, 0);                       /* IMOD */
                    xh_w32((u64)xh_rt + 0x28, 1);                       /* ERSTSZ */
                    xh_w64((u64)xh_rt + 0x30, (u64)xh_erst);            /* ERSTBA */
                    xh_w64((u64)xh_rt + 0x38, (u64)xh_er_ring | 8u);    /* ERDP */
                    xh_w64((u64)xh_op + 0x18, (u64)xh_cmdr.buf | 1u);    /* CRCR, RCS=1 */
                    u32 hcs1 = xh_r32(bar + 0x04);                      /* HCSPARAMS1 */
                    xh_ports = (int)((hcs1 >> 24) & 0xFF);
                    u32 maxslots = hcs1 & 0xFF;
                    if (maxslots == 0) maxslots = 1;
                    if (maxslots > 64) maxslots = 64;
                    xh_w32((u64)xh_op + 0x38, maxslots);                /* CONFIG.MaxSlotsEn */
                    xh_w32((u64)xh_op + 0x00, 1u);                      /* USBCMD.RS */
                    for (int g = 0; g < 50000000; g++) { if (!(xh_r32((u64)xh_op + 0x04) & (1u << 11))) break; __asm__ volatile("pause"); }
                    xh_ready = 1;
                    ser_s("USB: xHCI ports="); ser_h((u64)xh_ports); ser_s(" maxslots="); ser_h((u64)maxslots); ser_s("\\n");
                    for (int p = 1; p <= xh_ports; p++) {
                        u64 preg = (u64)xh_op + 0x400 + (u64)(p - 1) * 0x10;
                        u32 psc = xh_r32(preg);
                        if (!(psc & 1u)) continue;
                        ser_s("USB: device on root port "); ser_h((u64)p); ser_s("\\n");
                        u32 speed = 0;
                        if (!xh_port_reset(p, &speed)) { ser_s("USB: port reset failed\\n"); continue; }
                        ser_s("USB: port reset ok speed="); ser_h((u64)speed); ser_s("\\n");
                        (void)xh_enumerate_port(p, speed);
                    }
                    found = (xh_hid_n > 0 || xh_bot_n > 0) ? 1 : 0;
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

static int usb_init(void) {
    int n = 0;
    (void)xh_bringup(&n);
    return n;
}

static void usb_poll(void) {
    if (!xh_ready || xh_hid_n == 0) return;
    for (int guard = 0; guard < 64; guard++) {
        u32 ev[4];
        if (!xh_event_next(ev)) break;
        int et = (int)((ev[3] >> 10) & 0x3F);
        if (et != 32) continue;   /* Transfer Event */
        xh_handle_xfer_event(ev);
    }
}
#endif