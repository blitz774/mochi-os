#!/bin/sh
# Mochi session: Home launcher -> (game | power action) -> back to Home, forever.
# The launcher hands over by writing /tmp/xumm-launch ("core\nrom\nperf\nseconds left\n")
# or /tmp/xumm-action ("poweroff"|"reboot") and exiting, so it never holds the display
# while RetroArch runs. Logs are copied to the card for debugging on a PC.
export HOME=/tmp
# the panel is portrait: RetroArch (Mochi patch) renders landscape and turns its output by
# this much, so the game and the in-game menu are upright like Home (xumm.rot= on cmdline)
MOCHI_ROTATE=$(sed -n 's/.*xumm\.rot=\([0-9]*\).*/\1/p' /proc/cmdline)
export MOCHI_ROTATE=${MOCHI_ROTATE:-90}
DATA=/media/sd1/mochi
LOGS=$DATA/logs

# performance profiles: max = every core at the top clock incl. the 1.416 GHz turbo OPP,
# GPU/memory pinned high; balanced = scale with load; saver = capped at 1.008 GHz
perf() {
  case "$1" in
    max)   gov=performance; dgov=performance;     boost=1; cap= ;;
    saver) gov=schedutil;   dgov=simple_ondemand; boost=0; cap=1008000 ;;
    *)     gov=schedutil;   dgov=simple_ondemand; boost=0; cap= ;;
  esac
  [ -f /sys/devices/system/cpu/cpufreq/boost ] && echo $boost > /sys/devices/system/cpu/cpufreq/boost 2>/dev/null
  for p in /sys/devices/system/cpu/cpufreq/policy*; do
    [ -d "$p" ] || continue
    # newer kernels switch turbo per policy: the 1416 MHz OPP (ROCKNIX "turbo-mode", same
    # 1.35 V as 1296) is only usable with it on; set before scaling_max_freq below
    [ -f "$p/boost" ] && echo $boost > "$p/boost" 2>/dev/null
    echo $gov > "$p/scaling_governor" 2>/dev/null
    if [ -n "$cap" ]; then echo $cap > "$p/scaling_max_freq" 2>/dev/null
    else cat "$p/cpuinfo_max_freq" > "$p/scaling_max_freq" 2>/dev/null; fi
  done
  for d in /sys/class/devfreq/*; do
    [ -d "$d" ] && echo $dgov > "$d/governor" 2>/dev/null
  done
  # Heavy games (max) also get, for as long as they run:
  # - huge pages: the Cortex-A35's small TLBs miss a lot on an emulator's big memory areas
  #   (emulated RAM, recompiled code); 2 MB pages cover them with far fewer entries. Only
  #   where memory is already free (defrag never: no compaction stalls), and khugepaged
  #   leaves sparse areas alone (max_ptes_none 64: no memory bloat on 1 GB)
  # - no deep CPU sleep between frames (PM QoS 0 us): waking a core from a deep idle state
  #   costs time right when the next frame starts (a profile showed an N64 game at 92 %
  #   with its emulator thread only 72-82 % busy). Cores still idle in WFI.
  T=/sys/kernel/mm/transparent_hugepage
  if [ "$1" = max ]; then
    echo always > $T/enabled 2>/dev/null; echo never > $T/defrag 2>/dev/null
    echo 64 > $T/khugepaged/max_ptes_none 2>/dev/null
    if [ -c /dev/cpu_dma_latency ] && [ -z "$qos_held" ]; then
      exec 9> /dev/cpu_dma_latency && printf '\000\000\000\000' >&9 && qos_held=1
    fi
  else
    echo madvise > $T/enabled 2>/dev/null
    [ -n "$qos_held" ] && { exec 9>&-; qos_held=; }
  fi
}

# Save sets: after every play the game's in-game save (.srm) and resume point
# (.state.auto + its .png picture) are copied together into backup 1, older ones move to
# 2 and 3:  saves/.backup/<name>.srm.N  states/.backup/<name>.state.auto.N[.png]
# Home > X > Saves lists them and can bring any back (the launcher does the same rotation).
rot() {   # rot <current> <backup base> [suffix]: shift N -> N+1, then current -> 1
  for n in 2 1; do
    if [ -f "$2.$n$3" ]; then mv -f "$2.$n$3" "$2.$((n + 1))$3"; else rm -f "$2.$((n + 1))$3"; fi
  done
  if [ -f "$1" ]; then cp -f "$1" "$2.1$3"; else rm -f "$2.1$3"; fi
}
backup_set() {
  srm="$DATA/saves/$1.srm"; st="$DATA/states/$1.state.auto"
  bs="$DATA/saves/.backup/$1.srm"; bt="$DATA/states/.backup/$1.state.auto"
  [ -f "$srm" ] || [ -f "$st" ] || return 0
  mkdir -p "$DATA/saves/.backup" "$DATA/states/.backup"
  # unchanged since the last backup (e.g. opened and closed at once): nothing to do
  if { [ ! -f "$srm" ] || cmp -s "$srm" "$bs.1"; } && { [ ! -f "$st" ] || cmp -s "$st" "$bt.1"; }; then
    return 0
  fi
  rot "$srm" "$bs"
  rot "$st" "$bt"
  rot "$st.png" "$bt" .png
}
# second SD card in: keep a copy of every save there too (mochi-backup/), newer files only
mirror_saves() {
  mountpoint -q /media/sd2 || return 0
  for d in saves states; do
    mkdir -p "/media/sd2/mochi-backup/$d" 2>/dev/null || return 0
    for f in "$DATA/$d/$1".*; do
      [ -f "$f" ] || continue
      t="/media/sd2/mochi-backup/$d/${f##*/}"
      [ -f "$t" ] && [ ! "$f" -nt "$t" ] && continue
      cp -f "$f" "$t" 2>/dev/null
    done
  done
}

