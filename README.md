# EriSonic

**EriSonic turns the HTC Droid Eris, a Verizon phone from 2009, into a stand-alone music player.** It starts straight into your music: no Android,
no phone functions. Underneath are a current Linux kernel (7.3.8) and [Rockbox](https://www.rockbox.org), which plays the songs. The interface is
its own, in the style of a classic pocket player.

![Four screens of EriSonic: first page, albums, Now Playing, and the Music page in dark mode](docs/images/erisonic.png)

*Pictures from the automatic test on a stand-in phone, with made-up songs.*

> **This is a test build, tried on one phone.** It replaces what is on the phone's `boot` partition. Save that partition first and make sure you can get into
> recovery. You do this at your own risk.

## What it does

| | Status |
|---|---|
| WAV, MP3, FLAC, OGG, Opus | Works |
| Artists, albums, songs, covers, shuffle, playlists, equalizer, dark mode | Works |
| Headphones and the phone's speaker | Works |
| Adding songs over USB: the phone shows up as a drive on the PC | Works |
| Removing songs and making playlists on the phone itself | Works |
| Deep sleep when nothing plays | Works. Battery life is not measured yet |
| Bluetooth speakers and headphones (Settings > Bluetooth) | Pairing and music work with the one speaker tried. The page in the menus is new: tested on the stand-in phone only |
| Adding songs over Wi-Fi (Music > Add Music): the phone shows an address, you open it in a browser and drag songs onto the page | New. Finds networks on the phone; the rest was tested on the stand-in phone only |
| Video | Not done |

Start-up times, keys and known problems are in the [release notes](docs/RELEASE-NOTES.md).

## Trying it
You need a Droid Eris with a custom recovery that answers to `adb` (RA 1.6.2 is the one used here), an SD card, a Windows PC with Google's
platform-tools, and a battery at 50 % or more.

1. **Save the whole phone first** with the recovery's NAND backup, and copy the backup to the PC.
2. Read the rules and the first four steps in [CLAUDE.md](CLAUDE.md). They check that your phone matches this one. The Eris comes with different memory
   and screen parts, and only one combination has been tried.
3. Download the builds (GitHub asks you to log in): Actions > **rockbox** > newest green run > `eris-player`, and Actions > **build** > newest green run > `eris-kernel`.
   Unpack `eris-kernel` into the folder `out` of this repository.
4. Unpack `eris-player-sdcard.zip` into the root of the SD card. Put your songs in a folder named `Music`.
5. For Wi-Fi only: copy `/system/etc/wifi/Fw1251r1c.bin` from your own phone to `eris-player/firmware/ti-connectivity/wl1251-fw.bin` on the SD card. It belongs to HTC/TI and is not in the builds.
6. With the phone in recovery: `.\tools\Install-ErisTestBoot.ps1 -Image .\out\eris-player-boot.img`. It checks the phone, saves the original `boot` partition
   on its first run, writes only `boot`, and reads it back.

To go back, start the recovery and run `.\tools\Install-ErisTestBoot.ps1 -Restore`. Nothing else on the phone is written.

## Where it comes from
The project began as a port of [HeroNougat](https://github.com/outhud/heronougat), Android 7.1.2 for the GSM HTC Hero. It started on the Eris but was too slow for daily
use, so it was retired. The last version with Android, including its build scripts and measurements, is the tag
[`android-7.1-final`](https://github.com/tomtombombadil/EriSonic/tree/android-7.1-final).

## What is where

| Folder | What |
|---|---|
| `rockbox/` | The player: changes to Rockbox, build script, Bluetooth and Wi-Fi programs, and the tests on a stand-in phone |
| `patches/` | The Eris changes to the HeroNougat kernel: board, memory layout, screen, touch, sound, USB drive, sleep, Bluetooth, Wi-Fi |
| `boot/` | What starts on the phone: the player's start script, the start animation, and a small test system |
| `tools/` | PowerShell scripts for the PC the phone is connected to |
| `ci/`, `.github/` | The builds, which run on GitHub Actions |
| `docs/HARDWARE.md` | What is known about the Eris hardware, and where each fact comes from |
| `docs/RELEASE-NOTES.md` | What works, what does not, and measured times |
| `CLAUDE.md` | Working notes: rules, steps, results, and how to read a failed start. The project is developed with Claude Code |

## Credits and licences
- **[Rockbox](https://www.rockbox.org)** decodes and plays the music. EriSonic is a changed version of it, under the GPL, version 2 or later. It is not an official Rockbox release.
- **[HeroNougat](https://github.com/outhud/heronougat)** by outhud: the kernel work for the HTC Hero that all of this builds on. Kernel patches are GPL-2.0, as the kernel.
- **[BlueZ](http://www.bluez.org)'s libsbc** (LGPL) packs the music for Bluetooth. **[wpa_supplicant](https://w1.fi/wpa_supplicant/)** (BSD) and **libnl** (LGPL) join Wi-Fi networks. The font is **Inter** (SIL Open Font License).
- HTC's own files are not in this repository and must not be added to it.

EriSonic is a hobby project, not connected to HTC, Verizon or Apple.
