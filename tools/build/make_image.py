#!/usr/bin/env python3
"""
make_image.py - create a bootable UEFI GPT+FAT32 disk image for MyOS.

This tool exists because the development environment may not have xorriso,
mtools, or mkfs.fat installed. It builds a raw disk image containing:
  - a GPT partition table
  - one EFI System Partition (ESP), formatted as FAT32
  - the contents of a staging root directory copied into the ESP

The image is suitable for QEMU:
  qemu-system-x86_64 -drive if=pflash,format=raw,readonly=on,file=OVMF.fd \
                     -drive format=raw,file=dist/myos.img

Limitations (intentional for this phase):
  - FAT32 only (no FAT12/16)
  - Minimal LFN support (enough for boot payload names like limine.conf)
  - No timestamps (fixed epoch)
  - No file deletion/compaction (build-once image)
  - Sufficient for the small boot payload (bootloader + config + kernel)
"""
from __future__ import annotations

import argparse
import os
import struct
import zlib
from dataclasses import dataclass, field
from typing import Dict, List, Tuple


SECTOR_SIZE = 512
GPT_HEADER_LBA = 1
GPT_ENTRIES_LBA = 2
GPT_ENTRIES_COUNT = 128
GPT_ENTRY_SIZE = 128

# EFI System Partition GUID: C12A7328-F81F-11D2-BA4B-00A0C93EC93B
EFI_SYSTEM_PART_GUID = bytes.fromhex(
    "28732ac1 1ff8 d211 ba4b 00a0c93ec93b".replace(" ", "")
)
# We'll generate fixed deterministic GUIDs for the disk/partition so the same
# inputs produce the same image.
DISK_GUID = bytes.fromhex("a1b2c3d4 e5f6 4711 8899 001122334455".replace(" ", ""))
PART_GUID = bytes.fromhex("11223344 5566 7788 99aa bbccddeeff00".replace(" ", ""))

ATTR_NAME = 0x08
ATTR_DIR = 0x10


def le16(v: int) -> bytes:
    return struct.pack("<H", v & 0xFFFF)


def le32(v: int) -> bytes:
    return struct.pack("<I", v & 0xFFFFFFFF)


def le64(v: int) -> bytes:
    return struct.pack("<Q", v & 0xFFFFFFFFFFFFFFFF)


def pad_to_sector(data: bytes) -> bytes:
    rem = len(data) % SECTOR_SIZE
    if rem == 0:
        return data
    return data + b"\x00" * (SECTOR_SIZE - rem)


def align_up(value: int, align: int) -> int:
    return (value + align - 1) // align * align


def _fits_83(name: str) -> bool:
    if name in (".", ".."):
        return True
    if "." in name:
        base, ext = name.rsplit(".", 1)
    else:
        base, ext = name, ""
    allowed = set("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!#$%&'()-@^_`{}~")
    base_up = base.upper()
    ext_up = ext.upper()
    if len(base) < 1 or len(base) > 8 or len(ext) > 3:
        return False
    return all(ch in allowed for ch in base_up + ext_up)


def make_83_name(name: str, used: set[bytes] | None = None) -> bytes:
    """
    Convert a filename to a FAT 8.3 directory entry name (11 bytes).
    If the name does not fit 8.3, generates a numeric-tail short alias (~N).
    """
    if name in (".", ".."):
        raw = name.ljust(11)
        return raw.encode("ascii", errors="strict")

    if "." in name:
        base, ext = name.rsplit(".", 1)
    else:
        base, ext = name, ""

    base_up = base.upper()
    ext_up = ext.upper()
    allowed = set("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!#$%&'()-@^_`{}~")

    def sanitize(s: str) -> str:
        out = []
        for ch in s:
            out.append(ch if ch in allowed else "_")
        return "".join(out) if out else "_"

    base_clean = sanitize(base_up)
    ext_clean = sanitize(ext_up)

    if _fits_83(name):
        candidate = (base_up.ljust(8) + ext_up.ljust(3)).encode("ascii")
        if used is None or candidate not in used:
            if used is not None:
                used.add(candidate)
            return candidate
        # fall through to alias if collision

    ext3 = ext_clean[:3].ljust(3)
    for n in range(1, 100000):
        suffix = f"~{n}"
        max_base = 8 - len(suffix)
        base_part = (base_clean[:max_base] + suffix).ljust(8)
        candidate = (base_part + ext3).encode("ascii", errors="replace")
        if used is None or candidate not in used:
            if used is not None:
                used.add(candidate)
            return candidate
    raise ValueError(f"Could not generate short name for '{name}'")


