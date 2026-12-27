# -*- coding: utf-8 -*-
# usage: run_cli.py shotname "cmd1" "cmd2" ...
import socket, time, sys, os
root = r"H:\wctos\wctos-multicolor-lcs"
PORT = 45455
s = socket.create_connection(("127.0.0.1", PORT), timeout=10); s.settimeout(0.6); time.sleep(0.2)
try: s.recv(65536)
except Exception: pass
def hmp(cmd):
    s.sendall((cmd + "\n").encode()); time.sleep(0.12)
    try: return s.recv(65536).decode("latin1", "replace")
    except Exception: return ""
keys = {' ': 'spc', '-': 'minus', '.': 'dot', '/': 'slash', '=': 'equal'}
def send_text(t, hold=30):
    for ch in t:
        k = keys.get(ch, ch.lower())
        if ch.isupper(): k = "shift-" + ch.lower()
        hmp("sendkey %s %d" % (k, hold))
    hmp("sendkey ret %d" % hold)
shot = sys.argv[1]
for cmd in sys.argv[2:]:
    send_text(cmd)
    time.sleep(0.5)
    print("sent:", cmd)
time.sleep(0.3)
ppm = os.path.join(root, "test", shot + ".ppm")
if os.path.exists(ppm): os.remove(ppm)
hmp('screendump "%s"' % ppm.replace("\\", "/")); time.sleep(0.4)
from PIL import Image
Image.open(ppm).save(os.path.join(root, "test", shot + ".png"))
print("saved", shot + ".png")
s.close()