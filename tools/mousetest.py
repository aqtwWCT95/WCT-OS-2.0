# -*- coding: utf-8 -*-
# QMP-driven test driver for WCT-OS 2.0 GUI: keyboard + PS/2 mouse + screenshots.
# usage: mousetest.py <launch_and_wait> command...
#   cmds: moveto:X,Y  move:dx,dy  click  rclick  key:sendkeyname  text:hello  wait:0.5  shot:name
#   special: boot  -> launches QEMU + waits 11s (kills old QEMU, resets OVMF vars)
import os, sys, time, json, socket, subprocess, shutil
from PIL import Image

ROOT = r"H:\wctos\wctos-multicolor-lcs"
QEMU = r"C:\QEMU\QEMU\qemu-system-x86_64.exe"
HMP_PORT = 45455
QMP_PORT = 45456

def launch():
    subprocess.call(["taskkill", "/F", "/IM", "qemu-system-x86_64.exe"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1)
    shutil.copyfile(r"C:\QEMU\QEMU\share\edk2-i386-vars.fd", os.path.join(ROOT, "test", "OVMF_VARS.fd"))
    ser = os.path.join(ROOT, "test", "ser.txt")
    if os.path.exists(ser): os.remove(ser)
    args = [QEMU, "-name", "WCT-Kernel", "-machine", "q35", "-m", "512", "-smp", "1",
            "-drive", "if=pflash,format=raw,readonly=on,file=C:/QEMU/QEMU/share/edk2-x86_64-code.fd",
            "-drive", "if=pflash,format=raw,file=test/OVMF_VARS.fd"]
    if not os.environ.get("WCT_NO_IDE"):
        args += ["-drive", "file=test/wctk.img,format=raw,if=ide"]
    args += ["-nic", os.environ.get("WCT_NIC", "user,model=e1000"),
            "-display", "none", "-serial", "file:test/ser.txt"] + (os.environ.get("WCT_VGA", "-vga std").split()) + [
            "-monitor", "tcp:127.0.0.1:%d,server,nowait" % HMP_PORT,
            "-qmp", "tcp:127.0.0.1:%d,server,nowait" % QMP_PORT,
            "-boot", "order=c", "-no-reboot"]
    if os.environ.get("WCT_QEMU_EXTRA"):
        args += os.environ["WCT_QEMU_EXTRA"].split()
    if os.environ.get("WCT_QEMU_DBG"):
        args += ["-d", os.environ["WCT_QEMU_DBG"], "-D", os.path.join(ROOT, "test", "qemu_dbg.log")]
    subprocess.Popen(args, cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(11)

def connect():
    s = socket.create_connection(("127.0.0.1", QMP_PORT), timeout=10)
    f = s.makefile("rwb", buffering=0)
    def rd():
        line = f.readline()
        return json.loads(line.decode("utf-8", "replace"))
    rd()  # greeting
    f.write(b'{"execute":"qmp_capabilities"}\n'); rd()
    return s, f, rd

def main(args):
    conn = None; hmp_s = None
    posf = os.path.join(ROOT, "test", "mouse_pos.json")
    cur = [512, 384]   # kernel mouse starts at framebuffer centre (1024x768)
    if os.path.exists(posf):
        try: cur = json.load(open(posf))
        except Exception: pass
    def qmp(cmd, arguments=None):
        nonlocal conn
        if conn is None: conn = connect()
        s, f, rd = conn
        msg = {"execute": cmd}
        if arguments is not None: msg["arguments"] = arguments
        f.write((json.dumps(msg) + "\n").encode())
        while True:
            r = rd()
            if "return" in r or "error" in r: return r
    def send_ev(events):
        return qmp("input-send-event", {"events": events})
    def hmp(cmd):
        nonlocal hmp_s
        if hmp_s is None:
            hmp_s = socket.create_connection(("127.0.0.1", HMP_PORT), timeout=10); hmp_s.settimeout(1.0)
            time.sleep(0.2)
            try: hmp_s.recv(65536)
            except Exception: pass
        hmp_s.sendall((cmd + "\n").encode()); time.sleep(0.25)
        try: return hmp_s.recv(65536).decode("latin1", "replace")
        except Exception: return ""
    def move_by(dx, dy):
        while dx or dy:
            sx = max(-80, min(80, dx)); sy = max(-80, min(80, dy))
            send_ev([{"type": "rel", "data": {"axis": "x", "value": sx}},
                     {"type": "rel", "data": {"axis": "y", "value": sy}}])
            dx -= sx; dy -= sy
            cur[0] += sx; cur[1] += sy
            time.sleep(0.03)
    def click(btn="left"):
        send_ev([{"type": "btn", "data": {"down": True, "button": btn}}]); time.sleep(0.12)
        send_ev([{"type": "btn", "data": {"down": False, "button": btn}}]); time.sleep(0.15)
    spec = {' ': 'spc', '-': 'minus', '.': 'dot', '/': 'slash', '=': 'equal', ',': 'comma', ';': 'semicolon',
            ':': 'shift-semicolon', '[': 'bracket_left', ']': 'bracket_right', '"': 'shift-apostrophe',
            "_": 'shift-minus', '!': 'shift-1', '@': 'shift-2', '#': 'shift-3', '$': 'shift-4',
            '&': 'shift-7', '^': 'shift-6', '|': 'shift-backslash', '<': 'shift-comma', '>': 'shift-dot',
            '?': 'shift-slash', '\\': 'backslash',
            "'": 'apostrophe', '(': 'shift-9', ')': 'shift-0', '*': 'shift-8', '+': 'shift-equal', '%': 'shift-5'}
    for a in args:
        if a == "boot": continue
        if a.startswith("moveto:"):
            x, y = [int(v) for v in a[7:].split(",")]
            move_by(x - cur[0], y - cur[1])
            json.dump(cur, open(os.path.join(ROOT, "test", "mouse_pos.json"), "w"))
        elif a.startswith("pos:"):
            cur[0], cur[1] = [int(v) for v in a[4:].split(",")]
            json.dump(cur, open(os.path.join(ROOT, "test", "mouse_pos.json"), "w"))
        elif a.startswith("move:"):
            dx, dy = [int(v) for v in a[5:].split(",")]
            move_by(dx, dy)
            json.dump(cur, open(os.path.join(ROOT, "test", "mouse_pos.json"), "w"))
        elif a == "click": click("left")
        elif a in ("wheelup", "wheeldown"):
            wb = "wheel-up" if a == "wheelup" else "wheel-down"
            send_ev([{"type": "btn", "data": {"down": True, "button": wb}}]); time.sleep(0.06)
            send_ev([{"type": "btn", "data": {"down": False, "button": wb}}]); time.sleep(0.22)
        elif a == "rclick": click("right")
        elif a == "down":
            send_ev([{"type": "btn", "data": {"down": True, "button": "left"}}]); time.sleep(0.15)
        elif a == "up":
            send_ev([{"type": "btn", "data": {"down": False, "button": "left"}}]); time.sleep(0.15)
        elif a.startswith("key:"): hmp("sendkey %s 30" % a[4:]); time.sleep(0.2)
        elif a.startswith("text:"):
            for ch in a[5:]:
                if ch in spec: name = spec[ch]
                elif ch.isupper(): name = "shift-" + ch.lower()
                else: name = ch.lower()
                hmp("sendkey %s 25" % name); time.sleep(0.06)
        elif a.startswith("wait:"): time.sleep(float(a[5:]))
        elif a.startswith("shot:"):
            name = a[5:]
            ppm = os.path.join(ROOT, "test", name + ".ppm")
            if os.path.exists(ppm): os.remove(ppm)
            hmp('screendump "%s"' % ppm.replace("\\", "/")); time.sleep(0.5)
            if os.path.exists(ppm):
                Image.open(ppm).save(os.path.join(ROOT, "test", name + ".png")); os.remove(ppm)
                print("shot", name, "mouse@", cur)
            else: print("NO SHOT", name)
        elif a.startswith("pos:"):
            x, y = [int(v) for v in a[4:].split(",")]; cur[0], cur[1] = x, y
    if conn: conn[0].close()
    json.dump(cur, open(posf, "w"))

if __name__ == "__main__":
    args = sys.argv[1:]
    if args and args[0] == "boot":
        posf = os.path.join(ROOT, "test", "mouse_pos.json")
        if os.path.exists(posf): os.remove(posf)
        launch(); args = args[1:]
    main(args)