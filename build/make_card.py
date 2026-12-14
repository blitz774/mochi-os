"""Assemble the Mochi SD card image (runs in WSL or Windows Python, stdlib only).

    python3 make_card.py --stock-image stock.img --kernel Image \
        --dtb rk3326-magicx-xu-mini-m.dtb --rootfs rootfs.squashfs --out mochi-os.img

Layout: the stock MBR + Rockchip bootloader (first 16 MiB, taken verbatim from a stock
XU Mini M card image you supply - the vendor bootloader is not part of this repository),
P1 = a fresh FAT32 'MAGICX' partition holding our KERNEL, device tree, boot.ini and
extlinux confs (+ games/bios folders), P2 = the read-only squashfs system. The stock
vendor U-Boot runs boot.ini -> sysboot /extlinux/rk3562-magicx-linux.dtb.conf -> our
kernel. The vendor DTBs and charging pictures it also wants are copied from the stock
image's own boot partition.
"""
import argparse
import hashlib
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.normpath(os.path.join(HERE, "..", "tools")))
from fat32 import Fat32Image  # noqa: E402
from fat32_check import check_volume  # noqa: E402
from fat32_writer import Fat32Writer, FatDir, FatFile  # noqa: E402

SECTOR = 512
P1_LBA, P1_SECTORS = 32768, 4194304
DTB_NAME = "rk3326-magicx-xu-mini-m.dtb"

# kernel_addr_r must be 2 MiB aligned for mainline arm64 Images (stock used 0x02008000)
BOOT_INI = """odroidgoa-uboot-config

setenv stdout serial
setenv stderr serial
setenv fdt_addr_r "0x01f00000"
setenv loadaddr "0x00200000"
setenv scriptaddr "0x00500000"
setenv kernel_addr_r "0x02200000"

sysboot mmc 1:1 any ${scriptaddr} /extlinux/rk3562-magicx-linux.dtb.conf
"""


def mochi_cover(x, y, cx, cy, size):
    """The Mochi mark at pixel (x, y), 4x4 supersampled - same drawing as mochi_logo() in
    xumm-launcher.c: a rice-cake blob (superellipse halves: round top, flatter bottom)
    with two eyes, a smile and pink cheeks. Returns coverage (blob, face, blush)."""
    import math
    s = size / 44.0
    hw, hh = size * 0.46, size * 0.34
    base = cy + hh; mid = base - hh; fy = mid + 1.5 * s
    eyes = ((cx - 6.5 * s, fy - 1.2 * s), (cx + 6.5 * s, fy - 1.2 * s)); er = 2.1 * s
    cheeks = ((cx - 11.5 * s, fy + 3.2 * s), (cx + 11.5 * s, fy + 3.2 * s)); cr = 2.6 * s
    sc, sr, sw = (cx, fy + 0.6 * s), 3.2 * s, 1.7 * s / 2
    blob = face = blush = 0
    for sy in range(4):
        for sx in range(4):
            px, py = x + (sx + 0.5) / 4, y + (sy + 0.5) / 4
            v = (py - mid) / hh
            if not -1 < v < 1:
                continue
            n = 2.0 if v < 0 else 3.2
            if abs(px - cx) > (1 - abs(v) ** n) ** (1 / n) * hw:
                continue
            blob += 1
            if any((px - ex) ** 2 + (py - ey) ** 2 <= er * er for ex, ey in eyes):
                face += 1; continue
            dx, dy = px - sc[0], py - sc[1]
            ang = math.atan2(dy, dx)
            if 0.55 - 0.05 <= ang <= 0.55 + 8 * 0.255 + 0.05 and abs(math.hypot(dx, dy) - sr) <= sw:
                face += 1; continue
            if any((px - ex) ** 2 + (py - ey) ** 2 <= cr * cr for ex, ey in cheeks):
                blush += 1
    return blob / 16.0, face / 16.0, blush / 16.0


def make_logo():
    """Boot logo: the Mochi mark (rice-cake blob with a little face) on charcoal, drawn in
    landscape 640x480 and mapped onto the 480x640 portrait panel the same way the
    diagnostic init did (verified upright on device). 24-bit BMP, rows bottom-up."""
    pw, ph = 480, 640
    bg, ring, onring = (0x23, 0x23, 0x22), (0x5D, 0xCA, 0xA5), (0x05, 0x37, 0x2D)
    px = [[bg] * pw for _ in range(ph)]
    cx, cy, size = 320.0, 236.0, 170.0
    mix = lambda a, b, t: tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))
    for y in range(int(cy - size * 0.36) - 2, int(cy + size * 0.36) + 2):
        for x in range(int(cx - size * 0.48) - 2, int(cx + size * 0.48) + 2):
            blob, face, blush = mochi_cover(x, y, cx, cy, size)
            if blob <= 0:
                continue
            c = mix(bg, ring, blob)
            if blush > 0:
                c = mix(c, (0xFF, 0x8F, 0xAB), blush * 215 / 255.0)
            if face > 0:
                c = mix(c, onring, face)
            px[x][pw - 1 - y] = c          # logical (x,y) -> physical
    # soft shadow under the mark
    for y in range(int(cy + size * 0.34) + 6, int(cy + size * 0.34) + 12):
        for x in range(int(cx - 52), int(cx + 52)):
            d = abs(x - cx) / 52.0
            px[x][pw - 1 - y] = mix(px[x][pw - 1 - y], (0, 0, 0), 0.35 * (1 - d * d))
    return _bmp(px)


