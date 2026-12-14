#!/bin/bash
# Render launcher screenshots on the PC (WSL): builds xumm-launcher.c with -DPREVIEW
# against the host SDL from build/build-preview-sdl.sh, creates a sample library and
# runs key scripts through every screen. PNGs land in $OUT (default out/shots).
#   bash preview.sh [outdir]
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
OUT=${1:-$ROOT/out/shots}
P=$HOME/xumm/hostsdl
LIB=$HOME/xumm/preview
DB=$HOME/xumm/src/libretro-database/cht
mkdir -p "$OUT" "$P/fonts"
[ -f "$P/lib/libSDL2.so" ] || bash "$HERE/../build/build-preview-sdl.sh"

# Inter for the preview, same files the xumm-fonts package installs
if [ ! -f "$P/fonts/Inter-Bold.ttf" ]; then
  Z=$HOME/xumm/src/Inter-4.1.zip
  [ -f "$Z" ] || curl -sLo "$Z" https://github.com/rsms/inter/releases/download/v4.1/Inter-4.1.zip
  python3 - "$Z" "$P/fonts" <<'EOF'
import sys, zipfile, os
z = zipfile.ZipFile(sys.argv[1])
for w in ("Regular", "Medium", "SemiBold", "Bold"):
    n = "extras/ttf/Inter-%s.ttf" % w
    open(os.path.join(sys.argv[2], os.path.basename(n)), "wb").write(z.read(n))
EOF
fi

# sample library: a few systems, two "played" games with screenshot art, recents
rm -rf "$LIB" && mkdir -p "$LIB/games/gba" "$LIB/games/snes" "$LIB/games/nes" "$LIB/games/gb" \
  "$LIB/games/md" "$LIB/xumm/states" "$LIB/empty"
for f in "gba/Pokemon - Emerald Version (USA, Europe).gba" "gba/Metroid Fusion (USA).gba" \
  "gba/Mario Kart - Super Circuit (USA).gba" "gba/Golden Sun (USA, Europe).gba" \
  "snes/Super Mario World (USA).sfc" "snes/Legend of Zelda, The - A Link to the Past (USA).sfc" \
  "snes/Chrono Trigger (USA).sfc" "nes/Super Mario Bros. 3 (USA).nes" "nes/Mega Man 2 (USA).nes" \
  "gb/Tetris (World) (Rev A).gb" "md/Sonic The Hedgehog 2 (World).md" \
  "md/Streets of Rage 2 (USA).md"; do : > "$LIB/games/$f"; done
# more systems: N64 by extension, arcade by set name (FBNeo DAT), PC Engine CD by folder
# (needs syscard3.pce -> BIOS message), a multi-disc PS1 game behind an .m3u
mkdir -p "$LIB/games/n64" "$LIB/games/arcade" "$LIB/games/pcecd" "$LIB/games/psx" "$LIB/bios"
# music: a few pretend songs in two albums (preview plays nothing, the screens are what matter)
mkdir -p "$LIB/music/Kids Songs" "$LIB/music/Lullabies"
for f in "Kids Songs/01 Twinkle Twinkle.mp3" "Kids Songs/02 Wheels on the Bus.mp3" "Kids Songs/03 Old MacDonald.ogg" \
         "Lullabies/01 Brahms Lullaby.flac" "Lullabies/02 Rock-a-bye Baby.mp3"; do : > "$LIB/music/$f"; done
dn() { local i; for i in $(seq "$1"); do printf "down "; done; }      # N times "down"
: > "$LIB/games/n64/Super Mario 64 (USA).z64"; : > "$LIB/games/arcade/sf2.zip"
: > "$LIB/games/arcade/neogeo.zip"; : > "$LIB/games/arcade/mslug.zip"
: > "$LIB/games/pcecd/Ys Book I & II (USA).cue"
: > "$LIB/games/psx/Final Fantasy VII (USA) (Disc 1).chd"; : > "$LIB/games/psx/Final Fantasy VII (USA) (Disc 2).chd"
printf 'Final Fantasy VII (USA) (Disc 1).chd\nFinal Fantasy VII (USA) (Disc 2).chd\n' > "$LIB/games/psx/Final Fantasy VII (USA).m3u"
: > "$LIB/games/wonderswan.txt"; : > "$LIB/games/Tetris DX (World).gbc"
# a PSP UMD image is recognised by "PSP GAME" in its ISO volume descriptor, not its folder
python3 - "$LIB/games/Metal Gear Acid (USA).iso" <<'EOF'
import sys
pvd = bytearray(2048); pvd[0] = 1; pvd[1:6] = b"CD001"; pvd[8:16] = b"PSP GAME"
open(sys.argv[1], "wb").write(bytes(0x8000) + pvd)
EOF
# zipped ROM in the top folder: sorted by the file inside
python3 - "$LIB/games/Kirby - Nightmare in Dream Land (USA).zip" <<'EOF'
import sys, zipfile
with zipfile.ZipFile(sys.argv[1], "w") as z: z.writestr("Kirby - Nightmare in Dream Land (USA).gba", b"\0" * 64)
EOF
now=$(date +%s)
printf '%s\t%s\t%s\n' $((now - 90000)) 15120 "$LIB/games/gba/Pokemon - Emerald Version (USA, Europe).gba" \
  $((now - 600)) 1500 "$LIB/games/snes/Super Mario World (USA).sfc" > "$LIB/xumm/playtime.log"
