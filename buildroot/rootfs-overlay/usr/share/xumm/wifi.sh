#!/bin/sh
# xumm Wi-Fi service (started by startup.sh): watches for a USB Wi-Fi dongle, runs
# wpa_supplicant on it with the networks saved on the card (xumm/wifi.conf, written by the
# launcher's Wi-Fi screen through wpa_cli save_config) and keeps a DHCP lease. When the
# first lease arrives the clock is set over NTP (TLS downloads need a sane date) and
# stored in the RTC. Unplugging the dongle stops everything; plugging it in starts again.
#   wifi.sh daemon | wifi.sh time
DATA=/media/sd1/mochi
CONF=$DATA/wifi.conf
CTRL=/run/wpa_supplicant
LOG=$DATA/logs/wifi.log

iface() {
  for n in /sys/class/net/wlan* /sys/class/net/wlx*; do
    [ -e "$n" ] && { echo "${n##*/}"; return; }
  done
}

# Share Wi-Fi once without typing: a text file "wifi.txt" at the top of the card with
#   name: My Home Wi-Fi
#   password: the password        (leave it out for an open network)
# is added to the saved networks; afterwards the file is rewritten WITHOUT the password
# (only a note stays, so the secret doesn't sit on the card). "name=" / "ssid:" work too.
TXT=/media/sd1/wifi.txt
field() {   # field <key...>: first matching "key: value" / "key = value" line, trimmed
  for k in "$@"; do
    # [^[:alnum:]]* also skips a UTF-8 byte-order mark (Windows Notepad) on the first line
    v=$(tr -d '\r' < "$TXT" |
        sed -n "s/^[^[:alnum:]]*$k[[:space:]]*[:=][[:space:]]*//Ip" | head -n 1 | sed 's/[[:space:]]*$//')
    [ -n "$v" ] && { printf '%s' "$v"; return; }
  done
}
import_txt() {
  [ -f "$TXT" ] || return 0
  grep -q "^# mochi:" "$TXT" 2>/dev/null && return 0              # already imported
  name=$(field name ssid network wifi)
  pass=$(field password pass psk key)
  [ -n "$name" ] || return 0
  hex=$(printf '%s' "$name" | od -An -tx1 | tr -d ' \n')        # any characters, no escaping
  {
    echo "network={"
    echo "	ssid=$hex"
    if [ -n "$pass" ]; then echo "	psk=\"$pass\""; else echo "	key_mgmt=NONE"; fi
    echo "	priority=5"
    echo "}"
  } >> "$CONF"
  printf '# mochi: added the Wi-Fi network "%s".\r\n# The password was removed from this file. You can delete it.\r\n' "$name" > "$TXT"
  sync
  echo "$(date) wifi.txt: added network \"$name\"" >> "$LOG"
  i=$(iface)
  [ -n "$i" ] && wpa_cli -p "$CTRL" -i "$i" reconfigure >/dev/null 2>&1
}

case "$1" in
time)
  # once per boot is enough; the RTC keeps it afterwards
  [ -f /run/xumm-time-ok ] && exit 0
  if ntpd -q -n -p pool.ntp.org -p time.google.com >/dev/null 2>&1; then
    hwclock -w -u 2>/dev/null
    : > /run/xumm-time-ok
    echo "$(date) clock set over NTP" >> "$LOG"
  fi
  ;;
daemon)
  if [ ! -f "$CONF" ]; then
    printf 'ctrl_interface=%s\nupdate_config=1\n' "$CTRL" > "$CONF"
  fi
  up=
  while true; do
    import_txt
    i=$(iface)
    if [ -n "$i" ] && [ -z "$up" ]; then
      echo "$(date) adapter $i: starting" >> "$LOG"
      # networks saved by older Mochi versions also allowed WPA3 (SAE): many USB dongles fail
      # it on WPA2/WPA3 routers even with the right password -> WPA2 only (WPA3-only stays)
      if grep -q '^[[:space:]]*key_mgmt=WPA-PSK WPA-PSK-SHA256 SAE$' "$CONF" 2>/dev/null; then
        sed -i 's/^\([[:space:]]*\)key_mgmt=WPA-PSK WPA-PSK-SHA256 SAE$/\1key_mgmt=WPA-PSK WPA-PSK-SHA256/' "$CONF"
        echo "$(date) wifi.conf: WPA3 removed from WPA2 networks" >> "$LOG"
      fi
      ip link set "$i" up 2>/dev/null
      wpa_supplicant -B -i "$i" -D nl80211,wext -c "$CONF" -P /run/wpa_supplicant.pid \
        >> "$LOG" 2>&1
      udhcpc -i "$i" -b -S -t 4 -T 3 -A 5 -x hostname:mochi -p /run/udhcpc.pid \
        -s /usr/share/udhcpc/default.script >> "$LOG" 2>&1
      up=$i
    elif [ -z "$i" ] && [ -n "$up" ]; then
      echo "$(date) adapter $up removed: stopping" >> "$LOG"
      [ -f /run/udhcpc.pid ] && kill "$(cat /run/udhcpc.pid)" 2>/dev/null
      [ -f /run/wpa_supplicant.pid ] && kill "$(cat /run/wpa_supplicant.pid)" 2>/dev/null
      rm -f /run/udhcpc.pid /run/wpa_supplicant.pid /run/resolv.conf
      up=
    fi
    sleep 3
  done
  ;;
esac
