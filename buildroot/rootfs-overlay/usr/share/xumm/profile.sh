#!/bin/sh
# Mochi: where a game's time goes. Started by session.sh beside every game:
#   profile.sh <emulator process> <core> <game name>
# 15 s in, for 10 s: CPU use of each emulator thread, each core's load, GPU busy time
# (Panfrost per-client engine time) and clocks -> mochi/logs/profile.log (one line).
# With a file named "profile" in mochi/ and tools/perf on the card it also records
# 20 s with perf -> mochi/logs/perf-<core>.data (read on a PC with perf report).
emu=$1; core=$2; game=$3
DATA=/media/sd1/mochi; LOGS=$DATA/logs
sleep 15
set -- $(pidof "$emu")
pid=$1
[ -n "$pid" ] || exit 0
G=$(ls -d /sys/bus/platform/devices/*.gpu 2>/dev/null | head -n 1)
[ -n "$G" ] && [ -w "$G/profiling" ] && echo 1 > "$G/profiling" 2>/dev/null
snap() {
  for t in /proc/$pid/task/*; do
    s=$(cat "$t/stat" 2>/dev/null) || continue
    c=$(tr ' ' '_' < "$t/comm" 2>/dev/null)
    r=${s##*) }
    set -- $r
    echo "T ${t##*/} $((${12} + ${13})) $c"
  done
  awk '/^cpu[0-9]/ { print "C", $1, $2 + $3 + $4 + $7 + $8, $2 + $3 + $4 + $5 + $6 + $7 + $8 }' /proc/stat
  cat /proc/$pid/fdinfo/* 2>/dev/null | awk '/^drm-engine-/ { sub(":", "", $1); e[$1] += $2 } END { for (k in e) print "G", k, e[k] }'
  awk '{ print "U", "up", $1 }' /proc/uptime
}
snap > /tmp/prof.a
sleep 10
snap > /tmp/prof.b
[ -d /proc/$pid ] || { rm -f /tmp/prof.a /tmp/prof.b; exit 0; }   # the game ended meanwhile
cf=$(cat /sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq 2>/dev/null)
gf=$(cat /sys/class/devfreq/*gpu*/cur_freq 2>/dev/null | head -n 1)
df=$(cat /sys/class/devfreq/*dmc*/cur_freq 2>/dev/null | head -n 1)
line=$(awk 'FNR == NR { a[$1 " " $2] = $3; t[$1 " " $2] = $4; next }
  $1 == "U" { dt = $3 - a["U up"] }
  { k = $1 " " $2; d[k] = $3 - a[k]; tt[k] = $4 - t[k]; ty[k] = $1; nm[k] = $4 }
  END {
    if (dt <= 0) dt = 10
    for (k in d) {
      if (ty[k] == "T") { p = d[k] / dt; if (p >= 2) th = th sprintf(" %s=%.0f%%", nm[k], p) }
      else if (ty[k] == "C") cs = cs sprintf(" %.0f", tt[k] > 0 ? d[k] * 100 / tt[k] : 0)
      else if (ty[k] == "G") { n = k; sub("G drm-engine-", "", n); g = g sprintf(" %s=%.0f%%", n, d[k] / 1e7 / dt) }
    }
    printf "threads:%s | cores%%:%s | gpu:%s", th, cs, (g == "" ? " n/a" : g)
  }' /tmp/prof.a /tmp/prof.b)
gt=; tr '\0' '\n' < /proc/$pid/environ 2>/dev/null | grep -q '^mesa_glthread=true' && gt=" | glthread"
echo "$(date '+%F %T') $game ($core) | $line | cpu $((${cf:-0} / 1000)) MHz gpu $((${gf:-0} / 1000000)) MHz ram $((${df:-0} / 1000000)) MHz$gt" >> "$LOGS/profile.log"
rm -f /tmp/prof.a /tmp/prof.b
if [ -f "$DATA/profile" ] && [ -x /media/sd1/tools/perf ]; then
  /media/sd1/tools/perf record -F 999 -p "$pid" -o "$LOGS/perf-$core.data" -- sleep 20 > "$LOGS/perf-$core.log" 2>&1
fi
