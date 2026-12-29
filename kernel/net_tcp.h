/* WCT-OS network layer: ARP/IPv4/UDP/TCP/DNS/HTTP client.
 * Included after net.h (single translation unit). */
#ifndef WCT_NET_TCP_H
#define WCT_NET_TCP_H

#define TCP_MAX_SOCK 2
#define TCP_RX_SIZE  60000
#define NET_IPV4(a,b,c,d) ((u32)(a)<<24 | (u32)(b)<<16 | (u32)(c)<<8 | (u32)(d))

static u16 net_ip_id = 1;

/* ---- checksums ---- */
static u32 net_csum_add(u32 sum, const u8 *p, int n) {
    for (int i = 0; i + 1 < n; i += 2) sum += (u32)((p[i] << 8) | p[i + 1]);
    if (n & 1) sum += (u32)p[n - 1] << 8;
    return sum;
}
static u16 net_csum_fold(u32 sum) {
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (u16)~sum;
}
static u16 net_l4_csum(u32 src, u32 dst, u8 proto, const u8 *p, int n) {
    u8 ph[12];
    net_wr32b(ph + 0, src); net_wr32b(ph + 4, dst);
    ph[8] = 0; ph[9] = proto; net_wr16(ph + 10, (u16)n);
    u32 s = net_csum_add(0, ph, 12);
    s = net_csum_add(s, p, n);
    return net_csum_fold(s);
}

/* ---- ARP resolution with retry ---- */
static int net_arp_resolve(u32 ip, u8 *mac) {
    if (arp_find(ip, mac)) return 1;
    if (ip == 0xFFFFFFFFu) { for (int i = 0; i < 6; i++) mac[i] = 0xFF; return 1; }
    for (int t = 0; t < 3; t++) {
        net_send_arp_request(ip);
        u32 t0 = net_ms();
        while (net_ms() - t0 < 400) {
            net_poll();
            if (arp_find(ip, mac)) return 1;
        }
    }
    return 0;
}

/* next-hop IPv4: gateway for off-subnet destinations, otherwise the host itself */
static u32 net_next_hop(u32 dst) {
    if (net_gw && net_mask && (((dst ^ net_ip) & net_mask) != 0)) return net_gw;
    return dst;
}

/* ---- IPv4 transmit ---- */
static int net_send_ip(u32 dst, u8 proto, const u8 *payload, int plen) {
    if (!net_ip || plen < 0 || plen > 1480) return 0;
    u8 mac[6];
    if (!net_arp_resolve(net_next_hop(dst), mac)) return 0;
    static u8 pkt[1600];
    for (int i = 0; i < 6; i++) { pkt[i] = mac[i]; pkt[6 + i] = net_mac[i]; }
    net_wr16(pkt + 12, 0x0800);
    u8 *ip = pkt + 14;
    for (int i = 0; i < 20; i++) ip[i] = 0;
    ip[0] = 0x45; ip[1] = 0;
    net_wr16(ip + 2, (u16)(20 + plen));
    net_wr16(ip + 4, net_ip_id++);
    net_wr16(ip + 6, 0x4000);
    ip[8] = 64; ip[9] = proto;
    net_wr32b(ip + 12, net_ip); net_wr32b(ip + 16, dst);
    net_wr16(ip + 10, net_csum(ip, 20));
    for (int i = 0; i < plen; i++) ip[20 + i] = payload[i];
    int total = 14 + 20 + plen;
    if (total < 60) { for (int i = total; i < 60; i++) pkt[i] = 0; total = 60; }
    return net_send(pkt, total);
}

/* ---- UDP ---- */
static int net_udp_send(u32 dst, u16 sport, u16 dport, const u8 *data, int len) {
    if (len < 0 || len > 1472) return 0;
    static u8 buf[1480];
    u8 *ud = buf;
    net_wr16(ud + 0, sport); net_wr16(ud + 2, dport);
    net_wr16(ud + 4, (u16)(8 + len));
    ud[6] = 0; ud[7] = 0;
    for (int i = 0; i < len; i++) ud[8 + i] = data[i];
    u16 c = net_l4_csum(net_ip, dst, 17, ud, 8 + len);
    if (c == 0) c = 0xFFFF;
    net_wr16(ud + 6, c);
    return net_send_ip(dst, 17, ud, 8 + len);
}

