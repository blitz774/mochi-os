# Mochi 1.0

The first full release of Mochi, a friendly operating system for the **MagicX XU Mini M**
(the RK3326 model). Switch it on, pick a game, play. No emulator menus, no config files,
nothing a small child can break, and every game saved by itself.

![Mochi on the XU Mini M](https://raw.githubusercontent.com/blitz774/mochi-os/main/docs/mochi-tour.gif)

**Download:** `mochi-os-1.0.0.img.xz` below. Write it to a microSD card (4 GB or bigger) with
balenaEtcher, Rufus or Raspberry Pi Imager, put it in the console's system slot and switch on.
Full steps: [Install](https://github.com/blitz774/mochi-os#install-step-by-step).

> Mochi is free, unofficial software, provided as is, without any warranty. Flashing
> erases the card. Keep your original system card somewhere safe: putting it back is how you
> return to the stock system. See the [Disclaimer](https://github.com/blitz774/mochi-os#disclaimer).

---

## What's in it

### Home
- Big game tiles, the last game you played first ("Continue where you left off"), play time
  under each game, a star on favourites.
- Box art downloaded for your whole library (with a Wi-Fi adapter), or the moment you stopped
  playing as the tile picture.
- All games: a grid with filters (All, Favourites, one system at a time) and search by name
  (accents and upper/lower case don't matter).
- Game options on any game (X): cheats, the last three save points, play from the start,
  delete the game (asks first, keeps your saves).
- Eighteen themes: twelve colour themes, and six whole looks (Pocket, Arcade, Storybook,
  Under the Sea, Night Sky, Candy) with their own background art, shapes and menu sounds.
  Wallpapers drawn in the theme's colours, or your own PNG/JPG pictures.
- Album for screenshots (hold G + press R, in a game or on Home), Music player for your own
  songs (keeps playing while you browse), Settings, Power.

### Playing
- **34 systems**, each with the emulator that runs best on this chip already chosen and tuned:
  NES, SNES, N64, Game Boy / Color / Advance, Virtual Boy, Pokémon mini, Game & Watch,
  Master System, Game Gear, SG-1000, Mega Drive, Mega-CD, 32X, PlayStation, PSP, Nintendo DS,
  PC Engine / CD, Neo Geo Pocket / Color, WonderSwan / Color, Atari 2600 / 7800 / Lynx,
  arcade (FinalBurn Neo), Neo Geo, MSX, ColecoVision, Vectrex, DOS and PICO-8.
- **The Mochi menu** (tap G) on every system, the standalone PSP and DS emulators included:
  4 save slots with pictures, fast forward, brightness, disc swap for multi-disc games,
  **cheats** (switch them on and off without leaving the game), restart, quit. It shows
  whether the game is running at full speed.
- **Home over the game** (hold G): Home slides up while the game waits underneath. Carry on,
  switch to another recent game (this one is saved first) or close it.
- **Nintendo DS** on one screen: the top screen fills the panel, the right stick moves a pen
  and the touch screen comes up by itself while you use it; L2 flips screens, G + L2 shows
  both.
- **Emulator settings per game** (X on a game): the few options that matter for that system
  (frame skipping, slowdown and flicker fixes, PSP buffer effects and CPU clock, N64
  CPU timing and resolution, DS turbo timing, the PC speed for DOS games, …), changed with
  Left/Right, Mochi's own choice shown under each.
- PlayStation, PSP and Sega CD discs are recognised anywhere in `games/`, no folders needed.
- Pixel-perfect or fill scaling, sharp / smooth / LCD grid / CRT looks, rewind on light
  systems (hold L2), RetroAchievements with hardcore mode.

### Never lose progress
- Quitting, holding G, sleeping, a flat battery or holding the power button all save the game
  first, and the next start carries on from there.
- The last three save points of every game are kept, so a bad save can be undone.
- With a second card in, saves are copied to it after every game.

### Sticks
- Settings → Sticks: a live view of both sticks, dead zone and sensitivity, and a short
  calibration (let go, push right, push up, roll both sticks around) that makes them point the
  right way and reach full movement in every emulator.

### Family
- Kids mode: only the games you picked, Settings hidden, no cheats or deleting.
- Daily play limit with friendly warnings at 5 and 1 minute, then the game is saved.
- Parent PIN for getting back into Settings.

### Power and battery
- Tap power to sleep, tap to wake, right where you were.
- Auto sleep after a few idle minutes (dims first), low-battery warning, safe switch-off at 3 %.
- Performance profiles: the highest clock speeds for the heavy systems, cool and quiet for the rest.

### With a USB Wi-Fi adapter (the console has no Wi-Fi inside)
- Add games, BIOS files and music from a phone or PC browser; download your saves and
  screenshots (single files or a zip).
- Box art, RetroAchievements and the correct time. Nothing else is sent anywhere.
- Join a network by typing the password, or by putting a `wifi.txt` on the card.

### Under the hood
- Linux 7.1 with open-source graphics (Panfrost), a small read-only system that boots straight
  into Mochi.
- RetroArch 1.20, standalone PPSSPP 1.20.4 for PSP, DSperate for DS, ParaLLEl N64 for N64.

---

## How Mochi differs from the stock software

- **Built for this console.** The stock system is a 2021 build made for
  another console (the Anbernic RG351V) on a 2019 Linux 4.4 kernel. Mochi runs Linux 7.1
  built for the XU Mini M, with open-source graphics drivers.
- **No open remote login.** The stock system starts an SSH login with a well-known
  default root password and an open file share as soon as Wi-Fi is up. Mochi runs no remote
  login at all; the only network service is the Add games page, and only while that screen
  is open, behind a 4-digit code.

---

## Known limitations

- **Speed varies by game.** Heavy N64, PSP and DS games can slow down; only a small number of
  games have been tried so far.
- **No Dreamcast, Saturn, GameCube, 3DS or PS2.**
- **No built-in Wi-Fi** (USB adapter needed), no Bluetooth, no netplay, no ports.
- **The games area on the Mochi card is 2 GB.** Big libraries go on a second card (any size).
- **Updating** means writing a new image: back up the `mochi` folder first
  ([how](https://github.com/blitz774/mochi-os#updating-mochi-without-losing-saves)).

## Status

Beta. Tested on the console: booting, Home, saving and resuming, Wi-Fi and stick calibration. If something misbehaves, please open an
[issue](https://github.com/blitz774/mochi-os/issues) with the `mochi/logs/` folder from the card.

## Thanks

Mochi stands on the work of RetroArch and the libretro core authors, PPSSPP, DSperate,
ROCKNIX (RK3326 kernel support, device tree, emulator choices), the Linux and Mesa/Panfrost
developers, Buildroot, and the plumOS / AmberELEC / MagicX teams. Full credits and licenses:
[CREDITS.md](https://github.com/blitz774/mochi-os/blob/main/CREDITS.md).

Mochi is a fan project, not affiliated with MagicX, Nintendo, Sony, Sega or any other company.
No games or BIOS files are included: use your own legally obtained backups.
