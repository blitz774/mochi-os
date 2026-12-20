#!/bin/sh
# Mochi sysinit: kernel filesystems, then the boot card's FAT partition (games, saves,
# settings) at /media/sd1 and a second SD card, if any, at /media/sd2.
mountpoint -q /proc || mount -t proc proc /proc
mountpoint -q /sys || mount -t sysfs sysfs /sys
mountpoint -q /dev || mount -t devtmpfs devtmpfs /dev
# no text on the panel, ever: kernel/console messages go to the serial port only (no
# console=tty0 on the command line); the text console is unhooked from the screen and the
# framebuffer cleared, so boot and the hand-over between Home and a game stay black
for v in /sys/class/vtconsole/vtcon*; do
  grep -q "frame buffer" "$v/name" 2>/dev/null && echo 0 > "$v/bind" 2>/dev/null
done
cat /dev/zero > /dev/fb0 2>/dev/null
mount -t tmpfs -o size=64m tmpfs /tmp
# /run (resolv.conf, wpa_supplicant socket, pid files) lives on the read-only rootfs otherwise
mount -t tmpfs -o size=4m,mode=0755 tmpfs /run
mkdir -p /run/lock
# POSIX shared memory (shm_open): melonDS DS keeps the emulated DS memory there; without
# /dev/shm it logged "Failed to open memory using shm_open" and crashed (device log)
mkdir -p /dev/shm
mountpoint -q /dev/shm || mount -t tmpfs -o mode=1777,size=256m tmpfs /dev/shm
# loopback: the G button and power service talk to RetroArch on 127.0.0.1:55355 (UDP);
# without "lo" up every command fails with "network unreachable"
ifconfig lo 127.0.0.1 netmask 255.0.0.0 up 2>/dev/null || ip link set lo up 2>/dev/null
# / is a read-only squashfs: mount points must live on a writable tmpfs
mount -t tmpfs -o size=1m,mode=0755 tmpfs /media
mkdir -p /media/sd1 /media/sd2

# Card repair: a card that lost power while in use (battery ran out, card pulled) can be
# left half-written, and later lose a save to a damaged folder. FAT32 and exFAT both mark a
# card that wasn't cleanly unmounted (FAT32: bit 0 of the boot sector's state byte, 0x41;
# exFAT: VolumeDirty, bit 1 of VolumeFlags at 106). Only then is it repaired, before
# anything uses it: a normal start costs nothing. Fixes happen quietly (logged in
# mochi/logs/card-check.log); damage that can't be fixed is said on Home.
CHK=/tmp/card-check.log
card_fix() {                                       # $1: a partition, unmounted
  [ -b "$1" ] || return 0
  if [ "$(dd if="$1" bs=1 skip=3 count=5 2>/dev/null)" = EXFAT ]; then
    f=$(dd if="$1" bs=1 skip=106 count=1 2>/dev/null | od -An -tu1 | tr -d ' \n')
    [ $(( ${f:-0} & 2 )) -ne 0 ] || return 0
    command -v fsck.exfat > /dev/null || { echo "$(date '+%F %T') $1: dirty, no fsck.exfat" >> $CHK; return 0; }
    echo "$(date '+%F %T') $1: exFAT not cleanly unmounted: checking" >> $CHK
    fsck.exfat -y "$1" >> $CHK 2>&1; r=$?
    echo "  result $r (0 fine, 1 fixed, 4 errors left, 8 couldn't check)" >> $CHK
    # exfatprogs: 4 = errors left uncorrected, 8 = the check itself failed
    [ "$r" = 4 ] || [ "$r" = 8 ] &&
      echo "The card has damage Mochi couldn't repair: copy the mochi folder to a computer" > /tmp/xumm-toast
  elif [ "$(dd if="$1" bs=1 skip=82 count=5 2>/dev/null)" = FAT32 ]; then
    f=$(dd if="$1" bs=1 skip=65 count=1 2>/dev/null | od -An -tu1 | tr -d ' \n')
    [ $(( ${f:-0} & 1 )) -ne 0 ] || return 0
    command -v fsck.fat > /dev/null || { echo "$(date '+%F %T') $1: dirty, no fsck.fat" >> $CHK; return 0; }
    echo "$(date '+%F %T') $1: FAT32 not cleanly unmounted: checking" >> $CHK
    fsck.fat -a -w "$1" >> $CHK 2>&1; r=$?      # (-a repairs whatever it finds)
    echo "  result $r (0 fine, 1 found and fixed)" >> $CHK
  fi
  return 0
}

