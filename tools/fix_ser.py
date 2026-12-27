# -*- coding: utf-8 -*-
import io
p = r"H:\wctos\wctos-multicolor-lcs\kernel\kernel.c"
s = io.open(p, encoding="utf-8").read()
blk = '''static void ser_c(char c){ outb(0x3F8,c); }
static void ser_s(const char *t){ while(*t) ser_c(*t++); }
static void ser_h(u64 v){ for(int i=60;i>=0;i-=4){ int d=(int)((v>>i)&15); ser_c((char)(d<10?'0'+d:'a'+d-10)); } }
'''
if s.count("static void ser_c") == 1 and s.index("static void ser_c") < s.index("static inline void outw"):
    s = s.replace(blk, "", 1)
    anchor = 'static inline void outw(u16 p, u16 v) { __asm__ volatile("outw %0,%1" ::"a"(v), "Nd"(p)); }'
    assert anchor in s
    s = s.replace(anchor, anchor + "\n" + blk, 1)
    io.open(p, "w", encoding="utf-8", newline="\n").write(s)
    print("moved")
else:
    print("already ok")