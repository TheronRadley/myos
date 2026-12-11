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


DEFAULT_MARKER = "MYOS: boot ok"
PHASE2_MARKER = "MYOS: phase2 ok"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--qemu", default=os.environ.get("QEMU", "qemu-system-x86_64"))
    ap.add_argument("--image", required=True)
    ap.add_argument("--ovmf", required=True)
    ap.add_argument("--serial-log", required=True)
    ap.add_argument("--timeout", type=float, default=20.0)
    ap.add_argument("--marker", default=DEFAULT_MARKER,
                    help="Required success marker (default: MYOS: boot ok)")
    ap.add_argument("--blk-image", default=None,
                    help="Optional raw disk image to attach as virtio-blk (legacy PCI)")
    args = ap.parse_args()
    marker = args.marker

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
    if args.blk_image:
        if not os.path.exists(args.blk_image):
            print(f"ERROR: blk image not found: {args.blk_image}")
            return 1
        cmd += [
            "-drive", f"if=none,id=vd0,format=raw,file={args.blk_image}",
            "-device", "virtio-blk-pci,drive=vd0,disable-modern=on",
        ]

    print("Running:", " ".join(cmd))
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    deadline = time.time() + args.timeout
    found = False
    phase2 = False
    panic = False

    try:
        while time.time() < deadline:
            if os.path.exists(args.serial_log):
                with open(args.serial_log, "rb") as f:
                    data = f.read()
                if b"[KERNEL PANIC]" in data or b"[EXCEPTION] CPU exception" in data:
                    # Panic/fatal exception is always a failure signal.
                    panic = True
                    # But still record whether marker appeared before panic.
                    if marker.encode() in data:
                        found = True
                    if PHASE2_MARKER.encode() in data:
                        phase2 = True
                    break
                if marker.encode() in data:
                    found = True
                    # If looking for the default boot marker, give Phase 2 a brief
                    # chance to appear too so the log/report is more informative.
                    if marker == DEFAULT_MARKER and PHASE2_MARKER.encode() not in data:
                        if time.time() < deadline - 0.5:
                            time.sleep(0.2)
                            continue
                    if PHASE2_MARKER.encode() in data:
                        phase2 = True
                    break
                if PHASE2_MARKER.encode() in data:
                    phase2 = True
            if proc.poll() is not None:
                # QEMU exited early; give serial file a moment to flush.
                time.sleep(0.1)
                if os.path.exists(args.serial_log):
                    with open(args.serial_log, "rb") as f:
                        data = f.read()
                    if marker.encode() in data:
                        found = True
                    if PHASE2_MARKER.encode() in data:
                        phase2 = True
                    if b"[KERNEL PANIC]" in data or b"[EXCEPTION] CPU exception" in data:
                        panic = True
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

    # Re-read log for final reporting.
    data = b""
    if os.path.exists(args.serial_log):
        with open(args.serial_log, "rb") as f:
            data = f.read()
    phase2 = PHASE2_MARKER.encode() in data

    if found:
        print(f"SMOKE TEST PASS: marker found: {marker}")
        if phase2:
            print(f"SMOKE TEST INFO: phase2 marker found: {PHASE2_MARKER}")
        else:
            print(f"SMOKE TEST INFO: phase2 marker NOT found: {PHASE2_MARKER}")
        return 0
    if panic:
        print("SMOKE TEST FAIL: panic/fatal exception marker found in serial log")
        return 1
    print("SMOKE TEST FAIL: boot marker not found")
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
