# Mochi 1.0.1

A big update for the MagicX XU Mini M: Mochi now updates itself, uses your whole card, runs
the heavier systems faster, and adds more for families.

**Download:**
- **New install, or coming from 1.0.0:** `mochi-os-1.0.1.img.xz`. Write it to a microSD card
  (4 GB or bigger) with balenaEtcher, Rufus or Raspberry Pi Imager. Writing erases the card:
  copy your `mochi` folder (saves, settings) to a computer first and back afterwards.
  [Full steps](https://github.com/blitz774/mochi-os#install-step-by-step).
- **Later versions** come as a `mochi-update-<version>.tar` you copy to the card and install
  from Settings, keeping everything ([how](https://github.com/blitz774/mochi-os#updating-mochi-without-losing-saves)).

> Mochi is free, unofficial software, provided as is, without any warranty. See the
> [Disclaimer](https://github.com/blitz774/mochi-os#disclaimer).

---

## New

### Updates without reflashing
**Settings → Update Mochi** installs a new version from a file on the card. Games, saves and
settings stay. Mochi checks the file, writes the new version next to the one that's running,
checks it again and only then switches; if anything fails, the console stays as it was.
Settings → About shows the version.

### Your whole card
On a card bigger than about 4 GB, the first start turns the unused rest of the card into a
second drive, **MOCHI GAMES** (exFAT, no 4 GB file limit). Games and music on it show up with
the others, and games sent from a phone go there.

### Controls
- **L2 and R2** now work in every RetroArch game that uses them.
- **Rewind** (hold L2) on every system that doesn't use L2 itself: now also GBA, SNES,
  Sega CD, 32X, PC Engine CD, MSX, arcade and Neo Geo.
- **The left stick works as the D-pad** in NES, SNES, Game Boy, GBA, Sega, arcade and other
  2D games.
- **PlayStation:** the pad is a DualShock, so the sticks work in 3D games and DualShock-only
  games run. L3 + R3 switches analog mode by hand.
- **A second player:** plug a USB controller into the USB-C port (with an OTG adapter), before
  or during a game.
- **Quick save and load:** hold G and press L1 to save to slot 4, L2 to load it.

### Speed
- The PSP and PlayStation emulators are built with full optimisation for this chip, and the
  DS emulator with its trained speed profile.
- Heavy games (N64, PSP, DS, PlayStation) get large memory pages and no deep CPU sleep between
  frames, for steadier frame times.

### For families
- **Bedtime:** in kids mode, games close at the chosen time (7 to 10 pm) until 7 in the morning,
  with the same warnings and save as the daily limit.
- **Volume limit:** in kids mode, the volume never goes above it.
- **Settings → Play time:** today, the last 7 days and the most played games of the week.

### Everyday
- **Game info:** the year, maker, genre and number of players under a game's name (X on a
  game), from the libretro game database.
- **Surprise me:** SELECT in All games jumps to a random game.
- **Game order → Newest added:** what you just copied to the card comes first.

### Looking after your saves
- **Card repair:** a card that lost power while in use (flat battery, card pulled) is checked
  and repaired at the next start, before anything uses it.

---

## Known limitations
- **Speed varies by game.** Heavy N64, PSP and DS games can slow down.
- **No Dreamcast, Saturn, GameCube, 3DS or PS2.** No built-in Wi-Fi (USB adapter needed), no
  Bluetooth.
- **Coming from 1.0.0** means writing the full image once (back up the `mochi` folder first);
  after that, updates install from Settings.

## Status
Beta. If something misbehaves, please open an
[issue](https://github.com/blitz774/mochi-os/issues) with the `mochi/logs/` folder from the card.

## Thanks
Mochi stands on the work of RetroArch and the libretro core authors, PPSSPP, DSperate,
ROCKNIX, the Linux and Mesa/Panfrost developers, Buildroot, the libretro database, and the
plumOS / AmberELEC / MagicX teams. Full credits and licenses:
[CREDITS.md](https://github.com/blitz774/mochi-os/blob/main/CREDITS.md).

Mochi is a fan project, not affiliated with MagicX, Nintendo, Sony, Sega or any other company.
No games or BIOS files are included: use your own legally obtained backups.
