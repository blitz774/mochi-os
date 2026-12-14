"""fsck-style structural checker for FAT32 volumes (pure stdlib, independent of the writer).

Checks: boot sector signature/FAT32 type, backup boot sector, FSInfo signatures and
free count, FAT copies identical, media byte in FAT[0], every directory's '.'/'..',
LFN sequence numbers + checksums, unique short/long names per directory, each file's
cluster chain length == ceil(size / cluster) with no loops or cross-links, and no
allocated-but-unreferenced (lost) clusters.

Usage: python fat32_check.py IMAGE [OFFSET_BYTES]
"""
import struct
import sys


class FatCheckError(Exception):
    pass


def lfn_checksum(short11):
    s = 0
    for c in short11:
        s = (((s & 1) << 7) + (s >> 1) + c) & 0xFF
    return s


def check_volume(path, offset=0):
    with open(path, "rb") as f:
        def read(pos, n):
            f.seek(offset + pos)
            d = f.read(n)
            if len(d) != n:
                raise FatCheckError("short read at %d" % pos)
            return d

        bs = read(0, 512)
        if bs[510:512] != b"\x55\xaa" or bs[0x52:0x5A] != b"FAT32   ":
            raise FatCheckError("not a FAT32 boot sector")
        bps = struct.unpack_from("<H", bs, 11)[0]
        spc = bs[13]
        reserved = struct.unpack_from("<H", bs, 14)[0]
        nfats = bs[16]
        total = struct.unpack_from("<I", bs, 0x20)[0]
        fatsz = struct.unpack_from("<I", bs, 0x24)[0]
        root = struct.unpack_from("<I", bs, 0x2C)[0]
        fsinfo_sec = struct.unpack_from("<H", bs, 0x30)[0]
        backup_sec = struct.unpack_from("<H", bs, 0x32)[0]
        if bps != 512 or spc == 0 or spc & (spc - 1):
            raise FatCheckError("bad bytes/sector or sectors/cluster")
        if backup_sec and read(backup_sec * bps, 512) != bs:
            raise FatCheckError("backup boot sector differs")
        cs = bps * spc
        data_start = reserved + nfats * fatsz
        nclusters = (total - data_start) // spc
        fats = [read((reserved + i * fatsz) * bps, fatsz * bps) for i in range(nfats)]
        if any(x != fats[0] for x in fats[1:]):
            raise FatCheckError("FAT copies differ")
        fat = struct.unpack("<%dI" % (fatsz * bps // 4), fats[0])
        if (fat[0] & 0xFF) != bs[0x15]:
            raise FatCheckError("FAT[0] media byte mismatch")

        def nxt(c):
            return fat[c] & 0x0FFFFFFF

        owner = {}

        def chain(start, what):
            out = []
            c = start
            while True:
                if not 2 <= c < nclusters + 2:
                    raise FatCheckError("%s: cluster %d out of range" % (what, c))
                if c in owner:
                    raise FatCheckError("%s: cluster %d cross-linked with %s" % (what, c, owner[c]))
                owner[c] = what
                out.append(c)
                v = nxt(c)
                if v >= 0x0FFFFFF8:
                    return out
                if v in (0, 1) or v == 0x0FFFFFF7:
                    raise FatCheckError("%s: bad FAT entry %#x at %d" % (what, v, c))
                c = v

        def read_chain(clusters):
            return b"".join(read((data_start + (c - 2) * spc) * bps, cs) for c in clusters)

        stats = {"dirs": 0, "files": 0, "bytes": 0, "lfn_names": 0}

        def walk(start, path, parent):
            clusters = chain(start, path or "/")
            stats["dirs"] += 1
            raw = read_chain(clusters)
            shorts, longs = set(), set()
            lfn = []
            for i in range(0, len(raw), 32):
                e = raw[i:i + 32]
                if e[0] == 0:
                    break
                if e[0] == 0xE5:
                    lfn = []
                    continue
                attr = e[11]
                if attr == 0x0F:
                    lfn.append(e)
                    continue
                short = e[:11]
                if attr & 0x08:
                    lfn = []
                    continue
                cl = (struct.unpack_from("<H", e, 20)[0] << 16) | struct.unpack_from("<H", e, 26)[0]
                if short in (b".          ", b"..         "):
                    want = start if short[1] == 0x20 else (0 if parent == root else parent)
                    if cl != want:
                        raise FatCheckError("%s: %r points to %d, expected %d" % (path, short, cl, want))
                    continue
                if short in shorts:
                    raise FatCheckError("%s: duplicate short name %r" % (path, short))
                shorts.add(short)
                if lfn:
                    n = len(lfn)
                    if lfn[0][0] != (0x40 | n):
                        raise FatCheckError("%s: bad LFN start sequence" % path)
                    for k, le in enumerate(lfn):
                        if (le[0] & 0x3F) != n - k or le[13] != lfn_checksum(short):
                            raise FatCheckError("%s: LFN sequence/checksum mismatch for %r" % (path, short))
                    units = b"".join(le[1:11] + le[14:26] + le[28:32] for le in reversed(lfn))
                    name = units.decode("utf-16-le").split("\x00")[0]
                    stats["lfn_names"] += 1
                else:
                    base, ext = short[:8].rstrip(), short[8:].rstrip()
                    if e[12] & 0x08:
                        base = base.lower()
                    if e[12] & 0x10:
                        ext = ext.lower()
                    name = (base + (b"." + ext if ext else b"")).decode("ascii", "replace")
                lfn = []
                full = path + "/" + name
                if name.lower() in longs:
                    raise FatCheckError("%s: duplicate name" % full)
                longs.add(name.lower())
                size = struct.unpack_from("<I", e, 28)[0]
                if attr & 0x10:
                    walk(cl, full, start)
                else:
                    stats["files"] += 1
                    stats["bytes"] += size
                    if size == 0:
                        if cl:
                            raise FatCheckError("%s: empty file owns cluster %d" % (full, cl))
                        continue
                    got = len(chain(cl, full))
                    if got != -(-size // cs):
                        raise FatCheckError("%s: chain %d clusters for %d bytes" % (full, got, size))

        walk(root, "", root)

        allocated = sum(1 for c in range(2, nclusters + 2) if nxt(c))
        lost = allocated - len(owner)
        if lost:
            raise FatCheckError("%d lost (allocated but unreferenced) clusters" % lost)
        fsi = read(fsinfo_sec * bps, 512)
        if struct.unpack_from("<I", fsi, 0)[0] != 0x41615252 or struct.unpack_from("<I", fsi, 484)[0] != 0x61417272:
            raise FatCheckError("bad FSInfo signatures")
        free_hint = struct.unpack_from("<I", fsi, 488)[0]
        if free_hint not in (0xFFFFFFFF, nclusters - allocated):
            raise FatCheckError("FSInfo free count %d != actual %d" % (free_hint, nclusters - allocated))
        serial = struct.unpack_from("<I", bs, 0x43)[0]
        stats.update(clusters=nclusters, used=allocated, cluster_size=cs,
                     label=bs[0x47:0x52].decode("ascii", "replace").rstrip(),
                     serial="%04X-%04X" % (serial >> 16, serial & 0xFFFF))
        return stats


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    try:
        print("PASS", check_volume(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 0))
    except FatCheckError as e:
        print("FAIL", e)
        sys.exit(1)
