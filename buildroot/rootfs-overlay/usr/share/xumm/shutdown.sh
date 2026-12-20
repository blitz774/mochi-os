#!/bin/sh
# Run by init on power off / restart (inittab "shutdown"), before it kills everything.
# The cards must come off cleanly: Linux marks a FAT/exFAT card "in use" while mounted
# and clears that only on a clean unmount. Before, the emulator, Home, the web server or a
# log still held files on the card, the unmount failed, and every start found the card
# marked and ran a full repair (slow start, device report). So: stop every user process
# first (games were already saved by whoever asked for the power off), then unmount,
# read-only at worst.
stop_all() {                                       # $1: signal. Not init, not this script;
  for d in /proc/[0-9]*; do                        # kernel threads have no exe
    p=${d#/proc/}
    [ "$p" = 1 ] || [ "$p" = $$ ] || [ ! -e "$d/exe" ] && continue
    kill "-$1" "$p" 2>/dev/null
  done
}
sync
stop_all TERM
sleep 1
stop_all KILL
sleep 1
sync
swapoff -a 2>/dev/null
for m in /media/sd3 /media/sd2 /media/sd1; do
  mountpoint -q "$m" || continue
  umount "$m" 2>/dev/null || mount -o remount,ro "$m" 2>/dev/null
done
sync