def lfn_checksum(name83: bytes) -> int:
    s = 0
    for b in name83:
        s = (((s & 1) << 7) + (s >> 1) + b) & 0xFF
    return s


def make_lfn_entries(long_name: str, short_name83: bytes) -> bytes:
    """Return LFN directory entries (to be placed before the short 8.3 entry)."""
    ucs2: list[int] = []
    for ch in long_name:
        code = ord(ch)
        if code > 0xFFFF:
            code = 0xFFFD
        ucs2.append(code)
    ucs2.append(0x0000)  # null terminator
    while len(ucs2) % 13 != 0:
        ucs2.append(0xFFFF)

    n_entries = len(ucs2) // 13
    csum = lfn_checksum(short_name83)
    result = bytearray()
    # Store in reverse sequence order (last entry first on disk)
    for seq in range(n_entries, 0, -1):
        chunk = ucs2[(seq - 1) * 13: seq * 13]
        entry = bytearray(32)
        entry[0] = seq | (0x40 if seq == n_entries else 0)
        for i in range(5):
            struct.pack_into("<H", entry, 1 + i * 2, chunk[i])
        entry[11] = 0x0F  # LFN attribute
        entry[12] = 0
        entry[13] = csum
        for i in range(6):
            struct.pack_into("<H", entry, 14 + i * 2, chunk[5 + i])
        entry[26] = 0
        entry[27] = 0
        for i in range(2):
            struct.pack_into("<H", entry, 28 + i * 2, chunk[11 + i])
        result += entry
    return bytes(result)


def needs_lfn(name: str) -> bool:
    return not _fits_83(name)


@dataclass
class FatFile:
    name: str
    data: bytes
    start_cluster: int = 0
    size: int = 0


@dataclass
class FatDir:
    name: str
    children: Dict[str, "FatDir | FatFile"] = field(default_factory=dict)
    start_cluster: int = 0


