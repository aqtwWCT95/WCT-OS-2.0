#!/usr/bin/env python3
"""Convert a MinGW PE32+ image linked at 0x800000 into a Multiboot2-loadable ELF64.
Layout: single PT_LOAD with p_offset=0x1000, p_vaddr=0x800000, sections at their RVA.
The 0x1000 gap keeps the ELF header/phdrs (file offset 0) from overwriting image
bytes at RVA 0 (PE headers + .rdata, which contains kprintf's jump table).
Usage: pe2elf.py in.pe out.elf"""
import struct, sys

DATA_OFF = 0x1000

def main():
    src, dst = sys.argv[1], sys.argv[2]
    d = bytearray(open(src, 'rb').read())
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    assert d[pe:pe+4] == b'PE\0\0'
    nsec, = struct.unpack_from('<H', d, pe + 6)
    optsz, = struct.unpack_from('<H', d, pe + 20)
    opt = pe + 24
    magic, = struct.unpack_from('<H', d, opt)
    assert magic == 0x20b, 'need PE32+'
    entry_rva, = struct.unpack_from('<I', d, opt + 16)
    image_base, = struct.unpack_from('<Q', d, opt + 24)
    size_of_image, = struct.unpack_from('<I', d, opt + 56)
    secs = []
    sh = opt + optsz
    for i in range(nsec):
        o = sh + i * 40
        name = d[o:o+8].rstrip(b'\0').decode('latin1')
        vsize, vaddr, rsize, rptr = struct.unpack_from('<IIII', d, o + 8)
        secs.append((name, vaddr, vsize, rptr, rsize))
    filesz = 0
    memsz = 0
    for name, vaddr, vsize, rptr, rsize in secs:
        if name == '.reloc':
            continue  # MinGW base-reloc table: not needed at fixed 0x800000, and it sits after the huge .bss gap
        if rsize:
            filesz = max(filesz, vaddr + rsize)
        memsz = max(memsz, vaddr + max(vsize, rsize))
    # build image buffer: RVA vaddr -> img[vaddr]
    img = bytearray(memsz)
    for name, vaddr, vsize, rptr, rsize in secs:
        if name == '.reloc':
            continue
        if rsize:
            img[vaddr:vaddr + rsize] = d[rptr:rptr + rsize]
    # ELF64 header + one program header + section headers (required by GRUB)
    ehsize = 64
    phentsize = 56
    phnum = 1
    text_rva = next(s[1] for s in secs if s[0] == '.text')
    data_rva = next(s[1] for s in secs if s[0] == '.data')
    text_end = next(s[1] + max(s[2], s[4]) for s in secs if s[0] == '.text')
    shstr = b'\0.text\0.data\0.shstrtab\0'
    shstr_off = (DATA_OFF + filesz + 7) & ~7
    shoff = (shstr_off + len(shstr) + 7) & ~7
    total = shoff + 5 * 64
    out = bytearray(total)
    out[DATA_OFF:DATA_OFF + filesz] = img[:filesz]
    eh = struct.pack('<16sHHIQQQIHHHHHH', b'\x7fELF\x02\x01\x01' + b'\0' * 9,
                     2, 62, 1, image_base + entry_rva, ehsize, shoff, 0,
                     ehsize, phentsize, phnum, 64, 4, 3)
    # p_offset must be congruent to p_vaddr modulo 0x1000: 0x1000 % 0x1000 == 0x800000 % 0x1000
    ph = struct.pack('<IIQQQQQQ', 1, 7, DATA_OFF, image_base, image_base, filesz, memsz, 0x1000)
    out[0:len(eh)] = eh
    out[ehsize:ehsize + len(ph)] = ph
    out[shstr_off:shstr_off + len(shstr)] = shstr
    # section headers (CONGRUENT offsets now include DATA_OFF)
    struct.pack_into('<IIQQQQIIQQ', out, shoff + 64, 1, 1, 6, image_base + text_rva,
                     DATA_OFF + text_rva, text_end - text_rva, 0, 0, 16, 0)
    dsz = filesz - data_rva
    struct.pack_into('<IIQQQQIIQQ', out, shoff + 128, 7, 1, 3, image_base + data_rva,
                     DATA_OFF + data_rva, dsz, 0, 0, 16, 0)
    struct.pack_into('<IIQQQQIIQQ', out, shoff + 192, 13, 3, 0, 0, shstr_off, len(shstr), 0, 0, 1, 0)
    open(dst, 'wb').write(out)
    print('ELF64 written: entry=0x%x load=0x%x filesz=0x%x memsz=0x%x' % (image_base + entry_rva, image_base, filesz, memsz))
    for s in secs:
        print('  %-8s rva=0x%x vsize=0x%x rptr=0x%x rsize=0x%x' % s)

main()