printf '%s\n' "$LIB/games/snes/Super Mario World (USA).sfc" "$LIB/games/gba/Metroid Fusion (USA).gba" \
  > "$LIB/xumm/favorites.txt"
printf '%s\n' "$LIB/games/gba/Pokemon - Emerald Version (USA, Europe).gba" \
  "$LIB/games/snes/Super Mario World (USA).sfc" "$LIB/games/gba/Metroid Fusion (USA).gba" \
  > "$LIB/xumm/recents.txt"
python3 - "$LIB/xumm/states" <<'EOF'
# stand-in "save-state screenshots": 240x160 / 256x224 synthetic game scenes
import sys, zlib, struct, os, math
def png(path, w, h, fn):
    raw = b"".join(b"\0" + bytes(c for x in range(w) for c in fn(x, y)) for y in range(h))
    ck = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + ck(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                           + ck(b"IDAT", zlib.compress(raw, 9)) + ck(b"IEND", b""))
def scene1(x, y):        # grass field, path, trees, sky
    if y < 40: return (120, 190, 250)
    if 70 < x < 110 and y > 40: return (214, 190, 140)
    if (x // 24 + y // 24) % 5 == 0 and y > 60: return (40, 120, 60)
    return (96, 184, 88) if (x + y) % 7 else (86, 170, 80)
def scene2(x, y):        # platformer: sky, hills, blocks, ground
    if y > 190: return (200, 120, 60) if (x // 16 + y // 16) % 2 else (180, 100, 50)
    if 120 < y < 136 and 80 < x < 176 and (x // 16) % 2: return (240, 200, 40)
    if y > 150 - 30 * math.sin(x / 40.0): return (60, 170, 80)
    return (110, 160, 255)
d = sys.argv[1]
png(os.path.join(d, "Pokemon - Emerald Version (USA, Europe).state.auto.png"), 240, 160, scene1)
png(os.path.join(d, "Super Mario World (USA).state.auto.png"), 256, 224, scene2)
# Pokemon: a resume point plus two earlier save sets (Home > X > Saves)
b = os.path.join(d, ".backup"); os.makedirs(b, exist_ok=True)
sv = os.path.join(d, "..", "saves", ".backup"); os.makedirs(sv, exist_ok=True)
n = "Pokemon - Emerald Version (USA, Europe)"
open(os.path.join(d, n + ".state.auto"), "wb").write(b"state0")
open(os.path.join(d, "..", "saves", n + ".srm"), "wb").write(b"srm0")
for k, fn in ((1, scene2), (2, scene1)):
    open(os.path.join(b, "%s.state.auto.%d" % (n, k)), "wb").write(b"state%d" % k)
    png(os.path.join(b, "%s.state.auto.%d.png" % (n, k)), 240, 160, fn)
    open(os.path.join(sv, "%s.srm.%d" % (n, k)), "wb").write(b"srm%d" % k)
t = os.path.join(d, n + ".state.auto"); os.utime(t, (1, __import__("time").time() - 600))
for k, age in ((1, 7200), (2, 3 * 86400)):
    os.utime(os.path.join(b, "%s.state.auto.%d" % (n, k)), (1, __import__("time").time() - age))
# Album: screenshots named the way RetroArch names them, newest first
ss = os.path.join(d, "..", "screenshots"); os.makedirs(ss, exist_ok=True)
for f in os.listdir(ss): os.remove(os.path.join(ss, f))
for k, (g, fn, w, h) in enumerate([("Super Mario World (USA)", scene2, 256, 224),
                                   ("Pokemon - Emerald Version (USA, Europe)", scene1, 240, 160),
                                   ("Metroid Fusion (USA)", scene2, 240, 160)] * 3):
    p = os.path.join(ss, "%s-2612%02d-1%05d.png" % (g, k + 1, k * 7))
    png(p, w, h, fn); os.utime(p, (1, __import__("time").time() - 3600 * k))
EOF

gcc -O1 -Wall -DPREVIEW -DDATA="\"$LIB/xumm\"" -DGAMES1="\"$LIB/games\"" -DGAMES2="\"$LIB/none\"" \
  -DBIOSDIR="\"$LIB/bios\"" -DARCADE_NAMES="\"$HOME/xumm/br-out/target/usr/share/xumm/arcade-names.txt\"" \
  -DFONTDIR="\"$P/fonts\"" -DFONTDIR_FALLBACK="\"$P/fonts\"" -DCHEAT_DB="\"$DB\"" \
  -I"$P/include" -o "$LIB/launcher" "$HERE/xumm-launcher.c" \
  -L"$P/lib" -Wl,-rpath,"$P/lib" -lSDL2 -lSDL2_ttf -lSDL2_image -lm

export SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy XUMM_SHOTS="$OUT"
# each run starts from the same settings and wallpaper (a shot that changes them in the
# launcher must not leak into the next shots)
run() {
  local d=/tmp/xumm-runstate; rm -rf "$d"; mkdir -p "$d"
  for f in settings.txt wallpaper.txt; do [ -f "$LIB/xumm/$f" ] && cp "$LIB/xumm/$f" "$d/$f"; done
  touch /tmp/xumm-hello /tmp/xumm-covers-auto; "$LIB/launcher" "$@" 2>&1 | grep -v '^shot' || true
  for f in settings.txt wallpaper.txt; do
    if [ -f "$d/$f" ]; then cp "$d/$f" "$LIB/xumm/$f"; else rm -f "$LIB/xumm/$f"; fi
  done
}
theme() { printf 'theme=%d\nsound=1\nbrightness=60\nvolume=70\ngrot=1\n' "$1" > "$LIB/xumm/settings.txt"; : > "$LIB/xumm/wallpaper.txt"; }

theme 0
run shot:01-home
run right right shot:02-home-unplayed
run down shot:03-home-buttons
run down a shot:04-all-games
run down a r r shot:05-all-filter
run down a right right right right right down shot:06-all-scroll
run x shot:07-cheats
run x a down down a down shot:08-cheats-on
run right right right right right x shot:09-cheats-none
run unlock a shot:10-settings
run unlock a $(dn 4) shot:11-settings-theme
run down right right right right a shot:12-power
run combo shot:13-unlock-toast
for t in 1 2 3 4 5; do theme $t; run shot:2$t-home-theme$t; done
theme 1; run unlock a down down shot:31-settings-paper
theme 5; run x a down a shot:32-cheats-bubblegum
theme 0
mv "$LIB/games" "$LIB/games.off"; run shot:40-empty; mv "$LIB/games.off" "$LIB/games"
# favourites, new settings, PSP, kids mode, first start
run right shot:50-home-favourite
run down a l shot:51-all-favourites-chip
run down a r r r r r r r r shot:52-all-psp
run unlock a down down down down down down shot:53-settings-scrolled
run unlock a $(dn 19) shot:54-settings-bottom
run unlock a $(dn 20) a shot:54b-more-settings
run unlock a $(dn 20) a $(dn 1) right right shot:54c-screen-look-lcd
run unlock a $(dn 20) a $(dn 13) shot:54d-more-bottom a shot:54e-reset
run unlock a $(dn 20) a $(dn 6) a shot:54f-show-systems right shot:54g-show-systems-hidden
run unlock a $(dn 18) a shot:54h-controls
run unlock a $(dn 16) a shot:54i-pin
run unlock a $(dn 13) right right right shot:54j-settings-bedtime
run unlock a $(dn 14) right right shot:54k-settings-volume-limit
run unlock a $(dn 15) shot:54l-settings-playtime a shot:54m-playtime
run down right right shot:8F-home-music-button a shot:8G-music down down a shot:8H-music-playing
# Date & time: row, page, another zone, the editor (24 h and 12 h)
run unlock a $(dn 20) a $(dn 12) shot:56b-settings-autosleep right shot:56c-settings-autosleep-15
run unlock a $(dn 10) shot:57-settings-time a shot:58-clock
run unlock a $(dn 10) a right right right shot:58b-clock-zone
run unlock a $(dn 10) a down down a right up shot:59-clock-edit
run unlock a $(dn 10) a down right down a right right right shot:59b-clock-edit-12h
run unlock a $(dn 22) shot:59c-settings-about a shot:59d-about
# Update Mochi: no file, then a (fake) newer package on the card: the offer and the progress
run unlock a $(dn 21) shot:59g-settings-update-none
U=$(mktemp -d); echo "version 1.0.2" > "$U/update.txt"
tar --format=ustar -cf "$LIB/mochi-update-1.0.2.tar" -C "$U" update.txt; rm -rf "$U"
run unlock a $(dn 21) shot:59h-settings-update a shot:59i-update a shot:59j-updating
rm -f "$LIB/mochi-update-1.0.2.tar"
# Sticks: live view + dead zone / sensitivity, and the calibration (rolling step)
run unlock a $(dn 19) a shot:59e-sticks
run unlock a $(dn 19) a down down a left left left left left left left left left left shot:59f-sticks-calibrate
theme 0
printf 'theme=0\nsound=1\nkids=1\nlimit=60\n' > "$LIB/xumm/settings.txt"
run shot:55-kids-home
printf 'theme=0\nsound=1\nkids=1\nlimit=20\n' > "$LIB/xumm/settings.txt"
run shot:56-kids-timesup
rm -f "$LIB/xumm/settings.txt"
run shot:60-welcome
run a right right shot:61-welcome-look
run a right a shot:62-welcome-tips
theme 0
# Wi-Fi (simulated wpa_cli) and the keyboard
D4="down down down down down down"   # Wi-Fi row (Add games +1, covers +2)
XUMM_WIFI=off run unlock a $D4 shot:70-settings-wifi
# Add games over Wi-Fi: the page with the address + code (server on a spare port here)
XUMM_WIFI=online XUMM_IP=192.168.1.42 XUMM_WEB_PORT=8089 run unlock a $D4 down shot:65-settings-add a shot:66-add-games
XUMM_WIFI=off run unlock a $D4 down a shot:67-add-games-no-wifi
# screen transition mid-way (Home -> Settings) and the welcome mark
run unlock a snap:68-transition
XUMM_WIFI=none run unlock a $D4 a shot:71-wifi-no-adapter
XUMM_WIFI=online run unlock a $D4 a wait shot:72-wifi-online
XUMM_WIFI=off run unlock a $D4 a wait down a a right a right a shot:73-keyboard
XUMM_WIFI=off run unlock a $D4 a wait down a y a down down down a shot:74-keyboard-symbols
XUMM_WIFI=off run unlock a $D4 a wait down a x a right a start shot:75-keyboard-short
XUMM_WIFI=off run unlock a $D4 a wait down a a a a a a a a a start shot:76-connecting
XUMM_WIFI=off run unlock a $D4 a wait down a a a a a a a a a start wait wait wait wait wait wait shot:77-wrong-password
XUMM_WIFI=off run unlock a $D4 a wait down a right a a a a a a a a start shot:78-connected
# game menu, saves, more systems, BIOS hint, achievements
# Album (Home: All games, Album, Settings, Power)
run down right shot:8A-home-album-button a shot:8B-album
run down right a right down a shot:8C-album-view right shot:8D-album-next x down shot:8E-album-delete
run x shot:90-game-menu
run x down down down down a shot:90b-delete-confirm
run x down down down down a down shot:90c-delete-selected
# Emulator settings, on the N64 game (put first on Home for these shots): the page, a
# changed choice, and what it saved
cp "$LIB/xumm/recents.txt" /tmp/xumm-recents.bak
{ echo "$LIB/games/n64/Super Mario 64 (USA).z64"; cat /tmp/xumm-recents.bak; } > "$LIB/xumm/recents.txt"
run x down down a shot:90d-emulator-settings
run x down down a down down right shot:90e-emulator-settings-changed
run x down down a down down right down down down down shot:90f-emulator-settings-reset b shot:90g-emulator-settings-saved
cat "$LIB/xumm/game-options/Super Mario 64 (USA).txt" 2>/dev/null || echo "(no game options file)"
rm -f "$LIB/xumm/game-options/Super Mario 64 (USA).txt"
mv /tmp/xumm-recents.bak "$LIB/xumm/recents.txt"
run x down a shot:91-saves
run x down a down a shot:92-saves-restored
run down a down down down shot:93-all-more-systems
R11="r r r r r r r r r r r"
run down a $R11 a shot:94-bios-needed
run down a $R11 r shot:95-all-arcade
# search: START in All games, type "met" (keyboard starts on q), START shows the matches
SRCH="down a start down down right right right right right right a up up left left left left left left a right right a"
run $SRCH shot:9A-search-typing
run $SRCH start shot:9B-search-results
run $SRCH start b shot:9C-search-cleared
D7="down down down down down down down down down"   # Achievements row
XUMM_WIFI=online run unlock a $D7 shot:96-settings-achievements
XUMM_WIFI=online run unlock a $D7 a shot:97-achievements
XUMM_WIFI=online run unlock a $D7 a a a right a right a shot:98-ra-username
XUMM_WIFI=online run unlock a $D7 a a a right a start a a a start shot:99-ra-signed-in
rm -f "$LIB/xumm/achievements.txt"
# in-game menu: rendered by the real overlay path (as gwatch does) over a game frame,
# first without a quick save, then with one (its picture shows in the card)
S="$LIB/xumm/states/Super Mario World (USA)"
"$LIB/launcher" --gmenu-shot "$S.state.auto.png" 2>&1 | grep -v '^shot' || true
mv "$OUT/gmenu.png" "$OUT/A0-gmenu-nosave.png"; rm -f "$OUT"/gmenu_*.png
cp "$S.state.auto.png" "$S.state.png"; : > "$S.state"
cp "$S.state.auto.png" "$S.state3.png"; : > "$S.state3"          # slot 4 used too
printf 'cheats = 5\n\ncheat0_desc = "Master Code (Must Be On)"\ncheat0_code = "0"\ncheat0_enable = false\n\ncheat1_desc = "Infinite Lives"\ncheat1_code = "1"\ncheat1_enable = false\n\ncheat2_desc = "Always Have 99 Coins"\ncheat2_code = "2"\ncheat2_enable = false\n\ncheat3_desc = "Moon Jump (Hold A)"\ncheat3_code = "3"\ncheat3_enable = false\n\ncheat4_desc = "Invincible"\ncheat4_code = "4"\ncheat4_enable = false\n' > "$LIB/demo.cht"
XUMM_GCHEATS="$LIB/demo.cht" XUMM_GSPEED=100 XUMM_GSTATE="$S.state" "$LIB/launcher" --gmenu-shot "$S.state.auto.png" 2>&1 | grep -v '^shot' || true
for n in gmenu_opening gmenu gmenu_saved gmenu_slot2 gmenu_bright gmenu_restart gmenu_cheatrow gmenu_cheats hud_volume hud_time hud_battery; do
  mv "$OUT/$n.png" "$OUT/A1-$n.png"; done
# a multi-disc game (.m3u): the Disc row appears (8 rows)
XUMM_GDISC=1 XUMM_GTITLE="Final Fantasy VII" XUMM_GSTATE="$S.state" "$LIB/launcher" --gmenu-shot "$S.state.auto.png" 2>&1 | grep -v '^shot' || true
mv "$OUT/gmenu_bright.png" "$OUT/A2-gmenu-discs.png"; rm -f "$OUT"/gmenu*.png "$OUT"/hud_*.png
# a heavy game that isn't at full speed: the header says so
XUMM_GSPEED=74 XUMM_GSYS=PSP XUMM_GTITLE="Some Heavy 3D Game" "$LIB/launcher" --gmenu-shot "$S.state.auto.png" 2>&1 | grep -v '^shot' || true
mv "$OUT/gmenu.png" "$OUT/A3-gmenu-speed.png"; rm -f "$OUT"/gmenu*.png "$OUT"/hud_*.png
# Game & Watch: its emulator can't save mid-game, so no Save/Load rows
XUMM_GNOSTATE=1 XUMM_GSYS="Game & Watch" XUMM_GTITLE="Fire" "$LIB/launcher" --gmenu-shot "$S.state.auto.png" 2>&1 | grep -v '^shot' || true
mv "$OUT/gmenu.png" "$OUT/A4-gmenu-nostate.png"; rm -f "$OUT"/gmenu*.png "$OUT"/hud_*.png
# hold G: Home over the game, which waits underneath
XUMM_GHOME="$LIB/games/snes/Super Mario World (USA).sfc" XUMM_GTITLE="Super Mario World" XUMM_GSYS=SNES \
  "$LIB/launcher" --gmenu-shot "$S.state.auto.png" 2>&1 | grep -v '^shot' || true
for n in ghome ghome_other ghome_close; do mv "$OUT/$n.png" "$OUT/A6-$n.png"; done
rm -f "$OUT"/gmenu*.png "$OUT"/hud_*.png
rm -f "$S.state" "$S.state.png" "$S.state3" "$S.state3.png"
# covers: real downloads from libretro-thumbnails (skipped with NO_NET=1)
if [ -z "${NO_NET:-}" ]; then

  XUMM_NET=1 XUMM_WIFI=online run unlock a $D4 down down a a shot:80-covers-working waitcov shot:81-covers-done
  run shot:82-home-covers
  run down a shot:83-all-covers
  run unlock a $(dn 20) a $(dn 4) right shot:84-settings-art
  ls "$LIB/xumm/covers" | head -40
fi
ls "$OUT"
