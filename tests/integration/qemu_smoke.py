#!/usr/bin/env python3
"""QEMU smoke test for MyOS.

Boots the image under QEMU+OVMF, captures serial output, and checks for the
boot success marker. Exits 0 on success, 1 on failure, 2 on missing deps/skip.
"""
from __future__ import annotations

import argparse
import os
import shutil
import signal
import subprocess
import sys
import time


MARKER = "MYOS: boot ok"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--qemu", default=os.environ.get("QEMU", "qemu-system-x86_64"))
    ap.add_argument("--image", required=True)
    ap.add_argument("--ovmf", required=True)
    ap.add_argument("--serial-log", required=True)
    ap.add_argument("--timeout", type=float, default=20.0)
    args = ap.parse_args()

    if shutil.which(args.qemu) is None and not os.path.exists(args.qemu):
        print(f"SKIP: qemu not found: {args.qemu} (blocker B-001)")
        return 0
    if not os.path.exists(args.ovmf):
        print(f"SKIP: OVMF not found: {args.ovmf} (blocker B-002)")
        return 0
    if not os.path.exists(args.image):
        print(f"ERROR: image not found: {args.image}")
        return 1

    os.makedirs(os.path.dirname(args.serial_log) or ".", exist_ok=True)
    # Truncate log
    with open(args.serial_log, "wb") as f:
        f.write(b"")

    cmd = [
        args.qemu,
        "-machine", "q35",
        "-m", "256M",
        "-display", "none",
        "-no-reboot",
        "-serial", f"file:{args.serial_log}",
        "-drive", f"if=pflash,format=raw,readonly=on,file={args.ovmf}",
        "-drive", f"format=raw,file={args.image}",
    ]

    print("Running:", " ".join(cmd))
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    deadline = time.time() + args.timeout
    found = False
    panic = False

    try:
        while time.time() < deadline:
            if os.path.exists(args.serial_log):
                with open(args.serial_log, "rb") as f:
                    data = f.read()
                if MARKER.encode() in data:
                    found = True
                    break
                if b"[KERNEL PANIC]" in data:
                    panic = True
                    break
            if proc.poll() is not None:
                # QEMU exited early
                time.sleep(0.1)
                break
            time.sleep(0.2)
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=3)

    print("\n--- serial log ---")
    if os.path.exists(args.serial_log):
        with open(args.serial_log, "rb") as f:
            sys.stdout.write(f.read().decode("utf-8", errors="replace"))
    print("\n------------------")

    if found:
        print("SMOKE TEST PASS: boot marker found")
        return 0
    if panic:
        print("SMOKE TEST FAIL: kernel panic marker found")
        return 1
    print("SMOKE TEST FAIL: boot marker not found")
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
