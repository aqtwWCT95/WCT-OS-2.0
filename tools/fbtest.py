# -*- coding: utf-8 -*-
import os, socket, subprocess, time, shutil
root = r"H:\wctos\wctos-multicolor-lcs"
os.chdir(root)
subprocess.call(["taskkill", "/F", "/IM", "qemu-system-x86_64.exe"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1)
shutil.copyfile(r"C:\QEMU\QEMU\share\edk2-i386-vars.fd", r"test\OVMF_VARS.fd")
if os.path.exists(r"test\ser.txt"):
    os.remove(r"test\ser.txt")
args = [r"C:\QEMU\QEMU\qemu-system-x86_64.exe", "-name", "WCT-Kernel", "-machine", "q35", "-m", "512", "-smp", "1",
        "-drive", "if=pflash,format=raw,readonly=on,file=C:\\QEMU\\QEMU\\share\\edk2-x86_64-code.fd",
        "-drive", "if=pflash,format=raw,file=test\\OVMF_VARS.fd",
        "-drive", "file=test\\wctk.img,format=raw,if=ide",
        "-display", "none", "-vga", "std", "-serial", "file:test\\ser.txt",
        "-monitor", "tcp:127.0.0.1:45455,server,nowait", "-boot", "order=c", "-no-reboot", "-d", "int,cpu_reset", "-D", "test\\\\kq.log"]
p = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(11)
def hmp(cmd):
    s = socket.create_connection(("127.0.0.1", 45455), timeout=10)
    s.settimeout(1.0)
    time.sleep(0.2)
    try: s.recv(65536)
    except Exception: pass
    s.sendall((cmd + "\n").encode())
    time.sleep(0.6)
    try: s.recv(65536)
    except Exception: pass
    s.close()
ppm = r"%s\test\k11.ppm" % root
if os.path.exists(ppm): os.remove(ppm)
hmp('screendump "%s"' % ppm.replace("\\", "/"))
if os.path.exists(ppm):
    from PIL import Image
    im = Image.open(ppm); print("shot", im.size); im.save(r"%s\test\k11.png" % root)
else:
    print("no shot")
if os.path.exists(r"test\ser.txt"):
    data = open(r"test\ser.txt", "rb").read()
    print("serial:", data[-800:].decode("latin1", "replace"))
else:
    print("no serial log")
print("qemu alive:", p.poll() is None)