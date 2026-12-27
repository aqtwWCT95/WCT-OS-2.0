"""Scan kernel sources for non-ASCII chars and extend zhfont.h with 16x16 glyphs
rendered from a Windows CJK font (Microsoft YaHei), keeping zh_cps sorted."""
import re, glob, os, sys
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
K = os.path.join(ROOT, "kernel")
FONT_H = os.path.join(K, "zhfont.h")

src = open(FONT_H, encoding="utf-8").read()
cps = [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]+", src.split("zh_cps[ZH_N] = {")[1].split("};")[0])]
body = src.split("zh_bits[ZH_N][32] = {")[1].split("\n};")[0]
rows = re.findall(r"\{([0-9,\s]+)\},\s*/\*", body)
bits = {}
for cp, r in zip(cps, rows):
    bits[cp] = [int(v) for v in r.split(",") if v.strip()]

# collect used codepoints
used = set()
for path in glob.glob(os.path.join(K, "*.h")) + [os.path.join(K, "kernel.c")]:
    if os.path.basename(path) == "zhfont.h":
        continue
    for ch in open(path, encoding="utf-8").read():
        if ord(ch) > 0x7F and ch not in "\ufeff":
            used.add(ord(ch))
missing = sorted(c for c in used if c not in bits)
print("used:", len(used), "existing:", len(bits), "missing:", len(missing), "".join(chr(c) for c in missing))

# also include the full GB2312 repertoire (~7445 chars: 6763 hanzi + symbols)
gb = set()
for hi in range(0xA1, 0xF8):
    for lo in range(0xA1, 0xFF):
        try:
            ch = bytes([hi, lo]).decode("gb2312")
            if len(ch) == 1:
                gb.add(ord(ch))
        except Exception:
            pass
extra = sorted(c for c in gb if c not in bits and c not in missing)
missing = sorted(set(missing) | set(extra))
print("after GB2312 expansion, glyphs to add:", len(missing))

font_path = r"C:\Windows\Fonts\msyh.ttc"
font = ImageFont.truetype(font_path, 15)
for cp in missing:
    img = Image.new("L", (16, 16), 0)
    d = ImageDraw.Draw(img)
    try:
        bbox = d.textbbox((0, 0), chr(cp), font=font)
        w = bbox[2] - bbox[0]; h = bbox[3] - bbox[1]
        x = (16 - w) // 2 - bbox[0]; y = (16 - h) // 2 - bbox[1]
        d.text((x, y), chr(cp), font=font, fill=255)
    except Exception as e:
        print("fail", hex(cp), e)
    px = img.load()
    arr = []
    for r in range(16):
        v = 0
        for c in range(16):
            if px[c, r] > 80:
                v |= 0x8000 >> c
        arr.append((v >> 8) & 255); arr.append(v & 255)
    bits[cp] = arr

allc = sorted(bits.keys())
head = src.split("/* 自动生成")[0]
out = [head]
out.append("/* 自动生成：Noto Sans CJK 16x16 点阵（按墨迹框缩放，保证不裁边）；缺字由 tools/zhfont_extend.py 用微软雅黑补齐 */\n")
out.append(f"#define ZH_N {len(allc)}\n")
out.append("static const unsigned short zh_cps[ZH_N] = {\n  " + ",".join(f"0x{c:04X}" for c in allc) + "};\n")
out.append("static const unsigned char zh_bits[ZH_N][32] = {\n")
for c in allc:
    out.append("  {" + ",".join(str(v) for v in bits[c]) + "},  /* " + chr(c) + " */\n")
out.append("};\n")
out.append("""static int zh_lookup(unsigned short cp)
{
    int lo = 0, hi = ZH_N - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        if (zh_cps[mid] == cp) return mid;
        if (zh_cps[mid] < cp) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}
""")
open(FONT_H, "w", encoding="utf-8").write("".join(out))
print("wrote", FONT_H, "glyphs:", len(allc))