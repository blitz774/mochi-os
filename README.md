# Mochi — a friendly OS for the MagicX XU Mini M

<p align="center">
  <img src="docs/mochi-banner.svg" width="100%" alt="Mochi: a friendly OS for the MagicX XU Mini M">
</p>

<p align="center">
  <img src="docs/mochi-tour.gif" width="640" alt="A tour of Mochi: switching on, Home, the Album, changing the theme, the in-game menu with save slots and cheats">
  <br><sub>The real Mochi interface, rendered on a PC from the same code that runs on the console (made-up game names).</sub>
</p>

<p align="center">
  <img src="docs/screenshots/home.png" width="32%" alt="Mochi Home screen">
  <img src="docs/screenshots/ingame-menu.png" width="32%" alt="The Mochi menu over a game">
  <img src="docs/screenshots/themes/wallpaper-bubbles.png" width="32%" alt="Home with the Bubbles wallpaper">
</p>

Mochi turns the **MagicX XU Mini M** into a simple, console-like handheld: switch it on, pick a
game, play. No emulator menus, no config files, no "which core?" questions. Your progress is
saved by itself, the console sleeps and wakes instantly, and you can add games from your phone
over Wi-Fi.

> **Status: beta.** Please report anything odd: see [Reporting a problem](#reporting-a-problem).

> **Use at your own risk.** Mochi is free, unofficial software, provided as is, **without any
> warranty**. Flashing erases the card. See the [Disclaimer](#disclaimer) before you install.

---

## Contents

- [Why Mochi exists](#why-mochi-exists)
- [What Mochi is](#what-mochi-is)
- [How Mochi differs from the stock software](#how-mochi-differs-from-the-stock-software)
- [What Mochi is not](#what-mochi-is-not)
- [What you need](#what-you-need)
- [Install, step by step](#install-step-by-step)
- [Adding games](#adding-games)
- [Supported systems](#supported-systems)
- [BIOS files](#bios-files)
- [Buttons and key combinations](#buttons-and-key-combinations)
- [Using Mochi](#using-mochi): Home, All games, game options, in-game menu, saves, Album, sleep
- [Settings explained](#settings-explained)
- [Make it yours: themes and wallpapers](#make-it-yours-themes-and-wallpapers)
- [Wi-Fi](#wi-fi)
- [Kids mode and play limits](#kids-mode-and-play-limits)
- [What's on the card](#whats-on-the-card)
- [Updating Mochi without losing saves](#updating-mochi-without-losing-saves)
- [FAQ and troubleshooting](#faq-and-troubleshooting)
- [Reporting a problem](#reporting-a-problem)
- [Building from source](#building-from-source)
- [Disclaimer](#disclaimer)
- [Credits and licenses](#credits-and-licenses)

---

## Why Mochi exists

Mochi is a passion project, and it started at home. The biggest fan of this little console
in our house is a toddler: she loves the buttons, the colours and the sounds. The systems
available for it, though, were built for grown-up tinkerers: dense menus, tiny text, settings
everywhere, and too easy to wander somewhere confusing.

So Mochi set out to be the opposite: bright, friendly and calm, with big pictures instead of
lists, nothing that can break, and every game saved automatically. A small child can find
their favourite game alone. It's also meant to grow with them: kids mode and favourites
today, the whole library and the clever extras when they're older. And grown-ups get a
handheld that simply feels nice to use.

## What Mochi is

- **A complete operating system** for the XU Mini M, written for this one device: a modern
  Linux kernel (7.1) with open-source graphics (Panfrost), and a tiny read-only system.
  It boots straight into Mochi's own Home screen.
- **Simple.** Big game tiles, your recently played games first, one in-game
  menu, the same buttons everywhere. Twelve colour themes and wallpapers.
- **34 systems**, from NES and Game Boy to PlayStation, PSP and Nintendo DS, each with the best emulator
  for this hardware already chosen and tuned (see [Supported systems](#supported-systems)).
- **Never lose progress.** Quitting, sleeping, a flat battery or holding the power button all
  save the game first. Earlier saves are kept, so a bad save can be undone.
- **Family friendly.** Kids mode shows only the games you picked, hides Settings and can stop
  play after a daily time limit.
- **Wireless extras** with a USB Wi-Fi adapter: add games from a phone or PC, download your saves
  and screenshots, box art for every game, RetroAchievements, the correct time.

## How Mochi differs from the stock software

- **Built for this console.** The stock system is a 2021 build made for
  another console (the Anbernic RG351V) on a 2019 Linux 4.4 kernel. Mochi runs Linux 7.1
  built for the XU Mini M, with open-source graphics drivers.
- **No open remote login.** The stock system starts an SSH login with a well-known
  default root password and an open file share as soon as Wi-Fi is up. Mochi runs no remote
  login at all; the only network service is the Add games page, and only while that screen
  is open, behind a 4-digit code.

## What Mochi is not

Being clear about this saves you time:

- **Not plumOS, AmberELEC, ArkOS, ROCKNIX or EmulationStation.** It's a new system with its own
  interface. Themes, scrapers, scripts and "ports" from those systems don't apply. (Mochi grew
  out of work on [plumOS for the XU Mini M](https://github.com/game-de-it/XU_MINI_M): see
  [Credits](CREDITS.md).)
- **No games, BIOS files or copyrighted content are included.** Use your own legally obtained
  backups.
- **Not for every system.** No Dreamcast, Saturn, GameCube, 3DS or PS2. The heaviest N64
  games can still slow down in busy scenes.
- **No built-in Wi-Fi.** The XU Mini M has no Wi-Fi chip, so wireless features need a
  [USB Wi-Fi adapter](#wi-fi). Everything else works without one.
- **No Bluetooth, netplay or PortMaster/ports.**
- **No over-the-air updates yet.** Updating means writing a new card image, so
  [save your `mochi` folder first](#updating-mochi-without-losing-saves).
- **No RetroArch menu.** Mochi chooses good defaults so you don't have to, and each game has a
  short list of the emulator settings that matter (X → Emulator settings). Power users who
  want every option on screen will prefer a RetroArch-based system.
- **Not made by or affiliated with MagicX.**

---

## What you need

| | |
|---|---|
| Console | MagicX **XU Mini M** (the RK3326 model) |
| Card for Mochi | a microSD card, **4 GB or bigger** (everything on it gets erased) |
| A computer | Windows, macOS or Linux, with a microSD card reader |
| Flashing tool | [balenaEtcher](https://etcher.balena.io/), [Rufus](https://rufus.ie/) or [Raspberry Pi Imager](https://www.raspberrypi.com/software/) (free) |
| Optional | a **second microSD card** for a big game library (FAT32 or exFAT) |
| Optional | a **USB Wi-Fi adapter** + USB-C OTG adapter ([which ones work](#wi-fi)) |

Keep your original system card somewhere safe. Putting it back is how you return to the stock
system.

## Install, step by step

1. **Get the image.** Download `mochi-os-<version>.img.xz` (about 100 MB) from the
   [**Releases**](https://github.com/blitz774/mochi-os/releases) page, or
   [build it yourself](#building-from-source). No need to unpack it.
2. **Write it to the card.** Open balenaEtcher / Rufus / Raspberry Pi Imager → choose the
   `.img.xz` file → choose your microSD card → *Flash* / *Write*. This erases the card.
3. **Put the card in the console**, in the slot the original system card came in.
   (Optional: your games card goes in the other slot.)
4. **Switch on.** After a few seconds Mochi says hello. Pick a look (Left/Right changes the
   colour theme), read the four tips and press **A**: you're on Home.
5. **Add games.** See the next section. The easiest way is from your PC: switch the console
   off, put the card in your computer, copy games into the `games` folder, done.

Tip: the first start creates the folders `games`, `bios` and `mochi` on the card for you.

---

## Adding games

There are three ways, and you can mix them:

**A) Copy them onto the Mochi card** (PC card reader). Open the card on your computer and copy
games into **`games/`**: on the **`MOCHI GAMES`** drive (the big part of a card over 4 GB,
made the first time the console starts), or on **`MAGICX`** (2 GB). You can make subfolders however you like; using
the system's name helps Mochi with files that could belong to several systems (`.bin`, `.iso`,
`.zip`), e.g. `games/psx/`, `games/arcade/`, `games/genesis/`.

**B) Use a second microSD card** for a large library. Format it FAT32 or exFAT (any size),
create a folder **`games`** at the top, put your games inside (subfolders allowed) and insert it
in the console's other slot. Mochi shows games from both cards together.

**C) Send them over Wi-Fi** (needs a [USB Wi-Fi adapter](#wi-fi)):
1. On the console: **Settings → Add games**. It shows an address like `http://192.168.1.42` and a
   4-digit code.

   <img src="docs/screenshots/add-games.png" width="320">
2. On a phone or computer **on the same Wi-Fi**, open that address in the browser and type the code.
3. Pick the system (or let Mochi decide), then drag your games in (or tap to choose files). BIOS
   files can be sent the same way. Keep the page open until uploads finish.
4. Press **B** on the console when you're done. Home restarts and shows the new games.

The same page lets you **download your saves and screenshots** (single files or a zip).

**How Mochi recognises games:** by file type, by the folder name, and for discs by looking inside
the file (PSP, Sega CD). Multi-disc games: put the discs and an `.m3u` playlist (one disc file
name per line) together. Mochi then shows one tile and lets you swap discs from the in-game menu.
`.bin` tracks belonging to a `.cue` are hidden automatically. Zipped cartridge games (`.zip`)
work. Arcade sets are matched against the FinalBurn Neo list, so they show proper names.

---

## Supported systems

| System | Suggested folder | File types | Emulator | BIOS |
|---|---|---|---|---|
| NES / Famicom | `nes` | .nes .fds .unf .zip | FCEUmm | – |
| Super Nintendo | `snes` | .sfc .smc .zip | Snes9x 2010 | – |
| Nintendo 64 | `n64` | .n64 .z64 .v64 | ParaLLEl N64 (Rice) | – |
| Game Boy | `gb` | .gb | Gambatte | – |
| Game Boy Color | `gbc` | .gbc | Gambatte | – |
| Game Boy Advance | `gba` | .gba | gpSP | – |
| Nintendo DS | `nds` | .nds (.zip) | DSperate | optional (built-in) |
| Virtual Boy | `virtualboy` | .vb .vboy | Beetle VB | – |
| Pokémon mini | `pokemini` | .min | PokeMini | – |
| Game & Watch | `gameandwatch` | .mgw | Game & Watch | – |
| Genesis / Mega Drive | `genesis` | .md .gen .smd (.bin in the folder) | PicoDrive | – |
| Sega CD / Mega-CD | `segacd` | .cue .chd .iso .m3u | PicoDrive | **required** |
| 32X | `32x` | .32x | PicoDrive | – |
| Master System | `mastersystem` | .sms | PicoDrive | – |
| Game Gear | `gamegear` | .gg | PicoDrive | – |
| SG-1000 | `sg1000` | .sg .sc | PicoDrive | – |
| PlayStation | `psx` | .cue .chd .pbp .m3u .ccd (.iso in the folder) | PCSX-ReARMed | optional |
| PSP | `psp` | .iso .cso .pbp | PPSSPP (standalone) | – |
| PC Engine / TurboGrafx-16 | `pcengine` | .pce .sgx | Beetle PCE Fast | – |
| PC Engine CD | `pcenginecd` | .cue .chd | Beetle PCE Fast | **required** |
| Neo Geo Pocket | `ngp` | .ngp | Beetle NeoPop | – |
| Neo Geo Pocket Color | `ngpc` | .ngc | Beetle NeoPop | – |
| WonderSwan | `wonderswan` | .ws | Beetle WonderSwan | – |
| WonderSwan Color | `wonderswancolor` | .wsc | Beetle WonderSwan | – |
| Atari 2600 | `atari2600` | .a26 (.bin in the folder) | Stella 2014 | – |
| Atari 7800 | `atari7800` | .a78 | ProSystem | – |
| Atari Lynx | `lynx` | .lnx | Handy | **required** |
| Arcade | `arcade` | .zip (FinalBurn Neo sets) | FinalBurn Neo | some games |
| Neo Geo | `neogeo` | .zip | FinalBurn Neo | **required** |
| MSX | `msx` | .mx1 .mx2 (.rom .dsk in the folder) | blueMSX | – |
| ColecoVision | `coleco` | .col | Gearcoleco | **required** |
| Vectrex | `vectrex` | .vec | VecX | – |
| DOS | `dos` | .dosz .zip .exe .bat .com | DOSBox Pure | – |
| PICO-8 | `pico8` | .p8 .p8.png | fake-08 | – |

**Speed** depends on the game, especially for N64, PSP and DS: lighter games run smoothly,
the heaviest ones can slow down. The in-game menu shows how fast a game is running. If one
game is slow or looks wrong, try [X → Emulator settings](#emulator-settings-per-game).

PSP keeps its game saves in `mochi/ppsspp-sa/ppsspp/PSP/`.

### Nintendo DS: two screens on one

DS games run on **DSperate**, a DS emulator built for small ARM handhelds. The DS has two
screens; the XU Mini M has one:

- **One big screen** by default (the top one, filling the panel, sharp).
- **Touch screen:** there's no touch panel, so the **right stick moves a pen** (a big
  crosshair). As soon as you move it, **the bottom screen comes up by itself**; **R2 touches**
  (R3 works too). 3 seconds after you stop, it goes back to the top screen.
- **L2 flips between the top and bottom screen**; **G + L2 shows both screens** (stacked) and
  back. The DS has no L2/R2, so nothing is lost. The layout is saved with the game.
- **G works like on every other system**: tap it for the Mochi menu (save slots with
  pictures, fast forward, brightness, restart, Home), hold it for Home over the game. Your
  place is saved when you leave, sleep, power off or the battery runs out.
- **Hold L3** for the microphone (the console has none): the game hears a blow.
- Real DS BIOS files are optional (built-in replacements work for most games): put
  `bios7.bin`, `bios9.bin` (and `firmware.bin`, if you have it) in `bios/`.
- DS saves are in `mochi/saves/`.

## BIOS files

Put BIOS files in the **`bios`** folder at the top of the Mochi card (not in subfolders, except the DS files noted below).
BIOS files in `games/` are not used. If a game needs one that's missing, Mochi tells you which file before starting.

| System | File name(s) in `bios/` |
|---|---|
| Sega CD | `bios_CD_U.bin` (USA), `bios_CD_E.bin` (Europe) or `bios_CD_J.bin` (Japan). One is enough |
| PC Engine CD | `syscard3.pce` |
| Atari Lynx | `lynxboot.img` |
| Neo Geo | `neogeo.zip` (in `bios/` or next to the games) |
| ColecoVision | `colecovision.rom` |
| PlayStation (optional) | `scph5501.bin` / `scph1001.bin` improve compatibility; most games run without |
| Game Boy Advance (optional) | `gba_bios.bin` (rename it if yours is called e.g. `BIOSGBA.ROM`); a built-in replacement is used otherwise |
| Nintendo DS (optional) | `bios7.bin` and `bios9.bin` (and `firmware.bin`); built-in replacements are used otherwise |
| Arcade | some boards need their BIOS set (e.g. `pgm.zip`) next to the games |

File names are case-sensitive: use them exactly as written.

---

## Buttons and key combinations

### Everywhere

| Button | What it does |
|---|---|
| **D-pad** | move |
| **A** | choose / play |
| **B** | back |
| **POWER (tap)** | sleep, tap again to wake (a running game is saved and paused first) |
| **POWER (hold 3 s)** | save and switch off |
| **VOLUME + / –** | volume (a small notice shows the level, also in games) |

### On Home and in All games

| Button | What it does |
|---|---|
| **A** | play the selected game (it continues where you left off) |
| **X** | game options: Cheats, Saves, Emulator settings, Play from the start, Delete game |
| **Y** | add to / remove from Favourites |
| **Down** (Home) | to the round buttons: All games · Album · Music · Settings · Power |
| **L / R** (All games) | switch filter: All, Favourites, one system at a time |
| **START** (All games) | search by name |
| **SELECT** (All games) | surprise me: jumps to a random game in the list |
| **Hold SELECT + START for 3 s** (Home) | open Settings when they are hidden (kids mode) |

### While playing

| Button | What it does |
|---|---|
| **G (tap)** | open the Mochi menu (the game pauses) |
| **G (hold 1 s)** | Home, with the game waiting underneath: carry on, switch to another recent game (this one is saved first), or close it |
| **Hold G + press R** | take a screenshot (see them in the Album). Works on Home too |
| **Hold G + press L1** | quick save into slot 4 (not in kids mode) |
| **Hold G + press L2** | quick load slot 4 (not in kids mode, not on DS, where G + L2 shows both screens) |
| **Left stick** | works as the D-pad in NES, SNES, Game Boy, GBA, Sega, arcade and other 2D games |
| **L3 + R3** (PlayStation) | analog mode on/off: the pad is a DualShock, and most games switch it themselves |
| **POWER / VOLUME** | as above |

### In the Mochi in-game menu

| Button | What it does |
|---|---|
| **Up / Down** | choose a row |
| **Left / Right** | pick a save slot (Save/Load rows), change brightness, change disc |
| **R** (Cheats) | next cheat list, if the game has more than one |
| **A** | do it |
| **B** or **G** | back to the game |

### Nintendo DS games

| Button | What it does |
|---|---|
| **L2** | flip between the top and bottom screen |
| **G + L2** | both screens stacked, and back |
| **Right stick** | move the stylus (the bottom screen comes up while you use it) |
| **R2** (or R3) | touch |
| **L3** (hold) | microphone ("blow") |

### PSP games

| Button | On the PSP |
|---|---|
| **A** (right) / **B** (bottom) | Circle / Cross |
| **X** (top) / **Y** (left) | Triangle / Square |
| **L1** or **L2** / **R1** or **R2** | L / R |
| **Left stick** | analog stick |

### A second player

Plug a USB controller into the USB-C port (with a USB-C OTG adapter), before or during a
game: it becomes **player 2** in every system except PSP and DS. Most controllers work
straight away (Xbox, PlayStation, 8BitDo, Switch-style and other well-known pads), laid out
like the console's own buttons. The console's own controls always stay player 1.

### On-screen keyboard (Wi-Fi password, search, sign-in)

**A** type · **B** delete · **Y** shift / symbols · **X** show or hide a password · **START** done

---

## Using Mochi

### Home

<img src="docs/screenshots/home.png" width="320"> <img src="docs/screenshots/welcome-look.png" width="320">

Your games as big tiles, **the last one you played first** ("Continue where you left off"), with
play time underneath. A tile shows the box art (if downloaded) or the moment you stopped playing.
A star marks favourites. Top right: time, battery % and estimated time left.

### All games, filters and search

<img src="docs/screenshots/all-games.png" width="320"> <img src="docs/screenshots/search.png" width="320">

Every game in a grid. **L/R** switches between All, Favourites and each system. **START** opens
search: type part of a name (several words are fine, upper/lower case and accents don't matter),
the count updates as you type, **START** shows the results. **B** clears the search.

### Game options (X on a game)

<img src="docs/screenshots/game-options.png" width="320"> <img src="docs/screenshots/cheats.png" width="320">

Under the game's name: the year, who made it, the genre and how many can play, from the
libretro game database (for games it knows).

- **Cheats**: ready-made cheat lists for thousands of games. Switch cheats on, then **START** to
  play. If there are several lists for a game, **L/R** switches between them.
- **Saves**: your current resume point plus the **three earlier ones**. Pick one to go back to
  it; the current one is kept as an earlier save, so nothing is lost.
- **Play from the start**: starts the game fresh (the resume point is kept as an earlier save).
- **Delete game**: removes the game from the card, including all its disc/track files. "Keep it"
  is selected first, so you can't delete by accident. Your saves stay.

<img src="docs/screenshots/saves.png" width="320"> <img src="docs/screenshots/delete-game.png" width="320">

### Home over the game (hold G)

<img src="docs/screenshots/home-over-game.png" width="320">

**Hold G** and Home slides up while the game waits,
frozen, underneath. The game you're in comes first (*Playing*): press **A** and it carries on
from the very same moment. Pick another recent game and Mochi saves this one, then starts
that one. **Close game** saves it and opens the full Home menu (All games, Album, Music, Settings).
**B** or **G** goes straight back to the game.

### The in-game menu (tap G)

<img src="docs/screenshots/ingame-menu.png" width="320"> <img src="docs/screenshots/ingame-cheats.png" width="320">

| Row | |
|---|---|
| **Resume** | back to the game |
| **Save** | save into slot 1–4 (Left/Right picks the slot; a picture shows what's in it; asks before overwriting) |
| **Load** | load slot 1–4 (asks first) |
| **Fast forward** | on/off (3× speed). Great for slow RPG parts |
| **Disc** | change disc (only for multi-disc games with an `.m3u`) |
| **Cheats** | switch cheats on and off without leaving the game (only when the game has a cheat list; not for PSP and DS, and hidden in kids mode). **B** applies them |
| **Brightness** | Left/Right |
| **Restart game** | start over from the power-on screen |
| **Quit to Home** | saves, then Home |

Small notices appear at the top while you play: volume, low battery, fast forward, "time's up"
warnings.

### Saving: how it works

- **Automatic:** whenever you leave a game (Quit, hold G, sleep, power off, empty battery),
  Mochi saves exactly where you are. Next time you press **A** on the game, you continue there.
- **Your own saves:** 4 slots per game in the in-game menu.
- **The game's own saves** (in-game save points, battery saves) work as on the real console.
- **Undo:** Home → X → Saves keeps your three previous resume points.
- **Backup:** with a second card inserted, saves and resume points are copied to
  `mochi-backup/` on it after every game.
- **One exception: Game & Watch.** Its emulator can't save in the middle of a game, so those
  games start fresh each time; the menu leaves out Save/Load for them. Every other system
  saves.

### Is my game running at full speed?

The in-game menu shows it under the game's name: **full speed** with a green dot, or e.g.
"running at 74% speed" (yellow/red) if the console can't keep up. After every game, a line
with its average and lowest speed is added to **`mochi/logs/speed.log`** on the card. That
helps you choose which PSP/N64 games to keep, and it's useful when reporting a slow game.

### Emulator settings (per game)

<img src="docs/screenshots/emulator-settings.png" width="320">

Mochi's emulator settings are already tuned, so most people never need this. If one game
runs slowly or looks wrong, press **X** on it → **Emulator settings**. You get the few
options that actually matter for that system, each with a one-line explanation and Mochi's own
choice shown underneath. **Left/Right** changes one, **Back to Mochi's settings** undoes them
all, and **B** saves. The change applies the next time the game starts, for that game only.

| System | Settings |
|---|---|
| N64 | CPU timing (Light / Exact), Picture detail (Low / Medium / High), Resolution (320 x 240 / 640 x 480), VI refresh (Auto / 1500 / 2200), Driver thread, Recompiler |
| PlayStation | Skip frames, PS1 CPU clock (removes the game's own slowdown), Sharper 3D, Dithering, Recompiler |
| PSP | Skip frames, Buffer effects (Skipped is a big speed-up), PSP CPU clock (333 MHz), Software skinning, Loading (for games that hang), CPU (Fast / Safe) |
| Nintendo DS | Skip frames, Skipping (When behind / Always), CPU timing (Fast / Turbo / Exact), Idle skipping |
| NES | Less flicker, Reduce slowdown |
| SNES | Skip frames, Less flicker, Reduce slowdown, SuperFX speed (3D SuperFX games) |
| Game Boy Advance | Skip frames, Ghosting blend (for games that flicker for see-through effects) |
| Genesis, Master System, Game Gear, Sega CD, 32X | Skip frames, Controller (6 / 3 buttons), Less flicker, Reduce slowdown |
| Arcade, Neo Geo | Skip frames, CPU clock |
| DOS | PC speed (Auto, 286, 386, 486, Fastest) |

For the other systems there's nothing worth changing, so the page just says so.

**For tinkerers:** the choices are saved in `mochi/game-options/<game file name>.txt`, one
`option = value` per line. Any other libretro core option can be added there by hand, and a
file named after a system (`n64.txt`, `ps1.txt` …) applies to all its games.

### Calibrating the sticks

<img src="docs/screenshots/sticks.png" width="320"> <img src="docs/screenshots/sticks-calibrate.png" width="320">

Every console's sticks travel a little differently, so a stick can stop short of the edge
(a character never runs at full speed) or hit full speed halfway. **Settings → Sticks →
Calibrate the sticks** fixes that once for your console:

1. **Let go of both sticks.** Mochi waits until they're still and takes that as the centre
   (or press **A**).
2. **Push both sticks to the right**, then **up**, and hold. Consoles of this model are wired
   differently (an axis can be reversed, or the two axes swapped); this tells Mochi how yours
   is wired, so the sticks point the right way in every game.
3. **Roll both sticks slowly around their edges** until all the dots around each circle light
   up. Mochi measures how far each direction really goes.
4. **All set.** Each direction is scaled so it reaches full a little before the stick's edge.
   Push the sticks around to check: the dot should touch the edge.

The calibration works in every emulator. **B** cancels at any point and keeps the old
setting. To go back to the defaults, delete `mochi/sticks-axes.txt` and `mochi/sticks-cal.txt`.

### Album

<img src="docs/screenshots/album.png" width="320"> <img src="docs/screenshots/album-view.png" width="320">

Home → **Album** shows your screenshots (hold **G** + press **R**, in a game or on Home), newest first.
**A** opens one full screen with the game name and date, **Left/Right** browses, **X** deletes
(asks first), **B** goes back.

### Music

<img src="docs/screenshots/music.png" width="320"> <img src="docs/screenshots/more-settings.png" width="320">

Home → **Music** plays your songs (MP3, OGG, FLAC or WAV) from a **`music`** folder on either
card. Folders become albums. Put songs there with a PC, or send them from your phone with
Settings → Add games → **Music**.

**A** plays a song (or pauses the one that's playing), **L / R** skip back or forward, **Y**
shuffles, **X** repeats all / one song, **B** goes back. The music **keeps playing while you
browse Home** (the song's name shows at the top) and while the console sleeps with the
screen off. Starting a game pauses it, and back on Home it carries on where it stopped. Turn on
Settings → **Music on Home** to have it play by itself.

### Sleep and battery

- **Tap POWER** to sleep, tap again to wake: the game is saved and paused, the screen goes
  off, everything slows down to save battery.
- **Auto sleep** (Settings): after 10 minutes without a button press (adjustable) the screen
  dims; 30 seconds later the console sleeps. Any button press while dimmed keeps it awake.
- **Battery:** a warning at 10 %. At 3 % the game is saved and the console switches off safely.

---

## Settings explained

<img src="docs/screenshots/settings.png" width="320"> <img src="docs/screenshots/about.png" width="320">

Settings keeps to the everyday things. Everything else sits in **More settings** at the end
of the list. Mochi's defaults are right for nearly everyone, so most people never need it.

| Settings | What it does |
|---|---|
| **Brightness / Volume** | Left/Right |
| **Sounds** | menu sounds on/off |
| **Music on Home** | play your music softly while you're on Home ([Music](#music)) |
| **Theme** | eighteen themes: twelve colour themes (light and dark) and six whole looks with their own art, shapes and sounds |
| **Sticks** | a live view of both sticks; **Dead zone** (Off / Small / Medium / Large: bigger stops a drifting stick), **Sensitivity** (Gentle / Normal / Quick), **Calibrate the sticks** and **Re-centre the sticks** (let go, press A). Applies to every system |
| **Wallpaper** | None, eleven patterns drawn in the theme's colours (the whole looks' backgrounds plus Bubbles, Waves, Stars, Confetti, Aurora), or your own pictures: put PNG or JPG files in `mochi/wallpapers/` |
| **Wi-Fi** | connect to a network ([needs an adapter](#wi-fi)) |
| **Add games** | send games, BIOS files and music from a phone or PC; download saves and screenshots |
| **Game covers** | download box art for all your games (Wi-Fi) |
| **Achievements** | sign in to [RetroAchievements](https://retroachievements.org) (free account); *Hardcore* mode doubles points (no saves/cheats/slow-down) |
| **Date & time** | time zone (summer time switches by itself), 12/24-hour clock, set the clock by hand |
| **Kids mode / Daily play limit / Bedtime / Volume limit / Parent PIN / Lock settings** | see [Kids mode](#kids-mode-and-play-limits) |
| **Update Mochi** | install a new version from a file on the card ([how](#updating-mochi-without-losing-saves)) |
| **Controls** | every button and shortcut on one page |
| **More settings** | the details below |
| **About** | Mochi build, free space on each card, number of games, total play time |

| More settings | What it does |
|---|---|
| **Game screen** | *Fill*: bigger picture, still sharp. *Pixel-perfect*: exact pixels with black borders |
| **Screen look** | *Sharp* pixels, *Smooth*, *LCD grid* (like a handheld screen) or *CRT* (old-TV scanlines) |
| **Game rotation** | turn the game picture if a game shows sideways |
| **Performance** | *Auto* (the highest clock speeds for PSP, N64, PS1, SNES, GBA, DS; cool and quiet for the rest), *Maximum*, *Battery saver* |
| **Tile picture** | Home tiles show the box cover, or the last scene you played |
| **Game order** | how All games is sorted: *Recent first*, *A to Z*, *Most played*, *Newest added* (what you just copied to the card first) |
| **Show systems** | hide systems you don't play from Home and All games (their games stay on the card) |
| **Top bar** | time and battery %, just one of them, or icons only |
| **Confirm button** | which button confirms in Mochi's menus: *A* (right, like Nintendo) or *B* (bottom) |
| **Rewind** | hold **L2** to go back in time, on every system except N64, PlayStation, PSP and DS (they use L2) |
| **Start in last game** | switching on goes straight back into the last game (any button stays on Home) |
| **Sleep** | *Light*: instant wake (default). *Deep* (beta): lowest drain, wakes a bit slower |
| **Auto sleep** | Never / 5 / 10 / 15 / 30 minutes without a button press |
| **Reset** | clear recently played or play time, or put every setting back (games, saves and Wi-Fi stay) |

<img src="docs/screenshots/date-time.png" width="320"> <img src="docs/screenshots/achievements.png" width="320">

---

## Make it yours: themes and wallpapers

Mochi has **eighteen themes**: pick one when you first switch on, or any time in
**Settings > Theme**. Every screen follows it, the in-game menu included.

**Six whole looks** change more than the colours: each brings its own background art, its own
shape (from pixel-square to extra round) and its own menu sounds.

| | | |
|---|---|---|
| <img src="docs/screenshots/themes/look-pocket.png" width="260" alt="Pocket theme"> | <img src="docs/screenshots/themes/look-arcade.png" width="260" alt="Arcade theme"> | <img src="docs/screenshots/themes/look-storybook.png" width="260" alt="Storybook theme"> |
| **Pocket**: an old handheld's green LCD, pixel hills, square corners, 8-bit beeps | **Arcade**: neon sunset over a glowing grid, 8-bit sounds | **Storybook**: a picture-book page with hills and clouds, wooden marimba |
| <img src="docs/screenshots/themes/look-under-the-sea.png" width="260" alt="Under the Sea theme"> | <img src="docs/screenshots/themes/look-night-sky.png" width="260" alt="Night Sky theme"> | <img src="docs/screenshots/themes/look-candy.png" width="260" alt="Candy theme"> |
| **Under the Sea**: light rays, bubbles and seaweed, extra round, bubbly sounds | **Night Sky**: moon, stars and mountains, soft bells | **Candy**: pastel stripes and sprinkles, extra round, bright marimba |

**Twelve colour themes**, light and dark, keep Mochi's usual shapes and sounds:

|   |   |   |   |
|---|---|---|---|
| <img src="docs/screenshots/themes/theme-charcoal.png" width="200" alt="Charcoal theme"> | <img src="docs/screenshots/themes/theme-paper.png" width="200" alt="Paper theme"> | <img src="docs/screenshots/themes/theme-midnight.png" width="200" alt="Midnight theme"> | <img src="docs/screenshots/themes/theme-forest.png" width="200" alt="Forest theme"> |
| **Charcoal** | **Paper** | **Midnight** | **Forest** |
| <img src="docs/screenshots/themes/theme-sunset.png" width="200" alt="Sunset theme"> | <img src="docs/screenshots/themes/theme-bubblegum.png" width="200" alt="Bubblegum theme"> | <img src="docs/screenshots/themes/theme-ocean.png" width="200" alt="Ocean theme"> | <img src="docs/screenshots/themes/theme-lavender.png" width="200" alt="Lavender theme"> |
| **Sunset** | **Bubblegum** | **Ocean** | **Lavender** |
| <img src="docs/screenshots/themes/theme-space.png" width="200" alt="Space theme"> | <img src="docs/screenshots/themes/theme-lemonade.png" width="200" alt="Lemonade theme"> | <img src="docs/screenshots/themes/theme-mint.png" width="200" alt="Mint theme"> | <img src="docs/screenshots/themes/theme-retro.png" width="200" alt="Retro theme"> |
| **Space** | **Lemonade** | **Mint** | **Retro** |

**Wallpapers** (Settings > Wallpaper, right under Theme): the whole looks' backgrounds and five
more patterns, all drawn in the colours of whichever theme you pick so they always match, or
**your own pictures**. Put PNG or JPG files
in `mochi/wallpapers/` on the card (landscape pictures, 640 x 480 or larger, fit best); Mochi
fills the screen with them and adds a soft wash in the theme's colour so text stays easy to
read.

| Bubbles | Waves | Stars | Confetti | Aurora |
|---|---|---|---|---|
| <img src="docs/screenshots/themes/wallpaper-bubbles.png" width="150" alt="Bubbles wallpaper"> | <img src="docs/screenshots/themes/wallpaper-waves.png" width="150" alt="Waves wallpaper"> | <img src="docs/screenshots/themes/wallpaper-stars.png" width="150" alt="Stars wallpaper"> | <img src="docs/screenshots/themes/wallpaper-confetti.png" width="150" alt="Confetti wallpaper"> | <img src="docs/screenshots/themes/wallpaper-aurora.png" width="150" alt="Aurora wallpaper"> |

## Wi-Fi

The XU Mini M has **no Wi-Fi inside**. Plug a **USB Wi-Fi adapter** into the USB-C port with an
**OTG adapter** (USB-C male → USB-A female). Mochi detects it within a few seconds; unplugging it
is fine at any time.

**Adapters that work** (by chip; the chip is usually listed in the product description):

- Realtek **RTL8188CUS / RTL8188EU / RTL8192CU / RTL8192EU** (most cheap "nano" adapters)
- Realtek **RTL8811CU / RTL8821CU / RTL8822BU / RTL8822CU / RTL8723DU / RTL8812AU / RTL8821AU**
- MediaTek **MT7601U, MT7610U, MT7612U**
- Ralink **RT3070, RT5370, RT5372** and other RT2800-family adapters
- Atheros **AR9271**

**Connecting:** Settings → Wi-Fi → pick your network → type the password with the on-screen
keyboard → START.

<img src="docs/screenshots/wifi.png" width="320">

**Without typing:** create a text file **`wifi.txt`** at the top of the Mochi card containing

```
name: My Home Wi-Fi
password: my secret password
```

Mochi adds the network at the next start, then **removes the password from the file** so it
doesn't stay on the card. (Leave out the `password:` line for an open network.)

Once connected, Mochi sets the clock automatically. Wi-Fi is used for: adding games, downloading
saves/screenshots, box covers, RetroAchievements, the clock. Nothing else is sent anywhere.

---

## Kids mode and play limits

<img src="docs/screenshots/kids-home.png" width="320"> <img src="docs/screenshots/kids-timesup.png" width="320">

1. Mark the games your child may play as **Favourites** (Y).
2. Settings → **Kids mode** on. Optionally set a **Daily play limit** (30 min to 3 h), a
   **Bedtime** (7 pm to 10 pm: games close until 7 in the morning) and a **Volume limit**
   (the loudest the console goes, for little ears and earbuds).
3. Settings → **Lock settings** (or just leave Settings).

In kids mode: only the favourites are shown, Settings are hidden, cheats, game options and
favourite editing are off. With a daily limit or bedtime, notices appear 5 and 1 minute
before the end; then the game is **saved** and Home shows "That's all for today" (or "Time
for bed") until games open again. Bedtime needs the clock to be set (Settings → Date & time).

**Settings → Play time** shows how long was played today and over the last 7 days (a bar
for each day) and the most played games of the week.

**Getting back into Settings:** on Home, **hold SELECT + START for 3 seconds**. If you set a
**Parent PIN** (Settings → Parent PIN, 4 to 8 numbers), Mochi asks for it first.

Tip: set the [time zone](#settings-explained) so "today" starts at your midnight.

---

## What's on the card

```
MAGICX (the Mochi card, 2 GB FAT32 partition)
├── games/            your games (any subfolders)
├── bios/             BIOS files
├── music/            your songs (any subfolders = albums)
├── wifi.txt          optional: Wi-Fi to add at the next start
└── mochi/            everything Mochi keeps. Back this folder up!
    ├── saves/        the games' own saves (.srm), plus .backup/ (earlier ones)
    ├── states/       resume points and save slots (+ pictures), plus .backup/
    ├── screenshots/  the Album
    ├── covers/       downloaded box art
    ├── cheats/       cheat lists
    ├── game-options/ emulator settings you changed (X → Emulator settings)
    ├── logs/         logs for bug reports, speed.log (how fast each game ran)
    └── settings.txt, favorites.txt, recents.txt, playtime.log, wifi.conf, achievements.txt

MOCHI GAMES (the rest of the Mochi card, exFAT; made on the first start of a card
             bigger than about 4 GB, shows as a second drive on a computer)
├── games/            your games (any subfolders; no 4 GB file limit here)
└── music/            your songs

second card (optional, FAT32 or exFAT, any size)
├── games/            more games
└── mochi-backup/     automatic copy of saves and resume points
```

Games and music on any of them show up together. Games you send from a phone (Add games) go
to MOCHI GAMES when the card has it.

`achievements.txt` holds only a sign-in token, never your password. `wifi.conf` holds your Wi-Fi
passwords: don't share it.

## Updating Mochi without losing saves

From version 1.0.1 on, Mochi updates itself, and your games, saves and settings stay where
they are:

1. Download **`mochi-update-<version>.tar`** from the
   [Releases](https://github.com/blitz774/mochi-os/releases) page (about 100 MB; don't unpack
   it).
2. Copy it to the top folder of the Mochi card (the `MOCHI GAMES` or `MAGICX` drive).
3. On the console: **Settings → Update Mochi** shows the new version. Press **A**, wait about a
   minute, and Mochi restarts into it.

Mochi checks the whole file before changing anything, writes the new version next to the one
that's running, checks it again on the card, and only then switches. If anything fails, it
stops and the console stays as it was (details in `mochi/logs/update.log`).

**Coming from 1.0.0, or a card the updater says it can't update:** write the full image once.
Writing an image erases the card, so first copy the `mochi` folder (and `games`, `bios`) to your
computer, write the new `mochi-os.img` (as in [Install](#install-step-by-step)), and copy them
back. (Or, from your phone: Settings → Add games → **Download everything (.zip)** first.) Games
on a second card are never touched.

---

## FAQ and troubleshooting

**The console doesn't start / black screen.** Re-write the image and check the card goes in the
slot the original system card used. Try another card: cheap or fake cards fail often.

**A game doesn't show up.** Check the file type in [Supported systems](#supported-systems).
PlayStation, PSP and Sega CD discs (`.bin`, `.iso`, `.cue`) are recognised anywhere in
`games/`. For other `.bin`, `.zip`, `.rom`, `.dsk` files put the game in a folder named after
the system (e.g. `games/pce/`). Disc tracks referenced by a `.cue`/`.m3u` are hidden on purpose.

**"That game didn't start - check the file, or add its BIOS".** The file is damaged, the wrong
type, or a BIOS is missing ([BIOS files](#bios-files)). Arcade: FinalBurn Neo needs sets that
match its version.

**Where do I put BIOS files?** In `bios/` on the Mochi card, file names exactly as listed.

**How much space is left?** Settings → About.

**I flashed a 32 GB card and only see 2 GB.** Start the console with it once. On the first
start Mochi turns the rest of the card into a second drive, **MOCHI GAMES** (exFAT), and says
so on Home; after that your computer shows both drives. Put games in its `games` folder. (The
2 GB **MAGICX** drive is the part the console starts from: its bootloader can only read FAT32.)
If you'd rather keep the rest of the card untouched, create an empty file named
`no-games-area` in the `mochi` folder before the first start.

**How do I quit a game?** Hold **G**: Home appears over the game. Pick **Close game** (it saves), or tap G → Quit to Home.

**Did it save?** Yes, every time you leave a game. Slots are extra.

**I loaded the wrong save.** Home → X on the game → Saves → pick an earlier one.

**PSP / N64 game is slow.** Tap G: the menu shows how fast it's running. Settings →
Performance → Maximum, and Fast forward off. Then X on the game →
[Emulator settings](#emulator-settings-per-game): for PSP, **Buffer effects → Skipped** speeds
up the heaviest games (some lose effects); for PlayStation and DS, more **Skip frames**. Some big games are just too heavy for this chip.

**The picture is sideways.** Settings → Game rotation.

**Black borders / blurry picture.** Settings → Game screen: *Fill* or *Pixel-perfect*.

**Wi-Fi says "No Wi-Fi adapter".** The adapter isn't plugged in, needs an OTG adapter, or its chip
isn't in the [list](#wi-fi).

**My phone can't open the Add games page.** Phone and console must be on the same Wi-Fi (not a
guest network), and the console must stay on the Add games screen. Type the address exactly,
starting with `http://` (not https).

**The clock is wrong.** Settings → Date & time → set the time zone; without Wi-Fi, "Set date and
time" sets it by hand.

**Battery drains in sleep.** Light sleep keeps things ready to wake instantly. Try *Deep* sleep
(beta), or switch off (hold POWER 3 s) for longer breaks.

**The console went to sleep by itself.** That's Auto sleep. Change it in Settings → Auto sleep.

**I forgot how to get into Settings in kids mode.** Hold SELECT + START on Home for 3 seconds.

**Can I use my saves from another system/emulator?** Usually yes for the games' own saves: copy
the `.srm` file into `mochi/saves/` with exactly the same name as the game file. Resume points
(save states) only work with the same emulator.

**How do I go back to the original system?** Put the original card back in (or write the stock
image).

**Is it safe to remove the second card while on?** Switch off first, then remove it.

## Reporting a problem

Open an [issue](https://github.com/blitz774/mochi-os/issues) with what you did, what happened
and which game, and attach the `mochi/logs/` folder from the card. For a slow game,
`speed.log` and `profile.log` in that folder are the useful ones.

---

## Building from source

Mochi is built on Windows inside **WSL (Ubuntu)**. Nothing needs installing on Windows itself.

```bash
# one-time: build tools inside WSL
sudo apt install -y build-essential gcc-aarch64-linux-gnu unzip wget file rsync bc cpio perl python3 g++ patch git flex bison libssl-dev

bash build/build-kernel.sh    # Linux 7.1 + ROCKNIX RK3326 board support (~/xumm/...)
bash build/build-rootfs.sh    # Buildroot userspace: RetroArch, cores, Mochi launcher
STOCK_IMAGE=/path/to/stock.img bash build/build-os.sh    # -> out/mochi-os.img (+ .sha256)
```

**`STOCK_IMAGE`** is an image of the XU Mini M's original system card (the MagicX stock OS,
or plumOS 1.0). Mochi reuses its bootloader and the two device trees that bootloader reads,
unchanged; they are not included in this repository (see [CREDITS](CREDITS.md#the-vendor-bootloader)). Make
one by reading your original card into a file (e.g. with Win32 Disk Imager "Read", or
`sudo dd if=/dev/sdX of=stock.img bs=4M` on Linux).

| Folder | What's in it |
|---|---|
| [`launcher/`](launcher/) | the Mochi program: Home, menus, in-game menu (`--gwatch`), power service (`--powerd`), Wi-Fi installer (`webd.c`) |
| [`buildroot/`](buildroot/) | Buildroot external tree: config, packages (RetroArch + patch, cores, PPSSPP, cheats, fonts), start-up scripts, web page |
| [`build/`](build/) | build scripts and the card assembler `make_card.py` |
| [`tools/`](tools/) | pure-Python FAT32 writer, reader and checker used by the card assembler |
| [`docs/`](docs/) | release notes, screenshots |

- `bash launcher/preview.sh` renders every screen to PNG on the PC (`out/shots/`). The
  screenshots on this page come from it.
- RetroArch is patched for the rotated panel and the Mochi overlay:
  [`buildroot/package/retroarch/`](buildroot/package/retroarch/).

## Disclaimer

Mochi is a free, unofficial hobby project, provided **"as is", without warranty of any kind**,
express or implied (see sections 11 and 12 of the [GNU GPL](LICENSE)). By installing or using
Mochi you accept that:

- **You use it entirely at your own risk.** The authors and contributors are **not responsible**
  for any damage to your console, memory cards or other devices, for lost or corrupted data
  (games, saves, settings, pictures, music), or for any other problem or loss that comes from
  installing, using or being unable to use Mochi.
- **Installing erases the card.** Back up everything you want to keep first.
- **Performance settings run the processor at its top speeds.** If your console gets unusually
  hot or behaves oddly, stop using it.
- **No games or BIOS files are included or provided.** Only use games and system files you own
  and are allowed to use where you live; you are responsible for what you put on your console.
- **Kids mode and play limits help, but they do not replace a grown-up's supervision.**
- **Mochi is not affiliated with or endorsed by** MagicX or any game company; all trademarks
  belong to their owners (see [Trademarks](CREDITS.md#trademarks)).
- Help is offered on a best-effort basis, with no guarantee of support or updates.

## Credits and licenses

- **Linux** (GPL-2.0) and **ROCKNIX** RK3326 board support and device trees (GPL-2.0 / MIT).
- **RetroArch** and the **libretro** cores (FCEUmm, Snes9x, ParaLLEl N64, Mupen64Plus-Next, Gambatte, gpSP,
  Beetle/Mednafen, PicoDrive, PCSX-ReARMed, PPSSPP, FinalBurn Neo, Stella, ProSystem, Handy,
  blueMSX, Gearcoleco, VecX, DOSBox Pure, fake-08, PokeMini, Game & Watch, melonDS DS), each under its own
  license.
- **Buildroot**, **SDL2**, **Mesa/Panfrost**, **BusyBox**, **wpa_supplicant**.
- Box art: [libretro-thumbnails](https://github.com/libretro-thumbnails). Cheats: libretro
  cheat database. Achievements: [RetroAchievements](https://retroachievements.org).
- **[plumOS for the XU Mini M](https://github.com/game-de-it/XU_MINI_M)** by game-de-it, and
  the MagicX / AmberELEC teams: Mochi grew out of the plumOS XU Mini M work.
- Inter typeface by Rasmus Andersson (OFL-1.1).

**The full list, with every component's license, is in [CREDITS.md](CREDITS.md).**

Mochi's own code is licensed under **GPL-2.0-or-later** ([LICENSE](LICENSE)); the RetroArch
patch follows RetroArch's GPL-3.0-or-later. Because some included emulators (FinalBurn Neo,
Snes9x, PicoDrive, blueMSX) are non-commercial, **Mochi images must not be sold**.

Mochi is a fan project, not affiliated with MagicX, Nintendo, Sony, Sega or any other company.
All trademarks belong to their owners.