class Fat32Builder:
    def __init__(self, total_sectors: int, sectors_per_cluster: int = 1,
                 reserved_sectors: int = 32, num_fats: int = 2,
                 hidden_sectors: int = 0):
        self.total_sectors = total_sectors
        self.sectors_per_cluster = sectors_per_cluster
        self.reserved_sectors = reserved_sectors
        self.num_fats = num_fats
        self.hidden_sectors = hidden_sectors
        self.bytes_per_sector = SECTOR_SIZE
        self.cluster_size = self.sectors_per_cluster * self.bytes_per_sector

        self.sectors_per_fat = self._compute_spf()
        self.data_start_sector = self.reserved_sectors + self.num_fats * self.sectors_per_fat
        self.data_sectors = self.total_sectors - self.data_start_sector
        if self.data_sectors <= 0:
            raise ValueError("Image too small for FAT32")
        self.cluster_count = self.data_sectors // self.sectors_per_cluster
        if self.cluster_count < 65525:
            raise ValueError(
                f"Cluster count {self.cluster_count} is too small for FAT32; "
                f"increase image size"
            )

        # FAT: array of uint32 entries (cluster_count + 2 entries)
        fat_entries = self.cluster_count + 2
        self.fat = [0] * fat_entries
        # cluster 0 and 1 reserved
        self.fat[0] = 0x0FFFFFF8
        self.fat[1] = 0x0FFFFFFF
        self.next_free_cluster = 2

        # Cluster data storage: cluster_number -> bytes
        self.cluster_data: Dict[int, bytes] = {}

        # Root directory
        self.root = FatDir(name="")
        self.root.start_cluster = 2
        self._alloc_specific_cluster(2)
        self.cluster_data[2] = b""

    def _compute_spf(self) -> int:
        # Iterate to converge sectors_per_fat
        spf = 1
        for _ in range(10):
            data_sectors = self.total_sectors - self.reserved_sectors - self.num_fats * spf
            cluster_count = data_sectors // self.sectors_per_cluster
            needed = (cluster_count + 2) * 4  # bytes
            new_spf = align_up(needed, self.bytes_per_sector) // self.bytes_per_sector
            if new_spf == spf:
                return spf
            spf = new_spf
        return spf

    def _alloc_specific_cluster(self, cluster: int) -> None:
        if cluster >= len(self.fat):
            raise ValueError("Cluster out of range")
        if self.fat[cluster] != 0:
            raise ValueError(f"Cluster {cluster} already allocated")
        self.fat[cluster] = 0x0FFFFFFF  # EOC for now
        if cluster >= self.next_free_cluster:
            self.next_free_cluster = cluster + 1

    def _alloc_cluster(self) -> int:
        for c in range(self.next_free_cluster, len(self.fat)):
            if self.fat[c] == 0:
                self.fat[c] = 0x0FFFFFFF
                self.next_free_cluster = c + 1
                return c
        raise ValueError("Out of disk space in FAT32 image")

    def _alloc_chain(self, data: bytes) -> int:
        if len(data) == 0:
            return 0
        chunks = [data[i:i + self.cluster_size] for i in range(0, len(data), self.cluster_size)]
        clusters: List[int] = []
        for _ in chunks:
            clusters.append(self._alloc_cluster())
        for i, c in enumerate(clusters):
            if i + 1 < len(clusters):
                self.fat[c] = clusters[i + 1]
            else:
                self.fat[c] = 0x0FFFFFFF
            chunk = chunks[i]
            if len(chunk) < self.cluster_size:
                chunk = chunk + b"\x00" * (self.cluster_size - len(chunk))
            self.cluster_data[c] = chunk
        return clusters[0]

    def _write_cluster_chain(self, start_cluster: int, data: bytes) -> None:
        """Write data into an existing cluster chain, allocating more clusters if needed."""
        if start_cluster < 2:
            raise ValueError("Invalid start cluster")
        chunks = [data[i:i + self.cluster_size] for i in range(0, len(data), self.cluster_size)] or [b""]
        clusters: List[int] = []
        c = start_cluster
        while c != 0 and c < 0x0FFFFFF8:
            clusters.append(c)
            c = self.fat[c]
        # Extend chain if needed
        while len(clusters) < len(chunks):
            new_c = self._alloc_cluster()
            self.fat[clusters[-1]] = new_c
            clusters.append(new_c)
        # Trim extra clusters
        if len(clusters) > len(chunks):
            for extra in clusters[len(chunks):]:
                self.fat[extra] = 0
                self.cluster_data.pop(extra, None)
            self.fat[clusters[len(chunks) - 1]] = 0x0FFFFFFF
            clusters = clusters[:len(chunks)]

        for i, cl in enumerate(clusters):
            chunk = chunks[i]
            if len(chunk) < self.cluster_size:
                chunk = chunk + b"\x00" * (self.cluster_size - len(chunk))
            self.cluster_data[cl] = chunk

    @staticmethod
    def _dir_entry(name83: bytes, attr: int, start_cluster: int, size: int) -> bytes:
        entry = bytearray(32)
        entry[0:11] = name83
        entry[11] = attr & 0xFF
        # creation/mod times left as zero
        entry[20:22] = le16((start_cluster >> 16) & 0xFFFF)  # high cluster
        entry[26:28] = le16(start_cluster & 0xFFFF)           # low cluster
        entry[28:32] = le32(size)
        return bytes(entry)

    def _ensure_dir(self, parent: FatDir, name: str) -> FatDir:
        key = name.upper()
        existing = parent.children.get(key)
        if isinstance(existing, FatDir):
            return existing
        if existing is not None:
            raise ValueError(f"'{name}' exists and is not a directory")

        new_dir = FatDir(name=name)
        new_dir.start_cluster = self._alloc_cluster()
        self.cluster_data[new_dir.start_cluster] = b"\x00" * self.cluster_size
        parent.children[key] = new_dir

        # Create '.' and '..' entries
        dot = self._dir_entry(make_83_name("."), ATTR_DIR, new_dir.start_cluster, 0)
        dotdot_cluster = parent.start_cluster if parent.start_cluster != self.root.start_cluster else 0
        # For FAT32, '..' of a subdir pointing to root should store 0
        if parent is self.root:
            dotdot_cluster = 0
        else:
            dotdot_cluster = parent.start_cluster
        dotdot = self._dir_entry(make_83_name(".."), ATTR_DIR, dotdot_cluster, 0)
        self._write_cluster_chain(new_dir.start_cluster, dot + dotdot)
        return new_dir

    def _add_file(self, parent: FatDir, name: str, data: bytes) -> None:
        key = name.upper()
        if key in parent.children:
            raise ValueError(f"Duplicate entry '{name}'")
        f = FatFile(name=name, data=data, size=len(data))
        f.start_cluster = self._alloc_chain(data) if len(data) > 0 else 0
        parent.children[key] = f

    def mkdir_p(self, path_parts: List[str]) -> FatDir:
        cur = self.root
        for part in path_parts:
            if not part:
                continue
            cur = self._ensure_dir(cur, part)
        return cur

    def add_file(self, path_parts: List[str], data: bytes) -> None:
        if not path_parts:
            raise ValueError("Empty file path")
        *dirs, filename = path_parts
        parent = self.mkdir_p(list(dirs))
        self._add_file(parent, filename, data)

    def _dir_entries_bytes(self, directory: FatDir) -> bytes:
        # '.' and '..' are already in cluster_data for non-root dirs;
        # for root, we must include them (or at least have a valid dir).
        entries = bytearray()
        used_short: set[bytes] = set()

        if directory is self.root:
            # Root gets . entry pointing to itself (cluster 2)
            dot_name = make_83_name(".")
            dotdot_name = make_83_name("..")
            used_short.add(dot_name)
            used_short.add(dotdot_name)
            entries += self._dir_entry(dot_name, ATTR_DIR, directory.start_cluster, 0)
            entries += self._dir_entry(dotdot_name, ATTR_DIR, 0, 0)
        else:
            # Reload existing '.' and '..' from cluster_data first 64 bytes
            existing = self.cluster_data.get(directory.start_cluster, b"")
            if len(existing) >= 64:
                entries += existing[:64]
                # Mark the dot/dotdot names as used
                used_short.add(existing[0:11])
                used_short.add(existing[32:43])
            else:
                dot_name = make_83_name(".")
                dotdot_name = make_83_name("..")
                used_short.add(dot_name)
                used_short.add(dotdot_name)
                entries += self._dir_entry(dot_name, ATTR_DIR, directory.start_cluster, 0)
                entries += self._dir_entry(dotdot_name, ATTR_DIR, directory.start_cluster, 0)

        # Add child entries sorted for determinism
        for key in sorted(directory.children.keys()):
            child = directory.children[key]
            short = make_83_name(child.name, used=used_short)
            if needs_lfn(child.name):
                entries += make_lfn_entries(child.name, short)
            if isinstance(child, FatDir):
                entries += self._dir_entry(short, ATTR_DIR, child.start_cluster, 0)
            else:
                entries += self._dir_entry(short, 0x20, child.start_cluster, child.size)
        return bytes(entries)

    def _finalize_directories(self) -> None:
        # Write directory contents for all directories (including root).
        # Traverse depth-first.
        stack = [self.root]
        all_dirs: List[FatDir] = []
        while stack:
            d = stack.pop()
            all_dirs.append(d)
            for key in sorted(d.children.keys()):
                child = d.children[key]
                if isinstance(child, FatDir):
                    stack.append(child)
        for d in all_dirs:
            data = self._dir_entries_bytes(d)
            self._write_cluster_chain(d.start_cluster, data)

    def build_partition_image(self) -> bytes:
        self._finalize_directories()

        # Boot sector
        bpb = bytearray(SECTOR_SIZE)
        bpb[0:3] = bytes([0xEB, 0x58, 0x90])  # JMP short + NOP
        bpb[3:11] = b"MSWIN4.1"               # OEM name
        bpb[11:13] = le16(self.bytes_per_sector)
        bpb[13] = self.sectors_per_cluster
        bpb[14:16] = le16(self.reserved_sectors)
        bpb[16] = self.num_fats
        bpb[17:19] = le16(0)   # root entry count (FAT32)
        bpb[19:21] = le16(0)   # total sectors 16
        bpb[21] = 0xF8         # media
        bpb[22:24] = le16(0)   # FAT size 16
        bpb[24:26] = le16(63)  # sectors per track
        bpb[26:28] = le16(255) # heads
        bpb[28:32] = le32(self.hidden_sectors)
        bpb[32:36] = le32(self.total_sectors)

        # FAT32 EBPB
        bpb[36:40] = le32(self.sectors_per_fat)
        bpb[40:42] = le16(0)  # ext flags
        bpb[42:44] = le16(0)  # FS version
        bpb[44:48] = le32(self.root.start_cluster)
        bpb[48:50] = le16(1)  # FSInfo sector
        bpb[50:52] = le16(6)  # backup boot sector
        # 52..64 reserved
        bpb[64] = 0x80        # drive number
        bpb[65] = 0            # reserved
        bpb[66] = 0x29        # boot signature
        bpb[67:71] = le32(0x4D594F53)  # volume serial ("MYOS")
        bpb[71:82] = b"MYOS BOOT  "    # volume label (11 bytes)
        bpb[82:90] = b"FAT32   "
        bpb[510:512] = bytes([0x55, 0xAA])

        # FSInfo sector
        fsinfo = bytearray(SECTOR_SIZE)
        fsinfo[0:4] = b"RRaA"
        fsinfo[484:488] = b"rrAa"
        # free cluster count / next free - leave as unknown for simplicity
        fsinfo[488:492] = le32(0xFFFFFFFF)
        fsinfo[492:496] = le32(0xFFFFFFFF)
        fsinfo[508:512] = le32(0xAA550000)  # FSI_TrailSig

        # Reserved sectors
        reserved = bytearray(self.reserved_sectors * self.bytes_per_sector)
        reserved[0:SECTOR_SIZE] = bpb
        reserved[SECTOR_SIZE:2 * SECTOR_SIZE] = fsinfo
        # Backup boot sector at sector 6
        if self.reserved_sectors > 6:
            reserved[6 * SECTOR_SIZE:7 * SECTOR_SIZE] = bpb
            if self.reserved_sectors > 7:
                reserved[7 * SECTOR_SIZE:8 * SECTOR_SIZE] = fsinfo

        # FAT
        fat_bytes = bytearray(self.sectors_per_fat * self.bytes_per_sector)
        for i, val in enumerate(self.fat):
            off = i * 4
            if off + 4 <= len(fat_bytes):
                fat_bytes[off:off + 4] = le32(val)

        # Data region
        data_region = bytearray(self.cluster_count * self.cluster_size)
        for cluster_num, chunk in self.cluster_data.items():
            if cluster_num < 2:
                continue
            idx = cluster_num - 2
            off = idx * self.cluster_size
            if off + self.cluster_size <= len(data_region):
                data_region[off:off + self.cluster_size] = chunk[:self.cluster_size]

        image = bytes(reserved) + (bytes(fat_bytes) * self.num_fats) + bytes(data_region)
        # Pad/trim to exact partition size
        expected = self.total_sectors * self.bytes_per_sector
        if len(image) < expected:
            image += b"\x00" * (expected - len(image))
        return image[:expected]

