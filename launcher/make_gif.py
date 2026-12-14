#!/usr/bin/env python3
"""Turn the preview's recorded frames (XUMM_REC=<dir>: fNNNNN.bmp, 32-bit) into an
animated GIF for the README. Pure standard library: one shared 256-colour palette
(median cut on a 15-bit histogram), only the changed rectangle of each frame is stored,
identical frames are merged into a longer hold.

    python3 make_gif.py out.gif <frames dir> [<frames dir> ...] [--fps 20] [--hold 2.0]
"""
import os
import struct
import sys


def read_bmp(path):
    d = open(path, "rb").read()
    off, = struct.unpack_from("<I", d, 10)
    hsize, w, h, _, bpp, comp = struct.unpack_from("<IiiHHI", d, 14)
    if bpp != 32:
        sys.exit("%s: expected a 32-bit BMP" % path)
    masks = (0xFF0000, 0xFF00, 0xFF)
    if comp == 3:                                   # BI_BITFIELDS: masks right after the header
        masks = struct.unpack_from("<III", d, 54 if hsize >= 52 else 14 + hsize)
    pos = [((m & -m).bit_length() - 1) // 8 for m in masks]   # byte position of each channel
    stride = w * 4
    rows = []
    for y in range(abs(h)):
        sy = abs(h) - 1 - y if h > 0 else y           # bottom-up unless the height is negative
        rows.append(d[off + sy * stride: off + (sy + 1) * stride])
    px = b"".join(rows)
    return w, abs(h), px[pos[0]::4], px[pos[1]::4], px[pos[2]::4]


def median_cut(hist, n):
    """hist: {key15: count} -> list of (r, g, b) palette colours (at most n)."""
    boxes = [list(hist.items())]

    def spread(box):
        best = (-1, 0)
        for ch in range(3):
            vals = [(k >> (10 - 5 * ch)) & 31 for k, _ in box]
            best = max(best, (max(vals) - min(vals), ch))
        return best
    while len(boxes) < n:
        cand = [(spread(b), sum(c for _, c in b), i) for i, b in enumerate(boxes) if len(b) > 1]
        if not cand:
            break
        (rng, ch), weight, i = max(cand, key=lambda c: c[0][0] * c[1] ** 0.5)
        if rng == 0:
            break
        box = sorted(boxes.pop(i), key=lambda kv: (kv[0] >> (10 - 5 * ch)) & 31)
        acc, cut = 0, 1
        for j, (_, c) in enumerate(box):
            acc += c
            if acc >= weight / 2:
                cut = max(1, min(len(box) - 1, j + 1))
                break
        boxes += [box[:cut], box[cut:]]
    pal = []
    for box in boxes:
        t = sum(c for _, c in box) or 1
        r = sum(((k >> 10) & 31) * c for k, c in box) / t
        g = sum(((k >> 5) & 31) * c for k, c in box) / t
        b = sum((k & 31) * c for k, c in box) / t
        pal.append((int(r * 255 / 31 + 0.5), int(g * 255 / 31 + 0.5), int(b * 255 / 31 + 0.5)))
    return pal


def lzw(data, min_size=8):
    clear, eoi = 1 << min_size, (1 << min_size) + 1
    out = bytearray()
    st = {"cur": 0, "nbits": 0, "size": min_size + 1}

    def emit(code):
        st["cur"] |= code << st["nbits"]
        st["nbits"] += st["size"]
        while st["nbits"] >= 8:
            out.append(st["cur"] & 255)
            st["cur"] >>= 8
            st["nbits"] -= 8
    table = {}
    nxt = eoi + 1
    emit(clear)
    prefix = None
    for byte in data:
        if prefix is None:
            prefix = byte
            continue
        key = (prefix << 8) | byte
        code = table.get(key)
        if code is not None:
            prefix = code
            continue
        emit(prefix)
        if nxt < 4096:
            table[key] = nxt
            nxt += 1
            if nxt > (1 << st["size"]) and st["size"] < 12:
                st["size"] += 1
        else:                                       # table full: start over
            emit(clear)
            table.clear()
            nxt = eoi + 1
            st["size"] = min_size + 1
        prefix = byte
    if prefix is not None:
        emit(prefix)
    emit(eoi)
    if st["nbits"]:
        out.append(st["cur"] & 255)
    blocks = bytearray()
    for i in range(0, len(out), 255):
        blk = out[i:i + 255]
        blocks.append(len(blk))
        blocks += blk
    return bytes(blocks) + b"\x00"


def main():
    args = sys.argv[1:]
    fps, hold = 20.0, 2.0
    if "--fps" in args:
        i = args.index("--fps"); fps = float(args[i + 1]); del args[i:i + 2]
    if "--hold" in args:
        i = args.index("--hold"); hold = float(args[i + 1]); del args[i:i + 2]
    if len(args) < 2:
        sys.exit(__doc__)
    out, dirs = args[0], args[1:]
    frames = [os.path.join(d, f) for d in dirs for f in sorted(os.listdir(d)) if f.endswith(".bmp")]
    if not frames:
        sys.exit("no frames")
    # 1. one palette from a sample of the frames and pixels
    hist = {}
    for path in frames[::4]:
        _, _, r, g, b = read_bmp(path)
        for rr, gg, bb in zip(r[::3], g[::3], b[::3]):
            k = ((rr >> 3) << 10) | ((gg >> 3) << 5) | (bb >> 3)
            hist[k] = hist.get(k, 0) + 1
    pal = median_cut(hist, 256)
    pal += [(0, 0, 0)] * (256 - len(pal))
    table = bytearray(32768)                        # nearest palette entry per 15-bit colour
    for k in range(32768):
        r, g, b = ((k >> 10) & 31) * 255 // 31, ((k >> 5) & 31) * 255 // 31, (k & 31) * 255 // 31
        best, bi = 1 << 30, 0
        for i, (pr, pg, pb) in enumerate(pal):
            dd = (pr - r) * (pr - r) * 3 + (pg - g) * (pg - g) * 4 + (pb - b) * (pb - b) * 2
            if dd < best:
                best, bi = dd, i
        table[k] = bi
    # 2. frames: changed rectangle only, identical frames merged into a longer hold
    w, h = read_bmp(frames[0])[:2]
    delay = max(2, int(round(100 / fps)))
    gif = bytearray(b"GIF89a" + struct.pack("<HHBBB", w, h, 0xF7, 0, 0))
    for c in pal:
        gif += bytes(c)
    gif += b"\x21\xFF\x0BNETSCAPE2.0\x03\x01\x00\x00\x00"           # loop forever
    pending = []
    prev = None

    def flush():
        if not pending:
            return
        x, y, fw, fh, data, dl = pending
        gif.extend(b"\x21\xF9\x04" + struct.pack("<BHBB", 0x04, min(dl, 65535), 0, 0))
        gif.extend(b"\x2C" + struct.pack("<HHHHB", x, y, fw, fh, 0) + b"\x08")
        gif.extend(lzw(data))
    for n, path in enumerate(frames):
        _, _, r, g, b = read_bmp(path)
        idx = bytes(table[((rr >> 3) << 10) | ((gg >> 3) << 5) | (bb >> 3)] for rr, gg, bb in zip(r, g, b))
        if prev is None:
            x0, y0, x1, y1 = 0, 0, w, h
        else:
            ys = [y for y in range(h) if idx[y * w:(y + 1) * w] != prev[y * w:(y + 1) * w]]
            if not ys:
                pending[5] += delay
                continue
            y0, y1 = ys[0], ys[-1] + 1
            x0, x1 = w, 0
            for y in ys:
                a, p = idx[y * w:(y + 1) * w], prev[y * w:(y + 1) * w]
                lo = 0
                while lo < w and a[lo] == p[lo]:
                    lo += 1
                hi = w
                while hi > lo and a[hi - 1] == p[hi - 1]:
                    hi -= 1
                x0, x1 = min(x0, lo), max(x1, hi)
        flush()
        sub = b"".join(idx[y * w + x0: y * w + x1] for y in range(y0, y1))
        pending[:] = [x0, y0, x1 - x0, y1 - y0, sub, delay]
        prev = idx
        if n % 50 == 0:
            print("frame %d / %d" % (n, len(frames)), flush=True)
    if pending:
        pending[5] += int(hold * 100)
    flush()
    gif += b"\x3B"
    with open(out, "wb") as f:
        f.write(gif)
    print("%s: %d frames, %.1f MB" % (out, len(frames), len(gif) / 1e6))


if __name__ == "__main__":
    main()
