#!/usr/bin/env bash
# Build the xumm userspace with Buildroot (run inside WSL Ubuntu).
#   bash build/build-rootfs.sh          # configure (first time) + build
# Output: ~/xumm/br-out/images/rootfs.squashfs, log in ~/xumm/br-build.log
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
EXT=$(cd "$HERE/../buildroot" && pwd)
ROOT=${XUMM_ROOT:-$HOME/xumm}
BR=$ROOT/src/buildroot
BRVER=2026.11

# WSL appends the Windows PATH (spaces) which Buildroot rejects, and Ubuntu 26.04
# ships uutils (Rust) coreutils whose `install` Buildroot refuses: use build-private
# shims ~/xumm/gnubin/<tool> -> /usr/bin/gnu<tool> instead of changing the system.
mkdir -p "$ROOT/gnubin"
for g in /usr/bin/gnu*; do
  t=$(basename "$g"); t=${t#gnu}
  [ -n "$t" ] && ln -sf "$g" "$ROOT/gnubin/$t"
done
export PATH=$ROOT/gnubin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin

[ -d "$BR" ] || git clone -q --depth 1 -b "$BRVER" https://gitlab.com/buildroot.org/buildroot.git "$BR"
cd "$BR"
[ -f "$ROOT/br-out/.config" ] || make -s O="$ROOT/br-out" BR2_EXTERNAL="$EXT" xumm_defconfig
if make O="$ROOT/br-out" BR2_JLEVEL="$(nproc)" > "$ROOT/br-build.log" 2>&1; then
  echo "BUILD OK"; ls -la "$ROOT/br-out/images/"
else
  echo "BUILD FAILED (see $ROOT/br-build.log):"; tail -25 "$ROOT/br-build.log"; exit 1
fi
