# Mochi 1.0.3

Fixes for PSP buttons and slow starts.

**Download:**
- **You have 1.0.1:** copy `mochi-update-1.0.3.tar` to the card, then **Settings → Update
  Mochi**. Games, saves and settings stay
  ([how](https://github.com/blitz774/mochi-os#updating-mochi-without-losing-saves)).
- **New install, or coming from 1.0.0:** write `mochi-os-1.0.3.img.xz` to a microSD card (4 GB
  or bigger) with balenaEtcher, Rufus or Raspberry Pi Imager. Writing erases the card: copy
  your `mochi` folder (saves, settings) and your games to a computer first.
  [Full steps](https://github.com/blitz774/mochi-os#install-step-by-step).

> Mochi is free, unofficial software, provided as is, without any warranty. See the
> [Disclaimer](https://github.com/blitz774/mochi-os#disclaimer).

---

## Fixed
- **PSP: L and R work.** They did nothing before. L2 and R2 now work as L and R too.
- **PSP: Triangle and Square are no longer swapped.** X (top) is Triangle and Y (left) is
  Square, as on a PSP.
- **Faster start.** 1.0.1 didn't release the card properly when switching off, so it checked
  and repaired the whole card at every start. It now switches off cleanly and checks the card
  only after a real power cut, with the logo on screen. The first start after updating can
  still run one last check.

## Changed
- `mochi/logs/gwatch.log` notes the first press of each button in a game, which helps when
  reporting a button that doesn't work.

## Known limitations
- **Speed varies by game.** Heavy N64, PSP and DS games can slow down.
- **No Dreamcast, Saturn, GameCube, 3DS or PS2.** No built-in Wi-Fi (USB adapter needed), no
  Bluetooth.

## Status
Beta. If something misbehaves, please open an
[issue](https://github.com/blitz774/mochi-os/issues) with the `mochi/logs/` folder from the card.

Credits and licenses: [CREDITS.md](https://github.com/blitz774/mochi-os/blob/main/CREDITS.md).
Mochi is a fan project, not affiliated with MagicX, Nintendo, Sony, Sega or any other company.
No games or BIOS files are included: use your own legally obtained backups.