/* ---- DNS ---- */
static u8  dns_resp[512];
static volatile int dns_got;
static u16 dns_sport, dns_txid;
static u32 dns_last_ip;
static volatile int dns_waiting;

static int net_ipv4_parse(const char *s, u32 *out) {
    u32 v = 0; int segs = 0, digits = 0, part = 0;
    for (int i = 0;; i++) {
        char c = s[i];
        if (c >= '0' && c <= '9') {
            if (++digits > 3) return 0;
            part = part * 10 + (c - '0');
            if (part > 255) return 0;
        } else if (c == '.' || c == 0) {
            if (!digits) return 0;
            v = (v << 8) | (u32)part;
            segs++; part = 0; digits = 0;
            if (c == 0) break;
        } else return 0;
    }
    if (segs != 4) return 0;
    *out = v;
    return 1;
}

static int dns_skip_name(const u8 *p, int len, int off) {
    int guard = 0;
    while (off < len && guard++ < 128) {
        u8 c = p[off];
        if (c == 0) return off + 1;
        if ((c & 0xC0) == 0xC0) return off + 2;
        off += 1 + c;
    }
    return -1;
}

static int net_dns_resolve(const char *host, u32 *out_ip) {
    if (net_ipv4_parse(host, out_ip)) return 1;
    if (!net_dns || !net_ip) return 0;
    u8 q[512]; k_memset(q, 0, sizeof(q));
    u16 id = (u16)(0x4D00u ^ (net_ms() & 0x0FFF) ^ (dns_txid++));
    dns_txid = id;
    net_wr16(q + 0, id); net_wr16(q + 2, 0x0100); net_wr16(q + 4, 1);
    int o = 12, ok = 1;
    int hl = 0; while (host[hl]) hl++;
    if (hl > 253) return 0;
    int i = 0;
    while (i < hl) {
        int st = i; while (i < hl && host[i] != '.') i++;
        int ll = i - st; if (ll <= 0 || ll > 63 || o + 1 + ll >= 500) { ok = 0; break; }
        q[o++] = (u8)ll;
        for (int k = 0; k < ll; k++) q[o++] = (u8)host[st + k];
        if (i < hl && host[i] == '.') i++;
    }
    if (!ok) return 0;
    q[o++] = 0; net_wr16(q + o, 1); o += 2; net_wr16(q + o, 1); o += 2;
    dns_sport = (u16)(41000 + (net_ms() & 0x3FFF));
    dns_got = 0; dns_waiting = 1;
    for (int t = 0; t < 3 && !dns_got; t++) {
        net_udp_send(net_dns, dns_sport, 53, q, o);
        u32 t0 = net_ms();
        while (net_ms() - t0 < 1200 && !dns_got) net_poll();
    }
    dns_waiting = 0;
    if (!dns_got) return 0;
    int n = (int)dns_got - 1; if (n < 12) return 0;
    if (net_rd16(dns_resp) != id) return 0;
    if ((dns_resp[3] & 0x0F) != 0) return 0;
    int qd = net_rd16(dns_resp + 4), an = net_rd16(dns_resp + 6);
    int p = 12;
    for (int k = 0; k < qd; k++) {
        p = dns_skip_name(dns_resp, n, p); if (p < 0 || p + 4 > n) return 0;
        p += 4;
    }
    for (int k = 0; k < an; k++) {
        p = dns_skip_name(dns_resp, n, p); if (p < 0 || p + 10 > n) return 0;
        u16 typ = net_rd16(dns_resp + p), cls = net_rd16(dns_resp + p + 2);
        int rdlen = net_rd16(dns_resp + p + 8);
        p += 10;
        if (p + rdlen > n) return 0;
        if (typ == 1 && cls == 1 && rdlen == 4) {
            *out_ip = net_rd32b(dns_resp + p);
            return 1;
        }
        p += rdlen;
    }
    return 0;
}

static void netstack_udp_input(u32 src, u32 dst, const u8 *ud, int ul) {
    (void)src; (void)dst;
    if (ul < 8) return;
    u16 sp = net_rd16(ud), dp = net_rd16(ud + 2);
    if (dns_waiting && sp == 53 && dp == dns_sport) {
        int n = ul - 8; if (n > (int)sizeof(dns_resp)) n = (int)sizeof(dns_resp);
        for (int i = 0; i < n; i++) dns_resp[i] = ud[8 + i];
        dns_got = n + 1;
    }
}

