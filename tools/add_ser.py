# -*- coding: utf-8 -*-
import io
p = r"H:\wctos\wctos-multicolor-lcs\kernel\kernel.c"
s = io.open(p, encoding="utf-8", newline="").read()
old = '    int Y, M, D, h, mi, s; cmos_now(&Y, &M, &D, &h, &mi, &s);\r\n    kprintf("%04d-%02d-%02d %02d:%02d:%02d (CMOS RTC)\\r\\n", Y, M, D, h, mi, s);'
new = ('    ser_s("D:enter\\n");\r\n'
       '    int Y, M, D, h, mi, s; cmos_now(&Y, &M, &D, &h, &mi, &s);\r\n'
       '    ser_s("D:cmos\\n");\r\n'
       '    kprintf("%04d-%02d-%02d %02d:%02d:%02d (CMOS RTC)\\r\\n", Y, M, D, h, mi, s);\r\n'
       '    ser_s("D:done\\n");')
if "D:enter" not in s:
    assert old in s
    s = s.replace(old, new, 1)
old2 = "        char c = *fmt++;\r\n"
new2 = "        char c = *fmt++;\r\n        ser_c('['); ser_c(c); ser_c(']');\r\n"
if "ser_c('[')" not in s:
    assert old2 in s
    s = s.replace(old2, new2, 1)
io.open(p, "w", encoding="utf-8", newline="").write(s)
print("ser installed")