# -*- coding: utf-8 -*-
import socket, time, sys, os
root = r"H:\wctos\wctos-multicolor-lcs"
PORT = 45455
def conn():
    s = socket.create_connection(("127.0.0.1", PORT), timeout=10)
    s.settimeout(0.6)
    time.sleep(0.15)
    try: s.recv(65536)
    except Exception: pass
    return s
s = conn()
def hmp(cmd):
    s.sendall((cmd + "\n").encode()); time.sleep(0.25)
    try: s.recv(65536)
    except Exception: pass
keys = {' ': 'spc', '-': 'minus', '.': 'dot', '/': 'slash', '=': 'equal'}
for arg in sys.argv[1:-1]:
    for ch in arg:
        k = keys.get(ch, ch.lower())
        if ch.isupper(): k = "shift-" + ch.lower()
        hmp("sendkey " + k)
    hmp("sendkey ret")
    time.sleep(0.6)
shot = sys.argv[-1]
ppm = os.path.join(root, "test", shot + ".ppm")
if os.path.exists(ppm): os.remove(ppm)
hmp('screendump "%s"' % ppm.replace("\\", "/"))
time.sleep(0.4)
from PIL import Image
Image.open(ppm).save(os.path.join(root, "test", shot + ".png"))
print("saved", shot + ".png")