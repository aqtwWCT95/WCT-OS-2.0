import re, sys, os
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
src = open(os.path.join(ROOT, "kernel", "zhfont.h"), encoding="utf-8").read()
cps = set(int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]+", src.split("zh_cps[ZH_N] = {")[1].split("};")[0]))
t = open(os.path.join(ROOT, "test", "probe_cn.txt"), encoding="utf-8").read()
miss = sorted(set(c for c in t if ord(c) > 127 and ord(c) not in cps))
print("total cps", len(cps), "missing", len(miss), "".join(miss))