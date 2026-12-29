/* WCT-OS 2.0 power management: real ACPI S5 soft-off + ACPI reset.
 * Finds RSDP -> RSDT/XSDT -> FADT + DSDT, decodes the _S5_ package and writes
 * SLP_TYPa | SLP_EN to PM1a_CNT_BLK (and PM1b if present).  Falls back to the
 * QEMU/Bochs poweroff ports when no ACPI table is usable. */
#ifndef WCT_POWER_H
#define WCT_POWER_H

static u32 pwr_rd32(u64 a) { return *(volatile u32 *)a; }
static u64 pwr_rd64(u64 a) { return *(volatile u64 *)a; }
static u16 pwr_inw(u16 p) { u16 v; __asm__ volatile("inw %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static u64 pwr_fadt_addr;

static int pwr_sig(u64 a, const char *s) {
    const volatile u8 *p = (const volatile u8 *)a;
    for (int i = 0; i < 4; i++) if (p[i] != (u8)s[i]) return 0;
    return 1;
}
static int pwr_csum(u64 a, int len) {
    const volatile u8 *p = (const volatile u8 *)a;
    u8 sum = 0;
    for (int i = 0; i < len; i++) sum = (u8)(sum + p[i]);
    return sum == 0;
}
static u64 pwr_find_rsdp(void) {
    /* UEFI firmware usually does not leave RSDP in the legacy 0xE0000 area;
     * prefer the physical address GRUB passed in the Multiboot2 ACPI tag. */
    if (mb_acpi_rsdp && mm_ensure_mapped(mb_acpi_rsdp, 64) &&
        pwr_sig(mb_acpi_rsdp, "RSD PTR ") && pwr_csum(mb_acpi_rsdp, 20)) return mb_acpi_rsdp;
    u64 ebda = (u64)(*(volatile u16 *)0x40E) << 4;
    if (ebda >= 0x80000 && ebda < 0xA0000) {
        for (u64 a = ebda; a < ebda + 0x400; a += 16)
            if (pwr_sig(a, "RSD PTR ") && pwr_csum(a, 20)) return a;
    }
    for (u64 a = 0xE0000; a < 0x100000; a += 16)
        if (pwr_sig(a, "RSD PTR ") && pwr_csum(a, 20)) return a;
    return 0;
}
static int pwr_find_s5(u64 dsdt, u32 *slp_a, u32 *slp_b) {
    if (!dsdt) return 0;
    if (!mm_ensure_mapped(dsdt, 4096)) return 0;
    if (!pwr_sig(dsdt, "DSDT") && !pwr_sig(dsdt, "SSDT")) return 0;
    u32 len = pwr_rd32(dsdt + 4);
    if (len < 36 || len > 0x200000) return 0;
    if (!mm_ensure_mapped(dsdt, len)) return 0;
    const volatile u8 *d = (const volatile u8 *)dsdt;
    for (u32 i = 36; i + 8 < len; i++) {
        if (d[i] != '_' || d[i + 1] != 'S' || d[i + 2] != '5' || d[i + 3] != '_') continue;
        u32 p = i + 4;
        if (d[p] != 0x12) continue;            /* PackageOp */
        p++;
        if (p >= len) continue;
        u8 lead = d[p];
        u32 nbytes = lead >> 6;
        p += 1 + nbytes;                        /* skip PkgLength bytes */
        if (p >= len) continue;
        u32 num = d[p++];                       /* NumElements */
        if (num < 2) continue;
        u32 vals[2] = { 0, 0 };
        int got = 0;
        for (u32 j = 0; j < 2 && j < num; j++) {
            if (p >= len) { got = -1; break; }
            u8 op = d[p++];
            if (op == 0x00) vals[j] = 0;
            else if (op == 0x01) vals[j] = 1;
            else if (op == 0x0A) { if (p >= len) { got = -1; break; } vals[j] = d[p++]; }
            else if (op == 0x0B) { if (p + 2 > len) { got = -1; break; } vals[j] = (u32)d[p] | ((u32)d[p + 1] << 8); p += 2; }
            else if (op == 0x0C) { if (p + 4 > len) { got = -1; break; } vals[j] = (u32)d[p] | ((u32)d[p + 1] << 8) | ((u32)d[p + 2] << 16) | ((u32)d[p + 3] << 24); p += 4; }
            else { got = -1; break; }
            got++;
        }
        if (got == 2 && vals[0] < 16 && vals[1] < 16) {
            *slp_a = vals[0]; *slp_b = vals[1];
            return 1;
        }
    }
    return 0;
}
/* Locate FADT + decode _S5_ without touching any hardware control register. */
static int pwr_acpi_locate(u32 *pm1a, u32 *pm1b, u32 *slpa, u32 *slpb) {
    pwr_fadt_addr = 0;
    u64 rsdp = pwr_find_rsdp();
    if (!rsdp) { ser_s("POWER: no RSDP\n"); return 0; }
    if (!mm_ensure_mapped(rsdp, 4096)) return 0;
    const volatile u8 *r = (const volatile u8 *)rsdp;
    int rev = r[15];
    u64 xsdt = 0, rsdt = (u64)pwr_rd32(rsdp + 16);   /* RSDP: RSDT addr @16, XSDT addr @24 */
    if (rev >= 2) {
        xsdt = pwr_rd64(rsdp + 24);
        if (xsdt && (!mm_ensure_mapped(xsdt, 4096) || !pwr_sig(xsdt, "XSDT"))) xsdt = 0;
    }
    u64 sdt = xsdt ? xsdt : rsdt;
    int is_x = xsdt != 0;
    if (!sdt) { ser_s("POWER: no RSDT/XSDT\n"); return 0; }
    if (!mm_ensure_mapped(sdt, 4096)) { ser_s("POWER: sdt map fail\n"); return 0; }
    if (!pwr_sig(sdt, is_x ? "XSDT" : "RSDT")) { ser_s("POWER: bad sdt sig\n"); return 0; }
    u32 slen = pwr_rd32(sdt + 4);
    if (slen < 36 || slen > 0x200000) return 0;
    if (!mm_ensure_mapped(sdt, slen)) return 0;
    u32 n = (slen - 36) / (is_x ? 8 : 4);
    u64 fadt = 0, ssdt[8];
    int nssdt = 0;
    for (u32 i = 0; i < n; i++) {
        u64 t = is_x ? pwr_rd64(sdt + 36 + i * 8) : (u64)pwr_rd32(sdt + 36 + i * 4);
        if (!t) continue;
        if (!mm_ensure_mapped(t, 0x100)) continue;
        if (!fadt && pwr_sig(t, "FACP")) { fadt = t; continue; }
        if (nssdt < 8 && pwr_sig(t, "SSDT")) ssdt[nssdt++] = t;
    }
    if (!fadt) { ser_s("POWER: no FACP\n"); return 0; }
    pwr_fadt_addr = fadt;
    u32 pa = pwr_rd32(fadt + 0x40), pb = pwr_rd32(fadt + 0x44);
    u64 dsdt = 0;
    u32 flen = pwr_rd32(fadt + 4);
    if (flen >= 0x94) dsdt = pwr_rd64(fadt + 0x8C);
    if (!dsdt) dsdt = (u64)pwr_rd32(fadt + 0x28);
    if (!pa) return 0;
    u32 sa = 5, sb = 5;
    int s5ok = pwr_find_s5(dsdt, &sa, &sb);
    for (int i = 0; !s5ok && i < nssdt; i++) {
        if (!mm_ensure_mapped(ssdt[i], 0x100)) continue;
        u32 len_i = pwr_rd32(ssdt[i] + 4);
        if (len_i >= 36 && len_i <= 0x200000 && mm_ensure_mapped(ssdt[i], len_i))
            s5ok = pwr_find_s5(ssdt[i], &sa, &sb);
    }
    if (!s5ok) { ser_s("POWER: no _S5_\n"); return 0; }
    *pm1a = pa; *pm1b = pb; *slpa = sa; *slpb = sb;
    return 1;
}
static void power_probe(void) {
    u32 pm1a = 0, pm1b = 0, sa = 0, sb = 0;
    if (pwr_acpi_locate(&pm1a, &pm1b, &sa, &sb)) {
        ser_s("POWER: ACPI S5 ready pm1a="); ser_h(pm1a);
        ser_s(" pm1b="); ser_h(pm1b);
        ser_s(" slpa="); ser_h(sa); ser_s(" slpb="); ser_h(sb); ser_s("\n");
    } else {
        ser_s("POWER: ACPI S5 not found (will use fallback ports)\n");
    }
}
static void power_off_system(void) {
    u32 pm1a = 0, pm1b = 0, slpa = 0, slpb = 0;
    if (pwr_acpi_locate(&pm1a, &pm1b, &slpa, &slpb)) {
        ser_s("POWER: entering ACPI S5\n");
        u16 va = (u16)((pwr_inw((u16)pm1a) & ~(u16)(7u << 10)) | ((u16)slpa << 10) | (1u << 13));
        outw((u16)pm1a, va);
        if (pm1b) {
            u16 vb = (u16)((pwr_inw((u16)pm1b) & ~(u16)(7u << 10)) | ((u16)slpb << 10) | (1u << 13));
            outw((u16)pm1b, vb);
        }
        for (volatile u64 i = 0; i < 30000000ULL; i++) __asm__ volatile("pause");
    }
    /* QEMU q35 / Bochs / VirtualBox fallback ports */
    outw(0x604, 0x2000);
    outw(0xB004, 0x2000);
    outw(0x4004, 0x3400);
    for (;;) __asm__ volatile("cli; hlt");
}
static void reboot_system(void) {
    u32 pm1a = 0, pm1b = 0, sa = 0, sb = 0;
    (void)pwr_acpi_locate(&pm1a, &pm1b, &sa, &sb);
    if (pwr_fadt_addr) {
        u64 flen = pwr_rd32(pwr_fadt_addr + 4);
        if (flen >= 0x84) {
            u8 space = *(volatile u8 *)(pwr_fadt_addr + 0x74);
            u64 addr = pwr_rd64(pwr_fadt_addr + 0x78);
            u8 rval = *(volatile u8 *)(pwr_fadt_addr + 0x80);
            if (space == 1 && addr && rval) { outb((u16)addr, rval); }
            else if (space == 0 && addr && rval) { *(volatile u8 *)addr = rval; }
        }
    }
    outb(0xCF9, 0x06);     /* PCI reset control */
    outb(0x64, 0xFE);      /* PS/2 keyboard controller reset */
    for (;;) __asm__ volatile("cli; hlt");
}

#endif