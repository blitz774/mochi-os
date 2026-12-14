# Credits and licenses

Mochi stands on the work of many open-source projects and communities. Thank you!

## Mochi itself

Everything written for Mochi in this repository is licensed under the **GNU General Public
License v2.0 or later** (see [LICENSE](LICENSE)):
the launcher and its services (`launcher/`), the Buildroot external tree, scripts and
configuration (`buildroot/`), the build scripts (`build/`) and the FAT32 tools (`tools/`).

Exceptions:
- `buildroot/package/retroarch/0001-mochi-rotate-output-and-overlay.patch` modifies RetroArch
  and is therefore under RetroArch's license, **GPL-3.0-or-later**.
- `buildroot/package/libretro-melondsds/0001-mochi-touch-peek.patch` modifies melonDS DS and is
  likewise under its license, **GPL-3.0-or-later**.
- `buildroot/package/dsperate/0001-mochi-command-port-and-overlay.patch` (the Mochi menu over
  DS games, the touch-screen peek and the stylus calibration) modifies DSperate and is under its
  license, **GPL-3.0-or-later**.
- The sharp-bilinear shader (`buildroot/rootfs-overlay/usr/share/xumm/shaders/`) is Mochi's own
  single-pass version of the classic *sharp-bilinear* idea from the libretro shader collection
  (originally by Themaister).

Copyright © 2026 blitz774 and the Mochi contributors.

## Where Mochi comes from