# root=/dev/mmcblkNp2 (read-only squashfs) -> the same card's p1 is our FAT partition
root=$(sed -n 's/.*root=\([^ ]*\).*/\1/p' /proc/cmdline)
disk=${root%p2}
# the boot logo again, straight after the display driver took over (it blanks the screen):
# the bootloader's picture stays up until Home lifts it away (no black gap). Read from a
# read-only mount first, so a card check after a power cut happens behind the logo.
if mount -t vfat -o ro "${disk}p1" /media/sd1 2>/dev/null; then
  /usr/bin/xumm-launcher --splash /media/sd1/logo.bmp 2>/dev/null || true
  umount /media/sd1 2>/dev/null
fi
card_fix "${disk}p1"
mount -t vfat -o rw,noatime,utf8,shortname=mixed "${disk}p1" /media/sd1 || true
# the OS was called xumm: move its data folder (saves, settings, covers) once - a plain
# rename on the same card, nothing is copied or deleted
if [ -d /media/sd1/xumm ] && [ ! -e /media/sd1/mochi ]; then mv /media/sd1/xumm /media/sd1/mochi && sync; fi
mkdir -p /media/sd1/games /media/sd1/bios /media/sd1/mochi/logs
[ -s $CHK ] && cat $CHK >> /media/sd1/mochi/logs/card-check.log && : > $CHK

# games area: on a card bigger than the Mochi image, the unused rest of the card becomes
# partition 3 (exFAT "MOCHI GAMES", a second drive on a PC), made once on the first start.
# Its games and music show with the others; Add games uploads go there. Only a freshly
# made partition is ever formatted (marker file). An empty file mochi/no-games-area
# leaves the card as it is.
mkdir -p /media/sd3
GA=/media/sd1/mochi/.games-area-new
GALOG=/media/sd1/mochi/logs/games-area.log
if [ ! -b "${disk}p3" ] && [ ! -e /media/sd1/mochi/no-games-area ] && [ -b "$disk" ]; then
  /usr/bin/xumm-launcher --expand "$disk" >> "$GALOG" 2>&1; r=$?
  if [ "$r" = 0 ] || [ "$r" = 3 ]; then : > "$GA"; sync; fi
  [ "$r" = 3 ] && reboot -f                      # the kernel sees partition 3 after a restart
  i=0
  while [ "$r" = 0 ] && [ ! -b "${disk}p3" ] && [ $i -lt 10 ]; do sleep 1; i=$((i + 1)); done
fi
if [ -b "${disk}p3" ]; then
  if [ -e "$GA" ]; then
    if mkfs.exfat -L "MOCHI GAMES" "${disk}p3" >> "$GALOG" 2>&1; then
      rm -f "$GA"; sync
      echo "Made room for games: the rest of the card is ready" > /tmp/xumm-toast
    fi
  fi
  [ -e "$GA" ] || card_fix "${disk}p3"
  [ -e "$GA" ] || { mount -t exfat -o rw,noatime "${disk}p3" /media/sd3 2>>"$GALOG" &&
    mkdir -p /media/sd3/games /media/sd3/music; }
fi
# stick calibration from Settings > Sticks (per-direction scaling, "p0 n0 p1 n1 ..."):
# the joypad driver starts with the device tree's values on every boot
# which way each stick axis points (Calibrate, "i0 i1 i2 i3"; consoles are wired both ways)
if [ -s /media/sd1/mochi/sticks-invert.txt ]; then
  for t in /sys/devices/platform/*/adc_invert; do
    [ -w "$t" ] && cat /media/sd1/mochi/sticks-invert.txt > "$t" 2>/dev/null
  done
fi
# which axis each stick wire is, and which way (Calibrate, "code invert" x4). Without a
# calibration: the XU Mini M's own wiring, measured on the device (pushing right moved
# wire 0 of the right stick, +754, and wire 2 of the left stick, -728: both sticks sit
# turned 90 degrees against the device tree, which was written for the XU10). Codes:
# ABS_X 0, ABS_Y 1, ABS_RX 3, ABS_RY 4.
for t in /sys/devices/platform/*/adc_axes; do
  [ -w "$t" ] || continue
  if [ -s /media/sd1/mochi/sticks-axes.txt ]; then cat /media/sd1/mochi/sticks-axes.txt > "$t" 2>/dev/null
  else echo "3 0 4 0 0 1 1 1" > "$t" 2>/dev/null; fi
