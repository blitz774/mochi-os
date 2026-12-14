"""Minimal read-only FAT32 reader (pure stdlib) for the plumOS boot partition.
Loads the FAT into memory for fast cluster-chain walking."""
import struct

class Fat32Image:
    def __init__(self, path, offset=0):
        self.f = open(path, "rb")
        self.off = offset
        self.f.seek(offset)
        bpb = self.f.read(512)
        sig = struct.unpack_from("<H", bpb, 0x1FE)[0]
        if sig != 0xAA55:
            raise ValueError("not a FAT volume")
        self.bytes_per_sector = struct.unpack_from("<H", bpb, 0x0B)[0]
        self.sectors_per_cluster = bpb[0x0D]
        reserved = struct.unpack_from("<H", bpb, 0x0E)[0]
        num_fats = bpb[0x10]
        fat_size = struct.unpack_from("<I", bpb, 0x24)[0]
        self.root_cluster = struct.unpack_from("<I", bpb, 0x2C)[0]
        self.first_data_sector = reserved + num_fats * fat_size
        self.cluster_size = self.bytes_per_sector * self.sectors_per_cluster
        self.label = bpb[0x47:0x52].decode("ascii", "replace").rstrip()  # root-dir label overrides
        self.data_offset = self.off + self.first_data_sector * self.bytes_per_sector
        # load whole FAT into memory (few MB)
        self.f.seek(self.off + reserved * self.bytes_per_sector)
        self.fat = struct.unpack(f"<{fat_size * self.bytes_per_sector // 4}I",
                                 self.f.read(fat_size * self.bytes_per_sector))

    def cluster_off(self, cluster):
        return self.data_offset + (cluster - 2) * self.cluster_size

    def next_cluster(self, cluster):
        if cluster < 2 or cluster >= len(self.fat):
            return None
        v = self.fat[cluster] & 0x0FFFFFFF
        return None if v >= 0x0FFFFFF8 else v

    def _chain(self, start):
        c = start
        seen = set()
        while c is not None and c not in seen:
            seen.add(c)
            yield c
            c = self.next_cluster(c)

    def read_chain(self, start, size=None):
        data = []
        total = 0
        for c in self._chain(start):
            self.f.seek(self.cluster_off(c))
            chunk = self.f.read(self.cluster_size)
            data.append(chunk)
            total += len(chunk)
            if size is not None and total >= size:
                break
        out = b"".join(data)
        return out[:size] if size is not None else out

    def extract_chain_to(self, start, size, dest):
        with open(dest, "wb") as out:
            remaining = size
            for c in self._chain(start):
                if remaining <= 0:
                    break
                self.f.seek(self.cluster_off(c))
                n = min(self.cluster_size, remaining)
                out.write(self.f.read(n))
                remaining -= n

    def list_dir(self, cluster=None):
        """Return list of dicts: name, short, cluster, size, attr, is_dir.

        Volume-label entries are skipped (exposed as self.label instead) and the
        NT case flags (0x08 = lowercase base, 0x10 = lowercase ext) are applied to
        short names without an LFN, like Linux vfat and Windows do."""
        if cluster is None:
            cluster = self.root_cluster
        data = self.read_chain(cluster)
        entries = []
        lfn_parts = {}
        off = 0
        while off < len(data):
            e = data[off:off+32]
            if e[0] == 0x00:
                break
            if e[0] == 0xE5:
                off += 32
                continue
            attr = e[11]
            if attr == 0x0F:  # LFN entry
                seq = e[0] & 0x3F
                raw = e[1:11] + e[14:26] + e[28:32]
                try:
                    txt = raw.decode("utf-16-le").split("\uffff")[0].rstrip("\x00")
                except UnicodeDecodeError:
                    txt = ""
                lfn_parts[seq] = txt
                off += 32
                continue
            if attr & 0x08:  # volume label, not a file
                self.label = e[:11].decode("ascii", "replace").rstrip()
                lfn_parts = {}
                off += 32
                continue
            short = e[:8].decode("ascii", "replace").rstrip()
            ext = e[8:11].decode("ascii", "replace").rstrip()
            if e[0] == 0x05:
                short = "\xe5" + short[1:]
            short_name = short + ("." + ext if ext else "")
            if e[12] & 0x08:
                short = short.lower()
            if e[12] & 0x10:
                ext = ext.lower()
            cased = short + ("." + ext if ext else "")
            name = "".join(lfn_parts[i] for i in sorted(lfn_parts)) if lfn_parts else cased
            lfn_parts = {}
            cluster_hi = struct.unpack_from("<H", e, 20)[0]
            cluster_lo = struct.unpack_from("<H", e, 26)[0]
            fcluster = (cluster_hi << 16) | cluster_lo
            size = struct.unpack_from("<I", e, 28)[0]
            entries.append({
                "name": name, "short": short_name, "cluster": fcluster, "size": size,
                "attr": attr, "is_dir": bool(attr & 0x10),
            })
            off += 32
        return entries

    def close(self):
        self.f.close()