- **[plumOS for the XU Mini M](https://github.com/game-de-it/XU_MINI_M)** by **game-de-it**
  and everyone plumOS itself thanks (fishku, Ry, snake, shauninman, Gamma, paletochen,
  GHROTIC and the Retro Handhelds community). Mochi started as a successor project to plumOS. Studying plumOS v1.0
  taught us how this console boots, its partitions, its controls and its quirks. Mochi is a new
  system and contains no plumOS code, but it would not exist without that groundwork.
- **MagicX**, maker of the XU Mini M, and the **[AmberELEC](https://github.com/AmberELEC)** team,
  whose distribution the stock firmware is built on.
- **[ROCKNIX](https://github.com/ROCKNIX/distribution)**: Mochi's kernel uses ROCKNIX's RK3326
  board support (kernel patch sets, device trees, generic DSI panel driver, kernel
  configuration). Downloaded at build time by `build/build-kernel.sh`. GPL-2.0, device trees
  GPL-2.0+ OR MIT. Mochi's choice of emulators for this chip (DSperate for DS, standalone
  PPSSPP for PSP) also follows ROCKNIX's RK3326 setup.

## The vendor bootloader

The XU Mini M starts through the bootloader on its original card (Rockchip's loader and
MagicX's U-Boot). It is **not** in this repository. To make a Mochi card, `build/make_card.py`
copies it, and the two device-tree files it reads, unchanged from a stock card image. The
release image contains those unchanged copies so the card can start; they belong to their
owners (U-Boot is GPL-2.0, the Rockchip loader is Rockchip's). Mochi's boot logo and charging
screens are Mochi's own drawings.

## Source code

Mochi's own source code is this repository. Every other program in a Mochi image is built by
Buildroot from its official release; the exact versions, and Mochi's patches to them, are in
[`buildroot/`](buildroot/) and [`build/`](build/). If you would like the complete source code for
the open-source software in a Mochi release, open an
[issue](https://github.com/blitz774/mochi-os/issues) and it will be provided, for at least three
years after that release. (The vendor bootloader above is passed on unchanged and is not
covered by this.)

## System software (built from source by Buildroot)

| Project | Used for | License |
|---|---|---|
| [Linux](https://kernel.org) 7.1 | kernel | GPL-2.0 |
| [Buildroot](https://buildroot.org) 2026.11 | builds the whole system | GPL-2.0 |
| [glibc](https://www.gnu.org/software/libc/) | C library | LGPL-2.1+ |
| [BusyBox](https://busybox.net) | init, shell, tools | GPL-2.0 |
| [Mesa](https://mesa3d.org) (Panfrost) | open-source Mali GPU driver | MIT |
| [libdrm](https://gitlab.freedesktop.org/mesa/drm) | display access | MIT |
| [SDL2](https://libsdl.org), SDL2_ttf, SDL2_image, SDL2_mixer | launcher graphics, input, text, pictures, music player | zlib |
| dr_mp3 and dr_flac (David Reid), stb_vorbis (Sean Barrett), inside SDL2_mixer | MP3 / FLAC / Ogg playback | public domain or MIT-0 / MIT |
| [libjpeg-turbo](https://libjpeg-turbo.org) | JPG wallpapers | IJG / BSD-3-Clause / zlib |
| [FreeType](https://freetype.org), [libpng](http://www.libpng.org), [zlib](https://zlib.net) | fonts, pictures, compression | FTL / libpng / zlib |
| [ALSA](https://alsa-project.org) lib + utils | audio, volume | LGPL-2.1 / GPL-2.0 |
| [wpa_supplicant](https://w1.fi/wpa_supplicant/) | Wi-Fi | BSD-3-Clause |
| [curl](https://curl.se) + [Mbed TLS](https://www.trustedfirmware.org/projects/mbed-tls/) | covers, RetroAchievements | curl / Apache-2.0 |
| [linux-firmware](https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git), wireless-regdb, ca-certificates | Wi-Fi adapter firmware, regulatory data, TLS roots | redistributable (per file) / ISC / MPL-2.0 |
| dosfstools, exfatprogs, evtest, libevdev | card and input tools | GPL / MIT |

## Fonts

- **[Inter](https://github.com/rsms/inter)** by Rasmus Andersson, the interface typeface.
  SIL Open Font License 1.1.
- **[DejaVu](https://dejavu-fonts.github.io)**, the fallback font. Bitstream Vera license / public domain.

## Emulation

**[RetroArch](https://github.com/libretro/RetroArch)** v1.20.0 (GPL-3.0+) by the libretro team
runs most systems; Mochi patches it for the rotated screen and its own in-game menu overlay.

The emulators (libretro cores), each downloaded and built from its own repository:

| System(s) | Core | Repository | License |
|---|---|---|---|
| NES | FCEUmm | [libretro/libretro-fceumm](https://github.com/libretro/libretro-fceumm) | GPL-2.0 |
| SNES | Snes9x 2010 | [libretro/snes9x2010](https://github.com/libretro/snes9x2010) | Snes9x license (non-commercial) |
| Game Boy / Color | Gambatte | [libretro/gambatte-libretro](https://github.com/libretro/gambatte-libretro) | GPL-2.0 |
| Game Boy Advance | gpSP | [libretro/gpsp](https://github.com/libretro/gpsp) | GPL-2.0 |
| Nintendo DS | DSperate (by beebono; standalone, Mochi's DS emulator), with its bundled code (FreeBIOS, FAAD2, teakra, ENet, libslirp, miniz, stb_image, melonDS's DSP programs) | [beebono/DSperate](https://github.com/beebono/DSperate) | GPL-3.0 (FreeBIOS and the analog-control codes under their own terms, see its repo) |
| Nintendo DS (included, not used by default) | melonDS DS (by JesseTG), built on melonDS (by Arisotura and the melonDS team) | [JesseTG/melonds-ds](https://github.com/JesseTG/melonds-ds), [melonDS-emu/melonDS](https://github.com/melonDS-emu/melonDS) | GPL-3.0 |
| Nintendo 64 | ParaLLEl N64 (with the Rice renderer), built on Mupen64Plus | [libretro/parallel-n64](https://github.com/libretro/parallel-n64) | GPL-2.0 (renderers under their own terms, see its repo) |
| Nintendo 64 (included, not used by default) | Mupen64Plus-Next | [libretro/mupen64plus-libretro-nx](https://github.com/libretro/mupen64plus-libretro-nx) | GPL-2.0 |
| Virtual Boy | Beetle VB | [libretro/beetle-vb-libretro](https://github.com/libretro/beetle-vb-libretro) | GPL-2.0 |
| Pokémon mini | PokeMini | [libretro/PokeMini](https://github.com/libretro/PokeMini) | GPL-3.0 |
| Game & Watch | gw-libretro | [libretro/gw-libretro](https://github.com/libretro/gw-libretro) | see repository |
| Genesis, Sega CD, 32X, Master System, Game Gear, SG-1000 | PicoDrive | [libretro/picodrive](https://github.com/libretro/picodrive) | PicoDrive license (non-commercial) |
| PlayStation | PCSX-ReARMed | [libretro/pcsx_rearmed](https://github.com/libretro/pcsx_rearmed) | GPL-2.0 |
| PSP | PPSSPP v1.20.4 by Henrik Rydgård and contributors (standalone PPSSPP, and the libretro core as an alternative), with the FFmpeg libraries it bundles for PSP video and sound | [hrydgard/ppsspp](https://github.com/hrydgard/ppsspp), [FFmpeg](https://ffmpeg.org) | GPL-2.0+ (FFmpeg LGPL-2.1+) |
| PC Engine / CD | Beetle PCE Fast | [libretro/beetle-pce-fast-libretro](https://github.com/libretro/beetle-pce-fast-libretro) | GPL-2.0 |
| Neo Geo Pocket / Color | Beetle NeoPop | [libretro/beetle-ngp-libretro](https://github.com/libretro/beetle-ngp-libretro) | GPL-2.0 |
| WonderSwan / Color | Beetle WonderSwan | [libretro/beetle-wswan-libretro](https://github.com/libretro/beetle-wswan-libretro) | GPL-2.0 |
| Atari 2600 | Stella 2014 | [libretro/stella2014-libretro](https://github.com/libretro/stella2014-libretro) | GPL-2.0 |
| Atari 7800 | ProSystem | [libretro/prosystem-libretro](https://github.com/libretro/prosystem-libretro) | GPL-2.0 |
| Atari Lynx | Handy | [libretro/libretro-handy](https://github.com/libretro/libretro-handy) | zlib |
| Arcade, Neo Geo | FinalBurn Neo | [libretro/FBNeo](https://github.com/libretro/FBNeo) | FBNeo license (non-commercial) |
| MSX | blueMSX | [libretro/blueMSX-libretro](https://github.com/libretro/blueMSX-libretro) | blueMSX license (non-commercial) |
| ColecoVision | Gearcoleco | [drhelius/Gearcoleco](https://github.com/drhelius/Gearcoleco) | GPL-3.0 |
| Vectrex | VecX | [libretro/libretro-vecx](https://github.com/libretro/libretro-vecx) | see repository |
| DOS | DOSBox Pure | [libretro/dosbox-pure](https://github.com/libretro/dosbox-pure) | GPL-2.0 |
| PICO-8 | fake-08 | [jtothebell/fake-08](https://github.com/jtothebell/fake-08) | MIT |

The licenses in this table are a summary; each repository's own license file is what counts.

> **Non-commercial:** FinalBurn Neo, Snes9x, PicoDrive and blueMSX may not be used
> commercially. **Mochi card images must not be sold** or bundled with hardware for sale.

## Data and services

- **Cheats and game info:** [libretro-database](https://github.com/libretro/libretro-database)
  cheat files and game catalogue (year, developer, publisher, genre, players), CC-BY-SA-4.0,
  built into the system.
- **Arcade game names:** FinalBurn Neo's own DAT file.
- **Box art:** [libretro-thumbnails](https://github.com/libretro-thumbnails), downloaded by
  your console from GitHub when you ask for covers; not part of Mochi.
- **Achievements:** [RetroAchievements](https://retroachievements.org) and its contributors,
  a free online service used when you sign in.
- **Clock:** [pool.ntp.org](https://www.ntppool.org) and Google Public NTP.

## Trademarks

Mochi is an independent fan project. It is not affiliated with or endorsed by MagicX,
Nintendo, Sony, Sega, SNK, NEC, Bandai, Atari, Microsoft, Coleco, Lexaloffle or any other
company. All trademarks belong to their owners. No games, BIOS files or other copyrighted
content are included.