/* ---- TCP client sockets (blocking API built over polling net_poll) ---- */
struct NetTcpSock {
    int used;
    int state;          /* 0 closed, 1 syn_sent, 2 established, 3 close_wait */
    int err;
    int fin;
    u32 rip;
    u16 lport, rport;
    u32 iss;
    u32 snd_una, snd_nxt;
    u32 rcv_nxt;
    u16 snd_wnd;
    u8  rx[TCP_RX_SIZE];
    int rx_head, rx_len;
};
static struct NetTcpSock tcp_socks[TCP_MAX_SOCK];
static u16 tcp_ephem = 49200;

static u16 tcp_checksum(u32 src, u32 dst, const u8 *seg, int len) {
    return net_l4_csum(src, dst, 6, seg, len);
}

static int tcp_send_raw(struct NetTcpSock *s, u8 flags, u32 seq, const u8 *data, int len) {
    static u8 seg[1500];
    int hlen = 20;
    int syn = (flags & 0x02) != 0;
    if (syn) hlen = 24;
    if (len < 0) len = 0;
    if (hlen + len > (int)sizeof(seg)) len = (int)sizeof(seg) - hlen;
    for (int i = 0; i < hlen; i++) seg[i] = 0;
    net_wr16(seg + 0, s->lport); net_wr16(seg + 2, s->rport);
    net_wr32b(seg + 4, seq);
    net_wr32b(seg + 8, s->rcv_nxt);
    seg[12] = (u8)((hlen / 4) << 4);
    seg[13] = flags;
    int wnd = TCP_RX_SIZE - s->rx_len; if (wnd < 0) wnd = 0; if (wnd > 65535) wnd = 65535;
    net_wr16(seg + 14, (u16)wnd);
    seg[16] = 0; seg[17] = 0; seg[18] = 0; seg[19] = 0;
    if (syn) { seg[20] = 2; seg[21] = 4; net_wr16(seg + 22, 1460); }
    for (int i = 0; i < len; i++) seg[hlen + i] = data[i];
    net_wr16(seg + 16, tcp_checksum(net_ip, s->rip, seg, hlen + len));
    return net_send_ip(s->rip, 6, seg, hlen + len);
}

static void tcp_update_window(struct NetTcpSock *s) {
    if (s->used && s->state == 2) tcp_send_raw(s, 0x10, s->snd_nxt, 0, 0);
}

static int tcp_alloc(void) {
    for (int i = 0; i < TCP_MAX_SOCK; i++) if (!tcp_socks[i].used) return i;
    return -1;
}

static int net_tcp_connect(u32 ip, u16 port, int timeout_ms) {
    int fd = tcp_alloc();
    if (fd < 0) return -1;
    struct NetTcpSock *s = &tcp_socks[fd];
    k_memset(s, 0, sizeof(*s));
    s->used = 1; s->state = 1; s->rip = ip; s->rport = port;
    s->lport = tcp_ephem++; if (tcp_ephem < 49200 || tcp_ephem > 65000) tcp_ephem = 49200;
    s->iss = (u32)(net_ms() * 2654435761u) ^ (u32)(nt_rdtsc() & 0xFFFFFFFFu) | 1u;
    s->snd_una = s->iss; s->snd_nxt = s->iss + 1;
    tcp_send_raw(s, 0x02, s->iss, 0, 0);
    u64 t0 = (u64)net_ms(), last = t0;
    while (net_ms() - t0 < (u32)timeout_ms) {
        net_poll();
        if (s->state == 2) return fd;
        if (s->err || !s->used) break;
        if (net_ms() - last > 500) {
            last = net_ms();
            tcp_send_raw(s, 0x02, s->iss, 0, 0);
        }
    }
    s->used = 0;
    return -1;
}

