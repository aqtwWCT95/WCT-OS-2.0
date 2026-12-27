#!/usr/bin/env python3
"""Fetch the MicroPython source subset needed by the WCT OS embedded port.

Downloads files from GitHub via the REST API (works when codeload/raw is blocked).
Usage: set GH_TOKEN (optional) and run: python tools/fetch_micropython.py
"""
from __future__ import annotations

import base64
import json
import os
import sys
import time
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

TAG = "v1.23.0"
REPO = "micropython/micropython"
DEST = Path(__file__).resolve().parent.parent / "third_party" / "micropython"
PREFIXES = (
    "py/",
    "ports/minimal/",
    "shared/readline/",
    "shared/runtime/",
    "shared/timeutils/",
    "shared/libc/",
)
EXACT = (
    "extmod/modplatform.h",
    "LICENSE",
)
TOKEN = os.environ.get("GH_TOKEN", "")


def api(url: str, raw: bool = False):
    headers = {"User-Agent": "WCT-OS-MicroPythonFetch", "Accept": "application/vnd.github+json"}
    if TOKEN:
        headers["Authorization"] = f"Bearer {TOKEN}"
    last = None
    for attempt in range(5):
        try:
            req = urllib.request.Request(url, headers=headers)
            with urllib.request.urlopen(req, timeout=45) as resp:
                data = resp.read()
            return data if raw else json.loads(data.decode("utf-8"))
        except Exception as exc:  # retry transient network / rate issues
            last = exc
            time.sleep(1.5 * (attempt + 1))
    raise RuntimeError(f"GET {url} failed: {last}")


def main() -> int:
    tree = api(f"https://api.github.com/repos/{REPO}/git/trees/{TAG}?recursive=1")
    blobs = [e["path"] for e in tree["tree"] if e["type"] == "blob" and (e["path"].startswith(PREFIXES) or e["path"] in EXACT)]
    print(f"[mp] fetching {len(blobs)} files from {REPO}@{TAG} -> {DEST}")
    DEST.mkdir(parents=True, exist_ok=True)

    def fetch(path: str) -> None:
        out = DEST / path
        # small C/H files are fetched via contents API (base64 JSON)
        meta = api(f"https://api.github.com/repos/{REPO}/contents/{path}?ref={TAG}")
        if meta.get("encoding") != "base64" or "content" not in meta:
            raise RuntimeError(f"unexpected API response for {path}")
        data = base64.b64decode(meta["content"])
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(data)

    done = 0
    with ThreadPoolExecutor(max_workers=6) as pool:
        for _ in pool.map(fetch, blobs):
            done += 1
            if done % 25 == 0:
                print(f"[mp] {done}/{len(blobs)}")
    print(f"[mp] done: {done} files")
    return 0


if __name__ == "__main__":
    sys.exit(main())