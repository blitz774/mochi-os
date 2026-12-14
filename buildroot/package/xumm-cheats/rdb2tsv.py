#!/usr/bin/env python3
"""libretro-database .rdb (RARCHDB: a msgpack map per game) -> a compact text table for the
launcher's game info: one line per game, "name<TAB>year<TAB>developer<TAB>publisher<TAB>
genre<TAB>players". Python standard library only.

    rdb2tsv.py <system.rdb> <out.tsv>
"""
import sys

KEYS = ("name", "releaseyear", "developer", "publisher", "genre", "users")


class Reader:
    def __init__(self, data, pos):
        self.d, self.p = data, pos

    def take(self, n):
        b = self.d[self.p:self.p + n]
        if len(b) != n:
            raise EOFError
        self.p += n
        return b

    def uint(self, n):
        return int.from_bytes(self.take(n), "big")

    def value(self):
        t = self.take(1)[0]
        if t <= 0x7F:
            return t
        if t >= 0xE0:
            return t - 0x100
        if 0x80 <= t <= 0x8F:
            return self.map(t & 0x0F)
        if 0x90 <= t <= 0x9F:
            return [self.value() for _ in range(t & 0x0F)]
        if 0xA0 <= t <= 0xBF:
            return self.text(t & 0x1F)
        simple = {0xC0: None, 0xC2: False, 0xC3: True}
        if t in simple:
            return simple[t]
        if t in (0xC4, 0xC5, 0xC6):                     # bin 8/16/32 (crc, md5...)
            return self.take(self.uint(1 << (t - 0xC4)))
        if t in (0xCC, 0xCD, 0xCE, 0xCF):               # uint 8..64
            return self.uint(1 << (t - 0xCC))
        if t in (0xD0, 0xD1, 0xD2, 0xD3):               # int 8..64
            n = 1 << (t - 0xD0)
            return int.from_bytes(self.take(n), "big", signed=True)
        if t in (0xD9, 0xDA, 0xDB):                     # str 8/16/32
            return self.text(self.uint(1 << (t - 0xD9)))
        if t in (0xDC, 0xDD):                           # array 16/32
            return [self.value() for _ in range(self.uint(2 if t == 0xDC else 4))]
        if t in (0xDE, 0xDF):                           # map 16/32
            return self.map(self.uint(2 if t == 0xDE else 4))
        raise ValueError("msgpack type 0x%02x" % t)

    def text(self, n):
        return self.take(n).decode("utf-8", "replace")

    def map(self, n):
        out = {}
        for _ in range(n):
            k = self.value()
            out[k] = self.value()
        return out


def clean(v):
    if v is None or isinstance(v, (bytes, list, dict)):
        return ""
    return str(v).replace("\t", " ").replace("\n", " ").replace("\r", " ").strip()


def main(src, dst):
    data = open(src, "rb").read()
    if data[:7] != b"RARCHDB":
        sys.exit("%s: not a RARCHDB file" % src)
    r = Reader(data, 16)                                 # magic (8) + metadata offset (8)
    rows = {}
    while True:
        try:
            v = r.value()
        except EOFError:
            break
        if not isinstance(v, dict):                      # nil: end of the game records
            break
        name = clean(v.get("name"))
        if not name or name in rows:
            continue
        rows[name] = [clean(v.get(k)) for k in KEYS[1:]]
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        for name in sorted(rows):
            if any(rows[name]):                          # only games with something to show
                f.write(name + "\t" + "\t".join(rows[name]) + "\n")
    print("%s: %d games" % (dst, len(rows)))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
