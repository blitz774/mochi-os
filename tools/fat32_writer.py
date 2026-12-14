"""FAT32 filesystem writer (pure stdlib) for the XU MINI M boot (MAGICX) / GAME partitions.

Builds a complete FAT32 volume from an in-memory tree:
* boot sector from a TEMPLATE (e.g. the stock partition's sector 0, so geometry,
  serial 0508-2833 = kernel `boot=UUID`, OEM and boot stub stay exactly what U-Boot
  already boots) or generated from parameters;
* both FAT copies, FSInfo (+ backup boot sector at 6 / backup FSInfo at 7);
* root volume-label entry, '.'/'..' entries, VFAT long names (LFN, UTF-16) with
  Linux-style 'BASIS~N.EXT' short names, or a bare 8.3 name + NT case flags when the
  name fits (e.g. boot.ini -> 'BOOT    INI' + lowercase flags, like Linux/Windows);
* every file and directory allocated contiguously (U-Boot loads KERNEL fastest, and a
  defragmented SYSTEM loop file).

Used by build_image.py; tested by test_fat32_writer.py (read back with fat32.py + an
fsck-style structural check).
"""
import os
import struct
import time

ATTR_LABEL, ATTR_DIR, ATTR_ARCHIVE = 0x08, 0x10, 0x20
EOC = 0x0FFFFFFF
SHORT_OK = set(b"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!#$%&'()-@^_`{}~")


class FatFile:
    __slots__ = ("source", "size", "mtime", "first_cluster")

    def __init__(self, source, mtime=None):
        """source: host path (str) or bytes."""
        self.source = source
        self.size = len(source) if isinstance(source, (bytes, bytearray)) else os.path.getsize(source)
        self.mtime = mtime if mtime is not None else (
            int(os.path.getmtime(source)) if isinstance(source, str) else int(time.time()))
        self.first_cluster = 0


class FatDir:
    __slots__ = ("children", "mtime", "first_cluster")

    def __init__(self, mtime=None):
        self.children = {}          # name (str) -> FatDir | FatFile, insertion order kept
        self.mtime = mtime if mtime is not None else int(time.time())
        self.first_cluster = 0

    def add(self, name, node):
        if "/" in name or "\\" in name or name in (".", "..") or not name:
            raise ValueError("bad FAT name %r" % name)
        if any(k.lower() == name.lower() for k in self.children):
            raise ValueError("duplicate (case-insensitive) FAT name %r" % name)
        self.children[name] = node
        return node

    def mkdir(self, path, mtime=None):
        d = self
        for part in [p for p in path.replace("\\", "/").split("/") if p]:
            hit = next((v for k, v in d.children.items() if k.lower() == part.lower()), None)
            if hit is None:
                hit = d.add(part, FatDir(mtime if mtime is not None else d.mtime))
            if not isinstance(hit, FatDir):
                raise ValueError("%r is a file" % part)
            d = hit
        return d


