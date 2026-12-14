#!/usr/bin/env bash
# Full Mochi OS card: kernel (no initramfs; Panfrost + exFAT built in) + Buildroot
# squashfs as P2 + FAT boot/games partition. Run in WSL after build-kernel.sh and
# build-rootfs.sh.   Output: out/mochi-os.img (+ .sha256)
#   STOCK_IMAGE=/path/to/stock-xu-mini-m.img bash build/build-os.sh
# STOCK_IMAGE: an image of the XU Mini M's original card (MagicX stock OS or plumOS 1.0):
# its bootloader, vendor DTBs and charging pictures are reused, not shipped here.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/.." && pwd)
STOCK_IMAGE=${STOCK_IMAGE:?set STOCK_IMAGE to a stock XU Mini M card image (see README, Building)}
[ -f "$STOCK_IMAGE" ] || { echo "STOCK_IMAGE not found: $STOCK_IMAGE"; exit 1; }
ROOT=${XUMM_ROOT:-$HOME/xumm}
KDIR=$ROOT/build/linux-7.1.2
DTB=rk3326-magicx-xu-mini-m
ROOTFS=$ROOT/br-out/images/rootfs.squashfs
[ -f "$ROOTFS" ] || { echo "missing $ROOTFS: run build-rootfs.sh"; exit 1; }

cd "$KDIR"
# Mochi's own kernel patches (build/kernel-patches), each applied once to the tree; the
# ones applied are listed in .mochi-patches (later patches change lines of earlier ones,
# so "does it reverse cleanly" can't tell)
STAMP=.mochi-patches
for p in "$REPO"/build/kernel-patches/*.patch; do
  [ -f "$p" ] || continue
  n=${p##*/}
  grep -qx "$n" "$STAMP" 2>/dev/null && continue
  if patch -p1 --forward --dry-run --batch -s -f < "$p" > /dev/null 2>&1; then
    patch -p1 --forward --batch -s < "$p" && echo "$n" >> "$STAMP" && echo "kernel patch applied: $n"
  else
    echo "kernel patch $n: already in the tree" ; echo "$n" >> "$STAMP"
  fi
done
find drivers/input/joystick arch/arm64/boot/dts/rockchip -name '*.rej' -delete 2>/dev/null || true
# zram (compressed swap in RAM, set up by startup.sh) is built in: no modules are loaded
scripts/config --set-str CONFIG_INITRAMFS_SOURCE "" -e CONFIG_DRM_PANFROST -e CONFIG_EXFAT_FS \
  -e CONFIG_ZSMALLOC -e CONFIG_ZRAM -e CONFIG_ZRAM_BACKEND_LZ4 -e CONFIG_CRYPTO_LZ4 \
  --set-str CONFIG_DEFAULT_HOSTNAME "mochi"
# no build machine identity in the image: "Linux version ... (mochi@mochi) ... UTC"
export KBUILD_BUILD_USER=mochi KBUILD_BUILD_HOST=mochi TZ=UTC
make ARCH=arm64 CROSS_COMPILE="ccache aarch64-linux-gnu-" olddefconfig >/dev/null
make ARCH=arm64 CROSS_COMPILE="ccache aarch64-linux-gnu-" -j"$(nproc)" Image rockchip/$DTB.dtb \
  > "$ROOT/out/build-os.log" 2>&1 || { tail -20 "$ROOT/out/build-os.log"; exit 1; }
mkdir -p "$ROOT/out/os"
cp arch/arm64/boot/Image "$ROOT/out/os/Image"
cp arch/arm64/boot/dts/rockchip/$DTB.dtb "$ROOT/out/os/$DTB.dtb"

# the profiler for "where does a slow game's time go" (build/build-perf.sh), if built
EXTRA=
PERF=$ROOT/build/perf-arm64/perf.stripped
if [ -f "$PERF" ]; then
  # without the builder's home folder in it (same-length placeholder, as in
  # buildroot/board/post-build.sh)
  cp "$PERF" "$ROOT/out/os/perf"
  H="${HOME%/}" R=$(printf '%s' "${HOME%/}" | sed 's#[^/]#_#g') \
    perl -pi -e 'BEGIN { $h = quotemeta($ENV{H}); $r = $ENV{R} } s/$h/$r/g' "$ROOT/out/os/perf"
  EXTRA="--extra $ROOT/out/os/perf:tools/perf"
fi
python3 "$HERE/make_card.py" --stock-image "$STOCK_IMAGE" --kernel "$ROOT/out/os/Image" --dtb "$ROOT/out/os/$DTB.dtb" \
  --rootfs "$ROOTFS" --out "$REPO/out/mochi-os.img" $EXTRA

# the update package (Settings > Update Mochi, update.sh): update.txt first, so the launcher
# reads the version from the first tar header without unpacking anything
VER=$(tr -d ' \r\n' < "$REPO/VERSION")
U=$(mktemp -d)
cp "$ROOT/out/os/Image" "$U/KERNEL"; cp "$ROOT/out/os/$DTB.dtb" "$U/$DTB.dtb"; cp "$ROOTFS" "$U/rootfs.squashfs"
{ echo "version $VER"
  for f in KERNEL "$DTB.dtb" rootfs.squashfs; do echo "sha256 $f $(sha256sum "$U/$f" | cut -d' ' -f1)"; done
} > "$U/update.txt"
tar --format=ustar --owner=0 --group=0 --numeric-owner -cf "$REPO/out/mochi-update-$VER.tar" \
  -C "$U" update.txt KERNEL "$DTB.dtb" rootfs.squashfs
rm -rf "$U"
echo "update package: $REPO/out/mochi-update-$VER.tar ($(du -h "$REPO/out/mochi-update-$VER.tar" | cut -f1))"
