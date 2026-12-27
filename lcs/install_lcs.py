#!/usr/bin/env python3
"""Install the WCT-LCS files into the copied rootfs / ESP staging tree.

Run from anywhere:  python install_lcs.py
Only touches files inside this project folder (wctos-multicolor-lcs/).
"""
from __future__ import annotations

import json
import os
import shutil
from pathlib import Path

HERE = Path(__file__).resolve().parent          # .../wctos-multicolor-lcs/lcs
PROJECT = HERE.parent
LINUX = PROJECT / "linux"
ROOTFS = LINUX / "rootfs"
ESP = LINUX / "esp"
OVERLAY = HERE / "overlay"


def ensure_modes():
    modes_path = LINUX / "modes.json"
    modes = json.loads(modes_path.read_text(encoding="utf-8"))
    changed = 0
    for dirpath, dirnames, filenames in os.walk(OVERLAY):
        rel_dir = os.path.relpath(dirpath, OVERLAY).replace("\\", "/")
        if rel_dir == ".":
            continue
        for d in list(dirnames):
            rel = (rel_dir + "/" + d).replace("//", "/")
            if modes.get(rel) != 0o755:
                modes[rel] = 0o755
                changed += 1
        for fn in filenames:
            rel = (rel_dir + "/" + fn).replace("//", "/")
            full = Path(dirpath) / fn
            mode = 0o755 if rel.startswith("usr/local/bin/") else 0o644
            if modes.get(rel) != mode:
                modes[rel] = mode
                changed += 1
    # directories that exist in rootfs but may lack an explicit mode entry
    for rel in ("usr/local", "usr/local/bin", "usr/lib/wct-lcs", "opt"):
        if rel not in modes:
            modes[rel] = 0o755
            changed += 1
    # /init is our new script
    if modes.get("init") != 0o755:
        modes["init"] = 0o755
        changed += 1
    if changed:
        modes_path.write_text(json.dumps(modes, indent=1, sort_keys=True), encoding="utf-8")
    print(f"modes.json updated ({changed} entries)")


def install_overlay():
    n = 0
    for dirpath, dirnames, filenames in os.walk(OVERLAY):
        rel_dir = os.path.relpath(dirpath, OVERLAY)
        for fn in filenames:
            src = Path(dirpath) / fn
            dst = ROOTFS / rel_dir / fn if rel_dir != "." else ROOTFS / fn
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src, dst)
            if str(rel_dir).replace("\\", "/").startswith("usr/local/bin"):
                os.chmod(dst, 0o755)
            n += 1
    print(f"overlay installed: {n} files -> {ROOTFS}")


def install_init():
    src = HERE / "init.sh"
    dst = ROOTFS / "init"
    shutil.copyfile(src, dst)
    os.chmod(dst, 0o755)
    print("init installed:", dst)


def install_repo():
    repo = ESP / "compat" / "repo"
    repo.mkdir(parents=True, exist_ok=True)
    (ESP / "compat" / "apps").mkdir(parents=True, exist_ok=True)
    shutil.copyfile(HERE / "repo" / "index.txt", repo / "index.txt")
    idx = (HERE / "repo" / "index.txt").read_text(encoding="utf-8")
    debs = []
    for line in idx.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        deb = line.split("|")[2].strip()
        debs.append(deb)
        if not (repo / deb).is_file():
            raise SystemExit(f"missing repo package: {repo / deb} (download it first)")
    readme = ESP / "compat" / "README.TXT"
    readme.write_text(
        "WCT-LCS shared volume folder\r\n"
        "  repo\\index.txt + *.deb : offline Linux software repository (wct-pkg install NAME)\r\n"
        "  apps\\installed.list    : packages installed with wct-pkg (re-expanded at every Linux boot)\r\n"
        "  apps\\local\\*.deb       : local .deb files installed by path\r\n"
        "  request.txt            : one-shot command written by native 'lrun CMD...' (deleted after use)\r\n"
        "  auto.sh                : optional commands executed once at each Linux boot\r\n",
        encoding="utf-8", newline="")
    print(f"repo installed: {len(debs)} packages -> {repo}")


def main():
    install_overlay()
    install_init()
    ensure_modes()
    install_repo()


if __name__ == "__main__":
    main()