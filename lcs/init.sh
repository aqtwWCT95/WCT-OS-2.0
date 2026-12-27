#!/bin/busybox sh
# WCT-OS LTS 1.0 initramfs init
# Multicolor + WCT-LCS edition: adds the Linux software compatibility layer
# (native `lrun` bridge, persistent /fat/compat/apps, wct-pkg / wct-run hooks)

/bin/busybox --install -s /bin
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
export HOME=/root
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mkdir -p /dev /proc /sys /run /tmp /fat /dev/pts /dev/shm
mount -t devtmpfs devtmpfs /dev 2>/dev/null
mkdir -p /dev/pts /dev/shm
mount -t devpts devpts /dev/pts 2>/dev/null
mount -t tmpfs tmpfs /run 2>/dev/null
mount -t tmpfs tmpfs /tmp 2>/dev/null

hostname wct-os 2>/dev/null
ldconfig 2>/dev/null

# Build the module index inside the initramfs, then load storage and FAT modules.
depmod -a 6.1.0-50-amd64 >/dev/null 2>&1
for mod in ata_piix libata scsi_mod sd_mod ahci virtio_blk virtio_pci nvme xhci_pci usb_storage vfat fat nls_cp437 nls_iso8859-1 nls_utf8 nls_ascii bochs; do
    modprobe -q "$mod" 2>/dev/null
done

FatMounted=0
for dev in /dev/sda1 /dev/vda1 /dev/nvme0n1p1 /dev/mmcblk0p1 /dev/sdb1; do
    if [ -b "$dev" ]; then
        if mount -t vfat -o rw,iocharset=utf8,umask=000 "$dev" /fat 2>/dev/null; then
            if [ -d /fat/wct ]; then FatMounted=1; break; fi
            umount /fat
        fi
        if mount -t vfat -o rw,iocharset=ascii,umask=000 "$dev" /fat 2>/dev/null; then
            if [ -d /fat/wct ]; then FatMounted=1; break; fi
            umount /fat
        fi
    fi
done

if [ "$FatMounted" = "1" ]; then
    mkdir -p /fat/home/wct /fat/data /fat/tmp
    ln -sfn /fat/home/wct /home/wct
else
    echo "WCT-OS: FAT32 partition was not found; using a RAM-only home."
    mkdir -p /home/wct
fi

export HOME=/home/wct
export USER=wct
export LOGNAME=wct
export SHELL=/bin/bash
export LANG=C.UTF-8
export LC_ALL=C.UTF-8
export TERM=linux

# ===================== WCT-LCS: Linux software compatibility layer =====================
# Installed apps are re-expanded from /fat/compat/apps/installed.list into RAM
# (/opt/wct-apps) on every boot, and their private libraries live in
# /opt/wct-apps/lib which is searched by every process.
export WCT_LCS=1
export WCT_COMPAT=/fat/compat
export WCT_APPS=/opt/wct-apps
export LD_LIBRARY_PATH=/opt/wct-apps/lib:/usr/lib/x86_64-linux-gnu:/lib/x86_64-linux-gnu
mkdir -p /opt/wct-apps/lib /usr/local/bin /usr/lib/wct-lcs 2>/dev/null

if [ "$FatMounted" = "1" ] && [ -x /usr/local/bin/wct-pkg ]; then
    /usr/local/bin/wct-pkg restore --quiet >/dev/null 2>&1
fi

# A larger console font makes the 1280x800 UEFI framebuffer readable.
if [ -x /usr/bin/setfont ] || [ -x /bin/setfont ]; then
    for f in /usr/share/consolefonts/Uni2-Terminus32x16.psf.gz /usr/share/consolefonts/Lat15-Terminus32x16.psf.gz /usr/share/consolefonts/Uni2-Terminus28x14.psf.gz; do
        if [ -f "$f" ]; then
            setfont -C /dev/tty1 "$f" 2>/dev/null && break
        fi
    done
fi

# 1) One-shot request written by the native shell command `lrun CMD...`:
#    run it on tty1, then reboot straight back into WCT-OS Native.
if [ "$FatMounted" = "1" ] && [ -s /fat/compat/request.txt ]; then
    cp /fat/compat/request.txt /tmp/lx-request.cmd
    rm -f /fat/compat/request.txt
    sync
    cd /home/wct
    if [ -c /dev/tty1 ]; then
        exec setsid cttyhack /bin/bash /usr/local/bin/wct-request < /dev/tty1 > /dev/tty1 2>&1
    else
        exec /bin/bash /usr/local/bin/wct-request
    fi
fi

# 2) Optional user autostart hook: /fat/compat/auto.sh (runs once per Linux boot)
if [ "$FatMounted" = "1" ] && [ -s /fat/compat/auto.sh ]; then
    cp /fat/compat/auto.sh /tmp/wct-auto.sh
    ( cd /home/wct && WCT_AUTORUN=1 /bin/bash /tmp/wct-auto.sh ) < /dev/tty1 > /dev/tty1 2>&1
fi
# ================================ end WCT-LCS hooks ====================================

cd /home/wct
clear 2>/dev/null
cat /etc/motd

if [ -c /dev/tty1 ]; then
    exec setsid cttyhack /bin/bash --login < /dev/tty1 > /dev/tty1 2>&1
elif [ -x /bin/bash ]; then
    exec /bin/bash --login
else
    exec /bin/sh -l
fi