#!/usr/bin/env python3
"""Host test for tools/build/make_image.py.

Creates a small staging tree, builds an image, and verifies key on-disk
structures (MBR, GPT, FAT32 BPB, directory entries, file contents).
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile


SECTOR = 512


def le16(b, o):
    return struct.unpack_from("<H", b, o)[0]


def le32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def le64(b, o):
    return struct.unpack_from("<Q", b, o)[0]


def fail(msg):
    print(f"FAIL: {msg}")
    sys.exit(1)


def assert_eq(name, got, want):
    if got != want:
        fail(f"{name}: got {got!r}, want {want!r}")
    print(f"  ok: {name}")


def read_fat_chain(img, fat_start, data_start, spc, bps, start_cluster):
    data = b""
    c = start_cluster
    seen = set()
    while 2 <= c < 0x0FFFFFF8:
        if c in seen:
            fail("FAT loop detected")
        seen.add(c)
        off = data_start + (c - 2) * spc * bps
        data += img[off:off + spc * bps]
        entry_off = fat_start + c * 4
        c = le32(img, entry_off) & 0x0FFFFFFF
    return data


def parse_dir(data):
    entries = []
    for i in range(0, len(data), 32):
        e = data[i:i + 32]
        if len(e) < 32:
            break
        if e[0] == 0x00:
            break
        if e[0] == 0xE5:
            continue
        attr = e[11]
        # Skip LFN entries
        if (attr & 0x0F) == 0x0F:
            continue
        name = e[0:8].decode("ascii", errors="ignore").rstrip()
        ext = e[8:11].decode("ascii", errors="ignore").rstrip()
        full = name + ("." + ext if ext else "")
        start = le16(e, 26) | (le16(e, 20) << 16)
        size = le32(e, 28)
        entries.append({"name": full, "attr": attr, "start": start, "size": size})
    return entries


def main():
    repo = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
    builder = os.path.join(repo, "tools", "build", "make_image.py")

    with tempfile.TemporaryDirectory() as td:
        root = os.path.join(td, "root")
        os.makedirs(os.path.join(root, "EFI", "BOOT"))
        os.makedirs(os.path.join(root, "boot", "limine"))

        efi_data = b"FAKE_EFI_BOOTLOADER"
        kernel_data = b"FAKE_KERNEL_ELF_DATA_1234567890"
        cfg_data = b"timeout: 0\n/MyOS\n    protocol: limine\n"

        with open(os.path.join(root, "EFI", "BOOT", "BOOTX64.EFI"), "wb") as f:
            f.write(efi_data)
        with open(os.path.join(root, "boot", "limine", "kernel.elf"), "wb") as f:
            f.write(kernel_data)
        with open(os.path.join(root, "boot", "limine", "limine.conf"), "wb") as f:
            f.write(cfg_data)

        out = os.path.join(td, "test.img")
        r = subprocess.run([sys.executable, builder, "--root", root, "--output", out, "--size-mb", "64"],
                           capture_output=True, text=True)
        print(r.stdout)
        if r.returncode != 0:
            print(r.stderr)
            fail(f"make_image.py exited with {r.returncode}")

        img = open(out, "rb").read()

        # Basic size
        assert_eq("image size", len(img), 64 * 1024 * 1024)

        # MBR
        assert_eq("MBR signature", (img[510], img[511]), (0x55, 0xAA))
        assert_eq("MBR protective type", img[446 + 4], 0xEE)

        # GPT
        assert_eq("GPT signature", img[SECTOR:SECTOR + 8], b"EFI PART")
        entry0 = img[2 * SECTOR:2 * SECTOR + 128]
        type_guid = entry0[0:16]
        # EFI System Partition GUID (mixed-endian on disk)
        assert_eq("ESP type GUID", type_guid.hex(), "28732ac11ff8d211ba4b00a0c93ec93b")
        part_start = le64(entry0, 32)
        part_end = le64(entry0, 40)
        assert_eq("partition start LBA", part_start, 2048)
        assert(part_end > part_start)

        # FAT32 BPB
        p = part_start * SECTOR
        assert_eq("FAT boot sig", (img[p + 510], img[p + 511]), (0x55, 0xAA))
        assert_eq("OEM name", img[p + 3:p + 11], b"MSWIN4.1")
        bps = le16(img, p + 11)
        spc = img[p + 13]
        reserved = le16(img, p + 14)
        num_fats = img[p + 16]
        spf = le32(img, p + 36)
        root_cluster = le32(img, p + 44)
        assert_eq("bytes/sector", bps, 512)
        assert_eq("sectors/cluster", spc, 1)
        assert_eq("reserved sectors", reserved, 32)
        assert_eq("num fats", num_fats, 2)
        assert_eq("root cluster", root_cluster, 2)
        assert_eq("fs type", img[p + 82:p + 90], b"FAT32   ")

        # FSInfo
        fsinfo = img[p + SECTOR:p + 2 * SECTOR]
        assert_eq("FSInfo lead", fsinfo[0:4], b"RRaA")
        assert_eq("FSInfo struc", fsinfo[484:488], b"rrAa")
        assert_eq("FSInfo trail", struct.unpack_from("<I", fsinfo, 508)[0], 0xAA550000)

        # Walk filesystem
        fat_start = p + reserved * bps
        data_start = fat_start + num_fats * spf * bps

        root = parse_dir(read_fat_chain(img, fat_start, data_start, spc, bps, root_cluster))
        names = [e["name"] for e in root]
        assert "EFI" in names
        assert "BOOT" in names

        def find(entries, name):
            for e in entries:
                if e["name"] == name:
                    return e
            return None

        efi_dir = find(root, "EFI")
        assert efi_dir is not None
        boot_dir_lvl1 = find(parse_dir(read_fat_chain(img, fat_start, data_start, spc, bps, efi_dir["start"])), "BOOT")
        assert boot_dir_lvl1 is not None
        bootx64 = find(parse_dir(read_fat_chain(img, fat_start, data_start, spc, bps, boot_dir_lvl1["start"])), "BOOTX64.EFI")
        assert bootx64 is not None
        got = read_fat_chain(img, fat_start, data_start, spc, bps, bootx64["start"])[:bootx64["size"]]
        assert_eq("BOOTX64.EFI content", got, efi_data)

        boot_dir = find(root, "BOOT")
        assert boot_dir is not None
        limine_dir = find(parse_dir(read_fat_chain(img, fat_start, data_start, spc, bps, boot_dir["start"])), "LIMINE")
        assert limine_dir is not None
        limine_entries = parse_dir(read_fat_chain(img, fat_start, data_start, spc, bps, limine_dir["start"]))
        kernel = find(limine_entries, "KERNEL.ELF")
        assert kernel is not None
        # Config may use LFN (limine.conf) so find by matching content
        cfg = None
        for e in limine_entries:
            if (e["attr"] & 0x10) != 0:
                continue
            if e["name"] == "KERNEL.ELF":
                continue
            data = read_fat_chain(img, fat_start, data_start, spc, bps, e["start"])[:e["size"]]
            if data == cfg_data:
                cfg = e
                got_cfg = data
                break
        assert cfg is not None, f"config file not found in { [e['name'] for e in limine_entries] }"
        got_kernel = read_fat_chain(img, fat_start, data_start, spc, bps, kernel["start"])[:kernel["size"]]
        assert_eq("kernel.elf content", got_kernel, kernel_data)
        assert_eq("limine.conf content", got_cfg, cfg_data)

    print("image builder test: PASS")


if __name__ == "__main__":
    main()
