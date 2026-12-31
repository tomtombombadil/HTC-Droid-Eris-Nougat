# Release notes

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

- **Dark screen after about 5 minutes? Press the End/Power key once and wait.** It may only be asleep, and at first it reacts slowly.
- If the start gets stuck, this test build restarts itself 40 minutes after the start at the latest. **It also does that when all is well.**
- If the HTC logo comes back again and again, hold Volume Down through a restart, then press Volume Up for recovery.

Preparing the SD card, over USB in recovery: `userdata.img` (1 GB) 11 minutes, `system.img` (534 MB) 6 minutes, plus about 1 minute
to check each. Building on GitHub takes about 10 minutes, or 2 when only the Android packaging changed.

### How fast it feels
| Build | CPU | Opening Settings until it can be used |
|---|---|---|
| `eris-0dfb46ca` | fixed at the bootloader's speed | about 15 s (by hand, about 17 minutes after the start) |

### What works
Screen, SD card, USB (`adb`), Android's lock screen and home screen. In the test kernel also touch, buttons, trackball and the green light.

### What does not, or is not tested
- No sound, camera, GPS, phone, mobile data or graphics chip: switched off in this build.
- Battery level: Android shows a made-up 42 %. The modem link it needs makes the modem reset this phone, so it is off.
- Wi-Fi: does not work in this build. A fix is built but not tested.
- The clock starts at midnight on 1 January 1970.
