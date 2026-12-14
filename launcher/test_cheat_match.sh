#!/bin/sh
# Host test for the launcher's cheat-list matcher (runs in WSL/Linux, needs gcc and a
# libretro-database checkout with cht/). Extracts the SDL-free cheat code from
# xumm-launcher.c, then matches sample ROM names against the real database.
#   sh test_cheat_match.sh [path/to/libretro-database]
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
DB=${1:-$HOME/xumm/src/libretro-database}
T=$(mktemp -d)
SRC="$HERE/xumm-launcher.c"
{
  echo '#include <ctype.h>'; echo '#include <dirent.h>'; echo '#include <stdio.h>'
  echo '#include <stdlib.h>'; echo '#include <string.h>'; echo '#include <strings.h>'
  echo '#include <sys/stat.h>'; echo '#include <unistd.h>'
  echo 'typedef unsigned int Uint32;'
  echo '#define MAXG 16'
  echo '#define DATA "/tmp/xumm-test"'
  sed -n '/^typedef struct { const char \*sys/,/^#define NSYS/p' "$SRC"
  sed -n '/^typedef struct { char path\[512\]/,/^static int ngames/p' "$SRC"
  echo "#define CHEAT_DB \"$DB/cht\""
  sed -n '/^#define MAXC /,/^static int cheats_on/p' "$SRC" | sed '$d'
  cat <<'EOF'
static int sys_of(const char *s) { for (int i = 0; i < NSYS; i++) if (!strcmp(SYSTEMS[i].sys, s)) return i; return 0; }
int main(int argc, char **argv) {
  int fails = 0;
  for (int i = 1; i + 2 < argc; i += 3) {     /* triples: system rom expected-substring */
    snprintf(games[0].path, sizeof games[0].path, "/media/sd1/games/%s", argv[i + 1]);
    games[0].sys = sys_of(argv[i]);
    cheat_find(0);
    const char *got = ncand ? strrchr(cand[0], '/') + 1 : "(none)";
    int ok = argv[i + 2][0] == '-' ? ncand == 0 : strstr(got, argv[i + 2]) != NULL;
    if (ok && ncand) ok = cheat_load(cand[0]) > 0;
    printf("%s  %-48s -> %s (%d lists, %d cheats)\n", ok ? "PASS" : "FAIL", argv[i + 1], got, ncand, ncheats);
    fails += !ok;
  }
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
EOF
} > "$T/t.c"
gcc -O1 -Wall -o "$T/t" "$T/t.c"
"$T/t" \
  gba "Pokemon - Emerald Version (USA, Europe).gba" "Pokemon - Emerald Version" \
  gba "pokemon emerald.gba" "Pokemon - Emerald Version" \
  gba "Pokémon Emerald (U).gba" "Emerald" \
  snes "Legend of Zelda, The - A Link to the Past (USA).sfc" "Link to the Past" \
  snes "Super Mario World (USA).sfc" "Super Mario World" \
  nes "Super Mario Bros. 3 (USA).nes" "Super Mario Bros. 3" \
  gb "Tetris (World) (Rev A).gb" "Tetris" \
  md "Sonic The Hedgehog 2 (World).md" "Sonic The Hedgehog 2" \
  ps1 "Crash Bandicoot (USA).cue" "Crash Bandicoot" \
  gba "My Homebrew Thing.gba" "-"
rm -rf "$T"