static int net_tcp_send(int fd, const u8 *data, int len) {
    if (fd < 0 || fd >= TCP_MAX_SOCK) return -1;
    struct NetTcpSock *s = &tcp_socks[fd];
    if (!s->used || s->state != 2) return -1;
    int sent = 0;
    while (sent < len) {
        int chunk = len - sent;
        if (chunk > 1400) chunk = 1400;
        if (s->snd_wnd > 0 && chunk > (int)s->snd_wnd) chunk = (int)s->snd_wnd;
        if (chunk <= 0) chunk = 1;
        u32 seq0 = s->snd_nxt;
        s->snd_nxt += (u32)chunk;
        tcp_send_raw(s, 0x18, seq0, data + sent, chunk);   /* PSH|ACK */
        u32 t0 = net_ms(), last = t0;
        while (net_ms() - t0 < 1500) {
            net_poll();
            if (!s->used || s->err) return sent > 0 ? sent : -1;
            if ((int)(s->snd_una - s->snd_nxt) >= 0) break;
            if (net_ms() - last > 450) {
                last = net_ms();
                tcp_send_raw(s, 0x18, seq0, data + sent, chunk);
            }
        }
        if ((int)(s->snd_una - s->snd_nxt) < 0) {
            /* no ACK: abort to avoid hanging the UI forever */
            s->err = 1;
            return sent > 0 ? sent : -1;
        }
        sent += chunk;
    }
    return sent;
}

static int net_tcp_recv(int fd, u8 *buf, int max, int timeout_ms) {
    if (fd < 0 || fd >= TCP_MAX_SOCK) return -1;
    struct NetTcpSock *s = &tcp_socks[fd];
    if (!s->used) return -1;
    u64 t0 = (u64)net_ms();
    while (s->rx_len == 0) {
        if (s->fin || s->err || s->state == 0) return s->err ? -1 : 0;
        if (net_ms() - t0 >= (u32)timeout_ms) return -2;   /* timeout */
        net_poll();
    }
    int n = s->rx_len < max ? s->rx_len : max;
    for (int i = 0; i < n; i++) buf[i] = s->rx[s->rx_head + i];
    s->rx_head = (s->rx_head + n) % TCP_RX_SIZE;
    s->rx_len -= n;
    tcp_update_window(s);
    return n;
}

static void net_tcp_close(int fd) {
    if (fd < 0 || fd >= TCP_MAX_SOCK) return;
    struct NetTcpSock *s = &tcp_socks[fd];
    if (s->used && s->state == 2 && !s->err) {
        tcp_send_raw(s, 0x11, s->snd_nxt, 0, 0);  /* FIN|ACK */
        s->snd_nxt++;
    }
    s->used = 0;
}

static void netstack_tcp_input(u32 src, u32 dst, const u8 *ip, const u8 *th, int tl) {
    (void)ip; (void)dst;
    if (tl < 20) return;
    int doff = ((th[12] >> 4) & 0xF) * 4;
    if (doff < 20 || doff > tl) return;
    u16 sp = net_rd16(th), dp = net_rd16(th + 2);
    u32 seq = net_rd32b(th + 4), ack = net_rd32b(th + 8);
    u8 flags = th[13];
    u16 win = net_rd16(th + 14);
    const u8 *pl = th + doff;
    int plen = tl - doff;
    struct NetTcpSock *s = 0;
    for (int i = 0; i < TCP_MAX_SOCK; i++) {
        struct NetTcpSock *c = &tcp_socks[i];
        if (c->used && c->rip == src && c->rport == sp && c->lport == dp) { s = c; break; }
    }
    if (!s) return;
    if (flags & 0x04) { s->err = 1; s->state = 0; s->fin = 1; return; }
    if ((flags & 0x12) == 0x12 && s->state == 1) {
        if (ack == s->iss + 1) {
            s->snd_una = ack; s->snd_nxt = ack;
            s->rcv_nxt = seq + 1;
            s->snd_wnd = win;
            s->state = 2;
            tcp_send_raw(s, 0x10, s->snd_nxt, 0, 0);   /* ACK */
        }
        return;
    }
    if (flags & 0x10) {
        if ((int)(ack - s->snd_una) > 0 && (int)(ack - s->snd_nxt) <= 0) s->snd_una = ack;
        s->snd_wnd = win;
    }
    if (s->state != 2 && s->state != 3) return;
    int accepted = 0;
    if (plen > 0) {
        if (seq == s->rcv_nxt) {
            int space = TCP_RX_SIZE - s->rx_len;
            accepted = plen < space ? plen : space;
            for (int i = 0; i < accepted; i++) {
                s->rx[(s->rx_head + s->rx_len) % TCP_RX_SIZE] = pl[i];
                s->rx_len++;
            }
            s->rcv_nxt += (u32)accepted;
        }
        tcp_send_raw(s, 0x10, s->snd_nxt, 0, 0);       /* ACK (also dup-ACK if out of order) */
    }
    if ((flags & 0x01) && seq + (u32)accepted == s->rcv_nxt) {
        s->rcv_nxt++;
        s->fin = 1;
        if (s->state == 2) s->state = 3;
        tcp_send_raw(s, 0x10, s->snd_nxt, 0, 0);
    }
}

