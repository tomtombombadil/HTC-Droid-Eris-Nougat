# Release notes

## EriSonic, the music player (runs on the phone since 2027-01-01, still a test version)
A Linux kernel, no Android, and
[Rockbox](https://www.rockbox.org) from the SD card, with an interface of its own in the style of an iPod.
Build: Actions > rockbox > `eris-player`, plus `eris-player-boot.img` from `eris-kernel`.

**Seen on the phone:**
- It starts by itself. HTC's white bootloader screen shows for about 5 s, then it is dark for about 2 s, then a start animation (the dwarf planet Eris with a
  record for a ring) runs for 5 s while the player loads. Filmed: first page about 12 s after the white screen appears.
- WAV, MP3, FLAC, OGG and Opus played one after the other (five test files, 44.1 and 48 kHz) without a gap in the sound driver's counters. The
  processor was 8 to 18 % busy, 29 % for Opus. Headphones work. Loud bass distorted at first; the equalizer
  presets now leave room for what they boost.
- **Songs over USB:** the phone lends its SD card to the PC as an ordinary drive, without an extra Windows driver. Copying runs at about 2.3 to 2.8 MB/s.
  Eject the drive in Windows and the player comes back by itself.
- The battery charges on USB while the player runs.
- **Playlists and removing music** on the phone itself: hold a song, album, artist or playlist. Dark mode under Settings. Tested on the stand-in phone.
- Waking the screen no longer interrupts the music.
- **Lock:** a tap on End locks, only another tap unlocks. A screen that went dark by itself also wakes from a touch.
- **Deep sleep:** the processor's power is cut when nothing plays, and the power key ends it. On by default since build `feee71e3`.
  The screen is on 0.7 s after the phone wakes. The longest sleep so far is 27 s, and battery life is not measured yet.
- **Switching off:** holding End works with the cable out.

- **Bluetooth** (Settings > Bluetooth): paired with one speaker, by PIN and the modern way, and played music at 327 kbit/s without a dropout that the owner
  could hear. Its pause, next and previous buttons work. The phone connects to the last speaker by itself after a start and keeps trying while the speaker is still starting up.
  Needs no file from HTC.
- **Songs over Wi-Fi** (Music > Add Music, or the Wi-Fi sign at the top): the phone shows an address and a 4-digit code. A browser on the same network then shows
  the folders: drag songs in, make folders, delete. About 0.7 MB/s. The page uses plain http, so others in the same network could listen in. Wi-Fi is on only while its page is open.
  Wi-Fi passwords are kept readable on the SD card. Needs one file from your own phone, see the README.

**Not done or not proven:** battery life, sleeps longer than 27 s, Bluetooth range and battery use, other speakers and headphones, video.

**Licence:** the player is Rockbox (GPL version 2 or later) with the changes in `rockbox/htc-eris.patch`; `rockbox/build.sh` builds it from Rockbox's own
source. The licence texts are on the card in `.rockbox/docs`. The font is Inter (SIL Open Font License).

| Key | In the player |
|---|---|
| Touch, trackball | move through the lists and choose |
| Call key, trackball click | play, pause, choose |
| Home / Search | first page / Songs |
| Menu, Back | back |
| End | lock, unlock; hold it to switch the phone off |
| Volume keys | volume, also with the screen off |

## Android 7.1.2 (retired)
The first goal of this project started on the phone on 2026-12-31 but was too slow: opening Settings took 8 to 15 seconds. Its start-up times, measurements and known
problems are in the [release notes of the tag `android-7.1-final`](https://github.com/tomtombombadil/EriSonic/blob/android-7.1-final/docs/RELEASE-NOTES.md).