def build_gpt_disk(partition_image: bytes, total_size_bytes: int,
                   part_start_lba: int = 2048) -> bytes:
    """
    Wrap a partition image in a GPT disk image with one EFI System Partition.
    """
    if total_size_bytes % SECTOR_SIZE != 0:
        raise ValueError("total_size_bytes must be a sector multiple")
    total_sectors = total_size_bytes // SECTOR_SIZE

    part_sectors = len(partition_image) // SECTOR_SIZE
    part_end_lba = part_start_lba + part_sectors - 1

    # GPT uses last LBA for backup header, and 32 sectors before that for backup entries
    backup_entries_lba = total_sectors - 1 - 32
    backup_header_lba = total_sectors - 1

    if part_end_lba >= backup_entries_lba:
        raise ValueError("Disk image too small for partition + GPT backup structures")

    # Protective MBR (LBA 0)
    mbr = bytearray(SECTOR_SIZE)
    # One protective partition entry covering whole disk (or as much as fits 32-bit)
    mbr_part = bytearray(16)
    mbr_part[0] = 0x00  # not bootable
    mbr_part[1] = 0xFF  # CHS start (dummy)
    mbr_part[2] = 0xFF
    mbr_part[3] = 0xFF
    mbr_part[4] = 0xEE  # GPT protective
    mbr_part[5] = 0xFF  # CHS end
    mbr_part[6] = 0xFF
    mbr_part[7] = 0xFF
    mbr_part[8:12] = le32(1)  # starting LBA
    mbr_covered = min(total_sectors - 1, 0xFFFFFFFF)
    mbr_part[12:16] = le32(mbr_covered)
    mbr[446:462] = mbr_part
    mbr[510:512] = bytes([0x55, 0xAA])

    # Partition entry (one ESP)
    entry = bytearray(GPT_ENTRY_SIZE)
    entry[0:16] = EFI_SYSTEM_PART_GUID
    entry[16:32] = PART_GUID
    entry[32:40] = le64(part_start_lba)
    entry[40:48] = le64(part_end_lba)
    entry[48:56] = le64(0)  # attributes
    # Partition name "EFI System Partition" as UTF-16LE (max 72 bytes)
    name = "EFI System".encode("utf-16le")
    entry[56:56 + len(name)] = name

    entries = bytearray(GPT_ENTRIES_COUNT * GPT_ENTRY_SIZE)
    entries[0:GPT_ENTRY_SIZE] = entry

    entries_crc = zlib.crc32(entries) & 0xFFFFFFFF

    def make_header(my_lba: int, alt_lba: int, entries_lba: int) -> bytes:
        hdr = bytearray(92)
        hdr[0:8] = b"EFI PART"
        hdr[8:12] = le32(0x00010000)  # revision 1.0
        hdr[12:16] = le32(92)          # header size
        hdr[16:20] = le32(0)           # crc32 (filled later)
        hdr[20:24] = le32(0)           # reserved
        hdr[24:32] = le64(my_lba)
        hdr[32:40] = le64(alt_lba)
        hdr[40:48] = le64(part_start_lba - 1)  # first usable LBA (after entries)
        # But first usable must be after primary entries; 34 is common
        first_usable = GPT_ENTRIES_LBA + (GPT_ENTRIES_COUNT * GPT_ENTRY_SIZE // SECTOR_SIZE)
        last_usable = backup_entries_lba - 1
        hdr[40:48] = le64(first_usable)
        hdr[48:56] = le64(last_usable)
        hdr[56:72] = DISK_GUID
        hdr[72:80] = le64(entries_lba)
        hdr[80:84] = le32(GPT_ENTRIES_COUNT)
        hdr[84:88] = le32(GPT_ENTRY_SIZE)
        hdr[88:92] = le32(entries_crc)
        # compute header CRC
        hdr[16:20] = le32(0)
        crc = zlib.crc32(hdr) & 0xFFFFFFFF
        hdr[16:20] = le32(crc)
        return bytes(hdr)

    primary_header = make_header(GPT_HEADER_LBA, backup_header_lba, GPT_ENTRIES_LBA)
    backup_header = make_header(backup_header_lba, GPT_HEADER_LBA, backup_entries_lba)

    # Assemble image
    image = bytearray(total_size_bytes)
    image[0:SECTOR_SIZE] = mbr
    image[GPT_HEADER_LBA * SECTOR_SIZE: GPT_HEADER_LBA * SECTOR_SIZE + SECTOR_SIZE] = primary_header.ljust(SECTOR_SIZE, b"\x00")
    image[GPT_ENTRIES_LBA * SECTOR_SIZE: GPT_ENTRIES_LBA * SECTOR_SIZE + len(entries)] = entries

    # Partition data
    part_offset = part_start_lba * SECTOR_SIZE
    image[part_offset:part_offset + len(partition_image)] = partition_image

    # Backup entries and header
    image[backup_entries_lba * SECTOR_SIZE: backup_entries_lba * SECTOR_SIZE + len(entries)] = entries
    image[backup_header_lba * SECTOR_SIZE: backup_header_lba * SECTOR_SIZE + SECTOR_SIZE] = backup_header.ljust(SECTOR_SIZE, b"\x00")

    return bytes(image)


def collect_files(root: str) -> List[Tuple[List[str], bytes]]:
    """
    Walk root and return list of (path_parts, data) for all files.
    Path parts are relative to root.
    """
    result: List[Tuple[List[str], bytes]] = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames.sort()
        filenames.sort()
        rel = os.path.relpath(dirpath, root)
        rel_parts: List[str] = [] if rel == "." else rel.split(os.sep)
        # Ensure directory exists (even if empty)
        for name in filenames:
            full = os.path.join(dirpath, name)
            with open(full, "rb") as f:
                data = f.read()
            result.append((rel_parts + [name], data))
    # Also ensure empty directories are present
    for dirpath, dirnames, _filenames in os.walk(root):
        dirnames.sort()
        rel = os.path.relpath(dirpath, root)
        if rel == ".":
            continue
        rel_parts = rel.split(os.sep)
        # Add a dummy marker by ensuring the directory exists via a side effect later
        # We'll handle this by creating dirs from all file paths and also explicit dirs.
    return result


def collect_dirs(root: str) -> List[List[str]]:
    dirs: List[List[str]] = []
    for dirpath, dirnames, _filenames in os.walk(root):
        dirnames.sort()
        rel = os.path.relpath(dirpath, root)
        if rel == ".":
            continue
        dirs.append(rel.split(os.sep))
    return dirs


def build_image(root: str, output: str, size_mb: int = 64) -> None:
    total_size_bytes = size_mb * 1024 * 1024
    part_start_lba = 2048  # 1 MiB alignment
    total_sectors = total_size_bytes // SECTOR_SIZE
    backup_entries_lba = total_sectors - 1 - 32
    part_sectors = backup_entries_lba - part_start_lba
    if part_sectors <= 0:
        raise ValueError("Image too small")

    # Build FAT32 partition
    fat = Fat32Builder(
        total_sectors=part_sectors,
        sectors_per_cluster=1,
        reserved_sectors=32,
        num_fats=2,
        hidden_sectors=part_start_lba,
    )

    # Create directories
    for d in collect_dirs(root):
        fat.mkdir_p(d)

    # Add files
    files = collect_files(root)
    if not files:
        raise ValueError(f"No files found in staging root '{root}'")
    for path_parts, data in files:
        fat.add_file(path_parts, data)
        print(f"  + {'/'.join(path_parts)} ({len(data)} bytes)")

    partition_image = fat.build_partition_image()
    disk = build_gpt_disk(partition_image, total_size_bytes, part_start_lba=part_start_lba)

    os.makedirs(os.path.dirname(output) or ".", exist_ok=True)
    with open(output, "wb") as f:
        f.write(disk)
    print(f"Image written: {output} ({len(disk)} bytes, {size_mb} MiB)")


def main() -> int:
    parser = argparse.ArgumentParser(description="Build a bootable UEFI GPT+FAT32 disk image for MyOS.")
    parser.add_argument("--root", required=True, help="Staging directory containing ESP files")
    parser.add_argument("--output", required=True, help="Output image path")
    parser.add_argument("--size-mb", type=int, default=64, help="Image size in MiB (default: 64)")
    args = parser.parse_args()

    if not os.path.isdir(args.root):
        print(f"error: staging root not found: {args.root}")
        return 2
    if args.size_mb < 64:
        print("error: --size-mb must be >= 64 for FAT32")
        return 2

    build_image(args.root, args.output, size_mb=args.size_mb)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
