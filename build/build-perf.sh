#!/usr/bin/env bash
# The Linux profiler (perf) for the device, built static from our kernel tree (run in WSL
# after build-kernel.sh). build-os.sh puts it on the card as tools/perf; session.sh uses
# it when mochi/profile exists (see README, "Reporting a slow game"). Recordings are
# read on the PC: perf report -i perf-<core>.data --symfs <unstripped binaries>.
set -euo pipefail
ROOT=${XUMM_ROOT:-$HOME/xumm}
K=$ROOT/build/linux-7.1.2
O=$ROOT/build/perf-arm64
mkdir -p "$O"
make -C "$K/tools/perf" O="$O" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- LDFLAGS=-static \
  NO_LIBELF=1 NO_LIBTRACEEVENT=1 NO_JEVENTS=1 NO_LIBPYTHON=1 NO_LIBPERL=1 NO_SLANG=1 NO_GTK2=1 \
  NO_LIBUNWIND=1 NO_LIBDW_DWARF_UNWIND=1 NO_DWARF=1 NO_LIBBPF=1 NO_LIBCRYPTO=1 NO_LIBNUMA=1 \
  NO_LIBCAP=1 NO_LZMA=1 NO_ZSTD=1 NO_BABELTRACE=1 NO_LIBZ=1 NO_SDT=1 NO_LIBLLVM=1 NO_CAPSTONE=1 \
  NO_AUXTRACE=1 NO_LIBDEBUGINFOD=1 NO_SHELLCHECK=1 -j"$(nproc)" > "$O/build.log" 2>&1 \
  || { tail -25 "$O/build.log"; exit 1; }
aarch64-linux-gnu-strip -o "$O/perf.stripped" "$O/perf"
ls -la "$O/perf.stripped"
