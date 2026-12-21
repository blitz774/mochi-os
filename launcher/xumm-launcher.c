/* Mochi launcher (xumm-launcher) — Switch-style Home for the MagicX XU Mini M.
 *
 * Draws a logical 640x480 UI into a texture and rotates it onto the panel (KMSDRM,
 * GLES via SDL2). Reads the gamepad straight from evdev (codes from the board DT),
 * scans /media/<card>/games for ROMs, and hands a chosen game to session.sh by
 * writing /tmp/xumm-launch ("core\nrom\n") and exiting. Power choices go to
 * /tmp/xumm-action. Settings is on Home; in kids mode it hides until SELECT+START is held for 3 s.
 * Also writes /tmp/retroarch.cfg with SDL joystick indices derived from the
 * gamepad's evdev key bitmap (same order SDL2 uses), so RetroArch mapping is exact.
 *
 * Look & feel: Inter typeface, anti-aliased rounded shapes (cached corner textures),
 * eased motion for every selection change, synthesised UI sounds, six themes.
 *
 * Build with -DPREVIEW (see preview.sh) for a PC build that renders off-screen from
 * a key script and saves PNG screenshots — every screen can be checked before flashing.
 */
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <SDL2/SDL_image.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <math.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define LW 640
#define LH 480
#define MAXG 4000
#ifndef DATA
#define DATA "/media/sd1/mochi"
#endif
#ifndef GAMES1
#define GAMES1 "/media/sd1/games"
#define GAMES2 "/media/sd2/games"
#endif
#ifndef GAMES3                   /* the rest of the Mochi card: games area (startup.sh) */
#define GAMES3 "/media/sd3/games"
#endif
#ifndef FONTDIR
#define FONTDIR "/usr/share/fonts/inter"
#define FONTDIR_FALLBACK "/usr/share/fonts/dejavu"
#endif
#ifndef CHEAT_DB
#define CHEAT_DB "/usr/share/xumm/cheats"
#endif

/* lib = the core's retro_system_info.library_name (RetroArch's per-core folder name);
 * db = libretro-database cht/ folder with this system's cheat lists */
/* bios = file(s) the core needs in the bios folder ("a|b" = any one of them), NULL = none */
typedef struct { const char *sys, *label, *core; Uint32 color; const char *lib, *db, *shortl, *bios; } System;
static const System SYSTEMS[] = {
  {"nes", "NES", "fceumm", 0xC8553D, "FCEUmm", "Nintendo - Nintendo Entertainment System", "NES", NULL},
  {"snes", "SNES", "snes9x2010", 0x5B4FC4, "Snes9x 2010", "Nintendo - Super Nintendo Entertainment System", "SNES", NULL},
  /* N64: ParaLLEl N64 with the Rice renderer (Mupen64Plus-Next's GLideN64 was too heavy for
   * the Mali-G31: a heavy 3D racing game at 62 %); mochi/n64-mupen goes back to it (session.sh) */
  {"n64", "Nintendo 64", "parallel_n64", 0x1F8A4C, "ParaLLEl N64", "Nintendo - Nintendo 64", "N64", NULL},
  {"gb", "Game Boy", "gambatte", 0x4E7A2A, "Gambatte", "Nintendo - Game Boy", "GB", NULL},
  {"gbc", "Game Boy Color", "gambatte", 0x0F7A62, "Gambatte", "Nintendo - Game Boy Color", "GBC", NULL},
  {"gba", "Game Boy Advance", "gpsp", 0x2563B8, "gpSP", "Nintendo - Game Boy Advance", "GBA", NULL},
  /* DS runs on DSperate (standalone, session.sh), not a libretro core: melonDS DS managed
   * 39 % speed on the RK3326 */
  {"nds", "Nintendo DS", "dsperate", 0x56657A, "melonDS DS", "Nintendo - Nintendo DS", "DS", NULL},
  {"vb", "Virtual Boy", "mednafen_vb", 0xA3192B, "Beetle VB", "Nintendo - Virtual Boy", "Virtual Boy", NULL},
  {"pokemini", "Pok\xC3\xA9mon mini", "pokemini", 0xC23B5A, "PokeMini", "Nintendo - Pokemon Mini", "Pok\xC3\xA9mon mini", NULL},
  {"gw", "Game & Watch", "gw", 0x8A6D2B, "Game & Watch", "Handheld Electronic Game", "Game & Watch", NULL},
  {"md", "Genesis", "picodrive", 0x3D3D46, "PicoDrive", "Sega - Mega Drive - Genesis", "Genesis", NULL},
  {"segacd", "Sega CD", "picodrive", 0x2E3A5C, "PicoDrive", "Sega - Mega-CD - Sega CD", "Sega CD",
   "bios_CD_U.bin|bios_CD_E.bin|bios_CD_J.bin"},
  {"s32x", "32X", "picodrive", 0x6B2D2D, "PicoDrive", "Sega - 32X", "32X", NULL},
  {"sms", "Master System", "picodrive", 0xA33A22, "PicoDrive", "Sega - Master System - Mark III", "SMS", NULL},
  {"gg", "Game Gear", "picodrive", 0x7A4A12, "PicoDrive", "Sega - Game Gear", "Game Gear", NULL},
  {"sg1000", "SG-1000", "picodrive", 0x5A5A66, "PicoDrive", "Sega - SG-1000", "SG-1000", NULL},
  {"ps1", "PlayStation", "pcsx_rearmed", 0x45409A, "PCSX-ReARMed", "Sony - PlayStation", "PS1", NULL},
  {"psp", "PSP", "ppsspp", 0x1F2A44, "PPSSPP", "Sony - PlayStation Portable", "PSP", NULL},
  {"pce", "PC Engine", "mednafen_pce_fast", 0xD0612A, "Beetle PCE Fast", "NEC - PC Engine - TurboGrafx 16", "PC Engine", NULL},
  {"pcecd", "PC Engine CD", "mednafen_pce_fast", 0xA8461C, "Beetle PCE Fast", "NEC - PC Engine CD - TurboGrafx-CD",
   "PCE CD", "syscard3.pce"},
  {"ngp", "Neo Geo Pocket", "mednafen_ngp", 0x34495E, "Beetle NeoPop", "SNK - Neo Geo Pocket", "NGP", NULL},
  {"ngpc", "Neo Geo Pocket Color", "mednafen_ngp", 0x1D6F8C, "Beetle NeoPop", "SNK - Neo Geo Pocket Color", "NGPC", NULL},
  {"ws", "WonderSwan", "mednafen_wswan", 0x556270, "Beetle WonderSwan", "Bandai - WonderSwan", "WonderSwan", NULL},
  {"wsc", "WonderSwan Color", "mednafen_wswan", 0x6A4C93, "Beetle WonderSwan", "Bandai - WonderSwan Color", "WSC", NULL},
  {"a2600", "Atari 2600", "stella2014", 0x8C5A2B, "Stella 2014", "Atari - 2600", "2600", NULL},
  {"a7800", "Atari 7800", "prosystem", 0x7A3B2E, "ProSystem", "Atari - 7800", "7800", NULL},
  {"lynx", "Atari Lynx", "handy", 0xB8860B, "Handy", "Atari - Lynx", "Lynx", "lynxboot.img"},
  {"arcade", "Arcade", "fbneo", 0xC0392B, "FinalBurn Neo", "FBNeo - Arcade Games", "Arcade", NULL},
  {"neogeo", "Neo Geo", "fbneo", 0xB7950B, "FinalBurn Neo", "FBNeo - Arcade Games", "Neo Geo", "neogeo.zip"},
  {"msx", "MSX", "bluemsx", 0x2C3E50, "blueMSX", "Microsoft - MSX", "MSX", NULL},
  {"coleco", "ColecoVision", "gearcoleco", 0x34515E, "Gearcoleco", "Coleco - ColecoVision", "Coleco", "colecovision.rom"},
  {"vectrex", "Vectrex", "vecx", 0x1C1C24, "VecX", "GCE - Vectrex", "Vectrex", NULL},
  {"dos", "DOS", "dosbox_pure", 0x2B4A7A, "DOSBox-pure", "DOS", "DOS", NULL},
  {"pico8", "PICO-8", "fake08", 0xE0465A, "fake-08", "PICO-8", "PICO-8", NULL},
};
#define NSYS (int)(sizeof SYSTEMS / sizeof SYSTEMS[0])
/* systems that need every bit of speed (the rest run cool on the balanced profile) */
static int sys_heavy(int s) {
  const char *k = SYSTEMS[s].sys;
  static const char *const H[] = {"psp", "ps1", "snes", "gba", "n64", "segacd", "s32x", "arcade",
                                  "neogeo", "dos", "pcecd", "nds"};
  for (size_t i = 0; i < sizeof H / sizeof H[0]; i++) if (!strcmp(k, H[i])) return 1;
  return 0;
}
/* the emulator can save a snapshot (resume point, save slots): every core but Game & Watch */
static int sys_states(int s) { return s < 0 || s >= NSYS || strcmp(SYSTEMS[s].sys, "gw") != 0; }

typedef struct { char path[512]; char title[96]; int sys; const char *dbname; } Game;  /* dbname: arcade full title */
static Game games[MAXG];
static int ngames, order[MAXG], norder, nrecent;
static int order_gen;                            /* bumped when the list changes (search cache) */
static unsigned char sys_hidden[NSYS];           /* Settings > Show systems (mochi/hidden-systems.txt) */
static int aorder[MAXG];                         /* All games order (Settings > Game order) */

/* ---------------------------------------------------------------- clock */
#ifdef PREVIEW
static Uint32 vclock;                    /* preview runs on a virtual 60 fps clock */
/* XUMM_REC=<dir>: every 3rd frame (20 fps) saved as <dir>/fNNNNN.bmp, for the README's
 * screen recording (build/make_gif.py turns them into a GIF) */
static int rec_frame, rec_n;
static Uint32 now_ms(void) { return vclock; }
#else
static Uint32 now_ms(void) { return SDL_GetTicks(); }
#endif
static float dt = 1 / 60.0f;             /* seconds since the previous frame */
/* exponential ease towards target; speed ~ 1/time-constant (higher = snappier) */
static float ease(float cur, float target, float speed) {
  float v = cur + (target - cur) * (1 - expf(-dt * speed));
  return fabsf(target - v) < 0.002f ? target : v;
}
/* damped spring towards target (slight overshoot = the "squish" of Mochi motion) */
static float spring(float x, float *v, float target, float k, float d) {
  *v += (k * (target - x) - d * *v) * dt;
  return x + *v * dt;
}

/* ---------------------------------------------------------------- scanning */
static int sys_index(const char *sys) {
  for (int s = 0; s < NSYS; s++) if (!strcmp(SYSTEMS[s].sys, sys)) return s;
  return -1;
}

/* .iso: a PSP UMD image says "PSP GAME" in its ISO-9660 primary volume descriptor */
static int iso_is_psp(const char *path) {
  FILE *f = fopen(path, "rb");
  char id[40] = "";
  if (!f) return 0;
  if (fseek(f, 0x8000, SEEK_SET) == 0 && fread(id, 1, 40, f) != 40) id[0] = 0;
  fclose(f);
  return !memcmp(id + 1, "CD001", 5) && !memcmp(id + 8, "PSP GAME", 8);
}
/* .zip: look at the first file inside (end-of-central-directory -> first entry name) so
 * a zipped ROM dropped anywhere in games/ is sorted by what it contains */
static int zip_inner_ext(const char *path, char *ext, size_t n) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  unsigned char buf[1024 + 22];
  long sz = (fseek(f, 0, SEEK_END), ftell(f)), back = sz < (long)sizeof buf ? sz : (long)sizeof buf;
  int ok = 0;
  if (back >= 22 && !fseek(f, sz - back, SEEK_SET) && fread(buf, 1, back, f) == (size_t)back) {
    for (long i = back - 22; i >= 0 && !ok; i--) {
      if (memcmp(buf + i, "PK\5\6", 4)) continue;
      unsigned long cd = buf[i + 16] | buf[i + 17] << 8 | buf[i + 18] << 16 | (unsigned long)buf[i + 19] << 24;
      unsigned char h[46]; char name[256];
      if (fseek(f, (long)cd, SEEK_SET) || fread(h, 1, 46, f) != 46 || memcmp(h, "PK\1\2", 4)) break;
      int nl = h[28] | h[29] << 8;
      if (nl <= 0 || nl >= (int)sizeof name || fread(name, 1, nl, f) != (size_t)nl) break;
      name[nl] = 0;
      const char *d = strrchr(name, '.');
      if (d && strlen(d + 1) < n) { snprintf(ext, n, "%s", d + 1); ok = 1; }
    }
  }
  fclose(f);
  return ok;
}

/* arcade zip name -> title (FBNeo DAT, see libretro-cores.mk); empty title = BIOS set */
#ifndef ARCADE_NAMES
#define ARCADE_NAMES "/usr/share/xumm/arcade-names.txt"
#endif
typedef struct { char *name, *title; } Arc;
static Arc *arcs; static int narcs, arcs_loaded;
static int arc_cmp(const void *a, const void *b) { return strcmp(((const Arc *)a)->name, ((const Arc *)b)->name); }
static void arcs_load(void) {
  arcs_loaded = 1;
  FILE *f = fopen(ARCADE_NAMES, "r");
  if (!f) return;
  char line[400]; int cap = 0;
  while (fgets(line, sizeof line, f)) {
    line[strcspn(line, "\r\n")] = 0;
    char *t = strchr(line, '\t'); if (!t) continue;
    *t++ = 0;
    if (narcs == cap) { cap = cap ? cap * 2 : 4096; Arc *n = realloc(arcs, cap * sizeof *arcs); if (!n) break; arcs = n; }
    arcs[narcs].name = strdup(line); arcs[narcs].title = strdup(t);
    if (arcs[narcs].name && arcs[narcs].title) narcs++;
  }
  fclose(f);
  qsort(arcs, narcs, sizeof *arcs, arc_cmp);
}
static const Arc *arc_find(const char *zipname) {       /* "sf2" -> its entry, or NULL */
  if (!arcs_loaded) arcs_load();
  Arc key = {(char *)zipname, NULL};
  return narcs ? bsearch(&key, arcs, narcs, sizeof *arcs, arc_cmp) : NULL;
}

/* CD images: Sega CD discs start with "SEGADISCSYSTEM" (raw 2352-byte sectors: at 0x10) */
static int file_is_segacd(const char *path) {
  FILE *f = fopen(path, "rb"); char b[32] = "";
  if (!f) return 0;
  size_t r = fread(b, 1, sizeof b, f); fclose(f);
  return r == sizeof b && (!memcmp(b, "SEGADISCSYSTEM", 14) || !memcmp(b + 16, "SEGADISCSYSTEM", 14));
}
/* PlayStation discs: the ISO-9660 volume descriptor (sector 16) names the system
 * "PLAYSTATION". Raw images (.bin, 2352-byte sectors) have it 24 bytes into the sector
 * (mode 2) or 16 (mode 1); a plain .iso at 0x8000. So a PS1 .bin anywhere in games/ is
 * found without a psx folder. */
static int file_is_ps1(const char *path) {
  static const long OFF[3] = {16L * 2352 + 24, 16L * 2352 + 16, 0x8000};
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  int hit = 0;
  for (int i = 0; i < 3 && !hit; i++) {
    char d[24];
    if (fseek(f, OFF[i], SEEK_SET) || fread(d, 1, sizeof d, f) != sizeof d) continue;
    hit = d[0] == 1 && !memcmp(d + 1, "CD001", 5) && !memcmp(d + 8, "PLAYSTATION", 11);
  }
  fclose(f);
  return hit;
}
static int cue_is_segacd(const char *cue) {      /* first FILE "x.bin" of the sheet */
  FILE *f = fopen(cue, "r"); char line[600], bin[1024];
  if (!f) return 0;
  int hit = 0;
  while (fgets(line, sizeof line, f)) {
    char *q = strchr(line, '"'), *e = q ? strchr(q + 1, '"') : NULL;
    if (strncmp(line, "FILE", 4) || !q || !e) continue;
    const char *slash = strrchr(cue, '/');
    snprintf(bin, sizeof bin, "%.*s/%.*s", (int)(slash ? slash - cue : 1), slash ? cue : ".", (int)(e - q - 1), q + 1);
    hit = file_is_segacd(bin);
    break;
  }
  fclose(f);
  return hit;
}

/* folder names people use, most specific first ("/psp" before "/ps", "gba" before "/gb") */
static int sys_from_folder(const char *low) {
  static const struct { const char *hint; const char *sys; } H[] = {
    {"/nds", "nds"}, {"nintendo ds", "nds"}, {"nintendods", "nds"},
    {"segacd", "segacd"}, {"megacd", "segacd"}, {"mega-cd", "segacd"}, {"sega cd", "segacd"},
    {"pcecd", "pcecd"}, {"pce-cd", "pcecd"}, {"pcenginecd", "pcecd"}, {"tgcd", "pcecd"}, {"tg-cd", "pcecd"},
    {"turbografx-cd", "pcecd"}, {"turbografxcd", "pcecd"},
    {"neogeo", "neogeo"}, {"neo geo/", "neogeo"}, {"/ngpc", "ngpc"}, {"/ngp", "ngp"},
    {"arcade", "arcade"}, {"fbneo", "arcade"}, {"/fba", "arcade"}, {"/mame", "arcade"}, {"/cps", "arcade"},
    {"/psp", "psp"}, {"psx", "ps1"}, {"/ps1", "ps1"}, {"playstation", "ps1"}, {"/ps/", "ps1"},
    {"/msx", "msx"}, {"/dos", "dos"}, {"/pc/", "dos"}, {"pico-8", "pico8"}, {"pico8", "pico8"},
    {"/n64", "n64"}, {"nintendo 64", "n64"}, {"/32x", "s32x"}, {"sega32x", "s32x"},
    {"genesis", "md"}, {"megadrive", "md"}, {"mega drive", "md"}, {"/md/", "md"},
    {"mastersystem", "sms"}, {"/sms", "sms"}, {"gamegear", "gg"}, {"/gg/", "gg"}, {"sg1000", "sg1000"}, {"sg-1000", "sg1000"},
    {"snes", "snes"}, {"/sfc", "snes"}, {"famicom", "nes"}, {"/nes", "nes"}, {"/fc/", "nes"},
    {"gba", "gba"}, {"gbc", "gbc"}, {"/gb", "gb"}, {"virtualboy", "vb"}, {"/vb/", "vb"},
    {"pokemini", "pokemini"}, {"gameandwatch", "gw"}, {"game & watch", "gw"}, {"/gw/", "gw"},
    {"/pce", "pce"}, {"pcengine", "pce"}, {"tg16", "pce"}, {"turbografx", "pce"},
    {"wonderswancolor", "wsc"}, {"/wsc", "wsc"}, {"wonderswan", "ws"}, {"/ws/", "ws"},
    {"atari2600", "a2600"}, {"/2600", "a2600"}, {"atari7800", "a7800"}, {"/7800", "a7800"}, {"lynx", "lynx"},
    {"coleco", "coleco"}, {"vectrex", "vectrex"},
  };
  for (size_t i = 0; i < sizeof H / sizeof H[0]; i++)
    if (strstr(low, H[i].hint)) return sys_index(H[i].sys);
  return -1;
}

static int sys_from_ext(const char *ext, const char *path) {
  static const struct { const char *ext; const char *sys; } M[] = {
    {"nes","nes"},{"fds","nes"},{"unf","nes"},{"sfc","snes"},{"smc","snes"},{"gb","gb"},{"gbc","gbc"},
    {"gba","gba"},{"md","md"},{"gen","md"},{"smd","md"},{"sms","sms"},{"gg","gg"},{"sg","sg1000"},{"sc","sg1000"},
    {"32x","s32x"},{"n64","n64"},{"z64","n64"},{"v64","n64"},{"vb","vb"},{"vboy","vb"},{"min","pokemini"},
    {"mgw","gw"},{"pce","pce"},{"sgx","pce"},{"ngp","ngp"},{"ngc","ngpc"},{"ws","ws"},{"wsc","wsc"},
    {"a26","a2600"},{"a78","a7800"},{"lnx","lynx"},{"col","coleco"},{"vec","vectrex"},{"mx1","msx"},
    {"mx2","msx"},{"dosz","dos"},{"nds","nds"},{"p8","pico8"},{"cso","psp"},
  };
  for (size_t i = 0; i < sizeof M / sizeof M[0]; i++)
    if (!strcasecmp(ext, M[i].ext)) return sys_index(M[i].sys);
  char low[512];
  size_t n = strlen(path);
  for (size_t i = 0; i <= n && i < sizeof low; i++) low[i] = (char)tolower((unsigned char)path[i]);
  low[sizeof low - 1] = 0;
  int folder = sys_from_folder(low);
  /* PICO-8 carts are PNG pictures named game.p8.png */
  if (!strcasecmp(ext, "png")) return n > 7 && !strcmp(low + n - 7, ".p8.png") ? sys_index("pico8") : -1;
  /* discs: PSP / Sega CD recognised from the data, PC Engine CD / DOS from the folder, else PS1 */
  if (!strcasecmp(ext, "iso")) {
    if (iso_is_psp(path)) return sys_index("psp");
    if (file_is_segacd(path)) return sys_index("segacd");
    if (file_is_ps1(path)) return sys_index("ps1");
    return folder >= 0 ? folder : -1;
  }
  if (!strcasecmp(ext, "cue") || !strcasecmp(ext, "chd") || !strcasecmp(ext, "m3u") || !strcasecmp(ext, "ccd")) {
    if (!strcasecmp(ext, "cue") && cue_is_segacd(path)) return sys_index("segacd");
    if (folder >= 0) {
      const char *k = SYSTEMS[folder].sys;
      if (!strcmp(k, "segacd") || !strcmp(k, "pcecd") || !strcmp(k, "ps1") || !strcmp(k, "dos") ||
          !strcmp(k, "psp")) return folder;
      if (!strcmp(k, "pce")) return sys_index("pcecd");
      if (!strcmp(k, "md")) return sys_index("segacd");
    }
    return sys_index("ps1");
  }
  if (!strcasecmp(ext, "pbp")) return strstr(low, "psp") && !strstr(low, "psx") ? sys_index("psp") : sys_index("ps1");
  if (!strcasecmp(ext, "zip") || !strcasecmp(ext, "7z")) {
    if (folder >= 0 && (!strcmp(SYSTEMS[folder].sys, "arcade") || !strcmp(SYSTEMS[folder].sys, "neogeo") ||
                        !strcmp(SYSTEMS[folder].sys, "dos")))
      return folder;
    char inner[16];
    if (!strcasecmp(ext, "zip") && zip_inner_ext(path, inner, sizeof inner) && strcasecmp(inner, "zip")) {
      int s = sys_from_ext(inner, path);
      if (s >= 0) return s;
    }
    if (folder >= 0) return folder;
    /* a zip named like an arcade set ("sf2.zip") is arcade, wherever it is */
    char base[128]; const char *b = strrchr(path, '/'); b = b ? b + 1 : path;
    snprintf(base, sizeof base, "%.*s", (int)(strlen(b) - strlen(ext) - 1), b);
    for (char *p = base; *p; p++) *p = (char)tolower((unsigned char)*p);
    if (arc_find(base)) return sys_index("arcade");
    return -1;
  }
  /* generic extensions: only the folder can tell */
  if (!strcasecmp(ext, "bin") || !strcasecmp(ext, "rom") || !strcasecmp(ext, "dsk") ||
      !strcasecmp(ext, "exe") || !strcasecmp(ext, "bat") || !strcasecmp(ext, "com") || !strcasecmp(ext, "img")) {
    if (folder < 0 && (!strcasecmp(ext, "bin") || !strcasecmp(ext, "img"))) {   /* a disc: ask the data */
      if (file_is_ps1(path)) return sys_index("ps1");
      if (file_is_segacd(path)) return sys_index("segacd");
    }
    if (folder < 0) return -1;
    const char *k = SYSTEMS[folder].sys;
    if (!strcasecmp(ext, "exe") || !strcasecmp(ext, "bat") || !strcasecmp(ext, "com")) return !strcmp(k, "dos") ? folder : -1;
    if (!strcasecmp(ext, "dsk") || !strcasecmp(ext, "rom")) return !strcmp(k, "msx") || !strcmp(k, "coleco") ||
                                                                   !strcmp(k, "a2600") ? folder : -1;
    return folder;
  }
  /* PSP homebrew (.elf / .prx) only inside a psp folder: the extensions are too generic */
  if (!strcasecmp(ext, "elf") || !strcasecmp(ext, "prx"))
    return folder >= 0 && !strcmp(SYSTEMS[folder].sys, "psp") ? folder : -1;
  return -1;
}

/* a disc listed in an .m3u playlist next to it is part of that game, not its own tile */
static int in_m3u(const char *path) {
  const char *slash = strrchr(path, '/'), *fname = slash ? slash + 1 : path;
  char dir[512]; snprintf(dir, sizeof dir, "%.*s", (int)(slash ? slash - path : 1), slash ? path : ".");
  DIR *d = opendir(dir); struct dirent *e; int hit = 0;
  while (d && !hit && (e = readdir(d))) {
    const char *x = strrchr(e->d_name, '.');
    if (!x || strcasecmp(x, ".m3u")) continue;
    char p[800], line[512]; snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
    FILE *f = fopen(p, "r");
    while (f && !hit && fgets(line, sizeof line, f)) {
      line[strcspn(line, "\r\n")] = 0;
      const char *l = strrchr(line, '/'); l = l ? l + 1 : line;
      hit = !strcmp(l, fname);
    }
    if (f) fclose(f);
  }
  if (d) closedir(d);
  return hit;
}

static void nice_title(const char *file, char *out, size_t n) {
  const char *b = strrchr(file, '/'); b = b ? b + 1 : file;
  size_t j = 0; int depth = 0;
  for (const char *p = b; *p && j + 1 < n; p++) {
    if (*p == '(' || *p == '[') { depth++; continue; }
    if (*p == ')' || *p == ']') { if (depth) depth--; continue; }
    if (depth) continue;
    if (*p == '.' && strchr(p + 1, '.') == NULL) break;   /* extension */
    if (*p == ' ' && j && out[j - 1] == ' ') continue;
    out[j++] = *p == '_' ? ' ' : *p;
  }
  while (j && out[j - 1] == ' ') j--;
  out[j] = 0;
  /* No-Intro style "Quest, The - Part Two..." -> "The Quest - Part Two..." */
  static const char *const art[] = {", The", ", A", ", An"};
  for (size_t k = 0; k < 3; k++) {
    char *p = strstr(out, art[k]);
    size_t al = strlen(art[k]);
    if (!p || (p[al] && !(p[al] == ' ' && p[al + 1] == '-'))) continue;   /* only before " -" or at the end */
    char tmp[256];
    snprintf(tmp, sizeof tmp, "%s %.*s%s", art[k] + 2, (int)(p - out), out, p + al);
    snprintf(out, n, "%s", tmp);
    break;
  }
}

static void scan(const char *dir, int depth) {
  DIR *d = opendir(dir);
  struct dirent *e;
  if (!d) return;
  if (depth > 4) { closedir(d); return; }
  while ((e = readdir(d)) && ngames < MAXG) {
    if (e->d_name[0] == '.') continue;
    char p[512];
    snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
    struct stat st;
    if (stat(p, &st)) continue;
    if (S_ISDIR(st.st_mode)) {
      if (depth == 0 && (!strcmp(e->d_name, "mochi") || !strcmp(e->d_name, "xumm") || !strcmp(e->d_name, "bios"))) continue;
      scan(p, depth + 1);
      continue;
    }
    const char *ext = strrchr(e->d_name, '.');
    if (!ext) continue;
    int s = sys_from_ext(ext + 1, p);
    if (s < 0) continue;
    if (!strcasecmp(ext + 1, "bin") || !strcasecmp(ext + 1, "img")) {
      char cue[512];   /* a track that belongs to a .cue is not a separate game */
      snprintf(cue, sizeof cue, "%.*s.cue", (int)(strlen(p) - 4), p);
      if (access(cue, F_OK) == 0) continue;
      if (strstr(e->d_name, "(Track ")) continue;                    /* "Game (Track 2).bin" */
    }
    if ((!strcasecmp(ext + 1, "cue") || !strcasecmp(ext + 1, "chd") || !strcasecmp(ext + 1, "ccd")) && in_m3u(p))
      continue;                                                      /* disc of a multi-disc game */
    Game *g = &games[ngames++];
    snprintf(g->path, sizeof g->path, "%s", p);
    nice_title(e->d_name, g->title, sizeof g->title);
    g->sys = s; g->dbname = NULL;
    if (!strcmp(SYSTEMS[s].sys, "arcade") || !strcmp(SYSTEMS[s].sys, "neogeo")) {
      char base[128]; snprintf(base, sizeof base, "%.*s", (int)(ext - e->d_name), e->d_name);
      for (char *q = base; *q; q++) *q = (char)tolower((unsigned char)*q);
      const Arc *a = arc_find(base);
      static const char *const BIOS_SETS[] = {"neogeo", "pgm", "skns", "decocass", "isgsm", "nmk004",
        "ym2608", "cchip", "bubsys", "midssio", "namcoc69", "namcoc70", "namcoc75", "qsound", "neocdz", "hiscore"};
      int is_bios = a && !*a->title;
      for (size_t k = 0; k < sizeof BIOS_SETS / sizeof BIOS_SETS[0]; k++) is_bios |= !strcmp(base, BIOS_SETS[k]);
      if (is_bios) { ngames--; continue; }                           /* BIOS set (neogeo.zip, pgm.zip) */
      if (a) {                    /* "Street Fighter II - The World Warrior (World 910522)" */
        g->dbname = a->title;
        const char *par = strstr(a->title, " (");
        snprintf(g->title, sizeof g->title, "%.*s", (int)(par ? par - a->title : (long)strlen(a->title)), a->title);
      }
    }
  }
  closedir(d);
}

static int cmp_title(const void *a, const void *b) {
  return strcasecmp(games[*(const int *)a].title, games[*(const int *)b].title);
}
static int play_secs[MAXG];
static int cmp_played(const void *a, const void *b) {
  int x = *(const int *)a, y = *(const int *)b;
  if (play_secs[x] != play_secs[y]) return play_secs[y] - play_secs[x];
  return strcasecmp(games[x].title, games[y].title);
}
static void hidden_load(void) {
  memset(sys_hidden, 0, sizeof sys_hidden);
  FILE *f = fopen(DATA "/hidden-systems.txt", "r"); char l[64];
  while (f && fgets(l, sizeof l, f)) {
    l[strcspn(l, "\r\n")] = 0;
    for (int k = 0; k < NSYS; k++) if (!strcmp(l, SYSTEMS[k].sys)) sys_hidden[k] = 1;
  }
  if (f) fclose(f);
}
static void hidden_save(void) {
  FILE *f = fopen(DATA "/hidden-systems.txt", "w");
  if (!f) return;
  for (int k = 0; k < NSYS; k++) if (sys_hidden[k]) fprintf(f, "%s\n", SYSTEMS[k].sys);
  fclose(f);
}

/* ---------------------------------------------------------------- favourites + play time
 * favorites.txt: one ROM path per line.
 * playtime.log (appended by session.sh): "<end epoch>\t<seconds>\t<rom path>" per session;
 * /tmp/xumm-today has the same lines for this boot (used when the clock was never set). */
static int set_kids, set_limit, set_sort;  /* settings (defined with the others below) */
static int set_bed, set_volcap;
static unsigned char fav[MAXG];
static int nfav, today_secs, kids_filter;
static int clock_ok(void) {
  time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
  return tm.tm_year + 1900 >= 2024;
}
static int game_by_path(const char *p) {
  for (int i = 0; i < ngames; i++) if (!strcmp(games[i].path, p)) return i;
  return -1;
}
static void favs_load(void) {
  FILE *f = fopen(DATA "/favorites.txt", "r");
  char line[512];
  memset(fav, 0, sizeof fav); nfav = 0;
  while (f && fgets(line, sizeof line, f)) {
    line[strcspn(line, "\n")] = 0;
    int g = game_by_path(line);
    if (g >= 0 && !fav[g]) { fav[g] = 1; nfav++; }
  }
  if (f) fclose(f);
}
static void favs_save(void) {
  FILE *f = fopen(DATA "/favorites.txt", "w");
  if (!f) return;
  for (int i = 0; i < ngames; i++) if (fav[i]) fprintf(f, "%s\n", games[i].path);
  fclose(f);
}
static void playtime_load(void) {
  char line[700];
  time_t now = time(NULL); struct tm tn; localtime_r(&now, &tn);
  int ok = clock_ok();
  memset(play_secs, 0, sizeof play_secs); today_secs = 0;
  FILE *f = fopen(DATA "/playtime.log", "r");
  while (f && fgets(line, sizeof line, f)) {
    long end = 0; int secs = 0; char path[512];
    line[strcspn(line, "\n")] = 0;
    if (sscanf(line, "%ld\t%d\t%511[^\n]", &end, &secs, path) != 3 || secs < 0 || secs > 86400) continue;
    int g = game_by_path(path);
    if (g >= 0) play_secs[g] += secs;
    if (ok) {
      time_t e = (time_t)end; struct tm te; localtime_r(&e, &te);
      if (te.tm_year == tn.tm_year && te.tm_yday == tn.tm_yday) today_secs += secs;
    }
  }
  if (f) fclose(f);
  if (!ok && (f = fopen("/tmp/xumm-today", "r"))) {        /* no clock: count this boot only */
    while (fgets(line, sizeof line, f)) {
      long end; int secs;
      if (sscanf(line, "%ld\t%d", &end, &secs) == 2 && secs > 0 && secs < 86400) today_secs += secs;
    }
    fclose(f);
  }
}
/* Kids mode, bedtime: from set_bed until 7:00 in the morning games are closed (needs the
 * clock: never guessed). Seconds until bedtime, 0 = it is bedtime now, -1 = none. */
#define WAKE_MIN (7 * 60)
static int bed_left(void) {
  if (!set_kids || !set_bed || !clock_ok()) return -1;
  time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
  int now = tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec, bed = set_bed * 60, wake = WAKE_MIN * 60;
  if (bed > wake ? (now >= bed || now < wake) : (now >= bed && now < wake)) return 0;
  return now < bed ? bed - now : bed + 86400 - now;
}
static int limit_left(void) {          /* seconds of play left in kids mode (daily limit, bedtime), -1 = no limit */
  int left = -1;
  if (set_kids && set_limit) { left = set_limit * 60 - today_secs; if (left < 0) left = 0; }
  int bl = bed_left();
  if (bl >= 0 && (left < 0 || bl < left)) left = bl;
  return left;
}
static void fmt_duration(int secs, char *out, size_t n) {
  if (secs < 60) snprintf(out, n, "under a minute");
  else if (secs < 3600) snprintf(out, n, "%d min", secs / 60);
  else snprintf(out, n, "%d h %d min", secs / 3600, secs / 60 % 60);
}

static time_t g_added[MAXG];                       /* (game file dates, for "Newest added") */
static int cmp_title(const void *a, const void *b);
static int cmp_added(const void *a, const void *b) {
  time_t x = g_added[*(const int *)a], y = g_added[*(const int *)b];
  return x != y ? (x < y ? 1 : -1) : cmp_title(a, b);
}
/* recents first (most recent first), then everything else alphabetically.
 * Kids mode with favourites: only the favourites are shown. */
static void build_order(void) {
  static int used[MAXG], rest[MAXG];
  order_gen++;
  memset(used, 0, sizeof used);
  kids_filter = set_kids && nfav > 0;
  if (kids_filter) for (int i = 0; i < ngames; i++) used[i] = !fav[i];
  for (int i = 0; i < ngames; i++) if (sys_hidden[games[i].sys]) used[i] = 1;   /* hidden systems */
  norder = 0;
  FILE *f = fopen(DATA "/recents.txt", "r");
  char line[512];
  while (f && fgets(line, sizeof line, f) && norder < 12) {
    line[strcspn(line, "\n")] = 0;
    for (int i = 0; i < ngames; i++)
      if (!used[i] && !strcmp(games[i].path, line)) { order[norder++] = i; used[i] = 1; break; }
  }
  if (f) fclose(f);
  nrecent = norder;
  int start = norder, nr = 0;
  for (int i = 0; i < ngames; i++) if (!used[i]) rest[nr++] = i;
  qsort(rest, nr, sizeof rest[0], cmp_title);
  for (int i = 0; i < nr; i++) order[start + i] = rest[i];
  norder = start + nr;
  /* All games: recent first (= Home's order), A to Z, most played first, or newest added
   * (the game file's date: what was just copied to the card comes first) */
  memcpy(aorder, order, sizeof order[0] * norder);
  if (set_sort == 3) {
    struct stat st;
    for (int i = 0; i < norder; i++) g_added[aorder[i]] = stat(games[aorder[i]].path, &st) ? 0 : st.st_mtime;
    qsort(aorder, norder, sizeof aorder[0], cmp_added);
  } else if (set_sort) qsort(aorder, norder, sizeof aorder[0], set_sort == 1 ? cmp_title : cmp_played);
}

static void add_recent(const char *path) {
  static char lines[12][512];
  int n = 0;
  FILE *f = fopen(DATA "/recents.txt", "r");
  while (f && n < 12 && fgets(lines[n], sizeof lines[n], f)) {
    lines[n][strcspn(lines[n], "\n")] = 0;
    if (strcmp(lines[n], path)) n++;
  }
  if (f) fclose(f);
  f = fopen(DATA "/recents.txt", "w");
  if (!f) return;
  fprintf(f, "%s\n", path);
  for (int i = 0; i < n && i < 11; i++) fprintf(f, "%s\n", lines[i]);
  fclose(f);
}

/* ---------------------------------------------------------------- settings */
/* themes: whole-UI palettes. on_ring = text drawn on top of the accent colour;
 * light = light background (softer shadows) */
/* A colour theme is just colours. The themes at the end are whole looks: their own
 * background art (a built-in wallpaper pattern, set when the theme is picked), corner
 * style (round: % of the normal radius) and menu-sound voice (see synth()). */
typedef struct { const char *name; Uint32 bg, card, text, muted, ring, on_ring; int light;
                 const char *wall; int round, voice; } Theme;
static const Theme THEMES[] = {
  {"Charcoal",  0x232322, 0x363634, 0xF4F2EC, 0xA9A79F, 0x5DCAA5, 0x05372D, 0},
  {"Paper",     0xF3F1EC, 0xFFFFFF, 0x23221F, 0x77756E, 0x14946D, 0xFFFFFF, 1},
  {"Midnight",  0x0D1424, 0x1B2640, 0xE9EEF8, 0x8D9BB5, 0x7FB3FF, 0x0A1D3C, 0},
  {"Forest",    0x131F18, 0x21352A, 0xEAF2EA, 0x97AE9C, 0x8FD694, 0x0E2E18, 0},
  {"Sunset",    0x26171F, 0x412735, 0xFBEDE8, 0xC09DA8, 0xFF9E7A, 0x3A1408, 0},
  {"Bubblegum", 0xFCEEF3, 0xFFFFFF, 0x3A2230, 0x8D6879, 0xE0567F, 0xFFFFFF, 1},
  {"Ocean",     0x0B1E26, 0x16323D, 0xE6F4F7, 0x8FB0BA, 0x4FD1E0, 0x06303A, 0},
  {"Lavender",  0xF1EEF8, 0xFFFFFF, 0x2A2440, 0x7A7392, 0x7C5CD6, 0xFFFFFF, 1},
  {"Space",     0x15112A, 0x241D45, 0xEEEAFB, 0x9C95C2, 0xB794FF, 0x22104A, 0},
  {"Lemonade",  0xFBF6E3, 0xFFFFFF, 0x2E2A1C, 0x857D63, 0xD99A00, 0x2E2A1C, 1},
  {"Mint",      0xEAF6F1, 0xFFFFFF, 0x1E2E28, 0x6B8279, 0x1FA37A, 0xFFFFFF, 1},
  {"Retro",     0x1E2D12, 0x2F4419, 0xD8EAB0, 0x95AE6E, 0xB6D53C, 0x1E2D12, 0},
  /* whole looks */
  {"Pocket",        0x9BBC0F, 0x8BAC0F, 0x0F380F, 0x306230, 0x0F380F, 0x9BBC0F, 1, "Pixels",    20, 1},
  {"Arcade",        0x120A24, 0x22113F, 0xF4EEFF, 0xA592C9, 0xFF3EA5, 0x2A0718, 0, "Neon",      55, 1},
  {"Storybook",     0xF6EEDC, 0xFFF9EC, 0x3B2A1E, 0x8A7560, 0xC8553D, 0xFFFFFF, 1, "Hills",    115, 3},
  {"Under the Sea", 0x0A2E3B, 0x124556, 0xE3F6F8, 0x86B4BE, 0xFF8A6B, 0x3A1206, 0, "Reef",     135, 4},
  {"Night Sky",     0x0B1230, 0x18224A, 0xEEF0FA, 0x97A0C4, 0xF2C14E, 0x2A1E00, 0, "Moonlight", 100, 2},
  {"Candy",         0xFFF0F6, 0xFFFFFF, 0x3D2436, 0x9A7A8E, 0xFF5FA2, 0xFFFFFF, 1, "Sweets",   145, 3},
};
#define NTHEMES (int)(sizeof THEMES / sizeof THEMES[0])
static int set_theme = 0, set_sound = 1, set_bright = 60, set_volume = 70;
static int set_grot = 1;   /* game picture turned clockwise by set_grot x 90 deg (panel is portrait) */
static int set_scale = 1;  /* 0 = pixel-perfect (integer), 1 = fill the screen */
static int set_perf = 0;   /* 0 = auto (max for heavy systems), 1 = always max, 2 = battery saver */
static int set_sleep = 0;  /* 0 = light sleep (screen off + pause), 1 = deep sleep (suspend) */
static int set_asleep = 10;   /* auto sleep after this many minutes without input (0 = never) */
static const int ASLEEPS[] = {0, 5, 10, 15, 30};
#define NASLEEPS (int)(sizeof ASLEEPS / sizeof ASLEEPS[0])
static int set_kids = 0;   /* kids mode: favourites only, no cheats/favourite editing */
static int set_limit = 0;  /* kids daily play limit, minutes (0 = none) */
static int set_art = 0;    /* tile picture: 0 = box cover (when downloaded), 1 = last scene */
static int set_h12 = 0;    /* clock: 0 = 24-hour, 1 = 12-hour (AM/PM) */
static int set_look = 0;   /* game picture: 0 sharp, 1 smooth, 2 LCD grid, 3 CRT scanlines */
static int set_status = 0; /* top bar: 0 clock + battery %, 1 clock, 2 battery %, 3 icons only */
static int set_sort = 0;   /* game order: 0 recent first, 1 A-Z, 2 most played */
static int set_rewind = 0; /* hold L2 to rewind (light systems) */
static int set_abswap = 0; /* menus: 0 = A confirms (Nintendo), 1 = B confirms (Xbox layout) */
static int set_resume = 0; /* power on straight into the last game */
static int set_mmusic = 0; /* play music on Home by itself */
/* Sticks (Settings > Sticks): dead zone and sensitivity for every emulator */
static int set_sdz = 1, set_ssens = 1;
static const int SDZ_PCT[4] = {0, 5, 10, 20};
static const char *const SDZ_NAMES[4] = {"Off", "Small", "Medium", "Large"};
static const int SSENS_PCT[3] = {85, 100, 125};
static const char *const SSENS_NAMES[3] = {"Gentle", "Normal", "Quick"};
/* wallpaper: "" none, "@<name>" a built-in pattern (WALL_PATTERNS), else a picture file
 * in mochi/wallpapers/. Kept in mochi/wallpaper.txt (settings.txt holds numbers only). */
static char set_wall[128];
static const char *wall_label(void);
static void wall_step(int d);
static int set_pin = -1, set_pinlen = 0;   /* parental PIN for Settings (-1 = none) */
static int ra_l2_btn = -1;                 /* RetroArch's index of the L2 button */
static int ra_l2_axis = 0;                 /* 1: L2 is SDL's left trigger (RetroArch axis +4) */
/* systems light enough to rewind on the RK3326, and that never use L2 themselves */
static int sys_rewind(const char *k) {
  static const char *const RW[] = {"nes", "gb", "gbc", "sms", "gg", "sg1000", "pce", "ngp", "ngpc",
                                   "ws", "wsc", "a2600", "a7800", "lynx", "coleco", "md", "pokemini", "vb",
                                   "gba", "snes", "segacd", "s32x", "pcecd", "msx", "arcade", "neogeo"};
  /* (not N64, PlayStation, PSP or DS: they use L2; nor DOS, PICO-8, Game & Watch) */
  for (size_t i = 0; i < sizeof RW / sizeof RW[0]; i++) if (!strcmp(k, RW[i])) return 1;
  return 0;
}
static int set_tz = 0;     /* time zone: TZONES[].id (stored, so ids never change; list order may) */
/* Time zones as POSIX TZ rules (glibc reads them directly: no zoneinfo files on the card),
 * daylight saving included. West to east, as Left/Right walks through them. */
typedef struct { int id; const char *name, *tz; } TZone;
static const TZone TZONES[] = {
  {24, "Honolulu", "HST10"},
  {25, "Anchorage", "AKST9AKDT,M3.2.0,M11.1.0"},
  {26, "Los Angeles, Vancouver", "PST8PDT,M3.2.0,M11.1.0"},
  {27, "Phoenix", "MST7"},
  {28, "Denver, Calgary", "MST7MDT,M3.2.0,M11.1.0"},
  {29, "Mexico City", "CST6"},
  {30, "Chicago, Winnipeg", "CST6CDT,M3.2.0,M11.1.0"},
  {32, "Bogot\xC3\xA1, Lima", "<-05>5"},
  {31, "New York, Toronto", "EST5EDT,M3.2.0,M11.1.0"},
  {33, "Halifax", "AST4ADT,M3.2.0,M11.1.0"},
  {34, "Santiago", "<-04>4<-03>,M9.1.6/24,M4.1.6/24"},
  {35, "S\xC3\xA3o Paulo, Buenos Aires", "<-03>3"},
  {0, "UTC", "UTC0"},
  {1, "London, Dublin, Lisbon", "GMT0BST,M3.5.0/1,M10.5.0"},
  {6, "Lagos, Kinshasa", "WAT-1"},
  {2, "Paris, Berlin, Madrid, Rome", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {7, "Johannesburg", "SAST-2"},
  {4, "Cairo", "EET-2EEST,M4.5.5/0,M10.5.4/24"},
  {3, "Athens, Helsinki, Kyiv", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
  {5, "Nairobi", "EAT-3"},
  {8, "Moscow, Istanbul, Riyadh", "<+03>-3"},
  {9, "Tehran", "<+0330>-3:30"},
  {10, "Dubai", "<+04>-4"},
  {11, "Karachi", "PKT-5"},
  {12, "India", "IST-5:30"},
  {13, "Kathmandu", "<+0545>-5:45"},
  {14, "Dhaka", "<+06>-6"},
  {15, "Bangkok, Jakarta, Hanoi", "<+07>-7"},
  {16, "Beijing, Singapore, Manila", "CST-8"},
  {17, "Perth", "AWST-8"},
  {18, "Tokyo, Seoul", "JST-9"},
  {19, "Adelaide", "ACST-9:30ACDT,M10.1.0,M4.1.0/3"},
  {20, "Brisbane", "AEST-10"},
  {21, "Sydney, Melbourne", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
  {22, "Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3"},
};
#define NTZ (int)(sizeof TZONES / sizeof TZONES[0])
static int tz_index(int id) {
  for (int i = 0; i < NTZ; i++) if (TZONES[i].id == id) return i;
  for (int i = 0; i < NTZ; i++) if (TZONES[i].id == 0) return i;
  return 0;
}
static void apply_tz(void) { setenv("TZ", TZONES[tz_index(set_tz)].tz, 1); tzset(); }
static void fmt_clock(const struct tm *tm, char *out, size_t n) {
  if (set_h12) snprintf(out, n, "%d:%02d %s", (tm->tm_hour + 11) % 12 + 1, tm->tm_min, tm->tm_hour < 12 ? "AM" : "PM");
  else snprintf(out, n, "%d:%02d", tm->tm_hour, tm->tm_min);
}
/* RetroAchievements account: only the login token is kept (never the password) */
static char ra_user[64], ra_token[64];
static int ra_score, ra_hardcore;
static void ra_load(void) {
  FILE *f = fopen(DATA "/achievements.txt", "r"); char line[160];
  ra_user[0] = ra_token[0] = 0; ra_score = ra_hardcore = 0;
  while (f && fgets(line, sizeof line, f)) {
    line[strcspn(line, "\r\n")] = 0;
    if (!strncmp(line, "user=", 5)) snprintf(ra_user, sizeof ra_user, "%s", line + 5);
    else if (!strncmp(line, "token=", 6)) snprintf(ra_token, sizeof ra_token, "%s", line + 6);
    else if (!strncmp(line, "score=", 6)) ra_score = atoi(line + 6);
    else if (!strncmp(line, "hardcore=", 9)) ra_hardcore = atoi(line + 9) != 0;
  }
  if (f) fclose(f);
}
static void ra_save(void) {
  if (!*ra_token) { unlink(DATA "/achievements.txt"); return; }
  FILE *f = fopen(DATA "/achievements.txt", "w");
  if (f) { fprintf(f, "user=%s\ntoken=%s\nscore=%d\nhardcore=%d\n", ra_user, ra_token, ra_score, ra_hardcore); fclose(f); }
}
static int first_run;      /* no settings file yet -> welcome screens */
static const int LIMITS[] = {0, 30, 60, 90, 120, 180};
#define NLIMITS (int)(sizeof LIMITS / sizeof LIMITS[0])
static const int BEDS[] = {0, 19 * 60, 19 * 60 + 30, 20 * 60, 20 * 60 + 30, 21 * 60, 21 * 60 + 30, 22 * 60};
#define NBEDS (int)(sizeof BEDS / sizeof BEDS[0])
static const int VOLCAPS[] = {0, 50, 60, 70, 80};   /* kids mode: the loudest the console goes */
#define NVOLCAPS (int)(sizeof VOLCAPS / sizeof VOLCAPS[0])
static int vol_effective(void) { return set_kids && set_volcap && set_volume > set_volcap ? set_volcap : set_volume; }
static void settings_load(void) {
  FILE *f = fopen(DATA "/settings.txt", "r");
  char k[32]; int v;
  if (!f) first_run = 1;
  while (f && fscanf(f, "%31[^=]=%d\n", k, &v) == 2) {
    if (!strcmp(k, "scale")) set_scale = v != 0;
    else if (!strcmp(k, "perf")) set_perf = v >= 0 && v <= 2 ? v : 0;
    else if (!strcmp(k, "sleep")) set_sleep = v != 0;
    else if (!strcmp(k, "kids")) set_kids = v != 0;
    else if (!strcmp(k, "limit")) set_limit = v >= 0 && v <= 600 ? v : 0;
    else if (!strcmp(k, "bedtime")) { set_bed = 0; for (int i = 0; i < NBEDS; i++) if (BEDS[i] == v) set_bed = v; }
    else if (!strcmp(k, "volcap")) { set_volcap = 0; for (int i = 0; i < NVOLCAPS; i++) if (VOLCAPS[i] == v) set_volcap = v; }
    else if (!strcmp(k, "art")) set_art = v != 0;
    else if (!strcmp(k, "h12")) set_h12 = v != 0;
    else if (!strcmp(k, "autosleep")) {
      set_asleep = 10;
      for (int i = 0; i < NASLEEPS; i++) if (ASLEEPS[i] == v) set_asleep = v;
    }
    else if (!strcmp(k, "tz")) set_tz = TZONES[tz_index(v)].id;          /* unknown id: UTC */
    else if (!strcmp(k, "look")) set_look = v >= 0 && v <= 3 ? v : 0;
    else if (!strcmp(k, "status")) set_status = v >= 0 && v <= 3 ? v : 0;
    else if (!strcmp(k, "sort")) set_sort = v >= 0 && v <= 3 ? v : 0;
    else if (!strcmp(k, "rewind")) set_rewind = v != 0;
    else if (!strcmp(k, "abswap")) set_abswap = v != 0;
    else if (!strcmp(k, "resume")) set_resume = v != 0;
    else if (!strcmp(k, "menumusic")) set_mmusic = v != 0;
    else if (!strcmp(k, "stickdz")) set_sdz = v >= 0 && v <= 3 ? v : 1;
    else if (!strcmp(k, "sticksens")) set_ssens = v >= 0 && v <= 2 ? v : 1;
    else if (!strcmp(k, "pin")) set_pin = v >= 0 && v <= 99999999 ? v : -1;
    else if (!strcmp(k, "pinlen")) set_pinlen = v >= 4 && v <= 8 ? v : 0;
    if (!strcmp(k, "dark")) set_theme = v ? 0 : 1;          /* settings from v1 */
    else if (!strcmp(k, "theme")) set_theme = v >= 0 && v < NTHEMES ? v : 0;
    else if (!strcmp(k, "sound")) set_sound = v != 0;
    else if (!strcmp(k, "brightness")) set_bright = SDL_clamp(v, 10, 100);
    else if (!strcmp(k, "volume")) set_volume = SDL_clamp(v, 0, 100);
    else if (!strcmp(k, "grot")) set_grot = v & 3;
  }
  if (f) fclose(f);
  set_wall[0] = 0;
  FILE *wf = fopen(DATA "/wallpaper.txt", "r");
  if (wf) {
    if (fgets(set_wall, sizeof set_wall, wf)) set_wall[strcspn(set_wall, "\r\n")] = 0;
    if (strchr(set_wall, '/')) set_wall[0] = 0;              /* a name in mochi/wallpapers only */
    fclose(wf);
  }
  if (set_pin >= 0 && !set_pinlen) set_pin = -1;          /* a PIN needs its length (leading zeros) */
  apply_tz();                     /* every mode (Home, game menu, powerd) shows local time */
}
static void settings_save(void) {
  FILE *f = fopen(DATA "/settings.txt", "w");
  if (!f) return;
  fprintf(f, "theme=%d\nsound=%d\nbrightness=%d\nvolume=%d\ngrot=%d\nscale=%d\nperf=%d\nsleep=%d\n"
          "kids=%d\nlimit=%d\nart=%d\nh12=%d\ntz=%d\nautosleep=%d\n", set_theme, set_sound, set_bright, set_volume,
          set_grot, set_scale, set_perf, set_sleep, set_kids, set_limit, set_art, set_h12, set_tz, set_asleep);
  fprintf(f, "look=%d\nstatus=%d\nsort=%d\nrewind=%d\nabswap=%d\nresume=%d\nmenumusic=%d\npin=%d\npinlen=%d\n",
          set_look, set_status, set_sort, set_rewind, set_abswap, set_resume, set_mmusic, set_pin, set_pinlen);
  fprintf(f, "stickdz=%d\nsticksens=%d\nbedtime=%d\nvolcap=%d\n", set_sdz, set_ssens, set_bed, set_volcap);
  fclose(f);
  FILE *wf = fopen(DATA "/wallpaper.txt", "w");
  if (wf) { fprintf(wf, "%s\n", set_wall); fclose(wf); }
}
static void apply_brightness(void) {
#ifndef PREVIEW
  DIR *d = opendir("/sys/class/backlight");
  struct dirent *e;
  while (d && (e = readdir(d))) {
    if (e->d_name[0] == '.') continue;
    char p[300]; int max = 255;
    snprintf(p, sizeof p, "/sys/class/backlight/%s/max_brightness", e->d_name);
    FILE *f = fopen(p, "r"); if (f) { if (fscanf(f, "%d", &max) != 1) max = 255; fclose(f); }
    snprintf(p, sizeof p, "/sys/class/backlight/%s/brightness", e->d_name);
    f = fopen(p, "w"); if (f) { fprintf(f, "%d", max * (set_bright < 5 ? 5 : set_bright) / 100); fclose(f); }
  }
  if (d) closedir(d);
#endif
}
static void apply_volume(void) {
#ifndef PREVIEW
  char cmd[128];
  int v = vol_effective();                         /* (kids mode: never above the cap) */
  snprintf(cmd, sizeof cmd, "amixer -q sset Master %d%% 2>/dev/null || amixer -q sset DAC %d%% 2>/dev/null", v, v);
  if (system(cmd)) { /* no such mixer control: ignore */ }
#endif
}

/* ---------------------------------------------------------------- input */
#define MAXIN 8
static int infd[MAXIN], nin, padfd = -1;
static void open_inputs(void) {
  for (int i = 0; i < 16 && nin < MAXIN; i++) {
    char p[32]; snprintf(p, sizeof p, "/dev/input/event%d", i);
    int fd = open(p, O_RDONLY | O_NONBLOCK);
    if (fd < 0) continue;
    char name[64] = {0};
    ioctl(fd, EVIOCGNAME(sizeof name - 1), name);
    if (strstr(name, "Gamepad") || strstr(name, "joypad")) padfd = fd;
    infd[nin++] = fd;
  }
}

/* RetroArch config with SDL joystick indices computed like SDL2's linux driver:
 * buttons = keys from BTN_JOYSTICK..KEY_MAX, then 0..BTN_JOYSTICK, in code order. */
/* Emulator (core) options tuned for the RK3326. Every key and value here was checked
 * against the cores' own option lists (unknown keys would simply be ignored). */
static const char CORE_OPTS[] = "gpsp_drc = \"enabled\"\ngpsp_frameskip = \"auto\"\n"
        "pcsx_rearmed_drc = \"enabled\"\npcsx_rearmed_frameskip_type = \"auto\"\n"
        "pcsx_rearmed_neon_enhancement_enable = \"disabled\"\npcsx_rearmed_dithering = \"disabled\"\n"
        /* PS1: GPU and sound each on their own core (4 cores; the emulator itself uses one) */
        "pcsx_rearmed_gpu_thread_rendering = \"enabled\"\npcsx_rearmed_spu_thread = \"enabled\"\n"
        "pcsx_rearmed_analog_combo = \"l3+r3\"\n"   /* DualShock analog mode by hand (write_game_cfg) */
        "snes9x_2010_frameskip = \"auto\"\npicodrive_frameskip = \"auto\"\n"
        "ppsspp_cpu_core = \"JIT\"\nppsspp_internal_resolution = \"480x272\"\n"
        "ppsspp_frameskip = \"1\"\nppsspp_frameskiptype = \"Number of frames\"\n"
        "ppsspp_auto_frameskip = \"enabled\"\nppsspp_fast_memory = \"enabled\"\n"
        "ppsspp_lazy_texture_caching = \"enabled\"\nppsspp_skip_buffer_effects = \"disabled\"\n"
        "ppsspp_skip_gpu_readbacks = \"enabled\"\nppsspp_spline_quality = \"Low\"\n"
        "ppsspp_texture_filtering = \"Auto\"\nppsspp_texture_scaling_level = \"disabled\"\n"
        "ppsspp_mulitsample_level = \"Disabled\"\nppsspp_inflight_frames = \"Up to 2\"\n"
        "ppsspp_io_timing_method = \"Fast\"\nppsspp_button_preference = \"Cross\"\n"
        /* N64 on a Mali-G31: dynarec, HLE RSP, GLideN64 at native 320x240 */
        "mupen64plus-cpucore = \"dynamic_recompiler\"\nmupen64plus-rdp-plugin = \"gliden64\"\n"
        "mupen64plus-rsp-plugin = \"hle\"\nmupen64plus-43screensize = \"320x240\"\n"
        "mupen64plus-MultiSampling = \"0\"\nmupen64plus-FrameDuping = \"True\"\n"
        "mupen64plus-BilinearMode = \"standard\"\nmupen64plus-EnableCopyColorToRDRAM = \"Off\"\n"
        "mupen64plus-EnableCopyDepthToRDRAM = \"Off\"\nmupen64plus-txFilterMode = \"None\"\n"
        "mupen64plus-ThreadedRenderer = \"True\"\n"
        /* N64 (default core): ParaLLEl N64, Ari64 recompiler, Rice at native 320x240, HLE RSP */
        "parallel-n64-cpucore = \"dynamic_recompiler\"\nparallel-n64-gfxplugin = \"rice\"\n"
        "parallel-n64-gfxplugin-accuracy = \"low\"\nparallel-n64-screensize = \"320x240\"\n"
        "parallel-n64-rspplugin = \"hle\"\nparallel-n64-pak1 = \"memory\"\n"
        /* Mochi's patch: games on the default CPU timing run with a third fewer cycles per
         * frame (a heavy 3D racing game ran at 71 %); per game: parallel-n64-countperop = auto */
        "parallel-n64-countperop = \"fast\"\n"
        /* the stick: RetroArch applies Settings > Sticks; the cores add nothing on top */
        "parallel-n64-astick-deadzone = \"0\"\nparallel-n64-astick-sensitivity = \"100\"\n"
        "mupen64plus-astick-deadzone = \"0\"\nmupen64plus-astick-sensitivity = \"100\"\n"
        "fbneo-frameskip-type = \"Auto\"\nfbneo-allow-depth-32 = \"disabled\"\n"
        "dosbox_pure_cycles = \"auto\"\ndosbox_pure_cpu_core = \"dynamic\"\ndosbox_pure_on_screen_keyboard = \"true\"\n"
        "pce_fast_frameskip = \"auto\"\n"
        "picodrive_input1 = \"6 button pad\"\npicodrive_sprlim = \"disabled\"\n"
        /* Nintendo DS: one screen fills the 640x480 panel exactly (256x192 x 2.5); R3 cycles
         * top / bottom / both stacked; R2 + right stick = stylus, and while it's in use the
         * touch screen shows (Mochi patch); software renderer on its own thread + JIT */
        "melonds_number_of_screen_layouts = \"3\"\nmelonds_screen_layout1 = \"top\"\n"
        "melonds_screen_layout2 = \"bottom\"\nmelonds_screen_layout3 = \"top-bottom\"\n"
        "melonds_touch_mode = \"joystick\"\nmelonds_show_cursor = \"timeout\"\nmelonds_cursor_timeout = \"3\"\n"
        "melonds_render_mode = \"software\"\nmelonds_threaded_renderer = \"enabled\"\n"
        "melonds_jit_enable = \"enabled\"\nmelonds_sysfile_mode = \"native\"\nmelonds_boot_mode = \"direct\"\n"
        "melonds_show_current_layout = \"disabled\"\n"
        "melonds_mic_input = \"blow\"\n";   /* no microphone: holding L3 "blows" (DS blow puzzles) */
/* Per-game options: <card>/mochi/game-options/<system>.txt (e.g. psp.txt) and then
 * <game file name without extension>.txt, lines "key = value" ('#' starts a comment).
 * They replace Mochi's value for the same key or add new keys; the file is applied each
 * time that game starts. See the README.txt Mochi puts in that folder. */
#define MAXOPT 160
static void base_name(const char *path, char *out, size_t n);
static int opt_line(const char *line, char *k, size_t kn, char *v, size_t vn) {   /* 1 = "key = value" */
  const char *p = line;
  if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
  while (*p == ' ' || *p == '\t') p++;
  size_t i = 0;
  while ((isalnum((unsigned char)*p) || *p == '_' || *p == '-') && i + 1 < kn) k[i++] = *p++;
  k[i] = 0;
  if (!i) return 0;
  while (*p == ' ' || *p == '\t') p++;
  if (*p != '=') return 0;
  p++;
  while (*p == ' ' || *p == '\t') p++;
  size_t j = 0;
  int q = *p == '"';
  if (q) p++;
  while (*p && *p != '\r' && *p != '\n' && *p != '"' && !(!q && *p == '#') && j + 1 < vn) v[j++] = *p++;
  while (!q && j && (v[j - 1] == ' ' || v[j - 1] == '\t')) j--;
  v[j] = 0;
  return 1;
}
static int opt_merge(char k[][64], char v[][96], int n, const char *path, int *changed) {
  FILE *f = fopen(path, "r");
  char line[300], a[64], b[96];
  while (f && fgets(line, sizeof line, f)) {
    if (!opt_line(line, a, sizeof a, b, sizeof b)) continue;
    int i = 0;
    while (i < n && strcmp(k[i], a)) i++;
    if (i == n) { if (n >= MAXOPT) continue; snprintf(k[n++], 64, "%s", a); }
    snprintf(v[i], 96, "%s", b);
    (*changed)++;
  }
  if (f) fclose(f);
  return n;
}
static void write_core_options(int g) {        /* g < 0: Mochi's options only */
  static char k[MAXOPT][64], v[MAXOPT][96];
  int n = 0, changed = 0;
  for (const char *p = CORE_OPTS; *p && n < MAXOPT;) {
    const char *e = strchr(p, '\n');
    size_t L = e ? (size_t)(e - p) : strlen(p);
    char line[300]; snprintf(line, sizeof line, "%.*s", (int)L, p);
    if (opt_line(line, k[n], sizeof k[n], v[n], sizeof v[n])) n++;
    p += L + (e ? 1 : 0);
  }
  if (g >= 0 && !strcmp(SYSTEMS[games[g].sys].sys, "nds")) {   /* DS: start on the layout it was left on */
    static const char *const DSL[3] = {"top", "bottom", "top-bottom"};
    char b[300], p[700]; int li = 0;
    base_name(games[g].path, b, sizeof b);
    snprintf(p, sizeof p, DATA "/states/%s.dslayout", b);
    FILE *lf = fopen(p, "r");
    if (lf) { if (fscanf(lf, "%d", &li) != 1 || li < 0 || li > 2) li = 0; fclose(lf); }
    for (int i = 0; i < n; i++)
      for (int j = 0; j < 3; j++) {
        char key[40]; snprintf(key, sizeof key, "melonds_screen_layout%d", j + 1);
        if (!strcmp(k[i], key)) snprintf(v[i], 96, "%s", DSL[(li + j) % 3]);
      }
  }
  if (g >= 0) {
    char path[700], b[300];
    snprintf(path, sizeof path, DATA "/game-options/%s.txt", SYSTEMS[games[g].sys].sys);
    n = opt_merge(k, v, n, path, &changed);
    base_name(games[g].path, b, sizeof b);
    snprintf(path, sizeof path, DATA "/game-options/%s.txt", b);
    n = opt_merge(k, v, n, path, &changed);
  }
  FILE *f = fopen("/tmp/retroarch-core-options.cfg", "w");
  if (!f) return;
  for (int i = 0; i < n; i++)                    /* mochi-* and ppsspp-* are session.sh's (PSP, GL thread) */
    if (strncmp(k[i], "mochi-", 6) && strncmp(k[i], "ppsspp-", 7)) fprintf(f, "%s = \"%s\"\n", k[i], v[i]);
  fclose(f);
  if (changed) fprintf(stderr, "game options: %d setting(s) from mochi/game-options\n", changed);
}
static void write_retroarch_cfg(void) {
  static unsigned long bits[KEY_MAX / (8 * sizeof(long)) + 1];
  static int idx[KEY_MAX + 1];
  if (padfd >= 0) ioctl(padfd, EVIOCGBIT(EV_KEY, sizeof bits), bits);
#define TB(c) ((bits[(c) / (8 * sizeof(long))] >> ((c) % (8 * sizeof(long)))) & 1)
  int n = 0;
  for (int c = 0; c <= KEY_MAX; c++) idx[c] = -1;
  for (int c = BTN_JOYSTICK; c < KEY_MAX; c++) if (TB(c)) idx[c] = n++;
  for (int c = 0; c < BTN_JOYSTICK; c++) if (TB(c)) idx[c] = n++;
  /* SDL2 turns pads it recognises into "game controllers"; RetroArch then indexes buttons
   * by SDL_GameControllerButton, not by raw joystick button. Ask SDL which it will be and
   * translate, so the mapping is right either way. */
  int remap[KEY_MAX + 1], ctl_mode = 0, l2ax = 0, r2ax = 0, self = 0;
  for (int c = 0; c <= KEY_MAX; c++) remap[c] = idx[c];
  (void)ctl_mode;
#ifndef PREVIEW
  if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER)) SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
  /* the console's own pad by name (a USB pad plugged in before switching on can come first
   * in SDL's list): it stays player 1 */
  {
    char pn[256] = "";
    if (padfd >= 0) ioctl(padfd, EVIOCGNAME(sizeof pn), pn);
    for (int j = 0; *pn && j < SDL_NumJoysticks(); j++) {
      const char *nm = SDL_JoystickNameForIndex(j);
      if (nm && !strcmp(nm, pn)) { self = j; break; }
    }
  }
  if (SDL_NumJoysticks() > self && SDL_IsGameController(self)) {
    SDL_GameController *gc = SDL_GameControllerOpen(self);
    if (gc) {
      ctl_mode = 1;
      for (int c = 0; c <= KEY_MAX; c++) {
        if (idx[c] < 0) continue;
        remap[c] = -1;
        for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++) {
          SDL_GameControllerButtonBind bb = SDL_GameControllerGetBindForButton(gc, (SDL_GameControllerButton)b);
          if (bb.bindType == SDL_CONTROLLER_BINDTYPE_BUTTON && bb.value.button == idx[c]) { remap[c] = b; break; }
        }
      }
      /* L2/R2: SDL makes them triggers (its mapping for this pad: "lefttrigger:bN"), which
       * RetroArch reads as axes +4/+5 in controller mode, not as buttons. Without this
       * they were never bound: no L2/R2 in RetroArch games, and no rewind (device report) */
      l2ax = SDL_GameControllerGetBindForAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT).bindType != SDL_CONTROLLER_BINDTYPE_NONE;
      r2ax = SDL_GameControllerGetBindForAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT).bindType != SDL_CONTROLLER_BINDTYPE_NONE;
      char *m = SDL_GameControllerMapping(gc);
      fprintf(stderr, "pad: SDL game controller, mapping %s\n", m ? m : "?");
      /* SDL's mapping for this pad leaves G out; DSperate (DS) uses G as its hotkey
       * button ("guide"), so hand it the same mapping with G added (session.sh exports
       * it as SDL_GAMECONTROLLERCONFIG) */
      FILE *pm = m ? fopen("/tmp/xumm-pad-mapping", "w") : NULL;
      if (pm) {
        if (idx[BTN_TRIGGER_HAPPY1] >= 0 && !strstr(m, "guide:")) fprintf(pm, "%s,guide:b%d\n", m, idx[BTN_TRIGGER_HAPPY1]);
        else fprintf(pm, "%s\n", m);
        fclose(pm);
      }
      SDL_free(m);
      SDL_GameControllerClose(gc);
    }
  }
  fprintf(stderr, "pad: %d joystick(s), %s mode\n", SDL_NumJoysticks(), ctl_mode ? "controller" : "joystick");
#endif
  /* Fill mode: a sharp-bilinear pass keeps pixels crisp at non-integer scale. RetroArch
   * loads <config dir>/global.glslp automatically. */
  /* Screen look (Settings): sharp (the sharp-bilinear pass in Fill mode), smooth (plain
   * bilinear, no pass), LCD grid or CRT scanlines (their own single pass, any scale) */
  unlink("/tmp/global.glslp");
  static const char *const LOOKSH[4] = {"sharp-bilinear", NULL, "lcd-grid", "crt-scanlines"};
  const char *sh = set_look == 0 && !set_scale ? NULL : LOOKSH[set_look];
  if (sh) {
    FILE *p = fopen("/tmp/global.glslp", "w");
    if (p) {
      fprintf(p, "shaders = \"1\"\nshader0 = \"/usr/share/xumm/shaders/%s.glsl\"\n"
                 "filter_linear0 = \"%s\"\n", sh, set_look == 0 ? "true" : "false");
      fclose(p);
    }
  }
  FILE *f = fopen("/tmp/retroarch.cfg", "w");
  if (!f) return;
  fprintf(f,
    "video_driver = \"gl\"\nvideo_context_driver = \"kms\"\nvideo_fullscreen = \"true\"\n"
    "video_scale_integer = \"%s\"\nvideo_smooth = \"%s\"\nvideo_vsync = \"true\"\n"
    "video_aspect_ratio_auto = \"true\"\nvideo_shader_enable = \"%s\"\n"
    /* the panel is portrait: screen_orientation is a display-server call that does nothing
     * on KMS, so the picture is turned by the GL renderer (video_rotation, 90 deg CCW steps) */
    "video_rotation = \"%d\"\nvideo_font_path = \"" FONTDIR "/Inter-SemiBold.ttf\"\n"
    "video_threaded = \"false\"\nvideo_max_swapchain_images = \"2\"\nvideo_frame_delay = \"0\"\n"
    "rewind_enable = \"false\"\nrun_ahead_enabled = \"false\"\naudio_resampler_quality = \"1\"\n"
    "fps_show = \"false\"\nmenu_enable_widgets = \"true\"\nnotification_show_autoconfig = \"false\"\n"
    "notification_show_remap_load = \"false\"\nnotification_show_config_override_load = \"false\"\n"
    "screenshot_directory = \"" DATA "/screenshots\"\nscreenshots_in_content_dir = \"false\"\n"
    "global_core_options = \"true\"\ncore_options_path = \"/tmp/retroarch-core-options.cfg\"\n"
    "audio_driver = \"alsa\"\naudio_latency = \"64\"\n"
    "input_driver = \"sdl2\"\ninput_joypad_driver = \"sdl2\"\ninput_autodetect_enable = \"false\"\n"
    "menu_driver = \"rgui\"\nconfig_save_on_exit = \"false\"\n"
    "savestate_auto_save = \"true\"\nsavestate_auto_load = \"true\"\nquit_press_twice = \"false\"\n"
    /* Mochi ships no core .info files; RetroArch then gives every core a zero-filled record
     * whose savestate level means "no save states" and refused all of them (device log:
     * "Core does not support save states" - no resume point, slots or rewind anywhere).
     * The cores' own serialize answers stand instead */
    "core_info_savestate_bypass = \"true\"\n"
    /* the Mochi menu picks save slots itself (MOCHI_SAVE_SLOT); RetroArch must not
     * renumber them, and its "saved to slot" text would repeat the menu's own notice */
    "savestate_auto_index = \"false\"\nstate_slot = \"0\"\nnotification_show_save_state = \"false\"\n"
    "fastforward_ratio = \"3.000000\"\nfastforward_frameskip = \"true\"\n"
    "pause_nonactive = \"false\"\nmenu_show_core_updater = \"false\"\nmenu_show_online_updater = \"false\"\n"
    "network_cmd_enable = \"true\"\nnetwork_cmd_port = \"55355\"\n"
    "savestate_thumbnail_enable = \"true\"\n"     /* <state>.png = tile art on Home */
    "sort_savestates_enable = \"false\"\nsort_savefiles_enable = \"false\"\n"
    "sort_savestates_by_content_enable = \"false\"\nsort_savefiles_by_content_enable = \"false\"\n"
    "video_allow_rotate = \"true\"\n"
    /* cheats picked on Home are written to <cheats>/<core lib name>/<rom>.cht and
     * RetroArch loads + applies that game-specific file on start */
    "cheat_database_path = \"" DATA "/cheats\"\n"
    "apply_cheats_after_load = \"true\"\napply_cheats_after_toggle = \"true\"\n"
    "notification_show_cheats_applied = \"false\"\n"
    "savefile_directory = \"" DATA "/saves\"\nsavestate_directory = \"" DATA "/states\"\n"
    "system_directory = \"/media/sd1/bios\"\nlibretro_directory = \"/usr/lib/libretro\"\n",
    /* RetroArch (Mochi patch, MOCHI_ROTATE) already turns its whole output for the portrait
     * panel, so the default set_grot = 1 means "no extra turn" */
    set_scale ? "false" : "true", set_look == 1 ? "true" : "false", sh ? "true" : "false", (5 - set_grot) & 3);
  static const struct { const char *ra; int code; } B[] = {
    {"b", BTN_SOUTH}, {"a", BTN_EAST}, {"x", BTN_NORTH}, {"y", BTN_WEST},
    {"l", BTN_TL}, {"r", BTN_TR}, {"l2", BTN_TL2}, {"r2", BTN_TR2},
    {"select", BTN_SELECT}, {"start", BTN_START}, {"l3", BTN_THUMBL}, {"r3", BTN_THUMBR},
    {"up", BTN_DPAD_UP}, {"down", BTN_DPAD_DOWN}, {"left", BTN_DPAD_LEFT}, {"right", BTN_DPAD_RIGHT},
  };
  for (size_t i = 0; i < sizeof B / sizeof B[0]; i++)
    if (remap[B[i].code] >= 0) fprintf(f, "input_player1_%s_btn = \"%d\"\n", B[i].ra, remap[B[i].code]);
  /* Settings > Sticks: RetroArch applies them to every core's analog input (rescaled
   * past the dead zone); the N64 cores' own stick dead zone is 0 (CORE_OPTS) */
  fprintf(f, "input_analog_deadzone = \"%.2f\"\ninput_analog_sensitivity = \"%.2f\"\n",
          SDZ_PCT[set_sdz] / 100.0, SSENS_PCT[set_ssens] / 100.0);
  if (remap[BTN_TL2] < 0 && l2ax) fputs("input_player1_l2_axis = \"+4\"\n", f);
  if (remap[BTN_TR2] < 0 && r2ax) fputs("input_player1_r2_axis = \"+5\"\n", f);
  ra_l2_btn = remap[BTN_TL2];                         /* (rewind hotkey, per game: write_game_cfg) */
  ra_l2_axis = ra_l2_btn < 0 && l2ax;
  /* no input_menu_toggle_btn: G is handled by --gwatch over the command port, a second
   * binding would open and close the menu on the same press */
  /* RetroAchievements: RetroArch logs in with the saved token; unlocks pop up in game */
  if (*ra_token)
    fprintf(f, "cheevos_enable = \"true\"\ncheevos_username = \"%s\"\ncheevos_token = \"%s\"\n"
               "cheevos_password = \"\"\ncheevos_hardcore_mode_enable = \"%s\"\n"
               "cheevos_verbose_enable = \"true\"\ncheevos_badges_enable = \"true\"\n"
               "cheevos_richpresence_enable = \"true\"\ncheevos_unlock_sound_enable = \"true\"\n"
               "cheevos_challenge_indicators = \"true\"\ncheevos_start_active = \"false\"\n",
            ra_user, ra_token, ra_hardcore ? "true" : "false");
  else fputs("cheevos_enable = \"false\"\n", f);
  fprintf(f, "input_player1_l_x_plus_axis = \"+0\"\ninput_player1_l_x_minus_axis = \"-0\"\n"
             "input_player1_l_y_plus_axis = \"+1\"\ninput_player1_l_y_minus_axis = \"-1\"\n"
             "input_player1_r_x_plus_axis = \"+2\"\ninput_player1_r_x_minus_axis = \"-2\"\n"
             "input_player1_r_y_plus_axis = \"+3\"\ninput_player1_r_y_minus_axis = \"-3\"\n");
  /* Player 2: a USB controller (USB-C OTG adapter), plugged in before or during a game. Any
   * pad SDL knows (Xbox, PlayStation, 8BitDo...) is a "game controller" with the standard
   * button numbers (SDL_GameControllerButton: A 0, B 1, X 2, Y 3, Back 4, Start 6, L3 7,
   * R3 8, L 9, R 10, d-pad 11-14; triggers = axes 4/5), so one layout fits them all. The
   * console's own pad stays player 1 (self). RetroPad B is the bottom button (SDL A). */
  fprintf(f, "input_max_users = \"2\"\ninput_player1_joypad_index = \"%d\"\ninput_player2_joypad_index = \"%d\"\n"
             "input_player2_b_btn = \"0\"\ninput_player2_a_btn = \"1\"\ninput_player2_y_btn = \"2\"\n"
             "input_player2_x_btn = \"3\"\ninput_player2_select_btn = \"4\"\ninput_player2_start_btn = \"6\"\n"
             "input_player2_l3_btn = \"7\"\ninput_player2_r3_btn = \"8\"\ninput_player2_l_btn = \"9\"\n"
             "input_player2_r_btn = \"10\"\ninput_player2_up_btn = \"11\"\ninput_player2_down_btn = \"12\"\n"
             "input_player2_left_btn = \"13\"\ninput_player2_right_btn = \"14\"\n"
             "input_player2_l2_axis = \"+4\"\ninput_player2_r2_axis = \"+5\"\n"
             "input_player2_l_x_plus_axis = \"+0\"\ninput_player2_l_x_minus_axis = \"-0\"\n"
             "input_player2_l_y_plus_axis = \"+1\"\ninput_player2_l_y_minus_axis = \"-1\"\n"
             "input_player2_r_x_plus_axis = \"+2\"\ninput_player2_r_x_minus_axis = \"-2\"\n"
             "input_player2_r_y_plus_axis = \"+3\"\ninput_player2_r_y_minus_axis = \"-3\"\n",
          self, self == 0 ? 1 : 0);
  fclose(f);
  write_core_options(-1);
}

/* ---------------------------------------------------------------- sounds
 * Synthesised at start-up (no asset files): soft mallet-like notes = sine plus a
 * quiet octave, 3 ms attack, fast exponential decay, low level. A new sound replaces
 * the one still playing, so scrolling never stacks into a buzz. */
enum { S_MOVE, S_SELECT, S_BACK, S_LAUNCH, S_BUMP, S_TOGGLE_ON, S_TOGGLE_OFF, S_HELLO, NSFX };
#define SR 48000
static SDL_AudioDeviceID adev;
#ifdef MOCHI_MIXER
#include <SDL2/SDL_mixer.h>
static Mix_Chunk *sfx_ch[NSFX];
static void mu_finished(void);
#endif
static Sint16 *sfx[NSFX];
static int sfx_len[NSFX];
/* the theme's sound voice: 0 soft mallet, 1 8-bit square, 2 bell, 3 marimba, 4 bubble */
static int snd_voice;
static void synth(int id, float amp, int nn, const float notes[][3]) {    /* {Hz, start s, len s} */
  float end = 0;
  for (int i = 0; i < nn; i++) if (notes[i][1] + notes[i][2] > end) end = notes[i][1] + notes[i][2];
  int n = (int)(end * SR) + 1;
  float *mix = calloc(n, sizeof *mix);
  sfx[id] = calloc(n, sizeof **sfx);
  if (!mix || !sfx[id]) { free(mix); return; }
  for (int i = 0; i < nn; i++) {
    int s0 = (int)(notes[i][1] * SR), len = (int)(notes[i][2] * SR);
    float f0 = notes[i][0], L = notes[i][2], tau = L / (snd_voice == 2 ? 3.0f : snd_voice == 3 ? 6.0f : 4.5f);
    float ph = 0;
    for (int k = 0; k < len && s0 + k < n; k++) {
      float t = (float)k / SR;
      float f = snd_voice == 4 ? f0 * (0.75f + 0.6f * t / L) : f0;     /* bubble: the pitch rises */
      ph += 2 * (float)M_PI * f / SR;
      float env = (t < 0.003f ? t / 0.003f : 1.0f) * expf(-t / tau), v;
      switch (snd_voice) {
        case 1: v = 0.42f * (sinf(ph) >= 0 ? 1.0f : -1.0f); break;                       /* 8-bit */
        case 2: v = sinf(ph) + 0.30f * sinf(2.76f * ph) * expf(-t / (tau * 0.6f))
                  + 0.10f * sinf(5.40f * ph) * expf(-t / (tau * 0.3f)); break;            /* bell */
        case 3: v = sinf(ph) + 0.35f * sinf(3.99f * ph) * expf(-t / 0.012f); break;      /* marimba */
        case 4: v = sinf(ph) + 0.15f * sinf(2 * ph); break;
        default: v = sinf(ph) + 0.22f * sinf(2 * ph); break;                             /* mallet */
      }
      mix[s0 + k] += env * v;
    }
  }
  for (int k = 0; k < n; k++) {
    float v = mix[k] * amp;
    sfx[id][k] = (Sint16)(SDL_clamp(v, -1.0f, 1.0f) * 32767);
  }
  sfx_len[id] = n;
  free(mix);
}
static void sfx_build(void);
static void sound_init(void) {
  if (SDL_InitSubSystem(SDL_INIT_AUDIO)) { fprintf(stderr, "audio: %s\n", SDL_GetError()); return; }
#ifdef MOCHI_MIXER
  Mix_Init(MIX_INIT_MP3 | MIX_INIT_FLAC | MIX_INIT_OGG);
  if (Mix_OpenAudio(SR, AUDIO_S16SYS, 2, 1024)) { fprintf(stderr, "audio: %s\n", Mix_GetError()); return; }
  Mix_AllocateChannels(2);
  Mix_HookMusicFinished(mu_finished);
  Mix_VolumeMusic(MIX_MAX_VOLUME * 3 / 4);        /* the menu sounds stay audible over music */
  adev = 1;
#else
  SDL_AudioSpec want = {0};
  want.freq = SR; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 512;
  adev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
  if (!adev) { fprintf(stderr, "audio: %s\n", SDL_GetError()); return; }
#endif
  sfx_build();
}
/* (re)make the menu sounds in the current voice */
static void sfx_build(void) {
#ifdef MOCHI_MIXER
  static Sint16 *st_buf[NSFX];
  for (int id = 0; id < NSFX; id++) {
    if (sfx_ch[id]) { Mix_FreeChunk(sfx_ch[id]); sfx_ch[id] = NULL; }     /* (stops it if playing) */
    free(st_buf[id]); st_buf[id] = NULL;
  }
#endif
  for (int id = 0; id < NSFX; id++) { free(sfx[id]); sfx[id] = NULL; sfx_len[id] = 0; }
  synth(S_MOVE, 0.07f, 1, (const float[][3]){{1046.5f, 0, 0.045f}});
  synth(S_BUMP, 0.09f, 1, (const float[][3]){{220.0f, 0, 0.06f}});
  synth(S_SELECT, 0.13f, 2, (const float[][3]){{784.0f, 0, 0.10f}, {1174.7f, 0.05f, 0.14f}});
  synth(S_BACK, 0.12f, 2, (const float[][3]){{987.8f, 0, 0.09f}, {659.3f, 0.045f, 0.13f}});
  synth(S_TOGGLE_ON, 0.12f, 2, (const float[][3]){{1046.5f, 0, 0.07f}, {1568.0f, 0.035f, 0.10f}});
  synth(S_TOGGLE_OFF, 0.11f, 2, (const float[][3]){{1046.5f, 0, 0.07f}, {698.5f, 0.035f, 0.10f}});
  synth(S_LAUNCH, 0.13f, 4, (const float[][3]){{523.3f, 0, 0.18f}, {659.3f, 0.07f, 0.18f},
                                                {784.0f, 0.14f, 0.18f}, {1046.5f, 0.21f, 0.36f}});
  synth(S_HELLO, 0.11f, 3, (const float[][3]){{587.3f, 0, 0.30f}, {880.0f, 0.12f, 0.36f},
                                               {1318.5f, 0.24f, 0.50f}});
#ifdef MOCHI_MIXER
  for (int id = 0; id < NSFX; id++) {                /* mono notes -> stereo chunks */
    if (!sfx[id]) continue;
    Sint16 *st = malloc((size_t)sfx_len[id] * 2 * sizeof *st);
    if (!st) continue;
    for (int k = 0; k < sfx_len[id]; k++) st[2 * k] = st[2 * k + 1] = sfx[id][k];
    sfx_ch[id] = Mix_QuickLoad_RAW((Uint8 *)st, (Uint32)sfx_len[id] * 2 * sizeof *st);
    st_buf[id] = st;
  }
#else
  SDL_PauseAudioDevice(adev, 0);
#endif
}
static void sfx_voice(int v) {                   /* theme(): the theme's sound voice */
  if (v == snd_voice && sfx[0]) return;
  snd_voice = v;
  if (adev) sfx_build();
}
static void play(int id) {
#ifdef MOCHI_MIXER
  if (!adev || !set_sound || !sfx_ch[id]) return;
  Mix_HaltChannel(0);
  Mix_PlayChannel(0, sfx_ch[id], 0);
#else
  if (!adev || !set_sound || !sfx[id]) return;
  SDL_ClearQueuedAudio(adev);
  SDL_QueueAudio(adev, sfx[id], (Uint32)sfx_len[id] * sizeof(Sint16));
#endif
}
static void sound_drain(int max_ms) {          /* let the last sound finish before exiting */
#ifndef PREVIEW
#ifdef MOCHI_MIXER
  for (int t = 0; adev && t < max_ms && Mix_Playing(0); t += 10) SDL_Delay(10);
#else
  for (int t = 0; adev && t < max_ms && SDL_GetQueuedAudioSize(adev) > 0; t += 10) SDL_Delay(10);
#endif
#else
  (void)max_ms;
#endif
}

/* ---------------------------------------------------------------- drawing primitives */
static SDL_Renderer *R;
static Uint32 C_BG, C_CARD, C_TEXT, C_MUTED, C_RING, C_ONRING, C_SOFT;
static int T_LIGHT;

static Uint32 mix(Uint32 a, Uint32 b, float t) {                 /* a..b, t in 0..1 */
  int ar = (int)(a >> 16 & 255), ag = (int)(a >> 8 & 255), ab = (int)(a & 255);
  int br = (int)(b >> 16 & 255), bg = (int)(b >> 8 & 255), bb = (int)(b & 255);
  int r = ar + (int)lroundf((br - ar) * t), g = ag + (int)lroundf((bg - ag) * t),
      bl = ab + (int)lroundf((bb - ab) * t);
  return (Uint32)(SDL_clamp(r, 0, 255) << 16 | SDL_clamp(g, 0, 255) << 8 | SDL_clamp(bl, 0, 255));
}
static void setc(Uint32 c, int a) {
  SDL_SetRenderDrawColor(R, c >> 16, (c >> 8) & 255, c & 255, (Uint8)SDL_clamp(a, 0, 255));
}
/* The wallpaper (wall_build), LW x LH, or NULL. Wherever the background colour is
 * painted (the screen, fades under the bars, gaps, rounded picture corners) the
 * wallpaper is painted instead, so every screen shows it without knowing about it. */
static SDL_Texture *wall_tex;
static void fill(int x, int y, int w, int h, Uint32 c, int a) {
  if (w <= 0 || h <= 0 || a <= 0) return;
  SDL_Rect r = {x, y, w, h};
  if (wall_tex && c == C_BG) {
    SDL_SetTextureAlphaMod(wall_tex, (Uint8)SDL_clamp(a, 0, 255));
    SDL_RenderCopy(R, wall_tex, &r, &r);
    return;
  }
  setc(c, a); SDL_RenderFillRect(R, &r);
}
/* the four rounded corners of a w x h box in wallpaper: inside the quarter circles
 * (inv 0: the box's own corners) or outside them (inv 1: rounding a picture off) */
static void wall_corners(int x, int y, int w, int h, int r, int a, int inv) {
  enum { N = 10 };
  SDL_Vertex v[3 * N];
  SDL_Color col = {255, 255, 255, (Uint8)SDL_clamp(a, 0, 255)};
  SDL_SetTextureAlphaMod(wall_tex, 255);
  for (int c = 0; c < 4; c++) {
    float sx = (c & 1) ? -1.0f : 1.0f, sy = (c & 2) ? -1.0f : 1.0f;
    float ox = (c & 1) ? (float)(x + w) : (float)x, oy = (c & 2) ? (float)(y + h) : (float)y;
    float cx = ox + sx * r, cy = oy + sy * r;                /* the arc's centre */
    float hx = inv ? ox : cx, hy = inv ? oy : cy;            /* fan hub */
    for (int i = 0; i < N; i++) {
      float t0 = (float)M_PI / 2 * i / N, t1 = (float)M_PI / 2 * (i + 1) / N;
      float p[3][2] = {{hx, hy}, {cx - sx * r * cosf(t0), cy - sy * r * sinf(t0)},
                       {cx - sx * r * cosf(t1), cy - sy * r * sinf(t1)}};
      for (int k = 0; k < 3; k++) {
        SDL_Vertex *q = &v[3 * i + k];
        q->position.x = p[k][0]; q->position.y = p[k][1]; q->color = col;
        q->tex_coord.x = p[k][0] / LW; q->tex_coord.y = p[k][1] / LH;
      }
    }
    SDL_RenderGeometry(R, wall_tex, v, 3 * N, NULL, 0);
  }
}
/* Anti-aliased quarter-circle coverage textures, one per radius: white with alpha =
 * coverage (4x4 supersampled). inv = 1-coverage, used to round off image corners. */
#define MAXR 64
static SDL_Texture *corner_tex[2][MAXR + 1];
static SDL_Texture *corner(int r, int inv) {
  if (r < 1) r = 1;
  if (r > MAXR) r = MAXR;
  if (corner_tex[inv][r]) return corner_tex[inv][r];
  SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, r, r, 32, SDL_PIXELFORMAT_ARGB8888);
  if (!s) return NULL;
  Uint32 *px = s->pixels;
  for (int y = 0; y < r; y++)
    for (int x = 0; x < r; x++) {
      int in = 0;                                     /* circle centred at (r, r) */
      for (int sy = 0; sy < 4; sy++)
        for (int sx = 0; sx < 4; sx++) {
          float dx = r - (x + (sx + 0.5f) / 4), dy = r - (y + (sy + 0.5f) / 4);
          in += dx * dx + dy * dy <= (float)r * r;
        }
      int a = in * 255 / 16;
      if (inv) a = 255 - a;
      px[y * (s->pitch / 4) + x] = (Uint32)a << 24 | 0xFFFFFF;
    }
  SDL_Texture *t = SDL_CreateTextureFromSurface(R, s);
  SDL_FreeSurface(s);
  if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
  return corner_tex[inv][r] = t;
}
/* the theme's corner style: radii scaled, but pills and circles stay round */
static int g_round = 100;
static int rr_scale(int r, int w, int h) {
  if (g_round == 100 || 2 * r >= SDL_min(w, h)) return r;
  return r * g_round / 100;
}
/* corners at exactly radius r (rrect has already applied the theme's corner style) */
static void corners_px(int x, int y, int w, int h, int r, Uint32 c, int a, int inv) {
  if (wall_tex && c == C_BG) { if (a > 0 && r > 0) wall_corners(x, y, w, h, r, a, inv); return; }
  SDL_Texture *t = corner(r, inv);
  if (!t) return;
  SDL_SetTextureColorMod(t, c >> 16, (c >> 8) & 255, c & 255);
  SDL_SetTextureAlphaMod(t, (Uint8)SDL_clamp(a, 0, 255));
  SDL_Rect d[4] = {{x, y, r, r}, {x + w - r, y, r, r}, {x, y + h - r, r, r}, {x + w - r, y + h - r, r, r}};
  SDL_RendererFlip fl[4] = {SDL_FLIP_NONE, SDL_FLIP_HORIZONTAL, SDL_FLIP_VERTICAL,
                            (SDL_RendererFlip)(SDL_FLIP_HORIZONTAL | SDL_FLIP_VERTICAL)};
  for (int i = 0; i < 4; i++) SDL_RenderCopyEx(R, t, NULL, &d[i], 0, NULL, fl[i]);
}
/* round off a picture's / box's corners, in the theme's corner style */
static void corners(int x, int y, int w, int h, int r, Uint32 c, int a, int inv) {
  corners_px(x, y, w, h, rr_scale(r, w, h), c, a, inv);
}
/* filled anti-aliased rounded rectangle */
static void rrect(int x, int y, int w, int h, int r, Uint32 c, int a) {
  if (w <= 0 || h <= 0 || a <= 0) return;
  r = rr_scale(r, w, h);
  if (r > w / 2) r = w / 2;
  if (r > h / 2) r = h / 2;
  if (r < 1) { fill(x, y, w, h, c, a); return; }
  fill(x + r, y, w - 2 * r, h, c, a);
  fill(x, y + r, r, h - 2 * r, c, a);
  fill(x + w - r, y + r, r, h - 2 * r, c, a);
  corners_px(x, y, w, h, r, c, a, 0);
}
static void disc(int cx, int cy, int r, Uint32 c, int a) { rrect(cx - r, cy - r, 2 * r, 2 * r, r, c, a); }
/* soft drop shadow under a rounded shape */
static void shadow(int x, int y, int w, int h, int r, int strength) {
  int a = T_LIGHT ? strength / 2 : strength;
  rrect(x - 2, y + 3, w + 4, h + 6, r + 2, 0, a / 3);
  rrect(x, y + 4, w, h + 2, r, 0, a / 2);
}
/* Switch-style focus: soft accent glow, accent outline, background gap, then the item */
static void focus_ring(int x, int y, int w, int h, int r, float a) {
  if (a <= 0.01f) return;
  float pulse = 0.5f + 0.5f * sinf(now_ms() * 0.0045f);
  rrect(x - 10, y - 10, w + 20, h + 20, r + 10, C_RING, (int)(a * (18 + 22 * pulse)));
  rrect(x - 6, y - 6, w + 12, h + 12, r + 6, C_RING, (int)(a * 255));
  rrect(x - 3, y - 3, w + 6, h + 6, r + 3, C_BG, 255);
}
/* vertical gradient band (top alpha a0 to bottom alpha a1) */
static void vgrad(int x, int y, int w, int h, Uint32 c, int a0, int a1) {
  for (int i = 0; i < h; i++) fill(x, y + i, w, 1, c, a0 + (a1 - a0) * i / (h > 1 ? h - 1 : 1));
}

/* ---------------------------------------------------------------- text */
static TTF_Font *fSmall, *fBody, *fBodyR, *fTitle, *fBig, *fTile, *fTileS, *fKey, *fHuge;
static int g_alpha = 255;                      /* applied to every text() call */
typedef struct { char s[120]; TTF_Font *f; Uint32 c; SDL_Texture *t; int w, h; unsigned used; } TC;
#define NTC 160
static TC cache[NTC]; static unsigned clock_tick;
static TC *text_tex(TTF_Font *f, const char *s, Uint32 c) {
  TC *hit = NULL, *old = &cache[0];
  for (int i = 0; i < NTC; i++) {
    if (cache[i].t && cache[i].f == f && cache[i].c == c && !strcmp(cache[i].s, s)) { hit = &cache[i]; break; }
    if (cache[i].used < old->used) old = &cache[i];
  }
  if (!hit) {
    SDL_Color col = {c >> 16, (c >> 8) & 255, c & 255, 255};
    SDL_Surface *sf = TTF_RenderUTF8_Blended(f, s, col);
    if (!sf) return NULL;
    if (old->t) SDL_DestroyTexture(old->t);
    hit = old;
    snprintf(hit->s, sizeof hit->s, "%s", s); hit->f = f; hit->c = c;
    hit->t = SDL_CreateTextureFromSurface(R, sf); hit->w = sf->w; hit->h = sf->h;
    SDL_FreeSurface(sf);
  }
  hit->used = ++clock_tick;
  return hit;
}
/* align: 0 left, 1 centre, 2 right. Returns the drawn width. */
static int text(TTF_Font *f, const char *s, int x, int y, Uint32 c, int align) {
  if (!s || !*s || g_alpha <= 0) return 0;
  TC *t = text_tex(f, s, c);
  if (!t || !t->t) return 0;
  SDL_SetTextureAlphaMod(t->t, (Uint8)g_alpha);
  SDL_Rect d = {align == 1 ? x - t->w / 2 : align == 2 ? x - t->w : x, y, t->w, t->h};
  SDL_RenderCopy(R, t->t, NULL, &d);
  return t->w;
}
static int text_w(TTF_Font *f, const char *s) { int w = 0; if (*s) TTF_SizeUTF8(f, s, &w, NULL); return w; }
/* s clipped to maxw pixels with an ellipsis (cut on a UTF-8 character boundary) */
static void fit(TTF_Font *f, const char *s, int maxw, char *out, size_t n) {
  snprintf(out, n, "%s", s);
  if (text_w(f, out) <= maxw) return;
  int L = (int)strlen(out);
  while (L > 0) {
    L--;
    while (L > 0 && ((unsigned char)out[L] & 0xC0) == 0x80) L--;
    char tmp[300]; snprintf(tmp, sizeof tmp, "%.*s\xE2\x80\xA6", L, s);
    while (L > 0 && tmp[L - 1] == ' ') { L--; snprintf(tmp, sizeof tmp, "%.*s\xE2\x80\xA6", L, s); }
    if (text_w(f, tmp) <= maxw) { snprintf(out, n, "%s", tmp); return; }
  }
  out[0] = 0;
}
static int text_fit(TTF_Font *f, const char *s, int x, int y, Uint32 c, int maxw, int align) {
  char b[300]; fit(f, s, maxw, b, sizeof b);
  return text(f, b, x, y, c, align);
}
/* word-wrap into up to maxl lines of maxw pixels; the last line gets an ellipsis */
static int wrap(TTF_Font *f, const char *s, int maxw, char out[][128], int maxl) {
  int n = 0;
  while (*s && n < maxl) {
    while (*s == ' ' || *s == '\n') s++;             /* "\n" = a line break of its own */
    if (!*s) break;
    int len = (int)strcspn(s, "\n"), cut = len;
    char seg[300]; snprintf(seg, sizeof seg, "%.*s", len, s);
    if (text_w(f, seg) > maxw) {
      cut = 0;
      for (int i = 1; i <= len; i++) {
        if (i < len && s[i] != ' ') continue;
        char tmp[300]; snprintf(tmp, sizeof tmp, "%.*s", i, s);
        if (text_w(f, tmp) <= maxw) cut = i; else break;
      }
      if (!cut) {                                           /* one long word: hard break */
        for (int i = 1; i <= len; i++) {
          if (((unsigned char)s[i] & 0xC0) == 0x80) continue;
          char tmp[300]; snprintf(tmp, sizeof tmp, "%.*s", i, s);
          if (text_w(f, tmp) <= maxw) cut = i; else break;
        }
        if (!cut) cut = 1;
      }
    }
    if (n == maxl - 1 && cut < len) { fit(f, seg, maxw, out[n++], 128); break; }
    snprintf(out[n++], 128, "%.*s", cut, s);
    s += cut;
  }
  return n;
}

/* ---------------------------------------------------------------- icons */
static void icon_grid(int cx, int cy, Uint32 c) {
  for (int i = 0; i < 4; i++) rrect(cx - 10 + (i % 2) * 12, cy - 10 + (i / 2) * 12, 8, 8, 2, c, 255);
}
static void icon_gear(int cx, int cy, Uint32 c, Uint32 bg) {
  for (int i = 0; i < 8; i++) {
    float a = i * (float)M_PI / 4;
    disc(cx + (int)lroundf(9.5f * cosf(a)), cy + (int)lroundf(9.5f * sinf(a)), 3, c, 255);
  }
  disc(cx, cy, 9, c, 255);
  disc(cx, cy, 4, bg, 255);
}
static void icon_power(int cx, int cy, Uint32 c, Uint32 bg) {
  disc(cx, cy + 1, 11, c, 255);
  disc(cx, cy + 1, 8, bg, 255);
  fill(cx - 4, cy - 12, 8, 9, bg, 255);
  rrect(cx - 2, cy - 12, 4, 12, 2, c, 255);
}
static void line(float x0, float y0, float x1, float y1, float w, Uint32 c, int a);
static void icon_album(int cx, int cy, Uint32 c, Uint32 bg) {     /* a framed picture: sun + hills */
  rrect(cx - 12, cy - 9, 24, 19, 4, c, 255);
  rrect(cx - 9, cy - 6, 18, 13, 2, bg, 255);
  disc(cx + 4, cy - 2, 2, c, 255);
  line(cx - 8, cy + 5, cx - 3, cy, 2.5f, c, 255);
  line(cx - 3, cy, cx + 1, cy + 4, 2.5f, c, 255);
  line(cx + 1, cy + 4, cx + 3, cy + 2, 2.5f, c, 255);
  line(cx + 3, cy + 2, cx + 8, cy + 6, 2.5f, c, 255);
}
static void icon_battery(int x, int y, int pct, int charging, Uint32 c) {
  rrect(x, y, 24, 12, 3, c, 200);
  rrect(x + 1, y + 1, 22, 10, 2, C_BG, 255);
  rrect(x + 24, y + 3, 2, 6, 1, c, 200);
  Uint32 lvl = charging ? 0x5DCA6A : pct <= 15 ? 0xE5484D : c;
  int w = pct < 0 ? 0 : (int)(18 * SDL_clamp(pct, 0, 100) / 100.0f + 0.5f);
  if (w > 0) rrect(x + 3, y + 3, w, 6, 1, lvl, 255);
}
/* filled five-point star (favourites), triangle fan around the centre */
static void icon_star(float cx, float cy, float r, Uint32 c, int a) {
  SDL_Vertex v[11];
  SDL_Color col = {(Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, (Uint8)(a * g_alpha / 255)};
  v[0].position.x = cx; v[0].position.y = cy; v[0].color = col;
  for (int i = 0; i < 10; i++) {
    float ang = -1.5707963f + i * 0.6283185f, rr = i & 1 ? r * 0.45f : r;
    v[i + 1].position.x = cx + cosf(ang) * rr; v[i + 1].position.y = cy + sinf(ang) * rr;
    v[i + 1].color = col;
  }
  int ix[30];
  for (int i = 0; i < 10; i++) { ix[3 * i] = 0; ix[3 * i + 1] = i + 1; ix[3 * i + 2] = (i + 1) % 10 + 1; }
  SDL_RenderGeometry(R, NULL, v, 11, ix, 30);
}
static void icon_check(int cx, int cy, Uint32 c) {               /* cheat "on" mark */
  for (int i = 0; i < 4; i++) disc(cx - 5 + i, cy + i - 1, 1, c, 255);
  for (int i = 0; i < 8; i++) disc(cx - 1 + i, cy + 2 - i, 1, c, 255);
}

/* ---------------------------------------------------------------- shared chrome */
static int battery_pct(int *charging) {
#ifdef PREVIEW
  *charging = 0; return 82;
#else
  DIR *d = opendir("/sys/class/power_supply"); struct dirent *e; int v = -1;
  *charging = 0;
  while (d && (e = readdir(d)) && v < 0) {
    if (e->d_name[0] == '.') continue;
    char p[300]; snprintf(p, sizeof p, "/sys/class/power_supply/%s/capacity", e->d_name);
    FILE *f = fopen(p, "r"); if (f) { if (fscanf(f, "%d", &v) != 1) v = -1; fclose(f); }
    snprintf(p, sizeof p, "/sys/class/power_supply/%s/status", e->d_name);
    f = fopen(p, "r");
    if (f) { char st[32] = ""; if (fgets(st, sizeof st, f) && !strncmp(st, "Charging", 8)) *charging = 1; fclose(f); }
  }
  if (d) closedir(d);
  return v;
#endif
}
/* minutes of play left on battery: charge_now / current_now when the fuel gauge has
 * them (rk817 does), -1 otherwise */
static int battery_minutes(void) {
#ifdef PREVIEW
  return 195;
#else
  DIR *d = opendir("/sys/class/power_supply"); struct dirent *e; int mins = -1;
  while (d && (e = readdir(d)) && mins < 0) {
    if (e->d_name[0] == '.') continue;
    char p[300]; long q = 0, c = 0;
    snprintf(p, sizeof p, "/sys/class/power_supply/%s/charge_now", e->d_name);
    FILE *f = fopen(p, "r"); if (!f) continue;
    if (fscanf(f, "%ld", &q) != 1) q = 0;
    fclose(f);
    snprintf(p, sizeof p, "/sys/class/power_supply/%s/current_now", e->d_name);
    if ((f = fopen(p, "r"))) { if (fscanf(f, "%ld", &c) != 1) c = 0; fclose(f); }
    if (c < 0) c = -c;
    if (q > 0 && c > 20000) mins = (int)(q * 60 / c);         /* uAh / uA, ignore idle noise */
  }
  if (d) closedir(d);
  return mins > 0 && mins < 24 * 60 ? mins : -1;
#endif
}
static int g_batt = -1, g_chg;                                  /* last reading (topbar) */
static int wifi_state;                                          /* (Wi-Fi / covers, below) */
static SDL_atomic_t cov_busy, cov_total, cov_done;
static void line(float x0, float y0, float x1, float y1, float w, Uint32 c, int a);
static void icon_note(int cx, int cy, Uint32 c);
static void icon_bars(int x, int y, int level, Uint32 c, int dim);
static int mu_playing; static char mu_title[160];   /* (music, below) */
static void topbar(const char *title) {
  static Uint32 last_read; static int mins = -1;
  Uint32 now = now_ms();
  if (!last_read || now - last_read > 10000) {
    g_batt = battery_pct(&g_chg); mins = g_chg ? -1 : battery_minutes(); last_read = now ? now : 1;
  }
  int pct = g_batt, chg = g_chg;
  char right[48] = "";
  time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
  if (tm.tm_year + 1900 >= 2024 && set_status <= 1) fmt_clock(&tm, right, sizeof right);
  int x = LW - 24 - 26, low = pct >= 0 && pct <= 15 && !chg;
  icon_battery(x, 21, pct, chg, low ? 0xE5484D : C_TEXT);
  if (pct >= 0 && (set_status == 0 || set_status == 2)) {
    char p[40];
    if (mins > 0) snprintf(p, sizeof p, "%d%%  \xC2\xB7  %d:%02d", pct, mins / 60, mins % 60);
    else snprintf(p, sizeof p, "%d%%", pct);
    x -= 8 + text(fSmall, p, x - 8, 19, low ? 0xE5484D : C_MUTED, 2);
  }
  if (*right) x -= 14 + text(fBody, right, x - 14, 18, C_TEXT, 2);
  if (mu_playing && *mu_title) {                    /* music playing: its name, if there's room */
    int room = x - 16 - (24 + text_w(fBody, title) + 24) - (wifi_state ? 34 : 0);
    if (room > 70) {
      char sh[160]; fit(fSmall, mu_title, room - 22 < 150 ? room - 22 : 150, sh, sizeof sh);
      int tw = text(fSmall, sh, x - 16, 20, C_MUTED, 2);
      icon_note(x - 16 - tw - 12, 26, C_RING);
      x -= 16 + tw + 22;
    }
  }
  if (SDL_AtomicGet(&cov_busy)) {                 /* covers downloading: small progress ring */
    x -= 22;
    int tot = SDL_AtomicGet(&cov_total), dn = SDL_AtomicGet(&cov_done);
    disc(x, 27, 8, C_TEXT, 40);
    float p = tot ? (float)dn / tot : 0;
    for (int i = 0; i < 24 && i < (int)(p * 24 + 0.5f); i++) {
      float a = -1.5707963f + i * 0.2617994f;
      disc(x + (int)lroundf(6 * cosf(a)), 27 + (int)lroundf(6 * sinf(a)), 2, C_RING, 255);
    }
    line((float)x, 23, (float)x, 30, 2, C_TEXT, 255);
    line((float)x - 3, 27, (float)x, 30, 2, C_TEXT, 255); line((float)x + 3, 27, (float)x, 30, 2, C_TEXT, 255);
  }
  if (wifi_state) {                               /* adapter present: signal bars */
    x -= 34;
    icon_bars(x, 34, wifi_state == 3 ? 4 : 0, C_TEXT, wifi_state == 2 ? 120 : 60);
  }
  int tw = x - 24 - 18;                            /* the title gets what the right side leaves */
  text_fit(fBody, title, 24, 18, C_MUTED, tw < 330 ? tw : 330, 0);
}
/* bottom bar: optional left text, right-aligned button glyph hints {key, label} */
static const char *abk(const char *k) {           /* Settings > Confirm button: swap A/B labels */
  if (set_abswap && !strcmp(k, "A")) return "B";
  if (set_abswap && !strcmp(k, "B")) return "A";
  return k;
}
static void hints(const char *left, const char *const *kv, int n) {
  fill(24, LH - 40, LW - 48, 1, C_TEXT, 22);
  if (left) text_fit(fBody, left, 24, LH - 29, C_TEXT, 260, 0);
  int x = LW - 24;
  for (int i = n - 1; i >= 0; i--) {
    x -= text(fSmall, kv[2 * i + 1], x, LH - 28, C_MUTED, 2) + 8;
    const char *k = abk(kv[2 * i]);
    int kw = text_w(fKey, k), pw = strlen(k) == 1 ? 20 : kw + 14;
    rrect(x - pw, LH - 30, pw, 20, 10, C_TEXT, 230);
    text(fKey, k, x - pw / 2, LH - 27, C_BG, 1);
    x -= pw + 18;
  }
}

/* ---------------------------------------------------------------- tiles */
/* Tile art = RetroArch's save-state screenshot (<states>/<rom name>.state.auto.png),
 * i.e. where you left off. Loaded once per game and cached. */
static SDL_Texture *art_tex[MAXG];
static signed char art_tried[MAXG];
static SDL_Texture *art(int g) {
  if (art_tried[g]) return art_tex[g];
  art_tried[g] = 1;
  const char *b = strrchr(games[g].path, '/'); b = b ? b + 1 : games[g].path;
  const char *dot = strrchr(b, '.');
  int bl = (int)(dot ? dot - b : (long)strlen(b));
  char p[640];
  snprintf(p, sizeof p, DATA "/states/%.*s.state.auto.png", bl, b);
  SDL_Surface *sf = IMG_Load(p);
  if (!sf) {                 /* older RetroArch configs sorted states into per-core folders */
    DIR *d = opendir(DATA "/states"); struct dirent *e;
    while (!sf && d && (e = readdir(d))) {
      if (e->d_name[0] == '.') continue;
      snprintf(p, sizeof p, DATA "/states/%s/%.*s.state.auto.png", e->d_name, bl, b);
      sf = IMG_Load(p);
    }
    if (d) closedir(d);
  }
  if (sf) {
    art_tex[g] = SDL_CreateTextureFromSurface(R, sf);
    if (art_tex[g]) SDL_SetTextureScaleMode(art_tex[g], SDL_ScaleModeLinear);
    SDL_FreeSurface(sf);
  }
  return art_tex[g];
}

/* Box covers (downloaded over Wi-Fi, see "game covers" below): the cover itself plus a
 * 4x4 average of it, which stretched with linear filtering is a soft blurred backdrop. */
static void cover_path(int g, char *out, size_t n);
static SDL_Texture *cov_tex[MAXG], *cov_bg[MAXG];
static signed char cov_tried[MAXG];
static SDL_Surface *shrink(SDL_Surface *src, int w, int h);
static SDL_Texture *cover(int g, SDL_Texture **bg) {
  if (!cov_tried[g]) {
    cov_tried[g] = 1;
    char p[400]; cover_path(g, p, sizeof p);
    SDL_Surface *sf = IMG_Load(p);
    if (sf) {
      cov_tex[g] = SDL_CreateTextureFromSurface(R, sf);
      if (cov_tex[g]) SDL_SetTextureScaleMode(cov_tex[g], SDL_ScaleModeLinear);
      SDL_Surface *tiny = shrink(sf, 4, 4);
      if (tiny) {
        cov_bg[g] = SDL_CreateTextureFromSurface(R, tiny);
        if (cov_bg[g]) SDL_SetTextureScaleMode(cov_bg[g], SDL_ScaleModeLinear);
        SDL_FreeSurface(tiny);
      }
      SDL_FreeSurface(sf);
    }
  }
  *bg = cov_bg[g];
  return cov_tex[g];
}
static void cover_forget(int g) {               /* a new cover arrived: load it next frame */
  if (cov_tex[g]) SDL_DestroyTexture(cov_tex[g]);
  if (cov_bg[g]) SDL_DestroyTexture(cov_bg[g]);
  cov_tex[g] = cov_bg[g] = NULL; cov_tried[g] = 0;
}
/* cover fitted into a square: blurred, darkened copy behind it, soft shadow under it */
static void cover_square(SDL_Texture *t, SDL_Texture *bg, int x, int y, int sz) {
  SDL_Rect full = {x, y, sz, sz};
  if (bg) { SDL_Rect src = {1, 1, 2, 2}; SDL_RenderCopy(R, bg, &src, &full); }
  else fill(x, y, sz, sz, 0x202020, 255);
  fill(x, y, sz, sz, 0x000000, 70);
  int w, h; SDL_QueryTexture(t, NULL, NULL, &w, &h);
  int pad = sz / 14, m = sz - 2 * pad;
  int dw = w >= h ? m : m * w / h, dh = h >= w ? m : m * h / w;
  SDL_Rect d = {x + (sz - dw) / 2, y + (sz - dh) / 2, dw, dh};
  fill(d.x + 2, d.y + 4, d.w, d.h, 0x000000, 60);
  SDL_RenderCopy(R, t, NULL, &d);
}

/* one game tile at (x,y) size sz; big = selected-style typography */
static void tile(int g, int x, int y, int sz, int big) {
  const System *s = &SYSTEMS[games[g].sys];
  int r = sz > 140 ? 18 : 14;
  shadow(x, y, sz, sz, r, 90);
  SDL_Texture *bg = NULL, *ct = set_art == 0 ? cover(g, &bg) : NULL;
  SDL_Texture *t = ct ? NULL : art(g);
  if (!ct && !t) ct = cover(g, &bg);          /* "last scene" picked but never played */
  if (ct) {
    cover_square(ct, bg, x, y, sz);
  } else if (t) {                             /* centre-crop the screenshot to a square */
    int w, h; SDL_QueryTexture(t, NULL, NULL, &w, &h);
    int side = w < h ? w : h;
    SDL_Rect src = {(w - side) / 2, (h - side) / 2, side, side}, dst = {x, y, sz, sz};
    SDL_RenderCopy(R, t, &src, &dst);
    vgrad(x, y + sz - 46, sz, 46, 0x000000, 0, 170);
    text_fit(fSmall, s->shortl, x + 12, y + sz - 24, 0xFFFFFF, sz - 24, 0);
  } else {                                    /* never played: title on the system colour */
    fill(x, y, sz, sz, s->color, 255);
    vgrad(x, y, sz, sz * 3 / 5, 0xFFFFFF, 26, 0);            /* soft top sheen */
    vgrad(x, y + sz * 3 / 5, sz, sz * 2 / 5, 0x000000, 0, 34);
    TTF_Font *tf = big ? fTile : fTileS;
    int pad = sz > 120 ? 14 : 11;
    char lines[3][128];
    int n = wrap(tf, games[g].title, sz - 2 * pad, lines, 3);
    int lh = TTF_FontLineSkip(tf) - 2;
    for (int i = 0; i < n; i++) text(tf, lines[i], x + pad, y + pad - 2 + i * lh, 0xFFFFFF, 0);
    text_fit(fSmall, s->shortl, x + pad, y + sz - pad - 14, mix(s->color, 0xFFFFFF, 0.8f), sz - 2 * pad, 0);
  }
  corners(x, y, sz, sz, r, C_BG, 255, 1);     /* round the corners against the background */
  if (fav[g]) {                               /* favourite badge */
    int br = sz > 120 ? 13 : 11, bx = x + sz - br - 8, by = y + br + 8;
    disc(bx, by, br, 0x000000, 110);
    icon_star((float)bx, by + 0.5f, br * 0.62f, 0xFFD45C, 255);
  }
}

/* ---------------------------------------------------------------- cheats
 * Lists come from libretro-database (CHEAT_DB/<system>/<name>.cht). A ROM is matched
 * to a list by name, FindRomCover-style: normalise both names (lowercase, accents
 * folded, bracket groups split off, "the" dropped, roman numerals -> digits) and
 * score title-word overlap (Jaccard), with the bracket words (region, revision) as a
 * tie-breaker. The chosen cheats are written to RetroArch's game-specific file
 * DATA/cheats/<core lib>/<rom name>.cht. */
#define MAXC 1000
#define MAXCAND 8
#define MAXTOK 24
/* req = a "Master Code" / "(Must Be On)" entry: managed automatically (on whenever any
 * other cheat of the list is on), so nobody needs to know cheat-device internals */
typedef struct { char desc[100]; char code[400]; int on, req; } Cheat;
static Cheat cheats[MAXC];
static float cheat_knob[MAXC];
static int ncheats, csel, cgame = -1, cprev, ccand, ncand, cdirty;
static char cand[MAXCAND][400];
/* the game the lists are for: Home sets it from games[], the in-game menu from the hand-over */
static char c_rom[512]; static int c_sys = -1;

static int add_tok(char tok[][24], int n, int max, const char *t) {
  if (!strcmp(t, "ii")) t = "2"; else if (!strcmp(t, "iii")) t = "3"; else if (!strcmp(t, "iv")) t = "4";
  if (!strcmp(t, "the") || n >= max) return n;
  for (int i = 0; i < n; i++) if (!strcmp(tok[i], t)) return n;      /* set semantics */
  snprintf(tok[n], 24, "%s", t);
  return n + 1;
}
/* words of s outside (inside=0) or inside (inside=1) ()/[] groups */
static int tokenize(const char *s, int inside, char tok[][24], int max) {
  /* U+00C0..U+00FF (UTF-8 C3 80..C3 BF) folded to ASCII, upper and lower case alike */
  static const char fold[] = "aaaaaaaceeeeiiiidnooooo ouuuuy y";
  const unsigned char *p = (const unsigned char *)s;
  int n = 0, len = 0, depth = 0;
  char cur[24];
  for (;;) {
    int c = *p++;
    if (c == 0xC3 && *p >= 0x80 && *p <= 0xBF) c = fold[(*p++ - 0x80) & 31];
    if (c == '(' || c == '[') depth++;
    else if ((c == ')' || c == ']') && depth) depth--;
    if (c && isalnum(c) && (depth > 0) == inside) {
      if (len < 23) cur[len++] = (char)tolower(c);
      continue;
    }
    if (len) { cur[len] = 0; len = 0; n = add_tok(tok, n, max, cur); }
    if (c == '&' && (depth > 0) == inside) n = add_tok(tok, n, max, "and");
    if (!c) return n;
  }
}
static float overlap(char a[][24], int na, char b[][24], int nb, int jaccard) {
  int common = 0;
  for (int i = 0; i < na; i++) for (int j = 0; j < nb; j++) if (!strcmp(a[i], b[j])) { common++; break; }
  int den = jaccard ? na + nb - common : na;
  return den ? (float)common / den : 0;
}
static void base_name(const char *path, char *out, size_t n) {   /* file name, no extension */
  const char *b = strrchr(path, '/'); b = b ? b + 1 : path;
  const char *dot = strrchr(b, '.');
  snprintf(out, n, "%.*s", (int)(dot ? dot - b : (long)strlen(b)), b);
}
/* RetroArch reads <cheats>/<library name of the running core>/<rom>.cht; N64 can be
 * switched back to Mupen64Plus-Next (mochi/n64-mupen, session.sh) */
static const char *cheat_lib(int si) {
  if (si < 0 || si >= NSYS) return "none";
  if (!strcmp(SYSTEMS[si].sys, "n64") && !access(DATA "/n64-mupen", F_OK)) return "Mupen64Plus-Next";
  return SYSTEMS[si].lib;
}
static void cheat_active_path(char *out, size_t n) {
  char b[300]; base_name(c_rom, b, sizeof b);
  snprintf(out, n, DATA "/cheats/%s/%s.cht", cheat_lib(c_sys), b);
}
static void cheat_find(void) {
  char rom[300], tb[MAXTOK][24], tt[MAXTOK][24], cb[MAXTOK][24], ct[MAXTOK][24];
  float score[MAXCAND];
  ncand = 0;
  if (c_sys < 0 || c_sys >= NSYS) return;
  base_name(c_rom, rom, sizeof rom);
  int nb = tokenize(rom, 0, tb, MAXTOK), nt = tokenize(rom, 1, tt, MAXTOK);
  char dir[300]; snprintf(dir, sizeof dir, CHEAT_DB "/%s", SYSTEMS[c_sys].db);
  DIR *d = opendir(dir); struct dirent *e;
  while (nb && d && (e = readdir(d))) {
    size_t L = strlen(e->d_name);
    if (L < 5 || strcasecmp(e->d_name + L - 4, ".cht")) continue;
    char nm[300]; base_name(e->d_name, nm, sizeof nm);
    int ncb = tokenize(nm, 0, cb, MAXTOK);
    float j = overlap(tb, nb, cb, ncb, 1);
    if (j < 0.6f) continue;
    int nct = tokenize(nm, 1, ct, MAXTOK);
    float s = j * 1000 + overlap(tt, nt, ct, nct, 0) * 50;
    int at = ncand < MAXCAND ? ncand : MAXCAND - 1;
    if (ncand == MAXCAND && s <= score[at]) continue;
    while (at > 0 && score[at - 1] < s) {
      score[at] = score[at - 1]; memcpy(cand[at], cand[at - 1], sizeof cand[0]); at--;
    }
    score[at] = s; snprintf(cand[at], sizeof cand[0], "%.150s/%.240s", dir, e->d_name);
    if (ncand < MAXCAND) ncand++;
  }
  if (d) closedir(d);
}
/* Game info (game menu): year, maker, genre and players from the libretro-database
 * catalogue (xumm-cheats: gameinfo/<system>.tsv, "name year developer publisher genre
 * players", tab-separated), matched to the game the same way as the cheat lists. Read when
 * the menu opens, for that one game; a quick substring test skips most lines unparsed. */
#ifndef GAMEINFO
#define GAMEINFO "/usr/share/xumm/gameinfo"
#endif
static int gi_for = -1;
static char gi_line[200];
static const char *game_info(int g) {
  if (g == gi_for) return gi_line;
  gi_for = g; gi_line[0] = 0;
  int si = games[g].sys;
  if (si < 0 || si >= NSYS || !SYSTEMS[si].db) return gi_line;
  char path[400]; snprintf(path, sizeof path, GAMEINFO "/%s.tsv", SYSTEMS[si].db);
  FILE *f = fopen(path, "r");
  if (!f) return gi_line;
  char rom[300], tb[MAXTOK][24], tt[MAXTOK][24], cb[MAXTOK][24], ct[MAXTOK][24];
  if (!strcmp(SYSTEMS[si].sys, "arcade") || !strcmp(SYSTEMS[si].sys, "neogeo"))
    snprintf(rom, sizeof rom, "%s", games[g].title);            /* (set names: the full title) */
  else base_name(games[g].path, rom, sizeof rom);
  int nb = tokenize(rom, 0, tb, MAXTOK), nt = tokenize(rom, 1, tt, MAXTOK);
  const char *key = "";                                         /* the longest word, for the quick test */
  for (int i = 0; i < nb; i++) if (strlen(tb[i]) > strlen(key)) key = tb[i];
  if (strlen(key) < 3) key = "";
  char line[600], best[600] = ""; float bs = 0;
  while (nb && fgets(line, sizeof line, f)) {
    if (*key && !strcasestr(line, key)) continue;
    char *tab = strchr(line, '\t');
    if (!tab) continue;
    *tab = 0;
    int ncb = tokenize(line, 0, cb, MAXTOK);
    float j = overlap(tb, nb, cb, ncb, 1);
    if (j >= 0.6f) {
      int nct = tokenize(line, 1, ct, MAXTOK);
      float s = j * 1000 + overlap(tt, nt, ct, nct, 0) * 50;
      if (s > bs) { bs = s; *tab = '\t'; snprintf(best, sizeof best, "%s", line); }
    }
  }
  fclose(f);
  if (!*best) return gi_line;
  char *fld[6] = {0}; int nf = 0;
  for (char *q = best; q && nf < 6;) { fld[nf++] = q; q = strchr(q, '\t'); if (q) *q++ = 0; }
  for (int i = 0; i < nf; i++) fld[i][strcspn(fld[i], "\r\n")] = 0;
  if (nf > 4) {                                                 /* "Role-playing (RPG)" -> "Role-playing" */
    char *br = strstr(fld[4], " (");
    if (br) *br = 0;
  }
  const char *year = nf > 1 ? fld[1] : "", *maker = nf > 2 && *fld[2] ? fld[2] : nf > 3 ? fld[3] : "";
  const char *genre = nf > 4 ? fld[4] : "";
  int players = nf > 5 ? atoi(fld[5]) : 0;
  char pl[24] = "";
  if (players > 1) snprintf(pl, sizeof pl, "1\xE2\x80\x93%d players", players);
  else if (players == 1) snprintf(pl, sizeof pl, "1 player");
  const char *parts[4] = {year, maker, genre, pl};
  for (int i = 0; i < 4; i++) {
    if (!*parts[i]) continue;
    size_t L = strlen(gi_line);
    snprintf(gi_line + L, sizeof gi_line - L, "%s%s", L ? "  \xC2\xB7  " : "", parts[i]);
  }
  return gi_line;
}
static void unquote(char *v) {
  while (*v == ' ') memmove(v, v + 1, strlen(v));
  size_t L = strlen(v);
  while (L && (v[L - 1] == '\r' || v[L - 1] == '\n' || v[L - 1] == ' ')) v[--L] = 0;
  if (L >= 2 && v[0] == '"' && v[L - 1] == '"') { v[L - 1] = 0; memmove(v, v + 1, L - 1); }
}
static int cheat_load(const char *path) {
  FILE *f = fopen(path, "r");
  ncheats = 0; csel = 0;
  if (!f) return 0;
  memset(cheats, 0, sizeof cheats);
  char line[640];
  while (fgets(line, sizeof line, f)) {
    int i; char key[16]; int off = 0;
    if (sscanf(line, "cheat%d_%15[a-z] =%n", &i, key, &off) < 2 || !off || i < 0 || i >= MAXC) continue;
    char *v = line + off; unquote(v);
    if (!strcmp(key, "desc")) snprintf(cheats[i].desc, sizeof cheats[i].desc, "%s", v);
    else if (!strcmp(key, "code")) snprintf(cheats[i].code, sizeof cheats[i].code, "%s", v);
    else if (!strcmp(key, "enable")) cheats[i].on = !strcmp(v, "true");
    else continue;
    if (i + 1 > ncheats) ncheats = i + 1;
  }
  fclose(f);
  for (int i = 0; i < ncheats; i++) {                    /* entries without a name */
    if (!cheats[i].desc[0]) snprintf(cheats[i].desc, sizeof cheats[i].desc, "Cheat %d", i + 1);
    char low[100]; size_t k;
    for (k = 0; cheats[i].desc[k] && k < sizeof low - 1; k++) low[k] = (char)tolower((unsigned char)cheats[i].desc[k]);
    low[k] = 0;
    cheats[i].req = strstr(low, "must be on") || strstr(low, "master code") || strstr(low, "enable code");
    cheat_knob[i] = (float)cheats[i].on;
  }
  return ncheats;
}
static void cheat_sync_required(void) {
  int any = 0;
  for (int i = 0; i < ncheats; i++) if (!cheats[i].req) any |= cheats[i].on;
  for (int i = 0; i < ncheats; i++) if (cheats[i].req) cheats[i].on = any;
}
static void cheat_save(void) {
  if (!cdirty || c_sys < 0) return;
  cdirty = 0;
  char path[700]; cheat_active_path(path, sizeof path);
  int any = 0;
  for (int i = 0; i < ncheats; i++) any |= cheats[i].on;
  if (!any) { unlink(path); return; }                    /* nothing on: no file, no cheats */
  mkdir(DATA "/cheats", 0755);
  char dir[400]; snprintf(dir, sizeof dir, DATA "/cheats/%s", cheat_lib(c_sys));
  mkdir(dir, 0755);
  FILE *f = fopen(path, "w");
  if (!f) return;
  fprintf(f, "cheats = %d\n\n", ncheats);
  for (int i = 0; i < ncheats; i++)
    fprintf(f, "cheat%d_desc = \"%s\"\ncheat%d_code = \"%s\"\ncheat%d_enable = %s\n\n",
            i, cheats[i].desc, i, cheats[i].code, i, cheats[i].on ? "true" : "false");
  fclose(f);
}
static void cheat_open_rom(const char *rom, int si) {
  snprintf(c_rom, sizeof c_rom, "%s", rom); c_sys = si;
  cdirty = 0; ccand = -1;
  cheat_find();
  char path[700]; cheat_active_path(path, sizeof path);
  if (!cheat_load(path) && ncand) { ccand = 0; cheat_load(cand[0]); }
}
static void cheat_open(int g) { cgame = g; cheat_open_rom(games[g].path, games[g].sys); }
static int cheats_on(void) {
  int n = 0;
  for (int i = 0; i < ncheats; i++) n += cheats[i].on && !cheats[i].req;
  return n;
}

/* ---------------------------------------------------------------- helpers: run a program
 * argv is passed straight to exec (no shell), so SSIDs/passwords need no quoting. Captures
 * stdout into out (NUL-terminated), returns the exit status or -1. */
static int run_capture(char *const argv[], char *out, size_t n) {
  int fd[2];
  if (out && n) out[0] = 0;
  if (pipe(fd)) return -1;
  pid_t pid = fork();
  if (pid < 0) { close(fd[0]); close(fd[1]); return -1; }
  if (pid == 0) {
    dup2(fd[1], 1);
    int dn = open("/dev/null", O_WRONLY); if (dn >= 0) dup2(dn, 2);
    close(fd[0]); close(fd[1]);
    execvp(argv[0], argv);
    _exit(127);
  }
  close(fd[1]);
  size_t len = 0; char buf[1024]; ssize_t r;
  while ((r = read(fd[0], buf, sizeof buf)) > 0)
    if (out && len + 1 < n) {
      size_t k = (size_t)r < n - 1 - len ? (size_t)r : n - 1 - len;
      memcpy(out + len, buf, k); len += k; out[len] = 0;
    }
  close(fd[0]);
  int st = 0;
  if (waitpid(pid, &st, 0) < 0) return -1;
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* ---------------------------------------------------------------- Wi-Fi (wpa_supplicant)
 * The service (wifi.sh) runs wpa_supplicant + DHCP whenever a USB adapter is present; the
 * UI only talks to it with wpa_cli: scan, list, connect, forget. */
typedef struct { char ssid[64], flags[120]; int level, secure, saved, id, current, sae_only, wep; } Net;
#define MAXNET 32
static Net nets[MAXNET];
static int nnets, wifi_state;                 /* 0 no adapter, 1 not connected, 2 connecting, 3 online */
static char wifi_if[32], wifi_ssid[64], wifi_ip[32];
static int wifi_sel, wifi_scanning;
static Uint32 wifi_scan_at;

#ifdef PREVIEW
static const char *pv_wifi = "online";        /* preview: "none" | "off" | "online" */
static char pv_ssid[64] = "Home Wi-Fi";
#endif
static int wpa(char *out, size_t n, const char *a1, const char *a2, const char *a3, const char *a4) {
#ifdef PREVIEW
  if (!strcmp(a1, "status")) {
    if (!strcmp(pv_wifi, "online")) snprintf(out, n, "ssid=%s\nwpa_state=COMPLETED\nip_address=192.168.1.42\n", pv_ssid);
    else snprintf(out, n, "wpa_state=%s\n", !strcmp(pv_wifi, "joining") ? "4WAY_HANDSHAKE" : "DISCONNECTED");
  }
  else if (!strcmp(a1, "scan_results"))
    snprintf(out, n, "bssid / frequency / signal level / flags / ssid\n"
             "aa:bb:cc:00:00:01\t2437\t-48\t[WPA2-PSK-CCMP][ESS]\tHome Wi-Fi\n"
             "aa:bb:cc:00:00:02\t5180\t-61\t[WPA2-PSK-CCMP][ESS]\tNeighbour 5G\n"
             "aa:bb:cc:00:00:03\t2412\t-70\t[ESS]\tCafe Guest\n"
             "aa:bb:cc:00:00:04\t2462\t-79\t[WPA2-PSK-CCMP][WPS][ESS]\tDIRECT-printer\n"
             "aa:bb:cc:00:00:05\t2412\t-86\t[WPA3-SAE-CCMP][ESS]\tSmith family\n");
  else if (!strcmp(a1, "list_networks"))
    snprintf(out, n, "network id / ssid / bssid / flags\n0\tHome Wi-Fi\tany\t%s\n",
             !strcmp(pv_wifi, "online") && !strcmp(pv_ssid, "Home Wi-Fi") ? "[CURRENT]" :
             !strcmp(pv_wifi, "joining") ? "[TEMP-DISABLED]" : "");   /* (wrong password) */
  else snprintf(out, n, "OK\n");
  (void)a2; (void)a3; (void)a4;
  return 0;
#else
  char *argv[10] = {"wpa_cli", "-p", "/run/wpa_supplicant", "-i", wifi_if, (char *)a1,
                    (char *)a2, (char *)a3, (char *)a4, NULL};
  return run_capture(argv, out, n);
#endif
}
static int wifi_find_iface(void) {
#ifdef PREVIEW
  snprintf(wifi_if, sizeof wifi_if, "wlan0");
  return strcmp(pv_wifi, "none") != 0;
#else
  DIR *d = opendir("/sys/class/net"); struct dirent *e; int ok = 0;
  while (d && (e = readdir(d)) && !ok)
    if (!strncmp(e->d_name, "wlan", 4) || !strncmp(e->d_name, "wlx", 3)) {
      snprintf(wifi_if, sizeof wifi_if, "%s", e->d_name); ok = 1;
    }
  if (d) closedir(d);
  return ok && !access("/run/wpa_supplicant", F_OK);
#endif
}
/* wpa_cli prints SSIDs printf-escaped (\xNN, \\, \") */
static void ssid_unescape(const char *in, char *out, size_t n) {
  size_t j = 0;
  for (const char *p = in; *p && j + 1 < n; p++) {
    if (*p == '\\' && p[1] == 'x' && isxdigit((unsigned char)p[2]) && isxdigit((unsigned char)p[3])) {
      char h[3] = {p[2], p[3], 0}; out[j++] = (char)strtol(h, NULL, 16); p += 3;
    } else if (*p == '\\' && p[1]) out[j++] = *++p;
    else out[j++] = *p;
  }
  out[j] = 0;
}
static char wifi_wpa_st[48];                  /* wpa_supplicant's own state (COMPLETED = key accepted) */
static void wifi_poll_status(void) {
  if (!wifi_find_iface()) { wifi_state = 0; wifi_ssid[0] = wifi_ip[0] = 0; return; }
  char out[2048], *l, *save = NULL;
  if (wpa(out, sizeof out, "status", NULL, NULL, NULL)) { wifi_state = 0; return; }
  char st[48] = "", ssid[64] = "", ip[32] = "";
  for (l = strtok_r(out, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
    if (!strncmp(l, "wpa_state=", 10)) snprintf(st, sizeof st, "%s", l + 10);
    else if (!strncmp(l, "ssid=", 5)) ssid_unescape(l + 5, ssid, sizeof ssid);
    else if (!strncmp(l, "ip_address=", 11)) snprintf(ip, sizeof ip, "%s", l + 11);
  }
  snprintf(wifi_ssid, sizeof wifi_ssid, "%s", ssid);
  snprintf(wifi_ip, sizeof wifi_ip, "%s", ip);
  snprintf(wifi_wpa_st, sizeof wifi_wpa_st, "%s", st);
  if (!strcmp(st, "COMPLETED") && *ip) wifi_state = 3;
  else if (!strcmp(st, "COMPLETED") || strstr(st, "ASSOC") || strstr(st, "HANDSHAKE") || strstr(st, "AUTH"))
    wifi_state = 2;
  else wifi_state = 1;
}
static int net_cmp(const void *a, const void *b) {
  const Net *x = a, *y = b;
  if (x->current != y->current) return y->current - x->current;
  if ((x->id >= 0) != (y->id >= 0)) return (y->id >= 0) - (x->id >= 0);
  return y->level - x->level;
}
static void wifi_read_networks(void) {
  char out[8192], *l, *save = NULL;
  Net found[MAXNET]; int nf = 0;
  if (!wpa(out, sizeof out, "scan_results", NULL, NULL, NULL)) {
    for (l = strtok_r(out, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
      char *f[5] = {0}; int k = 0;
      for (char *p = l; k < 5; ) { f[k++] = p; p = strchr(p, '\t'); if (!p) break; *p++ = 0; }
      if (k < 5 || !*f[4]) continue;                  /* header line / hidden network */
      char ssid[64]; ssid_unescape(f[4], ssid, sizeof ssid);
      int lvl = atoi(f[2]), dup = -1;
      for (int i = 0; i < nf; i++) if (!strcmp(found[i].ssid, ssid)) dup = i;
      if (dup >= 0) { if (lvl > found[dup].level) found[dup].level = lvl; continue; }
      if (nf == MAXNET) continue;
      Net *n = &found[nf++]; memset(n, 0, sizeof *n);
      snprintf(n->ssid, sizeof n->ssid, "%s", ssid);
      n->level = lvl; n->id = -1;
      n->secure = strstr(f[3], "WPA") || strstr(f[3], "WEP") || strstr(f[3], "SAE") || strstr(f[3], "RSN");
      /* WPA3-only (SAE without PSK) and old WEP networks need their own settings; WPA2 and
       * WPA2/WPA3 "transition" networks are joined with WPA2, which every USB dongle can do */
      n->sae_only = strstr(f[3], "SAE") && !strstr(f[3], "PSK");
      n->wep = strstr(f[3], "WEP") && !strstr(f[3], "WPA") && !strstr(f[3], "RSN");
      snprintf(n->flags, sizeof n->flags, "%s %s MHz %d dBm", f[3], f[1], lvl);
    }
  }
  save = NULL;
  if (!wpa(out, sizeof out, "list_networks", NULL, NULL, NULL))
    for (l = strtok_r(out, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
      char *f[4] = {0}; int k = 0;
      for (char *p = l; k < 4; ) { f[k++] = p; p = strchr(p, '\t'); if (!p) break; *p++ = 0; }
      if (k < 2 || !isdigit((unsigned char)f[0][0])) continue;
      char ssid[64]; ssid_unescape(f[1], ssid, sizeof ssid);
      for (int i = 0; i < nf; i++)
        if (!strcmp(found[i].ssid, ssid)) {
          found[i].id = atoi(f[0]); found[i].saved = 1;
          found[i].current = k > 3 && strstr(f[3], "CURRENT") && wifi_state >= 2;
        }
    }
  qsort(found, nf, sizeof found[0], net_cmp);
  char keep[64]; snprintf(keep, sizeof keep, "%s", wifi_sel < nnets ? nets[wifi_sel].ssid : "");
  memcpy(nets, found, sizeof found[0] * nf); nnets = nf;
  wifi_sel = 0;                                       /* keep the cursor on the same network */
  for (int i = 0; i < nnets; i++) if (!strcmp(nets[i].ssid, keep)) wifi_sel = i;
}
static void wifi_scan(void) {
  char out[64];
  wpa(out, sizeof out, "scan", NULL, NULL, NULL);
  wifi_scanning = 1; wifi_scan_at = now_ms() ? now_ms() : 1;
}
/* connect: a saved network is just selected; a new one is added (SSID as hex, so any byte
 * is safe), tried, and only saved once it actually connects */
static int wifi_new_id = -1;
/* every step of joining a network, for "it won't connect" reports: mochi/logs/wifi-connect.log */
static void wlog(const char *fmt, ...) {
  FILE *f = fopen(DATA "/logs/wifi-connect.log", "a");
  if (!f) return;
  time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
  fprintf(f, "%02d:%02d:%02d ", tm.tm_hour, tm.tm_min, tm.tm_sec);
  va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
  fputc('\n', f);
  fclose(f);
}
static int wset(const char *id, const char *key, const char *val, int secret) {   /* set_network + log */
  char out[128];
  wpa(out, sizeof out, "set_network", id, key, val);
  out[strcspn(out, "\r\n")] = 0;
  wlog("  set_network %s %s = %s -> %s", id, key, secret ? "(hidden)" : val, out);
  return !strncmp(out, "OK", 2);
}
static void wifi_connect(const Net *n, const char *psk) {
  char out[256], id[16], hex[140], q[200];
  {                                                    /* which adapter and driver, for the log */
    char lk[300] = "", drv[300]; snprintf(lk, sizeof lk, "/sys/class/net/%s/device/driver", wifi_if);
    ssize_t k = readlink(lk, drv, sizeof drv - 1); if (k < 0) k = 0; drv[k] = 0;
    const char *dn = strrchr(drv, '/');
    wlog("join \"%s\" on %s (driver %s): %s%s%s", n->ssid, wifi_if, dn ? dn + 1 : "?", n->flags,
         n->id >= 0 ? ", saved network" : "", psk && *psk ? ", password typed" : "");
  }
  if (n->id >= 0) {
    snprintf(id, sizeof id, "%d", n->id);
    wpa(out, sizeof out, "enable_network", id, NULL, NULL);
    wpa(out, sizeof out, "select_network", id, NULL, NULL);
    wifi_new_id = -1;
    return;
  }
  wpa(out, sizeof out, "add_network", NULL, NULL, NULL);
  int nid = atoi(out);
  snprintf(id, sizeof id, "%d", nid);
  wlog("  add_network -> %d", nid);
  size_t j = 0;
  for (const unsigned char *p = (const unsigned char *)n->ssid; *p && j + 3 < sizeof hex; p++) j += sprintf(hex + j, "%02x", *p);
  wset(id, "ssid", hex, 0);
  wset(id, "scan_ssid", "1", 0);                     /* ask for it by name (also finds hidden ones) */
  int hex64 = psk && strlen(psk) == 64;               /* a raw 64-hex-digit key, not a passphrase */
  for (int i = 0; hex64 && i < 64; i++) hex64 = isxdigit((unsigned char)psk[i]) != 0;
  if (n->secure && psk && *psk && n->wep) {           /* old WEP: the key as typed (5 or 13 characters) */
    snprintf(q, sizeof q, "\"%s\"", psk);
    wset(id, "key_mgmt", "NONE", 0);
    wset(id, "wep_key0", q, 1);
    wset(id, "wep_tx_keyidx", "0", 0);
    wset(id, "auth_alg", "OPEN SHARED", 0);
  } else if (n->secure && psk && *psk && n->sae_only) {   /* WPA3-only network */
    snprintf(q, sizeof q, "\"%s\"", psk);
    wset(id, "key_mgmt", "SAE", 0);
    wset(id, "sae_password", q, 1);
    wset(id, "ieee80211w", "2", 0);
  } else if (n->secure && psk && *psk) {
    /* plain WPA2-PSK, the one thing every USB dongle and router agree on (also used for
     * WPA2/WPA3 transition routers): no SAE, no SHA256 key variant, no management-frame
     * protection - any of those made some dongles never finish joining */
    if (hex64) snprintf(q, sizeof q, "%s", psk); else snprintf(q, sizeof q, "\"%s\"", psk);
    wset(id, "psk", q, 1);
    wset(id, "key_mgmt", "WPA-PSK", 0);
    wset(id, "proto", "RSN WPA", 0);
  } else wset(id, "key_mgmt", "NONE", 0);
  wpa(out, sizeof out, "enable_network", id, NULL, NULL);
  wpa(out, sizeof out, "select_network", id, NULL, NULL);
  wifi_new_id = nid;
#ifdef PREVIEW
  snprintf(pv_ssid, sizeof pv_ssid, "%s", n->ssid);
  pv_wifi = psk && psk[0] == 'q' ? "joining" : "online";     /* preview: "q..." = wrong password */
#endif
}
static void wifi_connected_ok(void) {         /* remember it; let the others auto-connect again */
  char out[64];
  wpa(out, sizeof out, "enable_network", "all", NULL, NULL);
  wpa(out, sizeof out, "save_config", NULL, NULL, NULL);
  wifi_new_id = -1;
}
/* wpa_supplicant marks a network TEMP-DISABLED after failed key exchanges (wrong password) */
static int wifi_temp_disabled(int nid) {
  char out[4096], *l, *save = NULL;
  if (nid < 0 || wpa(out, sizeof out, "list_networks", NULL, NULL, NULL)) return 0;
  for (l = strtok_r(out, "\n", &save); l; l = strtok_r(NULL, "\n", &save))
    if (isdigit((unsigned char)l[0]) && atoi(l) == nid) return strstr(l, "TEMP-DISABLED") != NULL;
  return 0;
}
static void wifi_dhcp_now(void) {              /* the key works: ask for an address right away */
#ifndef PREVIEW
  FILE *f = fopen("/run/udhcpc.pid", "r"); int pid = 0;
  if (f) { if (fscanf(f, "%d", &pid) != 1) pid = 0; fclose(f); }
  if (pid > 1) kill(pid, SIGUSR1);             /* busybox udhcpc: SIGUSR1 = renew now */
#endif
}
static void wifi_connect_failed(void) {       /* wrong password: don't keep the bad entry */
  char out[64], id[16];
  if (wifi_new_id >= 0) {
    snprintf(id, sizeof id, "%d", wifi_new_id);
    wpa(out, sizeof out, "remove_network", id, NULL, NULL);
  }
  wpa(out, sizeof out, "enable_network", "all", NULL, NULL);
  wifi_new_id = -1;
}
static void wifi_forget(const Net *n) {
  char out[64], id[16];
  if (n->id < 0) return;
  snprintf(id, sizeof id, "%d", n->id);
  wpa(out, sizeof out, "remove_network", id, NULL, NULL);
  wpa(out, sizeof out, "save_config", NULL, NULL, NULL);
}

/* ---------------------------------------------------------------- game covers
 * Box art from libretro-thumbnails (GitHub, one repo per system, Named_Boxarts/<name>.png,
 * named after No-Intro/Redump). The repo's file list is cached on the card
 * (covers/.index/<system>.txt); a ROM is matched exactly (after libretro's filename rules)
 * or by the same fuzzy title score as cheats. Covers are shrunk to 256 px and kept as
 * covers/<rom name>.png. Runs in a background thread; the UI only reads the counters. */
#define COVER_DIR DATA "/covers"
static SDL_atomic_t cov_busy, cov_total, cov_done, cov_found, cov_phase, cov_newseq, cov_sys;
static int cov_new[8];                        /* ring of games whose cover just arrived */
static int cov_force;
static unsigned char cov_have[MAXG];          /* main thread: cover file exists */
static char cov_err[96];
enum { CP_IDLE, CP_CLOCK, CP_INDEX, CP_DOWNLOAD, CP_DONE, CP_ERROR };

static void cover_path(int g, char *out, size_t n) {
  if (!strcmp(SYSTEMS[games[g].sys].sys, "pico8")) { snprintf(out, n, "%s", games[g].path); return; }  /* the cart is a picture */
  char b[300]; base_name(games[g].path, b, sizeof b);
  snprintf(out, n, COVER_DIR "/%s.png", b);
}
static void cov_scan_have(void) {
  for (int i = 0; i < ngames; i++) { char p[400]; cover_path(i, p, sizeof p); cov_have[i] = !access(p, F_OK); }
}
static int cov_count(void) { int n = 0; for (int i = 0; i < ngames; i++) n += cov_have[i]; return n; }
/* libretro thumbnail names: these characters become '_' */
static void thumb_name(const char *in, char *out, size_t n) {
  size_t j = 0;
  for (const char *p = in; *p && j + 1 < n; p++) out[j++] = strchr("&*/:`<>?\\|\"", *p) ? '_' : *p;
  out[j] = 0;
}
static void url_encode(const char *in, char *out, size_t n) {
  size_t j = 0;
  for (const unsigned char *p = (const unsigned char *)in; *p && j + 4 < n; p++)
    if (isalnum(*p) || strchr("-_.~", *p)) out[j++] = (char)*p;
    else j += sprintf(out + j, "%%%02X", *p);
  out[j] = 0;
}
static void repo_name(int s, char *out, size_t n) {   /* "Nintendo - Game Boy" -> Nintendo_-_Game_Boy */
  snprintf(out, n, "%s", SYSTEMS[s].db);
  for (char *p = out; *p; p++) if (*p == ' ') *p = '_';
}
static int curl_get(const char *url, const char *file) {
  char *argv[] = {"curl", "-fsSL", "--retry", "2", "--connect-timeout", "10", "--max-time", "60",
                  "-A", "Mochi", "-o", (char *)file, (char *)url, NULL};
  return run_capture(argv, NULL, 0);
}
/* first "sha" after "name": "Named_Boxarts" in a GitHub contents listing */
static int json_named_sha(const char *file, char *sha, size_t n) {
  FILE *f = fopen(file, "r"); if (!f) return 0;
  static char buf[1 << 16]; size_t len = fread(buf, 1, sizeof buf - 1, f); buf[len] = 0; fclose(f);
  char *p = strstr(buf, "\"Named_Boxarts\""); if (!p) return 0;
  p = strstr(p, "\"sha\""); if (!p) return 0;
  p = strchr(p + 5, '"'); if (!p) return 0;
  char *e = strchr(++p, '"'); if (!e || (size_t)(e - p) >= n) return 0;
  snprintf(sha, n, "%.*s", (int)(e - p), p);
  return 1;
}
/* every "path": "<name>.png" of a git tree listing -> index file, one name per line */
static int json_tree_to_index(const char *file, const char *index) {
  FILE *f = fopen(file, "r"), *o = NULL; if (!f) return 0;
  char tmp[400]; snprintf(tmp, sizeof tmp, "%s.tmp", index);
  if (!(o = fopen(tmp, "w"))) { fclose(f); return 0; }
  int c, n = 0; const char *key = "\"path\":"; size_t k = 0, kl = strlen(key);
  char name[400]; size_t nl = 0; int in = 0;
  while ((c = fgetc(f)) != EOF) {
    if (in == 2) {                                   /* after "path": -> spaces, then the value */
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
      in = c == '"'; nl = 0;
      continue;
    }
    if (in) {
      if (c == '\\') { int d = fgetc(f); if (d == EOF) break; if (nl + 1 < sizeof name) name[nl++] = (char)d; continue; }
      if (c == '"') {
        name[nl] = 0; in = 0;
        if (nl > 4 && !strcmp(name + nl - 4, ".png")) { name[nl - 4] = 0; fprintf(o, "%s\n", name); n++; }
        continue;
      }
      if (nl + 1 < sizeof name) name[nl++] = (char)c;
      continue;
    }
    if (c == key[k]) { if (++k == kl) { in = 2; k = 0; } }
    else k = c == key[0] ? 1 : 0;
  }
  fclose(f); fclose(o);
  if (n == 0) { unlink(tmp); return 0; }
  return rename(tmp, index) == 0;
}
static int cov_index(int s, char *index, size_t n) {
  char repo[200]; repo_name(s, repo, sizeof repo);
  snprintf(index, n, COVER_DIR "/.index/%s.txt", repo);
  struct stat st;
  if (!stat(index, &st) && (!clock_ok() || time(NULL) - st.st_mtime < 30 * 86400)) return 1;
  char url[400], sha[64];
  snprintf(url, sizeof url, "https://api.github.com/repos/libretro-thumbnails/%s/contents/", repo);
  int rc = curl_get(url, "/tmp/xumm-contents.json");
  if (rc || !json_named_sha("/tmp/xumm-contents.json", sha, sizeof sha)) {
    if (rc != 22) snprintf(cov_err, sizeof cov_err, "Couldn't reach the cover library");  /* 22 = no such system there */
    return !stat(index, &st);                          /* an old list still works */
  }
  snprintf(url, sizeof url, "https://api.github.com/repos/libretro-thumbnails/%s/git/trees/%s", repo, sha);
  int ok = !curl_get(url, "/tmp/xumm-tree.json") && json_tree_to_index("/tmp/xumm-tree.json", index);
  unlink("/tmp/xumm-contents.json"); unlink("/tmp/xumm-tree.json");
  return ok || !stat(index, &st);
}
/* title (before the first bracket group) as bare lowercase letters/digits, "!" read as "i"
 * ("Robo Ac!d" == "robo acid"), "&" as "and" */
static void compact_title(const char *s, char *out, size_t n) {
  size_t j = 0;
  for (const unsigned char *p = (const unsigned char *)s; *p && *p != '(' && *p != '[' && j + 4 < n; p++)
    if (isalnum(*p)) out[j++] = (char)tolower(*p);
    else if (*p == '!') out[j++] = 'i';
    else if (*p == '&') { memcpy(out + j, "and", 3); j += 3; }
  out[j] = 0;
}
/* best index entry for ROM name: exact (libretro rules), else same compact title, else
 * fuzzy title score >= 0.6; the region/revision words break ties */
static int cov_match(const char *rom, const char *index, char *out, size_t n) {
  FILE *f = fopen(index, "r"); if (!f) return 0;
  char want[300], line[400], best[400] = "", tb[MAXTOK][24], tt[MAXTOK][24], cb[MAXTOK][24], ct[MAXTOK][24];
  char kr[300], kl[400];
  thumb_name(rom, want, sizeof want);
  compact_title(rom, kr, sizeof kr);
  int nb = tokenize(rom, 0, tb, MAXTOK), nt = tokenize(rom, 1, tt, MAXTOK);
  float bs = 0;
  while (fgets(line, sizeof line, f)) {
    line[strcspn(line, "\n")] = 0;
    if (!strcmp(line, want)) { snprintf(best, sizeof best, "%s", line); bs = 1e9f; break; }
    if (!nb) continue;
    int ncb = tokenize(line, 0, cb, MAXTOK);
    float j = overlap(tb, nb, cb, ncb, 1);
    if (j < 0.6f) {
      compact_title(line, kl, sizeof kl);
      if (!*kr || strcmp(kr, kl)) continue;
      j = 1;                                         /* same title, different punctuation */
    }
    int nct = tokenize(line, 1, ct, MAXTOK);
    float s = j * 1000 + overlap(tt, nt, ct, nct, 0) * 50;
    if (s > bs) { bs = s; snprintf(best, sizeof best, "%s", line); }
  }
  fclose(f);
  if (!*best) return 0;
  snprintf(out, n, "%s", best);
  return 1;
}
/* area-average downscale (ARGB8888): sharp, no aliasing; also makes the tiny blur source */
static SDL_Surface *shrink(SDL_Surface *src, int w, int h) {
  SDL_Surface *s = SDL_ConvertSurfaceFormat(src, SDL_PIXELFORMAT_ARGB8888, 0);
  SDL_Surface *d = s ? SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888) : NULL;
  if (!d) { if (s) SDL_FreeSurface(s); return NULL; }
  for (int y = 0; y < h; y++) {
    int y0 = y * s->h / h, y1 = (y + 1) * s->h / h; if (y1 <= y0) y1 = y0 + 1;
    for (int x = 0; x < w; x++) {
      int x0 = x * s->w / w, x1 = (x + 1) * s->w / w; if (x1 <= x0) x1 = x0 + 1;
      unsigned long a = 0, r = 0, g = 0, b = 0, cnt = 0;
      for (int yy = y0; yy < y1; yy++) {
        const Uint32 *row = (const Uint32 *)((const Uint8 *)s->pixels + yy * s->pitch);
        for (int xx = x0; xx < x1; xx++) {
          Uint32 p = row[xx];
          a += p >> 24; r += p >> 16 & 255; g += p >> 8 & 255; b += p & 255; cnt++;
        }
      }
      ((Uint32 *)((Uint8 *)d->pixels + y * d->pitch))[x] =
        (Uint32)(a / cnt) << 24 | (Uint32)(r / cnt) << 16 | (Uint32)(g / cnt) << 8 | (Uint32)(b / cnt);
    }
  }
  SDL_FreeSurface(s);
  return d;
}
static int cov_missing(const char *rom) {     /* already looked for, nothing in the library */
  FILE *f = fopen(COVER_DIR "/.missing.txt", "r"); char line[400]; int hit = 0;
  while (f && !hit && fgets(line, sizeof line, f)) { line[strcspn(line, "\n")] = 0; hit = !strcmp(line, rom); }
  if (f) fclose(f);
  return hit;
}
static int cov_worker(void *arg) {
  (void)arg;
  mkdir(COVER_DIR, 0755); mkdir(COVER_DIR "/.index", 0755);
  cov_err[0] = 0;
  int need[MAXG], nn = 0;
  for (int i = 0; i < ngames; i++) {
    char p[400], b[300]; cover_path(i, p, sizeof p); base_name(games[i].path, b, sizeof b);
    if (access(p, F_OK) && (cov_force || !cov_missing(b)) && strcmp(SYSTEMS[games[i].sys].sys, "pico8")) need[nn++] = i;
  }
  SDL_AtomicSet(&cov_total, nn); SDL_AtomicSet(&cov_done, 0); SDL_AtomicSet(&cov_found, 0);
  if (nn && !clock_ok()) {                         /* TLS needs a real date */
    SDL_AtomicSet(&cov_phase, CP_CLOCK);
    char *argv[] = {"/usr/share/xumm/wifi.sh", "time", NULL};
    run_capture(argv, NULL, 0);
  }
  FILE *miss = NULL;
  for (int s = 0; s < NSYS && nn; s++) {
    int any = 0;
    for (int k = 0; k < nn; k++) any |= games[need[k]].sys == s;
    if (!any) continue;
    SDL_AtomicSet(&cov_sys, s);
    SDL_AtomicSet(&cov_phase, CP_INDEX);
    char index[400];
    int have_index = cov_index(s, index, sizeof index);
    SDL_AtomicSet(&cov_phase, CP_DOWNLOAD);
    char repo[200]; repo_name(s, repo, sizeof repo);
    for (int k = 0; k < nn; k++) {
      int g = need[k];
      if (games[g].sys != s) continue;
      char rom[300], name[400], enc[1200], url[1500], dst[400];
      base_name(games[g].path, rom, sizeof rom);
      int got = 0;
      /* arcade sets are matched by their full title ("sf2" -> "Street Fighter II - ...") */
      if (have_index && cov_match(games[g].dbname ? games[g].dbname : rom, index, name, sizeof name)) {
        url_encode(name, enc, sizeof enc);
        snprintf(url, sizeof url, "https://raw.githubusercontent.com/libretro-thumbnails/%s/master/Named_Boxarts/%s.png", repo, enc);
        if (!curl_get(url, "/tmp/xumm-cover.png")) {
          SDL_Surface *sf = IMG_Load("/tmp/xumm-cover.png");
          if (sf) {
            int m = sf->w > sf->h ? sf->w : sf->h, w = sf->w, h = sf->h;
            if (m > 256) { w = sf->w * 256 / m; h = sf->h * 256 / m; }
            SDL_Surface *sm = shrink(sf, w > 0 ? w : 1, h > 0 ? h : 1);
            cover_path(g, dst, sizeof dst);
            char tmp[420]; snprintf(tmp, sizeof tmp, "%s.part", dst);  /* never a half-written cover */
            if (sm && IMG_SavePNG(sm, tmp) == 0 && rename(tmp, dst) == 0) got = 1;
            else unlink(tmp);
            if (sm) SDL_FreeSurface(sm);
            SDL_FreeSurface(sf);
          }
        }
        unlink("/tmp/xumm-cover.png");
      }
      if (got) {
        int q = SDL_AtomicAdd(&cov_found, 1);
        cov_new[q % 8] = g;
        SDL_AtomicIncRef(&cov_newseq);
      } else if (have_index) {
        if (!miss) miss = fopen(COVER_DIR "/.missing.txt", "a");
        if (miss && !cov_missing(rom)) { fprintf(miss, "%s\n", rom); fflush(miss); }
      }
      SDL_AtomicAdd(&cov_done, 1);
    }
  }
  if (miss) fclose(miss);
  sync();
  SDL_AtomicSet(&cov_phase, *cov_err && !SDL_AtomicGet(&cov_found) ? CP_ERROR : CP_DONE);
  SDL_AtomicSet(&cov_busy, 0);
  return 0;
}
static void covers_start(int force) {
#ifdef PREVIEW
  if (!getenv("XUMM_NET")) return;            /* preview: real downloads only when asked */
#endif
  if (SDL_AtomicGet(&cov_busy)) return;
  if (force) unlink(COVER_DIR "/.missing.txt");
  cov_force = force;
  SDL_AtomicSet(&cov_busy, 1);
  SDL_AtomicSet(&cov_phase, CP_CLOCK);
  SDL_Thread *t = SDL_CreateThread(cov_worker, "covers", NULL);
  if (t) SDL_DetachThread(t); else SDL_AtomicSet(&cov_busy, 0);
}

/* ---------------------------------------------------------------- screens */
enum { HOME, ALL, POWER, SETTINGS, CHEATS, WELCOME, WIFI, KEYB, COVERS, GAMEMENU, SAVES, ACHIEV, WEB, CLOCK, ABOUT, ALBUM,
       HIDE, HELP, RESETP, MUSIC, STICKS, UPDATE, PLAYTIME };
static int screen = HOME, hsel, hrow, bsel, asel, afilter, psel, ssel, unlocked, wpage;
/* Settings is on Home unless kids mode is on (then: hold SELECT+START for 3 s) */
#define SETTINGS_SHOWN (unlocked || !set_kids)
/* Home's round buttons: 0 All games, 1 Album, 2 Settings (hidden in kids mode), 3 Power */
#define BTN_SETTINGS_POS 3                     /* where the unlock combo puts the focus */
static int home_btns(int *ids) {
  int n = 0;
  ids[n++] = 0; ids[n++] = 1; ids[n++] = 2;
  if (SETTINGS_SHOWN) ids[n++] = 3;
  ids[n++] = 4;
  return n;
}
static const char *POWER_ITEMS[] = {"Power off", "Restart", "Cancel"};

/* animation state */
static float a_cam, a_grow[MAXG], a_hring = 1, a_bring, a_bx, a_title = 1;
static float a_ax, a_ay, a_scroll, a_chip, a_sy, a_cy, a_cscroll, a_py, a_modal;
/* screen changes: the old screen (a snapshot) slides away and fades while the new one
 * springs in from the side - from the right when going deeper, from the left going back */
static SDL_Texture *t_canvas, *t_scene, *t_prev;
static int tr_dir;
static float tr_t = 1, tr_v;
static void start_transition(int dir) {
  if (!t_prev || !t_canvas) return;
  SDL_SetRenderTarget(R, t_prev);
  SDL_RenderCopy(R, t_canvas, NULL, NULL);
  tr_dir = dir; tr_t = 0; tr_v = 0;
}
static Uint32 combo_since;
static float a_unlock;

#define HT 132                   /* home tile, normal */
#define HTS 176                  /* home tile, selected */
#define HGAP 18
#define HBASE 252                /* bottom edge of the home tiles */
#define BY 372                   /* centre line of the round home buttons */

static void draw_home(void) {
  time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
  const char *greet = tm.tm_year + 1900 < 2024 ? "Welcome back" : tm.tm_hour < 5 ? "Good night" :
                      tm.tm_hour < 12 ? "Good morning" : tm.tm_hour < 18 ? "Good afternoon" : "Good evening";
  char top[96];
  int left = limit_left();
  if (left > 0) snprintf(top, sizeof top, "%s  \xC2\xB7  %d min to play today", greet, (left + 59) / 60);
  else snprintf(top, sizeof top, "%s", greet);
  topbar(top);
  if (!norder) {                                         /* empty state */
    rrect(LW / 2 - 44, 92, 88, 88, 22, C_CARD, 255);
    rrect(LW / 2 - 4, 112, 8, 48, 4, C_RING, 255);
    rrect(LW / 2 - 24, 132, 48, 8, 4, C_RING, 255);
    text(fBig, "No games yet", LW / 2, 204, C_TEXT, 1);
    text(fBodyR, "Copy games into the \"games\" folder on the", LW / 2, 244, C_MUTED, 1);
    text(fBodyR, "SD card, then put it back in.", LW / 2, 266, C_MUTED, 1);
  } else {
    int first = hsel >= 1 ? hsel - 1 : 0;
    a_cam = ease(a_cam, (float)first * (HT + HGAP), 16);
    float x = 24 - a_cam;
    for (int i = 0; i < norder && x < LW + 20; i++) {
      a_grow[i] = ease(a_grow[i], i == hsel ? 1.0f : 0.0f, 18);
      int sz = (int)lroundf(HT + (HTS - HT) * a_grow[i]);
      if (x + sz > -40) {
        if (i == hsel) focus_ring((int)lroundf(x), HBASE - sz, sz, sz, 18, a_hring);
        tile(order[i], (int)lroundf(x), HBASE - sz, sz, a_grow[i] > 0.5f);
      }
      x += sz + HGAP;
    }
    Game *g = &games[order[hsel]];
    a_title = ease(a_title, 1, 14);
    g_alpha = (int)(255 * a_title);
    int dy = (int)lroundf((1 - a_title) * 6);
    text_fit(fBig, g->title, 24, HBASE + 18 + dy, C_TEXT, LW - 48, 0);
    const System *s = &SYSTEMS[g->sys];
    int pw = text_w(fSmall, s->label) + 20;
    rrect(24, HBASE + 56 + dy, pw, 22, 11, s->color, 255);
    text(fSmall, s->label, 24 + pw / 2, HBASE + 59 + dy, 0xFFFFFF, 1);
    char info[128] = "", d[32];
    if (hsel < nrecent) snprintf(info, sizeof info, "%s", hsel == 0 && sys_states(games[order[hsel]].sys) ?
                                 "Continue where you left off" : "Recently played");
    if (play_secs[order[hsel]] >= 60) {
      fmt_duration(play_secs[order[hsel]], d, sizeof d);
      size_t l = strlen(info);
      snprintf(info + l, sizeof info - l, "%sPlayed %s", l ? "  \xC2\xB7  " : "", d);
    }
    if (*info) text_fit(fSmall, info, 24 + pw + 12, HBASE + 59 + dy, C_MUTED, LW - 72 - pw, 0);
    g_alpha = 255;
  }
  /* round buttons */
  const char *lab[5] = {"All games", "Album", "Music", "Settings", "Power"};
  int ids[5], n = home_btns(ids);
  if (bsel >= n) bsel = n - 1;
  a_hring = ease(a_hring, hrow == 0 ? 1.0f : 0.0f, 16);
  a_bring = ease(a_bring, hrow == 1 ? 1.0f : 0.0f, 16);
  int bx0 = LW / 2 - (n - 1) * 47;
  a_bx = ease(a_bx, (float)(bx0 + bsel * 94), 20);
  if (a_bring > 0.01f) focus_ring((int)lroundf(a_bx) - 27, BY - 27, 54, 54, 27, a_bring);
  for (int k = 0; k < n; k++) {
    int cx = bx0 + k * 94, sel = hrow == 1 && bsel == k;
    Uint32 bc = sel ? mix(C_CARD, C_TEXT, 0.08f) : C_CARD;
    if (!sel) shadow(cx - 27, BY - 27, 54, 54, 27, 50);
    disc(cx, BY, 27, bc, 255);
    Uint32 ic = sel ? C_RING : C_TEXT;
    if (ids[k] == 0) icon_grid(cx, BY, ic);
    else if (ids[k] == 1) icon_album(cx, BY, ic, bc);
    else if (ids[k] == 2) icon_note(cx, BY, ic);
    else if (ids[k] == 3) icon_gear(cx, BY, ic, bc);
    else icon_power(cx, BY, ic, bc);
    text(fSmall, lab[ids[k]], cx, BY + 34, sel ? C_TEXT : C_MUTED, 1);
  }
  if (norder && hrow == 0) {
    static const char *const kv[] = {"A", "Play", "Y", "Favourite", "X", "Options"};
    static const char *const kvu[] = {"A", "Play", "Y", "Unfavourite", "X", "Options"};
    static const char *const kvk[] = {"A", "Play"};
    if (set_kids && !unlocked) hints(NULL, kvk, 1);
    else hints(NULL, fav[order[hsel]] ? kvu : kv, 3);
  }
}

/* kids mode, daily limit used up: a calm full-screen card instead of the games */
static void draw_timesup(void) {
  topbar("");
  int cx = LW / 2;
  disc(cx, 150, 58, C_CARD, 255);
  disc(cx - 4, 152, 30, C_RING, 255);             /* crescent moon: the cut-out stays inside the card */
  disc(cx + 10, 142, 26, C_CARD, 255);
  icon_star(cx + 24.0f, 168, 6, C_RING, 255);
  icon_star(cx + 32.0f, 130, 4, C_RING, 190);
  if (bed_left() == 0) {                           /* bedtime (Settings > Bedtime) */
    struct tm wt = {0}; wt.tm_hour = WAKE_MIN / 60; wt.tm_min = WAKE_MIN % 60;
    char w[16], l[96]; fmt_clock(&wt, w, sizeof w);
    snprintf(l, sizeof l, "Games open again at %s in the morning.", w);
    text(fBig, "Time for bed", cx, 222, C_TEXT, 1);
    text(fBodyR, l, cx, 262, C_MUTED, 1);
  } else {
    text(fBig, "That's all for today", cx, 222, C_TEXT, 1);
    text(fBodyR, "Play time is used up. Games open again tomorrow.", cx, 262, C_MUTED, 1);
  }
  static const char *const kv[] = {"POWER", "Sleep"};
  hints(NULL, kv, 1);
}

/* filter chips: 0 = All, FAVK = Favourites, k = SYSTEMS[k - 1]; shown in chip_seq order */
#define FAVK (NSYS + 1)
/* search (All games, START): every word typed must appear in the name; case, spaces,
 * punctuation and accents don't matter ("castle quest" finds "The Castle: A Quest
 * for Two", "cafe" also finds "Café") */
static char search_q[64];
static void norm_alnum(const char *s, char *out, size_t n) {
  static const char lat[] = "aaaaaaaceeeeiiiidnooooo ouuuuy y";        /* U+00C0..U+00DF / U+00E0..U+00FF */
  size_t j = 0;
  for (const unsigned char *p = (const unsigned char *)s; *p && j + 1 < n; p++) {
    if (*p < 0x80) { if (isalnum(*p)) out[j++] = (char)tolower(*p); }
    else if (*p == 0xC3 && p[1] >= 0x80 && p[1] <= 0xBF) { char c = lat[p[1] & 0x1F]; p++; if (c != ' ') out[j++] = c; }
    else while ((p[1] & 0xC0) == 0x80) p++;                     /* other letters: skipped */
  }
  out[j] = 0;
}
static int title_match(const Game *g, const char *q) {
  char t[400], w[64], tok[64];
  norm_alnum(g->title, t, sizeof t);
  if (g->dbname) { size_t L = strlen(t); norm_alnum(g->dbname, t + L, sizeof t - L); }
  for (const char *p = q; *p;) {
    while (*p == ' ') p++;
    size_t L = strcspn(p, " ");
    if (!L) break;
    snprintf(tok, sizeof tok, "%.*s", (int)L, p);
    norm_alnum(tok, w, sizeof w);
    if (*w && !strstr(t, w)) return 0;
    p += L;
  }
  return 1;
}
/* which games match q (cached: the grid asks every frame) */
static unsigned char s_hit[MAXG];
static int search_hits(const char *q) {
  static char cq[64]; static int cgen = -1, count;
  if (cgen == order_gen && !strcmp(cq, q)) return count;
  snprintf(cq, sizeof cq, "%s", q); cgen = order_gen; count = 0;
  for (int i = 0; i < norder; i++) { int g = order[i]; s_hit[g] = (unsigned char)title_match(&games[g], q); count += s_hit[g]; }
  return count;
}
static int filtered(int *out) {
  int n = 0;
  if (*search_q) search_hits(search_q);
  for (int i = 0; i < norder; i++)
    if ((afilter == 0 || (afilter == FAVK ? fav[aorder[i]] : games[aorder[i]].sys == afilter - 1)) &&
        (!*search_q || s_hit[aorder[i]])) out[n++] = aorder[i];
  return n;
}
static int chip_seq(int *seq) {
  int present[NSYS + 2] = {1}, n = 0;
  if (*search_q) search_hits(search_q);                /* searching: only systems with matches */
  for (int i = 0; i < norder; i++)
    if (!*search_q || s_hit[order[i]]) present[games[order[i]].sys + 1] = 1;
  present[FAVK] = nfav > 0 && !kids_filter;
  seq[n++] = 0;
  if (present[FAVK]) seq[n++] = FAVK;
  for (int k = 1; k <= NSYS; k++) if (present[k]) seq[n++] = k;
  return n;
}
static const char *chip_label(int k) { return k == 0 ? "All" : k == FAVK ? "Favourites" : SYSTEMS[k - 1].label; }
#define AT 100                   /* all-games tile */
#define AGAP 16
#define AX0 ((LW - 5 * AT - 4 * AGAP) / 2)
#define AY0 104
static void draw_all(void) {
  static int list[MAXG];
  int n = filtered(list);
  char title[120];
  if (*search_q) snprintf(title, sizeof title, "\xE2\x80\x9C%s\xE2\x80\x9D  \xC2\xB7  %d", search_q, n);
  else snprintf(title, sizeof title, "All games  \xC2\xB7  %d", n);
  topbar(title);
  /* filter chips */
  int seq[NSYS + 2], ns = chip_seq(seq);
  int cx[NSYS + 2] = {0}, cw[NSYS + 2] = {0}, x = 0;
  for (int j = 0; j < ns; j++) {
    int k = seq[j];
    cw[k] = text_w(fSmall, chip_label(k)) + 26 + (k == FAVK ? 16 : 0);
    cx[k] = x; x += cw[k] + 8;
  }
  float want = cx[afilter] + cw[afilter] / 2.0f - LW / 2.0f;
  if (want > x - 8 - (LW - 48)) want = (float)(x - 8 - (LW - 48));
  if (want < 0) want = 0;
  a_chip = ease(a_chip, want, 16);
  for (int j = 0; j < ns; j++) {
    int k = seq[j], px = 24 + cx[k] - (int)lroundf(a_chip), on = k == afilter;
    if (px + cw[k] < 0 || px > LW) continue;
    rrect(px, 52, cw[k], 28, 14, on ? C_TEXT : C_CARD, 255);
    if (k == FAVK) {
      icon_star(px + 19.0f, 66, 6.5f, on ? C_BG : 0xE0A82E, 255);
      text(fSmall, chip_label(k), px + 8 + cw[k] / 2, 58, on ? C_BG : C_MUTED, 1);
    } else text(fSmall, chip_label(k), px + cw[k] / 2, 58, on ? C_BG : C_MUTED, 1);
  }
  if (asel >= n) asel = n ? n - 1 : 0;
  /* grid with smooth scroll; the focus ring glides between tiles */
  int row = asel / 5;
  float want_s = (float)(row > 1 ? row - 1 : 0) * (AT + AGAP + 6);
  a_scroll = ease(a_scroll, want_s, 16);
  a_ax = ease(a_ax, (float)(AX0 + (asel % 5) * (AT + AGAP)), 22);
  a_ay = ease(a_ay, (float)(AY0 + row * (AT + AGAP + 6)), 22);
  SDL_Rect clip = {0, 92, LW, LH - 40 - 92};
  SDL_RenderSetClipRect(R, &clip);
  if (n) focus_ring((int)lroundf(a_ax), (int)lroundf(a_ay - a_scroll), AT, AT, 14, 1);
  for (int i = 0; i < n; i++) {
    int ty = AY0 + (i / 5) * (AT + AGAP + 6) - (int)lroundf(a_scroll);
    if (ty > LH || ty + AT < 80) continue;
    tile(list[i], AX0 + (i % 5) * (AT + AGAP), ty, AT, 0);
  }
  vgrad(0, 92, LW, 10, C_BG, 255, 0);                 /* content fades under the chrome */
  vgrad(0, LH - 40 - 30, LW, 30, C_BG, 0, 255);
  SDL_RenderSetClipRect(R, NULL);
  static const char *const kv[] = {"A", "Play", "Y", "Favourite", "START", "Search", "B", "Back"};
  static const char *const kvs[] = {"A", "Play", "START", "Search", "B", "Clear"};
  static const char *const kvk[] = {"A", "Play", "B", "Back"};
  const char *none = *search_q ? "No games match" : "No games for this system";
  if (set_kids && !unlocked) hints(n ? games[list[asel]].title : *search_q ? none : "No games here", *search_q ? kvs : kvk, *search_q ? 3 : 2);
  else hints(n ? games[list[asel]].title : none, *search_q ? kvs : kv, *search_q ? 3 : 4);
}

static void draw_power(void) {
  a_modal = ease(a_modal, 1, 18);
  fill(0, 0, LW, LH, 0, (int)(150 * a_modal));
  float sc = 0.94f + 0.06f * a_modal;
  int w = (int)(300 * sc), h = (int)(236 * sc), x = (LW - w) / 2, y = (LH - h) / 2;
  g_alpha = (int)(255 * a_modal);
  shadow(x, y, w, h, 22, (int)(140 * a_modal));
  rrect(x, y, w, h, 22, C_CARD, (int)(255 * a_modal));
  text(fTitle, "Power", LW / 2, y + 20, C_TEXT, 1);
  a_py = ease(a_py, (float)psel, 22);
  int iy = y + 66;
  rrect(x + 20, iy + (int)lroundf(a_py * 50), w - 40, 42, 21, C_RING, (int)(255 * a_modal));
  for (int i = 0; i < 3; i++)
    text(fBody, POWER_ITEMS[i], LW / 2, iy + i * 50 + 11, i == psel ? C_ONRING : C_TEXT, 1);
  g_alpha = 255;
}

static const char *wifi_status_text(void);
static char mochi_ver[16], upd_ver[16];          /* (Update Mochi, defined with About) */
static void upd_find(void);
enum { ST_BRIGHT, ST_VOL, ST_SOUND, ST_MUSIC, ST_THEME, ST_WALL, ST_STATUS, ST_WIFI, ST_ADD, ST_COVERS, ST_ACHIEV, ST_ART,
       ST_SORT, ST_HIDE, ST_SCALE, ST_LOOK, ST_ROT, ST_PERF, ST_REWIND, ST_ABSWAP, ST_RESUME, ST_SLEEP, ST_ASLEEP,
       ST_TIME, ST_KIDS, ST_LIMIT, ST_PIN, ST_LOCK, ST_HELP, ST_RESET, ST_ABOUT, ST_MORE, ST_STICKS, ST_UPDATE,
       ST_BED, ST_VOLCAP, ST_PLAYTIME, NSET };
/* Settings shows the everyday things; "More settings" keeps the details out of the way
 * (the defaults are right for nearly everyone). */
static const int SROWS_MAIN[] = {ST_BRIGHT, ST_VOL, ST_SOUND, ST_MUSIC, ST_THEME, ST_WALL, ST_WIFI, ST_ADD, ST_COVERS,
                                 ST_ACHIEV, ST_TIME, ST_KIDS, ST_LIMIT, ST_BED, ST_VOLCAP, ST_PLAYTIME, ST_PIN, ST_LOCK, ST_HELP,
                                 ST_STICKS, ST_MORE,
                                 ST_UPDATE, ST_ABOUT};
static const int SROWS_MORE[] = {ST_SCALE, ST_LOOK, ST_ROT, ST_PERF, ST_ART, ST_SORT, ST_HIDE, ST_STATUS,
                                 ST_ABSWAP, ST_REWIND, ST_RESUME, ST_SLEEP, ST_ASLEEP, ST_RESET};
static int set_page;                                   /* 0 Settings, 1 More settings */
static const int *srows(int *n) {
  if (set_page) { *n = (int)(sizeof SROWS_MORE / sizeof SROWS_MORE[0]); return SROWS_MORE; }
  *n = (int)(sizeof SROWS_MAIN / sizeof SROWS_MAIN[0]); return SROWS_MAIN;
}
static int srow_index(int id) {                        /* position of a row on the main page */
  for (int r = 0; r < (int)(sizeof SROWS_MAIN / sizeof SROWS_MAIN[0]); r++) if (SROWS_MAIN[r] == id) return r;
  return 0;
}
static float a_tk[NSET];                               /* toggle knobs (animated) */
static int a_tk_init[NSET];
static const char *const LOOK_NAMES[4] = {"Sharp", "Smooth", "LCD grid", "CRT"};
static const char *const STATUS_NAMES[4] = {"Time + battery %", "Time", "Battery %", "Icons only"};
static const char *const SORT_NAMES[4] = {"Recent first", "A to Z", "Most played", "Newest added"};
static int card_info(int k, unsigned long long *fr, unsigned long long *tot);
static void fmt_bytes(long long b, char *out, size_t n);
static float a_sscroll;
/* Date & time page: rows (zone, clock style, set) and the editor (day, month, year, hour, minute) */
static int ck_sel, ck_edit, ck_f, ck_v[5];
static void slider(int x, int y, int w, int pct, int sel) {
  rrect(x, y, w, 6, 3, C_TEXT, 40);
  int fw = w * SDL_clamp(pct, 0, 100) / 100;
  rrect(x, y, fw < 6 ? 6 : fw, 6, 3, sel ? C_RING : C_MUTED, 255);
  disc(x + fw, y + 3, sel ? 9 : 7, C_TEXT, 255);
}
static void toggle(int x, int y, float k) {             /* k: 0 off .. 1 on (animated) */
  rrect(x, y, 46, 26, 13, mix(mix(C_TEXT, C_CARD, 0.75f), C_RING, k), 255);
  disc(x + 13 + (int)lroundf(20 * k), y + 13, 10, 0xFFFFFF, 255);
}
static const char *PERF_NAMES[] = {"Auto", "Maximum", "Battery saver"};
static void draw_settings(void) {
  topbar(set_page ? "More settings" : "Settings");
  int nrows; const int *rows = srows(&nrows);
  if (ssel >= nrows) ssel = nrows - 1;
  static const char *labels[NSET] = {
    [ST_BRIGHT] = "Brightness", [ST_VOL] = "Volume", [ST_SOUND] = "Sounds", [ST_MUSIC] = "Music on Home",
    [ST_THEME] = "Theme", [ST_WALL] = "Wallpaper", [ST_STATUS] = "Top bar",
    [ST_WIFI] = "Wi-Fi", [ST_ADD] = "Add games", [ST_COVERS] = "Game covers", [ST_ACHIEV] = "Achievements",
    [ST_ART] = "Tile picture", [ST_SORT] = "Game order", [ST_HIDE] = "Show systems",
    [ST_SCALE] = "Game screen", [ST_LOOK] = "Screen look", [ST_ROT] = "Game rotation", [ST_PERF] = "Performance",
    [ST_REWIND] = "Rewind", [ST_ABSWAP] = "Confirm button", [ST_RESUME] = "Start in last game",
    [ST_SLEEP] = "Sleep", [ST_ASLEEP] = "Auto sleep", [ST_TIME] = "Date & time", [ST_KIDS] = "Kids mode",
    [ST_LIMIT] = "Daily play limit", [ST_PIN] = "Parent PIN", [ST_LOCK] = "Lock settings",
    [ST_HELP] = "Controls", [ST_STICKS] = "Sticks", [ST_RESET] = "Reset", [ST_ABOUT] = "About", [ST_MORE] = "More settings",
    [ST_UPDATE] = "Update Mochi", [ST_BED] = "Bedtime", [ST_VOLCAP] = "Volume limit",
    [ST_PLAYTIME] = "Play time"};
  static const char *about[NSET] = {
    [ST_MUSIC] = "Plays your music softly on Home (put songs in a \"music\" folder on the card).",
    [ST_STATUS] = "What the top right of the screen shows.",
    [ST_WIFI] = "Needs a USB Wi-Fi adapter. Used for game covers and setting the clock.",
    [ST_ADD] = "Send games from a phone or PC over Wi-Fi, and download your saves and screenshots.",
    [ST_COVERS] = "Box art for your games, downloaded over Wi-Fi.",
    [ST_ACHIEV] = "RetroAchievements: unlock trophies in classic games (free account).",
    [ST_ART] = "What game tiles show: the box cover, or the moment you stopped playing.",
    [ST_SORT] = "How All games is sorted. Home always starts with what you played last.",
    [ST_HIDE] = "Hide systems you don't play from Home and All games.",
    [ST_SCALE] = "Fill: bigger picture, kept sharp.  Pixel-perfect: exact pixels, black borders.",
    [ST_LOOK] = "Sharp pixels, smooth, a handheld LCD grid, or old-TV scanlines.",
    [ST_ROT] = "Turn the game picture if a game shows sideways.",
    [ST_PERF] = "Auto: full speed for PSP, N64, DS, PS1, SNES and GBA, cool and quiet for the rest.",
    [ST_REWIND] = "Hold L2 to go back in time (every system except N64, PlayStation, PSP, DS).",
    [ST_ABSWAP] = "Which button confirms in Mochi's menus. Games are not changed.",
    [ST_RESUME] = "Switching on goes straight back into the last game (B stays on Home).",
    [ST_SLEEP] = "Light: screen off and game paused, wakes instantly.  Deep: lowest drain (beta).",
    [ST_ASLEEP] = "Sleeps when no button is pressed for this long (the game is saved first).",
    [ST_TIME] = "Time zone, 12 or 24-hour clock, and setting the clock without Wi-Fi.",
    [ST_KIDS] = "Favourites only, no cheats, Settings hidden (hold SELECT+START 3 s to get back in).",
    [ST_LIMIT] = "In kids mode, games stop (saved) when today's time is used up.",
    [ST_PIN] = "In kids mode, Settings only open with this PIN (after holding SELECT+START).",
    [ST_HELP] = "Every button and shortcut, in one place.",
    [ST_RESET] = "Clear recently played or play time, or put every setting back.",
    [ST_MORE] = "Picture, buttons, sleep and other details. Mochi's defaults suit most people.",
    [ST_UPDATE] = "Copy a mochi-update file to the card, then install it here. Games and saves stay.",
    [ST_BED] = "In kids mode, games close (saved) at this time until 7 in the morning.",
    [ST_VOLCAP] = "In kids mode, the volume never goes above this. Kinder to ears with earbuds.",
    [ST_PLAYTIME] = "How long games were played: today, the last 7 days, and which games."};
  int vis = 6, first = ssel - 2;
  if (first > nrows - vis) first = nrows - vis;
  if (first < 0) first = 0;
  a_sscroll = ease(a_sscroll, (float)first, 18);
  a_sy = ease(a_sy, (float)ssel, 22);
  SDL_Rect clip = {0, 50, LW, 342};
  SDL_RenderSetClipRect(R, &clip);
  for (int r = 0; r < nrows; r++) {
    float fy = 56 + (r - a_sscroll) * 56;
    if (fy < 0 || fy > LH) continue;
    if (r != ssel) rrect(24, (int)lroundf(fy), LW - 48, 46, 14, C_CARD, T_LIGHT ? 255 : 200);
  }
  int hy = (int)lroundf(56 + (a_sy - a_sscroll) * 56);
  rrect(24 - 3, hy - 3, LW - 48 + 6, 52, 17, C_RING, 255);
  rrect(24, hy, LW - 48, 46, 14, mix(C_CARD, C_TEXT, T_LIGHT ? 0.02f : 0.06f), 255);
  for (int r = 0; r < nrows; r++) {
    int i = rows[r];
    float fy = 56 + (r - a_sscroll) * 56;
    if (fy < 0 || fy > LH) continue;
    int y = (int)lroundf(fy), sel = r == ssel;
    text(fBody, labels[i], 44, y + 13, sel ? C_TEXT : mix(C_TEXT, C_MUTED, 0.4f), 0);
    char v[100];
    const char *choice = NULL;
    switch (i) {
    case ST_BRIGHT: case ST_VOL:
      snprintf(v, sizeof v, "%d%%", i ? set_volume : set_bright);
      text(fSmall, v, LW - 236, y + 15, C_MUTED, 2);
      slider(LW - 220, y + 20, 170, i ? set_volume : set_bright, sel);
      break;
    case ST_SOUND: case ST_KIDS: case ST_MUSIC: case ST_REWIND: case ST_RESUME: {   /* switches */
      int on = i == ST_SOUND ? set_sound : i == ST_KIDS ? set_kids : i == ST_MUSIC ? set_mmusic :
               i == ST_REWIND ? set_rewind : set_resume;
      if (!a_tk_init[i]) { a_tk[i] = (float)on; a_tk_init[i] = 1; }
      a_tk[i] = ease(a_tk[i], (float)on, 18);
      toggle(LW - 92, y + 10, a_tk[i]);
      break;
    }
    case ST_THEME:
      for (int k = 0; k < NTHEMES; k++) {
        int cx = LW - 52 - (NTHEMES - 1 - k) * 18;
        if (k == set_theme) disc(cx, y + 23, 9, C_TEXT, 255);
        disc(cx, y + 23, k == set_theme ? 7 : 6, THEMES[k].bg, 255);
        disc(cx, y + 23, 4, THEMES[k].ring, 255);
      }
      text(fSmall, THEMES[set_theme].name, LW - 52 - (NTHEMES - 1) * 18 - 18, y + 15, C_MUTED, 2);
      break;
    case ST_SCALE: choice = set_scale ? "Fill" : "Pixel-perfect"; break;
    case ST_ROT: snprintf(v, sizeof v, "%d\xC2\xB0", ((set_grot + 3) & 3) * 90); choice = v; break;
    case ST_PERF: choice = PERF_NAMES[set_perf]; break;
    case ST_SLEEP: choice = set_sleep ? "Deep (beta)" : "Light"; break;
    case ST_ASLEEP:
      if (set_asleep) snprintf(v, sizeof v, "After %d min", set_asleep); else snprintf(v, sizeof v, "Never");
      choice = v; break;
    case ST_LIMIT:
      if (set_limit) snprintf(v, sizeof v, "%d min", set_limit); else snprintf(v, sizeof v, "No limit");
      choice = v; break;
    case ST_BED:
      if (set_bed) { struct tm bt = {0}; bt.tm_hour = set_bed / 60; bt.tm_min = set_bed % 60; fmt_clock(&bt, v, sizeof v); }
      else snprintf(v, sizeof v, "Off");
      choice = v; break;
    case ST_VOLCAP:
      if (set_volcap) snprintf(v, sizeof v, "%d %%", set_volcap); else snprintf(v, sizeof v, "Off");
      choice = v; break;
    case ST_LOCK: text(fSmall, "Hides Settings again", LW - 48, y + 15, C_MUTED, 2); break;
    case ST_WIFI: case ST_ADD: case ST_COVERS: case ST_ACHIEV: case ST_TIME: case ST_ABOUT:
    case ST_HIDE: case ST_PIN: case ST_HELP: case ST_RESET: case ST_MORE: case ST_STICKS: case ST_UPDATE:
    case ST_PLAYTIME: {   /* opens a page: status + chevron */
      v[0] = 0;
      if (i == ST_PLAYTIME) {
        char d[48]; fmt_duration(today_secs, d, sizeof d);
        if (today_secs) snprintf(v, sizeof v, "%s today", d); else snprintf(v, sizeof v, "None today");
      } else if (i == ST_UPDATE) {                            /* (the cards are looked at every 5 s) */
        static Uint32 scan_at;
        if (!scan_at || now_ms() - scan_at > 5000) { upd_find(); scan_at = now_ms() ? now_ms() : 1; }
        if (*upd_ver) snprintf(v, sizeof v, "%s ready to install", upd_ver);
        else snprintf(v, sizeof v, "%s, up to date", mochi_ver);
      } else if (i == ST_HIDE) {
        int h = 0; for (int k = 0; k < NSYS; k++) h += sys_hidden[k];
        if (h) snprintf(v, sizeof v, "%d hidden", h); else snprintf(v, sizeof v, "All");
      } else if (i == ST_PIN) snprintf(v, sizeof v, "%s", set_pin >= 0 ? "On" : "Off");
      else if (i == ST_HELP || i == ST_RESET || i == ST_MORE) v[0] = 0;
      else if (i == ST_STICKS) snprintf(v, sizeof v, "%s, %s", SDZ_NAMES[set_sdz], SSENS_NAMES[set_ssens]);
      else if (i == ST_ABOUT) {
        unsigned long long fr, tot; char a[24];
        if (card_info(0, &fr, &tot)) { fmt_bytes((long long)fr, a, sizeof a); snprintf(v, sizeof v, "%s free", a); }
        else snprintf(v, sizeof v, "Mochi");
      } else if (i == ST_TIME) {
        time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
        char c[16]; fmt_clock(&tm, c, sizeof c);
        const char *z = TZONES[tz_index(set_tz)].name; int zl = (int)strcspn(z, ",");
        if (clock_ok()) snprintf(v, sizeof v, "%s  \xC2\xB7  %.*s", c, zl, z); else snprintf(v, sizeof v, "Not set");
      } else if (i == ST_WIFI) snprintf(v, sizeof v, "%s", wifi_status_text());
      else if (i == ST_ADD) snprintf(v, sizeof v, "%s", wifi_state == 3 ? "From your phone" : "Needs Wi-Fi");
      else if (i == ST_COVERS && SDL_AtomicGet(&cov_busy)) snprintf(v, sizeof v, "Downloading %d/%d", SDL_AtomicGet(&cov_done), SDL_AtomicGet(&cov_total));
      else if (i == ST_COVERS) snprintf(v, sizeof v, "%d of %d", cov_count(), ngames);
      else snprintf(v, sizeof v, "%s", *ra_token ? ra_user : "Off");
      int vx = LW - 66;
      if (i == ST_WIFI && wifi_state == 3) { icon_bars(vx - text_w(fBody, v) - 34, y + 31, 4, C_RING, 50); }
      text_fit(fBody, v, vx, y + 13, sel ? C_TEXT : C_MUTED, 220, 2);
      text(fBody, "›", LW - 50, y + 12, sel ? C_RING : C_MUTED, 1);
      break;
    }
    case ST_WALL: choice = wall_label(); break;
    case ST_ART: choice = set_art ? "Last scene" : "Box cover"; break;
    case ST_STATUS: choice = STATUS_NAMES[set_status]; break;
    case ST_SORT: choice = SORT_NAMES[set_sort]; break;
    case ST_LOOK: choice = LOOK_NAMES[set_look]; break;
    case ST_ABSWAP: choice = set_abswap ? "B (bottom)" : "A (right)"; break;
    }
    if (choice) {                                      /* < value > selector */
      int w = text(fBody, choice, LW - 66, y + 13, sel ? C_TEXT : C_MUTED, 2);
      if (sel) {
        text(fBody, "\xE2\x80\xB9", LW - 66 - w - 16, y + 12, C_RING, 1);
        text(fBody, "\xE2\x80\xBA", LW - 50, y + 12, C_RING, 1);
      }
    }
  }
  vgrad(0, 50, LW, 8, C_BG, 255, 0);
  vgrad(0, 50 + 342 - 22, LW, 22, C_BG, 0, 255);
  SDL_RenderSetClipRect(R, NULL);
  int cur = rows[ssel];
  if (about[cur]) text_fit(fSmall, about[cur], 24, LH - 40 - 18, C_MUTED, LW - 48, 0);
  static const char *const kv[] = {"\xE2\x97\x80\xE2\x96\xB6", "Change", "B", "Back"};
  static const char *const kvl[] = {"A", "Lock", "B", "Back"};
  static const char *const kvo[] = {"A", "Open", "B", "Back"};
  hints(NULL, cur == ST_LOCK ? kvl : cur == ST_WIFI || cur == ST_ADD || cur == ST_COVERS || cur == ST_ACHIEV ||
             cur == ST_TIME || cur == ST_ABOUT || cur == ST_HIDE || cur == ST_PIN || cur == ST_HELP ||
             cur == ST_RESET || cur == ST_MORE || cur == ST_UPDATE || cur == ST_PLAYTIME ? kvo : kv, 2);
}

/* Date & time: the time zone (with its summer-time rule), 12/24-hour clock, and setting the
 * clock by hand. Most people never connect Wi-Fi, so without this the clock would stay on
 * UTC or not be set at all. The RK817 RTC keeps the time while the console is off. */
static const char *const MONTHS[] = {"January", "February", "March", "April", "May", "June", "July",
                                     "August", "September", "October", "November", "December"};
static const char *const WDAYS[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
static int days_in(int m, int y) {                     /* m: 1..12 */
  static const int D[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : D[(m + 11) % 12];
}
static void ck_begin(void) {
  time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
  if (tm.tm_year + 1900 >= 2024) {
    ck_v[0] = tm.tm_mday; ck_v[1] = tm.tm_mon + 1; ck_v[2] = tm.tm_year + 1900; ck_v[3] = tm.tm_hour; ck_v[4] = tm.tm_min;
  } else {                                            /* never set: start from the build year */
    int y = atoi(__DATE__ + 7);
    ck_v[0] = 1; ck_v[1] = 1; ck_v[2] = y >= 2024 && y <= 2099 ? y : 2026; ck_v[3] = 12; ck_v[4] = 0;
  }
  ck_f = 0; ck_edit = 1;
}
static void ck_step(int d) {
  int *v = ck_v;
  switch (ck_f) {
  case 0: v[0] = (v[0] - 1 + d + days_in(v[1], v[2])) % days_in(v[1], v[2]) + 1; break;
  case 1: v[1] = (v[1] - 1 + d + 12) % 12 + 1; break;
  case 2: v[2] = v[2] + d > 2099 ? 2024 : v[2] + d < 2024 ? 2099 : v[2] + d; break;
  case 3: v[3] = (v[3] + d + 24) % 24; break;
  case 4: v[4] = (v[4] + d + 60) % 60; break;
  }
  if (v[0] > days_in(v[1], v[2])) v[0] = days_in(v[1], v[2]);   /* 31 Jan -> Feb: 28/29 */
}
static void playtime_load(void);
static int ck_apply(void) {                            /* 1 = clock set */
  struct tm e; memset(&e, 0, sizeof e);
  e.tm_mday = ck_v[0]; e.tm_mon = ck_v[1] - 1; e.tm_year = ck_v[2] - 1900;
  e.tm_hour = ck_v[3]; e.tm_min = ck_v[4]; e.tm_isdst = -1;      /* local time in the chosen zone */
  time_t t = mktime(&e);
  if (t == (time_t)-1) return 0;
#ifndef PREVIEW
  struct timeval tv = {.tv_sec = t, .tv_usec = 0};
  if (settimeofday(&tv, NULL) != 0) return 0;
  if (system("hwclock -w -u 2>/dev/null")) { /* no RTC: the time still holds until power-off */ }
#endif
  playtime_load();                                    /* "today" for the kids limit */
  return 1;
}
static float a_cky;
static void chev(int cx, int cy, int dir, Uint32 c) {   /* small ^ (dir -1) or v (dir 1) */
  line(cx - 6, cy - 3 * dir, cx, cy + 3 * dir, 2, c, 255);
  line(cx, cy + 3 * dir, cx + 6, cy - 3 * dir, 2, c, 255);
}
static void draw_clock(void) {
  topbar("Date & time");
  time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
  int ok = tm.tm_year + 1900 >= 2024;
  const TZone *z = &TZONES[tz_index(set_tz)];
  rrect(24, 54, LW - 48, 124, 18, C_CARD, T_LIGHT ? 255 : 220);
  if (ck_edit) {
    /* editor: five boxes, the chosen one ringed with arrows above and below */
    static const char *const LAB[5] = {"Day", "Month", "Year", "Hour", "Minute"};
    static const int W[5] = {64, 112, 84, 84, 64};
    int gap = 12, tot = 0;
    for (int i = 0; i < 5; i++) tot += W[i] + (i < 4 ? gap : 0);
    tot += 8;                                          /* a little extra between date and time */
    int x = (LW - tot) / 2;
    for (int i = 0; i < 5; i++) {
      char v[16];
      if (i == 0) snprintf(v, sizeof v, "%d", ck_v[0]);
      else if (i == 1) snprintf(v, sizeof v, "%.3s", MONTHS[ck_v[1] - 1]);
      else if (i == 2) snprintf(v, sizeof v, "%d", ck_v[2]);
      else if (i == 3 && set_h12) snprintf(v, sizeof v, "%d %s", (ck_v[3] + 11) % 12 + 1, ck_v[3] < 12 ? "AM" : "PM");
      else snprintf(v, sizeof v, "%02d", ck_v[i]);
      int sel = i == ck_f, bx = x, by = 80;
      if (sel) rrect(bx - 3, by - 3, W[i] + 6, 50, 15, C_RING, 255);
      rrect(bx, by, W[i], 44, 12, mix(C_CARD, C_TEXT, sel ? 0.10f : 0.05f), 255);
      text(fTitle, v, bx + W[i] / 2, by + 10, sel ? C_TEXT : mix(C_TEXT, C_MUTED, 0.4f), 1);
      text(fSmall, LAB[i], bx + W[i] / 2, by + 54, sel ? C_RING : C_MUTED, 1);
      if (sel) { chev(bx + W[i] / 2, by - 12, -1, C_RING); chev(bx + W[i] / 2, by + 75, 1, C_RING); }
      x += W[i] + gap + (i == 2 ? 8 : 0);
    }
  } else if (ok) {
    char c[16], d[64];
    fmt_clock(&tm, c, sizeof c);
    text(fHuge, c, 44, 66, C_TEXT, 0);
    snprintf(d, sizeof d, "%s, %d %s %d", WDAYS[tm.tm_wday], tm.tm_mday, MONTHS[tm.tm_mon], tm.tm_year + 1900);
    text(fBody, d, 44, 112, C_TEXT, 0);
    long off = tm.tm_gmtoff; char zs[140];
    snprintf(zs, sizeof zs, "%s  \xC2\xB7  UTC%c%ld%s%s", z->name, off < 0 ? '-' : '+', labs(off) / 3600,
             labs(off) % 3600 ? (labs(off) % 3600 / 60 == 30 ? ":30" : ":45") : "",
             tm.tm_isdst > 0 ? "  \xC2\xB7  summer time" : "");
    if (z->id == 0) snprintf(zs, sizeof zs, "Coordinated Universal Time (UTC)");
    text_fit(fSmall, zs, 44, 142, C_MUTED, LW - 88, 0);
  } else {
    text(fBig, "The clock isn't set", 44, 70, C_TEXT, 0);
    text_fit(fSmall, "Set it below. Connecting to Wi-Fi also sets it by itself.", 44, 112, C_MUTED, LW - 88, 0);
    text_fit(fSmall, "Without it, play time is counted per start-up only.", 44, 134, C_MUTED, LW - 88, 0);
  }
  /* rows (dimmed while editing) */
  static const char *const ROWS[3] = {"Time zone", "Clock", "Set date and time"};
  a_cky = ease(a_cky, (float)ck_sel, 22);
  int y0 = 198;
  g_alpha = ck_edit ? 90 : 255;
  if (!ck_edit) rrect(24 - 3, y0 + (int)lroundf(a_cky * 56) - 3, LW - 48 + 6, 52, 17, C_RING, 255);
  for (int i = 0; i < 3; i++) {
    int y = y0 + i * 56, sel = i == ck_sel && !ck_edit;
    rrect(24, y, LW - 48, 46, 14, sel ? mix(C_CARD, C_TEXT, T_LIGHT ? 0.02f : 0.06f) : C_CARD, 255);
    text(fBody, ROWS[i], 44, y + 13, sel ? C_TEXT : mix(C_TEXT, C_MUTED, 0.4f), 0);
    if (i == 2) { text(fBody, "\xE2\x80\xBA", LW - 50, y + 12, sel ? C_RING : C_MUTED, 1); continue; }
    const char *v = i == 0 ? z->name : set_h12 ? "12-hour" : "24-hour";
    int w = text_fit(fBody, v, LW - 66, y + 13, sel ? C_TEXT : C_MUTED, 300, 2);
    if (sel) {
      text(fBody, "\xE2\x80\xB9", LW - 66 - w - 16, y + 12, C_RING, 1);
      text(fBody, "\xE2\x80\xBA", LW - 50, y + 12, C_RING, 1);
    }
  }
  g_alpha = 255;
  if (!ck_edit && ck_sel == 0) text_fit(fSmall, "Summer time (daylight saving) changes over by itself.", 24, LH - 40 - 18, C_MUTED, LW - 48, 0);
  static const char *const kvc[] = {"\xE2\x97\x80\xE2\x96\xB6", "Change", "B", "Back"};
  static const char *const kvs[] = {"A", "Set", "B", "Back"};
  static const char *const kve[] = {"\xE2\x97\x80\xE2\x96\xB6", "Pick", "\xE2\x96\xB2\xE2\x96\xBC", "Change", "A", "Save", "B", "Cancel"};
  if (ck_edit) hints(NULL, kve, 4);
  else hints(NULL, ck_sel == 2 ? kvs : kvc, 2);
}

/* About: which build this is, room left on each card, the library in numbers */
static void fmt_bytes(long long b, char *out, size_t n);
static int card_info(int k, unsigned long long *fr, unsigned long long *tot) {   /* k: 0 = SD1, 1 = SD2 */
  static Uint32 at[2]; static int ok[2]; static unsigned long long cf[2], ct[2];
  Uint32 now = now_ms();
  if (at[k] && now - at[k] < 2000) { *fr = cf[k]; *tot = ct[k]; return ok[k]; }   /* cached: drawn every frame */
  at[k] = now ? now : 1; ok[k] = 0;
  char mnt[512]; snprintf(mnt, sizeof mnt, "%s", k ? GAMES2 : GAMES1);
  char *sl = strrchr(mnt, '/'); if (sl) *sl = 0;          /* <card>/games -> <card> */
#ifdef PREVIEW
  int on = access(k ? GAMES2 : GAMES1, F_OK) == 0;
#else
  FILE *f = fopen("/proc/mounts", "r"); char l[600], dev[256], mp[256]; int on = 0;
  while (f && !on && fgets(l, sizeof l, f)) on = sscanf(l, "%255s %255s", dev, mp) == 2 && !strcmp(mp, mnt);
  if (f) fclose(f);
#endif
#ifdef PREVIEW
  /* screenshots: a believable card (the Mochi card's 2 GB games area), not the PC's disk */
  if (on) { ct[k] = k ? 127865454592ULL : 2147483648ULL; cf[k] = k ? 98213314560ULL : 1395864371ULL; ok[k] = 1; }
  *fr = cf[k]; *tot = ct[k];
  return ok[k];
#endif
  struct statvfs v;
  if (on && !statvfs(mnt, &v) && v.f_blocks) {
    cf[k] = (unsigned long long)v.f_bavail * v.f_frsize; ct[k] = (unsigned long long)v.f_blocks * v.f_frsize; ok[k] = 1;
    char g3[512]; snprintf(g3, sizeof g3, "%s", GAMES3);         /* the Mochi card's games area */
    char *s3 = strrchr(g3, '/'); if (s3) *s3 = 0;               /* counts as the same card */
    FILE *m = k ? NULL : fopen("/proc/mounts", "r"); int on3 = 0; char ml[600], md[256], mm[256];
    while (m && !on3 && fgets(ml, sizeof ml, m)) on3 = sscanf(ml, "%255s %255s", md, mm) == 2 && !strcmp(mm, g3);
    if (m) fclose(m);
    if (on3 && !statvfs(g3, &v) && v.f_blocks) {
      cf[k] += (unsigned long long)v.f_bavail * v.f_frsize; ct[k] += (unsigned long long)v.f_blocks * v.f_frsize;
    }
  }
  *fr = cf[k]; *tot = ct[k];
  return ok[k];
}
static void build_date(char *out, size_t n) {          /* __DATE__ "Dec  6 2026" -> "6 December 2026" */
  static const char *const ab = "JanFebMarAprMayJunJulAugSepOctNovDec";
  const char *d = __DATE__; int m = 0;
  for (int i = 0; i < 12; i++) if (!strncmp(ab + 3 * i, d, 3)) m = i;
  snprintf(out, n, "%d %s %s", atoi(d + 4), MONTHS[m], d + 7);
}
/* Settings > Update Mochi: a mochi-update-<version>.tar copied to the top folder of any card
 * (MOCHI GAMES, MAGICX, a second card) or into mochi/ is offered when it is newer than this
 * system. update.sh checks it, writes it beside the running system and switches; Mochi then
 * restarts into it. Games, saves and settings are never touched. */
static char mochi_ver[16] = "0", upd_path[600], upd_ver[16], upd_msg[160];
static int upd_state, upd_pct;               /* state: 0 offer, 1 running, 2 done, 3 failed */
static pid_t upd_pid;
static Uint32 upd_done_at;
static void ver_load(void) {
#ifdef PREVIEW
  snprintf(mochi_ver, sizeof mochi_ver, "1.0.1");
#else
  FILE *f = fopen("/etc/mochi-version", "r");
  if (f) { if (fscanf(f, "%15s", mochi_ver) != 1) snprintf(mochi_ver, sizeof mochi_ver, "0"); fclose(f); }
#endif
}
static int ver_cmp(const char *a, const char *b) {     /* 1.0.10 > 1.0.9 */
  for (int i = 0; i < 6; i++) {
    char *ea, *eb;
    long x = strtol(a, &ea, 10), y = strtol(b, &eb, 10);
    if (x != y) return x < y ? -1 : 1;
    a = *ea == '.' ? ea + 1 : ea; b = *eb == '.' ? eb + 1 : eb;
    if (!*a && !*b) break;
  }
  return 0;
}
static int upd_peek(const char *path, char *ver, size_t n) {   /* update.txt is the tar's first file */
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  char h[513] = {0}, body[512];
  int ok = fread(h, 1, 512, f) == 512 && !strncmp(h, "update.txt", 11);
  long sz = ok ? strtol(h + 124, NULL, 8) : 0;
  ok = ok && sz > 0 && sz < (long)sizeof body && fread(body, 1, (size_t)sz, f) == (size_t)sz;
  if (ok) {
    body[sz] = 0;
    char v[16];
    ok = sscanf(body, "version %15s", v) == 1;
    if (ok) snprintf(ver, n, "%s", v);
  }
  fclose(f);
  return ok;
}
static void upd_find(void) {
#ifdef PREVIEW
  static const char *const dirs[] = {DATA "/.."};
#else
  static const char *const dirs[] = {"/media/sd3", "/media/sd1", "/media/sd2", DATA};
#endif
  if (upd_state == 1) return;
  upd_path[0] = upd_ver[0] = 0;
  for (size_t d = 0; d < sizeof dirs / sizeof dirs[0]; d++) {
    DIR *dp = opendir(dirs[d]);
    struct dirent *e;
    while (dp && (e = readdir(dp))) {
      size_t L = strlen(e->d_name);
      if (L < 17 || strncasecmp(e->d_name, "mochi-update", 12) || strcasecmp(e->d_name + L - 4, ".tar")) continue;
      char p[600], v[16];
      snprintf(p, sizeof p, "%s/%s", dirs[d], e->d_name);
      if (upd_peek(p, v, sizeof v) && ver_cmp(v, mochi_ver) > 0 && (!*upd_ver || ver_cmp(v, upd_ver) > 0)) {
        snprintf(upd_path, sizeof upd_path, "%s", p); snprintf(upd_ver, sizeof upd_ver, "%s", v);
      }
    }
    if (dp) closedir(dp);
  }
}
static void upd_start(void) {
  unlink("/tmp/xumm-update-status");
  upd_state = 1; upd_pct = 0; snprintf(upd_msg, sizeof upd_msg, "Starting");
#ifdef PREVIEW
  upd_pct = 40; snprintf(upd_msg, sizeof upd_msg, "Writing the new system");   /* (screenshots) */
#else
  pid_t p = fork();
  if (p == 0) { execl("/bin/sh", "sh", "/usr/share/xumm/update.sh", upd_path, (char *)NULL); _exit(127); }
  upd_pid = p;
  if (p < 0) { upd_state = 3; snprintf(upd_msg, sizeof upd_msg, "Couldn't start the update"); }
#endif
}
static void upd_poll(void) {
  if (upd_state != 1) return;
  FILE *f = fopen("/tmp/xumm-update-status", "r");
  char l[200];
  if (f) {
    if (fgets(l, sizeof l, f)) {
      char *m = strchr(l, '|');
      upd_pct = atoi(l);
      if (m) { m[strcspn(m, "\r\n")] = 0; snprintf(upd_msg, sizeof upd_msg, "%s", m + 1); }
    }
    fclose(f);
  }
  int st = 0;
  if (upd_pid > 0 && waitpid(upd_pid, &st, WNOHANG) == upd_pid) {
    upd_pid = 0;
    upd_state = WIFEXITED(st) && WEXITSTATUS(st) == 0 ? 2 : 3;
    if (upd_state == 3 && upd_pct >= 0) snprintf(upd_msg, sizeof upd_msg, "The update stopped. Nothing was changed.");
    if (upd_state == 2) upd_done_at = now_ms() ? now_ms() : 1;
  }
}
static void draw_update(void) {
  topbar("Update Mochi");
  rrect(24, 60, LW - 48, 250, 18, C_CARD, T_LIGHT ? 255 : 220);
  char t[200];
  if (upd_state == 0) {
    snprintf(t, sizeof t, "Mochi %s is ready to install", upd_ver);
    text_fit(fTitle, t, 44, 80, C_TEXT, LW - 88, 0);
    snprintf(t, sizeof t, "This console has %s. The update file is on the card.", mochi_ver);
    text_fit(fBody, t, 44, 122, C_MUTED, LW - 88, 0);
    text_fit(fBody, "Your games, saves and settings stay as they are.", 44, 160, C_TEXT, LW - 88, 0);
    text_fit(fBody, "It takes about a minute, then Mochi restarts.", 44, 188, C_TEXT, LW - 88, 0);
    text_fit(fBody, "Keep the console charged and switched on meanwhile.", 44, 216, C_TEXT, LW - 88, 0);
    text_fit(fSmall, "If anything goes wrong, nothing is switched: the console stays as it is.", 44, 262, C_MUTED, LW - 88, 0);
    static const char *const kv[] = {"A", "Update", "B", "Not now"};
    hints(NULL, kv, 2);
    return;
  }
  const char *head = upd_state == 1 ? "Updating\xE2\x80\xA6" : upd_state == 2 ? "Updated" : "Update didn't finish";
  text(fTitle, head, 44, 80, upd_state == 3 ? 0xE5484D : C_TEXT, 0);
  text_fit(fBody, upd_msg, 44, 122, C_MUTED, LW - 88, 0);
  int bw = LW - 88, pct = upd_state == 2 ? 100 : upd_pct < 0 ? 0 : upd_pct;
  rrect(44, 170, bw, 12, 6, C_TEXT, 40);
  if (pct > 0) rrect(44, 170, pct * bw / 100 < 12 ? 12 : pct * bw / 100, 12, 6, upd_state == 3 ? 0xE5484D : C_RING, 255);
  if (upd_state == 1) text_fit(fBody, "Please don't switch the console off.", 44, 210, C_TEXT, LW - 88, 0);
  else if (upd_state == 2) text_fit(fBody, "Restarting into the new version\xE2\x80\xA6", 44, 210, C_TEXT, LW - 88, 0);
  else {
    text_fit(fBody, "Your games and saves are fine. Mochi is as it was.", 44, 210, C_TEXT, LW - 88, 0);
    text_fit(fSmall, "Details for a bug report: mochi/logs/update.log", 44, 262, C_MUTED, LW - 88, 0);
    static const char *const kb[] = {"B", "Back"};
    hints(NULL, kb, 1);
  }
}
static void draw_about(void) {
  topbar("About");
  rrect(24, 54, LW - 48, 116, 18, C_CARD, T_LIGHT ? 255 : 220);
  text(fHuge, "Mochi", 44, 66, C_TEXT, 0);
  char bd[48], t[160]; build_date(bd, sizeof bd);
  snprintf(t, sizeof t, "Version %s  \xC2\xB7  built %s", mochi_ver, bd);
  text(fBody, t, 44, 112, C_TEXT, 0);
  text(fSmall, "For the MagicX XU Mini M", 44, 138, C_MUTED, 0);
  int y = 186;
  for (int k = 0; k < 2; k++) {
    unsigned long long fr = 0, tot = 0; int ok = card_info(k, &fr, &tot);
    rrect(24, y, LW - 48, ok ? 66 : 46, 14, C_CARD, T_LIGHT ? 255 : 200);
    text(fBody, k ? "Second card" : "Card", 44, y + (ok ? 12 : 13), C_TEXT, 0);
    if (!ok) { text(fBody, k ? "Not inserted" : "Not readable", LW - 44, y + 13, C_MUTED, 2); y += 56; continue; }
    y += 76;
    int yb = y - 76;
    char a[24], b[24]; fmt_bytes((long long)fr, a, sizeof a); fmt_bytes((long long)tot, b, sizeof b);
    snprintf(t, sizeof t, "%s free of %s", a, b);
    int low = fr < tot / 20;                             /* under 5 % left */
    text(fBody, t, LW - 44, yb + 12, low ? 0xE5484D : C_MUTED, 2);
    int bw = LW - 88, uw = tot ? (int)((double)(tot - fr) / tot * bw) : 0;
    rrect(44, yb + 44, bw, 8, 4, C_TEXT, 40);
    if (uw > 0) rrect(44, yb + 44, uw < 8 ? 8 : uw, 8, 4, low ? 0xE5484D : C_RING, 255);
  }
  int secs = 0, sysn = 0; unsigned char seen[NSYS] = {0};
  for (int i = 0; i < ngames; i++) { secs += play_secs[i]; if (!seen[games[i].sys]) { seen[games[i].sys] = 1; sysn++; } }
  char pt[48]; fmt_duration(secs, pt, sizeof pt);
  rrect(24, y, LW - 48, 46, 14, C_CARD, T_LIGHT ? 255 : 200);
  text(fBody, "Library", 44, y + 13, C_TEXT, 0);
  if (secs >= 60) snprintf(t, sizeof t, "%d game%s  \xC2\xB7  %d system%s  \xC2\xB7  %s played", ngames, ngames == 1 ? "" : "s",
                           sysn, sysn == 1 ? "" : "s", pt);
  else snprintf(t, sizeof t, "%d game%s  \xC2\xB7  %d system%s", ngames, ngames == 1 ? "" : "s", sysn, sysn == 1 ? "" : "s");
  text_fit(fBody, t, LW - 44, y + 13, C_MUTED, LW - 200, 2);
  static const char *const kv[] = {"B", "Back"};
  hints(NULL, kv, 1);
}

/* first start: welcome -> pick a look -> the few things worth knowing */
static int keycap(int x, int y, const char *k) {         /* pill at left x, returns width */
  int kw = text_w(fKey, k), pw = strlen(k) == 1 ? 22 : kw + 16;
  rrect(x, y, pw, 22, 11, C_TEXT, 230);
  text(fKey, k, x + pw / 2, y + 4, C_BG, 1);
  return pw;
}
static float a_wtheme, a_wthemey;
static void mochi_logo(float cx, float cy, float size, float sq, Uint32 body, Uint32 notch, int a);
static void draw_welcome(void) {
  for (int i = 0; i < 3; i++)                              /* page dots */
    rrect(LW / 2 - 30 + i * 22 + (i == wpage ? -4 : 0), 30, i == wpage ? 22 : 14, 6, 3,
          i == wpage ? C_RING : C_TEXT, i == wpage ? 255 : 50);
  if (wpage == 0) {
    /* the Mochi mark, gently squishing; its shadow breathes with it */
    float sq = 0.04f * sinf(now_ms() * 0.0035f);
    rrect(LW / 2 - (int)(40 * (1 + sq)), 196, (int)(80 * (1 + sq)), 8, 4, 0, T_LIGHT ? 30 : 70);
    mochi_logo(LW / 2, 152, 128, sq, C_RING, C_ONRING, 255);
    text(fHuge, "Welcome to Mochi", LW / 2, 228, C_TEXT, 1);
    text(fBodyR, "Pick a look and you're ready to play.", LW / 2, 278, C_MUTED, 1);
    static const char *const kv[] = {"A", "Continue"};
    hints(NULL, kv, 1);
  } else if (wpage == 1) {
    text(fBig, "Pick a look", LW / 2, 72, C_TEXT, 1);
    text(fBodyR, "You can change it any time in Settings.", LW / 2, 110, C_MUTED, 1);
    /* three rows of six (eighteen themes): left/right walk them, up/down change row */
    enum { WCOLS = 6 };
    const int cw = 84, ch = 62, gap = 14, rowh = 94, y0 = 140;
    int x0 = (LW - WCOLS * cw - (WCOLS - 1) * gap) / 2;
    float tx = (float)(x0 + (set_theme % WCOLS) * (cw + gap)), ty = (float)(y0 + (set_theme / WCOLS) * rowh);
    if (a_wthemey == 0) { a_wtheme = tx; a_wthemey = ty; }
    a_wtheme = ease(a_wtheme, tx, 20);
    a_wthemey = ease(a_wthemey, ty, 20);
    focus_ring((int)lroundf(a_wtheme), (int)lroundf(a_wthemey), cw, ch, 18, 1);
    for (int k = 0; k < NTHEMES; k++) {
      int x = x0 + (k % WCOLS) * (cw + gap), y = y0 + (k / WCOLS) * rowh;
      const Theme *t = &THEMES[k];
      shadow(x, y, cw, ch, 16, 70);
      rrect(x, y, cw, ch, 16, t->bg, 255);
      rrect(x + 10, y + 10, cw - 20, 22, 7, t->card, 255);
      rrect(x + 10, y + 10, 20, 22, 7, t->ring, 255);
      rrect(x + 10, y + 40, cw - 36, 6, 3, t->text, 255);
      rrect(x + 10, y + 50, cw - 48, 6, 3, t->muted, 255);
      if (t->wall) disc(x + cw - 14, y + ch - 13, 4, t->ring, 255);   /* a whole look */
      text_fit(fSmall, t->name, x + cw / 2, y + ch + 6, k == set_theme ? C_TEXT : C_MUTED, cw + gap - 4, 1);
    }
    static const char *const kv[] = {"\xE2\x97\x80\xE2\x96\xB6", "Choose", "A", "Continue"};
    hints(NULL, kv, 2);
  } else {
    text(fBig, "Good to know", LW / 2, 62, C_TEXT, 1);
    static const char *keys[4][2] = {{"G", NULL}, {"POWER", NULL}, {"X", NULL}, {"Y", NULL}};
    static const char *what[4] = {
      "In a game: tap for the menu, hold for Home.\nHold G and press R for a screenshot.",
      "Tap to sleep, tap again to wake. Hold 3 s to save and turn off.",
      "On a game: cheats, saves, start over or delete.",
      "Mark a game as a favourite.",
    };
    for (int i = 0; i < 4; i++) {
      int y = 116 + i * 68;
      rrect(40, y, LW - 80, 56, 16, C_CARD, T_LIGHT ? 255 : 200);
      int x = 56;
      x += keycap(x, y + 17, keys[i][0]) + 6;
      if (keys[i][1]) { text(fSmall, "+", x + 2, y + 19, C_MUTED, 0); x += 14; x += keycap(x, y + 17, keys[i][1]) + 6; }
      char ln[2][128];
      int nl = wrap(fBodyR, what[i], LW - 80 - 172, ln, 2);
      for (int l = 0; l < nl; l++) text(fBodyR, ln[l], 196, y + (nl == 1 ? 18 : 9 + l * 19), C_TEXT, 0);
    }
    static const char *const kv[] = {"A", "Let's play"};
    hints(NULL, kv, 1);
  }
}

static void draw_cheats(void) {
  char top[48];
  if (ncheats) snprintf(top, sizeof top, "Cheats  \xC2\xB7  %d on", cheats_on());
  else snprintf(top, sizeof top, "Cheats");
  topbar(top);
  text_fit(fBig, games[cgame].title, 24, 48, C_TEXT, LW - 48, 0);
  if (!ncheats) {
    rrect(LW / 2 - 36, 150, 72, 72, 20, C_CARD, 255);
    disc(LW / 2, 186, 16, C_MUTED, 255);
    disc(LW / 2, 186, 11, C_CARD, 255);
    rrect(LW / 2 + 8, 198, 14, 5, 2, C_MUTED, 255);
    text(fTitle, "No cheats for this game", LW / 2, 240, C_TEXT, 1);
    text(fBodyR, "Cheat lists are found from the game's file name.", LW / 2, 272, C_MUTED, 1);
    static const char *const kv[] = {"START", "Play", "B", "Back"};
    hints(NULL, kv, 2);
    return;
  }
  char sub[400];
  if (ccand < 0) snprintf(sub, sizeof sub, "Your saved cheats");
  else {
    char nm[300]; base_name(cand[ccand], nm, sizeof nm);
    if (ncand > 1) snprintf(sub, sizeof sub, "List %d of %d  \xC2\xB7  %s", ccand + 1, ncand, nm);
    else snprintf(sub, sizeof sub, "%s", nm);
  }
  text_fit(fSmall, sub, 24, 82, C_MUTED, LW - 48, 0);
  int vis = 6, first = csel - 2;
  if (first > ncheats - vis) first = ncheats - vis;
  if (first < 0) first = 0;
  a_cscroll = ease(a_cscroll, (float)first, 18);
  a_cy = ease(a_cy, (float)csel, 24);
  SDL_Rect clip = {0, 104, LW, LH - 40 - 104 - 4};
  SDL_RenderSetClipRect(R, &clip);
  int y0 = 108;
  float hy = y0 + (a_cy - a_cscroll) * 52;
  rrect(24 - 3, (int)lroundf(hy) - 3, LW - 48 + 6, 50, 17, C_RING, 255);
  rrect(24, (int)lroundf(hy), LW - 48, 44, 14, mix(C_CARD, C_TEXT, T_LIGHT ? 0.02f : 0.06f), 255);
  for (int i = 0; i < ncheats; i++) {
    float fy = y0 + (i - a_cscroll) * 52;
    if (fy < 60 || fy > LH) continue;
    int y = (int)lroundf(fy), sel = i == csel;
    if (!sel) rrect(24, y, LW - 48, 44, 14, C_CARD, T_LIGHT ? 255 : 170);
    cheat_knob[i] = ease(cheat_knob[i], (float)cheats[i].on, 18);
    text_fit(fBody, cheats[i].desc, 44, y + 12, sel ? C_TEXT : mix(C_TEXT, C_MUTED, 0.4f), LW - 200, 0);
    if (cheats[i].req) {                                  /* managed for the player */
      text(fSmall, cheats[i].on ? "Automatic \xC2\xB7 on" : "Automatic", LW - 46, y + 14,
           cheats[i].on ? C_RING : C_MUTED, 2);
      continue;
    }
    toggle(LW - 92, y + 9, cheat_knob[i]);
    if (cheats[i].on) icon_check(LW - 92 + 13 + 20, y + 22, C_RING);
  }
  vgrad(0, LH - 40 - 34, LW, 30, C_BG, 0, 255);
  SDL_RenderSetClipRect(R, NULL);
  static const char *const kv[] = {"A", "On/Off", "L/R", "Lists", "START", "Play", "B", "Back"};
  static const char *const kv1[] = {"A", "On/Off", "START", "Play", "B", "Back"};
  if (ncand > 1) hints(NULL, kv, 4); else hints(NULL, kv1, 3);
}

/* ---------------------------------------------------------------- Wi-Fi + covers screens */
static void line(float x0, float y0, float x1, float y1, float w, Uint32 c, int a) {   /* round caps */
  float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
  if (l < 0.01f) return;
  float nx = -dy / l * w / 2, ny = dx / l * w / 2;
  SDL_Color col = {(Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, (Uint8)(a * g_alpha / 255)};
  SDL_Vertex v[4] = {{{x0 + nx, y0 + ny}, col, {0, 0}}, {{x0 - nx, y0 - ny}, col, {0, 0}},
                     {{x1 - nx, y1 - ny}, col, {0, 0}}, {{x1 + nx, y1 + ny}, col, {0, 0}}};
  int ix[6] = {0, 1, 2, 0, 2, 3};
  SDL_RenderGeometry(R, NULL, v, 4, ix, 6);
  int r = (int)lroundf(w / 2);
  if (r >= 2) { disc((int)lroundf(x0), (int)lroundf(y0), r, c, a); disc((int)lroundf(x1), (int)lroundf(y1), r, c, a); }
}
/* The Mochi mark: a soft rice-cake blob (round on top, flatter where it sits: superellipse
 * halves) with a little face - two eyes, a smile, pink cheeks. sq squashes it (wider +
 * lower, bottom edge fixed) for the springy "hello". Same drawing as the boot logo
 * (make_testcard.py mochi_cover) and the web page SVG. Units: s = size / 44. */
#define MOCHI_BLUSH 0xFF8FAB
static void mochi_logo(float cx, float cy, float size, float sq, Uint32 body, Uint32 face, int a) {
  float hw = size * 0.46f * (1 + sq), hh = size * 0.34f * (1 - sq);
  float base = cy + size * 0.34f, mid = base - hh;
  for (int y = (int)floorf(base - 2 * hh); y < (int)ceilf(base); y++) {
    float v = (y + 0.5f - mid) / hh;                           /* -1 top .. 1 bottom */
    if (v <= -1 || v >= 1) continue;
    float n = v < 0 ? 2.0f : 3.2f;
    float u = powf(1 - powf(fabsf(v), n), 1 / n) * hw;
    int x0 = (int)ceilf(cx - u), x1 = (int)floorf(cx + u);
    fill(x0, y, x1 - x0, 1, body, a);
    fill(x0 - 1, y, 1, 1, body, (int)(a * (x0 - (cx - u))));      /* anti-aliased ends */
    fill(x1, y, 1, 1, body, (int)(a * (cx + u - x1)));
  }
  float s = size / 44.0f, sx = s * (1 + sq), fy = mid + 1.5f * s * (1 - sq);
  int ga = g_alpha; g_alpha = 255;
  for (int k = -1; k <= 1; k += 2) {
    disc((int)lroundf(cx + k * 11.5f * sx), (int)lroundf(fy + 3.2f * s), (int)lroundf(2.6f * s), MOCHI_BLUSH, a * 215 / 255);
    disc((int)lroundf(cx + k * 6.5f * sx), (int)lroundf(fy - 1.2f * s), (int)lroundf(2.1f * s), face, a);
  }
  for (int k = 0; k < 8; k++) {                                   /* smile: lower arc */
    float t0 = 0.55f + k * 0.255f, t1 = t0 + 0.255f, r = 3.2f * s;
    line(cx + r * cosf(t0) * (1 + sq), fy + 0.6f * s + r * sinf(t0), cx + r * cosf(t1) * (1 + sq),
         fy + 0.6f * s + r * sinf(t1), 1.7f * s, face, a);
  }
  g_alpha = ga;
}
static void icon_bars(int x, int y, int level, Uint32 c, int dim) {      /* x,y = bottom left */
  for (int i = 0; i < 4; i++) { int h = 5 + i * 3; rrect(x + i * 6, y - h, 4, h, 2, c, i < level ? 255 : dim); }
}
static int sig_level(int dbm) { return dbm >= -55 ? 4 : dbm >= -65 ? 3 : dbm >= -75 ? 2 : 1; }
static void icon_lock(int cx, int cy, Uint32 c, Uint32 bg) {
  disc(cx, cy - 4, 6, c, 255); disc(cx, cy - 4, 4, bg, 255);
  rrect(cx - 7, cy - 2, 14, 10, 3, c, 255);
}
static void icon_wifi(int cx, int cy, Uint32 c) {                       /* fan of arcs */
  for (int k = 0; k < 3; k++) {
    float r = 6 + k * 6.5f;
    for (int i = 0; i < 8; i++) {
      float a0 = -2.36f + i * 0.196f, a1 = a0 + 0.196f;
      line(cx + r * cosf(a0), cy + 6 + r * sinf(a0), cx + r * cosf(a1), cy + 6 + r * sinf(a1), 3, c, 255);
    }
  }
  disc(cx, cy + 6, 3, c, 255);
}
static void spinner(int cx, int cy, int r, Uint32 c) {
  int head = (int)(now_ms() / 90) & 7;
  for (int i = 0; i < 8; i++) {
    float a = i * 0.7853982f;
    disc(cx + (int)lroundf(r * cosf(a)), cy + (int)lroundf(r * sinf(a)), r >= 12 ? 3 : 2, c,
         255 - ((head - i) & 7) * 28);
  }
}
static void big_check(int cx, int cy, Uint32 c) {
  line(cx - 12, cy + 1, cx - 4, cy + 9, 5, c, 255);
  line(cx - 4, cy + 9, cx + 13, cy - 9, 5, c, 255);
}

static int sfx_done;      /* (defined with the actions below) */
/* Wi-Fi screen state; the connect dialog lives on top of the network list */
static float a_wy, a_wscroll, a_conn;
static int conn_phase;                   /* 0 none, 1 connecting, 2 connected, 3 failed */
static int conn_keyok, conn_err;         /* password accepted; failure: 1 password, 2 no answer, 3 no address */
static Uint32 conn_at, conn_poll, conn_keyok_at;
static Net conn_net;
static int wifi_was_online;

static void conn_begin(void) {
  conn_phase = 1; conn_at = conn_poll = now_ms(); conn_keyok = 0; conn_err = 0;
}
static void open_wifi(void) {
  wifi_poll_status();
  if (wifi_state) { wifi_read_networks(); wifi_scan(); }
  wifi_sel = 0; a_wy = 0; a_wscroll = 0; conn_phase = 0;
}
static const char *wifi_status_text(void) {
  static char b[96];
  switch (wifi_state) {
  case 0: return "No adapter";
  case 1: return "Not connected";
  case 2: return "Connecting\xE2\x80\xA6";
  default: snprintf(b, sizeof b, "%s", wifi_ssid); return b;
  }
}
static void draw_wifi(void) {
  topbar("Wi-Fi");
  /* status card */
  int online = wifi_state == 3;
  rrect(24, 54, LW - 48, 72, 18, C_CARD, T_LIGHT ? 255 : 220);
  disc(66, 90, 24, online ? C_RING : mix(C_CARD, C_TEXT, 0.12f), 255);
  icon_wifi(66, 84, online ? C_ONRING : C_MUTED);
  char t1[120], t2[120];
  if (wifi_state == 0) { snprintf(t1, sizeof t1, "No Wi-Fi adapter"); snprintf(t2, sizeof t2, "Plug one in to download covers and set the clock"); }
  else if (online) { snprintf(t1, sizeof t1, "Connected to %s", wifi_ssid); snprintf(t2, sizeof t2, "Online  \xC2\xB7  %s", wifi_ip); }
  else if (wifi_state == 2) { snprintf(t1, sizeof t1, "Connecting\xE2\x80\xA6"); snprintf(t2, sizeof t2, "%s", *wifi_ssid ? wifi_ssid : "Getting an address"); }
  else { snprintf(t1, sizeof t1, "Not connected"); snprintf(t2, sizeof t2, "Pick a network below"); }
  text_fit(fTitle, t1, 104, 66, C_TEXT, LW - 150, 0);
  text_fit(fSmall, t2, 104, 96, C_MUTED, LW - 150, 0);

  if (wifi_state == 0) {                               /* illustration: a USB dongle */
    int cx = LW / 2, y = 152;
    rrect(cx - 18, y, 36, 30, 5, mix(C_MUTED, C_TEXT, 0.3f), 255);
    rrect(cx - 10, y + 8, 6, 6, 1, C_BG, 255); rrect(cx + 4, y + 8, 6, 6, 1, C_BG, 255);
    shadow(cx - 30, y + 28, 60, 96, 18, 70);
    rrect(cx - 30, y + 28, 60, 96, 18, C_RING, 255);
    disc(cx, y + 100, 5, C_ONRING, 200);
    icon_wifi(cx, y + 62, C_ONRING);
    text(fTitle, "Plug in a USB Wi-Fi adapter", cx, y + 142, C_TEXT, 1);
    text(fBodyR, "It starts by itself a few seconds later. Most Realtek,", cx, y + 174, C_MUTED, 1);
    text(fBodyR, "MediaTek and Ralink adapters work (OTG cable if needed).", cx, y + 195, C_MUTED, 1);
    static const char *const kv[] = {"B", "Back"};
    hints(NULL, kv, 1);
    return;
  }
  text(fSmall, "NETWORKS", 30, 140, C_MUTED, 0);
  if (wifi_scanning) spinner(LW - 40, 147, 7, C_MUTED);
  if (!nnets) {
    if (wifi_scanning) { spinner(LW / 2, 236, 14, C_RING); text(fBody, "Looking for networks\xE2\x80\xA6", LW / 2, 266, C_MUTED, 1); }
    else text(fBody, "No networks found  \xC2\xB7  press Y to look again", LW / 2, 250, C_MUTED, 1);
  } else {
    if (wifi_sel >= nnets) wifi_sel = nnets - 1;
    int vis = 5, first = wifi_sel - 2;
    if (first > nnets - vis) first = nnets - vis;
    if (first < 0) first = 0;
    a_wscroll = ease(a_wscroll, (float)first, 18);
    a_wy = ease(a_wy, (float)wifi_sel, 22);
    SDL_Rect clip = {0, 160, LW, LH - 40 - 164};
    SDL_RenderSetClipRect(R, &clip);
    int y0 = 164;
    float hy = y0 + (a_wy - a_wscroll) * 52;
    Uint32 selbg = mix(C_CARD, C_TEXT, T_LIGHT ? 0.02f : 0.06f);
    rrect(24 - 3, (int)lroundf(hy) - 3, LW - 48 + 6, 50, 17, C_RING, 255);
    rrect(24, (int)lroundf(hy), LW - 48, 44, 14, selbg, 255);
    for (int i = 0; i < nnets; i++) {
      float fy = y0 + (i - a_wscroll) * 52;
      if (fy < 110 || fy > LH) continue;
      int y = (int)lroundf(fy), sel = i == wifi_sel;
      if (!sel) rrect(24, y, LW - 48, 44, 14, C_CARD, T_LIGHT ? 255 : 170);
      Net *n = &nets[i];
      icon_bars(44, y + 30, sig_level(n->level), sel ? C_RING : C_TEXT, 50);
      int rx = LW - 44;
      if (n->secure) { icon_lock(rx - 7, y + 22, C_MUTED, sel ? selbg : C_CARD); rx -= 26; }
      if (n->current) {
        int pw = text_w(fSmall, "Connected") + 18;
        rrect(rx - pw, y + 11, pw, 22, 11, C_RING, 255);
        text(fSmall, "Connected", rx - pw / 2, y + 14, C_ONRING, 1);
        rx -= pw + 10;
      } else if (n->saved) rx -= 10 + text(fSmall, "Saved", rx, y + 14, C_MUTED, 2);
      text_fit(fBody, n->ssid, 82, y + 12, sel ? C_TEXT : mix(C_TEXT, C_MUTED, 0.3f), rx - 92, 0);
    }
    vgrad(0, LH - 40 - 34, LW, 30, C_BG, 0, 255);
    SDL_RenderSetClipRect(R, NULL);
  }
  if (conn_phase == 0) {
    const Net *n = nnets ? &nets[wifi_sel] : NULL;
    static const char *const kvf[] = {"A", "Connect", "X", "Forget", "Y", "Refresh", "B", "Back"};
    static const char *const kv[] = {"A", "Connect", "Y", "Refresh", "B", "Back"};
    static const char *const kvc[] = {"X", "Forget", "Y", "Refresh", "B", "Back"};
    if (n && n->current) hints(NULL, kvc, 3);
    else if (n && n->saved) hints(NULL, kvf, 4);
    else hints(NULL, nnets ? kv : kv + 2, nnets ? 3 : 2);
  }
  /* connect dialog */
  a_conn = ease(a_conn, conn_phase ? 1.0f : 0.0f, 18);
  if (a_conn > 0.01f) {
    fill(0, 0, LW, LH, 0, (int)(150 * a_conn));
    float sc = 0.94f + 0.06f * a_conn;
    int w = (int)(360 * sc), h = (int)(210 * sc), x = (LW - w) / 2, y = (LH - h) / 2;
    g_alpha = (int)(255 * a_conn);
    shadow(x, y, w, h, 22, (int)(140 * a_conn));
    rrect(x, y, w, h, 22, C_CARD, (int)(255 * a_conn));
    int cx = LW / 2, cy = y + 62;
    char l1[120] = "", l2[120] = "";
    if (conn_phase == 2) {
      float pop = SDL_clamp((now_ms() - conn_at) / 260.0f, 0.0f, 1.0f);
      disc(cx, cy, (int)(18 + 10 * pop), 0x30A46C, 255);
      if (pop > 0.5f) big_check(cx, cy, 0xFFFFFF);
      snprintf(l1, sizeof l1, "Connected"); snprintf(l2, sizeof l2, "%s", conn_net.ssid);
    } else if (conn_phase == 3) {
      disc(cx, cy, 28, 0xE5484D, 255);
      rrect(cx - 3, cy - 15, 6, 19, 3, 0xFFFFFF, 255); disc(cx, cy + 11, 3, 0xFFFFFF, 255);
      if (conn_err == 1) { snprintf(l1, sizeof l1, "Wrong password"); snprintf(l2, sizeof l2, "The network refused that password."); }
      else if (conn_err == 3) { snprintf(l1, sizeof l1, "Joined, but no address yet"); snprintf(l2, sizeof l2, "Saved. Mochi keeps asking the router."); }
      else { snprintf(l1, sizeof l1, "Couldn't reach %s", conn_net.ssid); snprintf(l2, sizeof l2, "Move closer to the router and retry."); }
    } else {
      spinner(cx, cy, 16, C_RING);
      snprintf(l1, sizeof l1, "Connecting to %s", conn_net.ssid);
      snprintf(l2, sizeof l2, conn_keyok ? "Password OK. Getting an address\xE2\x80\xA6" : "This takes a few seconds");
    }
    text_fit(fTitle, l1, cx, cy + 44, C_TEXT, w - 40, 1);
    text_fit(fBodyR, l2, cx, cy + 76, C_MUTED, w - 40, 1);
    g_alpha = 255;
    if (conn_phase == 3 && conn_err == 3) { static const char *const kv[] = {"A", "OK"}; hints(NULL, kv, 1); }
    else if (conn_phase == 3) { static const char *const kv[] = {"A", "Try again", "B", "Back"}; hints(NULL, kv, 2); }
  }
}

/* on-screen keyboard (Wi-Fi password) */
static const char *KB_ROWS[3][4] = {
  {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"},
  {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"},
  {"1234567890", "!@#$%^&*()", "-_=+[]{}\\|`~", ";:'\",.<>/?"},
};
static const int KB_SPW[5] = {84, 84, 210, 84, 110};    /* shift, symbols, space, delete, join */
static char kb_text[64];
static int kb_layout, kb_oneshot, kb_show, kr = 1, kc;
enum { KB_WIFI, KB_RA_USER, KB_RA_PASS, KB_SEARCH, KB_PIN_SET, KB_PIN_ENTER };
static int kb_purpose;
static const char *const KB_DONE[] = {"Join", "Next", "Sign in", "Show", "Save", "OK"};
static char ra_try_user[64], ra_try_pass[64], ra_err[120];   /* (achievements, below) */
static int ach_sel;
static void ra_login_start(void);
static Uint32 kb_typed_at, kb_err_at;
static float a_kx, a_ky, a_kw, a_kpress;
static int kb_cols(int r) { return r == 4 ? 5 : (int)strlen(KB_ROWS[kb_layout][r]); }
static SDL_Rect kb_rect(int r, int c) {
  SDL_Rect q = {0, 172 + r * 50, 0, 44};
  if (r == 4) {
    int x = 24;
    for (int i = 0; i < c; i++) x += KB_SPW[i] + 5;
    q.x = x; q.w = KB_SPW[c];
  } else {
    int n = kb_cols(r), kw = (LW - 48 - (n - 1) * 5) / n;
    if (kw > 54) kw = 54;
    q.w = kw; q.x = (LW - (n * kw + (n - 1) * 5)) / 2 + c * (kw + 5);
  }
  return q;
}
static void open_keyboard(void) {
  kb_text[0] = 0; kb_layout = 0; kb_oneshot = 0; kb_show = 0; kr = 1; kc = 0;
  SDL_Rect q = kb_rect(kr, kc); a_kx = (float)q.x; a_ky = (float)q.y; a_kw = (float)q.w;
}
static void icon_backspace(int cx, int cy, Uint32 c) {
  line(cx - 13, cy, cx - 5, cy - 8, 2.5f, c, 255); line(cx - 13, cy, cx - 5, cy + 8, 2.5f, c, 255);
  line(cx - 5, cy - 8, cx + 12, cy - 8, 2.5f, c, 255); line(cx - 5, cy + 8, cx + 12, cy + 8, 2.5f, c, 255);
  line(cx + 12, cy - 8, cx + 12, cy + 8, 2.5f, c, 255);
  line(cx - 1, cy - 4, cx + 7, cy + 4, 2, c, 255); line(cx - 1, cy + 4, cx + 7, cy - 4, 2, c, 255);
}
static void draw_keyboard(void) {
  topbar(kb_purpose == KB_WIFI ? "Wi-Fi" : kb_purpose == KB_SEARCH ? "All games" : kb_purpose == KB_PIN_SET ? "Settings" :
         kb_purpose == KB_PIN_ENTER ? "Settings are locked" : "Achievements");
  char title[120];
  if (kb_purpose == KB_SEARCH) snprintf(title, sizeof title, "Search games");
  else if (kb_purpose == KB_PIN_SET) snprintf(title, sizeof title, "New PIN: 4 to 8 numbers");
  else if (kb_purpose == KB_PIN_ENTER) snprintf(title, sizeof title, "Parent PIN");
  else if (kb_purpose == KB_RA_USER) snprintf(title, sizeof title, "RetroAchievements username");
  else if (kb_purpose == KB_RA_PASS) snprintf(title, sizeof title, "Password for %s", ra_try_user);
  else snprintf(title, sizeof title, "Password for \xE2\x80\x9C%s\xE2\x80\x9D", conn_net.ssid);
  text_fit(fTitle, title, 24, 50, C_TEXT, LW - 48, 0);
  /* field */
  Uint32 now = now_ms();
  int err = kb_err_at && now - kb_err_at < 2500;
  float shake = err && now - kb_err_at < 300 ? sinf((now - kb_err_at) / 22.0f) * 6 * (1 - (now - kb_err_at) / 300.0f) : 0;
  int fx = 24 + (int)lroundf(shake);
  rrect(fx - 2, 84, LW - 48 + 4, 56, 16, err ? 0xE5484D : C_RING, 255);
  rrect(fx, 86, LW - 48, 52, 14, C_CARD, 255);
  char shown[200]; size_t L = strlen(kb_text), j = 0;
  if (kb_show) snprintf(shown, sizeof shown, "%s", kb_text);
  else {
    for (size_t i = 0; i < L && j + 4 < sizeof shown; i++) {
      if (i == L - 1 && now - kb_typed_at < 1000) shown[j++] = kb_text[i];      /* last letter, briefly */
      else { memcpy(shown + j, "\xE2\x80\xA2", 3); j += 3; }
    }
    shown[j] = 0;
  }
  int maxw = LW - 48 - 130, tw = text_w(fBody, shown), tx = fx + 20;
  if (tw > maxw) tx -= tw - maxw;                       /* keep the end (and the caret) in view */
  SDL_Rect clip = {fx + 14, 86, maxw + 12, 52};
  SDL_RenderSetClipRect(R, &clip);
  if (L) text(fBody, shown, tx, 102, C_TEXT, 0);
  else text(fBodyR, kb_purpose == KB_SEARCH ? "Type part of a name" : kb_purpose == KB_RA_USER ? "Type your username" :
                     kb_purpose == KB_PIN_SET ? "Empty = no PIN" : kb_purpose == KB_PIN_ENTER ? "Type the PIN" : "Type the password", fx + 20, 103, C_MUTED, 0);
  if ((now / 530) % 2 == 0) rrect(tx + (L ? tw : 0) + 2, 100, 2, 24, 1, C_RING, 255);
  SDL_RenderSetClipRect(R, NULL);
  if (kb_purpose == KB_SEARCH && L) {                 /* live count of what matches */
    char cnt[48]; int k = search_hits(kb_text);
    if (k) snprintf(cnt, sizeof cnt, "%d game%s", k, k == 1 ? "" : "s"); else snprintf(cnt, sizeof cnt, "No match");
    text(fSmall, cnt, LW - 24 - 16, 105, k ? C_MUTED : 0xE5484D, 2);
  }
  if (kb_purpose != KB_RA_USER && kb_purpose != KB_SEARCH) {   /* a username / search is never hidden */
    int kx = LW - 24 - 16;
    kx -= text(fSmall, kb_show ? "Hide" : "Show", kx, 105, C_MUTED, 2) + 6;
    keycap(kx - 22, 103, "X");
  }
  if (err) text(fSmall, kb_purpose == KB_PIN_SET ? "Use 4 to 8 numbers, or nothing for no PIN" :
                       kb_purpose == KB_PIN_ENTER ? "That's not the PIN" : kb_purpose != KB_WIFI ? ra_err : conn_net.wep ? "This older network needs a 5 or 13 character key"
                                                     : "Wi-Fi passwords have at least 8 characters", 28, 148, 0xE5484D, 0);
  else if (kb_purpose == KB_RA_PASS) text(fSmall, "Only a sign-in token is kept on the console, never the password", 28, 148, C_MUTED, 0);
  else if (kb_purpose == KB_WIFI && conn_net.secure) text(fSmall, "Letters and symbols count, capitals too", 28, 148, C_MUTED, 0);
  /* keys: backgrounds, then the sliding focus pill, then the labels */
  for (int r = 0; r < 5; r++)
    for (int c = 0; c < kb_cols(r); c++) {
      SDL_Rect q = kb_rect(r, c);
      Uint32 bg = r == 4 && (c == 4 || (c == 0 && kb_layout == 1)) ? mix(C_CARD, C_RING, 0.35f) : C_CARD;
      rrect(q.x, q.y, q.w, q.h, 12, bg, T_LIGHT ? 255 : 230);
    }
  SDL_Rect fq = kb_rect(kr, kc);
  a_kx = ease(a_kx, (float)fq.x, 26); a_ky = ease(a_ky, (float)fq.y, 26); a_kw = ease(a_kw, (float)fq.w, 26);
  a_kpress = ease(a_kpress, 0, 14);
  int px = (int)lroundf(a_kx), py = (int)lroundf(a_ky), pw = (int)lroundf(a_kw), ins = (int)lroundf(a_kpress * 3);
  shadow(px, py, pw, 44, 12, 80);
  rrect(px + ins, py + ins, pw - 2 * ins, 44 - 2 * ins, 12, C_RING, 255);
  for (int r = 0; r < 5; r++)
    for (int c = 0; c < kb_cols(r); c++) {
      SDL_Rect q = kb_rect(r, c);
      int foc = r == kr && c == kc;
      Uint32 tc = foc ? C_ONRING : C_TEXT;
      int cx = q.x + q.w / 2;
      if (r < 4) {
        char s[2] = {KB_ROWS[kb_layout][r][c], 0};
        text(fTitle, s, cx, q.y + 9, tc, 1);
      } else if (c == 0) {
        text(fSmall, kb_layout == 2 ? "" : "Shift", cx, q.y + 14, tc, 1);
        if (kb_layout == 1 && !kb_oneshot) rrect(cx - 12, q.y + 33, 24, 3, 1, tc, 255);   /* caps lock */
      } else if (c == 1) text(fSmall, kb_layout == 2 ? "abc" : "#+=", cx, q.y + 14, tc, 1);
      else if (c == 2) text(fSmall, "space", cx, q.y + 14, tc, 1);
      else if (c == 3) icon_backspace(cx, q.y + 22, tc);
      else text(fBody, KB_DONE[kb_purpose], cx, q.y + 12, tc, 1);
    }
  const char *kv[] = {"A", "Type", "B", "Delete", "Y", "Shift", "START", KB_DONE[kb_purpose]};
  hints(NULL, kv, 4);
}
static void toast(const char *m);
static void kb_join(void) {
  if (kb_purpose == KB_PIN_SET) {                 /* Settings > Parent PIN */
    size_t L = strlen(kb_text); int ok = L == 0 || (L >= 4 && L <= 8);
    for (size_t i = 0; i < L; i++) if (!isdigit((unsigned char)kb_text[i])) ok = 0;
    if (!ok) { kb_err_at = now_ms() ? now_ms() : 1; play(S_BUMP); sfx_done = 1; return; }
    if (L) { set_pin = atoi(kb_text); set_pinlen = (int)L; toast("PIN saved"); }
    else { set_pin = -1; set_pinlen = 0; toast("PIN turned off"); }
    settings_save();
    memset(kb_text, 0, sizeof kb_text);
    screen = SETTINGS; play(S_SELECT); sfx_done = 1;
    return;
  }
  if (kb_purpose == KB_PIN_ENTER) {               /* unlock Settings in kids mode */
    char want[16]; snprintf(want, sizeof want, "%0*d", set_pinlen, set_pin);
    if (strcmp(kb_text, want)) {
      memset(kb_text, 0, sizeof kb_text);
      kb_err_at = now_ms() ? now_ms() : 1; play(S_BUMP); sfx_done = 1; return;
    }
    memset(kb_text, 0, sizeof kb_text);
    unlocked = 1; screen = HOME; hrow = 1; bsel = BTN_SETTINGS_POS; play(S_SELECT); sfx_done = 1;
    return;
  }
  if (kb_purpose == KB_SEARCH) {                  /* show the matches (empty: everything) */
    snprintf(search_q, sizeof search_q, "%s", kb_text);
    screen = ALL; asel = 0;
    play(S_SELECT); sfx_done = 1;
    return;
  }
  if (kb_purpose == KB_RA_USER) {                 /* username -> password */
    if (!*kb_text) { play(S_BUMP); sfx_done = 1; return; }
    snprintf(ra_try_user, sizeof ra_try_user, "%s", kb_text);
    open_keyboard(); kb_purpose = KB_RA_PASS; kb_show = 0;
    play(S_SELECT); sfx_done = 1;
    return;
  }
  if (kb_purpose == KB_RA_PASS) {
    if (!*kb_text) { play(S_BUMP); sfx_done = 1; return; }
    snprintf(ra_try_pass, sizeof ra_try_pass, "%s", kb_text);
    memset(kb_text, 0, sizeof kb_text);
    ra_login_start();
    screen = ACHIEV; ach_sel = 0;
    play(S_SELECT); sfx_done = 1;
    return;
  }
  size_t pl = strlen(kb_text);                     /* WPA: 8-63 characters (or 64 hex); WEP: 5 or 13 */
  if (conn_net.secure && (conn_net.wep ? pl != 5 && pl != 13 : pl < 8)) {
    kb_err_at = now_ms() ? now_ms() : 1; play(S_BUMP); sfx_done = 1; return;
  }
  wifi_connect(&conn_net, kb_text);
  conn_begin();
  screen = WIFI;
  play(S_SELECT); sfx_done = 1;
}
static void kb_press(void) {
  size_t L = strlen(kb_text);
  if (kr < 4) {
    if (L + 1 < sizeof kb_text) {
      kb_text[L] = KB_ROWS[kb_layout][kr][kc]; kb_text[L + 1] = 0; kb_typed_at = now_ms();
      if (kb_layout == 1 && kb_oneshot) { kb_layout = 0; kb_oneshot = 0; }
    }
  } else if (kc == 0) {
    if (kb_layout == 0) { kb_layout = 1; kb_oneshot = 1; }
    else if (kb_layout == 1 && kb_oneshot) kb_oneshot = 0;         /* second tap: caps lock */
    else if (kb_layout == 1) kb_layout = 0;
  } else if (kc == 1) { kb_layout = kb_layout == 2 ? 0 : 2; kb_oneshot = 0; }
  else if (kc == 2) { if (L + 1 < sizeof kb_text) { kb_text[L] = ' '; kb_text[L + 1] = 0; kb_typed_at = now_ms(); } }
  else if (kc == 3) { if (L) kb_text[L - 1] = 0; }
  else kb_join();
  if (kr < 4 && kc >= kb_cols(kr)) kc = kb_cols(kr) - 1;          /* layouts differ in width */
  a_kpress = 1;
}
static void kb_move_row(int nr) {          /* keep the column under the same spot */
  SDL_Rect q = kb_rect(kr, kc);
  int cx = q.x + q.w / 2, best = 0, bd = 1 << 30;
  for (int c = 0; c < kb_cols(nr); c++) {
    SDL_Rect t = kb_rect(nr, c);
    int d = abs(t.x + t.w / 2 - cx);
    if (d < bd) { bd = d; best = c; }
  }
  kr = nr; kc = best;
}

/* covers screen */
static float a_pop[8];
static int cov_seen_seq, cov_recent[8], ncov_recent;
static void draw_covers(void) {
  topbar("Game covers");
  int busy = SDL_AtomicGet(&cov_busy), have = cov_count();
  int total = SDL_AtomicGet(&cov_total), done = SDL_AtomicGet(&cov_done), found = SDL_AtomicGet(&cov_found);
  int phase = SDL_AtomicGet(&cov_phase);
  rrect(24, 54, LW - 48, 132, 18, C_CARD, T_LIGHT ? 255 : 220);
  char big[96], sub[160] = "";
  snprintf(big, sizeof big, "%d of %d games have a cover", have, ngames);
  text_fit(fBig, big, 44, 70, C_TEXT, LW - 88, 0);
  if (busy) {
    if (phase == CP_CLOCK) snprintf(sub, sizeof sub, "Setting the clock\xE2\x80\xA6");
    else if (phase == CP_INDEX) snprintf(sub, sizeof sub, "Getting the %s cover list\xE2\x80\xA6", SYSTEMS[SDL_AtomicGet(&cov_sys)].label);
    else snprintf(sub, sizeof sub, "Downloading  \xC2\xB7  %d of %d checked  \xC2\xB7  %d found", done, total, found);
    float p = total ? (float)done / total : 0;
    static float a_prog; a_prog = ease(a_prog, p, 8);
    rrect(44, 150, LW - 88, 8, 4, C_TEXT, 30);
    rrect(44, 150, SDL_max(8, (int)((LW - 88) * a_prog)), 8, 4, C_RING, 255);
    spinner(LW - 58, 81, 8, C_RING);
  } else if (phase == CP_DONE) {
    if (found) snprintf(sub, sizeof sub, "Done  \xC2\xB7  %d new cover%s", found, found == 1 ? "" : "s");
    else if (total) snprintf(sub, sizeof sub, "Done  \xC2\xB7  no new covers (unusual file names are harder to match)");
    else snprintf(sub, sizeof sub, "All done  \xC2\xB7  every game we could match has a cover");
  } else if (phase == CP_ERROR) snprintf(sub, sizeof sub, "%s  \xC2\xB7  check the Wi-Fi and try again", cov_err);
  else if (wifi_state != 3) snprintf(sub, sizeof sub, "Connect to Wi-Fi to download box art for your games");
  else snprintf(sub, sizeof sub, "Box art from the libretro thumbnail library, matched by file name");
  text_fit(fSmall, sub, 44, busy ? 114 : 118, C_MUTED, LW - 88, 0);
  if (!busy && have < ngames && wifi_state == 3)
    text(fSmall, "Covers download by themselves when Wi-Fi connects", 44, 150, mix(C_MUTED, C_BG, 0.3f), 0);

  /* the latest covers pop in; otherwise a few of the ones you have */
  int show[5], ns = 0;
  for (int i = 0; i < ncov_recent && ns < 5; i++) show[ns++] = cov_recent[i];
  for (int i = 0; i < norder && ns < 5; i++) {
    int g = order[i], dup = 0;
    for (int k = 0; k < ns; k++) dup |= show[k] == g;
    if (!dup && cov_have[g]) show[ns++] = g;
  }
  text(fSmall, ncov_recent ? "JUST FOUND" : "YOUR COVERS", 30, 206, C_MUTED, 0);
  if (!ns) {
    for (int k = 0; k < 5; k++) rrect(AX0 + k * (AT + AGAP), 230, AT, AT, 14, C_CARD, T_LIGHT ? 255 : 120);
    text(fBodyR, wifi_state == 3 ? "Press A to look for covers" : "Covers will show up here", LW / 2, 346, C_MUTED, 1);
  }
  for (int k = 0; k < ns; k++) {
    int g = show[k];
    a_pop[k] = ease(a_pop[k], 1, 10);
    float s = 0.7f + 0.3f * a_pop[k];
    int sz = (int)(AT * s), x = AX0 + k * (AT + AGAP) + (AT - sz) / 2, y = 230 + (AT - sz) / 2;
    SDL_Texture *bg, *ct = cover(g, &bg);
    g_alpha = (int)(255 * a_pop[k]);
    shadow(x, y, sz, sz, 14, (int)(90 * a_pop[k]));
    if (ct) { cover_square(ct, bg, x, y, sz); corners(x, y, sz, sz, 14, C_BG, 255, 1); }
    text_fit(fSmall, games[g].title, AX0 + k * (AT + AGAP) + AT / 2, 338, C_MUTED, AT, 1);
    g_alpha = 255;
  }
  static const char *const kvr[] = {"A", "Find covers", "Y", "Retry missing", "B", "Back"};
  static const char *const kvw[] = {"A", "Wi-Fi settings", "B", "Back"};
  static const char *const kvb[] = {"B", "Back"};
  if (busy) hints("Keeps going in the background", kvb, 1);
  else if (wifi_state != 3) hints(NULL, kvw, 2);
  else hints(NULL, kvr, 3);
}
/* main loop: pick up covers the worker finished (texture reload + pop-in) */
static void covers_tick(void) {
  int seq = SDL_AtomicGet(&cov_newseq);
  if (seq == cov_seen_seq) return;
  for (int i = 0; i < ngames; i++) {            /* source of truth: the files themselves */
    char p[400]; cover_path(i, p, sizeof p);
    int h = !access(p, F_OK);
    if (h && !cov_have[i]) cover_forget(i);
    cov_have[i] = (unsigned char)h;
  }
  if (seq - cov_seen_seq > 8) cov_seen_seq = seq - 8;   /* only the latest 8 pop in */
  while (cov_seen_seq < seq) {
    int g = cov_new[cov_seen_seq % 8];
    cov_seen_seq++;
    if (g < 0 || g >= ngames) continue;
    memmove(cov_recent + 1, cov_recent, sizeof cov_recent - sizeof cov_recent[0]);
    memmove(a_pop + 1, a_pop, sizeof a_pop - sizeof a_pop[0]);
    cov_recent[0] = g; a_pop[0] = 0;
    if (ncov_recent < 8) ncov_recent++;
  }
}
static void covers_auto(void) {             /* once per boot, when Wi-Fi comes up */
  if (access("/tmp/xumm-covers-auto", F_OK) == 0 || cov_count() >= ngames) return;
  FILE *f = fopen("/tmp/xumm-covers-auto", "w"); if (f) fclose(f);
  covers_start(0);
}

/* ---------------------------------------------------------------- Add games (phone / PC)
 * While this page is open, `xumm-launcher --webd <code>` (webd.c) serves web/index.html on
 * port 80: anyone on the same Wi-Fi who types the 4-digit code can send games and BIOS
 * files. Leaving the page stops the server; if files arrived, the launcher restarts so
 * Home lists them (session.sh treats the "restart" action as "start the launcher again"). */
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <signal.h>
static pid_t web_pid;
static char web_pin[8], web_ip[48], web_line[300];
static int web_changes;
static Uint32 web_poll_at;
static void web_find_ip(void) {
  web_ip[0] = 0;
#ifdef PREVIEW
  if (getenv("XUMM_IP")) { snprintf(web_ip, sizeof web_ip, "%s", getenv("XUMM_IP")); return; }
#endif
  struct ifaddrs *ifs, *i;
  if (getifaddrs(&ifs)) return;
  for (i = ifs; i; i = i->ifa_next)
    if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && !(i->ifa_flags & IFF_LOOPBACK) && (i->ifa_flags & IFF_UP)) {
      inet_ntop(AF_INET, &((struct sockaddr_in *)i->ifa_addr)->sin_addr, web_ip, sizeof web_ip);
      break;
    }
  freeifaddrs(ifs);
}
static void web_start(void) {
  if (web_pid > 0 || wifi_state != 3) return;
  srand((unsigned)time(NULL) ^ ((unsigned)getpid() << 8) ^ now_ms());
  snprintf(web_pin, sizeof web_pin, "%04d", rand() % 10000);
  unlink("/tmp/xumm-web-status");
  web_changes = 0; web_line[0] = 0;
  web_find_ip();
  pid_t p = fork();
  if (p == 0) {
    for (int fd = 3; fd < 1024; fd++) close(fd);      /* not the display / input / sound */
    execl("/proc/self/exe", "xumm-launcher", "--webd", web_pin, (char *)NULL);
    _exit(127);
  }
  web_pid = p > 0 ? p : 0;
}
static void web_stop(void) {
  if (web_pid <= 0) return;
  kill(web_pid, SIGTERM);
  waitpid(web_pid, NULL, 0);
  web_pid = 0;
}
static void web_tick(void) {                       /* main loop: progress from the server */
  if (web_pid <= 0 || now_ms() - web_poll_at < 200) return;
  web_poll_at = now_ms();
  FILE *f = fopen("/tmp/xumm-web-status", "r");
  if (!f) return;
  if (!fgets(web_line, sizeof web_line, f)) web_line[0] = 0;
  fclose(f);
  web_line[strcspn(web_line, "\n")] = 0;
  int n;
  if (web_line[0] == 'D' && sscanf(web_line + 2, "%d", &n) == 1) web_changes = n;
  if (wifi_state == 3 && !web_ip[0]) web_find_ip();
}
static void draw_web(void) {
  topbar("Add games");
  static const char *const kvw[] = {"A", "Wi-Fi settings", "B", "Back"};
  static const char *const kvd[] = {"B", "Done"};
  if (wifi_state != 3 || web_pid <= 0) {
    rrect(24, 54, LW - 48, 132, 18, C_CARD, T_LIGHT ? 255 : 220);
    text(fBig, "Connect to Wi-Fi first", 44, 74, C_TEXT, 0);
    text_fit(fSmall, "A phone or computer on the same Wi-Fi can then send games straight to the console,",
             44, 118, C_MUTED, LW - 88, 0);
    text_fit(fSmall, "no need to take the card out.", 44, 138, C_MUTED, LW - 88, 0);
    hints(NULL, kvw, 2);
    return;
  }
  rrect(24, 54, LW - 48, 184, 18, C_CARD, T_LIGHT ? 255 : 220);
  text(fSmall, "ON YOUR PHONE OR COMPUTER, OPEN", 44, 70, C_MUTED, 0);
  char url[80];
  snprintf(url, sizeof url, "http://%s", web_ip[0] ? web_ip : "\xE2\x80\xA6");
  text_fit(fHuge, url, 44, 90, C_RING, LW - 88, 0);
  text(fSmall, "THEN TYPE THIS CODE", 44, 146, C_MUTED, 0);
  for (int k = 0; k < 4; k++) {
    int x = 44 + k * 52;
    rrect(x, 168, 44, 54, 12, C_BG, T_LIGHT ? 255 : 200);
    char d[2] = {web_pin[k], 0};
    text(fHuge, d, x + 22, 175, C_TEXT, 1);
  }
  /* what's happening */
  rrect(24, 252, LW - 48, 112, 18, C_CARD, T_LIGHT ? 255 : 220);
  long long done = 0, total = 0; char name[200] = "";
  if (web_line[0] == 'R' && sscanf(web_line + 2, "%lld %lld %199[^\n]", &done, &total, name) >= 2 && total > 0) {
    char t[260]; snprintf(t, sizeof t, "Receiving %s", name);
    text_fit(fBody, t, 44, 272, C_TEXT, LW - 88 - 60, 0);
    char pct[16]; snprintf(pct, sizeof pct, "%d%%", (int)(100 * done / total));
    text(fBody, pct, LW - 44, 272, C_RING, 2);
    static float a_wp; a_wp = ease(a_wp, (float)done / total, 10);
    rrect(44, 306, LW - 88, 8, 4, C_TEXT, 30);
    rrect(44, 306, SDL_max(8, (int)((LW - 88) * a_wp)), 8, 4, C_RING, 255);
    char sz[80]; snprintf(sz, sizeof sz, "%.0f of %.0f MB", done / 1e6, total / 1e6);
    text(fSmall, sz, 44, 326, C_MUTED, 0);
    spinner(LW - 58, 336, 7, C_RING);
  } else if (web_line[0] == 'E') {
    text(fBody, "The sharing service didn't start", 44, 272, 0xE5484D, 0);
    text_fit(fSmall, web_line + 2, 44, 300, C_MUTED, LW - 88, 0);
  } else if (web_changes > 0) {
    char t[120]; snprintf(t, sizeof t, "\xE2\x9C\x93  %d file%s added", web_changes, web_changes == 1 ? "" : "s");
    text(fBig, t, 44, 270, C_RING, 0);
    sscanf(web_line, "D %*d %199[^\n]", name);
    if (*name) { char l[260]; snprintf(l, sizeof l, "Last: %s", name); text_fit(fSmall, l, 44, 312, C_MUTED, LW - 88, 0); }
    text(fSmall, "Press B when you're done: your games appear on Home.", 44, 334, C_MUTED, 0);
  } else {
    text(fBody, "Waiting for files", 44, 272, C_TEXT, 0);
    float ph = (now_ms() % 1400) / 1400.0f;
    for (int k = 0; k < 3; k++) {
      float a = 0.35f + 0.65f * fabsf(sinf((ph - k * 0.18f) * 3.14159f));
      disc(44 + text_w(fBody, "Waiting for files") + 10 + k * 10, 284, 3, C_RING, (int)(255 * a));
    }
    text_fit(fSmall, "Pick the system on the page (or let Mochi decide) and drop your games in.", 44, 306, C_MUTED, LW - 88, 0);
    text_fit(fSmall, "BIOS files the same way. Your saves and screenshots can be downloaded there too.", 44, 326, C_MUTED, LW - 88, 0);
  }
  text_fit(fSmall, "Phone and console must be on the same Wi-Fi. Keep this page open while sending.",
           24, LH - 40 - 18, C_MUTED, LW - 48, 0);
  hints(NULL, kvd, 1);
}

/* ---------------------------------------------------------------- toast (one-line message) */
static char toast_msg[160];
static Uint32 toast_at;
static void toast(const char *m) { snprintf(toast_msg, sizeof toast_msg, "%s", m); toast_at = now_ms() ? now_ms() : 1; }
static void draw_toast(void) {
  static float a;
  a = ease(a, toast_at && now_ms() - toast_at < 3200 ? 1.0f : 0.0f, 12);
  if (a < 0.01f) return;
  int tw = text_w(fBody, toast_msg) + 48; if (tw > LW - 40) tw = LW - 40;
  int tx = (LW - tw) / 2, ty = LH - 112 + (int)lroundf((1 - a) * 16);
  g_alpha = (int)(255 * a);
  shadow(tx, ty, tw, 44, 22, (int)(120 * a));
  rrect(tx, ty, tw, 44, 22, C_TEXT, (int)(245 * a));
  text_fit(fBody, toast_msg, LW / 2, ty + 12, C_BG, tw - 32, 1);
  g_alpha = 255;
}

/* ---------------------------------------------------------------- BIOS files */
#ifndef BIOSDIR
#define BIOSDIR "/media/sd1/bios"
#endif
/* SYSTEMS[].bios: "a|b" = any of these in the bios folder (Neo Geo: also next to the game) */
static int bios_ok(int g, char *missing, size_t n) {
  const char *want = SYSTEMS[games[g].sys].bios;
  if (!want) return 1;
  char list[200]; snprintf(list, sizeof list, "%s", want);
  snprintf(missing, n, "%.*s", (int)strcspn(list, "|"), list);
  char *save = NULL;
  for (char *b = strtok_r(list, "|", &save); b; b = strtok_r(NULL, "|", &save)) {
    char p[700]; snprintf(p, sizeof p, BIOSDIR "/%s", b);
    if (!access(p, F_OK)) return 1;
    const char *sl = strrchr(games[g].path, '/');
    snprintf(p, sizeof p, "%.*s/%s", (int)(sl ? sl - games[g].path : 0), games[g].path, b);
    if (!access(p, F_OK)) return 1;
  }
  return 0;
}

/* ---------------------------------------------------------------- game menu + saves
 * Saves are kept in sets: the current one (what Resume loads) and up to 3 earlier ones,
 * rotated by session.sh after every play: saves/.backup/<rom>.srm.N,
 * states/.backup/<rom>.state.auto.N (+ .N.png). Restoring or starting over first pushes
 * the current set into the backups, so nothing is ever lost. */
enum { GM_CHEATS, GM_SAVES, GM_TWEAKS, GM_FRESH, GM_DELETE, NGM };
static int gm_game = -1, gm_from, gm_sel, gm_tweak;
static float a_gm, a_gmy;
static int sv_sel, sv_n, sv_set[4];
static float a_svy;
static SDL_Texture *sv_tex[4];
static time_t sv_time[4];
static int sv_has_srm[4];

static void set_paths(int g, int k, char *srm, char *st, char *png, size_t n) {   /* k 0 = current */
  char b[300]; base_name(games[g].path, b, sizeof b);
  if (k == 0) {
    snprintf(srm, n, DATA "/saves/%s.srm", b); snprintf(st, n, DATA "/states/%s.state.auto", b);
    snprintf(png, n, DATA "/states/%s.state.auto.png", b);
  } else {
    snprintf(srm, n, DATA "/saves/.backup/%s.srm.%d", b, k);
    snprintf(st, n, DATA "/states/.backup/%s.state.auto.%d", b, k);
    snprintf(png, n, DATA "/states/.backup/%s.state.auto.%d.png", b, k);
  }
}
static int copy_file(const char *a, const char *b) {
  FILE *in = fopen(a, "rb"), *out = in ? fopen(b, "wb") : NULL;
  int ok = in && out; char buf[65536]; size_t r;
  while (ok && (r = fread(buf, 1, sizeof buf, in)) > 0) ok = fwrite(buf, 1, r, out) == r;
  if (in) fclose(in);
  if (out && fclose(out)) ok = 0;
  if (!ok && out) unlink(b);
  return ok;
}
static void mv_or_rm(const char *a, const char *b) { if (access(a, F_OK)) unlink(b); else rename(a, b); }
/* push the current set into backup 1 (2->3, 1->2); the srm is copied (the game keeps it),
 * the resume point is moved unless keep_state */
static void push_current(int g, int keep_state) {
  char s[4][3][600];
  for (int k = 0; k < 4; k++) set_paths(g, k, s[k][0], s[k][1], s[k][2], sizeof s[k][0]);
  mkdir(DATA "/saves/.backup", 0755); mkdir(DATA "/states/.backup", 0755);
  if (access(s[0][0], F_OK) && access(s[0][1], F_OK)) return;          /* nothing saved yet */
  for (int k = 3; k >= 2; k--) for (int c = 0; c < 3; c++) mv_or_rm(s[k - 1][c], s[k][c]);
  if (access(s[0][0], F_OK) || !copy_file(s[0][0], s[1][0])) unlink(s[1][0]);
  for (int c = 1; c < 3; c++) {
    if (keep_state) { if (access(s[0][c], F_OK) || !copy_file(s[0][c], s[1][c])) unlink(s[1][c]); }
    else mv_or_rm(s[0][c], s[1][c]);
  }
}
static void saves_unload(void) {
  for (int i = 0; i < 4; i++) { if (sv_tex[i]) SDL_DestroyTexture(sv_tex[i]); sv_tex[i] = NULL; }
}
static void saves_load(int g) {
  saves_unload(); sv_n = 0;
  for (int k = 0; k < 4; k++) {
    char srm[600], st[600], png[600]; struct stat a, b;
    set_paths(g, k, srm, st, png, sizeof srm);
    int hs = !stat(st, &a), hr = !stat(srm, &b);
    if (!hs && !hr) continue;
    sv_set[sv_n] = k; sv_has_srm[sv_n] = hr;
    sv_time[sv_n] = hs ? a.st_mtime : b.st_mtime;
    SDL_Surface *sf = IMG_Load(png);
    if (sf) { sv_tex[sv_n] = SDL_CreateTextureFromSurface(R, sf); SDL_FreeSurface(sf);
              if (sv_tex[sv_n]) SDL_SetTextureScaleMode(sv_tex[sv_n], SDL_ScaleModeLinear); }
    sv_n++;
  }
  if (sv_sel >= sv_n) sv_sel = sv_n ? sv_n - 1 : 0;
}
static void restore_set(int g, int k) {
  char s[3][600], t[3][600], tmp[3][620];
  set_paths(g, k, s[0], s[1], s[2], sizeof s[0]);
  for (int c = 0; c < 3; c++) { snprintf(tmp[c], sizeof tmp[c], "%s.restore", s[c]); if (access(s[c], F_OK) || !copy_file(s[c], tmp[c])) unlink(tmp[c]); }
  push_current(g, 0);
  set_paths(g, 0, t[0], t[1], t[2], sizeof t[0]);
  for (int c = 0; c < 3; c++) mv_or_rm(tmp[c], t[c]);
  sync();
  art_tried[g] = 0; if (art_tex[g]) { SDL_DestroyTexture(art_tex[g]); art_tex[g] = NULL; }
}
static void when(time_t t, char *out, size_t n) {
  time_t now = time(NULL);
  long d = (long)(now - t);
  if (!clock_ok() || d < 0) { snprintf(out, n, "Saved"); return; }
  if (d < 90) snprintf(out, n, "Just now");
  else if (d < 3600) snprintf(out, n, "%ld min ago", d / 60);
  else if (d < 86400) snprintf(out, n, "%ld h ago", d / 3600);
  else if (d < 2 * 86400) snprintf(out, n, "Yesterday");
  else snprintf(out, n, "%ld days ago", d / 86400);
}

/* Album: the screenshots taken in games (G + R -> <DATA>/screenshots, RetroArch names them
 * "<game>-YYMMDD-HHMMSS.png"), newest first. Pictures load lazily, two per frame, and only
 * those near the screen stay in memory. */
#define NSHOT 400
typedef struct { char name[200]; time_t t; } Shot;
static Shot al[NSHOT];
static SDL_Texture *al_tex[NSHOT];
static signed char al_tried[NSHOT];
static int al_n, al_sel, al_view, al_confirm, al_csel, al_budget;
static float a_alrow, a_alc, a_aly, a_almodal;
static int shot_cmp(const void *a, const void *b) {
  const Shot *x = a, *y = b;
  return x->t < y->t ? 1 : x->t > y->t ? -1 : strcmp(y->name, x->name);
}
static void al_free(int i) {
  if (al_tex[i]) SDL_DestroyTexture(al_tex[i]);
  al_tex[i] = NULL; al_tried[i] = 0;
}
static void album_load(void) {
  for (int i = 0; i < NSHOT; i++) al_free(i);
  al_n = 0;
  DIR *d = opendir(DATA "/screenshots"); struct dirent *e;
  while (d && al_n < NSHOT && (e = readdir(d))) {
    const char *x = strrchr(e->d_name, '.');
    if (e->d_name[0] == '.' || !x || strcasecmp(x, ".png") || strlen(e->d_name) >= sizeof al[0].name) continue;
    char p[400]; struct stat st;
    snprintf(p, sizeof p, DATA "/screenshots/%s", e->d_name);
    if (stat(p, &st) || !S_ISREG(st.st_mode)) continue;
    snprintf(al[al_n].name, sizeof al[0].name, "%s", e->d_name); al[al_n].t = st.st_mtime; al_n++;
  }
  if (d) closedir(d);
  qsort(al, al_n, sizeof al[0], shot_cmp);
  if (al_sel >= al_n) al_sel = al_n ? al_n - 1 : 0;
}
static SDL_Texture *al_get(int i) {
  if (i < 0 || i >= al_n) return NULL;
  if (al_tried[i] || al_budget <= 0) return al_tex[i];
  al_budget--; al_tried[i] = 1;
  char p[400]; snprintf(p, sizeof p, DATA "/screenshots/%s", al[i].name);
  SDL_Surface *sf = IMG_Load(p);
  if (sf) {
    al_tex[i] = SDL_CreateTextureFromSurface(R, sf); SDL_FreeSurface(sf);
    if (al_tex[i]) SDL_SetTextureScaleMode(al_tex[i], SDL_ScaleModeLinear);
  }
  return al_tex[i];
}
static void al_game(int i, char *out, size_t n) {        /* "Fox 2 (USA)-261206-143005.png" -> "Fox 2" */
  char b[200]; snprintf(b, sizeof b, "%s", al[i].name);
  char *x = strrchr(b, '.'); if (x) *x = 0;
  size_t L = strlen(b);
  if (L > 14 && b[L - 14] == '-' && b[L - 7] == '-') {
    int ok = 1;
    for (size_t k = L - 13; k < L; k++) if (k != L - 7 && !isdigit((unsigned char)b[k])) ok = 0;
    if (ok) b[L - 14] = 0;
  }
  strcat(b, ".x");                                     /* nice_title drops the last extension */
  nice_title(b, out, n);
  if (!*out) snprintf(out, n, "Screenshot");
}
static void al_when(int i, char *out, size_t n) {
  if (!clock_ok()) { snprintf(out, n, "Screenshot %d of %d", i + 1, al_n); return; }
  struct tm tm; localtime_r(&al[i].t, &tm);
  char c[16]; fmt_clock(&tm, c, sizeof c);
  snprintf(out, n, "%d %.3s %d, %s", tm.tm_mday, MONTHS[tm.tm_mon], tm.tm_year + 1900, c);
}
static void al_fit(SDL_Texture *t, SDL_Rect box, int cover) {   /* cover: crop to fill, else letterbox */
  int tw, th; SDL_QueryTexture(t, NULL, NULL, &tw, &th);
  if (tw <= 0 || th <= 0) return;
  if (cover) {
    SDL_Rect src = {0, 0, tw, th};
    if ((long)tw * box.h > (long)th * box.w) { src.w = th * box.w / box.h; src.x = (tw - src.w) / 2; }
    else { src.h = tw * box.h / box.w; src.y = (th - src.h) / 2; }
    SDL_RenderCopy(R, t, &src, &box);
  } else {
    SDL_Rect d = box;
    if ((long)tw * box.h > (long)th * box.w) { d.h = th * box.w / tw; d.y += (box.h - d.h) / 2; }
    else { d.w = tw * box.h / th; d.x += (box.w - d.w) / 2; }
    SDL_RenderCopy(R, t, NULL, &d);
  }
}
#define AL_COLS 4
#define AL_W 136
#define AL_H 102
#define AL_STEP 118
static void draw_album(void) {
  al_budget = 2;
  char t[200];
  if (!al_n) {
    topbar("Album");
    rrect(LW / 2 - 36, 150, 72, 72, 20, C_CARD, 255);
    rrect(LW / 2 - 18, 170, 36, 28, 5, C_MUTED, 255);                 /* a little picture */
    disc(LW / 2 - 7, 180, 4, C_CARD, 255);
    line(LW / 2 - 13, 194, LW / 2 - 2, 185, 3, C_CARD, 255);
    line(LW / 2 - 2, 185, LW / 2 + 12, 194, 3, C_CARD, 255);
    text(fTitle, "No screenshots yet", LW / 2, 244, C_TEXT, 1);
    text(fBodyR, "In a game, hold G and press R to take one.", LW / 2, 276, C_MUTED, 1);
    static const char *const kv[] = {"B", "Back"};
    hints(NULL, kv, 1);
    return;
  }
  if (al_sel >= al_n) al_sel = al_n - 1;
  if (al_view) {                                       /* one picture, as big as it gets */
    for (int i = 0; i < al_n; i++) if (i < al_sel - 1 || i > al_sel + 1) { if (al_tex[i]) al_free(i); }
    fill(0, 0, LW, LH - 40, 0, 255);
    SDL_Texture *tx = al_get(al_sel);
    if (tx) al_fit(tx, (SDL_Rect){0, 0, LW, LH - 40}, 0);
    else spinner(LW / 2, (LH - 40) / 2, 14, 0xFFFFFF);
    al_get(al_sel + 1); al_get(al_sel - 1);           /* neighbours: browsing feels instant */
    vgrad(0, 0, LW, 70, 0, 200, 0);
    al_game(al_sel, t, sizeof t);
    text_fit(fTitle, t, 24, 14, 0xFFFFFF, LW - 48, 0);
    char w[64]; al_when(al_sel, w, sizeof w);
    text(fSmall, w, 24, 42, 0xD0D0D0, 0);
    fill(0, LH - 40, LW, 40, C_BG, 255);
    snprintf(t, sizeof t, "%d / %d", al_sel + 1, al_n);
    static const char *const kv[] = {"\xE2\x97\x80\xE2\x96\xB6", "Browse", "X", "Delete", "B", "Back"};
    static const char *const kvk[] = {"\xE2\x97\x80\xE2\x96\xB6", "Browse", "B", "Back"};
    if (set_kids && !unlocked) hints(t, kvk, 2); else hints(t, kv, 3);
  } else {                                             /* the grid */
    snprintf(t, sizeof t, "Album  \xC2\xB7  %d", al_n);
    topbar(t);
    int rows = (al_n + AL_COLS - 1) / AL_COLS, srow = al_sel / AL_COLS;
    int first = srow - 1; if (first > rows - 3) first = rows - 3; if (first < 0) first = 0;
    a_alrow = ease(a_alrow, (float)first, 16);
    a_alc = ease(a_alc, (float)(al_sel % AL_COLS), 24);
    a_aly = ease(a_aly, (float)(al_sel / AL_COLS), 24);
    int x0 = (LW - (AL_COLS * AL_W + (AL_COLS - 1) * 16)) / 2, y0 = 64;
    SDL_Rect clip = {0, 50, LW, LH - 40 - 50};
    SDL_RenderSetClipRect(R, &clip);
    int lo = (int)a_alrow - 1, hi = (int)a_alrow + 4;    /* rows worth keeping in memory */
    for (int i = 0; i < al_n; i++) if ((i / AL_COLS < lo || i / AL_COLS > hi) && al_tex[i]) al_free(i);
    /* the focus glides between pictures (column and row eased on their own) */
    int sx = (int)lroundf(x0 + a_alc * (AL_W + 16));
    int sy = (int)lroundf(y0 + (a_aly - a_alrow) * AL_STEP);
    focus_ring(sx, sy, AL_W, AL_H, 12, 1.0f);
    for (int i = 0; i < al_n; i++) {
      int r = i / AL_COLS, c = i % AL_COLS;
      float fy = y0 + (r - a_alrow) * AL_STEP;
      if (fy < 50 - AL_H || fy > LH - 40) continue;
      SDL_Rect box = {x0 + c * (AL_W + 16), (int)lroundf(fy), AL_W, AL_H};
      SDL_Texture *tx = r >= (int)a_alrow - 1 && r <= (int)a_alrow + 3 ? al_get(i) : al_tex[i];
      if (tx) al_fit(tx, box, 1);
      else fill(box.x, box.y, box.w, box.h, mix(C_CARD, C_TEXT, 0.08f), 255);
      corners(box.x, box.y, box.w, box.h, 12, C_BG, 255, 1);
    }
    vgrad(0, 50, LW, 10, C_BG, 255, 0);
    vgrad(0, LH - 40 - 24, LW, 24, C_BG, 0, 255);
    SDL_RenderSetClipRect(R, NULL);
    al_game(al_sel, t, sizeof t);
    static const char *const kv[] = {"A", "View", "B", "Back"};
    hints(t, kv, 2);
  }
  /* delete? */
  a_almodal = ease(a_almodal, al_confirm ? 1.0f : 0.0f, 18);
  if (a_almodal > 0.01f) {
    fill(0, 0, LW, LH, 0, (int)(150 * a_almodal));
    int w = 340, h = 196, x = (LW - w) / 2, y = (LH - h) / 2;
    g_alpha = (int)(255 * a_almodal);
    rrect(x, y, w, h, 22, C_CARD, 255);
    text(fTitle, "Delete this picture?", LW / 2, y + 22, C_TEXT, 1);
    text(fSmall, "It can't be brought back.", LW / 2, y + 54, C_MUTED, 1);
    static const char *const ci[2] = {"Keep it", "Delete"};
    int iy = y + 88;
    rrect(x + 20, iy + al_csel * 50, w - 40, 42, 21, al_csel ? 0xE5484D : C_RING, 255);
    for (int i = 0; i < 2; i++)
      text(fBody, ci[i], LW / 2, iy + i * 50 + 11, i == al_csel ? (i ? 0xFFFFFF : C_ONRING) : i ? 0xE5484D : C_TEXT, 1);
    g_alpha = 255;
  }
}
static void album_delete(void) {
  char p[400]; snprintf(p, sizeof p, DATA "/screenshots/%s", al[al_sel].name);
#ifndef PREVIEW
  if (unlink(p) && errno != ENOENT) { toast("Couldn't delete it. Is the card's lock switch on?"); return; }
  sync();
#endif
  al_free(al_sel);
  for (int i = al_sel; i + 1 < al_n; i++) { al[i] = al[i + 1]; al_tex[i] = al_tex[i + 1]; al_tried[i] = al_tried[i + 1]; }
  al_n--;
  al_tex[al_n] = NULL; al_tried[al_n] = 0;
  if (al_sel >= al_n) al_sel = al_n ? al_n - 1 : 0;
  if (!al_n) al_view = 0;
  toast("Picture deleted");
}
/* Delete game: the tile's file plus everything it pulls in — the discs of an .m3u, the
 * tracks of a .cue / .gdi, the .img/.sub of a .ccd. Only names next to (or below) the game
 * are followed, never ".." or absolute paths. Saves and resume points stay on the card. */
#define DELMAX 64
static char del_list[DELMAX][512];
static int del_n, gm_confirm, gm_csel;
static long long del_bytes;
static void del_add(const char *p) {
  struct stat st;
  if (del_n >= DELMAX || stat(p, &st) || !S_ISREG(st.st_mode)) return;
  for (int i = 0; i < del_n; i++) if (!strcmp(del_list[i], p)) return;
  snprintf(del_list[del_n++], sizeof del_list[0], "%s", p);
  del_bytes += st.st_size;
}
static void del_ref(const char *from, const char *name) {   /* a file named inside `from` */
  if (!*name || name[0] == '/' || strstr(name, "..") || strchr(name, '\\')) return;
  const char *sl = strrchr(from, '/');
  char p[1024]; snprintf(p, sizeof p, "%.*s/%s", (int)(sl ? sl - from : 1), sl ? from : ".", name);
  if (strlen(p) < sizeof del_list[0]) del_add(p);
}
static const char *del_tok(const char *s, char *out, size_t n) {  /* next word or "quoted words" */
  while (*s == ' ' || *s == '\t') s++;
  size_t j = 0;
  if (*s == '"') { for (s++; *s && *s != '"'; s++) if (j + 1 < n) out[j++] = *s; if (*s) s++; }
  else for (; *s && *s != ' ' && *s != '\t'; s++) if (j + 1 < n) out[j++] = *s;
  out[j] = 0;
  return s;
}
static void del_collect(int g) {
  del_n = 0; del_bytes = 0;
  del_add(games[g].path);
  for (int i = 0; i < del_n; i++) {                   /* the list grows while it is walked */
    const char *p = del_list[i], *x = strrchr(p, '.');
    if (!x) continue;
    if (!strcasecmp(x, ".ccd")) {
      char q[520]; int bl = (int)(x - p);
      snprintf(q, sizeof q, "%.*s.img", bl, p); del_add(q);
      snprintf(q, sizeof q, "%.*s.sub", bl, p); del_add(q);
      continue;
    }
    int m3u = !strcasecmp(x, ".m3u"), cue = !strcasecmp(x, ".cue"), gdi = !strcasecmp(x, ".gdi");
    if (!m3u && !cue && !gdi) continue;
    FILE *f = fopen(p, "r"); char line[600], w[512]; int ln = 0;
    char from[512]; snprintf(from, sizeof from, "%s", p);
    while (f && fgets(line, sizeof line, f)) {
      line[strcspn(line, "\r\n")] = 0; ln++;
      const char *s = line;
      if (ln == 1 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) s += 3;
      if (m3u) { while (*s == ' ') s++; if (*s && *s != '#') del_ref(from, s); }
      else if (cue) {                                 /* FILE "Game (Track 1).bin" BINARY */
        s = del_tok(s, w, sizeof w);
        if (!strcasecmp(w, "FILE")) { del_tok(s, w, sizeof w); del_ref(from, w); }
      } else if (ln > 1) {                            /* gdi: track lba type sector "name" offset */
        for (int k = 0; k < 4 && *s; k++) s = del_tok(s, w, sizeof w);
        del_tok(s, w, sizeof w); del_ref(from, w);
      }
    }
    if (f) fclose(f);
  }
}
static int del_run(void) {                           /* 1 = the game is gone */
  int ok = 1;
#ifndef PREVIEW
  for (int i = del_n - 1; i >= 0; i--)                /* discs and tracks first, the tile's file last */
    if (unlink(del_list[i]) && errno != ENOENT) ok = 0;
  /* the game's own folders (games/ps1/Big Saga/, .../discs/) go too once empty,
   * deepest first; a system folder (games/ps1) or the games folder itself never does */
  static const char *const roots[] = {GAMES1, GAMES2, GAMES3};
  for (int i = del_n - 1; ok && i >= 0; i--) {
    char dir[512]; snprintf(dir, sizeof dir, "%s", del_list[i]);
    for (char *sl = strrchr(dir, '/'); sl; sl = strrchr(dir, '/')) {
      *sl = 0;
      int inside = 0;
      for (int r = 0; r < 3; r++) {
        size_t L = strlen(roots[r]);
        inside |= !strncmp(dir, roots[r], L) && dir[L] == '/' && strchr(dir + L + 1, '/') != NULL;
      }
      if (!inside || rmdir(dir)) break;              /* not ours, or not empty: stop climbing */
    }
  }
  sync();
#endif
  return ok;
}
static void fmt_bytes(long long b, char *out, size_t n) {
  if (b >= 1000000000000LL) snprintf(out, n, "%.1f TB", b / 1e12);
  else if (b >= 1000000000LL) snprintf(out, n, "%.1f GB", b / 1e9);
  else if (b >= 1000000) snprintf(out, n, "%.0f MB", b / 1e6);
  else snprintf(out, n, "%.0f KB", b / 1e3 < 1 ? 1 : b / 1e3);
}
/* Emulator settings (game menu): the few options worth changing for one game, picked on
 * screen with Left/Right, Mochi's value first. Saved when the page closes:
 *  - RetroArch games and PSP: mochi/game-options/<game file name>.txt ("key = value", the
 *    same file a tinkerer can write by hand; other keys in it are kept). PSP on PPSSPP uses
 *    "ppsspp-<ini key>", which session.sh puts into ppsspp.ini for that game; mochi-glthread
 *    is read by session.sh too. Neither reaches RetroArch (write_core_options skips them).
 *  - DS: DSperate's own per-game file, mochi/dsperate/games/<game file name>.ini ([emu]).
 * Choosing Mochi's value removes the key, so Mochi's tuning keeps applying. */
typedef struct { const char *sys, *label, *key, *val[5], *name[5], *help; } Tweak;
/* every key and value below is checked against the emulator's own option list (libretro
 * core options, PPSSPP Config.cpp, DSperate configs/default.ini); the first value is Mochi's */
#define TW_NEVER "Never: every frame is drawn, and slow parts run slower"
static const Tweak TWEAKS[] = {
  {"n64", "CPU timing", "parallel-n64-countperop", {"fast", "auto"}, {"Light", "Exact"},
   "Exact is the game's own timing: a few games need it. Slower"},
  {"n64", "Picture detail", "parallel-n64-gfxplugin-accuracy", {"low", "medium", "high"}, {"Low", "Medium", "High"},
   "Higher fixes some missing effects, and is slower"},
  {"n64", "Resolution", "parallel-n64-screensize", {"320x240", "640x480"}, {"320 x 240", "640 x 480"},
   "640 x 480 is sharper, and much slower"},
  {"n64", "VI refresh", "parallel-n64-virefresh", {"auto", "1500", "2200"}, {"Auto", "1500", "2200"},
   "2200 smooths out some games that stutter; a few run wrong"},
  {"n64", "Driver thread", "mochi-glthread", {"on", "off"}, {"On", "Off"},
   "Graphics driver work on a spare core. Off if the picture glitches"},
  {"n64", "Recompiler", "parallel-n64-cpucore", {"dynamic_recompiler", "cached_interpreter"}, {"On", "Off"},
   "Off only if a game crashes: much slower"},
  {"ps1", "Skip frames", "pcsx_rearmed_frameskip_type", {"auto", "disabled"}, {"When slow", "Never"}, TW_NEVER},
  {"ps1", "PS1 CPU clock", "pcsx_rearmed_psxclock", {"auto", "70", "85", "100"}, {"Auto", "70 %", "85 %", "100 %"},
   "Higher removes the game's own slowdown; may glitch or hang"},
  {"ps1", "Sharper 3D", "pcsx_rearmed_neon_enhancement_enable", {"disabled", "enabled"}, {"Off", "On"},
   "Twice the resolution. Much slower"},
  {"ps1", "Dithering", "pcsx_rearmed_dithering", {"disabled", "enabled"}, {"Off", "On"},
   "The PlayStation's own dot pattern on colour fades"},
  {"ps1", "Recompiler", "pcsx_rearmed_drc", {"enabled", "disabled"}, {"On", "Off"},
   "Off only if a game crashes: much slower"},
  {"psp", "Skip frames", "ppsspp-FrameSkip", {"1", "0", "2", "3"}, {"Up to 1", "Never", "Up to 2", "Up to 3"},
   "Frames the PSP may skip drawing to keep up"},
  {"psp", "Buffer effects", "ppsspp-SkipBufferEffects", {"False", "True"}, {"Drawn", "Skipped"},
   "Skipped: a big speed-up; some games lose effects or go dark"},
  {"psp", "PSP CPU clock", "ppsspp-CPUSpeed", {"0", "333"}, {"Game's own", "333 MHz"},
   "333 MHz removes some games' own slowdown; heavier"},
  {"psp", "Software skinning", "ppsspp-SoftwareSkinning", {"True", "False"}, {"On", "Off"},
   "Off if characters' bodies look broken. Slower"},
  {"psp", "Loading", "ppsspp-IOTimingMethod", {"0", "1", "2"}, {"Fast", "Host", "Like a disc"},
   "For games that hang while loading"},
  {"psp", "CPU", "ppsspp-CPUCore", {"1", "2"}, {"Fast", "Safe"},
   "Safe only if a game crashes: much slower"},
  {"psp-ra", "Skip frames", "ppsspp_frameskip", {"1", "disabled", "2", "3"}, {"Up to 1", "Never", "Up to 2", "Up to 3"},
   "Frames the PSP may skip drawing to keep up"},
  {"psp-ra", "Buffer effects", "ppsspp_skip_buffer_effects", {"disabled", "enabled"}, {"Drawn", "Skipped"},
   "Skipped: a big speed-up; some games lose effects or go dark"},
  {"psp-ra", "PSP CPU clock", "ppsspp_locked_cpu_speed", {"disabled", "333MHz"}, {"Game's own", "333 MHz"},
   "333 MHz removes some games' own slowdown; heavier"},
  {"psp-ra", "Loading", "ppsspp_io_timing_method", {"Fast", "Host", "Simulate UMD delays"}, {"Fast", "Host", "Like a disc"},
   "For games that hang while loading"},
  {"psp-ra", "CPU", "ppsspp_cpu_core", {"JIT", "IR JIT"}, {"Fast", "Safe"},
   "Safe only if a game crashes: much slower"},
  {"nds", "Skip frames", "frameskip", {"2", "0", "1", "3"}, {"Up to 2", "Never", "Up to 1", "Up to 3"},
   "Frames the DS may skip drawing. The game itself keeps its speed"},
  {"nds", "Skipping", "frameskip_mode", {"adaptive", "fixed"}, {"When behind", "Always"},
   "Always: steadier, less smooth"},
  {"nds", "CPU timing", "timing", {"fast", "turbo", "exact"}, {"Fast", "Turbo", "Exact"},
   "Turbo: games that slow down under load stay smooth; some glitch"},
  {"nds", "Idle skipping", "idle_skip", {"1", "all"}, {"Light", "All"},
   "All skips every wait loop it can prove: faster in some games"},
  {"nes", "Less flicker", "fceumm_nospritelimit", {"disabled", "enabled"}, {"Off", "On"},
   "Shows all sprites at once; a few games use the flicker on purpose"},
  {"nes", "Reduce slowdown", "fceumm_overclocking", {"disabled", "2x-Postrender", "2x-VBlank"}, {"Off", "Light", "Strong"},
   "Removes the game's own slowdown"},
  {"snes", "Skip frames", "snes9x_2010_frameskip", {"auto", "disabled"}, {"When slow", "Never"}, TW_NEVER},
  {"snes", "Less flicker", "snes9x_2010_reduce_sprite_flicker", {"disabled", "enabled"}, {"Off", "On"},
   "More sprites on screen at once; a few games glitch"},
  {"snes", "Reduce slowdown", "snes9x_2010_overclock_cycles", {"disabled", "light", "compatible", "max"},
   {"Off", "Light", "Normal", "Max"}, "Removes the game's own slowdown; Max may crash"},
  {"snes", "SuperFX speed", "snes9x_2010_overclock", {"10 MHz (Default)", "15 MHz", "20 MHz", "40 MHz"},
   {"10 MHz", "15 MHz", "20 MHz", "40 MHz"}, "Only for games with the SuperFX 3D chip: smoother 3D"},
  {"gba", "Skip frames", "gpsp_frameskip", {"auto", "disabled"}, {"When slow", "Never"}, TW_NEVER},
  {"gba", "Ghosting blend", "gpsp_frame_mixing", {"disabled", "enabled"}, {"Off", "On"},
   "Needed by the few games that flicker for see-through effects"},
  {"sega", "Skip frames", "picodrive_frameskip", {"auto", "disabled"}, {"When slow", "Never"}, TW_NEVER},
  {"sega", "Controller", "picodrive_input1", {"6 button pad", "3 button pad"}, {"6 buttons", "3 buttons"},
   "3 buttons for older games that misbehave with a 6-button pad"},
  {"sega", "Less flicker", "picodrive_sprlim", {"disabled", "enabled"}, {"Off", "On"},
   "Shows all sprites at once; a few games use the flicker on purpose"},
  {"sega", "Reduce slowdown", "picodrive_overclk68k", {"disabled", "+25%", "+50%", "+100%"}, {"Off", "+25 %", "+50 %", "+100 %"},
   "Removes the game's own slowdown; may glitch"},
  {"arcade", "Skip frames", "fbneo-frameskip-type", {"Auto", "disabled"}, {"When slow", "Never"}, TW_NEVER},
  {"arcade", "CPU clock", "fbneo-cpu-speed-adjust", {"100%", "125%", "150%", "200%"}, {"100 %", "125 %", "150 %", "200 %"},
   "Higher removes the game's own slowdown; may glitch"},
  {"dos", "PC speed", "dosbox_pure_cycles", {"auto", "2750", "7800", "26800", "max"}, {"Auto", "286", "386", "486", "Fastest"},
   "Pick the PC the game was made for if it runs too fast or slow"},
};
#define NTWEAKS ((int)(sizeof TWEAKS / sizeof *TWEAKS))
#define NTWR 6
static int tw_row[NTWR], tw_idx[NTWR], tw_n, tw_sel, tw_dirty;   /* tw_idx -1: a value typed by hand */
static char tw_raw[NTWR][96];
static float a_twy;
static int tw_ds(int g) { return !strcmp(SYSTEMS[games[g].sys].sys, "nds"); }
static const char *tw_sys(int g) {
  const char *k = SYSTEMS[games[g].sys].sys;
  if (!strcmp(k, "psp")) return access(DATA "/psp-retroarch", F_OK) ? "psp" : "psp-ra";
  if (!strcmp(k, "md") || !strcmp(k, "sms") || !strcmp(k, "gg") || !strcmp(k, "s32x") || !strcmp(k, "segacd") ||
      !strcmp(k, "sg1000")) return "sega";
  if (!strcmp(k, "neogeo")) return "arcade";
  return k;
}
static int tw_nv(int t) { int n = 0; while (n < 5 && TWEAKS[t].val[n]) n++; return n; }
static int tw_step(void) { return tw_n > 4 ? 34 : 40; }
static void tweak_path(int g, char *out, size_t n) {
  char b[300]; base_name(games[g].path, b, sizeof b);
  if (tw_ds(g)) snprintf(out, n, DATA "/dsperate/games/%s.ini", b);
  else snprintf(out, n, DATA "/game-options/%s.txt", b);
}
static int txt_get(const char *path, const char *key, char *out, size_t n) {   /* last one wins */
  FILE *f = fopen(path, "r");
  if (!f) return 0;
  char line[300], a[64], b[96]; int have = 0;
  while (fgets(line, sizeof line, f))
    if (opt_line(line, a, sizeof a, b, sizeof b) && !strcmp(a, key)) { snprintf(out, n, "%s", b); have = 1; }
  fclose(f);
  return have;
}
static int ini_get(const char *path, const char *sec, const char *key, char *out, size_t n) {
  FILE *f = fopen(path, "r");
  if (!f) return 0;
  char line[300], a[64], b[96]; int in = 0, have = 0; size_t sl = strlen(sec);
  while (fgets(line, sizeof line, f)) {
    const char *q = line; while (*q == ' ' || *q == '\t') q++;
    if (*q == '[') { in = !strncmp(q + 1, sec, sl) && q[1 + sl] == ']'; continue; }
    if (in && opt_line(line, a, sizeof a, b, sizeof b) && !strcmp(a, key)) { snprintf(out, n, "%s", b); have = 1; }
  }
  fclose(f);
  return have;
}
/* sets (val) or removes (NULL) key in [sec] of an ini file, keeping everything else */
static int ini_set(const char *path, const char *sec, const char *key, const char *val) {
  static char in[65536], out[65536 + 512];
  size_t n = 0, o = 0, sl = strlen(sec), kl = strlen(key);
  FILE *f = fopen(path, "r");
  if (!f && !val) return 1;
  if (f) { n = fread(in, 1, sizeof in - 1, f); fclose(f); }
  in[n] = 0;
  int insec = 0, seen = 0, done = 0;
  for (char *p = in; *p;) {
    char *e = strchr(p, '\n');
    size_t L = e ? (size_t)(e - p + 1) : strlen(p);
    const char *q = p; while (*q == ' ' || *q == '\t') q++;
    if (*q == '[') {
      if (insec && !done && val) { o += snprintf(out + o, sizeof out - o, "%s = %s\n", key, val); done = 1; }
      insec = !strncmp(q + 1, sec, sl) && q[1 + sl] == ']';
      seen |= insec;
    } else if (insec && !strncmp(q, key, kl)) {
      const char *r = q + kl; while (*r == ' ' || *r == '\t') r++;
      if (*r == '=') {                                   /* the key: replaced (duplicates dropped) */
        if (val && !done) { o += snprintf(out + o, sizeof out - o, "%s = %s\n", key, val); done = 1; }
        p += L; continue;
      }
    }
    if (o + L >= sizeof out) return 0;
    memcpy(out + o, p, L); o += L; p += L;
  }
  if (val && !done) {
    if (o && out[o - 1] != '\n') out[o++] = '\n';
    if (!seen) o += snprintf(out + o, sizeof out - o, "%s[%s]\n", o ? "\n" : "", sec);
    o += snprintf(out + o, sizeof out - o, "%s = %s\n", key, val);
  }
  mkdir(DATA "/dsperate", 0755); mkdir(DATA "/dsperate/games", 0755);
  f = fopen(path, "w");
  if (!f) return 0;
  int ok = fwrite(out, 1, o, f) == o;
  return (fclose(f) == 0) && ok;
}
static void tweak_open(int g) {
  const char *s = tw_sys(g);
  char p[700]; tweak_path(g, p, sizeof p);
  tw_n = 0; tw_sel = 0; tw_dirty = 0; a_twy = 0;
  for (int i = 0; i < NTWEAKS && tw_n < NTWR; i++) {
    if (strcmp(TWEAKS[i].sys, s)) continue;
    char v[96] = "";
    int have = tw_ds(g) ? ini_get(p, "emu", TWEAKS[i].key, v, sizeof v) : txt_get(p, TWEAKS[i].key, v, sizeof v);
    int idx = 0;
    if (have) {
      idx = -1;
      for (int j = 0; j < tw_nv(i); j++) if (!strcasecmp(v, TWEAKS[i].val[j])) idx = j;
    }
    snprintf(tw_raw[tw_n], sizeof tw_raw[tw_n], "%s", v);
    tw_row[tw_n] = i; tw_idx[tw_n++] = idx;
  }
}
static const char *tw_value(int r) {                 /* what row r is set to, as written */
  return tw_idx[r] < 0 ? tw_raw[r] : TWEAKS[tw_row[r]].val[tw_idx[r]];
}
static int tweak_save(int g) {
  char p[700]; tweak_path(g, p, sizeof p);
  int ok = 1;
  if (tw_ds(g)) {
    for (int r = 0; r < tw_n; r++) ok &= ini_set(p, "emu", TWEAKS[tw_row[r]].key, tw_idx[r] ? tw_value(r) : NULL);
  } else {
    static char keep[40][300];                         /* the file's other settings stay */
    int nk = 0, on = 0;
    FILE *f = fopen(p, "r");
    char line[300], a[64], b[96];
    while (f && fgets(line, sizeof line, f)) {
      if (!opt_line(line, a, sizeof a, b, sizeof b) || nk >= 40) continue;
      int mine = 0;
      for (int r = 0; r < tw_n; r++) mine |= !strcmp(a, TWEAKS[tw_row[r]].key);
      if (!mine) { line[strcspn(line, "\r\n")] = 0; snprintf(keep[nk++], sizeof keep[0], "%s", line); }
    }
    if (f) fclose(f);
    for (int r = 0; r < tw_n; r++) on += tw_idx[r] != 0;
    if (!on && !nk) { if (unlink(p) && errno != ENOENT) ok = 0; }
    else {
      mkdir(DATA "/game-options", 0755);
      f = fopen(p, "w");
      if (!f) return 0;
      fprintf(f, "# %s (%s): emulator settings for this game, set in Mochi (X > Emulator settings).\r\n",
              games[g].title, SYSTEMS[games[g].sys].label);
      for (int r = 0; r < tw_n; r++)
        if (tw_idx[r]) fprintf(f, "%s = %s\r\n", TWEAKS[tw_row[r]].key, tw_value(r));
      for (int i = 0; i < nk; i++) fprintf(f, "%s\r\n", keep[i]);
      ok = fclose(f) == 0;
    }
  }
  sync();
  return ok;
}
static void draw_tweaks(int x, int y, int w) {
  int g = gm_game;
  text(fTitle, "Emulator settings", LW / 2, y + 20, C_TEXT, 1);
  text_fit(fSmall, games[g].title, LW / 2, y + 50, C_MUTED, w - 40, 1);
  if (!tw_n) {
    char l[160];
    snprintf(l, sizeof l, "Nothing to change here: %s games", SYSTEMS[games[g].sys].label);
    text_fit(fBody, l, LW / 2, y + 92, C_TEXT, w - 40, 1);
    text_fit(fBody, "run at full speed with Mochi's settings.", LW / 2, y + 118, C_TEXT, w - 40, 1);
    return;
  }
  int iy = y + 78, step = tw_step(), ty = (step - 26) / 2;
  a_twy = ease(a_twy, (float)tw_sel, 22);
  rrect(x + 16, iy + (int)lroundf(a_twy * step), w - 32, step - 4, (step - 4) / 2, C_RING, (int)(255 * a_gm));
  for (int i = 0; i <= tw_n; i++) {
    int ry = iy + i * step, sel = i == tw_sel;
    if (i == tw_n) { text(fBody, "Back to Mochi's settings", LW / 2, ry + ty, sel ? C_ONRING : C_MUTED, 1); break; }
    const Tweak *t = &TWEAKS[tw_row[i]];
    text(fBody, t->label, x + 34, ry + ty, sel ? C_ONRING : C_TEXT, 0);
    const char *v = tw_idx[i] < 0 ? tw_raw[i] : t->name[tw_idx[i]];
    int vw = text(fBody, v, x + w - 48, ry + ty, sel ? C_ONRING : tw_idx[i] ? C_RING : C_MUTED, 2);
    if (sel) {
      text(fBody, "\xE2\x80\xB9", x + w - 48 - vw - 14, ry + ty - 1, C_ONRING, 1);
      text(fBody, "\xE2\x80\xBA", x + w - 34, ry + ty - 1, C_ONRING, 1);
    }
  }
  int hy = iy + (tw_n + 1) * step + 6;
  if (tw_sel < tw_n) {
    const Tweak *t = &TWEAKS[tw_row[tw_sel]];
    char m[120]; snprintf(m, sizeof m, "Mochi's choice: %s", t->name[0]);
    text_fit(fSmall, t->help, LW / 2, hy, C_MUTED, w - 36, 1);
    text_fit(fSmall, m, LW / 2, hy + 20, C_MUTED, w - 36, 1);
  } else {
    text_fit(fSmall, "Every setting here goes back to Mochi's choice.", LW / 2, hy, C_MUTED, w - 36, 1);
    text_fit(fSmall, "Changes apply the next time the game starts.", LW / 2, hy + 20, C_MUTED, w - 36, 1);
  }
}
static void draw_game_menu(void) {
  a_gm = ease(a_gm, 1, 18);
  fill(0, 0, LW, LH, 0, (int)(150 * a_gm));
  float sc = 0.94f + 0.06f * a_gm;
  int th = tw_n ? 78 + (tw_n + 1) * tw_step() + 58 : 160;
  int w = (int)((gm_tweak ? 470 : 420) * sc), h = (int)((gm_confirm ? 290 : gm_tweak ? th : 100 + NGM * 50) * sc), x = (LW - w) / 2, y = (LH - h) / 2;
  g_alpha = (int)(255 * a_gm);
  shadow(x, y, w, h, 22, (int)(140 * a_gm));
  rrect(x, y, w, h, 22, C_CARD, (int)(255 * a_gm));
  if (gm_tweak) draw_tweaks(x, y, w);
  else if (gm_confirm) {                              /* "Delete this game?" - Keep is the default */
    text(fTitle, "Delete this game?", LW / 2, y + 22, C_TEXT, 1);
    text_fit(fBody, games[gm_game].title, LW / 2, y + 56, C_TEXT, w - 40, 1);
    char sz[32], l1[96]; fmt_bytes(del_bytes, sz, sizeof sz);
    if (del_n > 1) snprintf(l1, sizeof l1, "%d files, %s, are removed from the card.", del_n, sz);
    else snprintf(l1, sizeof l1, "%s is freed on the card.", sz);
    text_fit(fSmall, l1, LW / 2, y + 88, C_MUTED, w - 40, 1);
    text_fit(fSmall, "Its saves stay, in case you add it again.", LW / 2, y + 108, C_MUTED, w - 40, 1);
    static const char *const ci[2] = {"Keep it", "Delete"};
    a_gmy = ease(a_gmy, (float)gm_csel, 22);
    int iy = y + 152;
    rrect(x + 20, iy + (int)lroundf(a_gmy * 50), w - 40, 42, 21, gm_csel ? 0xE5484D : C_RING, (int)(255 * a_gm));
    for (int i = 0; i < 2; i++)
      text(fBody, ci[i], LW / 2, iy + i * 50 + 11, i == gm_csel ? (i ? 0xFFFFFF : C_ONRING) : i ? 0xE5484D : C_TEXT, 1);
  } else {
    text_fit(fTitle, games[gm_game].title, LW / 2, y + 20, C_TEXT, w - 40, 1);
    {   /* the system, and what the catalogue knows: year, maker, genre, players */
      const char *gi = game_info(gm_game);
      const System *sy = &SYSTEMS[games[gm_game].sys];
      char sub[260]; snprintf(sub, sizeof sub, "%s%s%s", *gi ? sy->shortl : sy->label, *gi ? "  \xC2\xB7  " : "", gi);
      text_fit(fSmall, sub, LW / 2, y + 48, C_MUTED, w - 40, 1);
    }
    static const char *items[NGM] = {"Cheats", "Saves", "Emulator settings", "Play from the start", "Delete game"};
    a_gmy = ease(a_gmy, (float)gm_sel, 22);
    int iy = y + 78;
    rrect(x + 20, iy + (int)lroundf(a_gmy * 50), w - 40, 42, 21, C_RING, (int)(255 * a_gm));
    for (int i = 0; i < NGM; i++)
      text(fBody, items[i], LW / 2, iy + i * 50 + 11, i == gm_sel ? C_ONRING : C_TEXT, 1);
  }
  g_alpha = 255;
  /* replace the screen underneath's button hints with the menu's own */
  fill(0, LH - 39, LW, 39, C_BG, 255);
  fill(0, LH - 39, LW, 39, 0, (int)(150 * a_gm));
  static const char *const kv[] = {"A", "Choose", "B", "Close"};
  static const char *const kvc[] = {"A", "Choose", "B", "Keep it"};
  static const char *const kvt[] = {"\xE2\x97\x80\xE2\x96\xB6", "Change", "B", "Done"};
  static const char *const kvr[] = {"A", "Reset", "B", "Done"};
  static const char *const kvb[] = {"B", "Back"};
  if (gm_tweak) hints(NULL, !tw_n ? kvb : tw_sel < tw_n ? kvt : kvr, !tw_n ? 1 : 2);
  else hints(NULL, gm_confirm ? kvc : kv, 2);
}
static void draw_saves(void) {
  topbar("Saves");
  int g = gm_game;
  text_fit(fBig, games[g].title, 24, 48, C_TEXT, LW - 48, 0);
  text_fit(fSmall, "Games save by themselves. Earlier saves are kept, so nothing is ever lost.", 24, 84, C_MUTED, LW - 48, 0);
  if (!sv_n) {
    rrect(LW / 2 - 36, 160, 72, 72, 20, C_CARD, 255);
    rrect(LW / 2 - 16, 178, 32, 36, 6, C_MUTED, 255); rrect(LW / 2 - 10, 178, 20, 12, 3, C_CARD, 255);
    text(fTitle, "No saves yet", LW / 2, 252, C_TEXT, 1);
    text(fBodyR, sys_states(games[g].sys) ? "Play the game and it saves by itself when you stop."
                                          : "This system can't save mid-game: it starts fresh.", LW / 2, 284, C_MUTED, 1);
    static const char *const kv[] = {"B", "Back"};
    hints(NULL, kv, 1);
    return;
  }
  a_svy = ease(a_svy, (float)sv_sel, 22);
  int y0 = 114, step = 80;
  float hy = y0 + a_svy * step;
  Uint32 selbg = mix(C_CARD, C_TEXT, T_LIGHT ? 0.02f : 0.06f);
  rrect(24 - 3, (int)lroundf(hy) - 3, LW - 48 + 6, 78, 19, C_RING, 255);
  rrect(24, (int)lroundf(hy), LW - 48, 72, 16, selbg, 255);
  for (int i = 0; i < sv_n; i++) {
    int y = y0 + i * step, sel = i == sv_sel;
    if (!sel) rrect(24, y, LW - 48, 72, 16, C_CARD, T_LIGHT ? 255 : 170);
    SDL_Rect th = {36, y + 8, 75, 56};
    if (sv_tex[i]) {
      int tw, tht; SDL_QueryTexture(sv_tex[i], NULL, NULL, &tw, &tht);
      int side_w = tht * 4 / 3 < tw ? tht * 4 / 3 : tw, side_h = side_w * 3 / 4;
      SDL_Rect src = {(tw - side_w) / 2, (tht - side_h) / 2, side_w, side_h};
      SDL_RenderCopy(R, sv_tex[i], &src, &th);
    } else fill(th.x, th.y, th.w, th.h, mix(C_CARD, C_TEXT, 0.1f), 255);
    corners(th.x, th.y, th.w, th.h, 8, sel ? selbg : C_CARD, 255, 1);
    char t1[64], t2[96];
    snprintf(t1, sizeof t1, "%s", sv_set[i] == 0 ? "Resume point" : "Earlier save");
    when(sv_time[i], t2, sizeof t2);
    if (sv_has_srm[i]) { size_t l = strlen(t2); snprintf(t2 + l, sizeof t2 - l, "  \xC2\xB7  with in-game save"); }
    text(fBody, t1, 128, y + 15, sel ? C_TEXT : mix(C_TEXT, C_MUTED, 0.3f), 0);
    text(fSmall, t2, 128, y + 41, C_MUTED, 0);
    if (sv_set[i] == 0) {
      int pw = text_w(fSmall, "Current") + 18;
      rrect(LW - 44 - pw, y + 25, pw, 22, 11, C_RING, 255);
      text(fSmall, "Current", LW - 44 - pw / 2, y + 28, C_ONRING, 1);
    }
  }
  static const char *const kv[] = {"A", "Use this save", "B", "Back"};
  static const char *const kvb[] = {"B", "Back"};
  if (sv_set[sv_sel] != 0) hints(NULL, kv, 2); else hints(NULL, kvb, 1);
}

/* ---------------------------------------------------------------- achievements */
static SDL_atomic_t ra_busy, ra_result;           /* result: 1 ok, 2 wrong login, 3 no connection */
static float a_achy, a_hknob, a_ramodal;
static int ra_login_worker(void *arg) {
  (void)arg;
  /* the password goes to curl through a private temp file (never on a command line) and
   * is wiped right after; only the token RetroAchievements returns is stored */
  const char *pf = "/tmp/xumm-ra-pass";
  int fd = open(pf, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd >= 0) { if (write(fd, ra_try_pass, strlen(ra_try_pass)) < 0) { } close(fd); }
  memset(ra_try_pass, 0, sizeof ra_try_pass);
  char ua[32] = "Mochi/1.0", user_arg[100];
  snprintf(user_arg, sizeof user_arg, "u=%s", ra_try_user);
  char *argv[] = {"curl", "-sS", "--max-time", "25", "-A", ua, "-o", "/tmp/xumm-ra.json",
                  "-d", "r=login2", "--data-urlencode", user_arg, "--data-urlencode", "p@/tmp/xumm-ra-pass",
                  "https://retroachievements.org/dorequest.php", NULL};
  int rc = run_capture(argv, NULL, 0);
  unlink(pf);
  char buf[4096] = ""; FILE *f = fopen("/tmp/xumm-ra.json", "r");
  if (f) { size_t r = fread(buf, 1, sizeof buf - 1, f); buf[r] = 0; fclose(f); }
  unlink("/tmp/xumm-ra.json");
  char *tk = strstr(buf, "\"Token\":\""), *sc = strstr(buf, "\"Score\":"), *us = strstr(buf, "\"User\":\"");
  if (rc == 0 && strstr(buf, "\"Success\":true") && tk) {
    tk += 9; snprintf(ra_token, sizeof ra_token, "%.*s", (int)strcspn(tk, "\""), tk);
    if (us) { us += 8; snprintf(ra_user, sizeof ra_user, "%.*s", (int)strcspn(us, "\""), us); }
    else snprintf(ra_user, sizeof ra_user, "%s", ra_try_user);
    ra_score = sc ? atoi(sc + 8) : 0;
    ra_save();
    SDL_AtomicSet(&ra_result, 1);
  } else if (rc == 0 && *buf) {
    char *e = strstr(buf, "\"Error\":\"");
    if (e) { e += 9; snprintf(ra_err, sizeof ra_err, "%.*s", (int)strcspn(e, "\""), e); }
    else snprintf(ra_err, sizeof ra_err, "Wrong username or password");
    SDL_AtomicSet(&ra_result, 2);
  } else {
    snprintf(ra_err, sizeof ra_err, "Couldn't reach retroachievements.org");
    SDL_AtomicSet(&ra_result, 3);
  }
  SDL_AtomicSet(&ra_busy, 0);
  return 0;
}
static void ra_login_start(void) {
  SDL_AtomicSet(&ra_result, 0);
  SDL_AtomicSet(&ra_busy, 1);
#ifdef PREVIEW
  (void)ra_login_worker;
  memset(ra_try_pass, 0, sizeof ra_try_pass);
  snprintf(ra_user, sizeof ra_user, "%s", ra_try_user); snprintf(ra_token, sizeof ra_token, "preview");
  ra_score = 1250; SDL_AtomicSet(&ra_result, 1); SDL_AtomicSet(&ra_busy, 0);
#else
  SDL_Thread *t = SDL_CreateThread(ra_login_worker, "ra-login", NULL);
  if (t) SDL_DetachThread(t); else SDL_AtomicSet(&ra_busy, 0);
#endif
}
static void icon_trophy(int cx, int cy, Uint32 c, Uint32 bg) {
  disc(cx - 13, cy - 8, 7, c, 255); disc(cx - 13, cy - 8, 4, bg, 255);      /* handles */
  disc(cx + 13, cy - 8, 7, c, 255); disc(cx + 13, cy - 8, 4, bg, 255);
  rrect(cx - 13, cy - 18, 26, 22, 4, c, 255);
  disc(cx, cy + 2, 13, c, 255);
  rrect(cx - 3, cy + 10, 6, 9, 1, c, 255);
  rrect(cx - 10, cy + 17, 20, 6, 3, c, 255);
}
static int ach_rows(const char **lab) {
  int n = 0;
  if (*ra_token) { lab[n++] = "Hardcore mode"; lab[n++] = "Sign out"; }
  else if (wifi_state == 3) lab[n++] = "Sign in";
  else lab[n++] = "Wi-Fi settings";
  return n;
}
static void draw_achievements(void) {
  topbar("Achievements");
  rrect(24, 54, LW - 48, 124, 18, C_CARD, T_LIGHT ? 255 : 220);
  disc(78, 116, 32, 0xE8B931, 255);
  icon_trophy(78, 115, 0xFFFFFF, 0xE8B931);
  if (*ra_token) {
    char t[120], p[64];
    snprintf(t, sizeof t, "Signed in as %s", ra_user);
    text_fit(fTitle, t, 128, 82, C_TEXT, LW - 180, 0);
    snprintf(p, sizeof p, "%d points", ra_score);
    text(fBody, p, 128, 112, 0xE8B931, 0);
    text_fit(fSmall, "Achievements pop up while you play. Tap G for the list.", 128, 140, C_MUTED, LW - 180, 0);
  } else {
    text(fTitle, "RetroAchievements", 128, 72, C_TEXT, 0);
    text_fit(fSmall, "Unlock achievements in thousands of classic games and keep", 128, 104, C_MUTED, LW - 180, 0);
    text_fit(fSmall, "your trophies online. Free account at retroachievements.org.", 128, 124, C_MUTED, LW - 180, 0);
    if (wifi_state != 3) text(fSmall, "Needs Wi-Fi to sign in", 128, 150, 0xE5484D, 0);
  }
  const char *lab[3]; int n = ach_rows(lab);
  if (ach_sel >= n) ach_sel = n - 1;
  a_achy = ease(a_achy, (float)ach_sel, 22);
  a_hknob = ease(a_hknob, (float)ra_hardcore, 18);
  int y0 = 198;
  rrect(24 - 3, y0 + (int)lroundf(a_achy * 56) - 3, LW - 48 + 6, 52, 17, C_RING, 255);
  for (int i = 0; i < n; i++) {
    int y = y0 + i * 56, sel = i == ach_sel;
    rrect(24, y, LW - 48, 46, 14, sel ? mix(C_CARD, C_TEXT, T_LIGHT ? 0.02f : 0.06f) : C_CARD, 255);
    text(fBody, lab[i], 44, y + 13, sel ? C_TEXT : mix(C_TEXT, C_MUTED, 0.4f), 0);
    if (!strcmp(lab[i], "Hardcore mode")) toggle(LW - 92, y + 10, a_hknob);
    else text(fBody, "\xE2\x80\xBA", LW - 50, y + 12, sel ? C_RING : C_MUTED, 1);
  }
  if (*ra_token && ach_sel == 0)
    text_fit(fSmall, "Hardcore: no resume points, cheats or slow-down; achievements count double.",
             24, LH - 40 - 18, C_MUTED, LW - 48, 0);
  static const char *const kv[] = {"A", "Choose", "B", "Back"};
  hints(NULL, kv, 2);
  /* signing in */
  int busy = SDL_AtomicGet(&ra_busy);
  a_ramodal = ease(a_ramodal, busy ? 1.0f : 0.0f, 18);
  if (a_ramodal > 0.01f) {
    fill(0, 0, LW, LH, 0, (int)(150 * a_ramodal));
    int w = 320, h = 150, x = (LW - w) / 2, y = (LH - h) / 2;
    g_alpha = (int)(255 * a_ramodal);
    rrect(x, y, w, h, 22, C_CARD, 255);
    spinner(LW / 2, y + 52, 16, C_RING);
    text(fTitle, "Signing in\xE2\x80\xA6", LW / 2, y + 92, C_TEXT, 1);
    g_alpha = 255;
  }
}

/* ---------------------------------------------------------------- wallpapers
 * Built-in patterns are drawn in the current theme's own colours (so they suit every
 * theme and cost nothing on the card); pictures (PNG/JPG in mochi/wallpapers/) are
 * cropped to fill the screen and washed with the theme's background so text stays
 * easy to read. The result is one LW x LH texture, painted by fill()/corners(). */
static const char *const WALL_PATTERNS[] = {"Bubbles", "Waves", "Stars", "Confetti", "Aurora",
                                            "Pixels", "Neon", "Hills", "Reef", "Moonlight", "Sweets"};
#define NWALLP (int)(sizeof WALL_PATTERNS / sizeof WALL_PATTERNS[0])
static unsigned wp_seed;
static float wp_rand(void) { wp_seed = wp_seed * 1103515245u + 12345u; return (float)((wp_seed >> 8) & 0xFFFF) / 65535.0f; }
static void wp_blend(Uint32 *p, Uint32 c, float a) {          /* c over *p at alpha a */
  if (a <= 0) return;
  if (a > 1) a = 1;
  *p = 0xFF000000u | mix(*p & 0xFFFFFF, c, a);
}
/* a soft disc: full alpha a inside, fading out over the outer `soft` of its radius */
static void wp_disc(Uint32 *px, int pitch, float cx, float cy, float r, float soft, Uint32 c, float a) {
  int x0 = SDL_max(0, (int)(cx - r)), x1 = SDL_min(LW - 1, (int)(cx + r) + 1);
  int y0 = SDL_max(0, (int)(cy - r)), y1 = SDL_min(LH - 1, (int)(cy + r) + 1);
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float d = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy));
      if (d > r) continue;
      float e = (r - d) / (r * soft + 0.75f);
      wp_blend(&px[y * pitch + x], c, a * (e < 1 ? e : 1));
    }
}
static int wall_pattern(SDL_Surface *s, const char *name) {
  Uint32 *px = s->pixels; int pitch = s->pitch / 4;
  Uint32 bg = C_BG, ac = C_RING, card = C_CARD, tx = C_TEXT;
  wp_seed = 20261208u;
  if (!strcmp(name, "Bubbles")) {
    for (int y = 0; y < LH; y++) {                        /* gentle top-to-bottom wash */
      Uint32 row = 0xFF000000u | mix(bg, card, 0.55f * y / LH);
      for (int x = 0; x < LW; x++) px[y * pitch + x] = row;
    }
    for (int i = 0; i < 26; i++) {
      float r = 16 + wp_rand() * 74, cx = wp_rand() * LW, cy = wp_rand() * LH;
      Uint32 c = i % 3 == 0 ? ac : i % 3 == 1 ? mix(ac, tx, 0.35f) : mix(card, tx, 0.25f);
      wp_disc(px, pitch, cx, cy, r, 0.35f, c, 0.10f + 0.10f * wp_rand());
      wp_disc(px, pitch, cx - r * 0.35f, cy - r * 0.35f, r * 0.18f, 0.9f, tx, 0.10f);   /* shine */
    }
  } else if (!strcmp(name, "Waves")) {
    for (int y = 0; y < LH; y++) for (int x = 0; x < LW; x++) px[y * pitch + x] = 0xFF000000u | bg;
    for (int k = 0; k < 4; k++) {
      Uint32 c = mix(bg, k % 2 ? card : ac, 0.16f + 0.10f * k);
      float base = LH * (0.42f + 0.14f * k), amp = 14 + 6 * k, f = 0.011f + 0.004f * k, ph = 1.7f * k;
      for (int x = 0; x < LW; x++) {
        float top = base + amp * sinf(x * f + ph) + 0.5f * amp * sinf(x * f * 2.3f + ph * 1.3f);
        for (int y = SDL_max(0, (int)top); y < LH; y++) {
          float edge = y - top;                         /* soft crest */
          wp_blend(&px[y * pitch + x], c, edge < 2 ? edge / 2 : 1);
        }
      }
    }
  } else if (!strcmp(name, "Stars")) {
    Uint32 deep = mix(bg, 0x000000, T_LIGHT ? 0.0f : 0.35f);
    for (int y = 0; y < LH; y++) {
      Uint32 row = 0xFF000000u | mix(deep, mix(bg, ac, 0.18f), (float)y / LH);
      for (int x = 0; x < LW; x++) px[y * pitch + x] = row;
    }
    Uint32 star = T_LIGHT ? ac : tx;
    for (int i = 0; i < 170; i++) {
      float cx = wp_rand() * LW, cy = wp_rand() * LH, a = 0.25f + 0.6f * wp_rand();
      wp_disc(px, pitch, cx, cy, 1.2f + 1.3f * wp_rand(), 0.6f, star, a);
    }
    for (int i = 0; i < 12; i++) {                      /* a few twinkles with a glow */
      float cx = wp_rand() * LW, cy = wp_rand() * LH * 0.8f;
      wp_disc(px, pitch, cx, cy, 14, 1.0f, ac, 0.20f);
      for (int d = -9; d <= 9; d++) {
        float a = 0.7f * (1 - fabsf((float)d) / 10);
        int X = (int)cx + d, Y = (int)cy;
        if (X >= 0 && X < LW && Y >= 0 && Y < LH) wp_blend(&px[Y * pitch + X], star, a);
        X = (int)cx; Y = (int)cy + d;
        if (X >= 0 && X < LW && Y >= 0 && Y < LH) wp_blend(&px[Y * pitch + X], star, a);
      }
      wp_disc(px, pitch, cx, cy, 2.2f, 0.5f, star, 0.95f);
    }
  } else if (!strcmp(name, "Confetti")) {
    for (int y = 0; y < LH; y++) for (int x = 0; x < LW; x++) px[y * pitch + x] = 0xFF000000u | bg;
    static const Uint32 PAL[] = {0xFFC94D, 0x7FB3FF, 0xFF7AA2, 0x8FD694, 0xB794FF};
    for (int i = 0; i < 75; i++) {
      Uint32 c = i % 6 == 5 ? ac : PAL[i % 5];
      float cx = wp_rand() * LW, cy = wp_rand() * LH, a = T_LIGHT ? 0.42f : 0.32f;
      if (i % 2) wp_disc(px, pitch, cx, cy, 3 + 4 * wp_rand(), 0.3f, c, a);
      else {                                            /* a little ribbon: a short tilted capsule */
        float ang = wp_rand() * (float)M_PI, len = 8 + 8 * wp_rand();
        for (int k = 0; k <= 6; k++) {
          float t = (k / 6.0f - 0.5f) * len;
          wp_disc(px, pitch, cx + cosf(ang) * t, cy + sinf(ang) * t, 2.6f, 0.4f, c, a);
        }
      }
    }
  } else if (!strcmp(name, "Aurora")) {
    Uint32 c1 = mix(bg, ac, T_LIGHT ? 0.40f : 0.55f), c2 = mix(bg, card, 1.0f), c3 = mix(bg, tx, 0.14f);
    for (int y = 0; y < LH; y++)
      for (int x = 0; x < LW; x++) {
        float u = sinf(x * 0.0075f + y * 0.0042f) * 0.5f + 0.5f;
        float v = sinf(x * 0.0031f - y * 0.0093f + 1.3f) * 0.5f + 0.5f;
        float w = sinf((x + y) * 0.0019f + 2.1f) * 0.5f + 0.5f;
        Uint32 c = mix(bg, c1, u * v * 0.9f);
        c = mix(c, c2, w * 0.45f);
        c = mix(c, c3, (1 - u) * v * 0.35f);
        px[y * pitch + x] = 0xFF000000u | c;
      }
  } else if (!strcmp(name, "Pixels")) {
    /* a handheld's LCD: blocky hills and clouds in 8 px steps, then the dot grid over all */
    for (int y = 0; y < LH; y++) for (int x = 0; x < LW; x++) px[y * pitch + x] = 0xFF000000u | bg;
    Uint32 cloud = mix(bg, 0xFFFFFF, T_LIGHT ? 0.30f : 0.10f), far = mix(bg, card, 1.0f), near = mix(bg, tx, 0.30f);
    static const char *const CL[3] = {"..####....", ".########.", "##########"};
    for (int c = 0; c < 4; c++) {
      int cx0 = (int)(wp_rand() * (LW - 80)) / 8 * 8, cy0 = 40 + (int)(wp_rand() * 160) / 8 * 8;
      for (int r = 0; r < 3; r++) for (int k = 0; k < 10; k++) if (CL[r][k] == '#')
        for (int yy = 0; yy < 8; yy++) for (int xx = 0; xx < 8; xx++) {
          int X = cx0 + k * 8 + xx, Y = cy0 + r * 8 + yy;
          if (X < LW && Y < LH) px[Y * pitch + X] = 0xFF000000u | cloud;
        }
    }
    for (int x = 0; x < LW; x += 8) {
      int t1 = (LH - 96 - (int)(56 * (0.5f + 0.5f * sinf(x * 0.011f)))) / 8 * 8;
      int t2 = (LH - 40 - (int)(30 * (0.5f + 0.5f * sinf(x * 0.023f + 2.0f)))) / 8 * 8;
      for (int y = t1; y < LH; y++) for (int xx = 0; xx < 8 && x + xx < LW; xx++)
        px[y * pitch + x + xx] = 0xFF000000u | (y >= t2 ? near : far);
    }
    Uint32 grid = mix(bg, tx, 0.10f);
    for (int y = 0; y < LH; y++) for (int x = 0; x < LW; x++)
      if (x % 4 == 3 || y % 4 == 3) wp_blend(&px[y * pitch + x], grid, 0.35f);
  } else if (!strcmp(name, "Neon")) {
    /* a neon sunset over a glowing grid */
    int hz = (int)(LH * 0.56f);
    for (int y = 0; y < LH; y++) {
      float t = y < hz ? (float)y / hz : 0;
      Uint32 row = y < hz ? mix(bg, mix(bg, ac, 0.55f), t * t * 0.8f) : mix(bg, 0x000000, 0.35f);
      for (int x = 0; x < LW; x++) px[y * pitch + x] = 0xFF000000u | row;
    }
    float sx = LW / 2.0f, sy = hz - 6.0f, sr = 92;
    for (int y = (int)(sy - sr); y < hz; y++)
      for (int x = (int)(sx - sr); x <= (int)(sx + sr); x++) {
        float d = sqrtf((x - sx) * (x - sx) + (y - sy) * (y - sy));
        if (d > sr || x < 0 || x >= LW || y < 0) continue;
        float below = y - (sy - sr * 0.15f);
        if (below > 0 && (int)below % 13 < 2 + (int)(below / 14)) continue;     /* sun stripes */
        float k = (y - (sy - sr)) / (sr * 1.2f);
        wp_blend(&px[y * pitch + x], mix(0xFFD35C, ac, SDL_clamp(k, 0.0f, 1.0f)), SDL_min(1.0f, (sr - d) / 1.5f));
      }
    Uint32 gl = mix(0x3EE6FF, bg, T_LIGHT ? 0.2f : 0.35f);
    for (int i = 1; i < 18; i++) {                          /* horizontal lines, closer near the horizon */
      int y = hz + (int)(i * i * 0.85f);
      if (y >= LH) break;
      for (int x = 0; x < LW; x++) wp_blend(&px[y * pitch + x], gl, 0.55f);
    }
    for (int k = -14; k <= 14; k++)                         /* lines to the vanishing point */
      for (int y = hz; y < LH; y++) {
        float t = (float)(y - hz) / (LH - hz);
        int x = (int)(sx + k * (5 + 85 * t));
        if (x >= 0 && x < LW) wp_blend(&px[y * pitch + x], gl, 0.55f);
      }
  } else if (!strcmp(name, "Hills")) {
    /* a picture-book page: paper, a soft sun, round clouds, two rolling hills */
    for (int y = 0; y < LH; y++) for (int x = 0; x < LW; x++) {
      float n = (wp_rand() - 0.5f) * 0.035f;
      px[y * pitch + x] = 0xFF000000u | mix(bg, n > 0 ? 0xFFFFFF : tx, fabsf(n));
    }
    wp_disc(px, pitch, LW * 0.80f, 92, 44, 0.15f, mix(bg, ac, 0.45f), 0.9f);
    for (int c = 0; c < 3; c++) {
      float cx = 70 + c * 190 + wp_rand() * 40, cy = 70 + wp_rand() * 60;
      Uint32 w = mix(card, 0xFFFFFF, 0.6f);
      wp_disc(px, pitch, cx, cy, 22, 0.2f, w, 0.95f);
      wp_disc(px, pitch, cx + 24, cy - 10, 28, 0.2f, w, 0.95f);
      wp_disc(px, pitch, cx + 52, cy, 20, 0.2f, w, 0.95f);
    }
    Uint32 far = mix(bg, C_MUTED, 0.30f), near = mix(bg, ac, 0.28f);
    for (int x = 0; x < LW; x++) {
      int t1 = (int)(LH * 0.62f + 34 * sinf(x * 0.009f + 0.6f) + 12 * sinf(x * 0.023f));
      int t2 = (int)(LH * 0.78f + 26 * sinf(x * 0.012f + 2.4f));
      for (int y = SDL_max(0, t1); y < LH; y++) wp_blend(&px[y * pitch + x], y >= t2 ? near : far, y - t1 < 2 ? 0.5f : 1);
    }
  } else if (!strcmp(name, "Reef")) {
    /* under the sea: light from above, rays, bubbles, swaying seaweed */
    for (int y = 0; y < LH; y++) {
      Uint32 row = mix(mix(bg, 0x5FD3E0, 0.22f), mix(bg, 0x000000, 0.25f), (float)y / LH);
      for (int x = 0; x < LW; x++) {
        float r = 0.5f + 0.5f * sinf((x + y * 0.42f) * 0.021f) * sinf((x - y * 0.18f) * 0.007f + 1.0f);
        r = r * r * r * r;
        px[y * pitch + x] = 0xFF000000u | mix(row, tx, 0.10f * r * (1 - (float)y / LH));
      }
    }
    for (int i = 0; i < 9; i++) {
      float bx = 30 + i * 72 + wp_rand() * 30, hgt = 90 + wp_rand() * 110, ph = wp_rand() * 6;
      Uint32 c = mix(bg, i % 2 ? 0x3FAF7F : 0x7FC98A, 0.38f);
      for (int y = LH; y > LH - hgt; y -= 2) {
        float up = (LH - y) / hgt;                          /* thinner towards the tip */
        wp_disc(px, pitch, bx + 11 * sinf(y * 0.040f + ph) * up, (float)y, 4.2f * (1 - 0.6f * up), 0.5f, c, 0.8f);
      }
    }
    for (int i = 0; i < 22; i++) {                              /* bubbles: rings with a glint */
      float cx = wp_rand() * LW, cy = wp_rand() * LH * 0.85f, r = 4 + 10 * wp_rand();
      wp_disc(px, pitch, cx, cy, r, 0.25f, tx, 0.18f);
      wp_disc(px, pitch, cx, cy, r * 0.72f, 0.3f, mix(bg, 0x5FD3E0, 0.2f), 0.16f);
      wp_disc(px, pitch, cx - r * 0.35f, cy - r * 0.35f, r * 0.2f, 0.8f, tx, 0.35f);
    }
  } else if (!strcmp(name, "Moonlight")) {
    /* a clear night: deep sky, stars, a big moon, mountains */
    for (int y = 0; y < LH; y++) {
      Uint32 row = mix(mix(bg, 0x000000, 0.35f), mix(bg, ac, 0.10f), (float)y / LH);
      for (int x = 0; x < LW; x++) px[y * pitch + x] = 0xFF000000u | row;
    }
    for (int i = 0; i < 150; i++)
      wp_disc(px, pitch, wp_rand() * LW, wp_rand() * LH * 0.7f, 1.0f + 1.2f * wp_rand(), 0.6f, tx, 0.25f + 0.55f * wp_rand());
    float mx = LW * 0.74f, my = 112;
    wp_disc(px, pitch, mx, my, 96, 1.0f, ac, 0.16f);                                  /* glow */
    wp_disc(px, pitch, mx, my, 48, 0.06f, mix(ac, 0xFFFFFF, 0.55f), 1.0f);
    wp_disc(px, pitch, mx - 14, my - 10, 9, 0.5f, mix(ac, 0x000000, 0.12f), 0.35f);     /* craters */
    wp_disc(px, pitch, mx + 16, my + 12, 6, 0.5f, mix(ac, 0x000000, 0.12f), 0.35f);
    wp_disc(px, pitch, mx + 8, my - 20, 4, 0.5f, mix(ac, 0x000000, 0.12f), 0.30f);
    Uint32 m1 = mix(bg, card, 0.9f), m2 = mix(bg, 0x000000, 0.30f);
    for (int x = 0; x < LW; x++) {
      int t1 = (int)(LH * 0.60f + 50 * fabsf(sinf(x * 0.0085f)) + 18 * sinf(x * 0.031f));
      int t2 = (int)(LH * 0.76f + 30 * fabsf(sinf(x * 0.013f + 1.1f)));
      for (int y = SDL_max(0, t1); y < LH; y++) px[y * pitch + x] = 0xFF000000u | (y >= t2 ? m2 : m1);
    }
  } else if (!strcmp(name, "Sweets")) {
    /* candy stripes and sprinkles */
    Uint32 st = mix(bg, ac, T_LIGHT ? 0.05f : 0.10f);
    for (int y = 0; y < LH; y++) for (int x = 0; x < LW; x++)
      px[y * pitch + x] = 0xFF000000u | (((x + y) / 26) % 2 ? st : bg);
    static const Uint32 PAL[] = {0xFFC94D, 0x8FD694, 0x7FB3FF, 0xB794FF};
    for (int r = 0, y = 40; y < LH; y += 80, r++)
      for (int x = (r % 2) * 48 + 24; x < LW; x += 96)
        wp_disc(px, pitch, (float)x, (float)y, 5, 0.3f, PAL[(x / 96 + r) % 4], 0.35f);
  } else return 0;
  return 1;
}
static int wall_picture(SDL_Surface *s, const char *file) {
  char p[400]; snprintf(p, sizeof p, DATA "/wallpapers/%s", file);
  SDL_Surface *in = IMG_Load(p);
  if (!in) { fprintf(stderr, "wallpaper %s: %s\n", p, IMG_GetError()); return 0; }
  SDL_Surface *src = SDL_ConvertSurfaceFormat(in, SDL_PIXELFORMAT_ARGB8888, 0);
  SDL_FreeSurface(in);
  if (!src) return 0;
  float k = SDL_max((float)LW / src->w, (float)LH / src->h);    /* fill the screen, crop the rest */
  SDL_Rect sr = {0, 0, (int)(LW / k), (int)(LH / k)};
  sr.w = SDL_min(sr.w, src->w); sr.h = SDL_min(sr.h, src->h);
  sr.x = (src->w - sr.w) / 2; sr.y = (src->h - sr.h) / 2;
  int ok = SDL_SoftStretchLinear(src, &sr, s, NULL) == 0 || SDL_BlitScaled(src, &sr, s, NULL) == 0;
  SDL_FreeSurface(src);
  return ok;
}
static void wall_build(void) {
  if (wall_tex) SDL_DestroyTexture(wall_tex);
  wall_tex = NULL;
  if (!R || !set_wall[0]) return;
  SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, LW, LH, 32, SDL_PIXELFORMAT_ARGB8888);
  if (!s) return;
  int pic = set_wall[0] != '@';
  if (!(pic ? wall_picture(s, set_wall) : wall_pattern(s, set_wall + 1))) { SDL_FreeSurface(s); return; }
  if (pic) {                                    /* readable text over any photo */
    Uint32 *px = s->pixels; int pitch = s->pitch / 4;
    float wash = T_LIGHT ? 0.62f : 0.58f;
    for (int y = 0; y < LH; y++) for (int x = 0; x < LW; x++) wp_blend(&px[y * pitch + x], C_BG, wash);
  }
  wall_tex = SDL_CreateTextureFromSurface(R, s);
  SDL_FreeSurface(s);
  if (wall_tex) SDL_SetTextureBlendMode(wall_tex, SDL_BLENDMODE_BLEND);
}
/* Settings > Wallpaper: None, the patterns, then the pictures in mochi/wallpapers/ (A-Z) */
static int wall_names(char out[][128], int max) {
  int n = 0;
  if (n < max) out[n++][0] = 0;
  for (int i = 0; i < NWALLP && n < max; i++) snprintf(out[n++], 128, "@%s", WALL_PATTERNS[i]);
  int first = n;
  DIR *d = opendir(DATA "/wallpapers");
  struct dirent *e;
  while (d && (e = readdir(d)) && n < max) {
    const char *dot = strrchr(e->d_name, '.');
    if (e->d_name[0] == '.' || !dot || strlen(e->d_name) >= 128) continue;
    if (strcasecmp(dot, ".png") && strcasecmp(dot, ".jpg") && strcasecmp(dot, ".jpeg")) continue;
    snprintf(out[n++], 128, "%s", e->d_name);
  }
  if (d) closedir(d);
  qsort(out[first], (size_t)(n - first), 128, (int (*)(const void *, const void *))strcasecmp);
  return n;
}
static void wall_step(int d) {
  static char names[64][128];
  int n = wall_names(names, 64), at = 0;
  for (int i = 0; i < n; i++) if (!strcmp(names[i], set_wall)) at = i;
  at = (at + d + n) % n;
  snprintf(set_wall, sizeof set_wall, "%s", names[at]);
  wall_build();
}
static const char *wall_label(void) {
  static char l[64];
  if (!set_wall[0]) return "None";
  if (set_wall[0] == '@') return set_wall + 1;
  snprintf(l, sizeof l, "%s", set_wall);
  char *dot = strrchr(l, '.'); if (dot) *dot = 0;
  return l;
}
static void theme(void) {
  const Theme *t = &THEMES[set_theme];
  C_BG = t->bg; C_CARD = t->card; C_TEXT = t->text; C_MUTED = t->muted;
  C_RING = t->ring; C_ONRING = t->on_ring; T_LIGHT = t->light;
  C_SOFT = mix(t->bg, t->text, 0.08f);
  g_round = t->round ? t->round : 100;
  sfx_voice(t->voice);                          /* the menu sounds follow the theme */
  wall_build();                                 /* the patterns use the theme's colours */
}
/* changing theme: a whole-look theme brings its own background; leaving one takes it away
 * again (a wallpaper the player picked themself stays) */
static void theme_pick(int k) {
  const Theme *o = &THEMES[set_theme], *n = &THEMES[(k % NTHEMES + NTHEMES) % NTHEMES];
  if (o->wall && set_wall[0] == '@' && !strcmp(set_wall + 1, o->wall)) set_wall[0] = 0;
  if (n->wall && !set_wall[0]) snprintf(set_wall, sizeof set_wall, "@%s", n->wall);
  set_theme = (int)(n - THEMES);
  theme();
}

/* ---------------------------------------------------------------- actions */
static int quit_reason;   /* 1 = launch, 2 = power action */
static Uint32 launch_at;  /* launch animation start (game starts when it ends) */
static int launch_game = -1;
static int sfx_done;      /* a handler already chose its own sound */
static int timesup(void) { return limit_left() == 0 && !unlocked; }
/* /tmp/xumm-launch for session.sh: core, rom, performance profile, seconds left (-1 = no limit) */
/* per-system RetroArch settings, appended to retroarch.cfg for this launch only
 * (session.sh: --appendconfig). Software-drawn heavy systems hand the picture to a
 * second core (threaded video); the GL cores (N64, PSP) render on threads of their own. */
static void write_game_cfg(int sys) {
  const char *k = SYSTEMS[sys].sys;
  FILE *f = fopen("/tmp/retroarch-game.cfg", "w");
  if (!f) return;
  int threaded = !strcmp(k, "dos") || !strcmp(k, "arcade") || !strcmp(k, "neogeo") ||
                 !strcmp(k, "s32x") || !strcmp(k, "segacd");
  /* light systems never struggle: a shorter audio buffer makes sound feel snappier */
  int light = !sys_heavy(sys);
  fprintf(f, "video_threaded = \"%s\"\naudio_latency = \"%d\"\n", threaded ? "true" : "false", light ? 48 : 64);
  /* Frame pacing. With 2 swapchain images RetroArch's KMS driver blocks after every frame
   * until it is on screen, so emulating the next frame never overlaps showing this one: a
   * frame that takes a little over 16.7 ms waits a whole extra refresh (device profile:
   * an N64 game at 67 % speed with the emulator thread only 60 % busy and the GPU 32 %).
   * Systems that can drop below 60 fps get 3 (the flip is queued, the next frame starts at
   * once); the rest keep 2, the lowest input lag when every frame is on time. */
  int paced = !strcmp(k, "n64") || !strcmp(k, "psp") || !strcmp(k, "s32x") || !strcmp(k, "dos") ||
              !strcmp(k, "arcade");
  fprintf(f, "video_max_swapchain_images = \"%d\"\n", paced ? 3 : 2);
  /* the left stick works as the d-pad on systems that had no analog stick (it did nothing
   * there before); systems with real sticks keep them as sticks */
  int analog = !strcmp(k, "n64") || !strcmp(k, "ps1") || !strcmp(k, "psp") || !strcmp(k, "nds") ||
               !strcmp(k, "dos");
  fprintf(f, "input_player1_analog_dpad_mode = \"%d\"\ninput_player2_analog_dpad_mode = \"%d\"\n",
          analog ? 0 : 1, analog ? 0 : 1);
  /* PlayStation: a DualShock (517 = RETRO_DEVICE_SUBCLASS(ANALOG, 1)), not the original
   * digital pad, so the sticks work in 3D games and DualShock-only games run at all. It
   * starts in digital mode like the real one; games switch it, L3+R3 does by hand. */
  if (!strcmp(k, "ps1")) fputs("input_libretro_device_p1 = \"517\"\ninput_libretro_device_p2 = \"517\"\n", f);
  /* rewind (Settings): hold L2. On every system that doesn't use L2 itself, and only bound
   * for those games, so L2 keeps working normally everywhere else */
  if (set_rewind && sys_rewind(k) && (ra_l2_btn >= 0 || ra_l2_axis)) {
    /* bigger states: a rewind point every 2nd frame keeps it light */
    int every2 = !strcmp(k, "gba") || !strcmp(k, "snes") || !strcmp(k, "s32x") || !strcmp(k, "segacd") ||
                 !strcmp(k, "arcade") || !strcmp(k, "neogeo") || !strcmp(k, "pcecd") || !strcmp(k, "msx");
    fprintf(f, "rewind_enable = \"true\"\nrewind_granularity = \"%d\"\nrewind_buffer_size = \"41943040\"\n", every2 ? 2 : 1);
    if (ra_l2_btn >= 0) fprintf(f, "input_rewind_btn = \"%d\"\n", ra_l2_btn);
    else fputs("input_rewind_axis = \"+4\"\n", f);
  }
  fclose(f);
}
static void music_leave(void);
/* the files session.sh starts a game from; 0 = it can't start (msg says why) */
static int launch_write(int g, char *msg, size_t mn) {
  if (timesup()) { snprintf(msg, mn, "%s", bed_left() == 0 ? "Time for bed" : "That's all for today"); return 0; }
  char miss[80];
  if (!bios_ok(g, miss, sizeof miss)) {            /* say what's needed instead of a black screen */
    snprintf(msg, mn, "%s needs %s in the bios folder", SYSTEMS[games[g].sys].label, miss);
    return 0;
  }
  add_recent(games[g].path);
  write_game_cfg(games[g].sys);
  write_core_options(g);                           /* + mochi/game-options/<system|game>.txt */
  FILE *f = fopen("/tmp/xumm-launch", "w");
  if (!f) { snprintf(msg, mn, "Couldn't start the game"); return 0; }
  const char *perf = set_perf == 1 ? "max" : set_perf == 2 ? "saver" :
                     sys_heavy(games[g].sys) ? "max" : "balanced";
  /* lines 5-6 (system, title) are for the in-game menu (gwatch) */
  fprintf(f, "%s\n%s\n%s\n%d\n%d\n%s\n", SYSTEMS[games[g].sys].core, games[g].path, perf,
          unlocked ? -1 : limit_left(), games[g].sys, games[g].title);
  fclose(f);
  FILE *sk = fopen("/tmp/xumm-sticks", "w");          /* Settings > Sticks for PPSSPP */
  if (sk) { fprintf(sk, "%.2f %.2f\n", SDZ_PCT[set_sdz] / 100.0, SSENS_PCT[set_ssens] / 100.0); fclose(sk); }
  return 1;
}
static void launch(int g) {
  char m[160];
  if (!launch_write(g, m, sizeof m)) { if (!timesup()) toast(m); play(S_BUMP); sfx_done = 1; return; }
  play(S_LAUNCH); sfx_done = 1;
  music_leave();                                   /* the game gets the sound; Home resumes it */
  launch_game = g; launch_at = now_ms() ? now_ms() : 1;
}
static void open_cheats(int g, int from) {
  cprev = from; cheat_open(g); screen = CHEATS;
  a_cy = (float)csel; a_cscroll = 0;
}
static void open_game_menu(int g, int from) {
  gm_game = g; gm_from = from; gm_sel = 0; a_gmy = 0; a_gm = 0; gm_confirm = 0; gm_tweak = 0; screen = GAMEMENU;
}

/* ---------------------------------------------------------------- music
 * Songs from a "music" folder on either card (sub-folders = albums), played by SDL_mixer
 * inside the launcher: the console has one sound device, and the menu sounds go through
 * the same mixer. Music keeps playing on Home and while the console sleeps; starting a
 * game pauses it and Home carries on where it stopped (/tmp/mochi-music-resume). */
#define MAXTRK 2000
static char (*trk)[384];
static int ntrk, mu_sel, mu_cur = -1, mu_shuffle, mu_repeat;   /* repeat: 0 off, 1 all, 2 one */
static int mu_auto;                     /* started by "Music on Home" */
static double mu_pos, mu_dur;
static char mu_artist[160];
static float a_muy, a_muscroll;
#ifdef MOCHI_MIXER
static Mix_Music *mu_m;
static volatile int mu_ended;
static void mu_finished(void) { mu_ended = 1; }
#endif
static int mu_ext(const char *n) {
  const char *x = strrchr(n, '.');
  return x && (!strcasecmp(x, ".mp3") || !strcasecmp(x, ".ogg") || !strcasecmp(x, ".flac") || !strcasecmp(x, ".wav"));
}
static void mu_scan_dir(const char *dir, int depth) {
  DIR *d = opendir(dir); struct dirent *e;
  while (d && ntrk < MAXTRK && (e = readdir(d))) {
    if (e->d_name[0] == '.') continue;
    char p[384]; struct stat st;
    if ((size_t)snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= sizeof p || stat(p, &st)) continue;
    if (S_ISDIR(st.st_mode)) { if (depth < 3) mu_scan_dir(p, depth + 1); }
    else if (S_ISREG(st.st_mode) && mu_ext(e->d_name)) snprintf(trk[ntrk++], sizeof trk[0], "%s", p);
  }
  if (d) closedir(d);
}
static int mu_cmp(const void *a, const void *b) { return strcasecmp((const char *)a, (const char *)b); }
static void music_root(int k, char *out, size_t n) {   /* <card>/music; 2 = the games area */
  snprintf(out, n, "%s", k == 2 ? GAMES3 : k ? GAMES2 : GAMES1);
  char *sl = strrchr(out, '/'); if (sl) *sl = 0;
  size_t l = strlen(out); snprintf(out + l, n - l, "/music");
}
static void music_scan(void) {
  if (!trk) trk = calloc(MAXTRK, sizeof *trk);
  if (!trk) return;
  char keep[384] = "";
  if (mu_cur >= 0 && mu_cur < ntrk) snprintf(keep, sizeof keep, "%s", trk[mu_cur]);
  ntrk = 0;
  char r[300];
  music_root(0, r, sizeof r); mkdir(r, 0755); mu_scan_dir(r, 0);
  char r2[300]; music_root(1, r2, sizeof r2);
  if (strcmp(r2, r)) mu_scan_dir(r2, 0);                /* (the same folder only once) */
  char r3[300]; music_root(2, r3, sizeof r3);
  if (strcmp(r3, r) && strcmp(r3, r2)) mu_scan_dir(r3, 0);
  qsort(trk, ntrk, sizeof trk[0], mu_cmp);
  mu_cur = -1;                                          /* the playing song keeps its place */
  for (int i = 0; *keep && i < ntrk; i++) if (!strcmp(trk[i], keep)) mu_cur = i;
  if (mu_sel >= ntrk) mu_sel = ntrk ? ntrk - 1 : 0;
}
static void mu_name(int i, char *out, size_t n) {       /* "01 Song.mp3" -> "01 Song" */
  const char *b = strrchr(trk[i], '/'); b = b ? b + 1 : trk[i];
  const char *x = strrchr(b, '.');
  snprintf(out, n, "%.*s", (int)(x ? x - b : (long)strlen(b)), b);
}
static void mu_album(int i, char *out, size_t n) {      /* the folder the song is in */
  const char *s = trk[i], *sl = strrchr(s, '/');
  int L = sl ? (int)(sl - s) : 0, st = 0;
  for (int k = L - 1; k >= 0; k--) if (s[k] == '/') { st = k + 1; break; }
  snprintf(out, n, "%.*s", L - st, s + st);
  if (!strcmp(out, "music")) snprintf(out, n, "Music");
}
static void mu_flag(int on) {                           /* powerd: keep the sound on in sleep */
  if (on) { FILE *f = fopen("/tmp/mochi-music-playing", "w"); if (f) fclose(f); }
  else unlink("/tmp/mochi-music-playing");
}
static void music_stop(void) {
#ifdef MOCHI_MIXER
  if (mu_m) { Mix_HaltMusic(); Mix_FreeMusic(mu_m); mu_m = NULL; }
#endif
  mu_playing = 0; mu_flag(0);
}
static int music_play(int i, double at) {
  if (i < 0 || i >= ntrk) return 0;
  music_stop();
  mu_cur = i; mu_pos = at > 0 ? at : 0; mu_dur = 0;
  mu_name(i, mu_title, sizeof mu_title); mu_album(i, mu_artist, sizeof mu_artist);
#ifdef MOCHI_MIXER
  if (!adev) return 0;
  mu_m = Mix_LoadMUS(trk[i]);
  if (!mu_m) { fprintf(stderr, "music: %s: %s\n", trk[i], Mix_GetError()); return 0; }
  mu_ended = 0;
  if (Mix_PlayMusic(mu_m, 0)) { Mix_FreeMusic(mu_m); mu_m = NULL; return 0; }
  if (at > 1) Mix_SetMusicPosition(at);
  const char *t = Mix_GetMusicTitleTag(mu_m), *ar = Mix_GetMusicArtistTag(mu_m);
  if (t && *t) snprintf(mu_title, sizeof mu_title, "%s", t);
  if (ar && *ar) snprintf(mu_artist, sizeof mu_artist, "%s", ar);
  mu_dur = Mix_MusicDuration(mu_m);
#else
  mu_dur = 214;                                         /* preview: a pretend 3:34 song */
#endif
  mu_playing = 1; mu_flag(1);
  return 1;
}
static void music_pause(int pause) {
#ifdef MOCHI_MIXER
  if (!mu_m) return;
  if (pause) Mix_PauseMusic(); else Mix_ResumeMusic();
#endif
  mu_playing = !pause; mu_flag(mu_playing);
}
static void music_step(int dir) {                     /* next / previous song (skips bad files) */
  if (!ntrk) return;
  int n = mu_cur < 0 ? (dir > 0 ? -1 : 0) : mu_cur;
  for (int tries = 0; tries < ntrk; tries++) {
    if (mu_shuffle && ntrk > 1) { int r; do r = rand() % ntrk; while (r == mu_cur); n = r; }
    else n = (n + (dir ? dir : 1) + ntrk) % ntrk;
    if (music_play(n, 0)) break;
  }
  mu_sel = mu_cur;
}
static void music_tick(void) {
#ifdef MOCHI_MIXER
  if (mu_m && mu_playing) { double p = Mix_GetMusicPosition(mu_m); if (p >= 0) mu_pos = p; }
  if (mu_ended) {
    mu_ended = 0;
    if (mu_repeat == 2) music_play(mu_cur, 0);
    else if (mu_repeat == 1 || mu_shuffle || mu_cur + 1 < ntrk) music_step(1);
    else music_stop();
  }
#endif
}
static void music_save(void) {
  FILE *f = fopen(DATA "/music.txt", "w");
  if (!f) return;
  fprintf(f, "shuffle=%d\nrepeat=%d\npos=%.1f\npath=%s\n", mu_shuffle, mu_repeat, mu_pos,
          mu_cur >= 0 && mu_cur < ntrk ? trk[mu_cur] : "");
  fclose(f);
}
static void music_load_state(void) {
  FILE *f = fopen(DATA "/music.txt", "r"); char l[460], path[400] = ""; double pos = 0;
  while (f && fgets(l, sizeof l, f)) {
    l[strcspn(l, "\r\n")] = 0;
    if (!strncmp(l, "shuffle=", 8)) mu_shuffle = atoi(l + 8) != 0;
    else if (!strncmp(l, "repeat=", 7)) mu_repeat = SDL_clamp(atoi(l + 7), 0, 2);
    else if (!strncmp(l, "pos=", 4)) pos = atof(l + 4);
    else if (!strncmp(l, "path=", 5)) snprintf(path, sizeof path, "%s", l + 5);
  }
  if (f) fclose(f);
  int i = -1;
  for (int k = 0; *path && k < ntrk; k++) if (!strcmp(trk[k], path)) i = k;
  if (i >= 0) { mu_cur = mu_sel = i; mu_pos = pos; mu_name(i, mu_title, sizeof mu_title); mu_album(i, mu_artist, sizeof mu_artist); }
  /* back from a game (or a restart) while music was playing: carry on */
  if (!access("/tmp/mochi-music-resume", F_OK)) {
    unlink("/tmp/mochi-music-resume");
    if (i >= 0) music_play(i, pos);
  }
}
static void music_leave(void) {          /* the launcher is about to exit (game, restart, power) */
  if (mu_playing) { FILE *f = fopen("/tmp/mochi-music-resume", "w"); if (f) fclose(f); }
  if (ntrk) music_save();
  music_stop();
}
static void music_home_auto(void) {     /* Settings > Music on Home */
  if (set_mmusic && !mu_playing && ntrk) {
    mu_auto = 1;
    if (mu_cur >= 0) music_play(mu_cur, mu_pos); else { mu_shuffle = 1; music_step(1); }
  } else if (!set_mmusic && mu_auto && mu_playing) { music_pause(1); mu_auto = 0; }
}
static void icon_note(int cx, int cy, Uint32 c) {
  disc(cx - 5, cy + 6, 5, c, 255);
  rrect(cx - 1, cy - 9, 3, 16, 1, c, 255);
  line(cx + 1, cy - 9, cx + 8, cy - 5, 3, c, 255);
}
static void icon_play(int cx, int cy, int r, Uint32 c) {       /* filled triangle pointing right */
  for (int dy = -r; dy <= r; dy++) {
    int w = (int)lroundf((r - abs(dy)) * 1.6f);
    if (w > 0) fill(cx - r * 2 / 3, cy + dy, w, 1, c, 255);
  }
}
static void icon_pause(int cx, int cy, int r, Uint32 c) {
  rrect(cx - r * 2 / 3, cy - r, r / 2 + 1, 2 * r, 2, c, 255);
  rrect(cx + r / 6, cy - r, r / 2 + 1, 2 * r, 2, c, 255);
}
static void fmt_mmss(double s, char *out, size_t n) {
  int t = s > 0 ? (int)s : 0;
  snprintf(out, n, "%d:%02d", t / 60, t % 60);
}
static void draw_music(void) {
  topbar("Music");
  if (!ntrk) {
    rrect(LW / 2 - 36, 140, 72, 72, 20, C_CARD, 255);
    icon_note(LW / 2, 176, C_MUTED);
    text(fTitle, "No music yet", LW / 2, 232, C_TEXT, 1);
    text(fBodyR, "Put MP3, OGG or FLAC songs in a \"music\" folder on the card,", LW / 2, 266, C_MUTED, 1);
    text(fBodyR, "or send them from your phone with Settings > Add games.", LW / 2, 290, C_MUTED, 1);
    static const char *const kv[] = {"B", "Back"};
    hints(NULL, kv, 1);
    return;
  }
  if (mu_sel >= ntrk) mu_sel = ntrk - 1;
  /* now playing */
  rrect(24, 54, LW - 48, 104, 18, C_CARD, T_LIGHT ? 255 : 220);
  rrect(38, 66, 80, 80, 14, C_RING, 255);
  icon_note(78, 106, C_ONRING);
  char t[200], a1[16], a2[16];
  if (mu_cur >= 0) {
    text_fit(fTitle, mu_title, 134, 64, C_TEXT, LW - 134 - 80, 0);
    text_fit(fSmall, mu_artist, 134, 94, C_MUTED, 300, 0);
    float f = mu_dur > 0 ? (float)SDL_clamp(mu_pos / mu_dur, 0.0, 1.0) : 0;
    int bx = 134, bw = LW - 134 - 44;
    rrect(bx, 124, bw, 6, 3, C_TEXT, 40);
    if (f > 0) rrect(bx, 124, (int)(bw * f) < 6 ? 6 : (int)(bw * f), 6, 3, C_RING, 255);
    fmt_mmss(mu_pos, a1, sizeof a1); fmt_mmss(mu_dur, a2, sizeof a2);
    text(fSmall, a1, bx, 134, C_MUTED, 0);
    if (mu_dur > 0) text(fSmall, a2, bx + bw, 134, C_MUTED, 2);
    if (mu_playing) icon_pause(LW - 58, 76, 9, C_TEXT); else icon_play(LW - 58, 76, 9, C_TEXT);
  } else {
    text(fTitle, "Pick a song", 134, 72, C_TEXT, 0);
    snprintf(t, sizeof t, "%d song%s", ntrk, ntrk == 1 ? "" : "s");
    text(fSmall, t, 134, 104, C_MUTED, 0);
  }
  snprintf(t, sizeof t, "%s%s%s", mu_shuffle ? "Shuffle" : "", mu_shuffle && mu_repeat ? "  \xC2\xB7  " : "",
           mu_repeat == 1 ? "Repeat all" : mu_repeat == 2 ? "Repeat one" : "");
  if (*t) text(fSmall, t, LW - 44, 94, C_RING, 2);
  /* the list */
  int y0 = 170, step = 44, vis = 6, first = mu_sel - 2;
  if (first > ntrk - vis) first = ntrk - vis;
  if (first < 0) first = 0;
  a_muscroll = ease(a_muscroll, (float)first, 18);
  a_muy = ease(a_muy, (float)mu_sel, 24);
  SDL_Rect clip = {0, y0 - 4, LW, LH - 40 - y0 + 4};
  SDL_RenderSetClipRect(R, &clip);
  int hy = (int)lroundf(y0 + (a_muy - a_muscroll) * step);
  rrect(24 - 3, hy - 3, LW - 48 + 6, step - 4 + 6, 15, C_RING, 255);
  rrect(24, hy, LW - 48, step - 4, 12, mix(C_CARD, C_TEXT, T_LIGHT ? 0.02f : 0.06f), 255);
  for (int i = 0; i < ntrk; i++) {
    float fy = y0 + (i - a_muscroll) * step;
    if (fy < y0 - step || fy > LH - 40) continue;
    int y = (int)lroundf(fy), sel = i == mu_sel;
    if (!sel) rrect(24, y, LW - 48, step - 4, 12, C_CARD, T_LIGHT ? 255 : 170);
    char nm[200], al[160]; mu_name(i, nm, sizeof nm); mu_album(i, al, sizeof al);
    if (i == mu_cur) icon_note(46, y + 20, C_RING);
    text_fit(fBody, nm, 64, y + 10, i == mu_cur ? C_RING : sel ? C_TEXT : mix(C_TEXT, C_MUTED, 0.3f), LW - 64 - 200, 0);
    text_fit(fSmall, al, LW - 44, y + 13, C_MUTED, 170, 2);
  }
  vgrad(0, y0 - 4, LW, 8, C_BG, 255, 0);
  vgrad(0, LH - 40 - 20, LW, 20, C_BG, 0, 255);
  SDL_RenderSetClipRect(R, NULL);
  static const char *const kv[] = {"A", "Play", "Y", "Shuffle", "X", "Repeat", "B", "Back"};
  static const char *const kvk[] = {"A", "Play", "B", "Back"};
  if (set_kids && !unlocked) hints("L / R: song", kvk, 2); else hints("L / R: song", kv, 4);
}

/* ---------------------------------------------------------------- Settings pages */
/* Show systems: hide the ones nobody plays (their games stay on the card) */
static int hd_sel, hd_n, hd_sys[NSYS], hd_cnt[NSYS];
static float a_hdy, a_hdscroll, a_hdk[NSYS];
static void hide_list(void) {
  int cnt[NSYS] = {0};
  for (int i = 0; i < ngames; i++) cnt[games[i].sys]++;
  hd_n = 0;
  for (int k = 0; k < NSYS; k++) if (cnt[k]) { hd_sys[hd_n] = k; hd_cnt[hd_n] = cnt[k]; hd_n++; }
  if (hd_sel >= hd_n) hd_sel = hd_n ? hd_n - 1 : 0;
}
/* Settings > Play time: today, this week, a bar for each of the last 7 days and the most
 * played games of the week, from playtime.log ("<end epoch>\t<seconds>\t<rom path>"). Without
 * a set clock the days can't be told apart: then only this session's total is shown. */
#define PT_TOP 5
static int pt_day[7], pt_today, pt_week, pt_top_n, pt_top_secs[PT_TOP];
static char pt_top[PT_TOP][120];
static void pt_load(void) {
  memset(pt_day, 0, sizeof pt_day); pt_today = pt_week = pt_top_n = 0;
  if (!clock_ok()) {
    FILE *f = fopen("/tmp/xumm-today", "r"); char l[700]; long e; int s;
    while (f && fgets(l, sizeof l, f)) if (sscanf(l, "%ld\t%d", &e, &s) == 2 && s > 0 && s < 86400) pt_today += s;
    if (f) fclose(f);
    return;
  }
  time_t now = time(NULL); struct tm tm; localtime_r(&now, &tm);
  tm.tm_hour = tm.tm_min = tm.tm_sec = 0; tm.tm_mday++; tm.tm_isdst = -1;
  time_t next_midnight = mktime(&tm);
  static char path[64][600]; static int secs[64]; int np = 0;
  FILE *f = fopen(DATA "/playtime.log", "r"); char l[700];
  while (f && fgets(l, sizeof l, f)) {
    long e; int s; char p[600];
    if (sscanf(l, "%ld\t%d\t%599[^\r\n]", &e, &s, p) != 3 || s <= 0 || s >= 86400 || e > (long)next_midnight) continue;
    long ago = ((long)next_midnight - 1 - e) / 86400;           /* 0 = today */
    if (ago < 0 || ago > 6) continue;
    pt_day[6 - ago] += s; pt_week += s;
    if (!ago) pt_today += s;
    int i = 0;
    while (i < np && strcmp(path[i], p)) i++;
    if (i == np && np < 64) { snprintf(path[np], sizeof path[0], "%s", p); secs[np++] = 0; }
    if (i < np) secs[i] += s;
  }
  if (f) fclose(f);
  for (int k = 0; k < PT_TOP; k++) {                            /* the week's most played */
    int best = -1;
    for (int i = 0; i < np; i++) if (secs[i] > 0 && (best < 0 || secs[i] > secs[best])) best = i;
    if (best < 0) break;
    int g = game_by_path(path[best]);
    if (g >= 0) snprintf(pt_top[k], sizeof pt_top[0], "%s", games[g].title);
    else { char b[300]; base_name(path[best], b, sizeof b); nice_title(b, pt_top[k], sizeof pt_top[0]); }
    pt_top_secs[k] = secs[best]; pt_top_n = k + 1; secs[best] = 0;
  }
}
static void draw_playtime(void) {
  topbar("Play time");
  char a[48], t[96];
  fmt_duration(pt_today, a, sizeof a);
  rrect(24, 56, (LW - 60) / 2, 70, 16, C_CARD, T_LIGHT ? 255 : 220);
  text(fSmall, "Today", 42, 68, C_MUTED, 0); text(fTitle, pt_today ? a : "Nothing yet", 42, 88, C_TEXT, 0);
  if (!clock_ok()) {
    text_fit(fBody, "Set the clock (Settings > Date & time) to see play time by day.", 24, 150, C_MUTED, LW - 48, 0);
    static const char *const kv[] = {"B", "Back"}; hints(NULL, kv, 1);
    return;
  }
  fmt_duration(pt_week, a, sizeof a);
  int x2 = 24 + (LW - 60) / 2 + 12;
  rrect(x2, 56, (LW - 60) / 2, 70, 16, C_CARD, T_LIGHT ? 255 : 220);
  text(fSmall, "Last 7 days", x2 + 18, 68, C_MUTED, 0); text(fTitle, pt_week ? a : "Nothing yet", x2 + 18, 88, C_TEXT, 0);
  int mx = 1; for (int i = 0; i < 7; i++) if (pt_day[i] > mx) mx = pt_day[i];
  time_t now = time(NULL);
  static const char *const WD[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  int bx = 40, bw = (LW - 80) / 7, base = 228;
  for (int i = 0; i < 7; i++) {                                 /* oldest on the left, today on the right */
    time_t d = now - (time_t)(6 - i) * 86400; struct tm dt; localtime_r(&d, &dt);
    int h = pt_day[i] * 76 / mx;
    rrect(bx + i * bw + bw / 2 - 12, base - 76, 24, 76, 8, C_TEXT, 18);
    if (h > 0) rrect(bx + i * bw + bw / 2 - 12, base - (h < 8 ? 8 : h), 24, h < 8 ? 8 : h, 8, i == 6 ? C_RING : C_TEXT, i == 6 ? 255 : 120);
    text(fSmall, i == 6 ? "Today" : WD[dt.tm_wday], bx + i * bw + bw / 2, base + 6, i == 6 ? C_TEXT : C_MUTED, 1);
  }
  text(fSmall, pt_top_n ? "MOST PLAYED THIS WEEK" : "No games played this week", 24, 262, C_MUTED, 0);
  for (int k = 0; k < pt_top_n; k++) {
    int y = 284 + k * 28;
    fmt_duration(pt_top_secs[k], a, sizeof a);
    snprintf(t, sizeof t, "%s", a);
    int tw = text(fBody, t, LW - 24, y, C_MUTED, 2);
    text_fit(fBody, pt_top[k], 24, y, C_TEXT, LW - 72 - tw, 0);
  }
  static const char *const kv[] = {"B", "Back"};
  hints(NULL, kv, 1);
}
static void draw_hide(void) {
  topbar("Show systems");
  hide_list();
  if (!hd_n) {
    text(fTitle, "No games yet", LW / 2, 200, C_TEXT, 1);
    static const char *const kv[] = {"B", "Back"};
    hints(NULL, kv, 1);
    return;
  }
  int vis = 6, first = hd_sel - 2;
  if (first > hd_n - vis) first = hd_n - vis;
  if (first < 0) first = 0;
  a_hdscroll = ease(a_hdscroll, (float)first, 18);
  a_hdy = ease(a_hdy, (float)hd_sel, 22);
  SDL_Rect clip = {0, 50, LW, 342};
  SDL_RenderSetClipRect(R, &clip);
  int hy = (int)lroundf(56 + (a_hdy - a_hdscroll) * 56);
  rrect(24 - 3, hy - 3, LW - 48 + 6, 52, 17, C_RING, 255);
  for (int i = 0; i < hd_n; i++) {
    float fy = 56 + (i - a_hdscroll) * 56;
    if (fy < 0 || fy > LH) continue;
    int y = (int)lroundf(fy), sel = i == hd_sel, k = hd_sys[i];
    rrect(24, y, LW - 48, 46, 14, sel ? mix(C_CARD, C_TEXT, T_LIGHT ? 0.02f : 0.06f) : C_CARD, T_LIGHT || sel ? 255 : 200);
    text(fBody, SYSTEMS[k].label, 44, y + 13, sel ? C_TEXT : mix(C_TEXT, C_MUTED, 0.4f), 0);
    char c[32]; snprintf(c, sizeof c, "%d game%s", hd_cnt[i], hd_cnt[i] == 1 ? "" : "s");
    text(fSmall, c, LW - 108, y + 15, C_MUTED, 2);
    a_hdk[k] = ease(a_hdk[k], sys_hidden[k] ? 0.0f : 1.0f, 18);
    toggle(LW - 92, y + 10, a_hdk[k]);
  }
  vgrad(0, 50, LW, 8, C_BG, 255, 0);
  vgrad(0, 50 + 342 - 22, LW, 22, C_BG, 0, 255);
  SDL_RenderSetClipRect(R, NULL);
  text_fit(fSmall, "Hidden systems leave Home and All games. Their games stay on the card.", 24, LH - 40 - 18, C_MUTED, LW - 48, 0);
  static const char *const kv[] = {"A", "Show / hide", "B", "Back"};
  hints(NULL, kv, 2);
}
/* Controls: every button, in one place */
static int hp_top;
static const struct { const char *k1, *k2, *what; } HELPROWS[] = {
  {"G", NULL, "In a game: the Mochi menu (save slots, fast forward, cheats)"},
  {"G", "hold", "In a game: Home (the game waits; carry on or switch)"},
  {"G", "R", "Take a screenshot, on Home or in a game (see Album)"},
  {"G", "L1", "In a game: quick save to slot 4.  G + L2: load it"},
  {"POWER", NULL, "Tap: sleep and wake.  Hold 3 s: save and switch off"},
  {"VOL", NULL, "Volume, in menus and in games"},
  {"A", NULL, "Play, choose"},
  {"B", NULL, "Back"},
  {"X", NULL, "On a game: cheats, saves, start over, delete"},
  {"Y", NULL, "Add or remove a favourite"},
  {"L", "R", "All games: switch system.  Music: previous / next song"},
  {"START", NULL, "All games: search by name"},
  {"SELECT", NULL, "All games: surprise me (jumps to a random game)"},
  {"SELECT", "START", "Hold 3 s on Home: Settings in kids mode"},
  {"L2", "hold", "Rewind (if turned on; not N64, PS1, PSP, DS)"},
  {"L2", NULL, "DS: flip screens.  Right stick + R2: touch"},
};
#define NHELP (int)(sizeof HELPROWS / sizeof HELPROWS[0])
static void draw_help(void) {
  topbar("Controls");
  int vis = 8;
  if (hp_top > NHELP - vis) hp_top = NHELP - vis;
  if (hp_top < 0) hp_top = 0;
  for (int r = 0; r < vis && hp_top + r < NHELP; r++) {
    int i = hp_top + r, y = 58 + r * 46;
    rrect(24, y, LW - 48, 40, 12, C_CARD, T_LIGHT ? 255 : 200);
    const char *k1 = HELPROWS[i].k1, *what = HELPROWS[i].what;
    /* the A/B rows follow Settings > Confirm button */
    if (set_abswap && !HELPROWS[i].k2 && !strcmp(k1, "A")) what = "Back";
    else if (set_abswap && !HELPROWS[i].k2 && !strcmp(k1, "B")) what = "Play, choose";
    int x = 40;
    x += keycap(x, y + 9, k1) + 6;
    if (HELPROWS[i].k2) {
      if (!strcmp(HELPROWS[i].k2, "hold")) x += text(fSmall, "hold", x, y + 12, C_MUTED, 0) + 6;
      else { x += text(fSmall, "+", x, y + 11, C_MUTED, 0) + 6; x += keycap(x, y + 9, HELPROWS[i].k2) + 6; }
    }
    text_fit(fBodyR, what, 196, y + 10, C_TEXT, LW - 196 - 36, 0);
  }
  static const char *const kv[] = {"\xE2\x96\xB2\xE2\x96\xBC", "Scroll", "B", "Back"};
  hints(NULL, kv, 2);
}
/* Settings > Sticks: both sticks live (the dot follows the stick, the ring is the dead
 * zone), dead zone and sensitivity for every emulator, and re-centering. The driver
 * measures each stick's centre at power-on; a stick touched then sits off-centre until
 * re-centred (its adc_cal switch). */
static int stk_sel;
static float a_stky;
static SDL_Joystick *stk_js;
static void stk_open(void) {
#ifndef PREVIEW
  if (!SDL_WasInit(SDL_INIT_JOYSTICK)) SDL_InitSubSystem(SDL_INIT_JOYSTICK);
  if (!stk_js && SDL_NumJoysticks() > 0) stk_js = SDL_JoystickOpen(0);
#endif
}
static void stk_close(void) { if (stk_js) SDL_JoystickClose(stk_js); stk_js = NULL; }
/* the joypad driver's sysfs folder (xu10-joypad: adc_cal; Mochi's kernel patch adds adc_raw,
 * adc_tuning and adc_deadzone) */
static char joy_dir[200];
static int joy_find(void) {
  if (*joy_dir) return 1;
  DIR *d = opendir("/sys/devices/platform");
  struct dirent *e;
  while (d && (e = readdir(d))) {
    if (e->d_name[0] == '.') continue;
    char p[300]; snprintf(p, sizeof p, "/sys/devices/platform/%s/adc_cal", e->d_name);
    if (access(p, W_OK) == 0) { snprintf(joy_dir, sizeof joy_dir, "/sys/devices/platform/%s", e->d_name); break; }
  }
  if (d) closedir(d);
  return *joy_dir != 0;
}
static int joy_write(const char *attr, const char *val) {
  char p[260]; if (!joy_find()) return -1;
  snprintf(p, sizeof p, "%s/%s", joy_dir, attr);
  FILE *f = fopen(p, "w"); if (!f) return -1;
  int ok = fputs(val, f) >= 0; ok &= fclose(f) == 0;
  return ok ? 0 : -1;
}
static void sticks_recenter(void) {
  toast(joy_write("adc_cal", "1") == 0 ? "Sticks re-centred" : "Couldn't re-centre the sticks");
}
/* Calibration (Settings > Sticks > Calibrate): 1 let go (centre is measured once the sticks
 * are still), 2 roll both sticks round their edges (each direction's real travel is
 * measured), 3 done: every direction is scaled so it reaches full a little before the
 * stick's edge. Saved as mochi/sticks-cal.txt, put back by startup.sh at every boot. */
typedef struct { int code, inv, raw, max; } JoyAx;
static JoyAx jax[4]; static int njax;
#define CAL_SEC 24
/* steps: 1 let go, 5 push right, 6 push up (which wire is which axis, and which way),
 * 2 roll round the edges, 3 done. Each stick has two wires (amux channels: right stick
 * 0/1, left stick 2/3); consoles of one model are wired differently, so the two pushes
 * decide which wire is horizontal and which way each one points. */
static int cal_step, cal_pos[4], cal_neg[4], cal_old_ok, cal_result, cal_flips, cal_axes_old_ok, cal_force;
static char cal_old[64], cal_axes_old[48];
static Uint32 cal_dir_at;
static int cal_h[2], cal_hneg[2], cal_got[2];          /* per stick (0 left, 1 right): horizontal wire */
static float cal_sec[2][CAL_SEC];
static Uint32 cal_still_at; static int cal_last[4];
static int joy_read(void) {
#ifdef PREVIEW
  static const int codes[4] = {ABS_RY, ABS_RX, ABS_Y, ABS_X};
  float t = vclock / 520.0f;
  njax = 4;
  for (int i = 0; i < 4; i++) {
    jax[i].code = codes[i]; jax[i].inv = i == 1 || i == 2; jax[i].max = 1800;
    float c = (i == 1 || i == 3) ? cosf(t + (i < 2 ? 1.3f : 0)) : sinf(t + (i < 2 ? 1.3f : 0));
    jax[i].raw = cal_step == 2 ? (int)(c * (c > 0 ? 1240 : 1130)) : 0;
  }
  if (cal_step == 5 || cal_step == 6) {           /* a push right / up on a simulated console */
    const char *w = getenv("XUMM_SIMWIRE"); int swap = w && strstr(w, "swap"), rev = w && strstr(w, "rev");
    for (int st = 0; st < 2; st++) {
      int hx = st ? 1 : 3, vy = st ? 0 : 2;       /* the wires as the device tree names them */
      if (swap && st == 0) { int t = hx; hx = vy; vy = t; }
      int sgn = rev && st == 0 ? -1 : 1;
      jax[hx].raw = cal_step == 5 ? sgn * 700 : 30;
      jax[vy].raw = cal_step == 6 ? -sgn * 700 : -20;
    }
  }
  return 1;
#else
  char p[260]; if (!joy_find()) return 0;
  snprintf(p, sizeof p, "%s/adc_raw", joy_dir);
  FILE *f = fopen(p, "r"); if (!f) return 0;
  njax = 0;
  while (njax < 4 && fscanf(f, "%d %d %d %d", &jax[njax].code, &jax[njax].inv, &jax[njax].raw, &jax[njax].max) == 4) njax++;
  fclose(f);
  return njax == 4;
#endif
}
static int joy_ch(int code) { for (int i = 0; i < njax; i++) if (jax[i].code == code) return i; return -1; }
static float joy_disp(int code) {                 /* -1..1 in the reported direction, raw travel */
  int c = joy_ch(code); if (c < 0) return 0;
  float v = jax[c].raw / (float)(jax[c].max > 0 ? jax[c].max : 1800);
  return jax[c].inv ? -v : v;
}
static int sticks_calibrated(void) { return access(DATA "/sticks-cal.txt", F_OK) == 0; }
static void cal_start(void) {
  cal_step = 1; cal_still_at = 0; cal_result = 0;
  memset(cal_pos, 0, sizeof cal_pos); memset(cal_neg, 0, sizeof cal_neg); memset(cal_sec, 0, sizeof cal_sec);
  cal_old_ok = 0;
#ifndef PREVIEW
  char p[260];
  if (joy_find()) {
    snprintf(p, sizeof p, "%s/adc_tuning", joy_dir);
    FILE *f = fopen(p, "r");
    if (f) {
      int v[8], n = 0; while (n < 8 && fscanf(f, "%d", &v[n]) == 1) n++;
      fclose(f);
      if (n == 8) { snprintf(cal_old, sizeof cal_old, "%d %d %d %d %d %d %d %d", v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]); cal_old_ok = 1; }
    }
    snprintf(p, sizeof p, "%s/adc_axes", joy_dir);
    f = fopen(p, "r");
    cal_axes_old_ok = 0;
    if (f) { cal_axes_old_ok = fgets(cal_axes_old, sizeof cal_axes_old, f) != NULL; fclose(f); }
  }
#endif
  cal_flips = 0; cal_dir_at = 0; cal_force = 0; cal_got[0] = cal_got[1] = 0;
}
static void cal_cancel(void) {
  if (cal_old_ok) joy_write("adc_tuning", cal_old);
  if (cal_axes_old_ok) joy_write("adc_axes", cal_axes_old);
  cal_step = 0;
}
/* one stick pushed clearly one way: the bigger wire reading is at least 200 (of about
 * 700-900 travel) and the other wire under 60 % of it */
static int cal_clear(int st, int want_h, int *wire) {
  int a = st ? 1 : 3, b = st ? 0 : 2;                 /* its two wires */
  int d = abs(jax[a].raw) >= abs(jax[b].raw) ? a : b, o = d == a ? b : a;
  if (want_h < 0) { if (abs(jax[d].raw) < 200 || abs(jax[o].raw) * 10 > abs(jax[d].raw) * 6) return 0; *wire = d; return 1; }
  /* the up push: the wire that wasn't horizontal must be the one moving now */
  int v = cal_h[st] == a ? b : a;
  if (abs(jax[v].raw) < 200 || abs(jax[cal_h[st]].raw) * 10 > abs(jax[v].raw) * 6) return 0;
  *wire = v; return 1;
}
/* both pushes done: right = positive, up = negative on ABS_X/ABS_Y (left) and
 * ABS_RX/ABS_RY (right), the Linux / SDL convention; written to the driver's adc_axes,
 * kept in mochi/sticks-axes.txt (startup.sh puts it back at every start) */
static void cal_axes_apply(const int vwire[2], const int vpos[2]) {
  int code[4], inv[4];
  for (int c = 0; c < 4; c++) { code[c] = jax[c].code; inv[c] = jax[c].inv; }
  for (int st = 0; st < 2; st++) {
    code[cal_h[st]] = st ? ABS_RX : ABS_X; inv[cal_h[st]] = cal_hneg[st];
    code[vwire[st]] = st ? ABS_RY : ABS_Y; inv[vwire[st]] = vpos[st];
  }
  cal_flips = 0;
  for (int c = 0; c < 4; c++) cal_flips += code[c] != jax[c].code || inv[c] != jax[c].inv;
  char line[48];
  snprintf(line, sizeof line, "%d %d %d %d %d %d %d %d", code[0], inv[0], code[1], inv[1], code[2], inv[2], code[3], inv[3]);
  int ok = 1;
#ifndef PREVIEW
  ok = joy_write("adc_axes", line) == 0;
  if (!ok) {                                         /* older kernel: directions only, if no swap */
    int swapped = 0; for (int c = 0; c < 4; c++) swapped |= code[c] != jax[c].code;
    char il[16]; snprintf(il, sizeof il, "%d %d %d %d", inv[0], inv[1], inv[2], inv[3]);
    ok = !swapped && joy_write("adc_invert", il) == 0;
  }
#endif
  fprintf(stderr, "stick axes: %s (%d changed%s)\n", line, cal_flips, ok ? "" : ", NOT applied");
  if (ok) {
    FILE *o = fopen(DATA "/sticks-axes.txt", "w");
    if (o) { fprintf(o, "%s\n", line); fclose(o); }
    for (int c = 0; c < 4; c++) { jax[c].code = code[c]; jax[c].inv = inv[c]; }
  } else cal_flips = -1;
}
/* per stick: how many of the 24 directions have been pushed out near the edge */
static int cal_covered(int s) {
  float m = 0; int n = 0;
  for (int k = 0; k < CAL_SEC; k++) m = SDL_max(m, cal_sec[s][k]);
  if (m < 0.25f) return 0;
  for (int k = 0; k < CAL_SEC; k++) n += cal_sec[s][k] >= 0.78f * m;
  return n;
}
static void cal_finish(void) {
  int dz = 48;
#ifndef PREVIEW
  char p[260]; snprintf(p, sizeof p, "%s/adc_deadzone", joy_dir);
  FILE *f = fopen(p, "r"); if (f) { if (fscanf(f, "%d", &dz) != 1) dz = 48; fclose(f); }
#endif
  int v[8], bad = 0;
  int old[8] = {200, 200, 200, 200, 200, 200, 200, 200};
  if (cal_old_ok) sscanf(cal_old, "%d %d %d %d %d %d %d %d", &old[0], &old[1], &old[2], &old[3], &old[4], &old[5], &old[6], &old[7]);
  for (int c = 0; c < 4; c++) for (int dir = 0; dir < 2; dir++) {
    int travel = (dir ? cal_neg[c] : cal_pos[c]) - dz, mx = c < njax && jax[c].max > 0 ? jax[c].max : 1800;
    if (travel < 300) { v[2 * c + dir] = old[2 * c + dir]; bad++; continue; }
    /* full output at 92 % of the measured travel: the edge is reached for sure */
    int t = (int)ceilf(mx * 100.0f / (travel * 0.92f));
    v[2 * c + dir] = SDL_clamp(t, 60, 1000);
  }
  char line[96];
  snprintf(line, sizeof line, "%d %d %d %d %d %d %d %d", v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]);
  int ok = 1;
#ifndef PREVIEW
  ok = joy_write("adc_tuning", line) == 0;
#endif
  if (ok) {
    FILE *o = fopen(DATA "/sticks-cal.txt", "w");
    if (o) { fprintf(o, "%s\n", line); fclose(o); }
    char lg[200]; snprintf(lg, sizeof lg, "stick calibration: %s (travel +/-: %d/%d %d/%d %d/%d %d/%d, dz %d)", line,
                           cal_pos[0], cal_neg[0], cal_pos[1], cal_neg[1], cal_pos[2], cal_neg[2], cal_pos[3], cal_neg[3], dz);
    fprintf(stderr, "%s\n", lg);
  }
  cal_result = ok ? (bad ? 2 : 1) : -1;
  cal_step = 3;
  play(ok ? S_TOGGLE_ON : S_BUMP);
}
/* one step of the calibration, every frame while it runs */
static void cal_tick(void) {
  if (!cal_step || cal_step == 3) return;
  if (!joy_read()) { cal_result = -2; cal_step = 3; return; }       /* kernel without the patch */
  Uint32 now = now_ms();
  if (cal_step == 1) {                                              /* still for 1 s = centre */
    int still = 1;
    for (int c = 0; c < 4; c++) { still &= abs(jax[c].raw - cal_last[c]) < 70; cal_last[c] = jax[c].raw; }
    if (!still || !cal_still_at) cal_still_at = now ? now : 1;
    if (cal_force || (still && now - cal_still_at > 1000)) {         /* (A: centre now) */
#ifndef PREVIEW
      joy_write("adc_cal", "1");
#endif
      fprintf(stderr, "stick calibration: centre taken%s\n", cal_force ? " (A)" : "");
      cal_force = 0; cal_step = 5; cal_dir_at = 0; cal_got[0] = cal_got[1] = 0; play(S_SELECT);
    }
    return;
  }
  if (cal_step == 5 || cal_step == 6) {
    /* each stick on its own: held clearly one way for 0.4 s and it's done ("Got it"),
     * even if it's let go afterwards; the step ends when both are */
    static int vwire[2], vpos[2];
    static Uint32 since[2], logged;
    for (int st = 0; st < 2; st++) {
      if (cal_got[st]) continue;
      int w;
      if (!cal_clear(st, cal_step == 5 ? -1 : 1, &w)) { since[st] = 0; continue; }
      if (!since[st]) { since[st] = now ? now : 1; continue; }
      if (now - since[st] < 400) continue;
      cal_got[st] = 1; since[st] = 0; play(S_MOVE);
      if (cal_step == 5) { cal_h[st] = w; cal_hneg[st] = jax[w].raw < 0; }
      else { vwire[st] = w; vpos[st] = jax[w].raw > 0; }
      fprintf(stderr, "stick calibration: %s %s stick: wire %d raw %d (all %d %d %d %d)\n",
              cal_step == 5 ? "right" : "up", st ? "right" : "left", w, jax[w].raw,
              jax[0].raw, jax[1].raw, jax[2].raw, jax[3].raw);
    }
    if (now - logged > 1500) {                       /* what the wires read meanwhile (logs) */
      logged = now;
      fprintf(stderr, "stick calibration: %s, waiting: raw %d %d %d %d\n", cal_step == 5 ? "right" : "up",
              jax[0].raw, jax[1].raw, jax[2].raw, jax[3].raw);
    }
    if (cal_got[0] && cal_got[1]) {
      if (cal_step == 6) { cal_axes_apply(vwire, vpos); cal_step = 2; }
      else cal_step = 6;
      cal_got[0] = cal_got[1] = 0; since[0] = since[1] = 0; play(S_SELECT);
    }
    return;
  }
  for (int c = 0; c < 4; c++) {
    if (jax[c].raw > cal_pos[c]) cal_pos[c] = jax[c].raw;
    if (-jax[c].raw > cal_neg[c]) cal_neg[c] = -jax[c].raw;
  }
  for (int s = 0; s < 2; s++) {
    float x = joy_disp(s ? ABS_RX : ABS_X), y = joy_disp(s ? ABS_RY : ABS_Y), r = sqrtf(x * x + y * y);
    if (r < 0.15f) continue;
    int k = (int)floorf((atan2f(y, x) + (float)M_PI) / (2 * (float)M_PI) * CAL_SEC) % CAL_SEC;
    if (r > cal_sec[s][k]) cal_sec[s][k] = r;
  }
  if (cal_covered(0) == CAL_SEC && cal_covered(1) == CAL_SEC) cal_finish();
}
static void stick_view(int cx, int cy, int R, int ax, int ay, const char *label) {
  float x = 0, y = 0;
  if (stk_js) { SDL_JoystickUpdate(); x = SDL_JoystickGetAxis(stk_js, ax) / 32767.0f; y = SDL_JoystickGetAxis(stk_js, ay) / 32767.0f; }
  float m = sqrtf(x * x + y * y);
  if (m > 1) { x /= m; y /= m; }
  disc(cx, cy, R, C_CARD, T_LIGHT ? 255 : 220);
  int dz = (int)lroundf(R * SDZ_PCT[set_sdz] / 100.0f);
  if (dz > 0) disc(cx, cy, dz, mix(C_CARD, C_MUTED, 0.35f), 255);
  fill(cx - R + 10, cy, 2 * R - 20, 1, C_MUTED, 60); fill(cx, cy - R + 10, 1, 2 * R - 20, C_MUTED, 60);
  disc(cx + (int)lroundf(x * (R - 10)), cy + (int)lroundf(y * (R - 10)), 9, C_RING, 255);
  text(fSmall, label, cx, cy + R + 8, C_MUTED, 1);
}
/* the calibration's stick picture: the 24 directions light up as they are reached */
static void cal_view(int cx, int cy, int R, int s, const char *label) {
  disc(cx, cy, R, C_CARD, T_LIGHT ? 255 : 220);
  float m = 0;
  for (int k = 0; k < CAL_SEC; k++) m = SDL_max(m, cal_sec[s][k]);
  for (int k = 0; k < CAL_SEC; k++) {
    float a = ((k + 0.5f) / CAL_SEC) * 2 * (float)M_PI - (float)M_PI;
    int on = m >= 0.25f && cal_sec[s][k] >= 0.78f * m;
    float rr = R - 11;
    disc(cx + (int)lroundf(rr * cosf(a)), cy + (int)lroundf(rr * sinf(a)), on ? 5 : 3,
         on ? C_RING : mix(C_CARD, C_MUTED, 0.55f), 255);
  }
  fill(cx - R + 22, cy, 2 * R - 44, 1, C_MUTED, 50); fill(cx, cy - R + 22, 1, 2 * R - 44, C_MUTED, 50);
  float x = joy_disp(s ? ABS_RX : ABS_X), y = joy_disp(s ? ABS_RY : ABS_Y), r = sqrtf(x * x + y * y);
  float lim = R - 24, sc = m > 0.3f ? lim / m : lim / 0.7f;      /* the edge reached so far = the ring */
  if (r * sc > lim) { x *= lim / (r * sc); y *= lim / (r * sc); }
  disc(cx + (int)lroundf(x * sc), cy + (int)lroundf(y * sc), 9, cal_step == 1 ? C_MUTED : C_RING, 255);
  text(fSmall, label, cx, cy + R + 8, C_MUTED, 1);
}
static void draw_stickcal(void) {
  topbar("Calibrate the sticks");
  static const char *const STEP[7] = {"", "Let go of both sticks", "Roll both sticks around their edges", "", "",
                                      "Push both sticks to the right", "Now push both sticks up"};
  static const char *const HELP[7] = {"", "Hands off for a moment while Mochi finds the centre.",
                                      "Slowly, all the way round, until every mark lights up.", "", "",
                                      "All the way, and hold: Mochi learns how this console's sticks are wired.",
                                      "All the way, and hold."};
  if (cal_step == 3) {
    const char *t = cal_result == 1 ? "All set" : cal_result == 2 ? "Mostly done" : "Couldn't calibrate";
    char fixed[96];
    snprintf(fixed, sizeof fixed, "Fixed %d stick direction%s. The dot should now follow the stick.",
             cal_flips, cal_flips == 1 ? "" : "s");
    const char *h = cal_result == 1 && cal_flips > 0 ? fixed
                  : cal_result == 1 ? "Push each stick all the way: the dot should touch the edge."
                  : cal_result == 2 ? "One direction barely moved, so it kept its old setting."
                  : cal_result == -2 ? "This system's joypad driver can't be calibrated (old kernel)."
                  : "The new values couldn't be written.";
    text(fTitle, t, LW / 2, 58, C_TEXT, 1);
    text_fit(fBodyR, h, LW / 2, 92, C_MUTED, LW - 64, 1);
    stick_view(190, 250, 92, 0, 1, "Left stick");
    stick_view(450, 250, 92, 2, 3, "Right stick");
    static const char *const kv[] = {"A", "Done"};
    hints(NULL, kv, 1);
    return;
  }
  text(fTitle, STEP[cal_step], LW / 2, 58, C_TEXT, 1);
  text_fit(fBodyR, HELP[cal_step], LW / 2, 92, C_MUTED, LW - 64, 1);
  if (cal_step == 5 || cal_step == 6) {                  /* which way to push, and "got it" */
    for (int st = 0; st < 2; st++) {
      int cx = st ? 450 : 190, cy = 250, R = 92;
      disc(cx, cy, R, C_CARD, T_LIGHT ? 255 : 220);
      Uint32 c = cal_got[st] ? C_RING : C_TEXT;
      if (cal_step == 5) {
        line(cx - 40, cy, cx + 40, cy, 6, c, 255);
        line(cx + 40, cy, cx + 18, cy - 20, 6, c, 255); line(cx + 40, cy, cx + 18, cy + 20, 6, c, 255);
      } else {
        line(cx, cy + 40, cx, cy - 40, 6, c, 255);
        line(cx, cy - 40, cx - 20, cy - 18, 6, c, 255); line(cx, cy - 40, cx + 20, cy - 18, 6, c, 255);
      }
      text(fSmall, cal_got[st] ? "Got it" : st ? "Right stick" : "Left stick", cx, cy + R + 8,
           cal_got[st] ? C_RING : C_MUTED, 1);
    }
  } else {
    cal_view(190, 250, 92, 0, "Left stick");
    cal_view(450, 250, 92, 1, "Right stick");
  }
  if (cal_step == 2) {                                   /* overall progress */
    int a = cal_covered(0), b = cal_covered(1), w = 240, x = (LW - w) / 2;
    float f = (a + b) / (2.0f * CAL_SEC);
    rrect(x, 378, w, 8, 4, mix(C_CARD, C_MUTED, 0.35f), 255);
    rrect(x, 378, SDL_max(8, (int)(w * f)), 8, 4, C_RING, 255);
  }
  static const char *const kv[] = {"A", "Finish now", "B", "Cancel"};
  static const char *const kv1[] = {"B", "Cancel"};
  static const char *const kv2[] = {"A", "Centre now", "B", "Cancel"};
  if (cal_step == 2 && cal_covered(0) >= CAL_SEC * 2 / 3 && cal_covered(1) >= CAL_SEC * 2 / 3) hints(NULL, kv, 2);
  else if (cal_step == 1) hints(NULL, kv2, 2);
  else hints(NULL, kv1, 1);
}
static void draw_sticks(void) {
  if (cal_step) { draw_stickcal(); return; }
  topbar("Sticks");
  stick_view(200, 120, 58, 0, 1, "Left stick");
  stick_view(440, 120, 58, 2, 3, "Right stick");
  int cal = sticks_calibrated();
  static const char *const T[4] = {"Dead zone", "Sensitivity", "Calibrate the sticks", "Re-centre the sticks"};
  const char *S[4] = {"How far a stick moves before games react.",
                      "How quickly a push reaches full speed in games.",
                      cal ? "Done for this console. Again if a stick feels off."
                          : "Makes both sticks reach every edge. Takes 20 seconds.",
                      "Quick fix if a stick drifts: let go, then press A."};
  a_stky = ease(a_stky, (float)stk_sel, 22);
  int y0 = 216, st = 54, h = 48;
  rrect(24 - 3, y0 + (int)lroundf(a_stky * st) - 3, LW - 48 + 6, h + 6, 15, C_RING, 255);
  for (int i = 0; i < 4; i++) {
    int y = y0 + i * st, sel = i == stk_sel;
    rrect(24, y, LW - 48, h, 12, sel ? mix(C_CARD, C_TEXT, T_LIGHT ? 0.02f : 0.06f) : C_CARD, 255);
    text(fBody, T[i], 44, y + 5, C_TEXT, 0);
    text_fit(fSmall, S[i], 44, y + 27, C_MUTED, LW - 260, 0);
    const char *v = i == 0 ? SDZ_NAMES[set_sdz] : i == 1 ? SSENS_NAMES[set_ssens] : i == 2 && cal ? "Calibrated" : NULL;
    if (v) {
      int w = text(fBody, v, LW - 66, y + 13, sel ? C_TEXT : C_MUTED, 2);
      if (sel && i < 2) { text(fBody, "\xE2\x80\xB9", LW - 66 - w - 16, y + 12, C_RING, 1); text(fBody, "\xE2\x80\xBA", LW - 50, y + 12, C_RING, 1); }
    }
  }
  static const char *const kv[] = {"\xE2\x97\x80\xE2\x96\xB6", "Change", "B", "Back"};
  static const char *const kv2[] = {"A", "Start", "B", "Back"};
  if (stk_sel >= 2) hints(NULL, kv2, 2); else hints(NULL, kv, 2);
}
/* Reset: clear recently played / play time, or every setting */
static int rs_sel, rs_confirm, rs_csel;
static float a_rsy, a_rsmodal;
static void draw_reset(void) {
  topbar("Reset");
  static const char *const T[3] = {"Clear recently played", "Clear play time", "Reset all settings"};
  static const char *const S[3] = {"Home forgets which games you played last.",
                                   "Every game's play time and today's kids-mode time.",
                                   "Back to how Mochi started. Games, saves and Wi-Fi stay."};
  a_rsy = ease(a_rsy, (float)rs_sel, 22);
  rrect(24 - 3, 58 + (int)lroundf(a_rsy * 72) - 3, LW - 48 + 6, 64 + 6, 17, C_RING, 255);
  for (int i = 0; i < 3; i++) {
    int y = 58 + i * 72, sel = i == rs_sel;
    rrect(24, y, LW - 48, 64, 14, sel ? mix(C_CARD, C_TEXT, T_LIGHT ? 0.02f : 0.06f) : C_CARD, 255);
    text(fBody, T[i], 44, y + 10, i == 2 ? 0xE5484D : C_TEXT, 0);
    text_fit(fSmall, S[i], 44, y + 36, C_MUTED, LW - 88, 0);
  }
  static const char *const kv[] = {"A", "Choose", "B", "Back"};
  hints(NULL, kv, 2);
  a_rsmodal = ease(a_rsmodal, rs_confirm ? 1.0f : 0.0f, 18);
  if (a_rsmodal > 0.01f) {
    fill(0, 0, LW, LH, 0, (int)(150 * a_rsmodal));
    int w = 360, h = 196, x = (LW - w) / 2, y = (LH - h) / 2;
    g_alpha = (int)(255 * a_rsmodal);
    rrect(x, y, w, h, 22, C_CARD, 255);
    text_fit(fTitle, rs_sel == 2 ? "Reset all settings?" : rs_sel ? "Clear play time?" : "Clear recently played?",
             LW / 2, y + 22, C_TEXT, w - 40, 1);
    text(fSmall, "This can't be undone.", LW / 2, y + 54, C_MUTED, 1);
    static const char *const ci[2] = {"Keep it", "Yes, clear"};
    int iy = y + 88;
    rrect(x + 20, iy + rs_csel * 50, w - 40, 42, 21, rs_csel ? 0xE5484D : C_RING, 255);
    for (int i = 0; i < 2; i++)
      text(fBody, i && rs_sel == 2 ? "Yes, reset" : ci[i], LW / 2, iy + i * 50 + 11,
           i == rs_csel ? (i ? 0xFFFFFF : C_ONRING) : i ? 0xE5484D : C_TEXT, 1);
    g_alpha = 255;
  }
}
static void reset_do(int what) {
#ifndef PREVIEW
  if (what == 0) unlink(DATA "/recents.txt");
  if (what == 1) { unlink(DATA "/playtime.log"); unlink("/tmp/xumm-today"); }
  if (what == 2) { unlink(DATA "/settings.txt"); unlink(DATA "/hidden-systems.txt"); }
#endif
  if (what == 2) {                                    /* start again with the welcome screens */
    FILE *f = fopen("/tmp/xumm-toast", "w"); if (f) { fputs("Settings are back to the start\n", f); fclose(f); }
    f = fopen("/tmp/xumm-action", "w"); if (f) { fputs("restart", f); fclose(f); }
    quit_reason = 2;
    return;
  }
  playtime_load(); build_order(); hsel = 0; asel = 0;
  toast(what ? "Play time cleared" : "Recently played cleared");
}
static Uint32 resume_at;           /* Settings > Start in last game */

static void handle_key(int code) {
  int up = code == BTN_DPAD_UP, down = code == BTN_DPAD_DOWN, left = code == BTN_DPAD_LEFT,
      right = code == BTN_DPAD_RIGHT, a = code == BTN_EAST, b = code == BTN_SOUTH,
      x = code == BTN_NORTH, y = code == BTN_WEST;
  if (set_abswap) { int t = a; a = b; b = t; }         /* Settings > Confirm button */
  int kids = set_kids && !unlocked;
  if (kids) x = y = 0;                       /* no cheats / favourite editing for kids */
  if (screen == WELCOME) {
    if (wpage == 1 && (left || right)) theme_pick(set_theme + (right ? 1 : NTHEMES - 1));
    if (wpage == 1 && (up || down)) theme_pick(set_theme + (down ? 6 : NTHEMES - 6));   /* rows of 6 */
    if (a && wpage < 2) wpage++;
    else if (a) { settings_save(); first_run = 0; screen = HOME; play(S_LAUNCH); sfx_done = 1; }
    if (b && wpage > 0) wpage--;
    return;
  }
  if (screen == HOME && timesup()) return;   /* only the unlock combo / power work now */
  if (screen == HOME) {
    if (hrow == 0) {
      int old = hsel;
      if (left && hsel > 0) hsel--;
      if (right && hsel + 1 < norder) hsel++;
      if (hsel != old) a_title = 0;
      if (down) hrow = 1;
      if (a && norder) launch(order[hsel]);
      if (x && norder) open_game_menu(order[hsel], HOME);
      if (y && norder) {
        int g = order[hsel];
        fav[g] = !fav[g]; nfav += fav[g] ? 1 : -1; favs_save();
        play(fav[g] ? S_TOGGLE_ON : S_TOGGLE_OFF); sfx_done = 1;
      }
    } else {
      int ids[5], n = home_btns(ids);
      if (left && bsel > 0) bsel--;
      if (right && bsel + 1 < n) bsel++;
      if (up && norder) hrow = 0;
      if (a && bsel < n) {
        int which = ids[bsel];
        screen = which == 0 ? ALL : which == 1 ? ALBUM : which == 2 ? MUSIC : which == 3 ? SETTINGS : POWER;
        if (screen == MUSIC) { music_scan(); mu_sel = mu_cur >= 0 ? mu_cur : 0; a_muy = (float)mu_sel; a_muscroll = 0; }
        psel = 2; ssel = 0; set_page = 0; a_py = 2; a_sy = 0; a_modal = 0;
        if (screen == ALBUM) {
          al_sel = 0; al_view = 0; al_confirm = 0; a_alrow = 0; a_alc = 0; a_aly = 0; a_almodal = 0;
          album_load();
        }
      }
    }
  } else if (screen == MUSIC) {
    if (up && mu_sel > 0) mu_sel--;
    if (down && mu_sel + 1 < ntrk) mu_sel++;
    if (ntrk && (code == BTN_TL || code == BTN_TR)) { mu_auto = 0; music_step(code == BTN_TR ? 1 : -1); }
    if (ntrk && a) {
      mu_auto = 0;
      if (mu_sel == mu_cur && (mu_playing || mu_pos > 0)) music_pause(mu_playing);
      else if (!music_play(mu_sel, 0)) { toast("Mochi can't play that file"); play(S_BUMP); sfx_done = 1; }
    }
    if (ntrk && code == BTN_START && mu_cur >= 0) music_pause(mu_playing);
    if (y) mu_shuffle = !mu_shuffle;                     /* (X/Y are off in kids mode) */
    if (x) mu_repeat = (mu_repeat + 1) % 3;
    if (x || y) music_save();
    if (b) screen = HOME;
  } else if (screen == HIDE) {
    hide_list();
    if (up && hd_sel > 0) hd_sel--;
    if (down && hd_sel + 1 < hd_n) hd_sel++;
    if (hd_n && (a || left || right)) {
      int k = hd_sys[hd_sel]; sys_hidden[k] = !sys_hidden[k]; hidden_save();
      play(sys_hidden[k] ? S_TOGGLE_OFF : S_TOGGLE_ON); sfx_done = 1;
    }
    if (b) { build_order(); hsel = 0; asel = 0; afilter = 0; screen = SETTINGS; }
  } else if (screen == STICKS && cal_step) {             /* calibration running */
    if (cal_step == 3) { if (a || b) cal_step = 0; }
    else if (b) { cal_cancel(); play(S_BACK); sfx_done = 1; }
    else if (a && cal_step == 1) { cal_force = 1; sfx_done = 1; }
    else if (a && cal_step == 2 && cal_covered(0) >= CAL_SEC * 2 / 3 && cal_covered(1) >= CAL_SEC * 2 / 3) { cal_finish(); sfx_done = 1; }
  } else if (screen == STICKS) {
    if (up && stk_sel > 0) stk_sel--;
    if (down && stk_sel < 3) stk_sel++;
    int d = right ? 1 : left ? -1 : 0;
    if (d && stk_sel == 0) set_sdz = SDL_clamp(set_sdz + d, 0, 3);
    if (d && stk_sel == 1) set_ssens = SDL_clamp(set_ssens + d, 0, 2);
    if (a && stk_sel == 2) { cal_start(); play(S_SELECT); sfx_done = 1; }
    if (a && stk_sel == 3) { sticks_recenter(); play(S_TOGGLE_ON); sfx_done = 1; }
    if (b) { settings_save(); write_retroarch_cfg(); stk_close(); screen = SETTINGS; }
  } else if (screen == HELP) {
    if (up && hp_top > 0) hp_top--;
    if (down && hp_top < NHELP - 8) hp_top++;
    if (b) screen = SETTINGS;
  } else if (screen == RESETP) {
    if (rs_confirm) {
      if (up && rs_csel > 0) rs_csel--;
      if (down && rs_csel < 1) rs_csel++;
      if (b || (a && !rs_csel)) { rs_confirm = 0; play(S_BACK); sfx_done = 1; }
      else if (a) { rs_confirm = 0; play(S_TOGGLE_OFF); sfx_done = 1; reset_do(rs_sel); }
    } else {
      if (up && rs_sel > 0) rs_sel--;
      if (down && rs_sel < 2) rs_sel++;
      if (a) { rs_confirm = 1; rs_csel = 0; play(S_SELECT); sfx_done = 1; }
      if (b) screen = SETTINGS;
    }
  } else if (screen == ALBUM) {
    if (al_confirm) {
      if (up && al_csel > 0) al_csel--;
      if (down && al_csel < 1) al_csel++;
      if (b || (a && al_csel == 0)) { al_confirm = 0; play(S_BACK); sfx_done = 1; }
      else if (a) { al_confirm = 0; album_delete(); play(S_TOGGLE_OFF); sfx_done = 1; }
    } else if (al_view) {
      if (left && al_sel > 0) al_sel--;
      if (right && al_sel + 1 < al_n) al_sel++;
      if (x && al_n) { al_confirm = 1; al_csel = 0; play(S_SELECT); sfx_done = 1; }   /* (X is off for kids) */
      if (b) { al_view = 0; play(S_BACK); sfx_done = 1; }
    } else {
      if (left && al_sel > 0) al_sel--;
      if (right && al_sel + 1 < al_n) al_sel++;
      if (up && al_sel >= AL_COLS) al_sel -= AL_COLS;
      if (down && al_sel + AL_COLS < al_n) al_sel += AL_COLS;
      else if (down && al_sel / AL_COLS < (al_n - 1) / AL_COLS) al_sel = al_n - 1;
      if (a && al_n) { al_view = 1; play(S_SELECT); sfx_done = 1; }
      if (b) { for (int i = 0; i < NSHOT; i++) al_free(i); screen = HOME; }
    }
  } else if (screen == ALL) {
    static int list[MAXG];
    int n = filtered(list);
    if (left && asel > 0) asel--;
    if (right && asel + 1 < n) asel++;
    if (up && asel >= 5) asel -= 5;
    if (down && asel + 5 < n) asel += 5;
    else if (down && asel / 5 < (n - 1) / 5) asel = n - 1;
    if (code == BTN_TL || code == BTN_TR) {
      int seq[NSYS + 2], ns = chip_seq(seq), j = 0;
      while (j < ns && seq[j] != afilter) j++;
      if (j == ns) j = 0;
      afilter = seq[(j + (code == BTN_TR ? 1 : ns - 1)) % ns]; asel = 0;
    }
    if (a && n) launch(list[asel]);
    if (x && n) open_game_menu(list[asel], ALL);
    if (y && n) {
      int g = list[asel];
      fav[g] = !fav[g]; nfav += fav[g] ? 1 : -1; favs_save();
      if (afilter == FAVK && !fav[g] && asel > 0 && asel == n - 1) asel--;
      if (!nfav && afilter == FAVK) afilter = 0;
      play(fav[g] ? S_TOGGLE_ON : S_TOGGLE_OFF); sfx_done = 1;
    }
    if (code == BTN_SELECT && n > 1) {                /* Surprise me: a random game of this list */
      int r = asel;
      while (r == asel) r = (int)((unsigned)rand() % (unsigned)n);
      asel = r; play(S_SELECT); sfx_done = 1;
    }
    if (code == BTN_START) {                          /* search: edit the current words */
      open_keyboard(); kb_purpose = KB_SEARCH; kb_show = 1; afilter = 0;
      snprintf(kb_text, sizeof kb_text, "%s", search_q);
      screen = KEYB;
    }
    if (b) { if (*search_q) { search_q[0] = 0; asel = 0; } else screen = HOME; }
  } else if (screen == POWER) {
    if (up && psel > 0) psel--;
    if (down && psel < 2) psel++;
    if (b || (a && psel == 2)) screen = HOME;
    else if (a) {
      FILE *f = fopen("/tmp/xumm-action", "w");
      if (f) { fputs(psel == 0 ? "poweroff\n" : "reboot\n", f); fclose(f); }
      play(S_BACK); sfx_done = 1;
      quit_reason = 2;
    }
  } else if (screen == SETTINGS) {
    int nrows; const int *rows = srows(&nrows);
    if (up && ssel > 0) ssel--;
    if (down && ssel < nrows - 1) ssel++;
    int d = right ? 1 : left ? -1 : 0, da = d ? d : a;
    switch (rows[ssel]) {
    case ST_MORE: if (a) { set_page = 1; ssel = 0; a_sy = 0; a_sscroll = 0; } break;
    case ST_BRIGHT: if (d) { set_bright = SDL_clamp(set_bright + d * 10, 10, 100); apply_brightness(); } break;
    case ST_VOL:
      if (d) {
        set_volume = SDL_clamp(set_volume + d * 10, 0, 100);
        if (set_kids && set_volcap && set_volume > set_volcap) set_volume = set_volcap;
        apply_volume();
      }
      break;
    case ST_SOUND:
      if (da) { set_sound = !set_sound; if (set_sound) play(S_TOGGLE_ON); sfx_done = 1; }
      break;
    case ST_THEME: if (da) theme_pick(set_theme + da + NTHEMES); break;
    case ST_WALL: if (da) wall_step(da); break;
    case ST_SCALE: if (da) { set_scale = !set_scale; write_retroarch_cfg(); } break;
    case ST_ROT: if (d) { set_grot = (set_grot + d + 4) & 3; write_retroarch_cfg(); } break;
    case ST_PERF: if (da) set_perf = (set_perf + da + 3) % 3; break;
    case ST_SLEEP: if (da) set_sleep = !set_sleep; break;
    case ST_ASLEEP:
      if (d) {
        int k = 0;
        while (k < NASLEEPS && ASLEEPS[k] != set_asleep) k++;
        set_asleep = ASLEEPS[((k < NASLEEPS ? k : 2) + d + NASLEEPS) % NASLEEPS];
      }
      break;
    case ST_KIDS:
      if (da) {
        set_kids = !set_kids; build_order(); hsel = 0; asel = 0; afilter = 0;
        play(set_kids ? S_TOGGLE_ON : S_TOGGLE_OFF); sfx_done = 1;
      }
      break;
    case ST_LIMIT:
      if (d) {
        int k = 0;
        while (k < NLIMITS && LIMITS[k] != set_limit) k++;
        set_limit = LIMITS[((k < NLIMITS ? k : 0) + d + NLIMITS) % NLIMITS];
      }
      break;
    case ST_BED:
      if (d) {
        int k = 0;
        while (k < NBEDS && BEDS[k] != set_bed) k++;
        set_bed = BEDS[((k < NBEDS ? k : 0) + d + NBEDS) % NBEDS];
      }
      break;
    case ST_VOLCAP:
      if (d) {
        int k = 0;
        while (k < NVOLCAPS && VOLCAPS[k] != set_volcap) k++;
        set_volcap = VOLCAPS[((k < NVOLCAPS ? k : 0) + d + NVOLCAPS) % NVOLCAPS];
        apply_volume();                                /* (heard straight away in kids mode) */
      }
      break;
    case ST_LOCK: if (a) { unlocked = 0; screen = HOME; hrow = 0; bsel = 0; } break;
    case ST_WIFI: if (a) { open_wifi(); screen = WIFI; } break;
    case ST_ADD: if (a) { wifi_poll_status(); screen = WEB; web_start(); } break;
    case ST_COVERS: if (a) { wifi_poll_status(); screen = COVERS; } break;
    case ST_ACHIEV: if (a) { wifi_poll_status(); ach_sel = 0; screen = ACHIEV; } break;
    case ST_ART: if (da) set_art = !set_art; break;
    case ST_TIME: if (a) { ck_sel = 0; ck_edit = 0; screen = CLOCK; } break;
    case ST_ABOUT: if (a) screen = ABOUT; break;
    case ST_PLAYTIME: if (a) { pt_load(); screen = PLAYTIME; } break;
    case ST_UPDATE:
      if (a) {
        upd_find();
        if (*upd_ver) { upd_state = 0; screen = UPDATE; }
        else toast("Copy a mochi-update file from the Mochi releases page to the card first");
      }
      break;
    case ST_MUSIC:
      if (da) { set_mmusic = !set_mmusic; play(set_mmusic ? S_TOGGLE_ON : S_TOGGLE_OFF); sfx_done = 1; music_home_auto(); }
      break;
    case ST_STATUS: if (da) set_status = (set_status + da + 4) % 4; break;
    case ST_SORT: if (da) { set_sort = (set_sort + da + 4) % 4; build_order(); asel = 0; } break;
    case ST_LOOK: if (da) { set_look = (set_look + da + 4) % 4; write_retroarch_cfg(); } break;
    case ST_REWIND: if (da) { set_rewind = !set_rewind; play(set_rewind ? S_TOGGLE_ON : S_TOGGLE_OFF); sfx_done = 1; } break;
    case ST_ABSWAP: if (da) set_abswap = !set_abswap; break;
    case ST_RESUME: if (da) { set_resume = !set_resume; play(set_resume ? S_TOGGLE_ON : S_TOGGLE_OFF); sfx_done = 1; } break;
    case ST_HIDE: if (a) { hd_sel = 0; a_hdy = 0; a_hdscroll = 0; screen = HIDE; } break;
    case ST_PIN:
      if (a) {                                        /* new PIN (4-8 digits); nothing = no PIN */
        open_keyboard(); kb_purpose = KB_PIN_SET; kb_show = 1; kr = 0; kc = 0; screen = KEYB;
      }
      break;
    case ST_HELP: if (a) { hp_top = 0; screen = HELP; } break;
    case ST_STICKS: if (a) { stk_sel = 0; stk_open(); screen = STICKS; } break;
    case ST_RESET: if (a) { rs_sel = 0; rs_confirm = 0; screen = RESETP; } break;
    }
    if (d || a) settings_save();
    if (b && set_page) { set_page = 0; ssel = srow_index(ST_MORE); a_sy = (float)ssel; }   /* back to Settings */
    else if (b) screen = HOME;
  } else if (screen == WEB) {
    if (b) {
      web_stop();
      if (web_changes > 0) {          /* new games: start Home again so it lists them */
        FILE *f = fopen("/tmp/xumm-toast", "w");
        if (f) { fprintf(f, "%d new file%s added\n", web_changes, web_changes == 1 ? "" : "s"); fclose(f); }
        f = fopen("/tmp/xumm-action", "w");
        if (f) { fputs("restart", f); fclose(f); }
        quit_reason = 2;
      } else screen = SETTINGS;
    } else if (a && (wifi_state != 3 || web_pid <= 0)) { open_wifi(); screen = WIFI; }
  } else if (screen == WIFI) {
    if (conn_phase == 1 || conn_phase == 2) return;          /* wait for the dialog */
    if (conn_phase == 3) {
      if (b || (a && conn_err == 3)) { conn_phase = 0; wifi_read_networks(); }   /* (3: saved, keeps trying) */
      else if (a && conn_err == 1) { conn_phase = 0; kb_purpose = KB_WIFI; screen = KEYB; kr = 4; kc = 4; }
      else if (a && conn_net.secure && conn_net.id < 0) { wifi_connect(&conn_net, kb_text); conn_begin(); }
      else if (a) { wifi_connect(&conn_net, NULL); conn_begin(); }
      return;
    }
    if (up && wifi_sel > 0) wifi_sel--;
    if (down && wifi_sel + 1 < nnets) wifi_sel++;
    if (y && wifi_state) { wifi_scan(); play(S_SELECT); sfx_done = 1; }
    if (b) screen = SETTINGS;
    if (!nnets || wifi_sel >= nnets) return;
    Net *n = &nets[wifi_sel];
    if (x && n->saved) {
      wifi_forget(n); wifi_poll_status(); wifi_read_networks();
      play(S_TOGGLE_OFF); sfx_done = 1;
    }
    if (a && n->current) { play(S_BUMP); sfx_done = 1; }
    else if (a) {
      conn_net = *n;
      if (n->secure && !n->saved) { open_keyboard(); kb_purpose = KB_WIFI; screen = KEYB; }
      else { wifi_connect(n, NULL); conn_begin(); }
    }
  } else if (screen == KEYB) {
    if (left) kc = (kc + kb_cols(kr) - 1) % kb_cols(kr);
    if (right) kc = (kc + 1) % kb_cols(kr);
    if (up && kr > 0) kb_move_row(kr - 1);
    if (down && kr < 4) kb_move_row(kr + 1);
    if (a) kb_press();
    if (x && kb_purpose != KB_RA_USER && kb_purpose != KB_SEARCH) kb_show = !kb_show;
    if (y && kb_layout != 2) {
      kb_layout = kb_layout ? 0 : 1; kb_oneshot = kb_layout;
      if (kr < 4 && kc >= kb_cols(kr)) kc = kb_cols(kr) - 1;
    }
    if (code == BTN_START) kb_join();
    if (b) {
      size_t L = strlen(kb_text);
      if (L) { kb_text[L - 1] = 0; a_kpress = 1; }
      else if (kb_purpose == KB_SEARCH) { search_q[0] = 0; asel = 0; screen = ALL; }   /* nothing typed: no search */
      else screen = kb_purpose == KB_WIFI ? WIFI : kb_purpose == KB_PIN_SET ? SETTINGS : kb_purpose == KB_PIN_ENTER ? HOME : ACHIEV;
    }
  } else if (screen == GAMEMENU && gm_confirm) {
    if (up && gm_csel > 0) gm_csel--;
    if (down && gm_csel < 1) gm_csel++;
    if (b || (a && gm_csel == 0)) { gm_confirm = 0; a_gmy = GM_DELETE; play(S_BACK); sfx_done = 1; }
    else if (a) {
      char msg[160];
      if (del_run()) {                                /* start Home again: it re-reads the games */
        snprintf(msg, sizeof msg, "Deleted %s", games[gm_game].title);
        FILE *f = fopen("/tmp/xumm-toast", "w");
        if (f) { fprintf(f, "%s\n", msg); fclose(f); }
        f = fopen("/tmp/xumm-action", "w");
        if (f) { fputs("restart", f); fclose(f); }
        play(S_TOGGLE_OFF); sfx_done = 1;
        quit_reason = 2;
      } else {
        gm_confirm = 0; a_gmy = GM_DELETE;
        toast("Couldn't delete it. Is the card's lock switch on?");
        play(S_BUMP); sfx_done = 1;
      }
    }
  } else if (screen == GAMEMENU && gm_tweak) {
    if (b) {                                          /* saved on the way out */
      if (tw_dirty) toast(tweak_save(gm_game) ? "Saved. It's used the next time the game starts" : "Couldn't write to the card");
      gm_tweak = 0; tw_dirty = 0; play(S_BACK); sfx_done = 1;
    } else if (tw_n) {
      if (up && tw_sel > 0) tw_sel--;
      if (down && tw_sel < tw_n) tw_sel++;
      if ((left || right) && tw_sel < tw_n) {
        int nv = tw_nv(tw_row[tw_sel]), c = tw_idx[tw_sel];
        tw_idx[tw_sel] = c < 0 ? 0 : (c + (right ? 1 : nv - 1)) % nv;
        tw_dirty = 1;
      }
      if (a && tw_sel == tw_n) {
        for (int r = 0; r < tw_n; r++) tw_idx[r] = 0;
        tw_dirty = 1; play(S_TOGGLE_OFF); sfx_done = 1;
      }
    }
  } else if (screen == GAMEMENU) {
    if (up && gm_sel > 0) gm_sel--;
    if (down && gm_sel < NGM - 1) gm_sel++;
    if (b) screen = gm_from;
    else if (a && gm_sel == GM_DELETE) { del_collect(gm_game); gm_confirm = 1; gm_csel = 0; a_gmy = 0; play(S_SELECT); sfx_done = 1; }
    else if (a && gm_sel == GM_CHEATS) open_cheats(gm_game, gm_from);
    else if (a && gm_sel == GM_TWEAKS) { tweak_open(gm_game); gm_tweak = 1; play(S_SELECT); sfx_done = 1; }
    else if (a && gm_sel == GM_SAVES) { sv_sel = 0; a_svy = 0; saves_load(gm_game); screen = SAVES; }
    else if (a && gm_sel == GM_FRESH) {        /* resume point -> backups, then start the game */
      push_current(gm_game, 0); sync();
      art_tried[gm_game] = 0; if (art_tex[gm_game]) { SDL_DestroyTexture(art_tex[gm_game]); art_tex[gm_game] = NULL; }
      screen = gm_from;
      launch(gm_game);
    }
  } else if (screen == SAVES) {
    if (up && sv_sel > 0) sv_sel--;
    if (down && sv_sel + 1 < sv_n) sv_sel++;
    if (b) { saves_unload(); screen = GAMEMENU; a_gm = 1; }
    else if (a && sv_n && sv_set[sv_sel] != 0) {
      restore_set(gm_game, sv_set[sv_sel]);
      saves_load(gm_game); sv_sel = 0;
      toast("Done. Your previous save is kept as an earlier save");
      play(S_TOGGLE_ON); sfx_done = 1;
    } else if (a) { play(S_BUMP); sfx_done = 1; }
  } else if (screen == PLAYTIME) {
    if (b) screen = SETTINGS;
  } else if (screen == UPDATE) {                     /* while it runs, nothing interrupts it */
    if (upd_state == 0) {
      if (a) { upd_start(); play(S_SELECT); sfx_done = 1; }
      else if (b) screen = SETTINGS;
    } else if (upd_state == 3 && b) { upd_state = 0; screen = SETTINGS; }
  } else if (screen == ABOUT) {
    if (b) screen = SETTINGS;
  } else if (screen == CLOCK) {
    if (ck_edit) {                                    /* Left/Right: field, Up/Down: value */
      if (left && ck_f > 0) ck_f--;
      if (right && ck_f < 4) ck_f++;
      if (up || down) ck_step(up ? 1 : -1);
      if (a) {
        int okset = ck_apply(); ck_edit = 0;
        play(okset ? S_TOGGLE_ON : S_BUMP); sfx_done = 1;
      } else if (b) { ck_edit = 0; play(S_BACK); sfx_done = 1; }
    } else {
      if (up && ck_sel > 0) ck_sel--;
      if (down && ck_sel < 2) ck_sel++;
      int d = right ? 1 : left ? -1 : 0;
      if (ck_sel == 0 && d) {
        int i = tz_index(set_tz);
        set_tz = TZONES[(i + d + NTZ) % NTZ].id; apply_tz(); settings_save(); playtime_load();
      }
      if (ck_sel == 1 && (d || a)) { set_h12 = !set_h12; settings_save(); }
      if (ck_sel == 2 && a) { ck_begin(); play(S_SELECT); sfx_done = 1; }
      if (b) screen = SETTINGS;
    }
  } else if (screen == ACHIEV) {
    if (SDL_AtomicGet(&ra_busy)) return;
    const char *lab[3]; int n = ach_rows(lab);
    if (up && ach_sel > 0) ach_sel--;
    if (down && ach_sel + 1 < n) ach_sel++;
    if (b) screen = SETTINGS;
    else if (a || ((left || right) && !strcmp(lab[ach_sel], "Hardcore mode"))) {
      const char *l = lab[ach_sel];
      if (!strcmp(l, "Sign in")) { open_keyboard(); kb_purpose = KB_RA_USER; kb_show = 1; screen = KEYB; }
      else if (!strcmp(l, "Wi-Fi settings")) { open_wifi(); screen = WIFI; }
      else if (!strcmp(l, "Hardcore mode")) {
        ra_hardcore = !ra_hardcore; ra_save(); write_retroarch_cfg();
        play(ra_hardcore ? S_TOGGLE_ON : S_TOGGLE_OFF); sfx_done = 1;
      } else if (!strcmp(l, "Sign out")) {
        ra_token[0] = 0; ra_user[0] = 0; ra_score = 0; ra_hardcore = 0; ra_save(); write_retroarch_cfg();
        ach_sel = 0; toast("Signed out of RetroAchievements");
      }
    }
  } else if (screen == COVERS) {
    if (b) screen = SETTINGS;
    else if (SDL_AtomicGet(&cov_busy)) return;
    else if (a && wifi_state != 3) { open_wifi(); screen = WIFI; }
    else if (a || y) { covers_start(y); play(S_SELECT); sfx_done = 1; }
  } else if (screen == CHEATS) {
    if (up && csel > 0) csel--;
    if (down && csel + 1 < ncheats) csel++;
    if (a && ncheats && cheats[csel].req) { play(S_BUMP); sfx_done = 1; }
    else if (a && ncheats) {
      cheats[csel].on = !cheats[csel].on; cdirty = 1;
      cheat_sync_required();
      play(cheats[csel].on ? S_TOGGLE_ON : S_TOGGLE_OFF); sfx_done = 1;
    }
    if ((code == BTN_TL || code == BTN_TR) && ncand > 1) {   /* another list for this game */
      ccand = ccand < 0 ? 0 : (ccand + (code == BTN_TR ? 1 : ncand - 1)) % ncand;
      cheat_load(cand[ccand]); cdirty = 1; a_cy = 0; a_cscroll = 0;
    }
    if (code == BTN_START) { cheat_save(); launch(cgame); }
    if (b) { cheat_save(); screen = cprev; }
  }
}

/* Every press gets the sound matching what it did: deeper screen = select, back out =
 * back, selection/value changed = soft tick, d-pad against an edge = low bump. */
static void on_key(int code, int repeat) {
  if (launch_at || quit_reason) return;
  if (resume_at) { resume_at = 0; toast("Staying on Home"); return; }
  static const int depth[] = {[HOME] = 0, [ALL] = 1, [POWER] = 1, [SETTINGS] = 1, [CHEATS] = 2, [WELCOME] = 0,
                              [WIFI] = 2, [KEYB] = 3, [COVERS] = 2, [GAMEMENU] = 1, [SAVES] = 2, [ACHIEV] = 2, [WEB] = 2, [CLOCK] = 2, [ABOUT] = 2, [ALBUM] = 1,
                              [HIDE] = 2, [HELP] = 2, [RESETP] = 2, [MUSIC] = 1};
  int before[] = {screen, hsel, hrow, bsel, asel, afilter, psel, ssel, csel, ccand,
                  set_bright, set_volume, set_theme, set_grot, set_sound, unlocked,
                  set_scale, set_perf, set_sleep, set_asleep, set_kids, set_limit, wpage,
                  set_art, wifi_sel, kr, kc, kb_layout, kb_show, (int)strlen(kb_text), conn_phase,
                  gm_sel, gm_csel, gm_confirm, set_page, hd_sel, hp_top, rs_sel, rs_confirm, set_mmusic, set_status,
                  set_sort, set_look, set_rewind, set_abswap, set_resume, mu_sel, al_sel, al_view, al_confirm, al_csel, sv_sel, ach_sel, ra_hardcore, ck_sel, ck_edit, ck_f, ck_v[0], ck_v[1], ck_v[2],
                  ck_v[3], ck_v[4], set_tz, set_h12};
  sfx_done = 0;
  handle_key(code);
  int after[] = {screen, hsel, hrow, bsel, asel, afilter, psel, ssel, csel, ccand,
                 set_bright, set_volume, set_theme, set_grot, set_sound, unlocked,
                 set_scale, set_perf, set_sleep, set_asleep, set_kids, set_limit, wpage,
                 set_art, wifi_sel, kr, kc, kb_layout, kb_show, (int)strlen(kb_text), conn_phase,
                 gm_sel, gm_csel, gm_confirm, set_page, hd_sel, hp_top, rs_sel, rs_confirm, set_mmusic, set_status,
                  set_sort, set_look, set_rewind, set_abswap, set_resume, mu_sel, al_sel, al_view, al_confirm, al_csel, sv_sel, ach_sel, ra_hardcore, ck_sel, ck_edit, ck_f, ck_v[0], ck_v[1], ck_v[2],
                 ck_v[3], ck_v[4], set_tz, set_h12};
  /* POWER and the game menu are pop-ups with their own animation: no slide when they open
   * or close over Home, but Game menu -> Saves / Cheats is a real screen change */
  int popup = screen == POWER || before[0] == POWER ||
              (screen == GAMEMENU && before[0] == HOME) || (screen == HOME && before[0] == GAMEMENU);
  if (screen != before[0] && !popup)
    start_transition(depth[screen] >= depth[before[0]] ? 1 : -1);
  if (sfx_done) return;
  if (screen != before[0]) play(depth[screen] > depth[before[0]] ? S_SELECT : S_BACK);
  else if (memcmp(before, after, sizeof before)) play(S_MOVE);
  else if (!repeat && code >= BTN_DPAD_UP && code <= BTN_DPAD_RIGHT) play(S_BUMP);
}

/* --gwatch: runs beside RetroArch. G (BTN_TRIGGER_HAPPY1) tap = in-game menu,
 * hold >= 1 s = save state + quit to Home. Uses RetroArch's UDP command interface
 * (network_cmd_enable, 127.0.0.1:55355) so it never depends on joypad mapping. */
#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
static int ra_cmd(int s, const char *cmd) {
  struct sockaddr_in a = {0};
  a.sin_family = AF_INET; a.sin_port = htons(55355); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  int r = (int)sendto(s, cmd, strlen(cmd), 0, (struct sockaddr *)&a, sizeof a);
  if (r < 0) fprintf(stderr, "send \"%s\" failed: %s\n", cmd, strerror(errno));
  else fprintf(stderr, "sent %s\n", cmd);
  return r;
}
static Uint32 mono_ms(void) {
  struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
  return (Uint32)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}
/* ---------------------------------------------------------------- Mochi in-game menu
 * gwatch draws the menu with the same primitives and theme as Home, on a software
 * renderer, into /tmp/mochi-overlay. RetroArch (patch 0001-mochi-...) blends that over
 * the game after turning the picture for the portrait panel, so the menu is upright and
 * looks exactly like the rest of the OS. Layout: header "MOVL", seq, w, h, visible,
 * front; then two premultiplied RGBA buffers (top row first). We write the back buffer,
 * flip "front", then bump "seq". */
typedef struct { char magic[4]; uint32_t seq, w, h, visible, front, pad[2]; } MochiOvl;
static MochiOvl *ovl;
static SDL_Surface *ovl_s;
static TTF_Font *font(const char *inter, const char *fallback, int size);
static int load_fonts(void);
/* menu rows; the list for a game is built in ig_rows() (Disc only for .m3u games) */
enum { IG_RESUME, IG_SAVE, IG_LOAD, IG_FF, IG_DISC, IG_CHEATS, IG_BRIGHT, IG_RESTART, IG_HOME, IG_KINDS };
#define NSLOT 4                         /* slot 1 = the quick save (<name>.state), 2..4 = .state1..3 */
#define IG_W 568
#define IG_H 420
static char ig_title[128] = "Game", ig_sys[64] = "", ig_state[700], ig_path[512];
static int ig_si = -1;
static int ig_row[IG_KINDS], ig_nrow, ig_discs, ig_nostate;
/* Cheats row: RetroArch games with a cheat list (not kids mode); ig_cv = the cheat sheet is open */
static int ig_cheat_ok, ig_cv, ig_cv_on0;
static float a_icy, a_icscroll;
static int ig_isnds, ds_layout, ds_had, ds_changed;   /* Nintendo DS screen layout (see ig_game_info) */
static char ds_path[720];
static double sp_last;                               /* game speed in % (-1 = not measured yet; below) */
static SDL_Texture *ig_thumb; static time_t ig_thumb_t; static int ig_thumb_slot = -1;
static time_t ig_slot_t[NSLOT];
static int ig_open, ig_sel, ig_confirm = -1, ig_paused_by_us, ig_slot, ig_ff, ig_ovl_ok;
static float a_ig, v_ig, a_igy, a_igff;
static Uint32 ig_msg_at, ig_refresh_until; static char ig_msg[64];
static int ig_msg_ok;
/* commands sent a little later (after unpausing; between the disc-swap steps) */
static struct { Uint32 at; char cmd[40]; } ig_q[8]; static int ig_nq;
/* the slot save/load reply we are waiting for */
static int ig_wait_kind = -1, ig_wait_slot; static Uint32 ig_wait_until; static time_t ig_wait_t0;
/* HUD: small notices over the game (volume, battery, play time, fast forward) */
enum { HUD_INFO, HUD_OK, HUD_VOL, HUD_BATT, HUD_TIME, HUD_FF };
static char hud_msg[96]; static int hud_kind, hud_val; static Uint32 hud_until;
static float a_hud, v_hud;

#include <sys/mman.h>
static int ovl_map(void) {
  size_t sz = sizeof(MochiOvl) + 2 * (size_t)LW * LH * 4;
  int fd = open("/tmp/mochi-overlay.new", O_RDWR | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) return -1;
  if (ftruncate(fd, (off_t)sz)) { close(fd); return -1; }
  void *m = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  close(fd);
  if (m == MAP_FAILED) return -1;
  ovl = m;
  ovl->w = LW; ovl->h = LH; ovl->visible = 0; ovl->front = 0; ovl->seq = 1;
  memcpy(ovl->magic, "MOVL", 4);                 /* complete before RetroArch can see it */
  return rename("/tmp/mochi-overlay.new", "/tmp/mochi-overlay");
}
static int ig_render_init(void) {
  ovl_s = SDL_CreateRGBSurfaceWithFormat(0, LW, LH, 32, SDL_PIXELFORMAT_ABGR8888);  /* bytes R,G,B,A */
  if (!ovl_s) return -1;
  R = SDL_CreateSoftwareRenderer(ovl_s);
  if (!R || TTF_Init() || load_fonts()) return -1;
  SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_BLEND);
  settings_load(); theme();
  /* no wallpaper in the in-game menu: the card stays plain so it reads well over any game */
  if (wall_tex) { SDL_DestroyTexture(wall_tex); wall_tex = NULL; }
  return 0;
}
static void ovl_publish(int visible) {
  if (!ovl) return;
  uint32_t back = ovl->front ^ 1;
  if (visible) memcpy((uint8_t *)(ovl + 1) + (size_t)back * LW * LH * 4, ovl_s->pixels, (size_t)LW * LH * 4);
  __sync_synchronize();
  ovl->front = back; ovl->visible = (uint32_t)visible;
  __sync_synchronize();
  ovl->seq++;
}
static void ig_rows(void) {
  ig_nrow = 0;
  ig_row[ig_nrow++] = IG_RESUME;
  if (!ig_nostate) { ig_row[ig_nrow++] = IG_SAVE; ig_row[ig_nrow++] = IG_LOAD; }   /* (Game & Watch: no snapshots) */
  ig_row[ig_nrow++] = IG_FF;
  if (ig_discs) ig_row[ig_nrow++] = IG_DISC;
  if (ig_cheat_ok) ig_row[ig_nrow++] = IG_CHEATS;
  ig_row[ig_nrow++] = IG_BRIGHT; ig_row[ig_nrow++] = IG_RESTART; ig_row[ig_nrow++] = IG_HOME;
  if (ig_sel >= ig_nrow) ig_sel = 0;
}
/* game name, system and quick-save path from the launcher's hand-over file */
static void ig_game_info(void) {
  FILE *f = fopen("/tmp/xumm-launch", "r");
  char l[6][600] = {{0}};
  for (int i = 0; f && i < 6 && fgets(l[i], sizeof l[i], f); i++) l[i][strcspn(l[i], "\r\n")] = 0;
  if (f) fclose(f);
  const char *b = strrchr(l[1], '/'); b = b ? b + 1 : l[1];
  const char *dot = strrchr(b, '.');
  int bl = (int)(dot ? dot - b : (long)strlen(b));
  snprintf(ig_state, sizeof ig_state, DATA "/states/%.*s.state", bl, b);
  if (*l[5]) snprintf(ig_title, sizeof ig_title, "%s", l[5]);
  else if (*b) nice_title(b, ig_title, sizeof ig_title);
  int si = *l[4] ? atoi(l[4]) : -1;
  snprintf(ig_sys, sizeof ig_sys, "%s", si >= 0 && si < NSYS ? SYSTEMS[si].label : "");
  ig_discs = dot && !strcasecmp(dot, ".m3u");          /* a playlist of discs: offer the swap */
  ig_nostate = !sys_states(si);
  ig_si = si; snprintf(ig_path, sizeof ig_path, "%s", l[1]);
  /* cheats: RetroArch reloads the file on MOCHI_CHEATS_RELOAD; the standalone DS and PSP
   * emulators have no such command, so no row there */
  int sa_emu = si >= 0 && si < NSYS && (!strcmp(SYSTEMS[si].sys, "nds")
               || (!strcmp(SYSTEMS[si].sys, "psp") && access(DATA "/psp-retroarch", F_OK)));
  ig_cheat_ok = 0; ig_cv = 0;
  if (!set_kids && !sa_emu && si >= 0 && si < NSYS && SYSTEMS[si].db && *l[1]) {
    cheat_open_rom(l[1], si);
    ig_cheat_ok = ncheats > 0;
  }
  /* DS: which of the 3 screen layouts (top / bottom / both) the game is on; R3 cycles it,
   * Mochi starts the game on that layout next time (write_core_options) */
  ig_isnds = si >= 0 && si < NSYS && !strcmp(SYSTEMS[si].sys, "nds");
  snprintf(ds_path, sizeof ds_path, DATA "/states/%.*s.dslayout", bl, b);
  ds_layout = 0; ds_had = 0;
  FILE *lf = ig_isnds ? fopen(ds_path, "r") : NULL;
  if (lf) { ds_had = 1; if (fscanf(lf, "%d", &ds_layout) != 1 || ds_layout < 0 || ds_layout > 2) ds_layout = 0; fclose(lf); }
  ig_rows();
}
/* slot n file (RetroArch: slot 0 = <name>.state, slot n = <name>.state<n>) */
static void ig_slot_path(int n, char *p, size_t len) {
  if (n > 0) snprintf(p, len, "%s%d", ig_state, n); else snprintf(p, len, "%s", ig_state);
}
static void ig_slots_scan(void) {
  struct stat st; char p[720];
  for (int n = 0; n < NSLOT; n++) { ig_slot_path(n, p, sizeof p); ig_slot_t[n] = stat(p, &st) ? 0 : st.st_mtime; }
}
/* the selected slot's picture (RetroArch writes <state>.png next to the state) */
static void ig_thumb_refresh(void) {
  struct stat st; char p[720], q[730];
  ig_slots_scan();
  ig_slot_path(ig_slot, p, sizeof p);
  snprintf(q, sizeof q, "%s.png", p);
  if (!ig_slot_t[ig_slot] || stat(q, &st)) {
    if (ig_thumb) SDL_DestroyTexture(ig_thumb);
    ig_thumb = NULL; ig_thumb_t = 0; ig_thumb_slot = -1;
    return;
  }
  if (ig_thumb && ig_thumb_slot == ig_slot && st.st_mtime == ig_thumb_t) return;
  SDL_Surface *sf = IMG_Load(q);
  if (!sf) return;                                  /* still being written: next refresh */
  if (ig_thumb) SDL_DestroyTexture(ig_thumb);
  ig_thumb = SDL_CreateTextureFromSurface(R, sf); ig_thumb_t = st.st_mtime; ig_thumb_slot = ig_slot;
  SDL_FreeSurface(sf);
}
static void tri(float x0, float y0, float x1, float y1, float x2, float y2, Uint32 c, int a) {
  SDL_Color col = {c >> 16, (c >> 8) & 255, c & 255, (Uint8)SDL_clamp(a, 0, 255)};
  SDL_Vertex v[3] = {{{x0, y0}, col, {0, 0}}, {{x1, y1}, col, {0, 0}}, {{x2, y2}, col, {0, 0}}};
  SDL_RenderGeometry(R, NULL, v, 3, NULL, 0);
}
static void arc(float cx, float cy, float r, float t0, float t1, Uint32 c, int a) {
  int n = (int)(fabsf(t1 - t0) / 0.26f) + 1;
  for (int k = 0; k < n; k++) {
    float u0 = t0 + (t1 - t0) * k / n, u1 = t0 + (t1 - t0) * (k + 1) / n;
    line(cx + r * cosf(u0), cy + r * sinf(u0), cx + r * cosf(u1), cy + r * sinf(u1), 2.4f, c, a);
  }
}
static void check_mark(float x, float y, Uint32 c) {            /* fades with g_alpha */
  line(x - 6, y, x - 2, y + 4, 2.6f, c, 255); line(x - 2, y + 4, x + 6, y - 5, 2.6f, c, 255);
}
/* small icons for the menu rows and notices, drawn like the Home ones (round-capped lines).
 * line() applies g_alpha itself, so a = 255 there; filled shapes take the alpha directly. */
static void ig_icon(int i, int cx, int cy, Uint32 c, int a) {
  float x = (float)cx, y = (float)cy;
  switch (i) {
    case IG_RESUME: tri(x - 5, y - 7, x - 5, y + 7, x + 7, y, c, a); break;
    case IG_SAVE:                                       /* arrow down into a tray */
      line(x, y - 8, x, y + 3, 2.4f, c, 255); line(x - 4.5f, y - 1, x, y + 3.5f, 2.4f, c, 255);
      line(x + 4.5f, y - 1, x, y + 3.5f, 2.4f, c, 255);
      line(x - 8, y + 4, x - 8, y + 8, 2.4f, c, 255); line(x - 8, y + 8, x + 8, y + 8, 2.4f, c, 255);
      line(x + 8, y + 8, x + 8, y + 4, 2.4f, c, 255);
      break;
    case IG_LOAD:                                       /* arrow up out of a tray */
      line(x, y + 3, x, y - 8, 2.4f, c, 255); line(x - 4.5f, y - 3.5f, x, y - 8, 2.4f, c, 255);
      line(x + 4.5f, y - 3.5f, x, y - 8, 2.4f, c, 255);
      line(x - 8, y + 4, x - 8, y + 8, 2.4f, c, 255); line(x - 8, y + 8, x + 8, y + 8, 2.4f, c, 255);
      line(x + 8, y + 8, x + 8, y + 4, 2.4f, c, 255);
      break;
    case IG_FF:                                         /* two play triangles */
      tri(x - 9, y - 6, x - 9, y + 6, x - 1, y, c, a); tri(x, y - 6, x, y + 6, x + 8, y, c, a);
      break;
    case IG_DISC:                                       /* a disc with its hole */
      arc(x, y, 8, 0, 6.2832f, c, 255); disc(cx, cy, 2, c, a);
      break;
    case IG_CHEATS:                                     /* a four-point sparkle */
      tri(x - 2.2f, y, x, y - 9, x + 2.2f, y, c, a); tri(x - 2.2f, y, x, y + 9, x + 2.2f, y, c, a);
      tri(x, y - 2.2f, x - 9, y, x, y + 2.2f, c, a); tri(x, y - 2.2f, x + 9, y, x, y + 2.2f, c, a);
      disc(cx + 7, cy - 7, 2, c, a);
      break;
    case IG_BRIGHT:                                     /* sun */
      disc(cx, cy, 4, c, a);
      for (int k = 0; k < 8; k++) {
        float t = k * 0.7854f;
        line(x + 7 * cosf(t), y + 7 * sinf(t), x + 9.5f * cosf(t), y + 9.5f * sinf(t), 2.2f, c, 255);
      }
      break;
    case IG_RESTART:                                    /* 3/4 circle with an arrow head */
      arc(x, y, 7.5f, -0.6f, 4.08f, c, 255);
      line(x + 6.2f, y - 4.2f, x + 7.5f, y - 10, 2.4f, c, 255);
      line(x + 6.2f, y - 4.2f, x + 1, y - 4.8f, 2.4f, c, 255);
      break;
    default:                                            /* Home: a little house */
      line(x - 8, y - 1, x, y - 8, 2.4f, c, 255); line(x, y - 8, x + 8, y - 1, 2.4f, c, 255);
      line(x - 6, y - 2, x - 6, y + 8, 2.4f, c, 255); line(x + 6, y - 2, x + 6, y + 8, 2.4f, c, 255);
      line(x - 6, y + 8, x + 6, y + 8, 2.4f, c, 255);
      break;
  }
}
static void chevron(float x, float y, int right, Uint32 c) {
  float d = right ? 1 : -1;
  line(x - 2.5f * d, y - 5, x + 2.5f * d, y, 2.2f, c, 255);
  line(x + 2.5f * d, y, x - 2.5f * d, y + 5, 2.2f, c, 255);
}
/* hint glyphs in the footer; each returns where the next one starts */
static int ig_key(int x, int y, const char *k, const char *label, int a) {
  rrect(x, y, 20, 20, 10, C_TEXT, a * 230 / 255);
  text(fKey, k, x + 10, y + 3, C_BG, 1);
  text(fSmall, label, x + 26, y + 2, C_MUTED, 0);
  return x + 26 + text_w(fSmall, label) + 18;
}
static int ig_lr(int x, int y, const char *label, int a) {
  rrect(x, y, 34, 20, 10, C_TEXT, a * 230 / 255);
  chevron(x + 10, y + 10, 0, C_BG); chevron(x + 24, y + 10, 1, C_BG);
  text(fSmall, label, x + 40, y + 2, C_MUTED, 0);
  return x + 40 + text_w(fSmall, label) + 18;
}
static int ig_kind(void) { return ig_nrow ? ig_row[ig_sel] : IG_RESUME; }
/* the cheat sheet inside the menu: the game's list with switches; "must be on" codes
 * follow the others by themselves, as on Home */
static int ig_cheat_first(void) {
  int vis = 7, first = csel - 3;
  if (first > ncheats - vis) first = ncheats - vis;
  return first < 0 ? 0 : first;
}
static void ig_draw_cheats(int ox, int oy, int CA) {
  char sub[400], nm[300] = "";
  int on = cheats_on();
  if (ccand >= 0) base_name(cand[ccand], nm, sizeof nm);
  if (ccand >= 0 && ncand > 1)
    snprintf(sub, sizeof sub, "Cheats  \xC2\xB7  %d on  \xC2\xB7  list %d of %d", on, ccand + 1, ncand);
  else snprintf(sub, sizeof sub, "Cheats  \xC2\xB7  %d on", on);
  text_fit(fBody, sub, ox + 28, oy + 88, C_TEXT, IG_W - 56, 0);
  if (*nm) text_fit(fSmall, nm, ox + 28, oy + 112, C_MUTED, IG_W - 56, 0);
  int lx = ox + 18, lw = IG_W - 36, rh = 36, y0 = oy + (*nm ? 138 : 120), bottom = oy + IG_H - 52;
  SDL_Rect clip = {ox + 10, y0 - 4, IG_W - 20, bottom - y0 + 4};
  SDL_RenderSetClipRect(R, &clip);
  float hy = y0 + (a_icy - a_icscroll) * rh;
  rrect(lx, (int)lroundf(hy), lw, rh - 4, (rh - 4) / 2, C_RING, CA);
  for (int i = 0; i < ncheats; i++) {
    float fy = y0 + (i - a_icscroll) * rh;
    if (fy < y0 - rh || fy > bottom) continue;
    int y = (int)lroundf(fy), cy = y + (rh - 4) / 2, sel = i == csel, re = lx + lw - 16;
    Uint32 c = sel ? C_ONRING : C_TEXT, subc = sel ? mix(C_RING, C_ONRING, 0.7f) : C_MUTED;
    text_fit(fBody, cheats[i].desc, lx + 18, cy - 10, c, lw - 120, 0);
    if (cheats[i].req) {
      text(fSmall, cheats[i].on ? "Automatic \xC2\xB7 on" : "Automatic", re, cy - 8, subc, 2);
      continue;
    }
    float kk = SDL_clamp(cheat_knob[i], 0.0f, 1.0f);
    Uint32 off = sel ? mix(C_RING, C_ONRING, 0.3f) : mix(C_BG, C_TEXT, 0.22f), onc = sel ? C_ONRING : C_RING;
    rrect(re - 36, cy - 11, 36, 22, 11, mix(off, onc, kk), CA);
    disc(re - 25 + (int)lroundf(14 * kk), cy, 8, sel && kk > 0.5f ? C_RING : 0xFFFFFF, CA);
  }
  SDL_RenderSetClipRect(R, NULL);
  int fy = oy + IG_H - 36, fx = ox + 28;
  fill(ox + 28, oy + IG_H - 48, IG_W - 56, 1, C_TEXT, CA * 22 / 255);
  fx = ig_key(fx, fy, abk("A"), "On / off", CA);
  fx = ig_key(fx, fy, abk("B"), "Done", CA);
  if (ncand > 1) ig_key(fx, fy, "R", "Next list", CA);
  text(fSmall, "Hold G: Home", ox + IG_W - 28, fy + 2, C_MUTED, 2);
}
static void ig_draw_menu(void) {
  float a = SDL_clamp(a_ig, 0.0f, 1.0f), sq = SDL_clamp(a_ig, 0.0f, 1.08f);
  fill(0, 0, LW, LH, 0, (int)(165 * a));                         /* dim the paused game */
  float sc = 0.9f + 0.1f * sq;
  int w = (int)(IG_W * sc), h = (int)(IG_H * sc), x = (LW - w) / 2, y = (LH - h) / 2 + (int)((1 - a) * 28);
  int A = (int)(255 * a);
  g_alpha = A;
  shadow(x, y, w, h, 26, (int)(150 * a));
  rrect(x, y, w, h, 26, C_BG, A);
  if (a < 0.35f) { g_alpha = 255; return; }                       /* content fades in late */
  float ca = (a - 0.35f) / 0.65f; int CA = (int)(255 * ca);
  int ox = x + (w - IG_W) / 2, oy = y + (h - IG_H) / 2;            /* content at 1:1 */
  g_alpha = CA;
  /* header: game, system, clock + battery */
  text_fit(fTitle, ig_title, ox + 28, oy + 22, C_TEXT, 380, 0);
  {                                                   /* system + how fast it has been running */
    char sub[96];
    const char *sys = *ig_sys ? ig_sys : "Paused";
    if (sp_last < 0) snprintf(sub, sizeof sub, "%s", sys);
    else if (sp_last >= 97) snprintf(sub, sizeof sub, "%s  \xC2\xB7  full speed", sys);
    else snprintf(sub, sizeof sub, "%s  \xC2\xB7  running at %.0f%% speed", sys, sp_last);
    int w = text(fSmall, sub, ox + 28, oy + 50, C_MUTED, 0);
    if (sp_last >= 0) disc(ox + 28 + w + 9, oy + 58, 3, sp_last >= 97 ? 0x3FB950 : sp_last >= 85 ? 0xE3B341 : 0xE5484D, CA);
  }
  int chg = 0, pct = battery_pct(&chg), rx = ox + IG_W - 28 - 26;
  icon_battery(rx, oy + 27, pct, chg, pct >= 0 && pct <= 15 && !chg ? 0xE5484D : C_TEXT);
  time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
  if (tm.tm_year + 1900 >= 2024) {
    char clk[16]; fmt_clock(&tm, clk, sizeof clk);
    text(fBody, clk, rx - 12, oy + 24, C_TEXT, 2);
  }
  fill(ox + 28, oy + 78, IG_W - 56, 1, C_TEXT, CA * 22 / 255);
  if (ig_cv) { ig_draw_cheats(ox, oy, CA); g_alpha = 255; return; }
  /* rows */
  static const char *LABEL[IG_KINDS] = {"Resume", "Save", "Load", "Fast forward", "Disc",
                                        "Cheats", "Brightness", "Restart game", "Quit to Home"};
  int lx = ox + 18, ly = oy + 90, lw = 264, n = ig_nrow ? ig_nrow : 1;
  int step = SDL_min(40, (IG_H - 90 - 58) / n), ph_ = step - 4;
  int hy = ly + (int)lroundf(a_igy * step);
  rrect(lx, hy + 2, lw, ph_, ph_ / 2, C_RING, CA);
  for (int r = 0; r < ig_nrow; r++) {
    int k = ig_row[r], sel = r == ig_sel, ry = ly + r * step, cy = ry + step / 2;
    int dis = k == IG_LOAD && !ig_slot_t[ig_slot];
    Uint32 c = sel ? C_ONRING : dis ? mix(C_BG, C_TEXT, 0.4f) : C_TEXT;
    Uint32 sub = sel ? mix(C_RING, C_ONRING, 0.7f) : C_MUTED;
    const char *lab = LABEL[k];
    if (k == ig_confirm)
      lab = k == IG_RESTART ? "Press A to restart" : k == IG_SAVE ? "Press A to replace" : "Press A to load";
    ig_icon(k, lx + 24, cy, c, CA);
    text(fBody, lab, lx + 46, cy - 10, c, 0);
    int re = lx + lw - 16;                                         /* right edge of extras */
    if (k == ig_confirm) continue;
    if (k == IG_SAVE || k == IG_LOAD) {
      char sl[16]; snprintf(sl, sizeof sl, "Slot %d", ig_slot + 1);
      if (sel) {
        chevron((float)re, (float)cy, 1, ig_slot < NSLOT - 1 ? c : sub);
        int tx = re - 10;
        text(fBody, sl, tx, cy - 10, c, 2);
        chevron((float)(tx - text_w(fBody, sl) - 9), (float)cy, 0, ig_slot > 0 ? c : sub);
      } else text(fSmall, sl, re, cy - 8, sub, 2);
    } else if (k == IG_FF) {
      float kk = SDL_clamp(a_igff, 0.0f, 1.0f);
      Uint32 off = sel ? mix(C_RING, C_ONRING, 0.3f) : mix(C_BG, C_TEXT, 0.22f), on = sel ? C_ONRING : C_RING;
      rrect(re - 36, cy - 11, 36, 22, 11, mix(off, on, kk), CA);
      disc(re - 25 + (int)lroundf(14 * kk), cy, 8, sel && kk > 0.5f ? C_RING : 0xFFFFFF, CA);
    } else if (k == IG_BRIGHT) {
      int bw = 84, bx = re - bw - 4, fw = bw * (set_bright - 10) / 90;
      rrect(bx, cy - 3, bw, 6, 3, sel ? C_ONRING : C_TEXT, CA * (sel ? 70 : 40) / 255);
      rrect(bx, cy - 3, fw < 6 ? 6 : fw, 6, 3, sel ? C_ONRING : C_RING, CA);
      disc(bx + fw, cy, sel ? 8 : 6, sel ? C_ONRING : C_TEXT, CA);
    } else if (k == IG_CHEATS) {
      int on = cheats_on(); char cn[16];
      if (on) snprintf(cn, sizeof cn, "%d on", on); else snprintf(cn, sizeof cn, "Off");
      if (sel) { chevron((float)re, (float)cy, 1, c); text(fSmall, cn, re - 12, cy - 8, c, 2); }
      else text(fSmall, cn, re, cy - 8, on ? C_RING : sub, 2);
    } else if (k == IG_DISC && sel) {
      chevron((float)re, (float)cy, 1, c);
      text(fBody, "Swap", re - 10, cy - 10, c, 2);
      chevron((float)(re - 10 - text_w(fBody, "Swap") - 9), (float)cy, 0, c);
    }
  }
  /* save card: the selected slot's picture, the four slots, when it was saved */
  int px = ox + 300, py = oy + 90, pw = IG_W - 300 - 28, ph = pw * 3 / 4;
  rrect(px, py, pw, ph, 16, C_CARD, CA);
  if (ig_nostate) {                                  /* the emulator can't snapshot this game */
    ig_icon(IG_SAVE, px + pw / 2, py + ph / 2 - 18, C_MUTED, CA);
    text_fit(fSmall, "This game can't be saved", px + pw / 2, py + ph / 2 + 4, C_TEXT, pw - 16, 1);
    text_fit(fSmall, "mid-play: it starts fresh", px + pw / 2, py + ph / 2 + 22, C_MUTED, pw - 16, 1);
    text_fit(fSmall, "each time.", px + pw / 2, py + ph / 2 + 40, C_MUTED, pw - 16, 1);
  } else {
  if (ig_thumb && ig_thumb_slot == ig_slot) {
    int tw, th; SDL_QueryTexture(ig_thumb, NULL, NULL, &tw, &th);
    int sw = th * pw / ph < tw ? th * pw / ph : tw, sh = sw * ph / pw;
    SDL_Rect src = {(tw - sw) / 2, (th - sh) / 2, sw, sh}, dst = {px, py, pw, ph};
    SDL_SetTextureAlphaMod(ig_thumb, (Uint8)CA);
    SDL_RenderCopy(R, ig_thumb, &src, &dst);
    corners(px, py, pw, ph, 16, C_BG, CA, 1);
  } else {
    int cx = px + pw / 2, cy = py + ph / 2 - 6;
    ig_icon(IG_SAVE, cx, cy - 6, C_MUTED, CA);
    text(fSmall, ig_slot_t[ig_slot] ? "Saved (no picture)" : "Empty slot", cx, cy + 14, C_MUTED, 1);
  }
  int cw = (pw - 3 * 8) / NSLOT, chy = py + ph + 12;
  for (int i = 0; i < NSLOT; i++) {
    int cx = px + i * (cw + 8), on = i == ig_slot, has = ig_slot_t[i] != 0;
    char d[4]; snprintf(d, sizeof d, "%d", i + 1);
    rrect(cx, chy, cw, 26, 13, on ? C_RING : C_CARD, on || has ? CA : CA * 110 / 255);
    text(fSmall, d, cx + cw / 2, chy + 5, on ? C_ONRING : has ? C_TEXT : C_MUTED, 1);
    if (has && !on) disc(cx + cw - 11, chy + 13, 3, C_RING, CA);
  }
  char when_s[96] = "", w2[80];
  if (ig_slot_t[ig_slot]) { when(ig_slot_t[ig_slot], w2, sizeof w2); snprintf(when_s, sizeof when_s, "Slot %d \xC2\xB7 %s", ig_slot + 1, w2); }
  else snprintf(when_s, sizeof when_s, "Slot %d \xC2\xB7 empty", ig_slot + 1);
  text_fit(fSmall, when_s, px + 2, chy + 36, C_TEXT, pw, 0);
  text_fit(fSmall, "Also saves itself when you quit", px + 2, chy + 56, C_MUTED, pw, 0);
  }
  /* "Saved" pill over the bottom of the picture */
  Uint32 now = now_ms();
  if (ig_msg_at && now - ig_msg_at < 1800) {
    float m = SDL_clamp((1800 - (int)(now - ig_msg_at)) / 300.0f, 0.0f, 1.0f) * ca;
    int mw = text_w(fBody, ig_msg) + (ig_msg_ok ? 52 : 36), mx = px + (pw - mw) / 2, my = py + ph - 48;
    g_alpha = (int)(255 * m);
    shadow(mx, my, mw, 36, 18, (int)(120 * m));
    rrect(mx, my, mw, 36, 18, ig_msg_ok ? C_RING : C_TEXT, (int)(255 * m));
    if (ig_msg_ok) check_mark((float)(mx + 24), (float)(my + 18), C_ONRING);
    text(fBody, ig_msg, mx + (ig_msg_ok ? 38 : 18), my + 8, ig_msg_ok ? C_ONRING : C_BG, 0);
    g_alpha = CA;
  }
  /* footer hints for the selected row */
  int k = ig_kind(), fy = oy + IG_H - 36, fx = ox + 28;
  fill(ox + 28, oy + IG_H - 48, IG_W - 56, 1, C_TEXT, CA * 22 / 255);
  if (k != IG_BRIGHT)
    fx = ig_key(fx, fy, abk("A"), k == IG_FF ? (ig_ff ? "Turn off" : "Turn on") : k == IG_DISC ? "Next disc" : "Choose", CA);
  fx = ig_key(fx, fy, abk("B"), "Back to game", CA);
  if (k == IG_SAVE || k == IG_LOAD) ig_lr(fx, fy, "Slot", CA);
  else if (k == IG_BRIGHT) ig_lr(fx, fy, "Adjust", CA);
  else if (k == IG_DISC) ig_lr(fx, fy, "Disc", CA);
  text(fSmall, "Hold G: Home", ox + IG_W - 28, fy + 2, C_MUTED, 2);
  g_alpha = 255;
}
/* the notice pill at the top of the screen */
static void hud_draw(void) {
  if (a_hud < 0.01f) return;
  float a = SDL_clamp(a_hud, 0.0f, 1.0f);
  int A = (int)(255 * a), iw = hud_kind == HUD_INFO ? 0 : 30, bw = hud_kind == HUD_VOL ? 120 : 0;
  int tw = SDL_min(text_w(fBody, hud_msg), LW - 120 - iw - bw);
  int w = 20 + iw + tw + (bw ? 16 + bw : 0) + 22, h = 42, x = (LW - w) / 2;
  int y = 16 - (int)lroundf((1 - SDL_clamp(a_hud, 0.0f, 1.08f)) * 18);
  g_alpha = A;
  shadow(x, y, w, h, 21, (int)(120 * a));
  rrect(x, y, w, h, 21, C_BG, (int)(242 * a));
  int ix = x + 20 + 11, cy = y + h / 2;
  Uint32 warn = 0xE5484D;
  switch (hud_kind) {
    case HUD_VOL:                                      /* speaker + waves (a cross when muted) */
      rrect(ix - 9, cy - 3, 4, 7, 1, C_TEXT, A);
      tri(ix - 5, cy - 3, ix + 1, cy - 8, ix + 1, cy + 8, C_TEXT, A);
      tri(ix - 5, cy - 3, ix + 1, cy + 8, ix - 5, cy + 4, C_TEXT, A);
      if (hud_val <= 0) { line(ix + 5, cy - 4, ix + 11, cy + 4, 2.2f, C_TEXT, 255); line(ix + 11, cy - 4, ix + 5, cy + 4, 2.2f, C_TEXT, 255); }
      else { arc(ix + 1, cy, 5, -0.8f, 0.8f, C_TEXT, 255); if (hud_val > 50) arc(ix + 1, cy, 9.5f, -0.8f, 0.8f, C_TEXT, 255); }
      break;
    case HUD_BATT: {
      int bx = ix - 12, by = cy - 6, f = 18 * SDL_clamp(hud_val, 0, 100) / 100;
      rrect(bx, by, 24, 12, 3, warn, A); rrect(bx + 1, by + 1, 22, 10, 2, C_BG, A);
      rrect(bx + 24, by + 3, 2, 6, 1, warn, A);
      if (f > 0) rrect(bx + 3, by + 3, f < 2 ? 2 : f, 6, 1, warn, A);
      break;
    }
    case HUD_TIME:                                     /* clock */
      arc(ix, cy, 8, 0, 6.2832f, C_TEXT, 255);
      line(ix, cy, ix, cy - 5, 2.2f, C_TEXT, 255); line(ix, cy, ix + 4, cy + 2, 2.2f, C_TEXT, 255);
      break;
    case HUD_FF: ig_icon(IG_FF, ix, cy, C_TEXT, A); break;
    case HUD_OK: check_mark((float)ix, (float)cy, C_RING); break;
    default: break;
  }
  text_fit(fBody, hud_msg, x + 20 + iw, y + 11, C_TEXT, tw, 0);
  if (bw) {
    int bx = x + 20 + iw + tw + 16, fw = bw * SDL_clamp(hud_val, 0, 100) / 100;
    rrect(bx, cy - 3, bw, 6, 3, C_TEXT, A * 40 / 255);
    if (fw > 0) rrect(bx, cy - 3, fw < 6 ? 6 : fw, 6, 3, C_RING, A);
  }
  g_alpha = 255;
}
/* ---------------------------------------------------------------- Home over the game
 * Hold G: Home slides up over the game, which waits frozen underneath (paused, nothing
 * reloads). The game you're playing comes first ("Playing" - A carries on from the very
 * frame), then your other recent games (A saves this one and starts that one), and a
 * "Close game" button for the full Home menu. Like the Switch / PS5 Home button. */
#define HM_MAX 8
static int hm_mode, hm_n, hm_sel, hm_row;              /* hm_row: 0 game tiles, 1 Close game */
static char hm_path[HM_MAX][512], hm_name[HM_MAX][96];
static int hm_sysi[HM_MAX];
static SDL_Texture *hm_tex[HM_MAX];
static float a_hmx, a_hmrow;
static Uint32 hm_reload_at;
static void ig_close(int s, const char *then);
static void hm_art(int i) {
  if (hm_tex[i]) { SDL_DestroyTexture(hm_tex[i]); hm_tex[i] = NULL; }
  char b[300], p[700]; base_name(hm_path[i], b, sizeof b);
  snprintf(p, sizeof p, DATA "/states/%s.state.auto.png", b);    /* where you left off */
  SDL_Surface *sf = IMG_Load(p);
  if (sf) {
    hm_tex[i] = SDL_CreateTextureFromSurface(R, sf); SDL_FreeSurface(sf);
    if (hm_tex[i]) SDL_SetTextureScaleMode(hm_tex[i], SDL_ScaleModeLinear);
  }
}
static void hm_load(void) {
  for (int i = 0; i < HM_MAX; i++) if (hm_tex[i]) { SDL_DestroyTexture(hm_tex[i]); hm_tex[i] = NULL; }
  hm_n = 0;
  snprintf(hm_path[0], sizeof hm_path[0], "%s", ig_path);
  snprintf(hm_name[0], sizeof hm_name[0], "%s", ig_title);
  hm_sysi[0] = ig_si; hm_n = 1;
  FILE *f = fopen(DATA "/recents.txt", "r"); char l[600];
  while (f && hm_n < HM_MAX && fgets(l, sizeof l, f)) {
    l[strcspn(l, "\r\n")] = 0;
    if (!*l || !strcmp(l, ig_path) || access(l, F_OK)) continue;
    snprintf(hm_path[hm_n], sizeof hm_path[0], "%s", l);
    const char *bn = strrchr(l, '/'); bn = bn ? bn + 1 : l;
    nice_title(bn, hm_name[hm_n], sizeof hm_name[0]);
    const char *x = strrchr(bn, '.');
    hm_sysi[hm_n] = x ? sys_from_ext(x + 1, l) : -1;
    if (x && hm_sysi[hm_n] >= 0 && (!strcmp(SYSTEMS[hm_sysi[hm_n]].sys, "arcade") ||
                                    !strcmp(SYSTEMS[hm_sysi[hm_n]].sys, "neogeo"))) {   /* "mslug" -> "Metal Slug" */
      char base[128]; snprintf(base, sizeof base, "%.*s", (int)(x - bn), bn);
      for (char *q = base; *q; q++) *q = (char)tolower((unsigned char)*q);
      const Arc *ar = arc_find(base);
      if (ar && *ar->title) {
        const char *par = strstr(ar->title, " (");
        snprintf(hm_name[hm_n], sizeof hm_name[0], "%.*s", (int)(par ? par - ar->title : (long)strlen(ar->title)), ar->title);
      }
    }
    hm_n++;
  }
  if (f) fclose(f);
  for (int i = 0; i < hm_n; i++) hm_art(i);
  hm_sel = 0; hm_row = 0; a_hmx = 0; a_hmrow = 0;
}
static int hm_step(void) {
  float x0 = a_hmx, r0 = a_hmrow;
  a_hmx = ease(a_hmx, (float)hm_sel, 20);
  a_hmrow = ease(a_hmrow, (float)hm_row, 20);
  if (hm_reload_at && (int)(now_ms() - hm_reload_at) >= 0) { hm_reload_at = 0; hm_art(0); return 1; }
  return a_hmx != x0 || a_hmrow != r0;
}
static void hm_draw(void) {
  float a = SDL_clamp(a_ig, 0.0f, 1.0f);
  int A = (int)(255 * a);
  fill(0, 0, LW, LH, C_BG, A);                                   /* Home, the game waits below */
  if (a < 0.25f) return;
  float ca = SDL_clamp((a - 0.25f) / 0.75f, 0.0f, 1.0f);
  int CA = (int)(255 * ca), dy = (int)((1 - ca) * 24);
  g_alpha = CA;
  topbar("Home");
  /* game tiles: the selected one large, the row slides */
  int T = 150, TS = 176, gap = 18, cy = 170 + dy;
  for (int i = 0; i < hm_n; i++) {
    float off = (i - a_hmx);
    int sel = i == hm_sel && hm_row == 0;
    float k = SDL_clamp(1.0f - fabsf(off), 0.0f, 1.0f);
    int s = (int)lroundf(T + (TS - T) * k * (hm_row == 0 ? 1.0f : 0.0f));
    int x = (int)lroundf(48 + off * (T + gap) + (off > 0 ? (TS - T) : 0) * (hm_row == 0 ? 1.0f : 0.0f));
    if (x > LW || x + s < 0) continue;
    int y = cy - s / 2;
    if (sel) focus_ring(x, y, s, s, 22, a);
    shadow(x, y, s, s, 20, 60);
    Uint32 col = hm_sysi[i] >= 0 && hm_sysi[i] < NSYS ? SYSTEMS[hm_sysi[i]].color : 0x445566;
    rrect(x, y, s, s, 20, col, 255);
    if (hm_tex[i]) {
      int tw, th; SDL_QueryTexture(hm_tex[i], NULL, NULL, &tw, &th);
      int side = tw < th ? tw : th;
      SDL_Rect src = {(tw - side) / 2, (th - side) / 2, side, side}, dst = {x, y, s, s};
      SDL_SetTextureAlphaMod(hm_tex[i], (Uint8)CA);
      SDL_RenderCopy(R, hm_tex[i], &src, &dst);
      corners(x, y, s, s, 20, C_BG, 255, 1);
    } else text_fit(fTitle, hm_name[i], x + 14, y + 14, 0xFFFFFF, s - 28, 0);
    if (i == 0) {                                             /* the game you're in */
      int pw = text_w(fSmall, "Playing") + 22;
      rrect(x + 10, y + s - 34, pw, 24, 12, C_RING, 255);
      text(fSmall, "Playing", x + 10 + pw / 2, y + s - 31, C_ONRING, 1);
    }
  }
  /* what A will do */
  int ty = 282 + dy;
  if (hm_row == 0 && hm_n) {
    text_fit(fBig, hm_name[hm_sel], 24, ty, C_TEXT, LW - 48, 0);
    const char *sys = hm_sysi[hm_sel] >= 0 && hm_sysi[hm_sel] < NSYS ? SYSTEMS[hm_sysi[hm_sel]].label : "";
    char sub[160];
    if (hm_sel == 0) snprintf(sub, sizeof sub, "Paused right where you are  \xC2\xB7  A carries on");
    else snprintf(sub, sizeof sub, "%s  \xC2\xB7  A plays it (%s is saved first)", sys, hm_name[0]);
    text_fit(fSmall, sub, 24, ty + 40, C_MUTED, LW - 48, 0);
  }
  /* Close game -> the full Home menu */
  int bw = 300, bh = 50, bx = (LW - bw) / 2, by = 370 + dy;
  int bsel = hm_row == 1;
  if (bsel) focus_ring(bx, by, bw, bh, 25, a);
  rrect(bx, by, bw, bh, 25, bsel ? mix(C_CARD, C_TEXT, 0.08f) : C_CARD, 255);
  icon_grid(bx + 34, by + bh / 2, bsel ? C_RING : C_TEXT);
  text(fBody, "Close game  \xC2\xB7  Home menu", bx + 60, by + 15, bsel ? C_TEXT : mix(C_TEXT, C_MUTED, 0.3f), 0);
  static const char *const kv[] = {"A", "Continue", "B", "Back to game"};
  static const char *const kvp[] = {"A", "Play", "B", "Back to game"};
  static const char *const kvc[] = {"A", "Close game", "B", "Back to game"};
  hints(NULL, hm_row ? kvc : hm_sel ? kvp : kv, 2);
  g_alpha = 255;
}
static int hm_input(int s, int code, int value) {
  static int a_down, b_down;
  if (value == 1 && code == BTN_DPAD_LEFT && hm_row == 0 && hm_sel > 0) { hm_sel--; return 1; }
  if (value == 1 && code == BTN_DPAD_RIGHT && hm_row == 0 && hm_sel + 1 < hm_n) { hm_sel++; return 1; }
  if (value == 1 && code == BTN_DPAD_DOWN && hm_row == 0) { hm_row = 1; return 1; }
  if (value == 1 && code == BTN_DPAD_UP && hm_row == 1) { hm_row = 0; return 1; }
  if (code == (set_abswap ? BTN_SOUTH : BTN_EAST)) {          /* act on release */
    if (value == 1) a_down = 1;
    else if (value == 0 && a_down) {
      a_down = 0;
      if (hm_row == 1) ig_close(s, "QUIT");                    /* RetroArch saves on quit -> Home */
      else if (hm_sel == 0) ig_close(s, NULL);                 /* carry on */
      else {                                                   /* save this one, start that one */
        FILE *f = fopen("/tmp/xumm-next", "w");
        if (f) { fprintf(f, "%s\n", hm_path[hm_sel]); fclose(f); }
        ig_close(s, "QUIT");
      }
      return 1;
    }
  }
  if (code == (set_abswap ? BTN_EAST : BTN_SOUTH)) {
    if (value == 1) b_down = 1;
    else if (value == 0 && b_down) { b_down = 0; ig_close(s, NULL); return 1; }
  }
  return 0;
}
static void ovl_draw(void) {
  SDL_SetRenderDrawColor(R, 0, 0, 0, 0);
  SDL_RenderClear(R);
  if (a_ig > 0.002f) { if (hm_mode) hm_draw(); else ig_draw_menu(); }
  hud_draw();
}
static void ig_say(const char *m, int ok) { snprintf(ig_msg, sizeof ig_msg, "%s", m); ig_msg_ok = ok; ig_msg_at = now_ms() ? now_ms() : 1; }
static void hud_show(int kind, int val, const char *msg, int ms) {
  hud_kind = kind; hud_val = val;
  snprintf(hud_msg, sizeof hud_msg, "%s", msg);
  hud_until = now_ms() + (Uint32)ms;
  if (!hud_until) hud_until = 1;
}
/* notices from powerd (volume, battery): /tmp/mochi-hud = "<kind> <value> <text>" */
static void hud_read(void) {
  FILE *f = fopen("/tmp/mochi-hud", "r"); char l[160] = "", kind[16] = "";
  if (!f) return;
  int ok = fgets(l, sizeof l, f) != NULL;
  fclose(f);
  if (!ok) return;
  l[strcspn(l, "\r\n")] = 0;
  int val = 0, n = 0;
  if (sscanf(l, "%15s %d %n", kind, &val, &n) < 2 || n <= 0) return;
  const char *msg = l + n;
  if (!strcmp(kind, "vol")) hud_show(HUD_VOL, val, val > 0 ? "Volume" : "Muted", 1500);
  else if (!strcmp(kind, "batt")) hud_show(HUD_BATT, val, msg, 5000);
  else hud_show(HUD_INFO, val, msg, 3000);
}
/* one animation step for the notice; returns 1 while it moves */
static int hud_step(void) {
  int on = hud_until && (int)(hud_until - now_ms()) > 0;
  float b = a_hud;
  if (on) a_hud = spring(a_hud, &v_hud, 1, 320, 24);
  else { a_hud = ease(a_hud, 0, 14); v_hud = 0; if (a_hud < 0.01f) a_hud = 0; }
  return fabsf(a_hud - b) > 0.0005f;
}

/* RetroArch replies to GET_STATUS on the socket we sent from */
static int ra_query(int s, const char *cmd, char *out, size_t n, int ms) {
  char junk[256];
  while (recv(s, junk, sizeof junk, MSG_DONTWAIT) > 0) { }      /* stale replies */
  *out = 0;
  if (ra_cmd(s, cmd) < 0) return -1;
  struct pollfd q = {s, POLLIN, 0};
  if (poll(&q, 1, ms) <= 0) return -1;
  ssize_t r = recv(s, out, n - 1, 0);
  if (r <= 0) return -1;
  out[r] = 0;
  return 0;
}
static void ra_later(int ms, const char *cmd) {
  if (ig_nq >= (int)(sizeof ig_q / sizeof ig_q[0])) return;
  ig_q[ig_nq].at = now_ms() + (Uint32)ms;
  snprintf(ig_q[ig_nq].cmd, sizeof ig_q[0].cmd, "%s", cmd);
  ig_nq++;
}
/* leaving a game: save the resume point ourselves and wait for RetroArch to confirm it,
 * then quit - the game is never left without a fresh .state.auto, even if RetroArch's own
 * save-on-quit doesn't happen (logged in gwatch.log) */
static void ra_quit_saved(int s) {
  char r[96];
  Uint32 t0 = now_ms();
  int ok = ra_query(s, "MOCHI_SAVE_SLOT -1", r, sizeof r, 10000) == 0;
  fprintf(stderr, "quit: resume save %s after %u ms\n", ok ? r : "(no reply)", (unsigned)(now_ms() - t0));
  ra_cmd(s, "QUIT");
}
static void ra_queue_run(int s) {
  Uint32 t = now_ms();
  for (int i = 0; i < ig_nq;) {
    if ((int)(t - ig_q[i].at) >= 0) {
      if (!strcmp(ig_q[i].cmd, "QUIT")) ra_quit_saved(s); else
      ra_cmd(s, ig_q[i].cmd);
      memmove(&ig_q[i], &ig_q[i + 1], (size_t)(ig_nq - i - 1) * sizeof ig_q[0]);
      ig_nq--;
    } else i++;
  }
}
static void ig_expect(int kind, int slot, int ms) {
  ig_wait_kind = kind; ig_wait_slot = slot; ig_wait_until = now_ms() + (Uint32)ms;
  ig_wait_t0 = ig_slot_t[slot];
}
/* a slot save/load finished (ok: 1 done, 0 refused, -1 no answer) */
static int ig_quick;                                 /* the save came from G + L1, not the menu */
static void ig_slot_done(int ok) {
  int kind = ig_wait_kind, slot = ig_wait_slot;
  char m[64];
  ig_wait_kind = -1;
  if (kind == IG_SAVE) {
    ig_slots_scan();
    if (ok < 0) ok = ig_slot_t[slot] != ig_wait_t0;       /* no answer: did the file change? */
    if (ig_quick) {                                    /* (menu closed: a notice over the game) */
      snprintf(m, sizeof m, "Saved to slot %d", slot + 1);
      hud_show(ok ? HUD_OK : HUD_INFO, 0, ok ? m : "This game can't save here", 1600);
      ig_quick = 0;
    } else if (ok) { ig_say("Saved", 1); ig_refresh_until = now_ms() + 3000; }
    else ig_say("This game can't save here", 0);
  } else if (kind == IG_LOAD) {
    snprintf(m, sizeof m, "Loaded slot %d", slot + 1);
    if (ok > 0) hud_show(HUD_OK, 0, m, 1600);
    else if (ok == 0) hud_show(HUD_INFO, 0, "Couldn't load that save", 3000);
  }
}
/* Speed: RetroArch's frame counter (MOCHI_FRAMES) against the game's own frame rate,
 * asked every 2 s while the game is really running (not paused, menu, fast forward or
 * asleep). The Mochi menu shows the latest figure; a summary for the session is kept in
 * /tmp/mochi-speed, which session.sh appends to mochi/logs/speed.log after the game. */
static double sp_last = -1, sp_sum, sp_secs, sp_min = 1000, sp_slow, sp_fps;
static unsigned long long sp_frames;
static Uint32 sp_at, sp_asked, sp_saved;
static int sp_run;                                   /* the window since sp_at was all play */
static void sp_tick(int s, Uint32 now) {
  int playing = !ig_open && a_ig <= 0.002f && !ig_ff && ig_wait_kind < 0 && !ig_nq &&
                access("/tmp/xumm-sleeping", F_OK) != 0;
  if (!playing) { sp_run = 0; return; }
  if (now - sp_asked < 2000) return;
  sp_asked = now;
  struct sockaddr_in a = {0};                        /* (quiet: no log line every 2 s) */
  a.sin_family = AF_INET; a.sin_port = htons(55355); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (sendto(s, "MOCHI_FRAMES", 12, 0, (struct sockaddr *)&a, sizeof a) < 0) return;
}
static void sp_write(void) {
  if (sp_secs < 10) return;
  FILE *f = fopen("/tmp/mochi-speed.new", "w");
  if (!f) return;
  time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
  char when_s[32]; strftime(when_s, sizeof when_s, "%Y-%m-%d %H:%M", &tm);
  fprintf(f, "%s  %s  %s  |  average %.0f%%, lowest %.0f%%, %d s below 90%% (of %d s measured, game %.2f fps)\n",
          when_s, ig_sys, ig_title, sp_sum / sp_secs, sp_min, (int)lround(sp_slow), (int)lround(sp_secs), sp_fps);
  fclose(f);
  rename("/tmp/mochi-speed.new", "/tmp/mochi-speed");
}
static void sp_reply(const char *r, Uint32 now) {
  unsigned long long fr; double fps;
  if (sscanf(r, "MOCHI_FRAMES %llu %lf", &fr, &fps) != 2 || fps < 1) return;
  if (sp_run && sp_at && fr >= sp_frames && now > sp_at) {
    double secs = (now - sp_at) / 1000.0, pct = 100.0 * (double)(fr - sp_frames) / secs / fps;
    if (secs >= 1.0 && secs <= 6.0 && pct >= 1) {     /* (0 frames = paused meanwhile: skip) */
      if (pct > 100) pct = 100;
      sp_last = pct; sp_sum += pct * secs; sp_secs += secs;
      if (pct < sp_min) sp_min = pct;
      if (pct < 90) sp_slow += secs;
    }
  }
  sp_frames = fr; sp_at = now; sp_fps = fps; sp_run = 1;
  if (now - sp_saved >= 10000) { sp_saved = now; sp_write(); }
}
static void ig_replies(int s) {
  char r[128];
  ssize_t n;
  while ((n = recv(s, r, sizeof r - 1, MSG_DONTWAIT)) > 0) {
    r[n] = 0;
    int slot = 0, ok = 0;
    if (!strncmp(r, "MOCHI_FRAMES ", 13)) { sp_reply(r, mono_ms()); continue; }
    if (ig_wait_kind >= 0 && !strncmp(r, "MOCHI_", 6) && sscanf(r, "%*s %d %d", &slot, &ok) == 2 && slot == ig_wait_slot)
      ig_slot_done(ok ? 1 : 0);
  }
  if (ig_wait_kind >= 0 && (int)(now_ms() - ig_wait_until) >= 0) ig_slot_done(-1);
}
static void ig_show(int s) {
  char st[256];
  int ok = ra_query(s, "GET_STATUS", st, sizeof st, 300) == 0;
  fprintf(stderr, "status: %s\n", ok ? st : "(no reply)");
  if (ok && strstr(st, "CONTENTLESS")) return;
  ig_paused_by_us = !(ok && strstr(st, "PAUSED"));
  if (ig_paused_by_us) ra_cmd(s, "PAUSE_TOGGLE");
  hm_mode = 0; ig_open = 1; ig_sel = 0; a_igy = 0; ig_confirm = -1; ig_msg_at = 0;
  a_igff = (float)ig_ff;
  settings_load();                                   /* brightness may have changed on Home */
  ig_thumb_refresh();
}
/* close the sheet; the game runs again under the fading sheet, then "then" (if any) */
static void ig_cheats_done(int s);
static void ig_close(int s, const char *then) {
  if (ig_cv) ig_cheats_done(s);
  ig_open = 0; ig_confirm = -1;
  if (ig_paused_by_us) ra_cmd(s, "PAUSE_TOGGLE");
  ig_paused_by_us = 0;
  if (then) ra_later(60, then);                      /* a frame or more after unpausing */
}
static void ig_disc(int s, int d) {                  /* open the tray, next/previous disc, close */
  ig_close(s, NULL);
  ra_later(80, "DISK_EJECT_TOGGLE");
  ra_later(450, d > 0 ? "DISK_NEXT" : "DISK_PREV");
  ra_later(800, "DISK_EJECT_TOGGLE");
}
static void ig_bright(int d) {
  settings_load();
  int b = SDL_clamp(set_bright + d * 10, 10, 100);
  if (b == set_bright) return;
  set_bright = b;
  apply_brightness();
  settings_save();
}
/* leaving the cheat sheet: write the game's cheat file, RetroArch re-reads it */
static void ig_cheats_done(int s) {
  ig_cv = 0;
  if (!cdirty) return;
  cheat_save();
  ra_cmd(s, "MOCHI_CHEATS_RELOAD");
  int on = cheats_on();
  if (on != ig_cv_on0) ig_say(on ? (ig_cv_on0 ? "Cheats changed" : "Cheats on") : "Cheats off", 1);
}
static int ig_cheat_input(int s, int code, int value) {
  static int b_down;
  if (value == 0 && code == (set_abswap ? BTN_EAST : BTN_SOUTH) && b_down) { b_down = 0; ig_cheats_done(s); return 1; }
  if (value == 0) return 0;
  if (code == BTN_DPAD_UP && csel > 0) csel--;
  else if (code == BTN_DPAD_DOWN && csel + 1 < ncheats) csel++;
  else if (value == 1 && code == (set_abswap ? BTN_SOUTH : BTN_EAST) && ncheats && !cheats[csel].req) {
    cheats[csel].on = !cheats[csel].on; cdirty = 1;
    cheat_sync_required();
  } else if (value == 1 && (code == BTN_TL || code == BTN_TR) && ncand > 1) {
    ccand = ccand < 0 ? 0 : (ccand + (code == BTN_TR ? 1 : ncand - 1)) % ncand;
    cheat_load(cand[ccand]); cdirty = 1; csel = 0;
    for (int i = 0; i < ncheats; i++) cheat_knob[i] = (float)cheats[i].on;
    a_icy = 0; a_icscroll = 0;
  } else if (value == 1 && code == (set_abswap ? BTN_EAST : BTN_SOUTH)) b_down = 1;
  return 1;
}
static void ig_activate(int s) {
  char c[40];
  switch (ig_kind()) {
    case IG_RESUME: ig_close(s, NULL); break;
    case IG_SAVE:
      if (ig_wait_kind >= 0) break;                  /* the last save is still going */
      if (ig_slot_t[ig_slot] && ig_confirm != IG_SAVE) { ig_confirm = IG_SAVE; break; }
      ig_confirm = -1;
      snprintf(c, sizeof c, "MOCHI_SAVE_SLOT %d", ig_slot);
      ra_cmd(s, c);
      ig_expect(IG_SAVE, ig_slot, 2500);
      break;
    case IG_LOAD:
      if (!ig_slot_t[ig_slot]) { ig_say("Nothing saved in this slot", 0); break; }
      if (ig_confirm != IG_LOAD) { ig_confirm = IG_LOAD; break; }
      snprintf(c, sizeof c, "MOCHI_LOAD_SLOT %d", ig_slot);
      ig_close(s, c);
      ig_expect(IG_LOAD, ig_slot, 4000);
      break;
    case IG_FF:
      ig_ff ^= 1;
      ig_close(s, "FAST_FORWARD");
      hud_show(HUD_FF, 0, ig_ff ? "Fast forward on" : "Fast forward off", 1600);
      break;
    case IG_DISC: ig_disc(s, 1); break;
    case IG_CHEATS:
      ig_cv = 1; ig_cv_on0 = cheats_on(); csel = 0;
      a_icy = 0; a_icscroll = 0;
      for (int i = 0; i < ncheats; i++) cheat_knob[i] = (float)cheats[i].on;
      break;
    case IG_BRIGHT: break;
    case IG_RESTART:
      if (ig_confirm != IG_RESTART) { ig_confirm = IG_RESTART; break; }
      ig_close(s, "RESET");
      break;
    default: ig_close(s, "QUIT"); break;            /* RetroArch saves the resume point */
  }
}
/* menu input (sheet open). Returns 1 when the screen needs redrawing. */
static int ig_input(int s, int code, int value) {
  static int a_down, b_down;
  if (hm_mode) return hm_input(s, code, value);   /* Home over the game */
  if (ig_cv) return ig_cheat_input(s, code, value);
  int k = ig_kind();
  if (value == 1 && (code == BTN_DPAD_UP || code == BTN_DPAD_DOWN)) {
    ig_sel = (ig_sel + (code == BTN_DPAD_DOWN ? 1 : ig_nrow - 1)) % ig_nrow; ig_confirm = -1;
    return 1;
  }
  if (value == 1 && (code == BTN_DPAD_LEFT || code == BTN_DPAD_RIGHT)) {
    int d = code == BTN_DPAD_RIGHT ? 1 : -1;
    if (k == IG_SAVE || k == IG_LOAD) {
      int n = SDL_clamp(ig_slot + d, 0, NSLOT - 1);
      if (n != ig_slot) { ig_slot = n; ig_confirm = -1; ig_thumb_refresh(); }
    } else if (k == IG_BRIGHT) ig_bright(d);
    else if (k == IG_DISC) ig_disc(s, d);
    return 1;
  }
  /* act on release, so the button is up again before the game gets control back */
  if (code == (set_abswap ? BTN_SOUTH : BTN_EAST)) {
    if (value == 1) a_down = 1;
    else if (value == 0 && a_down) { a_down = 0; ig_activate(s); return 1; }
  }
  if (code == (set_abswap ? BTN_EAST : BTN_SOUTH)) {
    if (value == 1) b_down = 1;
    else if (value == 0 && b_down) { b_down = 0; ig_close(s, NULL); return 1; }
  }
  return 0;
}
/* one animation step; returns 1 while something moves */
static int ig_step(void) {
  float target = ig_open ? 1.0f : 0.0f;
  if (ig_open) a_ig = spring(a_ig, &v_ig, 1, 320, 24);
  else { a_ig = ease(a_ig, 0, 16); v_ig = 0; }
  float y0 = a_igy, f0 = a_igff;
  a_igy = ease(a_igy, (float)ig_sel, 22);
  a_igff = ease(a_igff, (float)ig_ff, 18);
  int moving = 0;
  if (ig_cv) {                                       /* cheat sheet: highlight, scroll, switches */
    float c0 = a_icy, s0 = a_icscroll;
    a_icy = ease(a_icy, (float)csel, 22);
    a_icscroll = ease(a_icscroll, (float)ig_cheat_first(), 18);
    moving = a_icy != c0 || a_icscroll != s0;
    for (int i = 0; i < ncheats; i++) {
      float k0 = cheat_knob[i];
      cheat_knob[i] = ease(cheat_knob[i], (float)cheats[i].on, 18);
      moving |= cheat_knob[i] != k0;
    }
  }
  return moving || fabsf(a_ig - target) > 0.002f || fabsf(v_ig) > 0.01f || a_igy != y0 || a_igff != f0;
}
/* a notice over the game: the Mochi pill when the overlay works, else RetroArch's text */
static void notice(int s, int kind, const char *msg, int ms) {
  if (ig_ovl_ok) hud_show(kind, 0, msg, ms);
  else { char c[128]; snprintf(c, sizeof c, "SHOW_MSG %s", msg); ra_cmd(s, c); }
}

/* --gwatch [seconds left]: G tap = Mochi menu, G hold = Home (RetroArch auto-saves on
 * quit), G + R = screenshot. With a kids time limit: notices at 5 and 1 minute, then
 * save + Home. powerd's notices (volume, battery) arrive through /tmp/mochi-hud.
 * Without the overlay (no fonts/tmpfs) G falls back to RetroArch's own menu. */
#include <sys/inotify.h>
static volatile sig_atomic_t gw_quit;
static int ds_hinted;
static void gw_term(int sig) { (void)sig; gw_quit = 1; }
static int gwatch(int limit) {
  open_inputs();
  int s = socket(AF_INET, SOCK_DGRAM, 0);
  int ino = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
  if (ino >= 0 && inotify_add_watch(ino, "/tmp", IN_CLOSE_WRITE | IN_MOVED_TO) < 0) { close(ino); ino = -1; }
  struct pollfd p[MAXIN + 2];
  for (int i = 0; i < nin; i++) { p[i].fd = infd[i]; p[i].events = POLLIN; }
  int np = nin;
  p[np].fd = s; p[np++].events = POLLIN;
  if (ino >= 0) { p[np].fd = ino; p[np++].events = POLLIN; }
  ig_ovl_ok = ig_render_init() == 0 && ovl_map() == 0;
  if (!ig_ovl_ok) fprintf(stderr, "overlay menu unavailable: %s\n", SDL_GetError());
  ig_game_info();
  settings_load();                                   /* time zone (speed log), brightness */
  unlink("/tmp/mochi-speed");
  struct sigaction sa = {0};                         /* session.sh stops us with SIGTERM */
  sa.sa_handler = gw_term;
  sigaction(SIGTERM, &sa, NULL);
  Uint32 down_at = 0, t0 = mono_ms(), last = mono_ms(), drawn_sec = 0;
  int down = 0, fired = 0, warned = 0, shown = 0;
  static unsigned char seen_key[KEY_CNT];
  if (limit >= 0) fprintf(stderr, "time limit: %d s\n", limit);
  for (;;) {
    if (gw_quit) {                                   /* the game ended: keep the speed summary */
      sp_write();
      if (ig_isnds && (ds_changed || !ds_had)) {     /* and the DS screen layout it was left on */
        FILE *lf = fopen(ds_path, "w");
        if (lf) { fprintf(lf, "%d\n", ds_layout); fclose(lf); }
      }
      return 0;
    }
    if (ig_isnds && !ds_had && !ds_hinted && mono_ms() - t0 > 4000) {   /* first time with this DS game */
      notice(s, HUD_INFO, "DS: right stick = pen (touch screen comes up), R2 touches, L2 flips screens", 7000);
      ds_hinted = 1;
    }
    int busy = ig_open || a_ig > 0 || a_hud > 0 || hud_until || ig_nq || ig_wait_kind >= 0;
    poll(p, (nfds_t)np, busy ? 16 : 250);
    Uint32 now = mono_ms();
    dt = SDL_clamp((now - last) / 1000.0f, 0.0f, 0.05f);
    last = now;
    int dirty = 0;
    if (ino >= 0) {                                         /* powerd wrote a notice? */
      char buf[1024] __attribute__((aligned(__alignof__(struct inotify_event))));
      ssize_t n; int hud = 0;
      while ((n = read(ino, buf, sizeof buf)) > 0)
        for (char *q = buf; q < buf + n;) {
          struct inotify_event *e = (struct inotify_event *)q;
          if (e->len && !strcmp(e->name, "mochi-hud")) hud = 1;
          q += sizeof *e + e->len;
        }
      if (hud && ig_ovl_ok) { hud_read(); dirty = 1; }
    }
    for (int i = 0; i < nin; i++) {
      struct input_event ev;
      while (read(infd[i], &ev, sizeof ev) == sizeof ev) {
        if (ev.type != EV_KEY) continue;
        if (ev.value == 1 && ev.code < KEY_CNT && !seen_key[ev.code]) {   /* "a button doesn't work": did it arrive? */
          seen_key[ev.code] = 1;
          fprintf(stderr, "first press of button 0x%x\n", ev.code);
        }
        if (ev.code == BTN_TR && ev.value == 1 && down && !fired && !ig_open) {     /* G + R */
          ra_cmd(s, "SCREENSHOT"); fired = 1;
        }
        /* quick save / load (not in kids mode): G + L1 saves to the last slot, G + L2 loads
         * it (DS keeps G + L2 for its screens). Same commands as the menu's Save/Load. */
        if (ev.value == 1 && down && !fired && !ig_open && ig_ovl_ok && !set_kids && !ig_nostate &&
            (ev.code == BTN_TL || (ev.code == BTN_TL2 && !ig_isnds))) {
          char c[64]; int q = NSLOT - 1;
          fired = 1; dirty = 1;
          ig_slots_scan();
          if (ev.code == BTN_TL) {
            if (ig_wait_kind < 0) {
              snprintf(c, sizeof c, "MOCHI_SAVE_SLOT %d", q);
              ra_cmd(s, c); ig_quick = 1; ig_expect(IG_SAVE, q, 2500);
            }
          } else if (!ig_slot_t[q]) {
            snprintf(c, sizeof c, "Nothing in slot %d yet: G + L1 saves there", q + 1);
            hud_show(HUD_INFO, 0, c, 2500);
          } else {
            snprintf(c, sizeof c, "MOCHI_LOAD_SLOT %d", q);
            ra_cmd(s, c); ig_expect(IG_LOAD, q, 4000);
          }
        }
        /* G + any other button is a chord for the emulator (DS: G + L2 = both screens),
         * not a menu tap or a hold */
        if (ev.code != BTN_TRIGGER_HAPPY1 && ev.value == 1 && down && !fired && !ig_open) fired = 1;
        if (ev.code == BTN_TRIGGER_HAPPY1) {
          if (ev.value == 1) { down = 1; fired = 0; down_at = now; fprintf(stderr, "G down\n"); }
          else if (ev.value == 0) {
            fprintf(stderr, "G up after %u ms (%s)\n", (unsigned)(now - down_at),
                    fired ? "hold already handled" : !ig_ovl_ok ? "RetroArch menu" : ig_open ? "close menu" : "open menu");
            if (down && !fired) {
              if (!ig_ovl_ok) ra_cmd(s, "MENU_TOGGLE");
              else if (ig_open) ig_close(s, NULL);
              else if (warned < 3) ig_show(s);              /* not while time's up saves */
              dirty = 1;
            }
            down = 0;
          }
          continue;
        }
        /* (DS: DSperate switches screens with R2/L2 and keeps the layout in its states;
         *  R3 is its stylus touch - nothing to count here any more) */
        if (ig_open) dirty |= ig_input(s, ev.code, ev.value);
      }
    }
    if (down && !fired && now - down_at >= 800) {      /* hold: Home over the game */
      fired = 1;
      fprintf(stderr, "G held: %s\n", ig_ovl_ok && warned < 3 && !ig_nq ? "Home over the game" : "quit to Home");
      if (ig_ovl_ok && warned < 3 && !ig_nq) {
        if (!ig_open) ig_show(s);                     /* pauses the game (it waits underneath) */
        if (ig_open) {
          hm_mode = 1; hm_load();
          fprintf(stderr, "home over game: shown\n");
          ra_cmd(s, "MOCHI_SAVE_SLOT -1");            /* a fresh resume point (and its picture) */
          hm_reload_at = now_ms() + 1500; if (!hm_reload_at) hm_reload_at = 1;
          dirty = 1;
        } else { fprintf(stderr, "home over game: menu didn't open, quitting\n"); ra_later(0, "QUIT"); }
      } else {
        if (ig_open) ig_close(s, NULL);
        ra_later(ig_nq ? 900 : 0, "QUIT");            /* after a pending disc swap */
      }
    }
    ra_queue_run(s);
    ig_replies(s);
    sp_tick(s, now);
    if (ig_ovl_ok) {
      if (ig_open && ig_refresh_until && now_ms() < ig_refresh_until) {   /* new save picture */
        time_t before = ig_thumb_t; int bs = ig_thumb_slot;
        ig_thumb_refresh();
        if (ig_thumb_t != before || ig_thumb_slot != bs) dirty = 1;
      } else ig_refresh_until = 0;
      int moving = ig_step() | hud_step() | (hm_mode ? hm_step() : 0);
      if (hud_until && (int)(hud_until - now_ms()) <= 0 && a_hud <= 0) hud_until = 0;
      Uint32 sec = now / 1000;
      if (ig_msg_at && now_ms() - ig_msg_at < 2000) moving = 1;
      if (moving || dirty || (ig_open && sec != drawn_sec) || (!shown && (ig_open || a_hud > 0))) {
        drawn_sec = sec;
        if (!ig_open && a_ig <= 0.002f && a_hud <= 0) { a_ig = 0; if (shown) ovl_publish(0); shown = 0; }
        else { ovl_draw(); ovl_publish(1); shown = 1; }
      }
    }
    if (limit >= 0) {
      int left = limit - (int)((now - t0) / 1000);
      if (left <= 300 && left > 60 && warned < 1) { notice(s, HUD_TIME, "5 minutes of play left today", 5000); warned = 1; }
      if (left <= 60 && left > 0 && warned < 2) { notice(s, HUD_TIME, "1 minute of play left", 6000); warned = 2; }
      if (left <= 0 && warned < 3) {
        if (ig_open) ig_close(s, NULL);
        notice(s, HUD_TIME, "Time's up for today. Saving\xE2\x80\xA6", 4000);
        ra_later(2500, "QUIT"); warned = 3;
      }
    }
  }
  return 0;
}

#ifdef PREVIEW
/* --gmenu-shot [game picture]: render the in-game menu through the real overlay path
 * (software renderer, premultiplied) and composite it over a game picture */
static void ig_shot(SDL_Surface *bg, const char *name) {
  SDL_Surface *o = SDL_CreateRGBSurfaceWithFormat(0, LW, LH, 32, SDL_PIXELFORMAT_ABGR8888);
  Uint8 *d = o->pixels, *src = ovl_s->pixels, *b = bg ? bg->pixels : NULL;
  for (int i = 0; i < LW * LH; i++) {
    int al = src[4 * i + 3];
    for (int c = 0; c < 3; c++) {
      int under = b ? b[4 * i + c] : 40 + (i % LW) / 8;
      d[4 * i + c] = (Uint8)SDL_min(255, src[4 * i + c] + under * (255 - al) / 255);
    }
    d[4 * i + 3] = 255;
  }
  char p[400]; snprintf(p, sizeof p, "%s/%s.png", getenv("XUMM_SHOTS") ? getenv("XUMM_SHOTS") : ".", name);
  if (IMG_SavePNG(o, p)) fprintf(stderr, "shot %s: %s\n", p, SDL_GetError()); else fprintf(stderr, "shot %s\n", p);
  SDL_FreeSurface(o);
}
static SDL_Surface *ig_rec_bg;
static void ig_rec(void) {
  const char *dir = getenv("XUMM_REC");
  if (!dir || rec_frame++ % 3) return;
  ovl_draw();
  SDL_Surface *o = SDL_CreateRGBSurfaceWithFormat(0, LW, LH, 32, SDL_PIXELFORMAT_ABGR8888);
  Uint8 *d = o->pixels, *src = ovl_s->pixels, *b = ig_rec_bg ? ig_rec_bg->pixels : NULL;
  for (int i = 0; i < LW * LH; i++) {
    int al = src[4 * i + 3];
    for (int c = 0; c < 3; c++) d[4 * i + c] = (Uint8)SDL_min(255, src[4 * i + c] + (b ? b[4 * i + c] : 40) * (255 - al) / 255);
    d[4 * i + 3] = 255;
  }
  char p[400]; snprintf(p, sizeof p, "%s/f%05d.bmp", dir, rec_n++);
  SDL_SaveBMP(o, p);
  SDL_FreeSurface(o);
}
static void ig_frames(int n) { for (int f = 0; f < n; f++) { vclock += 16; ig_step(); hud_step(); ig_rec(); } }
static int gmenu_preview(const char *bgpath) {
  if (ig_render_init()) { fprintf(stderr, "init: %s\n", SDL_GetError()); return 1; }
  SDL_Surface *bg = NULL;
  if (bgpath) {
    SDL_Surface *raw = IMG_Load(bgpath);
    if (raw) {
      bg = SDL_CreateRGBSurfaceWithFormat(0, LW, LH, 32, SDL_PIXELFORMAT_ABGR8888);
      SDL_BlitScaled(raw, NULL, bg, NULL); SDL_FreeSurface(raw);
      ig_rec_bg = bg;
    }
  }
  snprintf(ig_title, sizeof ig_title, "%s", getenv("XUMM_GTITLE") ? getenv("XUMM_GTITLE") : "Dino Dash");
  snprintf(ig_sys, sizeof ig_sys, "SNES");
  snprintf(ig_state, sizeof ig_state, "%s", getenv("XUMM_GSTATE") ? getenv("XUMM_GSTATE") : "/nonexistent.state");
  ig_discs = getenv("XUMM_GDISC") != NULL;
  sp_last = getenv("XUMM_GSPEED") ? atof(getenv("XUMM_GSPEED")) : -1;
  ig_nostate = getenv("XUMM_GNOSTATE") != NULL;
  if (getenv("XUMM_GSYS")) snprintf(ig_sys, sizeof ig_sys, "%s", getenv("XUMM_GSYS"));
  ig_rows();
  ig_ovl_ok = 1;
  ig_open = 1; ig_thumb_refresh();
  dt = 1 / 60.0f;
  ig_frames(7); ovl_draw(); ig_shot(bg, "gmenu_opening");
  ig_frames(60); ovl_draw(); ig_shot(bg, "gmenu");
  ig_sel = 1; ig_frames(30);                                       /* Save */
  ig_say("Saved", 1); vclock += 400;
  ovl_draw(); ig_shot(bg, "gmenu_saved");
  ig_msg_at = 0; ig_slot = 1; ig_thumb_refresh(); ig_sel = 2; ig_frames(30);   /* Load, empty slot 2 */
  ovl_draw(); ig_shot(bg, "gmenu_slot2");
  ig_slot = 0; ig_thumb_refresh(); ig_ff = 1; ig_sel = ig_nrow - 3; ig_frames(40);   /* Brightness */
  ovl_draw(); ig_shot(bg, "gmenu_bright");
  ig_sel = ig_nrow - 2; ig_confirm = IG_RESTART; ig_frames(30);
  ovl_draw(); ig_shot(bg, "gmenu_restart");
  if (getenv("XUMM_GCHEATS")) {                      /* the Cheats row and its sheet */
    ig_confirm = -1; ncand = 0; ccand = -1;
    cheat_load(getenv("XUMM_GCHEATS")); ig_cheat_ok = ncheats > 0; ig_rows();
    for (int r = 0; r < ig_nrow; r++) if (ig_row[r] == IG_CHEATS) ig_sel = r;
    ig_frames(30); ovl_draw(); ig_shot(bg, "gmenu_cheatrow");
    ig_activate(-1); csel = 2; cheats[1].on = 1; cdirty = 1; cheat_sync_required();
    ig_frames(40); ovl_draw(); ig_shot(bg, "gmenu_cheats");
    ig_cv = 0; cdirty = 0;
  }
  ig_open = 0; ig_frames(40);                                      /* closed: notices only */
  hud_show(HUD_VOL, 65, "Volume", 1500); ig_frames(30);
  ovl_draw(); ig_shot(bg, "hud_volume");
  hud_show(HUD_TIME, 0, "5 minutes of play left today", 5000); ig_frames(30);
  ovl_draw(); ig_shot(bg, "hud_time");
  hud_show(HUD_BATT, 9, "Battery low - plug in soon", 5000); ig_frames(30);
  ovl_draw(); ig_shot(bg, "hud_battery");
  if (getenv("XUMM_GHOME")) {                         /* Home over the game (hold G) */
    snprintf(ig_path, sizeof ig_path, "%s", getenv("XUMM_GHOME"));
    hud_until = 0; a_hud = 0;
    hm_mode = 1; hm_load(); ig_open = 1; a_ig = 0;
    for (int f = 0; f < 50; f++) { vclock += 16; ig_step(); hm_step(); }
    ovl_draw(); ig_shot(bg, "ghome");
    hm_sel = 1; for (int f = 0; f < 30; f++) { vclock += 16; ig_step(); hm_step(); }
    ovl_draw(); ig_shot(bg, "ghome_other");
    hm_row = 1; for (int f = 0; f < 30; f++) { vclock += 16; ig_step(); hm_step(); }
    ovl_draw(); ig_shot(bg, "ghome_close");
  }
  return 0;
}
#endif

/* --powerd: always running (started by startup.sh), in Home and in games.
 *   power tap      -> sleep: sync, backlight off, suspend ("mem" = the kernel's
 *                     default mem_sleep mode); falls back to screen-off if suspend fails
 *   power hold 3 s -> save the running game, sync, clean power off
 *   volume +/-     -> mixer +/-5 %, stored in settings.txt (Home shows an indicator)
 * Every key from a non-gamepad device is logged with its device name, so unknown
 * buttons (e.g. "reset") show up in xumm/logs/powerd.log. */
static char inname[MAXIN][64];
static int proc_pid(const char *name) {              /* 0 = not running */
  DIR *d = opendir("/proc"); struct dirent *e; int found = 0;
  size_t n = strlen(name);
  while (!found && d && (e = readdir(d))) {
    if (!isdigit((unsigned char)e->d_name[0])) continue;
    char p[300], comm[64] = ""; snprintf(p, sizeof p, "/proc/%s/comm", e->d_name);
    FILE *f = fopen(p, "r");
    if (f) { if (fgets(comm, sizeof comm, f) && !strncmp(comm, name, n)) found = atoi(e->d_name); fclose(f); }
  }
  if (d) closedir(d);
  return found;
}
static int retroarch_pid(void) { return proc_pid("retroarch"); }
static int retroarch_running(void) { return retroarch_pid() != 0; }
/* standalone emulators (DS: DSperate) save their resume state when sent SIGTERM */
static int sa_pid(void) { int p = proc_pid("dsperate"); return p ? p : proc_pid("ppsspp-sa"); }
static void sa_quit_saved(const char *why) {
  int pid = sa_pid();
  if (!pid) return;
  fprintf(stderr, "%s: emulator saves its resume point and quits\n", why);
  kill(pid, SIGTERM);
  for (int i = 0; i < 150 && sa_pid(); i++) usleep(100000);   /* (writes the state + picture) */
}
/* --splash <logo.bmp>: put the boot logo back on the screen as soon as the kernel's display
 * driver has taken over (startup.sh), so power-on goes bootloader logo -> the same logo ->
 * Home (whose first frame is that logo again, lifting away) instead of logo -> black.
 * The bootloader's 24-bit bottom-up BMP, written straight into /dev/fb0 when the sizes match. */
#include <linux/fb.h>
static int splash_fb(const char *bmp) {
  FILE *f = fopen(bmp, "rb");
  if (!f) return 1;
  unsigned char h[54];
  if (fread(h, 1, 54, f) != 54 || h[0] != 'B' || h[1] != 'M') { fclose(f); return 1; }
  int off = h[10] | h[11] << 8 | h[12] << 16 | h[13] << 24;
  int w = h[18] | h[19] << 8 | h[20] << 16 | h[21] << 24, hh = h[22] | h[23] << 8 | h[24] << 16 | h[25] << 24;
  int bpp = h[28] | h[29] << 8, bottom_up = hh > 0;
  if (hh < 0) hh = -hh;
  int fd = open("/dev/fb0", O_RDWR);
  struct fb_var_screeninfo vi; struct fb_fix_screeninfo fi;
  if (fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, &vi) || ioctl(fd, FBIOGET_FSCREENINFO, &fi) ||
      bpp != 24 || (int)vi.xres != w || (int)vi.yres != hh || vi.bits_per_pixel != 32) {
    if (fd >= 0) close(fd);
    fclose(f); return 1;
  }
  int row = (w * 3 + 3) & ~3;
  unsigned char *src = malloc((size_t)row * hh);
  uint32_t *line = malloc((size_t)w * 4);
  int ok = src && line && fseek(f, off, SEEK_SET) == 0 && fread(src, (size_t)row, (size_t)hh, f) == (size_t)hh;
  fclose(f);
  for (int y = 0; ok && y < hh; y++) {
    const unsigned char *s = src + (size_t)(bottom_up ? hh - 1 - y : y) * row;
    for (int x = 0; x < w; x++) line[x] = 0xFF000000u | s[3 * x + 2] << 16 | s[3 * x + 1] << 8 | s[3 * x];
    off_t at = (off_t)(y + vi.yoffset) * fi.line_length + (off_t)vi.xoffset * 4;
    if (pwrite(fd, line, (size_t)w * 4, at) != (ssize_t)w * 4) ok = 0;
  }
  free(src); free(line); close(fd);
  return ok ? 0 : 1;
}
/* --gwatch-sa [seconds left]: beside a standalone emulator (DSperate). A G tap is the
 * emulator's own (its pause menu: G is its "guide" hotkey button); G held = save the
 * resume point and go Home, like everywhere else in Mochi; the kids time limit ends
 * the game the same way. */
static volatile sig_atomic_t gws_quit;
static void gws_term(int sig) { (void)sig; gws_quit = 1; }
static int gwatch_sa(int limit) {
  open_inputs();
  struct sigaction sa = {0};                         /* session.sh stops us with SIGTERM */
  sa.sa_handler = gws_term;
  sigaction(SIGTERM, &sa, NULL);
  struct pollfd p[MAXIN];
  for (int i = 0; i < nin; i++) { p[i].fd = infd[i]; p[i].events = POLLIN; }
  Uint32 t0 = mono_ms(), down_at = 0;
  int down = 0, fired = 0, done = 0;
  fprintf(stderr, "standalone emulator; time limit: %d s\n", limit);
  while (!gws_quit && !done) {
    poll(p, (nfds_t)nin, 100);
    Uint32 now = mono_ms();
    for (int i = 0; i < nin; i++) {
      struct input_event ev;
      while (read(infd[i], &ev, sizeof ev) == sizeof ev) {
        if (ev.type != EV_KEY || ev.code != BTN_TRIGGER_HAPPY1) continue;
        if (ev.value == 1) { down = 1; fired = 0; down_at = now; }
        else if (ev.value == 0) { down = 0; }
      }
    }
    if (down && !fired && now - down_at >= 800) { fired = 1; sa_quit_saved("G held"); done = 1; }
    if (limit >= 0 && (int)((now - t0) / 1000) >= limit) { sa_quit_saved("time's up"); done = 1; }
  }
  return 0;
}
static int bl_saved[4], bl_n;
static void backlight_off(int off) {
  DIR *d = opendir("/sys/class/backlight"); struct dirent *e; int i = 0;
  while (d && (e = readdir(d)) && i < 4) {
    if (e->d_name[0] == '.') continue;
    char p[300]; snprintf(p, sizeof p, "/sys/class/backlight/%s/brightness", e->d_name);
    FILE *f;
    if (off) { f = fopen(p, "r"); if (f) { if (fscanf(f, "%d", &bl_saved[i]) != 1) bl_saved[i] = 100; fclose(f); } }
    f = fopen(p, "w");
    if (f) { fprintf(f, "%d", off ? 0 : bl_saved[i]); fclose(f); }
    i++;
  }
  if (off) bl_n = i;
  if (d) closedir(d);
}
static void drain_inputs(void) {
  struct input_event ev;
  for (int i = 0; i < nin; i++) while (read(infd[i], &ev, sizeof ev) == sizeof ev) { }
}
static int write_sys(const char *path, const char *v) {
  int fd = open(path, O_WRONLY);
  if (fd < 0) return -1;
  int ok = write(fd, v, strlen(v)) == (ssize_t)strlen(v);
  close(fd);
  return ok ? 0 : -1;
}
/* every line goes straight to the card (fsync): if the console hangs or loses power, the
 * log still shows the last thing that happened */
static void log_ts(const char *what) {
  time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
  fprintf(stderr, "[%02d:%02d:%02d] %s\n", tm.tm_hour, tm.tm_min, tm.tm_sec, what);
  fflush(stderr); fsync(2);
}
/* all CPU policies / devfreq devices to one governor; NULL restores what was there */
static char gov_saved[8][32], dgov_saved[8][32];
static void set_governors(const char *cpu, const char *dev) {
  char p[300];
  for (int i = 0; i < 8; i++) {
    snprintf(p, sizeof p, "/sys/devices/system/cpu/cpufreq/policy%d/scaling_governor", i);
    FILE *f = fopen(p, "r");
    if (!f) continue;
    if (cpu && !gov_saved[i][0] && fgets(gov_saved[i], sizeof gov_saved[i], f)) gov_saved[i][strcspn(gov_saved[i], "\n")] = 0;
    fclose(f);
    write_sys(p, cpu ? cpu : gov_saved[i]);
    if (!cpu) gov_saved[i][0] = 0;
  }
  DIR *d = opendir("/sys/class/devfreq"); struct dirent *e; int k = 0;
  while (d && (e = readdir(d)) && k < 8) {
    if (e->d_name[0] == '.') continue;
    snprintf(p, sizeof p, "/sys/class/devfreq/%s/governor", e->d_name);
    FILE *f = fopen(p, "r");
    if (!f) continue;
    if (dev && !dgov_saved[k][0] && fgets(dgov_saved[k], sizeof dgov_saved[k], f)) dgov_saved[k][strcspn(dgov_saved[k], "\n")] = 0;
    fclose(f);
    write_sys(p, dev ? dev : dgov_saved[k]);
    if (!dev) dgov_saved[k][0] = 0;
    k++;
  }
  if (d) closedir(d);
}
static void wait_power_press(void) {
  for (;;) {
    struct pollfd p[MAXIN];
    for (int i = 0; i < nin; i++) { p[i].fd = infd[i]; p[i].events = POLLIN; }
    poll(p, nin, -1);
    struct input_event ev; int woke = 0;
    for (int i = 0; i < nin; i++)
      while (read(infd[i], &ev, sizeof ev) == sizeof ev)
        if (ev.type == EV_KEY && ev.code == KEY_POWER && ev.value == 1) woke = 1;
    if (woke) return;
  }
}
/* Sleep. Light (default): game saved + paused, screen off, CPU/GPU at their lowest clocks,
 * audio muted; the next power press wakes it instantly. Deep (Settings, beta): the same,
 * then a real suspend (s2idle, the mode that wakes on the power-key interrupt); if the
 * kernel refuses, light sleep takes over. */
static void go_sleep(int s) {
  int game = retroarch_pid(), stopped = 0;
  int sa = game ? 0 : sa_pid();                       /* a standalone emulator (DS) */
  int music = !game && !sa && !access("/tmp/mochi-music-playing", F_OK);   /* Home playing music: keep it on */
  settings_load();
  log_ts(game ? "sleep: saving + freezing the game" : "sleep");
  FILE *sf = fopen("/tmp/xumm-sleeping", "w"); if (sf) fclose(sf);   /* Home idles meanwhile */
  if (game) {
    /* the resume point (not the player's quick save) - wait until RetroArch says it's
     * written (big PSP states take seconds) - then freeze RetroArch outright. A pause
     * command could get lost while it was busy saving, leaving the game running with the
     * screen off; a stopped process can't run, play sound or use the CPU. */
    char st[128];
    if (ra_query(s, "MOCHI_SAVE_SLOT -1", st, sizeof st, 10000)) log_ts("sleep: no save reply (saving anyway)");
    stopped = kill(game, SIGSTOP) == 0;
    if (!stopped) log_ts("sleep: couldn't freeze RetroArch");
  } else if (sa) {
    /* DSperate (Mochi patch) answers the same save command; then freeze it */
    char st[128];
    log_ts("sleep: saving + freezing the DS emulator");
    if (ra_query(s, "MOCHI_SAVE_SLOT -1", st, sizeof st, 10000))   /* (DSperate / PPSSPP: Mochi patches) */
      log_ts("sleep: no save reply (freezing anyway)");
    game = sa;
    stopped = kill(game, SIGSTOP) == 0;
  }
  sync();
  backlight_off(1);
  if (!music && system("amixer -q sset Master mute 2>/dev/null")) { /* no Master: nothing to mute */ }
  set_governors("powersave", "powersave");
  int deep_ok = 0;
  if (set_sleep && !music) {                         /* (suspend would stop the music) */
    write_sys("/sys/power/mem_sleep", "s2idle");
    log_ts("deep sleep: suspending (s2idle)");
    deep_ok = write_sys("/sys/power/state", "mem") == 0;
    if (!deep_ok) { char m[120]; snprintf(m, sizeof m, "suspend refused (%s), light sleep", strerror(errno)); log_ts(m); }
  }
  if (!deep_ok) wait_power_press();
  set_governors(NULL, NULL);
  if (!music && system("amixer -q sset Master unmute 2>/dev/null")) { }
  backlight_off(0);
  if (stopped) kill(game, SIGCONT);                  /* the game carries on exactly where it was */
  log_ts("awake");
  usleep(300000);
  drain_inputs();                            /* the wake press must not trigger another sleep */
  unlink("/tmp/xumm-sleeping");
}
/* a notice over the running game: gwatch shows it as a Mochi pill (it watches
 * /tmp/mochi-hud); without its overlay, RetroArch's own message line */
static void game_notice(int s, const char *kind, int val, const char *msg) {
  if (!retroarch_running() && !sa_pid()) return;
  if (access("/tmp/mochi-overlay", F_OK) == 0) {
    FILE *f = fopen("/tmp/mochi-hud.new", "w");
    if (!f) return;
    fprintf(f, "%s %d %s\n", kind, val, msg);
    fclose(f);
    rename("/tmp/mochi-hud.new", "/tmp/mochi-hud");
  } else if (*msg) {
    char c[160]; snprintf(c, sizeof c, "SHOW_MSG %s", msg); ra_cmd(s, c);
  }
}
/* battery: warn at 10 %, save and power off at 3 % (only when not charging) */
static void go_poweroff(int s);
static void battery_check(int s) {
  static int warned;
  int chg, pct = battery_pct(&chg);
  if (pct < 0 || chg) { if (chg) warned = 0; return; }
  if (pct <= 10 && !warned) {
    char m[64]; snprintf(m, sizeof m, "battery %d%%: warning", pct); log_ts(m);
    game_notice(s, "batt", pct, "Battery low - plug in soon");
    warned = 1;
  }
  if (pct <= 3) {
    if (retroarch_running()) { game_notice(s, "batt", pct, "Battery empty - saving and turning off"); sleep(3); }
    log_ts("battery empty");
    go_poweroff(s);
  }
}
static void go_poweroff(int s) {
  log_ts("power hold: saving and powering off");
  backlight_off(1);
  if (retroarch_running()) {
    /* save the resume point (confirmed), then quit; wait for RetroArch to finish */
    char r[96];
    if (ra_query(s, "MOCHI_SAVE_SLOT -1", r, sizeof r, 10000)) log_ts("power off: no save reply");
    ra_cmd(s, "QUIT");
    for (int i = 0; i < 120 && retroarch_running(); i++) usleep(100000);
  }
  if (sa_pid()) {                                      /* DS / PSP: the resume point, confirmed */
    char r[96];
    if (ra_query(s, "MOCHI_SAVE_SLOT -1", r, sizeof r, 10000)) log_ts("power off: no save reply");
  }
  sa_quit_saved("power off");                          /* then SIGTERM: quits cleanly */
  sync();
  if (system("poweroff")) { /* busybox poweroff signals init; nothing to do on failure */ }
  for (;;) pause();
}
static void volume_step(int s, int d) {
  settings_load();
  set_volume = SDL_clamp(set_volume + d * 5, 0, 100);
  if (set_kids && set_volcap && set_volume > set_volcap) set_volume = set_volcap;   /* the kids' cap */
  apply_volume();
  settings_save();
  game_notice(s, "vol", set_volume, "");           /* in a game: the volume pill */
}
/* Auto sleep: "idle" = no button and no real stick movement (analog noise around the
 * centre doesn't count). 30 s before it sleeps the screen dims; any press brings it back. */
static struct input_absinfo abs_i[MAXIN][ABS_CNT];
static unsigned char abs_k[MAXIN][ABS_CNT];             /* 0 = not asked yet, 1 = known, 2 = none */
static int abs_prev[MAXIN][ABS_CNT];
static int input_active(int i, const struct input_event *ev) {
  if (ev->type == EV_KEY) return 1;
  if (ev->type != EV_ABS || ev->code >= ABS_CNT) return 0;
  int c = ev->code;
  if (!abs_k[i][c]) {
    abs_k[i][c] = ioctl(infd[i], EVIOCGABS(c), &abs_i[i][c]) == 0 ? 1 : 2;
    abs_prev[i][c] = abs_i[i][c].value;
  }
  if (abs_k[i][c] != 1) return 0;
  const struct input_absinfo *a = &abs_i[i][c];
  long range = (long)a->maximum - a->minimum, mid = ((long)a->maximum + a->minimum) / 2;
  long jump = labs((long)ev->value - abs_prev[i][c]);
  abs_prev[i][c] = ev->value;
  return range > 0 && (labs((long)ev->value - mid) * 3 > range || jump * 4 > range);   /* pushed / flicked */
}
static int dim_saved[4], dim_n, dimmed;
static void backlight_dim(int on) {
  DIR *d = opendir("/sys/class/backlight"); struct dirent *e; int i = 0;
  while (d && (e = readdir(d)) && i < 4) {
    if (e->d_name[0] == '.') continue;
    char p[300]; snprintf(p, sizeof p, "/sys/class/backlight/%s/brightness", e->d_name);
    FILE *f;
    if (on) { f = fopen(p, "r"); if (f) { if (fscanf(f, "%d", &dim_saved[i]) != 1) dim_saved[i] = -1; fclose(f); } }
    if (on ? dim_saved[i] > 0 : i < dim_n && dim_saved[i] > 0) {
      f = fopen(p, "w");
      if (f) { fprintf(f, "%d", on ? (dim_saved[i] / 5 > 0 ? dim_saved[i] / 5 : 1) : dim_saved[i]); fclose(f); }
    }
    i++;
  }
  if (on) dim_n = i;
  if (d) closedir(d);
  dimmed = on;
}
static int powerd(void) {
  open_inputs();
  settings_load();
  int s = socket(AF_INET, SOCK_DGRAM, 0);
  for (int i = 0; i < nin; i++) {
    ioctl(infd[i], EVIOCGNAME(sizeof inname[i] - 1), inname[i]);
    char m[128]; snprintf(m, sizeof m, "input %d: %s", i, inname[i]); log_ts(m);
  }
  FILE *ms = fopen("/sys/power/mem_sleep", "r");
  char modes[128] = "?";
  if (ms) { if (!fgets(modes, sizeof modes, ms)) modes[0] = 0; fclose(ms); modes[strcspn(modes, "\n")] = 0; }
  char m[200]; snprintf(m, sizeof m, "mem_sleep modes: %s", modes); log_ts(m);
  struct pollfd p[MAXIN];
  for (int i = 0; i < nin; i++) { p[i].fd = infd[i]; p[i].events = POLLIN; }
  Uint32 down_at = 0, batt_at = 0, last_act = mono_ms(); int down = 0, logged = 0;
  for (;;) {
    poll(p, nin, down ? 100 : dimmed ? 1000 : 5000);
    Uint32 now = mono_ms();
    if (now - batt_at >= 30000) { batt_at = now; battery_check(s); settings_load(); }   /* (auto-sleep time) */
    int sleep_now = 0, act = 0;
    for (int i = 0; i < nin; i++) {
      struct input_event ev;
      while (read(infd[i], &ev, sizeof ev) == sizeof ev) {
        act |= input_active(i, &ev);
        if (ev.type != EV_KEY) continue;
        if (infd[i] != padfd && logged < 500) {
          snprintf(m, sizeof m, "key %#x (%d) value %d from \"%s\"", ev.code, ev.code, ev.value, inname[i]);
          log_ts(m); logged++;
        }
        if (ev.code == KEY_POWER) {
          if (ev.value == 1) { down = 1; down_at = now; }
          else if (ev.value == 0 && down) { down = 0; if (now - down_at < 1500) sleep_now = 1; }
        } else if ((ev.code == KEY_VOLUMEUP || ev.code == KEY_VOLUMEDOWN) && ev.value) {
          volume_step(s, ev.code == KEY_VOLUMEUP ? 1 : -1);
        }
      }
    }
    if (down && now - down_at >= 3000) go_poweroff(s);
    /* auto sleep (not while the Add games page / cover download / sign-in is busy) */
    if (act || !access("/tmp/xumm-keepawake", F_OK) || !access("/tmp/xumm-sleeping", F_OK)) last_act = now;
    if (act && dimmed) backlight_dim(0);
    if (set_asleep > 0 && !down && !sleep_now) {
      Uint32 lim = (Uint32)set_asleep * 60000u, idle = now - last_act;
      if (idle >= lim) {
        if (dimmed) backlight_dim(0);                 /* go_sleep must save the real brightness */
        snprintf(m, sizeof m, "auto sleep after %d min without input", set_asleep); log_ts(m);
        sleep_now = 1;
      } else if (idle + 30000 >= lim && !dimmed) backlight_dim(1);
    } else if (dimmed && !sleep_now) backlight_dim(0);
    if (sleep_now) {
      if (dimmed) backlight_dim(0);
      go_sleep(s);
      last_act = mono_ms();
    }
  }
  return 0;
}

/* ---------------------------------------------------------------- main */
#include <linux/fs.h>
#include <linux/blkpg.h>
/* --expand <disk>: the boot card's unused space becomes a games area. A Mochi card is
 * FAT32 (partition 1) + the system (partition 2, 0x83) and nothing after it; on a card
 * bigger than the image, partition 3 (exFAT, formatted by startup.sh) is added from the
 * end of a 512 MiB system area (room for later, bigger systems) to the end of the card.
 * Nothing else is written.
 * Exit: 0 = added and the kernel knows it, 3 = added but needs a restart to show up,
 * 2 = nothing to do (not a Mochi card, already used, or under 1 GiB free), 1 = error. */
static unsigned rd32(const unsigned char *b) { return b[0] | b[1] << 8 | b[2] << 16 | (unsigned)b[3] << 24; }
static void wr32(unsigned char *b, unsigned v) { b[0] = v; b[1] = v >> 8; b[2] = v >> 16; b[3] = v >> 24; }
static int expand_card(const char *disk) {
  int fd = open(disk, O_RDWR | O_SYNC);
  if (fd < 0) { perror("expand: open"); return 1; }
  unsigned char mbr[512];
  unsigned long long bytes = 0;
  struct stat fst;                                         /* (an image file, for testing) */
  if (ioctl(fd, BLKGETSIZE64, &bytes) && !fstat(fd, &fst) && S_ISREG(fst.st_mode)) bytes = (unsigned long long)fst.st_size;
  if (pread(fd, mbr, 512, 0) != 512 || !bytes) { perror("expand: read"); close(fd); return 1; }
  if (mbr[510] != 0x55 || mbr[511] != 0xAA) { fprintf(stderr, "expand: no partition table\n"); close(fd); return 2; }
  unsigned char *e = mbr + 446;
  unsigned t1 = e[4], t2 = e[16 + 4], t3 = e[32 + 4], t4 = e[48 + 4];
  unsigned long long s1 = rd32(e + 8), n1 = rd32(e + 12), s2 = rd32(e + 16 + 8), n2 = rd32(e + 16 + 12);
  if (!(t1 == 0x0B || t1 == 0x0C) || t2 != 0x83 || t3 || t4 || !n1 || !n2 || s2 < s1 + n1) {
    fprintf(stderr, "expand: not a fresh Mochi card (types %02x %02x %02x %02x)\n", t1, t2, t3, t4);
    close(fd); return 2;
  }
  /* the system area (512 MiB from the end of partition 1: two 256 MiB slots, so an update
   * can be written beside the running system, see --slots) stays free */
  unsigned long long base = (s1 + n1 + 2047) / 2048 * 2048;
  unsigned long long sysend = s2 + n2 > base + 1048576ULL ? s2 + n2 : base + 1048576ULL;
  unsigned long long total = bytes / 512, start = (sysend + 8191) / 8192 * 8192;
  if (total > 0xFFFFFFFFULL) total = 0xFFFFFFFFULL;        /* the MBR's limit: 2 TiB */
  if (total <= start || total - start < 2097152ULL) {       /* under 1 GiB left */
    fprintf(stderr, "expand: %llu MiB free after the system: nothing to do\n", total > start ? (total - start) / 2048 : 0);
    close(fd); return 2;
  }
  unsigned long long size = (total - start) / 8192 * 8192;
  unsigned char *p3 = e + 32;
  memset(p3, 0, 16);
  p3[1] = 0xFE; p3[2] = 0xFF; p3[3] = 0xFF;                 /* CHS: "use the LBA" */
  p3[4] = 0x07;                                             /* exFAT */
  p3[5] = 0xFE; p3[6] = 0xFF; p3[7] = 0xFF;
  wr32(p3 + 8, (unsigned)start); wr32(p3 + 12, (unsigned)size);
  if (pwrite(fd, mbr, 512, 0) != 512 || fsync(fd)) { perror("expand: write"); close(fd); return 1; }
  fprintf(stderr, "expand: partition 3 at sector %llu, %llu MiB\n", start, size / 2048);
  struct blkpg_partition bp = {0};
  bp.start = (long long)start * 512; bp.length = (long long)size * 512; bp.pno = 3;
  struct blkpg_ioctl_arg ba = {0};
  ba.op = BLKPG_ADD_PARTITION; ba.datalen = sizeof bp; ba.data = &bp;
  int r = ioctl(fd, BLKPG, &ba) ? 3 : 0;
  if (r) perror("expand: tell the kernel (a restart will)");
  close(fd);
  return r;
}
/* Updates (update.sh): the system area after partition 1 holds two 256 MiB slots, A and B.
 * Partition 2 is whichever the running system is in; an update is written to the other one,
 * checked, and partition 2 is then pointed at it (--slot-set), so the running system is
 * never overwritten.
 * --slots <disk>: prints "<p2 start> <p2 sectors> <slot A> <slot B> <limit>" (sectors),
 *   limit = where the next partition (the games area) or the card ends
 * --slot-set <disk> <start> <sectors>: partition 2 = that slot (A or B only, inside the
 *   limit, nothing else on the card touched). Exit 0 = done. */
#define SLOT_SECTORS 524288ULL                         /* 256 MiB */
static int slot_read(const char *disk, int fd, unsigned char *mbr, unsigned long long *a,
                     unsigned long long *limit) {
  unsigned long long bytes = 0; struct stat fst;
  if (ioctl(fd, BLKGETSIZE64, &bytes) && !fstat(fd, &fst) && S_ISREG(fst.st_mode)) bytes = (unsigned long long)fst.st_size;
  if (pread(fd, mbr, 512, 0) != 512 || !bytes || mbr[510] != 0x55 || mbr[511] != 0xAA) {
    fprintf(stderr, "slots: %s: no partition table\n", disk); return 0;
  }
  unsigned char *e = mbr + 446;
  if (!(e[4] == 0x0B || e[4] == 0x0C) || e[16 + 4] != 0x83) { fprintf(stderr, "slots: not a Mochi card\n"); return 0; }
  *a = (rd32(e + 8) + rd32(e + 12) + 2047ULL) / 2048 * 2048;
  *limit = bytes / 512;
  for (int i = 2; i < 4; i++)                          /* the games area (or anything else) */
    if (e[16 * i + 4] && rd32(e + 16 * i + 8) >= *a && rd32(e + 16 * i + 8) < *limit) *limit = rd32(e + 16 * i + 8);
  return 1;
}
static int slots_print(const char *disk) {
  int fd = open(disk, O_RDONLY);
  if (fd < 0) { perror("slots: open"); return 1; }
  unsigned char mbr[512]; unsigned long long a, limit;
  int ok = slot_read(disk, fd, mbr, &a, &limit);
  close(fd);
  if (!ok) return 1;
  printf("%u %u %llu %llu %llu\n", rd32(mbr + 446 + 16 + 8), rd32(mbr + 446 + 16 + 12), a, a + SLOT_SECTORS, limit);
  return 0;
}
static int slot_set(const char *disk, const char *st, const char *nst) {
  int fd = open(disk, O_RDWR | O_SYNC);
  if (fd < 0) { perror("slot-set: open"); return 1; }
  unsigned char mbr[512]; unsigned long long a, limit;
  unsigned long long start = strtoull(st, NULL, 10), n = strtoull(nst, NULL, 10);
  if (!slot_read(disk, fd, mbr, &a, &limit) || (start != a && start != a + SLOT_SECTORS) ||
      !n || n > SLOT_SECTORS || start + n > limit) {
    fprintf(stderr, "slot-set: refused (%llu + %llu, slots %llu / %llu, limit %llu)\n", start, n, a, a + SLOT_SECTORS, limit);
    close(fd); return 1;
  }
  wr32(mbr + 446 + 16 + 8, (unsigned)start); wr32(mbr + 446 + 16 + 12, (unsigned)n);
  int ok = pwrite(fd, mbr, 512, 0) == 512 && !fsync(fd);
  close(fd);
  if (!ok) { perror("slot-set: write"); return 1; }
  fprintf(stderr, "slot-set: partition 2 = sector %llu, %llu sectors\n", start, n);
  return 0;
}
#include "webd.c"
static TTF_Font *font(const char *inter, const char *fallback, int size) {
  char p[300];
  snprintf(p, sizeof p, FONTDIR "/%s", inter);
  TTF_Font *f = TTF_OpenFont(p, size);
  if (!f) { snprintf(p, sizeof p, FONTDIR_FALLBACK "/%s", fallback); f = TTF_OpenFont(p, size); }
  if (f) TTF_SetFontHinting(f, TTF_HINTING_LIGHT);
  return f;
}
static int load_fonts(void) {
  fSmall = font("Inter-Medium.ttf", "DejaVuSans.ttf", 13);
  fBody = font("Inter-Medium.ttf", "DejaVuSans.ttf", 16);
  fBodyR = font("Inter-Regular.ttf", "DejaVuSans.ttf", 15);
  fTitle = font("Inter-SemiBold.ttf", "DejaVuSans-Bold.ttf", 20);
  fBig = font("Inter-Bold.ttf", "DejaVuSans-Bold.ttf", 26);
  fHuge = font("Inter-Bold.ttf", "DejaVuSans-Bold.ttf", 34);
  fTile = font("Inter-Bold.ttf", "DejaVuSans-Bold.ttf", 19);
  fTileS = font("Inter-SemiBold.ttf", "DejaVuSans-Bold.ttf", 14);
  fKey = font("Inter-Bold.ttf", "DejaVuSans-Bold.ttf", 11);
  if (!fSmall || !fBody || !fBodyR || !fTitle || !fBig || !fHuge || !fTile || !fTileS || !fKey) {
    fprintf(stderr, "font: %s\n", TTF_GetError()); return -1;
  }
  return 0;
}

#ifdef PREVIEW
/* key script: up down left right a b x l r start | unlock | wait | shot:NAME */
static int preview_key(const char *t) {
  static const struct { const char *n; int c; } K[] = {
    {"up", BTN_DPAD_UP}, {"down", BTN_DPAD_DOWN}, {"left", BTN_DPAD_LEFT}, {"right", BTN_DPAD_RIGHT},
    {"a", BTN_EAST}, {"b", BTN_SOUTH}, {"x", BTN_NORTH}, {"y", BTN_WEST}, {"l", BTN_TL}, {"r", BTN_TR},
    {"start", BTN_START},
  };
  for (size_t i = 0; i < sizeof K / sizeof K[0]; i++) if (!strcmp(t, K[i].n)) return K[i].c;
  return -1;
}
static void save_shot(SDL_Texture *canvas, const char *name) {
  SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, LW, LH, 32, SDL_PIXELFORMAT_ARGB8888);
  SDL_SetRenderTarget(R, canvas);
  SDL_RenderReadPixels(R, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
  char p[400]; snprintf(p, sizeof p, "%s/%s.png", getenv("XUMM_SHOTS") ? getenv("XUMM_SHOTS") : ".", name);
  if (IMG_SavePNG(s, p)) fprintf(stderr, "shot %s: %s\n", p, SDL_GetError());
  else fprintf(stderr, "shot %s\n", p);
  SDL_FreeSurface(s);
}
#endif

#ifndef PREVIEW
/* G + R on Home: the screen as it is now, into the Album (same folder as the in-game ones) */
static Uint32 shot_flash_at;
static void home_shot(SDL_Texture *canvas) {
  SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, LW, LH, 32, SDL_PIXELFORMAT_ARGB8888);
  if (!s) return;
  SDL_SetRenderTarget(R, canvas);
  int ok = SDL_RenderReadPixels(R, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) == 0;
  time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
  char p[300], tmp[310];
  mkdir(DATA "/screenshots", 0755);
  snprintf(p, sizeof p, DATA "/screenshots/Mochi-%02d%02d%02d-%02d%02d%02d.png", tm.tm_year % 100,
           tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
  snprintf(tmp, sizeof tmp, "%s.part", p);
  ok = ok && IMG_SavePNG(s, tmp) == 0 && rename(tmp, p) == 0;
  if (!ok) unlink(tmp);
  SDL_FreeSurface(s);
  if (ok) { shot_flash_at = now_ms() ? now_ms() : 1; play(S_SELECT); toast("Screenshot saved to Album"); }
  else { play(S_BUMP); toast("Couldn't save the screenshot"); }
}
static void keepawake_clear(void) { unlink("/tmp/xumm-keepawake"); }
#endif
int main(int argc, char **argv) {
  if (argc > 1 && !strcmp(argv[1], "--gwatch")) {
    setvbuf(stderr, NULL, _IOLBF, 0);
    return gwatch(argc > 2 ? atoi(argv[2]) : -1);
  }
  if (argc > 2 && !strcmp(argv[1], "--splash")) return splash_fb(argv[2]);
  if (argc > 1 && !strcmp(argv[1], "--gwatch-sa")) {
    setvbuf(stderr, NULL, _IOLBF, 0);
    return gwatch_sa(argc > 2 ? atoi(argv[2]) : -1);
  }
  if (argc > 2 && !strcmp(argv[1], "--expand")) return expand_card(argv[2]);
  if (argc > 2 && !strcmp(argv[1], "--slots")) return slots_print(argv[2]);
  if (argc > 4 && !strcmp(argv[1], "--slot-set")) return slot_set(argv[2], argv[3], argv[4]);
  if (argc > 1 && !strcmp(argv[1], "--powerd")) { setvbuf(stderr, NULL, _IOLBF, 0); return powerd(); }
  if (argc > 2 && !strcmp(argv[1], "--webd")) { setvbuf(stderr, NULL, _IOLBF, 0); return webd(argv[2]); }
  if (argc > 2 && !strcmp(argv[1], "--launch")) {   /* Home over a game picked another one */
    settings_load(); ra_load();
    FILE *rc = fopen("/tmp/retroarch.cfg", "r"); char l[256];   /* L2's index (rewind) */
    while (rc && fgets(l, sizeof l, rc)) {
      if (sscanf(l, "input_player1_l2_btn = \"%d\"", &ra_l2_btn) == 1) break;
      if (!strncmp(l, "input_player1_l2_axis = \"+4\"", 28)) ra_l2_axis = 1;
    }
    if (rc) fclose(rc);
    scan(GAMES1, 0); scan(GAMES2, 0); scan(GAMES3, 0); favs_load(); playtime_load();
    char m[160] = "That game isn't on the card any more";
    for (int g = 0; g < ngames; g++)
      if (!strcmp(games[g].path, argv[2])) { if (launch_write(g, m, sizeof m)) return 0; break; }
    FILE *t = fopen("/tmp/xumm-toast", "w"); if (t) { fprintf(t, "%s\n", m); fclose(t); }
    return 1;                                         /* session.sh shows Home instead */
  }
#ifdef PREVIEW
  if (argc > 1 && !strcmp(argv[1], "--gmenu-shot")) return gmenu_preview(argc > 2 ? argv[2] : NULL);
#else
  atexit(keepawake_clear);                 /* a game starting mid-download must still auto-sleep */
#endif
  int rot = 90;
  FILE *cl = fopen("/proc/cmdline", "r");
  if (cl) { char buf[1024]; if (fgets(buf, sizeof buf, cl)) { char *r = strstr(buf, "xumm.rot="); if (r) rot = atoi(r + 9); } fclose(cl); }
  mkdir(DATA, 0755); mkdir(DATA "/saves", 0755); mkdir(DATA "/states", 0755);
  mkdir(DATA "/screenshots", 0755);
  mkdir(DATA "/game-options", 0755);
  mkdir(DATA "/wallpapers", 0755);
  if (access(DATA "/wallpapers/README.txt", F_OK)) {        /* where pictures go, once */
    FILE *wr = fopen(DATA "/wallpapers/README.txt", "w");
    if (wr) {
      fputs("Put pictures here (PNG or JPG) to use them as the Home wallpaper:\r\n"
            "Settings > Wallpaper. Landscape pictures fit best (640 x 480 or larger);\r\n"
            "they fill the screen and get a soft wash in the theme's colour so text stays\r\n"
            "easy to read.\r\n", wr);
      fclose(wr);
    }
  }
  if (access(DATA "/game-options/README.txt", F_OK)) {      /* how to use it, once */
    FILE *rf = fopen(DATA "/game-options/README.txt", "w");
    if (rf) {
      fputs("Per-game emulator options (for people who like to tweak - Mochi's defaults are tuned already).\r\n"
            "\r\n"
            "The easy way: on a game press X > Emulator settings and pick with Left/Right. Mochi\r\n"
            "saves the choices here, in a file named after the game.\r\n"
            "\r\n"
            "By hand, for any option of the emulator: make a text file in this folder named after the game file without its extension,\r\n"
            "e.g. for games/psp/My Game.iso -> \"My Game.txt\", or after a system for all its games\r\n"
            "(psp.txt, n64.txt, ps1.txt, snes.txt, gba.txt, arcade.txt ...). One option per line:\r\n"
            "\r\n"
            "    ppsspp_skip_buffer_effects = enabled\r\n"
            "    ppsspp_frameskip = 2\r\n"
            "\r\n"
            "The game file wins over the system file; both win over Mochi's defaults. They apply\r\n"
            "the next time the game starts. Lines starting with # are ignored.\r\n"
            "\r\n"
            "Useful PSP options (PPSSPP):\r\n"
            "    ppsspp_frameskip = disabled | 1 | 2 | 3       frames the PSP may skip when slow (Mochi: 1)\r\n"
            "    ppsspp_auto_frameskip = enabled | disabled    skip only when needed (Mochi: enabled)\r\n"
            "    ppsspp_skip_buffer_effects = enabled          big speed-up; some games lose effects or draw nothing\r\n"
            "    ppsspp_lower_resolution_for_effects = Safe | Balanced | Aggressive\r\n"
            "    ppsspp_cpu_core = JIT | IR JIT                IR JIT if a game crashes (slower)\r\n"
            "    ppsspp_locked_cpu_speed = disabled | 222MHz   some games run better at a fixed PSP clock\r\n"
            "    ppsspp_spline_quality = Low | Medium | High\r\n"
            "    ppsspp_io_timing_method = Fast | Host | Simulate UMD delays   for games that hang while loading\r\n"
            "\r\n"
            "How fast each game ran is written to mochi/logs/speed.log after every game.\r\n", rf);
      fclose(rf);
    }
  }
  settings_load(); theme(); apply_brightness(); apply_volume();
  ra_load(); ver_load();
  srand((unsigned)time(NULL) ^ ((unsigned)getpid() << 8));   /* (Surprise me) */
  scan(GAMES1, 0); scan(GAMES2, 0); scan(GAMES3, 0);
  favs_load(); playtime_load(); hidden_load();
  build_order();
  cov_scan_have();
#ifdef PREVIEW
  if (getenv("XUMM_WIFI")) pv_wifi = getenv("XUMM_WIFI");
#endif
  wifi_poll_status();                        /* online -> covers_auto() (once per boot) */
  if (!norder) hrow = 1;
  if (first_run) screen = WELCOME;
  {                                          /* a message left for this start (Add games) */
    FILE *tf = fopen("/tmp/xumm-toast", "r"); char tm[160];
    if (tf) { if (fgets(tm, sizeof tm, tf)) { tm[strcspn(tm, "\n")] = 0; toast(tm); } fclose(tf); unlink("/tmp/xumm-toast"); }
  }

  if (SDL_Init(SDL_INIT_VIDEO) || TTF_Init()) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
#ifndef PREVIEW
  open_inputs();
  write_retroarch_cfg();                     /* after SDL_Init: asks SDL how it sees the pad */
#endif
  SDL_ShowCursor(SDL_DISABLE);
#ifdef PREVIEW
  SDL_Window *w = SDL_CreateWindow("Mochi", 0, 0, LW, LH, 0);
  R = SDL_CreateRenderer(w, -1, SDL_RENDERER_SOFTWARE | SDL_RENDERER_TARGETTEXTURE);
#else
  SDL_Window *w = SDL_CreateWindow("Mochi", 0, 0, 0, 0, SDL_WINDOW_FULLSCREEN_DESKTOP);
  R = SDL_CreateRenderer(w, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!R) R = SDL_CreateRenderer(w, -1, 0);
#endif
  if (!R) { fprintf(stderr, "renderer: %s\n", SDL_GetError()); return 1; }
  SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_BLEND);
  wall_build();                              /* theme() ran before there was a renderer */
  int ww, wh; SDL_GetWindowSize(w, &ww, &wh);
  SDL_Texture *canvas = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, LW, LH);
  t_canvas = canvas;
  t_scene = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, LW, LH);
  t_prev = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, LW, LH);
  if (!t_scene || !t_prev) { if (t_scene) SDL_DestroyTexture(t_scene); t_scene = t_prev = NULL; }  /* no transitions */
  else { SDL_SetTextureBlendMode(t_scene, SDL_BLENDMODE_BLEND); SDL_SetTextureBlendMode(t_prev, SDL_BLENDMODE_BLEND); }
  if (load_fonts()) return 1;
  sound_init();
  music_scan(); music_load_state(); music_home_auto();
  Uint32 boot_fade = 0;
  if (access("/tmp/xumm-hello", F_OK)) {                /* first Home after power-on */
    play(S_HELLO);
#ifndef PREVIEW
    /* sticks never calibrated on this console (wiring differs between consoles) */
    if (joy_find() && access(DATA "/sticks-axes.txt", F_OK)) {
      char ap[260]; snprintf(ap, sizeof ap, "%s/adc_axes", joy_dir);
      if (!access(ap, W_OK)) toast("Calibrate the sticks once: Settings > Sticks");
    }
#endif
    FILE *hf = fopen("/tmp/xumm-hello", "w"); if (hf) fclose(hf);
    boot_fade = 1;
    if (set_resume && !first_run && nrecent > 0 && !timesup()) {   /* Settings > Start in last game */
      char m[160]; snprintf(m, sizeof m, "Starting %s\xE2\x80\xA6 (press any button to stay on Home)", games[order[0]].title);
      toast(m); resume_at = now_ms() + 2800;
    }
  }
  for (int i = 0; i < norder; i++) a_grow[i] = i == hsel;
  a_bx = (float)(LW / 2 - (SETTINGS_SHOWN ? 4 : 3) * 47);

#ifdef PREVIEW
  int pc = 1; Uint32 next_cmd = 300, shot_at = 0; const char *shot_name = NULL;
#endif
  Uint32 repeat_at = 0, last = now_ms(), boot_t0 = now_ms();
  int held = -1, sel_down = 0, start_down = 0, g_down = 0, shot_req = 0;
  while (!quit_reason) {
    Uint32 now = now_ms();
    dt = SDL_clamp((now - last) / 1000.0f, 0.0f, 0.1f);
    last = now;
    music_tick();
    if (resume_at && (int)(now - resume_at) >= 0) {
      resume_at = 0;
      if (screen == HOME && norder && !launch_at && !quit_reason && !timesup()) launch(order[0]);
    }
    SDL_Event e;
    while (SDL_PollEvent(&e)) { }
#ifndef PREVIEW
    if (!access("/tmp/xumm-sleeping", F_OK)) {   /* console asleep (powerd): idle, eat input */
      struct input_event ev;
      for (int i = 0; i < nin; i++) while (read(infd[i], &ev, sizeof ev) == sizeof ev) { }
      held = -1; sel_down = start_down = 0;
      music_tick();                                 /* songs keep moving on while asleep */
      SDL_Delay(250);
      last = now_ms();
      continue;
    }
    {   /* long jobs without button presses: tell powerd not to auto-sleep meanwhile */
      static int awake_flag = -1;
      int want = (screen == WEB && web_pid > 0) || SDL_AtomicGet(&cov_busy) || SDL_AtomicGet(&ra_busy) ||
                 upd_state == 1;
      if (want != awake_flag) {
        if (want) { FILE *f = fopen("/tmp/xumm-keepawake", "w"); if (f) fclose(f); }
        else unlink("/tmp/xumm-keepawake");          /* (also clears one left by a crash) */
        awake_flag = want;
      }
    }
#endif
#ifdef PREVIEW
    if (!shot_at && now >= next_cmd) {
      if (pc >= argc) break;
      const char *t = argv[pc++];
      if (!strncmp(t, "shot:", 5)) { shot_name = t + 5; shot_at = now + 900; }
      else if (!strncmp(t, "snap:", 5)) { shot_name = t + 5; shot_at = now + 1; }   /* mid-animation */
      else if (!strcmp(t, "unlock")) { unlocked = 1; hrow = 1; bsel = BTN_SETTINGS_POS; }
      else if (!strcmp(t, "combo")) { combo_since = now > 1800 ? now - 1800 : 1; }
      else if (!strcmp(t, "wait")) { next_cmd = now + 4000; continue; }
      else if (!strcmp(t, "waitcov")) { while (SDL_AtomicGet(&cov_busy)) SDL_Delay(200); covers_tick(); }
      else if (preview_key(t) >= 0) on_key(preview_key(t), 0);
      next_cmd = now + (pc < argc && !strncmp(argv[pc], "snap:", 5) ? 90 : 260);
    }
#else
    for (int i = 0; i < nin; i++) {
      struct input_event ev;
      while (read(infd[i], &ev, sizeof ev) == sizeof ev) {
        if (ev.type != EV_KEY) continue;
        if (ev.code == BTN_SELECT) sel_down = ev.value != 0;
        if (ev.code == BTN_START) start_down = ev.value != 0;
        if (ev.code == BTN_TRIGGER_HAPPY1) g_down = ev.value != 0;
        if (ev.value == 1 && g_down && ev.code == BTN_TR) { shot_req = 1; continue; }   /* G + R */
        if (ev.value == 1) { on_key(ev.code, 0); held = ev.code; repeat_at = now + 320; }
        else if (ev.value == 0 && ev.code == held) held = -1;
      }
    }
    if (held >= BTN_DPAD_UP && held <= BTN_DPAD_RIGHT && now >= repeat_at) { on_key(held, 1); repeat_at = now + 90; }
    if (sel_down && start_down && screen == HOME && !SETTINGS_SHOWN) {
      if (!combo_since) combo_since = now ? now : 1;
      else if (now - combo_since > 3000) {
        combo_since = 0; play(S_SELECT);
        if (set_pin >= 0) {                          /* Parent PIN set: ask for it first */
          open_keyboard(); kb_purpose = KB_PIN_ENTER; kr = 0; kc = 0; screen = KEYB;
        } else { unlocked = 1; hrow = 1; bsel = BTN_SETTINGS_POS; }
      }
    } else combo_since = 0;
#endif
    (void)sel_down; (void)start_down; (void)repeat_at; (void)held; (void)g_down; (void)shot_req;

    /* Wi-Fi: status for the top bar, scan results, the connect dialog; new covers */
    static Uint32 wpoll;
    if (!conn_phase && now - wpoll > (screen == WIFI || screen == COVERS ? 1000u : 5000u)) {
      wpoll = now ? now : 1; wifi_poll_status();
    }
    if (wifi_scanning && now - wifi_scan_at > 3000) { wifi_read_networks(); wifi_scanning = 0; }
    if (screen == WIFI && wifi_state && !wifi_scanning && !conn_phase && now - wifi_scan_at > 15000) wifi_scan();
    /* joining: "key accepted" (wpa_state COMPLETED) is what proves the password; the router's
     * address can take longer and is not the password's fault */
    /* a fresh clock: the join itself blocks for ~1 s after this frame's `now` was read, and
     * an unsigned "now - conn_at" then wrapped to ~49 days = instant "Couldn't reach" */
    Uint32 cn = now_ms();
    if (conn_phase == 1 && (Sint32)(cn - conn_poll) > 500) {
      conn_poll = cn; wifi_poll_status();
      static char last_st[48];
      if (strcmp(last_st, wifi_wpa_st)) {
        wlog("  %4.1f s  wpa_state=%s  ssid=\"%s\"  ip=%s", (Sint32)(cn - conn_at) / 1000.0, wifi_wpa_st, wifi_ssid, *wifi_ip ? wifi_ip : "-");
        snprintf(last_st, sizeof last_st, "%s", wifi_wpa_st);
      }
      int ours = !strcmp(wifi_ssid, conn_net.ssid);
      int nid = conn_net.id >= 0 ? conn_net.id : wifi_new_id;
      if (ours && !strcmp(wifi_wpa_st, "COMPLETED") && !conn_keyok) {
        conn_keyok = 1; conn_keyok_at = cn;
        wifi_connected_ok();                         /* save it now: the password is right */
        wifi_dhcp_now();
      }
      if (wifi_state == 3 && ours) {
        if (!conn_keyok) wifi_connected_ok();
        conn_phase = 2; conn_at = cn; play(S_TOGGLE_ON);
        wlog("  connected, address %s", wifi_ip);
      } else if (conn_keyok && (Sint32)(cn - conn_keyok_at) > 30000) {          /* joined, but no address */
        wlog("  joined, but no address from the router after 30 s");
        conn_err = 3; conn_phase = 3; conn_at = cn; play(S_BUMP);
      } else if (!conn_keyok && conn_net.secure && (Sint32)(cn - conn_at) > 2500 && wifi_temp_disabled(nid)) {
        wlog("  network marked TEMP-DISABLED: password refused");
        wifi_connect_failed(); conn_err = 1; conn_phase = 3; conn_at = cn; play(S_BUMP);   /* key refused */
      } else if (!conn_keyok && (Sint32)(cn - conn_at) > 30000) {                 /* never got through */
        char ln[1024]; wpa(ln, sizeof ln, "list_networks", NULL, NULL, NULL);
        for (char *c = ln; *c; c++) if (*c == '\n') *c = '|';
        wlog("  gave up after 30 s (last wpa_state=%s); networks: %s", wifi_wpa_st, ln);
        wifi_connect_failed(); conn_err = 2; conn_phase = 3; conn_at = cn; play(S_BUMP);
      }
    }
    if (conn_phase == 2 && (Sint32)(cn - conn_at) > 1500) { conn_phase = 0; wifi_read_networks(); }
    if (wifi_state == 3 && !wifi_was_online) covers_auto();
    wifi_was_online = wifi_state == 3;
    covers_tick();
    /* Add games: the server starts once Wi-Fi is up, stops when the page closes */
    if (screen == WEB && web_pid <= 0 && wifi_state == 3) web_start();
    if (screen != WEB && web_pid > 0) web_stop();
    web_tick();
    /* RetroAchievements sign-in finished */
    int rr = SDL_AtomicGet(&ra_result);
    if (rr && !SDL_AtomicGet(&ra_busy)) {
      SDL_AtomicSet(&ra_result, 0);
      if (rr == 1) {
        char m[120]; snprintf(m, sizeof m, "Signed in as %s", ra_user);
        toast(m); write_retroarch_cfg(); play(S_TOGGLE_ON);
      } else {                                          /* back to the password, with the reason */
        open_keyboard(); kb_purpose = KB_RA_PASS; kb_show = 0; screen = KEYB;
        kb_err_at = now ? now : 1; play(S_BUMP);
      }
    }

    SDL_SetRenderTarget(R, t_scene ? t_scene : canvas);
    setc(C_BG, 255); SDL_RenderClear(R);
    if (wall_tex) fill(0, 0, LW, LH, C_BG, 255);          /* the wallpaper under everything */
    int under = screen == GAMEMENU ? gm_from : screen;   /* the game menu floats over Home / All games */
    if ((under == HOME || under == POWER) && timesup()) draw_timesup();
    else if (under == HOME || under == POWER) draw_home();
    if (screen == WELCOME) draw_welcome();
    if (under == ALL) draw_all();
    if (screen == GAMEMENU) draw_game_menu();
    if (screen == SAVES) draw_saves();
    if (screen == ACHIEV) draw_achievements();
    if (screen == CLOCK) draw_clock();
    if (screen == ABOUT) draw_about();
    if (screen == PLAYTIME) draw_playtime();
    if (screen == UPDATE) {
      upd_poll();
      draw_update();
      if (upd_state == 2 && upd_done_at && now_ms() - upd_done_at > 2500) {   /* into the new system */
        FILE *f = fopen("/tmp/xumm-action", "w");
        if (f) { fputs("reboot\n", f); fclose(f); }
        upd_done_at = 0;
        quit_reason = 2;
      }
    }
    if (screen == ALBUM) draw_album();
    if (screen == HIDE) draw_hide();
    if (screen == HELP) draw_help();
    if (screen == STICKS) { cal_tick(); draw_sticks(); }
    if (screen == RESETP) draw_reset();
    if (screen == MUSIC) draw_music();
    if (screen == WEB) draw_web();
    if (screen == POWER) draw_power();
    if (screen == SETTINGS) draw_settings();
    if (screen == CHEATS) draw_cheats();
    if (screen == WIFI) draw_wifi();
    if (screen == KEYB) draw_keyboard();
    if (screen == COVERS) draw_covers();
    if (screen != POWER) a_modal = 0;
    if (t_scene) {                                   /* compose the screen (+ transition) */
      SDL_SetRenderTarget(R, canvas);
      if (tr_t < 1) {
        tr_t = spring(tr_t, &tr_v, 1, 230, 24);
        if (tr_t > 0.995f && fabsf(tr_v) < 0.05f) tr_t = 1;
      }
      if (tr_t < 1) {
        float t = SDL_clamp(tr_t, 0.0f, 1.06f), sh = 64;
        setc(C_BG, 255); SDL_RenderClear(R);
        SDL_Rect po = {(int)lroundf(-tr_dir * sh * SDL_min(t, 1.0f)), 0, LW, LH};
        SDL_Rect pn = {(int)lroundf(tr_dir * sh * (1 - t)), 0, LW, LH};
        SDL_SetTextureAlphaMod(t_prev, (Uint8)(255 * (1 - SDL_clamp(t * 1.6f, 0.0f, 1.0f))));
        SDL_RenderCopy(R, t_prev, NULL, &po);
        SDL_SetTextureAlphaMod(t_scene, (Uint8)(255 * SDL_clamp(t * 1.3f, 0.0f, 1.0f)));
        SDL_RenderCopy(R, t_scene, NULL, &pn);
        SDL_SetTextureAlphaMod(t_scene, 255);
      } else SDL_RenderCopy(R, t_scene, NULL, NULL);
    }
    /* hold SELECT+START: unlock progress toast */
    a_unlock = ease(a_unlock, combo_since && !unlocked ? 1.0f : 0.0f, 16);
    if (a_unlock > 0.01f) {
      float p = combo_since ? SDL_clamp((now - combo_since) / 3000.0f, 0.0f, 1.0f) : 1;
      int tw = 300, tx = (LW - tw) / 2, ty = 54 - (int)lroundf((1 - a_unlock) * 16);
      g_alpha = (int)(255 * a_unlock);
      shadow(tx, ty, tw, 48, 24, (int)(120 * a_unlock));
      rrect(tx, ty, tw, 48, 24, C_TEXT, (int)(245 * a_unlock));
      text(fSmall, "Keep holding to open Settings", LW / 2, ty + 9, C_BG, 1);
      rrect(tx + 40, ty + 32, tw - 80, 5, 2, C_BG, (int)(60 * a_unlock));
      rrect(tx + 40, ty + 32, (int)((tw - 80) * p), 5, 2, C_RING, (int)(255 * a_unlock));
      g_alpha = 255;
    }
    /* volume keys are handled by --powerd (settings.txt); show an indicator when it changes */
    static Uint32 vol_check, vol_shown_at; static float a_vol;
    if (now - vol_check > 300) {
      vol_check = now;
      FILE *sf = fopen(DATA "/settings.txt", "r"); char k[32]; int v;
      while (sf && fscanf(sf, "%31[^=]=%d\n", k, &v) == 2)
        if (!strcmp(k, "volume") && v != set_volume) { set_volume = SDL_clamp(v, 0, 100); vol_shown_at = now ? now : 1; }
      if (sf) fclose(sf);
    }
    a_vol = ease(a_vol, vol_shown_at && now - vol_shown_at < 1500 ? 1.0f : 0.0f, 14);
    if (a_vol > 0.01f) {
      int tw = 240, tx = (LW - tw) / 2, ty = 54 - (int)lroundf((1 - a_vol) * 16);
      g_alpha = (int)(255 * a_vol);
      shadow(tx, ty, tw, 44, 22, (int)(120 * a_vol));
      rrect(tx, ty, tw, 44, 22, C_TEXT, (int)(245 * a_vol));
      char vt[16]; snprintf(vt, sizeof vt, "%d%%", set_volume);
      text(fSmall, set_volume ? "Volume" : "Muted", tx + 20, ty + 14, C_BG, 0);
      text(fSmall, vt, tx + tw - 20, ty + 14, C_BG, 2);
      rrect(tx + 78, ty + 20, tw - 150, 5, 2, C_BG, (int)(60 * a_vol));
      rrect(tx + 78, ty + 20, (tw - 150) * set_volume / 100, 5, 2, C_RING, (int)(255 * a_vol));
      g_alpha = 255;
    }
    /* low battery: one reminder per visit to Home */
    static Uint32 low_at; static float a_low;
    if (!low_at && g_batt >= 0 && g_batt <= 10 && !g_chg && screen != WELCOME) low_at = now ? now : 1;
    a_low = ease(a_low, low_at && now - low_at < 4000 ? 1.0f : 0.0f, 12);
    if (a_low > 0.01f && a_vol < 0.01f && a_unlock < 0.01f) {
      int tw = 300, tx = (LW - tw) / 2, ty = 54 - (int)lroundf((1 - a_low) * 16);
      g_alpha = (int)(255 * a_low);
      shadow(tx, ty, tw, 44, 22, (int)(120 * a_low));
      rrect(tx, ty, tw, 44, 22, 0xE5484D, (int)(250 * a_low));
      char bt[64]; snprintf(bt, sizeof bt, "Battery %d%%  \xC2\xB7  plug in soon", g_batt);
      text(fBody, bt, LW / 2, ty + 12, 0xFFFFFF, 1);
      g_alpha = 255;
    }
    draw_toast();
    /* first start after power-on: the boot logo (same picture, place and colours as the
     * bootloader's logo.bmp and the splash startup.sh puts back on the screen) holds for a
     * moment, then lifts away into Home - no black gap, no jump */
    if (boot_fade) {
      if (boot_fade == 1) { boot_t0 = now; boot_fade = 2; }       /* from the first frame */
      float t = (now - boot_t0) / 900.0f;
      if (t >= 1) boot_fade = 0;
      else {
        float u = SDL_clamp((t - 0.22f) / 0.78f, 0.0f, 1.0f), e = u * u * (3 - 2 * u);
        int A = (int)(255 * (1 - e));
        SDL_Texture *wt = wall_tex; wall_tex = NULL;              /* the logo's own background */
        fill(0, 0, LW, LH, 0x232322, A);
        mochi_logo(320, 236 - 12 * e, 170 * (1 + 0.10f * e), 0, 0x5DCAA5, 0x05372D, A);
        wall_tex = wt;
      }
    }
#ifndef PREVIEW
    if (shot_flash_at) {                               /* the camera flash after G + R */
      Uint32 ft = now - shot_flash_at;
      if (ft > 260) shot_flash_at = 0;
      else fill(0, 0, LW, LH, 0xFFFFFF, (int)(150 * (1 - ft / 260.0f)));
    }
#endif
    /* launching: fade to black while the launch chime plays, then hand over */
    if (launch_at) {
      float t = SDL_clamp((now - launch_at) / 420.0f, 0.0f, 1.0f);
      fill(0, 0, LW, LH, 0, (int)(255 * t * t));
      if (t >= 1) quit_reason = 1;
    }
#ifdef PREVIEW
    if (shot_at && now >= shot_at) { save_shot(canvas, shot_name); shot_at = 0; next_cmd = now; }
    if (getenv("XUMM_REC") && rec_frame++ % 3 == 0) {
      SDL_Surface *rs = SDL_CreateRGBSurfaceWithFormat(0, LW, LH, 32, SDL_PIXELFORMAT_ARGB8888);
      SDL_SetRenderTarget(R, canvas);
      SDL_RenderReadPixels(R, NULL, SDL_PIXELFORMAT_ARGB8888, rs->pixels, rs->pitch);
      char rp[400]; snprintf(rp, sizeof rp, "%s/f%05d.bmp", getenv("XUMM_REC"), rec_n++);
      SDL_SaveBMP(rs, rp); SDL_FreeSurface(rs);
    }
    SDL_SetRenderTarget(R, NULL);
    vclock += 16;
#else
    if (shot_req) { shot_req = 0; home_shot(canvas); }
    SDL_SetRenderTarget(R, NULL);
    setc(0, 255); SDL_RenderClear(R);
    SDL_Rect dst = {(ww - LW) / 2, (wh - LH) / 2, LW, LH};
    SDL_RenderCopyEx(R, canvas, NULL, &dst, wh > ww ? rot : 0, NULL, SDL_FLIP_NONE);
    SDL_RenderPresent(R);
    SDL_Delay(4);
#endif
  }
  (void)ww; (void)wh; (void)rot; (void)fHuge;
  music_leave();
  sound_drain(500);
#ifdef MOCHI_MIXER
  if (adev) { Mix_HaltMusic(); Mix_CloseAudio(); }      /* RetroArch needs the ALSA device */
#else
  if (adev) SDL_CloseAudioDevice(adev);                 /* RetroArch needs the ALSA device */
#endif
  SDL_DestroyRenderer(R); SDL_DestroyWindow(w); TTF_Quit(); SDL_Quit();
  return 0;
}
