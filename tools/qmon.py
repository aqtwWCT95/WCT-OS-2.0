#!/usr/bin/env python3
"""Tiny QEMU HMP monitor client used to drive the headless test VM.

  qmon.py shot NAME        take a screendump -> NAME.png (PPM converted with PIL)
  qmon.py type TEXT        type text through the PS/2 keyboard (sendkey)
  qmon.py key  KEY...      send raw QEMU key names (e.g. ret, spc, shift-a)
  qmon.py raw  "CMD"       send any HMP command and print the reply
  qmon.py wait FILE [SEC]  wait until FILE exists
"""
import os
import socket
import sys
import time

HOST, PORT = "127.0.0.1", 45454
WORKDIR = os.path.dirname(os.path.abspath(__file__))


def connect():
    s = socket.create_connection((HOST, PORT), timeout=10)
    s.settimeout(0.4)
    time.sleep(0.15)
    banner = b""
    try:
        while True:
            chunk = s.recv(65536)
            if not chunk:
                break
            banner += chunk
    except socket.timeout:
        pass
    return s, banner


def drain(s, quiet=0.25, total=2.0):
    out = b""
    end = time.time() + total
    while time.time() < end:
        try:
            chunk = s.recv(65536)
            if not chunk:
                break
            out += chunk
            end = time.time() + quiet
        except socket.timeout:
            if out:
                break
    return out


def cmd(text, wait=0.05, quiet=0.2, total=2.0):
    s, _ = connect()
    s.sendall((text + "\n").encode("utf-8"))
    time.sleep(wait)
    out = drain(s, quiet, total)
    s.close()
    return out.decode("utf-8", "replace")


CHAR_KEYS = {
    " ": "spc", "-": "minus", "=": "equal", "/": "slash", ".": "dot", ",": "comma",
    ";": "semicolon", "'": "apostrophe", "[": "bracket_left", "]": "bracket_right",
    "\\": "backslash", "`": "grave_accent", "!": "shift-1", "@": "shift-2",
    "#": "shift-3", "$": "shift-4", "%": "shift-5", "^": "shift-6", "&": "shift-7",
    "*": "shift-8", "(": "shift-9", ")": "shift-0", "_": "shift-minus",
    "+": "shift-equal", ":": "shift-semicolon", '"': "shift-apostrophe",
    "<": "shift-comma", ">": "shift-dot", "?": "shift-slash", "{": "shift-bracket_left",
    "}": "shift-bracket_right", "|": "shift-backslash", "~": "shift-grave_accent",
    "\n": "ret", "\t": "tab",
}


def keyname(ch):
    if ch in CHAR_KEYS:
        return CHAR_KEYS[ch]
    if "A" <= ch <= "Z":
        return "shift-" + ch.lower()
    if ch.isalnum():
        return ch
    raise ValueError("no key mapping for %r" % ch)


def type_text(text, delay=0.03):
    s, _ = connect()
    for ch in text:
        s.sendall(("sendkey %s\n" % keyname(ch)).encode("ascii"))
        time.sleep(delay)
    time.sleep(0.2)
    s.close()


def shot(name):
    if not name.endswith(".png"):
        name += ".png"
    path_png = os.path.join(WORKDIR, name)
    path_ppm = os.path.join(WORKDIR, name[:-4] + ".ppm")
    if os.path.exists(path_ppm):
        os.unlink(path_ppm)
    cmd("screendump %s" % os.path.basename(path_ppm), wait=0.3)
    for _ in range(50):
        if os.path.exists(path_ppm) and os.path.getsize(path_ppm) > 100:
            time.sleep(0.15)
            try:
                from PIL import Image
                Image.open(path_ppm).save(path_png)
                os.unlink(path_ppm)
                print("saved", path_png)
                return
            except Exception:
                time.sleep(0.2)
        time.sleep(0.1)
    print("screendump failed")


def main(a):
    if len(a) < 2:
        print(__doc__)
        return 1
    op = a[1]
    if op == "shot":
        shot(a[2])
    elif op == "type":
        type_text(a[2], delay=float(a[3]) if len(a) > 3 else 0.03)
    elif op == "keys":
        s, _ = connect()
        for k in a[2:]:
            s.sendall(("sendkey %s\n" % k).encode())
            time.sleep(0.08)
        s.close()
    elif op == "raw":
        print(cmd(a[2], wait=0.2))
    elif op == "wait":
        t0 = time.time()
        while time.time() - t0 < float(a[3]) if len(a) > 3 else 30:
            if os.path.exists(os.path.join(WORKDIR, a[2])):
                return 0
            time.sleep(0.2)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))