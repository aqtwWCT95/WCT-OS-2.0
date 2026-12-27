# -*- coding: utf-8 -*-
# usage: uitest.py <shot> <key> [key...]
#   key can be: up down left right ret esc tab spc f1 f2 bksp shift-a  or  text:hello world
import socket, time, sys, os
root = r"H:\wctos\wctos-multicolor-lcs"
PORT = 45455
s = socket.create_connection(("127.0.0.1", PORT), timeout=10); s.settimeout(0.5); time.sleep(0.2)
try: s.recv(65536)
except Exception: pass
def hmp(cmd, w=0.12):
    s.sendall((cmd + "\n").encode()); time.sleep(w)
    try: return s.recv(65536).decode("latin1", "replace")
    except Exception: return ""
spec = {' ': 'spc', '-': 'minus', '.': 'dot', '/': 'slash', '=': 'equal', ',': 'comma', ';': 'semicolon', "'": 'apostrophe', '(': 'shift-9', ')': 'shift-0', '*': 'shift-8', '+': 'shift-equal', '%': 'shift-5'}
def key(k):
    if k.startswith("text:"):
        for ch in k[5:]:
            if ch in spec: name = spec[ch]
            elif ch.isupper(): name = "shift-" + ch.lower()
            else: name = ch.lower()
            hmp("sendkey %s 25" % name)
    elif k.startswith("wait:"):
        time.sleep(float(k[5:]))
    else:
        hmp("sendkey %s 30" % k)
shot = sys.argv[1]
for k in sys.argv[2:]:
    key(k)
    time.sleep(0.25)
time.sleep(0.4)
ppm = os.path.join(root, "test", shot + ".ppm")
if os.path.exists(ppm): os.remove(ppm)
hmp('screendump "%s"' % ppm.replace("\\", "/"), 0.5)
from PIL import Image
Image.open(ppm).save(os.path.join(root, "test", shot + ".png"))
print("saved", shot + ".png")
s.close()