# -*- coding: utf-8 -*-
import socket, time, sys, os
root = r"H:\wctos\wctos-multicolor-lcs"
PORT = 45455
s = socket.create_connection(("127.0.0.1", PORT), timeout=10); s.settimeout(0.6); time.sleep(0.15)
try: s.recv(65536)
except Exception: pass
def hmp(cmd):
    s.sendall((cmd + "\n").encode()); time.sleep(0.3)
    try: s.recv(65536)
    except Exception: pass
for k in sys.argv[1:-1]:
    hmp("sendkey " + k); time.sleep(0.4)
shot = sys.argv[-1]
ppm = os.path.join(root, "test", shot + ".ppm")
if os.path.exists(ppm): os.remove(ppm)
hmp('screendump "%s"' % ppm.replace("\\", "/")); time.sleep(0.4)
from PIL import Image
Image.open(ppm).save(os.path.join(root, "test", shot + ".png"))
print("saved", shot + ".png")
s.close()