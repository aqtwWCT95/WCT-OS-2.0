# -*- coding: utf-8 -*-
"""Generate 4-bit antialiased CJK (16x16) + Latin (8x16) fonts and an offline pinyin dictionary for WCT OS."""
import os, re, sys, time
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'test', 'pylib'))
from PIL import Image, ImageDraw, ImageFont
from pypinyin import pinyin, Style
from wordfreq import zipf_frequency

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
K = os.path.join(ROOT, 'kernel')
src = open(os.path.join(K, 'zhfont.h'), encoding='utf-8').read()
m = re.search(r'static const unsigned short zh_cps\[ZH_N\] = \{(.*?)\};', src, re.S)
cps = [int(x, 16) for x in re.findall(r'0x[0-9A-Fa-f]+', m.group(1))]
print('zh cps:', len(cps))

# ---------- CJK 16x16 4-bit AA ----------
FONT = r'C:\Windows\Fonts\msyh.ttc'
SS = 4
px = 16 * SS
f = ImageFont.truetype(FONT, px, index=0)
alpha = []
blank = Image.new('L', (px, px), 0)
for idx, cp in enumerate(cps):
    ch = chr(cp)
    im = Image.new('L', (px, px), 0)
    d = ImageDraw.Draw(im)
    try:
        d.text((px // 2, px // 2), ch, font=f, fill=255, anchor='mm')
    except Exception:
        pass
    small = im.resize((16, 16), Image.Resampling.LANCZOS)
    alpha.append(small.tobytes())

out = []
out.append('/* WCT-OS 2.0 antialiased CJK font: 16x16, 4-bit alpha (generated from Microsoft YaHei, 4x supersampled) */\n')
out.append('/* code points and index order are identical to the old zhfont.h (ZH_N=%d) */\n' % len(cps))
out.append('#define ZH_N %d\n' % len(cps))
# keep zh_cps unchanged
out.append(src[src.index('static const unsigned short zh_cps[ZH_N]'):(src.index('static const unsigned char zh_aa[ZH_N * 128]') if 'zh_aa[ZH_N * 128]' in src else src.index('static const unsigned char zh_bits[ZH_N][32]'))])
out.append('static const unsigned char zh_aa[ZH_N * 128] = {\n')
allbytes = bytearray()
for idx, b in enumerate(alpha):
    row = bytearray()
    for y in range(16):
        for x in range(0, 16, 2):
            a0 = b[y * 16 + x] >> 4
            a1 = b[y * 16 + x + 1] >> 4
            row.append((a0 << 4) | a1)
    assert len(row) == 128
    allbytes += row
for i in range(0, len(allbytes), 32):
    out.append(','.join('0x%02X' % v for v in allbytes[i:i + 32]) + ',\n')
out.append('};\n')
out.append('''
static int zh_lookup(unsigned short cp) {
    int lo = 0, hi = ZH_N - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        if (zh_cps[mid] == cp) return mid;
        if (zh_cps[mid] < cp) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}
''')
open(os.path.join(K, 'zhfont.h'), 'w', encoding='utf-8', newline='\n').write(''.join(out))
print('wrote zhfont.h', os.path.getsize(os.path.join(K, 'zhfont.h')))

# ---------- Latin 8x16 4-bit AA from Consolas ----------
lf = ImageFont.truetype(r'C:\Windows\Fonts\consola.ttf', 16 * SS)
latin = []
for c in range(32, 127):
    im = Image.new('L', (9 * SS, 16 * SS), 0)
    d = ImageDraw.Draw(im)
    d.text((0, 0), chr(c), font=lf, fill=255, anchor='la')
    small = im.resize((8, 16), Image.Resampling.LANCZOS)
    latin.append(small.tobytes())
lout = ['/* WCT-OS 2.0 antialiased 8x16 Latin font (Consolas, 4-bit alpha) */\n',
        'static const unsigned char font8x16_aa[95][64] = {\n']
for b in latin:
    row = []
    for y in range(16):
        for x in range(0, 8, 2):
            row.append(((b[y * 8 + x] >> 4) << 4) | (b[y * 8 + x + 1] >> 4))
    lout.append('  {' + ','.join('0x%02X' % v for v in row) + '},\n')
lout.append('};\n')
open(os.path.join(K, 'font8x16_aa.h'), 'w', encoding='utf-8', newline='\n').write(''.join(lout))
print('wrote font8x16_aa.h')

# ---------- Pinyin dictionary ----------
syl_map = {}
t0 = time.time()
for idx, cp in enumerate(cps):
    if cp < 0x4E00 or cp > 0x9FFF:
        continue
    ch = chr(cp)
    try:
        reads = pinyin(ch, style=Style.NORMAL, heteronym=True)[0]
    except Exception:
        continue
    freq = zipf_frequency(ch, 'zh')
    seen = set()
    for r in reads:
        s = r.strip().lower().replace('u:', 'v').replace('ü', 'v')
        if not s or not all('a' <= c <= 'z' for c in s) or s in seen:
            continue
        seen.add(s)
        syl_map.setdefault(s, []).append((-freq, cp))
print('pinyin chars done', time.time() - t0, 'syllables', len(syl_map))
names = sorted(syl_map.keys())
names = [('a', names) for _ in ()]
syllables = sorted(syl_map.keys(), key=lambda s: (len(s), s))
# common single-letter interjections should sort normally; all names sorted lexicographically
syllables = sorted(syl_map.keys())
CAND_MAX = 32
offsets = [0]; pool = []; cand_lists = []
for s in syllables:
    arr = sorted(syl_map[s], key=lambda t: (t[0], t[1]))  # -freq ascending => high freq first
    arr = arr[:CAND_MAX]
    cand_lists.append([cp for _, cp in arr])
    pool.extend(cp for _, cp in arr)
    offsets.append(len(pool))
assert len(pool) < 65535
pout = ['/* WCT-OS 2.0 offline Pinyin dictionary: syllable -> codepoints, sorted by Chinese word frequency */\n',
        '#define PY_SYL_N %d\n' % len(syllables),
        'static const char *py_syl[PY_SYL_N] = {\n']
for i in range(0, len(syllables), 12):
    pout.append(','.join('"%s"' % s for s in syllables[i:i + 12]) + ',\n')
pout.append('};\n')
pout.append('static const unsigned short py_off[PY_SYL_N + 1] = {\n')
for i in range(0, len(offsets), 16):
    pout.append(','.join(str(v) for v in offsets[i:i + 16]) + ',\n')
pout.append('};\n')
pout.append('static const unsigned short py_cps[%d] = {\n' % len(pool))
for i in range(0, len(pool), 16):
    pout.append(','.join('0x%04X' % v for v in pool[i:i + 16]) + ',\n')
pout.append('};\n')
open(os.path.join(K, 'pinyin.h'), 'w', encoding='utf-8', newline='\n').write(''.join(pout))
print('wrote pinyin.h syllables', len(syllables), 'pool', len(pool))

# preview
prev = Image.new('RGB', (900, 260), (245, 247, 250))
dr = ImageDraw.Draw(prev)
# use generated alpha to draw sample, scaled 2x for inspection
def draw_zh(dr, x, y, cp, fg):
    i = zh_lookup_preview.get(cp)
    if i is None: return
    b = alpha[i]
    for yy in range(16):
        for xx in range(16):
            a = b[yy * 16 + xx]
            if a:
                col = tuple(int(245 + (fg[k] - 245) * a / 255) for k in range(3))
                dr.point((x + xx, y + yy), fill=col)
zh_lookup_preview = {cp: i for i, cp in enumerate(cps)}
text = '你好世界 中文输入法测试 WCT OS 2.0'
x = 24; y = 30
for ch in text:
    cp = ord(ch)
    if cp < 128:
        i = cp - 32
        if 0 <= i < 95:
            b = latin[i]
            for yy in range(16):
                for xx in range(8):
                    a = b[yy * 8 + xx]
                    if a:
                        col = tuple(int(245 + (20 - 245) * a / 255) for k in range(3))
                        dr.point((x + xx, y + yy), fill=col)
        x += 8
    else:
        draw_zh(dr, x, y, cp, (20, 24, 32)); x += 16
prev = prev.resize((1800, 520), Image.Resampling.NEAREST)
prev.save(os.path.join(ROOT, 'test', 'font_aa_preview.png'))
print('preview saved')