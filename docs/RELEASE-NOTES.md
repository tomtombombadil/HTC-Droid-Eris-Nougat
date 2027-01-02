# Release notes

## EriSonic, the music player (runs on the phone since 2027-01-01, still a test build)
Since Android is too slow on this phone, `rockbox/` turns it into a music player instead: the same kernel, no Android, and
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

- **Bluetooth** (build `eris-b6eead94`, typed commands only, not in the menus yet): paired with one speaker, by PIN and the modern way, and played music at
  327 kbit/s without a dropout that the owner could hear. Reconnecting took under a second. Needs no file from HTC.

**Not done or not proven:** battery life, Wi-Fi transfer, Bluetooth range and battery use, video.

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

# Android 7.1.2 (an experiment, no longer the goal)

## First start of Android 7.1.2 on a Droid Eris (2026-12-31, build `eris-0dfb46ca`)
HeroNougat 1.0-beta7 with the Eris kernel started on the first try and reached the home screen.
**This is a test build, not a finished ROM.** Only the phone's `boot` partition is written; Android itself is files on the SD card.

### How long it takes
**Expect a blank screen for minutes. That is normal: do not pull the battery.** Measured once, on a fresh data image, with the CPU at the
bootloader's speed and no graphics chip. Your SD card will change these times.

| After the restart | What happens |
|---|---|
| 0:13 | Windows sees the phone on USB |
| about 0:27 | HeroNougat's logo is drawn (Android's log; it is gone again soon after) |
| about 0:30 to 4:00 | **Screen lit but blank.** Android loads its app system |
| about 1:00 | `adb` answers, so you can watch from a PC: `adb shell getprop sys.boot_completed` prints `1` when it is done |
| about 4:00 | Android turns its own screen on. It can be plain white for about 20 s, then dark |
| by 5:20 | Android reports that the start is complete, but it is still busy |
| about 7:40 | Lock screen seen. The screen had switched itself off after a minute without a touch, so it had to be woken |

**Later starts:** 3:57 until Android reports complete, measured twice (`eris-3b0c7c65` and `eris-4148e4dd`, CPU speed control on). It then stays busy
starting apps for several more minutes; about 10 minutes after the restart it is calm.

- **Dark screen after about 5 minutes? Press the End/Power key once and wait.** It may only be asleep, and at first it reacts slowly.
- Builds before `eris-c1b3c5b7` restart themselves 40 minutes after the start, **also when all is well**. Later ones do not.
- If the HTC logo comes back again and again, hold Volume Down through a restart, then press Volume Up for recovery.

Preparing the SD card, over USB in recovery: `userdata.img` (1 GB) 11 minutes, `system.img` (534 MB) 6 minutes, plus about 1 minute
to check each. Building on GitHub takes about 10 minutes, or 2 when only the Android packaging changed.

### How fast it feels
| Build | CPU | Opening Settings until it can be used |
|---|---|---|
| `eris-0dfb46ca` | fixed at the bootloader's speed | about 15 s (by hand, about 17 minutes after the start) |
| `eris-4148e4dd` | 528 MHz | 13.2 s and 11.4 s (Android's own log, app closed before each) |
| `eris-4148e4dd` | 691 MHz (overclocked by hand) | 11.7 s and 10.7 s (same) |
| `eris-754768af` | 528 MHz, kernel finds free memory faster | 14.1 s, 10.5 s and 8.7 s (same) |

| `eris-754768af` | 691 MHz, messaging, dialer and carrier settings apps off | 10.9 s, 9.4 s and 8.0 s (same) |
| `eris-0d0038df` | memory bus kept at its full 160 MHz | 13.4 s, 10.5 s and 11.7 s (same); start complete after 3:36. No real gain |

**Plain verdict of the phone's owner: too slow for daily use.** The Calculator takes about 12 s the first time, and taps get lost while an app is busy.
The graphics chip is the last thing still to be tried.

**Overclocking:** 576, 614, 653 and 691 MHz each passed one minute of checked work on one phone, with no errors. That does not prove long-term
stability, and other phones may differ. The clock is 31 % faster at 691 MHz, but the test did only about 19 % more work and Settings opened
about 9 % sooner. The build starts at 528 MHz; overclocking is off unless you turn it on.

### What works
Screen, SD card, USB (`adb`), Android's lock screen and home screen. In the test kernel also touch, buttons, trackball and the green light.

### What does not, or is not tested
- No sound, camera, GPS, phone, mobile data or graphics chip: switched off in the Android builds that were started.
- Battery level: Android shows a made-up 42 %, because those builds run without the modem link. **The link itself is solved** (`eris-7e512250`): in
  the small test system the real level, voltage, temperature and date are right. It has not run under Android yet.
- **Do not use the `eris-android` images of builds `eris-3bfb307d` to `eris-9159dedc`:** they stop before anything is drawn (white screen). One was
  tried on the phone. The cause is a memory block with an unsuitable end; it is fixed from `eris-9210d75a` on, checked in an emulator only.
- Wi-Fi: does not work in the first build that was started. From `eris-3b0c7c65` on **it works**: joined a WPA2 network (2.4 GHz only) and reached the
  internet about 12 s after Connect was tapped, HTTPS included. Long use is not tested yet. It needs HTC's
  `Fw1251r1c.bin` from your own phone in `heroart/vendor-raw/` on the SD card.
- The battery does not charge while the Android builds run, even on USB. Charge it in recovery or in the old Android. With the modem link it
  charges (418 mA measured on USB in the test system).
- Settings closes itself when you open Developer options, and on one item under Security.
- The clock starts at midnight on 1 January 1970 and sets itself once Wi-Fi is connected.
