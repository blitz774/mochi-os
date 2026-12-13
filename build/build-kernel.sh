#!/usr/bin/env bash
# Phase 1: build our mainline kernel + XU Mini M device tree (run inside WSL Ubuntu).
#
#   bash build/build-kernel.sh            # full: fetch, patch, configure, build
#   SKIP_PATCH=1 bash .../build-kernel.sh            # rebuild an already-patched tree
#
# Sources (GPL, see CREDITS.md for attribution):
#   - Linux $KVER from kernel.org
#   - ROCKNIX RK3326 board support: patch sets, device trees, panel-generic-dsi, kernel config
# Outputs in ~/xumm/out: Image, rk3326-magicx-xu-mini-m.dtb, config, patches.log
set -euo pipefail

KVER=7.1.2
ROOT=${XUMM_ROOT:-$HOME/xumm}
SRC=$ROOT/src
BUILD=$ROOT/build
OUT=$ROOT/out
RN=$SRC/rocknix/projects/ROCKNIX
KDIR=$BUILD/linux-$KVER
JOBS=$(nproc)
CROSS=aarch64-linux-gnu-
DTB=rk3326-magicx-xu-mini-m
KPATCHES=$(cd "$(dirname "$0")" && pwd)/kernel-patches   # Mochi's own kernel patches

mkdir -p "$SRC" "$BUILD" "$OUT"

# ---- sources
cd "$SRC"
[ -f linux-$KVER.tar.xz ] || curl -fsSL -o linux-$KVER.tar.xz \
    https://cdn.kernel.org/pub/linux/kernel/v7.x/linux-$KVER.tar.xz
if [ ! -d rocknix ]; then
  git clone -q --depth 1 --filter=blob:none --sparse https://github.com/ROCKNIX/distribution.git rocknix
  git -C rocknix sparse-checkout set projects/ROCKNIX/devices/RK3326 projects/ROCKNIX/packages/linux \
      projects/ROCKNIX/packages/linux-drivers/generic-dsi
fi
echo "rocknix: $(git -C rocknix log -1 --format='%h %cs')"