static void netstack_poll(void) {
    /* USB NIC / WiFi backend polling is hooked here when present */
}

/* ---- HTTP client (plain HTTP; HTTPS is wired in net_https.h when available) ---- */
struct NetUrl {
    int https;
    char host[128];
    char path[256];
    u16 port;
};

static int net_url_parse(const char *url, struct NetUrl *u) {
    u->https = 0; u->port = 80;
    for (int i = 0; i < 128; i++) u->host[i] = 0;
    for (int i = 0; i < 256; i++) u->path[i] = 0;
    const char *p = url;
    if (p[0] == 'h' && p[1] == 't' && p[2] == 't' && p[3] == 'p') {
        if (p[4] == ':') { p += 5; }
        else if (p[4] == 's' && p[5] == ':') { u->https = 1; u->port = 443; p += 6; }
        else return 0;
    } /* no scheme: treat as http://host/path */
    if (p[0] == '/' && p[1] == '/') p += 2;
    int hi = 0;
    while (*p && *p != '/' && *p != '?' && *p != ':' && hi < 127) u->host[hi++] = *p++;
    u->host[hi] = 0;
    if (!hi) return 0;
    if (*p == ':') {
        p++; int port = 0, d = 0;
        while (*p >= '0' && *p <= '9') { port = port * 10 + (*p - '0'); p++; d++; }
        if (!d || port <= 0 || port > 65535) return 0;
        u->port = (u16)port;
    }
    if (*p == 0) { u->path[0] = '/'; u->path[1] = 0; }
    else if (*p == '?') { u->path[0] = '/'; int k = 1; while (*p && k < 255) u->path[k++] = *p++; u->path[k] = 0; }
    else { int k = 0; while (*p && k < 255) u->path[k++] = *p++; u->path[k] = 0; }
    return 1;
}

static int net_http_open(u32 ip, u16 port, int timeout_ms) {
    return net_tcp_connect(ip, port, timeout_ms);
}

/* fetch raw HTTP response body; returns HTTP status or negative on error.
 * redir receives Location header (if any). */
