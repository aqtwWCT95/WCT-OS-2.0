# -*- coding: utf-8 -*-
import socket, time, sys, os, subprocess
root = r"H:\wctos\wctos-multicolor-lcs"
PORT = 45455
text = sys.argv[1]
s = socket.create_connection(("127.0.0.1", PORT), timeout=10); s.settimeout(0.5); time.sleep(0.2)
try: s.recv(65536)
except Exception: pass
def hmp(cmd):
    s.sendall((cmd + "\n").encode()); time.sleep(0.22)
    try: s.recv(65536)
    except Exception: pass
keys = {' ': 'spc', '-': 'minus', '.': 'dot', '/': 'slash', '=': 'equal'}
seq = []
for ch in text:
    k = keys.get(ch, ch.lower())
    if ch.isupper(): k = "shift-" + ch.lower()
    seq.append((ch, k))
seq.append(('\n', 'ret'))
for i, (ch, k) in enumerate(seq):
    try:
        hmp("sendkey " + k)
    except Exception as e:
        print("CRASH at index", i, "char", repr(ch)); break
    ppm = os.path.join(root, "test", "_probe.ppm")
    if os.path.exists(ppm): os.remove(ppm)
    try:
        hmp('screendump "%s"' % ppm.replace("\\", "/"))
    except Exception as e:
        print("CRASH(screendump) at index", i, "char", repr(ch)); break
    alive = subprocess.run(["tasklist", "/FI", "IMAGENAME eq qemu-system-x86_64.exe"], capture_output=True, text=True).stdout
    if "qemu-system" not in alive:
        print("QEMU DEAD after index", i, "char", repr(ch)); break
    print(i, repr(ch), "ok")
else:
    print("ALL SENT OK")
if os.path.exists(os.path.join(root, "test", "_probe.ppm")):
    from PIL import Image
    Image.open(os.path.join(root, "test", "_probe.ppm")).save(os.path.join(root, "test", "_probe.png"))
    print("last screenshot saved _probe.png")