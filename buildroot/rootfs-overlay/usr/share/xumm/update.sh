#!/bin/sh
# Mochi updater: sh update.sh <mochi-update-X.tar>   (started by the launcher: Settings >
# Update Mochi). Games, saves and settings are never touched.
#
# The card's system area holds two 256 MiB slots; partition 2 is the one the running
# system is in. The new system is written to the other slot and read back, the kernel is
# swapped (the old one kept as KERNEL.old), and only then is partition 2 pointed at the new
# slot. Nothing is switched unless every check passed, and the running system is never
# overwritten: a failed or interrupted update leaves the console as it was.
#
# Progress for the launcher: /tmp/xumm-update-status = "<percent>|<text>" (-1 = failed).
# The package (made by build/build-os.sh): update.txt ("version X" and "sha256 <file> <hash>"
# lines), KERNEL, rk3326-magicx-xu-mini-m.dtb, rootfs.squashfs.
T="$1"
# (MOCHI_TEST_*: a card image file, boot folder and launcher, to test this on a PC)
B=${MOCHI_TEST_BOOT:-/media/sd1}
L=${MOCHI_TEST_LAUNCHER:-/usr/bin/xumm-launcher}
ST=/tmp/xumm-update-status
LOG=$B/mochi/logs/update.log
DTB=rk3326-magicx-xu-mini-m.dtb
W=
say() { echo "$1|$2" > "$ST.tmp" && mv -f "$ST.tmp" "$ST"; echo "$(date '+%F %T') $1 $2" >> "$LOG"; }
fail() { say -1 "$1"; [ -n "$W" ] && rm -rf "$W"; sync; exit 1; }
sum() { sha256sum "$1" 2>/dev/null | cut -d' ' -f1; }

mkdir -p "$B/mochi/logs"
echo "$(date '+%F %T') update from $T" >> "$LOG"
[ -f "$T" ] || fail "The update file is gone"
if [ -n "$MOCHI_TEST_DISK" ]; then disk=$MOCHI_TEST_DISK; else
  root=$(sed -n 's/.*root=\([^ ]*\).*/\1/p' /proc/cmdline)
  disk=${root%p2}
  [ -b "$disk" ] && [ "$root" != "$disk" ] || fail "Couldn't find the Mochi card"
fi

# unpack next to the package (the big games area when it is on it) and check every file
W=$(dirname "$T")/.mochi-update
rm -rf "$W"; mkdir -p "$W" || fail "Couldn't write to the card"
say 5 "Checking the update file"
tar -xf "$T" -C "$W" update.txt KERNEL $DTB rootfs.squashfs 2>> "$LOG" || fail "The update file is damaged"
for f in KERNEL $DTB rootfs.squashfs; do
  want=$(sed -n "s/^sha256 $f //p" "$W/update.txt")
  [ -n "$want" ] && [ "$want" = "$(sum "$W/$f")" ] || fail "The update file is damaged ($f)"
done
ver=$(sed -n 's/^version //p' "$W/update.txt")

# which slot: the one partition 2 is not in
set -- $("$L" --slots "$disk" 2>> "$LOG")
[ $# -eq 5 ] || fail "This card's layout can't be updated: write the full image once"
cur=$1 a=$3 b=$4 limit=$5
if [ "$cur" = "$a" ]; then to=$b; elif [ "$cur" = "$b" ]; then to=$a; else
  fail "This card's layout can't be updated: write the full image once"; fi
size=$(wc -c < "$W/rootfs.squashfs")
secs=$(( (size + 1048575) / 1048576 * 2048 ))
[ "$secs" -le 524288 ] || fail "The new system is too big for this card"
[ $((to + 524288)) -le "$limit" ] || fail "No room for the update on this card: write the full image once"

say 20 "Writing the new system"
dd if="$W/rootfs.squashfs" of="$disk" bs=1M seek=$((to / 2048)) conv=fsync,notrunc 2>> "$LOG" ||
  fail "Writing to the card failed"
say 55 "Checking what was written"
got=$(dd if="$disk" bs=1M skip=$((to / 2048)) count=$((secs / 2048)) 2>/dev/null | head -c "$size" | sha256sum | cut -d' ' -f1)
[ "$got" = "$(sed -n 's/^sha256 rootfs.squashfs //p' "$W/update.txt")" ] || fail "The card didn't keep what was written"

say 75 "Installing"

cp -f "$W/KERNEL" "$B/KERNEL.new" && cp -f "$W/$DTB" "$B/$DTB.new" && sync || fail "Couldn't write to the card"
[ "$(sum "$B/KERNEL.new")" = "$(sum "$W/KERNEL")" ] && [ "$(sum "$B/$DTB.new")" = "$(sum "$W/$DTB")" ] ||
  { rm -f "$B/KERNEL.new" "$B/$DTB.new"; fail "Couldn't write to the card"; }
cp -f "$B/KERNEL" "$B/KERNEL.old"; cp -f "$B/$DTB" "$B/$DTB.old"; sync
mv -f "$B/KERNEL.new" "$B/KERNEL" && mv -f "$B/$DTB.new" "$B/$DTB" && sync || fail "Couldn't write to the card"
say 90 "Switching to the new system"
if ! "$L" --slot-set "$disk" "$to" "$secs" 2>> "$LOG"; then
  mv -f "$B/KERNEL.old" "$B/KERNEL"; mv -f "$B/$DTB.old" "$B/$DTB"; sync   # back as it was
  fail "Switching failed: nothing was changed"
fi
echo "$ver" > "$B/mochi/updated-to"
rm -rf "$W"; sync
say 100 "Updated to $ver"
exit 0