static int net_http_get_raw(u32 ip, const struct NetUrl *u, char *out, int cap, int *outlen, char *redir, int redcap) {
    int fd = net_http_open(ip, u->port, 6000);
    if (fd < 0) return -101;
    char req[768];
    int n = 0;
    const char *m = "GET ";
    while (*m && n < 700) req[n++] = *m++;
    for (int i = 0; u->path[i] && n < 700; i++) req[n++] = u->path[i];
    m = " HTTP/1.1\r\nHost: ";
    while (*m && n < 700) req[n++] = *m++;
    for (int i = 0; u->host[i] && n < 700; i++) req[n++] = u->host[i];
    if (u->port != 80 && u->port != 443) {
        req[n++] = ':';
        char pb[8]; int pn = 0, pv = u->port;
        char tmp[8]; int tn = 0;
        while (pv) { tmp[tn++] = (char)('0' + pv % 10); pv /= 10; }
        while (tn) pb[pn++] = tmp[--tn];
        for (int i = 0; i < pn && n < 700; i++) req[n++] = pb[i];
    }
    m = "\r\nUser-Agent: WCT-OS/2.0\r\nAccept: text/html,text/plain,*/*\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n";
    while (*m && n < 760) req[n++] = *m++;
    if (net_tcp_send(fd, (const u8 *)req, n) != n) { net_tcp_close(fd); return -102; }
    int total = 0, hdr_end = -1, code = -1;
    u32 content_len = 0; int have_cl = 0, chunked = 0;
    char loc[192]; loc[0] = 0;
    int capn = cap - 1; if (capn > 1200000) capn = 1200000;
    u32 t0 = net_ms();
    while (total < capn) {
        int r = net_tcp_recv(fd, (u8 *)(out + total), capn - total, 4000);
        if (r == -2) { if (net_ms() - t0 > 15000) break; continue; }
        if (r <= 0) break;
        total += r;
        if (hdr_end < 0) {
            for (int i = 0; i + 3 < total; i++) {
                if (out[i] == '\r' && out[i+1] == '\n' && out[i+2] == '\r' && out[i+3] == '\n') { hdr_end = i + 4; break; }
            }
            if (hdr_end >= 0) {
                /* parse status line + headers */
                int p = 0;
                while (p + 4 < hdr_end && out[p] != '\r') p++;
                /* find first space after HTTP/1.x */
                int sp = 0; while (sp < p && out[sp] != ' ') sp++;
                while (sp < p && out[sp] == ' ') sp++;
                code = 0;
                while (sp < p && out[sp] >= '0' && out[sp] <= '9') { code = code * 10 + (out[sp] - '0'); sp++; }
                int hp = p + 2;
                while (hp + 2 < hdr_end) {
                    int le = hp; while (le < hdr_end && out[le] != '\r') le++;
                    /* lower-case compare keys */
                    int v = hp;
                    if (le - hp >= 15) {
                        const char *k = "content-length:"; int ok = 1;
                        for (int z = 0; z < 15; z++) {
                            char c = out[v + z]; if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
                            if (c != k[z]) { ok = 0; break; }
                        }
                        if (ok) {
                            v += 15; while (v < le && out[v] == ' ') v++;
                            u32 cl = 0; while (v < le && out[v] >= '0' && out[v] <= '9') { cl = cl * 10 + (u32)(out[v] - '0'); v++; }
                            content_len = cl; have_cl = 1;
                        }
                    }
                    if (le - hp >= 18) {
                        const char *k = "transfer-encoding:"; int ok = 1;
                        for (int z = 0; z < 18; z++) {
                            char c = out[v + z]; if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
                            if (c != k[z]) { ok = 0; break; }
                        }
                        if (ok) {
                            v += 18;
                            for (int z = v; z + 7 <= le; z++) {
                                const char *ch = "chunked"; int mok = 1;
                                for (int q = 0; q < 7; q++) {
                                    char c = out[z + q]; if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
                                    if (c != ch[q]) { mok = 0; break; }
                                }
                                if (mok) { chunked = 1; break; }
                            }
                        }
                    }
                    if (le - hp >= 9 && (out[hp] == 'L' || out[hp] == 'l')) {
                        const char *k = "location:"; int ok = 1;
                        for (int z = 0; z < 9; z++) {
                            char c = out[hp + z]; if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
                            if (c != k[z]) { ok = 0; break; }
                        }
                        if (ok) {
                            int vv = hp + 9; while (vv < le && out[vv] == ' ') vv++;
                            int l = 0; while (vv < le && l < redcap - 1) redir[l++] = out[vv++];
                            redir[l] = 0;
                        }
                    }
                    hp = le + 2;
                }
            }
        }
        if (hdr_end >= 0 && have_cl && !chunked && total - hdr_end >= (int)content_len) break;
    }
    net_tcp_close(fd);
    out[total] = 0;
    if (hdr_end < 0) return -103;
    u8 *body = (u8 *)out + hdr_end;
    int blen = total - hdr_end;
    int flen = blen;
    if (chunked) {
        int ipos = 0, opos = 0;
        while (ipos < blen) {
            int j = ipos, sz = 0, dg = 0;
            while (j < blen) {
                char c = (char)body[j];
                int hv = -1;
                if (c >= '0' && c <= '9') hv = c - '0';
                else if (c >= 'a' && c <= 'f') hv = c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') hv = c - 'A' + 10;
                if (hv < 0) break;
                sz = sz * 16 + hv; dg++; j++;
            }
            if (!dg) break;
            while (j < blen && body[j] != '\n') j++;
            if (j < blen) j++;
            if (sz == 0) break;
            if (j + sz > blen) sz = blen - j;
            for (int q = 0; q < sz; q++) body[opos++] = body[j + q];
            ipos = j + sz;
            while (ipos < blen && (body[ipos] == '\r' || body[ipos] == '\n')) ipos++;
        }
        body[opos] = 0;
        flen = opos;
    } else if (have_cl && blen > (int)content_len) {
        body[content_len] = 0;
        flen = (int)content_len;
    } else {
        body[blen] = 0;
        flen = blen;
    }
    if (hdr_end > 0) {
        for (int i = 0; i < flen; i++) out[i] = out[hdr_end + i];
    }
    out[flen] = 0;
    if (outlen) *outlen = flen;
    return code;
}