def _bmp(px):
    """rows of (r, g, b) in panel (portrait 480x640) order -> 24-bit BMP, rows bottom-up"""
    ph, pw = len(px), len(px[0])
    row_bytes = (pw * 3 + 3) & ~3
    data = bytearray()
    for r in range(ph - 1, -1, -1):
        line = bytearray()
        for (red, green, blue) in px[r]:
            line += bytes((blue, green, red))
        data += line + bytes(row_bytes - len(line))
    header = b"BM" + (54 + len(data)).to_bytes(4, "little") + bytes(4) + (54).to_bytes(4, "little")
    info = (40).to_bytes(4, "little") + pw.to_bytes(4, "little") + ph.to_bytes(4, "little") + \
        (1).to_bytes(2, "little") + (24).to_bytes(2, "little") + bytes(4) + \
        len(data).to_bytes(4, "little") + (2835).to_bytes(4, "little") * 2 + bytes(8)
    return header + info + bytes(data)


def make_battery(level):
    """Charging screen the stock U-Boot shows (battery_0..5.bmp, battery_fail.bmp): Mochi's own
    drawing, a rounded battery with 0-5 bars (level None = a red cross: charging failed), on
    charcoal, landscape 640x480 mapped onto the portrait panel like make_logo()."""
    pw, ph = 480, 640
    bg, fg, ring, red = (0x23, 0x23, 0x22), (0xE8, 0xE8, 0xE4), (0x5D, 0xCA, 0xA5), (0xE5, 0x48, 0x4D)
    px = [[bg] * pw for _ in range(ph)]

    def put(x, y, c):
        if 0 <= x < 640 and 0 <= y < 480:
            px[x][pw - 1 - y] = c

    def box(x0, y0, x1, y1, c, r=0):
        for y in range(y0, y1):
            for x in range(x0, x1):
                dx = max(x0 + r - x - 0.5, 0, x - (x1 - r) + 0.5)
                dy = max(y0 + r - y - 0.5, 0, y - (y1 - r) + 0.5)
                if r and dx * dx + dy * dy > r * r:
                    continue
                put(x, y, c)
    bx0, by0, bx1, by1 = 210, 180, 410, 300          # body
    box(bx0, by0, bx1, by1, fg, 18)
    box(bx0 + 8, by0 + 8, bx1 - 8, by1 - 8, bg, 11)
    box(bx1, 220, bx1 + 14, 260, fg, 5)             # terminal
    if level is None:
        for t in range(-4, 5):                       # cross
            for i in range(40, 81):
                put(310 - 60 + i + t, 240 - 60 + i, red); put(310 + 60 - i + t, 240 - 60 + i, red)
    else:
        for i in range(level):
            x0 = bx0 + 18 + i * 35
            box(x0, by0 + 18, x0 + 29, by1 - 18, red if level == 1 else ring, 6)
    return _bmp(px)