while true; do
  rm -f /tmp/xumm-launch /tmp/xumm-action
  perf balanced
  if [ -s /tmp/xumm-next ]; then
    # Home over a game picked another game: start it straight away (Home if it can't start)
    next=$(cat /tmp/xumm-next); rm -f /tmp/xumm-next
    /usr/bin/xumm-launcher --launch "$next" > /tmp/launcher.log 2>&1 || /usr/bin/xumm-launcher > /tmp/launcher.log 2>&1
  else
    /usr/bin/xumm-launcher > /tmp/launcher.log 2>&1
  fi
  status=$?
  cp /tmp/launcher.log "$LOGS/launcher.log" 2>/dev/null

  if [ -f /tmp/xumm-action ]; then
    action=$(cat /tmp/xumm-action)
    sync
    # "restart": the launcher only wants a fresh start (e.g. new games were added)
    [ "$action" = restart ] && continue
    umount /media/sd3 2>/dev/null
    umount /media/sd2 2>/dev/null
    umount /media/sd1 2>/dev/null
    if [ "$action" = reboot ]; then reboot; else poweroff; fi
    sleep 10
  elif [ -f /tmp/xumm-launch ]; then
    core=$(sed -n 1p /tmp/xumm-launch)
    rom=$(sed -n 2p /tmp/xumm-launch)
    profile=$(sed -n 3p /tmp/xumm-launch)
    limit=$(sed -n 4p /tmp/xumm-launch)
    name=${rom##*/}; name=${name%.*}
    # a game's Emulator settings (X on a game; mochi/game-options/<system>.txt, then
    # <game>.txt - the game's own wins) for the options the launcher can't hand to RetroArch
    gopt() {
      for f in "$DATA/game-options/$1.txt" "$DATA/game-options/$name.txt"; do
        [ -f "$f" ] && tr -d '\r' < "$f" | sed -n "s/^[[:space:]]*$2[[:space:]]*=[[:space:]]*\"\{0,1\}\([^\"#]*\).*/\1/p"
      done | sed 's/[[:space:]]*$//' | tail -n 1
    }
    # N64 runs on ParaLLEl N64 (Rice); a file named n64-mupen in mochi/ goes back to
    # Mupen64Plus-Next (GLideN64: more accurate, much slower on this GPU)
    [ "$core" = parallel_n64 ] && [ -f "$DATA/n64-mupen" ] && core=mupen64plus_next

    # PSP: PPSSPP wants its fonts/flash0 assets in <system dir>/PPSSPP (copied once)
    if [ "$core" = ppsspp ] && [ ! -f /media/sd1/bios/PPSSPP/ppge_atlas.zim ]; then
      mkdir -p /media/sd1/bios/PPSSPP
      cp -r /usr/share/xumm/ppsspp/PPSSPP/. /media/sd1/bios/PPSSPP/ 2>/dev/null
      sync
    fi

    # MSX: blueMSX needs its machine definitions in <system dir> (copied once)
    if [ "$core" = bluemsx ] && [ ! -d /media/sd1/bios/Machines ]; then
      cp -r /usr/share/xumm/bluemsx/. /media/sd1/bios/ 2>/dev/null
      sync
    fi

    perf "${profile:-balanced}"
    # where the time goes (threads, cores, GPU) -> logs/profile.log; deep profile with perf
    # when mochi/profile exists (profile.sh)
    emu=retroarch
    [ "$core" = ppsspp ] && [ ! -f "$DATA/psp-retroarch" ] && [ -x /usr/bin/ppsspp-sa ] && emu=ppsspp-sa
    [ "$core" = dsperate ] && emu=dsperate
    sh /usr/share/xumm/profile.sh "$emu" "$core" "$name" &
    ( sleep 20; c=/sys/devices/system/cpu/cpufreq/policy0
      echo "$(date '+%F %T') $name cpu $(cat $c/scaling_cur_freq 2>/dev/null) boost $(cat $c/boost 2>/dev/null) gov $(cat $c/scaling_governor 2>/dev/null)" >> "$LOGS/clocks.log" ) &
    # keep the previous game's logs (a failed start would otherwise wipe the useful ones)
    for l in retroarch gwatch; do [ -s "$LOGS/$l.log" ] && mv -f "$LOGS/$l.log" "$LOGS/$l.prev.log"; done
    if [ "$core" = ppsspp ] && [ ! -f "$DATA/psp-retroarch" ] && [ -x /usr/bin/ppsspp-sa ]; then
      # PSP: standalone PPSSPP (ROCKNIX's default; much smoother than the libretro core on
      # this chip, device report). Mochi's patch gives it RetroArch's command port and draws
      # Mochi's overlay, so the in-game menu (G tap), Home over the game (G hold), slots,
      # resume point, notices, speed and time limits work as everywhere else. A file named
      # psp-retroarch in mochi/ goes back to the RetroArch core. Its memory stick (game
      # saves, settings): mochi/ppsspp-sa/ppsspp/PSP/.
      /usr/bin/xumm-launcher --gwatch "${limit:--1}" > "$LOGS/gwatch.log" 2>&1 &
      gw=$!
      P=$DATA/ppsspp-sa
      mkdir -p "$P/ppsspp/PSP/SYSTEM" "$P/ppsspp/PSP/SAVEDATA"
      [ -f "$P/ppsspp/PSP/SYSTEM/ppsspp.ini" ] || cp /usr/share/xumm/ppsspp-sa.ini "$P/ppsspp/PSP/SYSTEM/ppsspp.ini"
      # the picture turned the right way for this panel, the controls left alone (PPSSPP turns
      # the d-pad/stick with the picture otherwise: device report "inverted controls"), no
      # speed counter of its own (Mochi measures speed), and speed: 3 frames of graphics
      # commands in flight (CPU and GPU overlap; 2 held it back like RetroArch's pacing did),
      # lazy texture caching, no GPU readbacks - re-applied every launch so its own menu
      # can't undo them
      sed -i -e 's/^InternalScreenRotation = .*/InternalScreenRotation = 4/' \
             -e 's/^RotateControlsWithScreen = .*/RotateControlsWithScreen = False/' \
             -e 's/^iShowStatusFlags = .*/iShowStatusFlags = 0/' \
             -e 's/^InflightFrames = .*/InflightFrames = 3/' \
             -e 's/^TextureBackoffCache = .*/TextureBackoffCache = True/' \
             -e 's/^SkipGPUReadbackMode = .*/SkipGPUReadbackMode = 1/' "$P/ppsspp/PSP/SYSTEM/ppsspp.ini"
      # Emulator settings: Mochi's value, or this game's own choice (ppsspp-<key>);
      # section:key:Mochi's value, the key added under its section if the card's file lacks it
      for kv in Graphics:FrameSkip:1 Graphics:SkipBufferEffects:False Graphics:SoftwareSkinning:True \
                CPU:IOTimingMethod:0 CPU:CPUCore:1 CPU:CPUSpeed:0; do
        sec=${kv%%:*}; k=${kv#*:}; k=${k%%:*}; v=$(gopt psp "ppsspp-$k")
        case "$v" in ""|*[!A-Za-z0-9]*) v=${kv##*:} ;; esac
        if grep -q "^$k = " "$P/ppsspp/PSP/SYSTEM/ppsspp.ini"; then
          sed -i "s/^$k = .*/$k = $v/" "$P/ppsspp/PSP/SYSTEM/ppsspp.ini"
        else sed -i "/^\[$sec\]/a $k = $v" "$P/ppsspp/PSP/SYSTEM/ppsspp.ini"; fi
      done
      # Settings > Sticks (the launcher writes "<dead zone> <sensitivity>" at every launch)
      if read sdz ssens < /tmp/xumm-sticks 2>/dev/null; then
        sens=$(awk -v s="$ssens" 'BEGIN { printf "%.2f", s * 1.1 }')
        sed -i -e "s/^AnalogDeadzone = .*/AnalogDeadzone = $sdz/" \
               -e "s/^AnalogSensitivity = .*/AnalogSensitivity = $sens/" "$P/ppsspp/PSP/SYSTEM/ppsspp.ini"
      fi
      # buttons: PPSSPP's own SDL defaults expect L/R as pad buttons 7/8, but SDL's
      # controller layer sends the shoulders as 6 (L) and 5 (R), so L and R did nothing
      # (device report). SDL also names this pad's top button (X) "x" and its left one (Y)
      # "y", the other way round from an Xbox pad, which swapped Triangle and Square: here
      # top = Triangle, left = Square, as on a PSP. L2/R2 are a second L/R. Written whole
      # every launch (a missing key would drop that button). Device 10 = the first pad;
      # 4000+ = stick directions.
      cat > "$P/ppsspp/PSP/SYSTEM/controls.ini" <<'EOF'
[ControlMapping]
Up = 10-19
Down = 10-20
Left = 10-21
Right = 10-22
Circle = 10-190
Cross = 10-189
Square = 10-188
Triangle = 10-191
Start = 10-197
Select = 10-196
L = 10-193,10-199
R = 10-192,10-200
An.Up = 10-4003
An.Down = 10-4002
An.Left = 10-4001
An.Right = 10-4000
EOF
      # game saves made with the RetroArch core: copied over once, never overwritten
      for d in "$DATA/saves/PSP/SAVEDATA"/*; do
        [ -d "$d" ] && [ ! -e "$P/ppsspp/PSP/SAVEDATA/${d##*/}" ] && cp -r "$d" "$P/ppsspp/PSP/SAVEDATA/"
      done
      auto="$DATA/states/$name.state.auto"
      start=$(date +%s)
      # G is Mochi's: PPSSPP gets the pad without it (its own menu would be drawn sideways).
      # L2/R2 go in as plain buttons (paddle1/2 = 199/200 in controls.ini): PPSSPP drops the
      # first movement of a trigger, so as triggers their first press did nothing
      (
        export XDG_CONFIG_HOME="$P" MOCHI_CMD_PORT=55355 MOCHI_GAME="$name" \
               MOCHI_STATE_BASE="$DATA/states/$name.state" MOCHI_AUTO_STATE="$auto" \
               MOCHI_AUTO_PNG="$auto.png"
        export SDL_GAMECONTROLLERCONFIG="$(sed -e 's/,guide:b[0-9]*//' -e 's/,lefttrigger:b/,paddle1:b/' \
                                             -e 's/,righttrigger:b/,paddle2:b/' /tmp/xumm-pad-mapping 2>/dev/null)"
        if [ -s "$auto" ]; then exec ppsspp-sa --fullscreen "--state=$auto" "$rom"   # where you left off
        else exec ppsspp-sa --fullscreen "$rom"; fi
      ) > "$LOGS/retroarch.log" 2>&1
      rc=$?
    elif [ "$core" = dsperate ]; then
      # Nintendo DS: DSperate, a standalone emulator (DraStic-class speed on this chip).
      # Mochi's patch gives it RetroArch's command port and draws Mochi's overlay, so the
      # in-game menu (G tap), Home over the game (G hold), slots, notices, speed and time
      # limits work exactly as for RetroArch games. Slot files use RetroArch's names
      # (MOCHI_STATE_BASE). Its output goes to retroarch.log for the checks below.
      /usr/bin/xumm-launcher --gwatch "${limit:--1}" > "$LOGS/gwatch.log" 2>&1 &
      gw=$!
      mkdir -p "$DATA/dsperate" "$DATA/cache/dsperate" "$DATA/screenshots"
      # Mochi's settings for it, refreshed when Mochi changes them (version below); the
      # card's previous file is kept as dsperate.ini.old
      dsv=5
      if [ "$(cat "$DATA/dsperate/.mochi-version" 2>/dev/null)" != "$dsv" ] || [ ! -f "$DATA/dsperate/dsperate.ini" ]; then
        [ -f "$DATA/dsperate/dsperate.ini" ] && mv -f "$DATA/dsperate/dsperate.ini" "$DATA/dsperate/dsperate.ini.old"
        cp /usr/share/xumm/dsperate.ini "$DATA/dsperate/dsperate.ini"
        echo "$dsv" > "$DATA/dsperate/.mochi-version"
      fi
      start=$(date +%s)
      SDL_GAMECONTROLLERCONFIG="$(cat /tmp/xumm-pad-mapping 2>/dev/null)" DS_ROTATE="$MOCHI_ROTATE" \
      MOCHI_CMD_PORT=55355 MOCHI_GAME="$name" MOCHI_STATE_BASE="$DATA/states/$name.state" \
      MOCHI_AUTO_PNG="$DATA/states/$name.state.auto.png" \
        dsperate --config "$DATA/dsperate/dsperate.ini" --fullscreen "$rom" > "$LOGS/retroarch.log" 2>&1
      rc=$?
      # Home's picture of where you left off: <GAMECODE>.auto.png -> <rom>.state.auto.png
      # (the game code is 4 letters at offset 12 of the .nds header)
      code=$(dd if="$rom" bs=1 skip=12 count=4 2>/dev/null)
      case "$code" in *[!A-Z0-9]*|"") code= ;; esac
      [ -n "$code" ] && [ -f "$DATA/states/$code.auto.png" ] && \
        cp -f "$DATA/states/$code.auto.png" "$DATA/states/$name.state.auto.png"
    else
    /usr/bin/xumm-launcher --gwatch "${limit:--1}" > "$LOGS/gwatch.log" 2>&1 &   # G: menu / Home
    gw=$!
    cp /tmp/retroarch.cfg "$LOGS/retroarch.cfg" 2>/dev/null
    start=$(date +%s)
    # Mesa's GL thread: the graphics driver's CPU work moves onto an idle core. N64 (Rice:
    # many small draws) is CPU-bound in the emulator thread (device profile: 72-82 % busy),
    # so it gets it by default; an empty file named no-glthread in mochi/ turns it off, one
    # named glthread turns it on for every RetroArch game. profile.log notes it.
    unset mesa_glthread
    # (per game: Emulator settings > Driver thread)
    case "$core" in parallel_n64|mupen64plus_next)
      [ -f "$DATA/no-glthread" ] || [ "$(gopt n64 mochi-glthread)" = off ] || export mesa_glthread=true ;; esac
    [ -f "$DATA/glthread" ] && export mesa_glthread=true
    retroarch --verbose -c /tmp/retroarch.cfg --appendconfig=/tmp/retroarch-game.cfg -L "/usr/lib/libretro/${core}_libretro.so" "$rom" \
      > "$LOGS/retroarch.log" 2>&1
    rc=$?
    fi
    end=$(date +%s)
    # how each game ended (exit 0 = normal; 128+N = killed by signal N, e.g. 139 = crash)
    echo "$(date '+%F %T') exit $rc after $((end - start)) s: $name" >> "$LOGS/sessions.log"
    kill "$gw" 2>/dev/null
    wait "$gw" 2>/dev/null                 # it writes the speed summary as it stops (< 1 s)
    # a crash: keep its logs (one file per emulator) so the next game can't overwrite them
    if [ "$rc" -ne 0 ]; then
      { echo "== $(date '+%F %T') exit $rc: $name"; cat "$LOGS/retroarch.log"
        echo "== gwatch"; cat "$LOGS/gwatch.log"; } > "$LOGS/crash-$core.log" 2>/dev/null
    fi
    rm -f /tmp/xumm-sleeping /tmp/mochi-overlay /tmp/mochi-hud
    # how fast the game ran (gwatch measured it while playing): one line per session
    if [ -s /tmp/mochi-speed ]; then
      cat /tmp/mochi-speed >> "$LOGS/speed.log"
      # keep the log small: the last 500 sessions
      if [ "$(wc -l < "$LOGS/speed.log")" -gt 600 ]; then
        tail -n 500 "$LOGS/speed.log" > "$LOGS/speed.log.new" && mv -f "$LOGS/speed.log.new" "$LOGS/speed.log"
      fi
    fi
    rm -f /tmp/mochi-speed

    # play time (Home shows it per game; kids mode counts today's total)
    secs=$((end - start))
    # back on Home at once because the game never started: say so instead of nothing
    if [ "$secs" -lt 8 ] && grep -qiE "failed to load content|failed to open libretro core|failed to load game" "$LOGS/retroarch.log" 2>/dev/null; then
      echo "That game didn't start - check the file, or add its BIOS" > /tmp/xumm-toast
    elif [ "$core" = dsperate ] && [ "$secs" -lt 8 ] && [ "$rc" -gt 0 ] && [ "$rc" -lt 128 ]; then
      echo "That game didn't start - check the file" > /tmp/xumm-toast
    # the emulator crashed (illegal instruction, abort, bus error, FPE, segfault): say so
    # gently instead of just dropping back to Home (details: mochi/logs/crash-<core>.log)
    elif [ "$rc" -eq 132 ] || [ "$rc" -eq 134 ] || [ "$rc" -eq 135 ] || [ "$rc" -eq 136 ] || [ "$rc" -eq 139 ]; then
      echo "That game stopped unexpectedly. Your saves are safe" > /tmp/xumm-toast
    fi
    if [ "$secs" -gt 5 ] && [ "$secs" -lt 86400 ]; then
      printf '%s\t%s\t%s\n' "$end" "$secs" "$rom" >> "$DATA/playtime.log"
      printf '%s\t%s\t%s\n' "$end" "$secs" "$rom" >> /tmp/xumm-today
    fi
    backup_set "$name"
    mirror_saves "$name"
    sync
  else
    # launcher crashed or failed to start: keep its log and avoid a tight loop
    echo "launcher exit $status" >> "$LOGS/launcher.log" 2>/dev/null
    dmesg > "$LOGS/dmesg.log" 2>/dev/null
    sync
    sleep 3
  fi
done