/* HTTPS fetch hook: defined in net_https.h if mbedTLS support is compiled in. */
static int net_https_get_raw(u32 ip, const struct NetUrl *u, char *out, int cap, int *outlen, char *redir, int redcap);

/* high-level HTTP/HTTPS get with redirect following */
static int net_http_get(const char *url, char *out, int cap, int *outlen, char *err, int errcap) {
    char cur[512];
    int cl = 0; while (url[cl] && cl < 510) { cur[cl] = url[cl]; cl++; } cur[cl] = 0;
    if (err && errcap) err[0] = 0;
    for (int hop = 0; hop < 5; hop++) {
        struct NetUrl u;
        if (!net_url_parse(cur, &u)) {
            if (err && errcap) { const char *e = "bad url"; int i = 0; while (e[i] && i < errcap - 1) { err[i] = e[i]; i++; } err[i] = 0; }
            return -1;
        }
        u32 ip = 0;
        if (!net_ipv4_parse(u.host, &ip) && !net_dns_resolve(u.host, &ip)) {
            if (err && errcap) { const char *e = "dns failed"; int i = 0; while (e[i] && i < errcap - 1) { err[i] = e[i]; i++; } err[i] = 0; }
            return -1;
        }
        char redir[192]; redir[0] = 0;
        int code;
        if (u.https) code = net_https_get_raw(ip, &u, out, cap, outlen, redir, sizeof(redir));
        else code = net_http_get_raw(ip, &u, out, cap, outlen, redir, sizeof(redir));
        if (code < 0) {
            if (err && errcap) { const char *e = "connect/http error"; int i = 0; while (e[i] && i < errcap - 1) { err[i] = e[i]; i++; } err[i] = 0; }
            return code;
        }
        if ((code == 301 || code == 302 || code == 303 || code == 307 || code == 308) && redir[0]) {
            if (redir[0] == 'h' && redir[1] == 't' && redir[2] == 't' && redir[3] == 'p') {
                int n = 0; while (redir[n] && n < 510) { cur[n] = redir[n]; n++; } cur[n] = 0;
                continue;
            }
            if (redir[0] == '/') {
                int n = 0;
                cur[n++] = 'h'; cur[n++] = 't'; cur[n++] = 't'; cur[n++] = 'p';
                if (u.https) { cur[n++] = 's'; }
                cur[n++] = ':'; cur[n++] = '/'; cur[n++] = '/';
                for (int i = 0; u.host[i] && n < 500; i++) cur[n++] = u.host[i];
                if ((u.https && u.port != 443) || (!u.https && u.port != 80)) {
                    cur[n++] = ':';
                    char tmp[8]; int tn = 0, pv = u.port;
                    while (pv) { tmp[tn++] = (char)('0' + pv % 10); pv /= 10; }
                    while (tn) cur[n++] = tmp[--tn];
                }
                for (int i = 0; redir[i] && n < 510; i++) cur[n++] = redir[i];
                cur[n] = 0;
                continue;
            }
        }
        return code;
    }
    return -1;
}

/* minimal placeholder until net_https.h is included later in the same TU */
#ifndef WCT_NET_HTTPS_IMPL
static int net_https_get_raw(u32 ip, const struct NetUrl *u, char *out, int cap, int *outlen, char *redir, int redcap) {
    (void)ip; (void)u; (void)out; (void)cap; (void)outlen; (void)redir; (void)redcap;
    return -110;   /* HTTPS not compiled */
}
static char net_web_buf[1200000];
static int net_web_len;

#endif

static char net_web_buf[1200000];
static int net_web_len;

#endif