# ---- unpack + patch
if [ -z "${SKIP_PATCH:-}" ]; then
  rm -rf "$KDIR"
  tar -C "$BUILD" -xf linux-$KVER.tar.xz
  cd "$KDIR"
  : > "$OUT/patches.log"
  # ROCKNIX order: package patch dirs (PKG_PATCH_DIRS for RK3326), then device patches
  for dir in "$RN/packages/linux/patches/mainline" \
             "$RN/packages/linux/patches/7.0" \
             "$RN/packages/linux/patches/mainline-rockchip" \
             "$RN/devices/RK3326/patches/linux"; do
    [ -d "$dir" ] || { echo "skip (absent): $dir" | tee -a "$OUT/patches.log"; continue; }
    for p in $(ls "$dir"/*.patch 2>/dev/null | sort); do
      if patch -p1 --forward --batch -s < "$p" >> "$OUT/patches.log" 2>&1; then
        echo "ok   ${p#$RN/}" >> "$OUT/patches.log"
      else
        echo "FAIL ${p#$RN/}" | tee -a "$OUT/patches.log"
        exit 1
      fi
    done
  done
  # then Mochi's own (stick calibration in the joypad driver, ...)
  for p in "$KPATCHES"/*.patch; do
    [ -f "$p" ] || continue
    patch -p1 --forward --batch -s < "$p" >> "$OUT/patches.log" 2>&1 && echo "ok   mochi/${p##*/}" >> "$OUT/patches.log" \
      && echo "${p##*/}" >> .mochi-patches \
      || { echo "FAIL mochi/${p##*/}" | tee -a "$OUT/patches.log"; exit 1; }
  done
  echo "patches applied: $(grep -c '^ok' "$OUT/patches.log")"

  # panel driver (built in) + device trees
  cp "$RN/packages/linux-drivers/generic-dsi/sources/panel-generic-dsi.c" drivers/gpu/drm/panel/
  echo "obj-y += panel-generic-dsi.o" >> drivers/gpu/drm/panel/Makefile
  cp -r "$RN/devices/RK3326/linux/dts/." arch/arm64/boot/dts/
  grep -q "$DTB.dtb" arch/arm64/boot/dts/rockchip/Makefile || \
    echo "dtb-\$(CONFIG_ARCH_ROCKCHIP) += $DTB.dtb" >> arch/arm64/boot/dts/rockchip/Makefile

  # config: ROCKNIX RK3326 config, no embedded initramfs yet (we supply our own)
  cp "$RN/devices/RK3326/linux/linux.aarch64.conf" .config
  scripts/config --set-str CONFIG_INITRAMFS_SOURCE "" --set-str CONFIG_DEFAULT_HOSTNAME "mochi"
  # we load no modules at boot: build in the GPU (Panfrost) and exFAT (SD2 game cards)
  scripts/config -e CONFIG_DRM_PANFROST -e CONFIG_EXFAT_FS
fi

# USB Wi-Fi dongles, built in (no module loading): Realtek rtl8xxxu / rtw88 / rtlwifi,
# MediaTek mt7601u / mt76x0u / mt76x2u, Ralink rt2800usb, Atheros ath9k_htc. Firmware comes
# from /lib/firmware (linux-firmware in the rootfs) when the dongle is plugged in.
cd "$KDIR"
# (--keep-case: scripts/config upper-cases names otherwise, and MT76x0U etc. are mixed case)
scripts/config --keep-case -e CONFIG_CFG80211 -e CONFIG_MAC80211 -e CONFIG_RFKILL \
  -e CONFIG_RTL8XXXU -e CONFIG_RTL8XXXU_UNTESTED \
  -e CONFIG_RTW88 -e CONFIG_RTW88_CORE -e CONFIG_RTW88_USB -e CONFIG_RTW88_8821CU -e CONFIG_RTW88_8822BU \
  -e CONFIG_RTW88_8822CU -e CONFIG_RTW88_8723DU -e CONFIG_RTW88_8821AU -e CONFIG_RTW88_8812AU \
  -e CONFIG_RTL_CARDS -e CONFIG_RTLWIFI -e CONFIG_RTLWIFI_USB -e CONFIG_RTL8192CU \
  -e CONFIG_MT7601U -e CONFIG_MT76_CORE -e CONFIG_MT76_USB -e CONFIG_MT76x0U -e CONFIG_MT76x2U \
  -e CONFIG_MT76x02_LIB -e CONFIG_MT76x02_USB -e CONFIG_MT76x0_COMMON -e CONFIG_MT76x2_COMMON \
  -e CONFIG_RT2X00 -e CONFIG_RT2800USB -e CONFIG_RT2800USB_RT33XX -e CONFIG_RT2800USB_RT35XX \
  -e CONFIG_RT2800USB_RT53XX -e CONFIG_RT2800USB_RT55XX \
  -e CONFIG_ATH9K_HTC -e CONFIG_CRYPTO_LIB_ARC4 -e CONFIG_CRYPTO_CCM -e CONFIG_CRYPTO_GCM \
  -e CONFIG_CRYPTO_CMAC -e CONFIG_CRYPTO_AES

# compressed swap in RAM (zram, lz4): PSP / N64 games get breathing room on 1 GB
scripts/config -e CONFIG_ZSMALLOC -e CONFIG_ZRAM -e CONFIG_ZRAM_BACKEND_LZ4 -e CONFIG_CRYPTO_LZ4

cd "$KDIR"
# no build machine identity in the image: "Linux version ... (mochi@mochi) ... UTC"
export KBUILD_BUILD_USER=mochi KBUILD_BUILD_HOST=mochi TZ=UTC
make ARCH=arm64 CROSS_COMPILE="ccache $CROSS" olddefconfig >/dev/null
time make ARCH=arm64 CROSS_COMPILE="ccache $CROSS" -j"$JOBS" Image rockchip/$DTB.dtb 2>&1 \
  | grep -E "error|warning: .*panel|^  (LD|OBJCOPY|DTC) " | tail -40

cp arch/arm64/boot/Image "$OUT/Image"
cp arch/arm64/boot/dts/rockchip/$DTB.dtb "$OUT/$DTB.dtb"
cp .config "$OUT/config"
ls -la "$OUT"