# ---------------------------------------------------------------- names
def fat_datetime(epoch):
    t = time.gmtime(max(epoch, 315532800))  # FAT epoch is 1980-01-01
    date = ((t.tm_year - 1980) << 9) | (t.tm_mon << 5) | t.tm_mday
    tm = (t.tm_hour << 11) | (t.tm_min << 5) | (t.tm_sec // 2)
    return date, tm


def _plain_83(name):
    """-> (11-byte short name, nt_case_flags) if `name` is representable as a bare
    8.3 entry (each part all-upper or all-lower), else None."""
    if name.count(".") > 1 or name.startswith(".") or name.endswith("."):
        return None
    base, _, ext = name.partition(".")
    if not 1 <= len(base) <= 8 or len(ext) > 3:
        return None
    try:
        b, e = base.encode("ascii"), ext.encode("ascii")
    except UnicodeEncodeError:
        return None
    flags = 0
    for part, bit in ((b, 0x08), (e, 0x10)):
        if part.upper() != part:
            if part.lower() != part:
                return None            # mixed case -> needs an LFN
            flags |= bit
        if any(c not in SHORT_OK for c in part.upper()):
            return None
    return b.upper().ljust(8) + e.upper().ljust(3), flags


def _basis(name):
    """Linux vfat-style basis for a generated short name: (base, ext) uppercase."""
    stem, dot, ext = name.rpartition(".")
    if not dot or not stem:
        stem, ext = name, ""

    def clean(s):
        out = bytearray()
        for ch in s.upper():
            if ch in " .":
                continue
            c = ch.encode("ascii", "replace")[0]
            out.append(c if c in SHORT_OK else ord("_"))
        return bytes(out)
    return clean(stem) or b"_", clean(ext)[:3]


def short_name_for(name, taken):
    """-> (11-byte short name, nt_flags, needs_lfn). `taken`: set of used short names."""
    plain = _plain_83(name)
    if plain and plain[0] not in taken:
        return plain[0], plain[1], False
    base, ext = _basis(name)
    for n in range(1, 1000000):
        tail = b"~%d" % n
        cand = (base[:8 - len(tail)] + tail).ljust(8) + ext.ljust(3)
        if cand not in taken:
            return cand, 0, True
    raise ValueError("cannot generate short name for %r" % name)


def lfn_checksum(short11):
    s = 0
    for c in short11:
        s = (((s & 1) << 7) + (s >> 1) + c) & 0xFF
    return s


def lfn_entries(name, short11):
    units = name.encode("utf-16-le")
    chars = [units[i:i + 2] for i in range(0, len(units), 2)]
    if len(chars) > 255:
        raise ValueError("name too long for VFAT: %r" % name)
    chunks = [chars[i:i + 13] for i in range(0, len(chars), 13)]
    last = chunks[-1]
    if len(last) < 13:
        last.append(b"\x00\x00")
        last.extend([b"\xff\xff"] * (13 - len(last)))
    csum = lfn_checksum(short11)
    out = []
    for seq in range(len(chunks), 0, -1):        # stored last-chunk first
        c = b"".join(chunks[seq - 1])
        order = seq | (0x40 if seq == len(chunks) else 0)
        out.append(bytes([order]) + c[0:10] + bytes([0x0F, 0, csum]) + c[10:22] + b"\x00\x00" + c[22:26])
    return out


def dir_entry(short11, attr, cluster, size, mtime, nt_flags=0):
    date, tm = fat_datetime(mtime)
    return struct.pack("<11sBBBHHHHHHHI", short11, attr, nt_flags, 0, tm, date, date,
                       cluster >> 16, tm, date, cluster & 0xFFFF, size)


# ---------------------------------------------------------------- writer
class Fat32Writer:
    def __init__(self, total_sectors, template_boot_sector=None, sectors_per_cluster=8,
                 reserved=32, num_fats=2, fat_sectors=None, volume_id=None, label="NO NAME",
                 oem=b"MSWIN4.1", media=0xF8, hidden=0):
        self.bps = 512
        if template_boot_sector is not None:
            bs = bytes(template_boot_sector)
            if bs[510:512] != b"\x55\xaa" or bs[0x52:0x5A] != b"FAT32   ":
                raise ValueError("template is not a FAT32 boot sector")
            if struct.unpack_from("<H", bs, 11)[0] != 512:
                raise ValueError("only 512-byte sectors supported")
            sectors_per_cluster = bs[13]
            reserved = struct.unpack_from("<H", bs, 14)[0]
            num_fats = bs[16]
            fat_sectors = struct.unpack_from("<I", bs, 0x24)[0]
            media = bs[0x15]
            tmpl_total = struct.unpack_from("<I", bs, 0x20)[0]
            if tmpl_total != total_sectors:
                raise ValueError("template is for %d sectors, not %d" % (tmpl_total, total_sectors))
            if struct.unpack_from("<I", bs, 0x2C)[0] != 2:
                raise ValueError("template root cluster must be 2")
            self.boot = bytearray(bs)
            self.label = bs[0x47:0x52].decode("ascii").rstrip()
        else:
            self.boot = None
            self.label = label
        self.total = total_sectors
        self.spc = sectors_per_cluster
        self.reserved = reserved
        self.num_fats = num_fats
        self.media = media
        self.cluster_size = self.bps * self.spc
        if fat_sectors is None:
            fat_sectors = 1   # mkfs.fat style: smallest FAT covering all clusters
            while (((total_sectors - reserved - num_fats * fat_sectors) // self.spc) + 2) * 4 \
                    > fat_sectors * self.bps:
                fat_sectors += 1
        self.fat_sectors = fat_sectors
        self.data_start = reserved + num_fats * fat_sectors
        self.clusters = (total_sectors - self.data_start) // self.spc
        if self.clusters < 65525:
            raise ValueError("too few clusters for FAT32 (%d)" % self.clusters)
        if (self.clusters + 2) * 4 > fat_sectors * self.bps:
            raise ValueError("FAT too small for cluster count")
        if self.boot is None:
            self.boot = self._make_boot_sector(volume_id if volume_id is not None else
                                               int(time.time()) & 0xFFFFFFFF, oem, hidden)

    def _make_boot_sector(self, volume_id, oem, hidden):
        bs = bytearray(512)
        bs[0:3] = b"\xEB\x58\x90"
        bs[3:11] = oem.ljust(8)[:8]
        struct.pack_into("<HBHBHHBHHHII", bs, 11, self.bps, self.spc, self.reserved, self.num_fats,
                         0, 0, self.media, 0, 63, 255, hidden, self.total)
        struct.pack_into("<IHHIHH", bs, 0x24, self.fat_sectors, 0, 0, 2, 1, 6)
        bs[0x40] = 0x80
        bs[0x42] = 0x29
        struct.pack_into("<I", bs, 0x43, volume_id)
        bs[0x47:0x52] = self.label.encode("ascii").upper().ljust(11)[:11]
        bs[0x52:0x5A] = b"FAT32   "
        bs[0x5A:0x5C] = b"\xEB\xFE"   # boot code: jmp $ (volume is not BIOS-bootable)
        bs[510:512] = b"\x55\xaa"
        return bs

    # ------------------------------------------------------------ layout
    def _named_entries(self, d):
        taken = set()
        out = []
        for name, node in d.children.items():
            short, flags, needs_lfn = short_name_for(name, taken)
            taken.add(short)
            out.append((name, node, short, flags, lfn_entries(name, short) if needs_lfn else []))
        return out

    def _build_dir_raw(self, d, parent_cluster, is_root):
        entries = []
        if is_root:
            entries.append(dir_entry(self.label.encode("ascii").upper().ljust(11)[:11],
                                     ATTR_LABEL | ATTR_ARCHIVE, 0, 0, d.mtime))
        else:
            entries.append(dir_entry(b".          ", ATTR_DIR, d.first_cluster, 0, d.mtime))
            entries.append(dir_entry(b"..         ", ATTR_DIR,
                                     0 if parent_cluster == 2 else parent_cluster, 0, d.mtime))
        for name, node, short, flags, lfns in self._named_entries(d):
            entries.extend(lfns)
            if isinstance(node, FatDir):
                entries.append(dir_entry(short, ATTR_DIR, node.first_cluster, 0, node.mtime, flags))
            else:
                entries.append(dir_entry(short, ATTR_ARCHIVE, node.first_cluster if node.size else 0,
                                         node.size, node.mtime, flags))
        return b"".join(entries)

    def write(self, root, out_path, offset=0):
        """Write the volume to out_path at byte `offset`. offset 0 = fresh file;
        offset > 0 = into an existing image (other bytes left untouched)."""
        cs = self.cluster_size
        # 1. allocate: directories (BFS, root first at cluster 2), then files
        alloc = {}          # first_cluster -> nclusters
        nxt = 2
        dirs = []
        queue = [(root, True, 2)]
        while queue:
            d, is_root, parent = queue.pop(0)
            nentries = (1 if is_root else 2) + sum(1 + len(l) for _n, _o, _s, _f, l in self._named_entries(d))
            n = max(1, -(-(nentries * 32 + 32) // cs))      # + room for the 0x00 end marker
            d.first_cluster = nxt
            alloc[nxt] = n
            nxt += n
            dirs.append((d, is_root, parent))
            for node in d.children.values():
                if isinstance(node, FatDir):
                    queue.append((node, False, d.first_cluster))
        files = []
        for d, _is_root, _parent in dirs:
            for node in d.children.values():
                if isinstance(node, FatFile) and node.size:
                    n = -(-node.size // cs)
                    node.first_cluster = nxt
                    alloc[nxt] = n
                    nxt += n
                    files.append(node)
        used = nxt - 2
        if used > self.clusters:
            raise ValueError("volume full: need %d clusters, have %d (%.0f MB short)" % (
                used, self.clusters, (used - self.clusters) * cs / 1e6))

        # 2. FAT
        fat = bytearray(self.fat_sectors * self.bps)
        struct.pack_into("<II", fat, 0, 0x0FFFFF00 | self.media, 0x0FFFFFFF)
        for first, n in alloc.items():
            if n > 1:
                struct.pack_into("<%dI" % (n - 1), fat, first * 4, *range(first + 1, first + n))
            struct.pack_into("<I", fat, (first + n - 1) * 4, EOC)

        # 3. FSInfo
        fsinfo = bytearray(512)
        struct.pack_into("<I", fsinfo, 0, 0x41615252)
        struct.pack_into("<III", fsinfo, 484, 0x61417272, self.clusters - used,
                         nxt if nxt < self.clusters + 2 else 0xFFFFFFFF)
        struct.pack_into("<I", fsinfo, 508, 0xAA550000)

        # 4. write
        mode = "r+b" if offset and os.path.exists(out_path) else "w+b"
        with open(out_path, mode) as f:
            end = offset + self.total * self.bps
            f.seek(0, 2)
            if f.tell() < end:
                f.truncate(end)

            def seek_sector(sector):
                f.seek(offset + sector * self.bps)

            seek_sector(0)
            f.write(bytes(self.reserved * self.bps))
            for sector, blob in ((0, self.boot), (1, fsinfo), (6, self.boot), (7, fsinfo)):
                seek_sector(sector)
                f.write(blob)
            for i in range(self.num_fats):
                seek_sector(self.reserved + i * self.fat_sectors)
                f.write(fat)

            def seek_cluster(c):
                f.seek(offset + (self.data_start + (c - 2) * self.spc) * self.bps)

            for d, is_root, parent in dirs:
                raw = self._build_dir_raw(d, parent, is_root)
                seek_cluster(d.first_cluster)
                f.write(raw.ljust(alloc[d.first_cluster] * cs, b"\x00"))
            for node in files:
                seek_cluster(node.first_cluster)
                if isinstance(node.source, (bytes, bytearray)):
                    f.write(node.source)
                else:
                    with open(node.source, "rb") as src:
                        got = 0
                        for chunk in iter(lambda: src.read(8 << 20), b""):
                            f.write(chunk)
                            got += len(chunk)
                    if got != node.size:
                        raise IOError("%s changed size while writing" % node.source)
                pad = (-node.size) % cs
                if pad:
                    f.write(bytes(pad))
        return {"clusters_used": used, "clusters_total": self.clusters,
                "free_bytes": (self.clusters - used) * cs, "fat_sectors": self.fat_sectors}
