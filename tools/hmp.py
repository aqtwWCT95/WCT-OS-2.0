# -*- coding: utf-8 -*-
import socket, time, sys
PORT = 45455
s = socket.create_connection(("127.0.0.1", PORT), timeout=10); s.settimeout(1.0); time.sleep(0.2)
def x(cmd):
    try: s.recv(65536)
    except Exception: pass
    s.sendall((cmd + "\n").encode()); time.sleep(0.5)
    try: return s.recv(65536).decode("latin1", "replace")
    except Exception: return ""
for cmd in sys.argv[1:]:
    out = x(cmd)
    print("==", cmd, "==")
    print(out[-2500:])
s.close()