done
if [ -s /media/sd1/mochi/sticks-cal.txt ]; then
  for t in /sys/devices/platform/*/adc_tuning; do
    [ -w "$t" ] && cat /media/sd1/mochi/sticks-cal.txt > "$t" 2>/dev/null
  done
fi

# any other card: first partition, FAT32 or exFAT
for d in /dev/mmcblk0p1 /dev/mmcblk1p1 /dev/mmcblk2p1; do
  [ -b "$d" ] && [ "$d" != "${disk}p1" ] || continue
  card_fix "$d"
  mount -t vfat -o rw,noatime,utf8 "$d" /media/sd2 2>/dev/null ||
    mount -t exfat -o rw,noatime "$d" /media/sd2 2>/dev/null || true
  break
done
if [ -d /media/sd2/xumm-backup ] && [ ! -e /media/sd2/mochi-backup ]; then mv /media/sd2/xumm-backup /media/sd2/mochi-backup; fi

# memory: 1 GB is tight for PSP / N64 -> 384 MB of lz4-compressed swap in RAM (zram)
if [ -e /sys/block/zram0 ] || modprobe zram 2>/dev/null; then
  echo lz4 > /sys/block/zram0/comp_algorithm 2>/dev/null
  echo 384M > /sys/block/zram0/disksize 2>/dev/null &&
    mkswap /dev/zram0 >/dev/null 2>&1 && swapon -p 100 /dev/zram0 2>/dev/null
  echo 100 > /proc/sys/vm/swappiness 2>/dev/null
fi
# SD cards: read ahead more (big ISOs / CHDs load faster), no reordering on flash
for q in /sys/block/mmcblk*/queue; do
  [ -d "$q" ] || continue
  echo 1024 > "$q/read_ahead_kb" 2>/dev/null
  echo none > "$q/scheduler" 2>/dev/null || echo mq-deadline > "$q/scheduler" 2>/dev/null
done

# audio: route the rk817 codec to the speaker (control names differ per kernel; best effort).
# Mainline rk817 has 'Playback Mux'; on this board ROCKNIX maps the speaker to its "HP" value.
amixer -q sset 'Playback Path' 'SPK_HP' 2>/dev/null || amixer -q sset 'Playback Path' 'SPK' 2>/dev/null || true
amixer -q sset 'Playback Mux' 'HP' 2>/dev/null || true
LOGS=/media/sd1/mochi/logs
amixer scontrols > "$LOGS/mixer.txt" 2>&1
# what the clocks can do (for tuning): CPU OPPs incl. turbo, GPU / memory devfreq
{
  echo "cpu: $(cat /sys/devices/system/cpu/cpufreq/policy0/scaling_available_frequencies 2>/dev/null)"
  echo "cpu boost: $(cat /sys/devices/system/cpu/cpufreq/boost 2>/dev/null) policy0: $(cat /sys/devices/system/cpu/cpufreq/policy0/boost 2>/dev/null)"
  echo "cpu turbo: $(cat /sys/devices/system/cpu/cpufreq/policy0/scaling_boost_frequencies 2>/dev/null)"
  echo "cpu governors: $(cat /sys/devices/system/cpu/cpufreq/policy0/scaling_available_governors 2>/dev/null)"
  for d in /sys/class/devfreq/*; do
    [ -d "$d" ] && echo "$(basename "$d"): $(cat "$d/available_frequencies" 2>/dev/null) [$(cat "$d/governor" 2>/dev/null)]"
  done
  ip addr show lo 2>/dev/null | grep inet
  echo "swap:"; cat /proc/swaps 2>/dev/null
  grep -E 'MemTotal|MemAvailable|SwapTotal' /proc/meminfo
  # fan / power rails (does anything here switch the fan?): regulators that are on, sensors,
  # cooling devices, temperatures
  echo "regulators:"
  for r in /sys/class/regulator/regulator.*; do
    [ -d "$r" ] && echo "  $(cat "$r/name" 2>/dev/null) $(cat "$r/state" 2>/dev/null) $(cat "$r/microvolts" 2>/dev/null)"
  done
  echo "hwmon:"; for h in /sys/class/hwmon/hwmon*; do [ -d "$h" ] && echo "  $(cat "$h/name" 2>/dev/null): $(ls "$h" | tr '\n' ' ')"; done
  echo "cooling:"; for c in /sys/class/thermal/cooling_device*; do [ -d "$c" ] && echo "  $(cat "$c/type" 2>/dev/null) $(cat "$c/cur_state" 2>/dev/null)/$(cat "$c/max_state" 2>/dev/null)"; done
  echo "thermal:"; for z in /sys/class/thermal/thermal_zone*; do [ -d "$z" ] && echo "  $(cat "$z/type" 2>/dev/null) $(cat "$z/temp" 2>/dev/null)"; done
} > "$LOGS/perf.txt" 2>&1
# power button (sleep / hold = power off), volume keys, key logging for unknown buttons
/usr/bin/xumm-launcher --powerd > "$LOGS/powerd.log" 2>&1 &
# Wi-Fi: starts by itself whenever a USB dongle is plugged in (saved networks: xumm/wifi.conf)
/usr/share/xumm/wifi.sh daemon > /dev/null 2>&1 &
# flush saves/logs to the card every 5 s: a power cut must never lose progress
( while sleep 5; do sync; done ) &
exit 0