def extlinux(rot, full_os):
    # full OS: kernel mounts P2 (squashfs) as / and runs busybox init; SD1 is mmcblk1
    boot = ("root=/dev/mmcblk1p2 rootfstype=squashfs ro rootwait quiet" if full_os
            else "rdinit=/init")
    return ("LABEL XUMM\n"
            "  LINUX /KERNEL\n"
            "  FDT /%s\n"
            "  APPEND console=ttyS2,1500000 loglevel=3 vt.global_cursor_default=0 logo.nologo button-adc-deadzone=48 "
            "xumm.rot=%d %s\n" % (DTB_NAME, rot, boot))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--kernel", required=True)
    ap.add_argument("--dtb", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--stock-image", required=True,
                    help="a stock XU Mini M card image (MagicX stock OS or plumOS 1.0), for the bootloader")
    ap.add_argument("--rot", type=int, default=90)
    ap.add_argument("--rootfs", help="full OS: squashfs system image written as P2")
    ap.add_argument("--extra", action="append", default=[], metavar="SRC:DIR/NAME",
                    help="also put a file on P1 (one folder level), e.g. perf:tools/perf")
    a = ap.parse_args()
    mt = int(time.time())
    full_os = bool(a.rootfs)

    with open(a.stock_image, "rb") as f:
        head = bytearray(f.read(P1_LBA * SECTOR))
        template = f.read(SECTOR)
    if head[510:512] != b"\x55\xaa":
        sys.exit("stock image has no MBR")
    for i in (1, 2, 3):                       # keep only P1
        head[446 + 16 * i: 462 + 16 * i] = bytes(16)
    p2_lba = P1_LBA + P1_SECTORS
    p2_sectors = 0
    if full_os:                               # P2 = raw squashfs system (type 0x83)
        p2_sectors = (os.path.getsize(a.rootfs) + (1 << 20) - 1) // (1 << 20) * 2048
        head[462:478] = bytes([0, 0, 0, 0, 0x83, 0, 0, 0]) + p2_lba.to_bytes(4, "little") + \
            p2_sectors.to_bytes(4, "little")

    root = FatDir(mt)
    root.add("KERNEL", FatFile(a.kernel, mt))
    root.add(DTB_NAME, FatFile(a.dtb, mt))
    root.add("boot.ini", FatFile(BOOT_INI.encode(), mt))
    # The stock MagicX U-Boot loads ${dtb_uboot} (default rk3562-magicx-linux.dtb) from P1
    # for its own display/logo setup before running boot.ini; if it is missing it writes
    # "dtb load fail" to error.log and stops. Ship the stock DTBs under their stock names
    # for U-Boot only; extlinux FDT still points the kernel at our mainline DTB.
    # Both come from the stock image's own boot partition (P1 starts at the same LBA there).
    stock = Fat32Image(a.stock_image, P1_LBA * SECTOR)
    files = {e["name"]: e for e in stock.list_dir() if not e["is_dir"]}
    for name in ("rk3562-magicx-linux.dtb", "rk3562-uboot.dtb"):
        if name not in files:
            sys.exit("stock image: %s not found on its boot partition" % name)
        root.add(name, FatFile(stock.read_chain(files[name]["cluster"], files[name]["size"]), mt))
    # stock U-Boot draws logo.bmp (and battery_*.bmp when charging) from P1: without
    # them the screen stays dark until the kernel takes over. All of them are Mochi's own
    stock.close()
    for i in range(6):
        root.add("battery_%d.bmp" % i, FatFile(make_battery(i), mt))
    root.add("battery_fail.bmp", FatFile(make_battery(None), mt))
    root.add("logo.bmp", FatFile(make_logo(), mt))          # our own boot logo
    ext = root.mkdir("extlinux", mt)
    conf = extlinux(a.rot, full_os).encode()
    for name in ("extlinux.conf", "rk3562-magicx-linux.dtb.conf", "rk3562-uboot.dtb.conf"):
        ext.add(name, FatFile(conf, mt))
    dirs = {}
    for spec in a.extra:                       # optional extras (e.g. the profiler, tools/perf)
        src, dest = spec.rsplit(":", 1)
        d, _, name = dest.rpartition("/")
        tgt = root
        if d:
            tgt = dirs.get(d) or root.mkdir(d, mt)
            dirs[d] = tgt
        tgt.add(name, FatFile(src, mt))
    if full_os:
        root.mkdir("games", mt)
        root.mkdir("bios", mt)
        root.add("README.txt", FatFile(
            b"Mochi. Copy your games into the \"games\" folder (subfolders are fine).\r\n"
            b"PS1 BIOS files go in \"bios\". Saves and settings live in \"mochi\".\r\n"
            b"\r\n"
            b"Wi-Fi without typing (needs a USB Wi-Fi adapter): make a file \"wifi.txt\" here with\r\n"
            b"    name: your network name\r\n"
            b"    password: your Wi-Fi password\r\n"
            b"Mochi adds the network at start-up and then removes the password from the file.\r\n"
            b"With Wi-Fi on, Settings > Add games lets a phone or computer send games over Wi-Fi.\r\n", mt))
    else:
        root.add("README.txt", FatFile(
            b"xumm phase-1 test card. If the picture is rotated wrongly, edit xumm.rot= in\r\n"
            b"extlinux\\*.conf (0, 90, 180 or 270) and boot again.\r\n", mt))

    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    with open(a.out, "w+b") as out:
        out.truncate((p2_lba + p2_sectors) * SECTOR)
        out.write(head)
        if full_os:
            out.seek(p2_lba * SECTOR)
            with open(a.rootfs, "rb") as rf:
                for chunk in iter(lambda: rf.read(8 << 20), b""):
                    out.write(chunk)
    Fat32Writer(P1_SECTORS, template_boot_sector=template).write(root, a.out, offset=P1_LBA * SECTOR)
    fsck = check_volume(a.out, P1_LBA * SECTOR)

    sha = hashlib.sha256()
    with open(a.out, "rb") as fh:
        for chunk in iter(lambda: fh.read(16 << 20), b""):
            sha.update(chunk)
    with open(a.out + ".sha256", "w", newline="\n") as fh:
        fh.write("%s  %s\n" % (sha.hexdigest(), os.path.basename(a.out)))
    print("card image: %s (%.2f GB), P1 fsck clean (%d files), sha256 %s" % (
        a.out, os.path.getsize(a.out) / 1e9, fsck["files"], sha.hexdigest()[:16]))


if __name__ == "__main__":
    main()
