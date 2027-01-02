# EriSonic: a music player for the Droid Eris

The goal since 2027-01-01 is **EriSonic**, the music player. The repository was called `HTC-Droid-Eris-Nougat` until then; the folder on Tom's PC still is.

First goal (reached, too slow to use): HeroNougat (Android 7.1.2_r39, Linux 7.3.8) running on Tom's HTC Droid Eris, so he can see how fast it feels and
which apps work. Written on 2026-12-25 without access to the phone. **Everything below marked "unproven" is
an expectation, not a result.** Update this file as things are proven or disproven.

## Rules
1. **Write only the `boot` partition**, with `tools/Install-ErisTestBoot.ps1`. Never write or erase the bootloader
   (HBOOT), `radio`, `recovery`, `misc`, `system`, `cache` or `userdata`. No RUU, no S-OFF, no replacement HBOOT.
   Recovery is the way back from every failed start, so it stays untouched.
2. Tom gave standing permission on 2026-12-31 to flash test images to `boot` without asking (`-Force` is fine for that). Say what the
   image is and what should happen. Later that day Tom also allowed flashing
   the whole Android image (boot, system, all of it). HeroNougat does not need that: its system and data are files on the SD card, so
   only `boot` is written. HBOOT, radio, recovery and misc are not part of that image and stay untouched.
3. Do not flash anything until steps 1 to 4 are done.
4. Battery at 50 % or more before a flash.
5. The PC is Windows: PowerShell only, no bash or Linux commands. Python only in a venv, installed with
   `python -m pip install`. Console text never in DarkGreen, DarkBlue or Black.
6. Do not clone the Linux source on Windows: it has file names Windows cannot store. Change the kernel by changing
   `patches/`, push, and take the result from GitHub Actions. To see a kernel source file, read it on GitHub.
7. Never commit HTC's files, `phone-backup/`, `logs/` or reports (they can hold serial numbers). `.gitignore` covers them.
8. One change per test boot. Keep every log.

## The phone
HTC Droid Eris, Verizon (CDMA). MacRom MR6 (Android 2.3.4). `PB00100 XC SHIP S-ON`, `HBOOT-1.46.0000 (PB0010000)`,
`MICROP-0111`, `TOUCH PANEL-MELFAS_45_17`, `RADIO-2.42.01.04.27`. Recovery: `RA-eris-v1.6.2`.
A NAND backup is on the SD card (made without the ext part, which this card does not have).

- **Recovery:** power off (pull the battery if needed), hold Volume Down + Power, then Volume Up. Proven by Tom.
- **USB:** `VID_0BB4`; `PID_0C98` = MR6 with adb + storage (seen 2026-12-31; `0C99` was expected), `PID_0FF9` = storage only (unproven). Turn on Settings > Applications >
  Development > USB debugging. If Windows has no driver: Google USB Driver, "Have Disk", "Android ADB Interface".
- `fastboot boot` (try a kernel without writing it) is expected to be refused by this S-ON bootloader. Harmless to try.

`docs/HARDWARE.md` has the addresses, pins and sources. The most important one: **the Eris RAM starts at 0x11200000,
the Hero's at 0x19200000.** A Hero boot image can not work here. The community 2.6.35 Eris kernel also has the Hero's
addresses and is wrong; HTC's 2.6.29 source is the reference.

## Steps
**Status 2026-12-31:** steps 1 to 4 done, every value as expected. Step 5: Linux runs and stays up (test boot 4).
- **Test boot 1** (`eris-284a36a3`; log `logs/20261231-161610`, photos `logs/testboot1-photos/run2`). Proven: the kernel starts, both
  RAM parts are used, text on the screen, touch panel, MicroP, accelerometer and the USB serial port (COM4) are found, log readable.
  Failed: a hard reset without panic text about 2.1 to 2.4 s after start, in a loop.
- **Cause of the resets: the modem.** It resets the phone about 1.2 s after our kernel announces itself with RPCINIT and RUN
  (`smd.c`, `smd_core_init`). `hero_crumb.smsm=9` (announce INIT and SMDINIT only) was the workaround up to build 3bfb307.
  **Solved** (patch 6, `eris-7e512250`, `logs/testboot9`): the Eris modem (AMSS 4410) keeps the buffer of each channel in its own shared
  memory item, the Hero's code expected one big item, so the RPC channel we had announced never opened. With patch 6 the full
  announcement is fine: no reset in 180 s, **battery 61 %, 3894 mV, 24.5 C, charging with 418 mA**, clock gives the right date.
  The modem also swaps two voltage fields compared with the Hero's.
- Test boots 2 to 4 are image 1 with a changed header or device tree, made on the PC (`out\eris-test*.img`), changes added up:
  2 = both card controllers off (loops), 3 = + `hero_clk.off_unused=0 initcall_debug ignore_loglevel` (loops),
  **4 = + `hero_crumb.smsm=9`: stays up.** `/init` runs, green light on, touch and buttons change the screen (seen by Tom).
  Not separated yet: whether the card controllers and the clock switch-off are fine with `smsm=9`.
- In test 4 COM4 appears but writes to it time out: the USB shell does not answer. The screen is flooded by raw input events, probably
  the accelerometer, which hides the "LINUX IS RUNNING" text.
- **Test boot 5** (`eris-2aefc53a`, from Actions; `logs/testboot5`): the log-in workaround is built in, card controllers and clock switch-off
  are on again: all fine, no reset. **USB shell works** (COM4). **SD card works**: 50 MHz, 4 bits, about 13 MB/s, no errors, log saved to it.
  Touch gives sensible positions. Keys, trackball and power key raise interrupts (their events were not shown: `hexdump` buffered them).
  Restart into recovery worked by itself in test 4.
- **Test boot 6** (`eris-dbbbec48`): the "answer" of the Wi-Fi chip is all zeros. Cause (not yet proven): pins 51 to 56 and 29 are
  never set up; HeroNougat leaves that to the Hero's bootloader. Patch 4 now sets them as HTC's kernel does. The voltage label
  tried in this image made no difference and is back at 1.8 V.
- Android: `ci/build-android.sh` (job `android`) makes `boot.img` and `system.img`; `userdata.img` is HeroNougat's own. The release has
  only `gralloc.herohw3d`, which draws in software when there is no GPU. `heroart/userdata.img` is on the SD card, checked by MD5.
- **Android boots** (`logs/android1`, boot image `eris-0dfb46ca`, first try, 2026-12-31 17:26:42): complete by 5:20, lock screen, then the home
  screen (seen by Tom). Times are in `docs/RELEASE-NOTES.md`: keep them up to date. This image has no Wi-Fi pins; the other build of the
  same commit (`out\eris-android-0dfb46ca`) has them, not tried yet.
- Speed: Settings took about 15 s to open with `hero_acpu.enable=0` (Tom). `eris-3b0c7c65` (`logs/android2`) has speed control on: 528 MHz, no PLL or
  voltage failures. But the bootloader already leaves the CPU at 480 MHz, so that is only 10 % more. Second start: complete after 3:57.
- **Overclocking: allowed by Tom on 2026-12-31.** `hero_acpu.oc_khz=691200` adds 576, 614.4, 652.8 and 691.2 MHz, used only after
  `oc_allow=1`. Test each step under load before setting `ro.hero.oc_max`.
  **All four passed** 60 s each of checked md5/gzip work (`eris-4148e4dd`, `logs/android3`), 0 PLL or voltage failures. Gain is small: rounds per
  minute 16 > 19, Settings 13.2/11.4 s at 528 MHz, 11.7/10.7 s at 691 MHz. Long-term stability is not proven.
- At rest with the screen on the CPU is 98 % idle. During the start it swaps a lot (zram), system time up to 47 %: memory is the next thing to improve.
- **Slow kernel found** (`logs/android6`, build e2efd81 with CONFIG_PROFILING and `profile=4`): with Android running, 78 % of the kernel time of a pipe
  was in `get_page_from_freelist`: no free unmovable pages, so `try_to_claim_block` scans a 4 MB page block for nearly every page. After
  `echo 1 > /proc/sys/vm/compact_memory`: 4 MB through a pipe 2.4 > 0.39 s, Settings 10.0/10.3 s (before: 11.4 to 16.0 s). **Fixed** by
  `CONFIG_PAGE_BLOCK_MAX_ORDER=6` (`eris-754768af`, `logs/android7`): pipe 0.46 s, 50 program starts 2.1 > 1.14 s, Settings 14.1/10.5/8.7 s. HTC's kernel in recovery is the reference for such tests.
- Did not help: compiling Settings (`cmd package compile -m speed`), dropping caches.
- PROFILING changes all 77 modules: such a build needs its own `system.img` on the card. Any kernel config change can: compare the modules.
- **Android with modem link + sound + graphics driver fails** (`eris-45ae1f8c` `boot.img`, `logs/android9-link`, 22:44): white screen, never on USB.
  **Cause, found in the emulator** (`.github/workflows/emulate.yml`): every Android kernel from 3bfb307 on dies in `cpu_v6_set_pte_ext` while it sets
  up memory, each time, with two-chip RAM only. The extra block ended at 0x27ff0000, so the 24 MB CMA reserve (free to sit on 256 KB steps since
  `PAGE_BLOCK_MAX_ORDER=6`) was not on a 2 MB step. The block now ends at 0x27e00000 (30 MB). The test kernel has another CMA size and was fine.
  **Start every new Android kernel in the emulator before flashing it** (`rescue-test` does that). Since then there is one
  image per change: `boot.img` (link), `boot-sound.img`, `boot-gpu.img`. Try them in that order.
- **Rescue** (patch 7, works in the emulator, not yet tried on the phone): a start that does not last 60 s counts as bad; after three in a row the kernel restarts into recovery by itself
  (`hero_crumb.rescue=N`, 0 = off). The log line `hero_crumb:` says "bad starts before N". Older images still need Volume Down.
- Without `hero_crumb.life` Android stays up. The life restart went straight back to Android, not to recovery.
- **Wi-Fi scan works** (`eris-3b0c7c65`): firmware Rev 4.0.4.3.5 boots, 13 entries in the scan list. **Internet works** (`eris-4148e4dd`, WPA2/CCMP,
  2.4 GHz: address, DNS, HTTPS, clock set from the network). `svc wifi enable` needs `su 0` in the adb shell.
- Starting any `app_process` command (`am`, `input`, `svc`) takes seconds: allow for that in scripts, and read times from `logcat -b events`.
- **Wi-Fi: the pins were the cause.** With them set (`testboot7`) the kernel finds the WL1251, and Android has `wlan0`. Firmware:
  `heroart/vendor-raw/Fw1251r1c.bin` on the SD card, same file as the Hero's.
- Kernels before patch 6 do not charge the battery (100 to 89 % in about 75 minutes on USB). Recovery charges slowly: about 1 % in 5 minutes.
- Settings > Developer options crashes (no USB service in this Android), and so does an item under Security (no certificate installer).
- A blank screen after the start can simply be Android's 1-minute screen timeout (`dumpsys power`: Asleep). `screencap` gave empty files.
- `hero_mddi` is a module in the release kernel, so its switches on the kernel command line have no effect there (`panel_power_off` was 1).
  They belong on the `insmod` line in `hero-modules.rc`.
- `hero_crumb.life=2400` restarts Android after 40 minutes even when all is well. Remove it once starts are reliable.
- Memory: patch 4 gives Linux 32 MB more on two-chip phones (0x26000000 on, from build 3bfb307). Not yet seen running in Android.
- **Memory bus kept at 160 MHz** (`eris-0d0038df`, `logs/android8`): no real gain. Settings 13.4/10.5/11.7 s, Calculator 5.8/6.5 s.
- **Tom's verdict on Android's speed: unusable** (Calculator about 12 s on first opening, taps get lost). If the graphics chip does not change that
  a lot, the phone becomes a music player.
- Graphics chip: node and driver are in from 3bfb307. `boot-gpu.img` switches it on; it needs the library from your own phone, adapted by
  `tools/Convert-ErisGpuLibrary.ps1`, as `/data/eris-gpu/libGLES_qcom.so`. It only joins windows together; apps still draw in software.
- **The player is called EriSonic** (Tom, 2027-01-01; capital S). Start screen, first page, README.
- **Music player** (from 53b9b54): `eris-player-boot.img` is the test kernel with sound and `boot/player-init`, which starts Rockbox from
  `eris-player/` on the SD card. `rockbox/` holds the patch and build script (job `rockbox`), based on Rockbox's HiBy R3 Pro II version.
  When Rockbox ends, the phone restarts into recovery; the log is `eris-player/last-log.txt`.
- **The player runs on a stand-in phone** in every `rockbox` build (`rockbox/test/`: ARM emulator, made-up screen, touch, keys, sound card with a clock; pictures in
  `screens/`). Menus, taps, keys, volume, and WAV/MP3/FLAC/OGG/Opus work there. On the phone: not tried. Two traps: do not start it through
  `ld-linux.so.3` by hand (it lies in the middle of the player's memory), and `-unsigned` seek distances break with 64-bit file positions (OGG was skipped).
- **The player runs on the phone** (2027-01-01, `logs/player2`, `logs/player3`): `13d79cd3` plays all five formats, 4529 DSP events, 0 xruns, 0 missed;
  CPU at 528 MHz 8 to 18 %, Opus 29 %; charges on USB. Interface like an iPod (own code: `apps/eris_ui.c`, `eris_library.c` in `rockbox/htc-eris.patch`): `9edc84d7`.
- **USB drive proven** (`0e5c7618`, patch 9): `1D6B:0106` = serial (COM6) + disk, Windows' own drivers. 2.8 MB/s. Eject in Windows brings the player back.
- Player back to recovery over serial: `echo 1 > /tmp/end; kill -9 $(cat /tmp/pid)`, adb answers after about 19 s.
- **Power-off** (patch 10, `22f53624`, `logs/player4`): USB gone 5 s after the command and not back within 24 s, screen dark, green light still on.
  Off or hung is not proven yet: the power key has to start it.
- **Deep sleep is a must-have for Tom** (a player that drains while idle is useless). Patches 11, 12, 14 (`hero_suspend.c`): `echo mem > /sys/power/state`. Test
  with `hero_suspend.max_s=10` and the cable in. `mode=0` = without the modem. Result in `/sys/module/hero_suspend/parameters/last`. Then measure the drain.
  - `mode=0` works (woken by the timer). `mode=1` on `0fc3172a` (`logs/player6`): rc -110, modem state `00010029` has no RUN (0x100).
  - **Cause, seen on MR6's kernel** (`logs/mr6-sleep`): this modem reports RUN only after the first clock exchange (apps TIMEWAIT, modem writes its clock, apps
    TIMEINIT, modem state becomes `00010d29`). After that MR6 cuts the processor's power about 20 times a second with the screen off, cable in, and wakes
    each time. Patch 14 does the exchange.
  - **Solved: the sleep hung on waking** because the processor's peripheral port register (CP15 c15,c2,4 = 0x80000016, set only by the bootloader) is
    lost with the power; every interrupt and clock register then reads nonsense. Patch 19 saves and restores it. The clock was not the cause.
    Proven on `42a75af7` (`logs/player13`, `logs/player15`): sleeps of up to 19 s, `collapsed 1`, music and SD card fine afterwards.
  - **The power key ends the sleep** (Tom, cable out, `logs/player15/last-log.txt`): reason 0x4, pin 20, three times of three. But the tap is over before
    Linux listens, so the player stayed locked and slept again. Since `41f1cd2b` the player reads the reason and unlocks: proven by Tom (`logs/player17`, 20.6 s asleep, screen on 0.7 s after waking).
  - **After sleeping with the cable really out the USB PHY is silent** (`ULPI write ... timed out`), the PC sees nothing until a restart. Not reproducible with
    `ci_hdrc_hero.vbus_off=1`. Patch 20 resets the PHY once; not yet proven: after one sleep without the cable USB came back without it.
  - `hero_suspend.mode=1` is on the command line of the player image since `feee71e3`; the driver's own default is 0. Read `last` before calling a sleep a success.
  - With the cable in the modem ends a sleep after 10 to 27 s (reason 0x1). Longer than 27 s is not proven yet. Battery test: start values in `logs/drain2`.
  - /proc/uptime counts the time asleep, the time stamps in dmesg do not.
- **Lock** (Tom): a power tap locks, only a power tap unlocks; a touch lights a screen that went dark by itself. Proven on the phone.
- Holding the power key switches off (Tom; cable out). With the cable in Rockbox ignored it; changed in `41f1cd2b`. A switch-off saves `eris-player/last-log.txt`.
- **No Rockbox logo on the player** (Tom). GPL v2 or later: keep the notices and licence texts, offer the source. Credit: Settings > About.
- Gaps in the test rig came from the slow disk of the test servers: its files are in memory now, 4 of 4 runs without a gap.
- **Start animation** (`boot/splash`, filmed on the phone, `logs/splash2`): own program without libraries in the ramdisk, 17 to 19 pictures a second. Starts 3.4 s
  after the kernel, at least 5 s, until the player's first page is ready; a key or a touch skips it (not tried). `/tmp/splash-end` = finish, `/tmp/splash-now` = at once.
  The name on it is `name.h`, made by `New-SplashName.ps1 -Text EriSonic -Accent 3`. Preview on the PC: compile with `-DPREVIEW`. `loglevel=1` hides the kernel's text.
  The white screen of about 5 s before it is HTC's bootloader and stays.
- **Interface** (Tom, 2027-01-01): first page Music, Now Playing, Shuffle Songs, Settings. Every list has rows of 60 pixels with 24 point text (Tom: 44 was too small, 86 too large); Add Music and Remove Music are in the Music menu. Holding a row
  for 0.5 s opens a panel (Add to Playlist, Remove); removing always asks first. Dark mode is kept in `.rockbox/eris-ui.txt`. New playlists are `Music/Playlists/*.m3u8`
  with paths seen from there, so a PC can read them. Removing deletes the files, empty folders and the kept cover (`lib_remove`). The rig checks all that (37 pictures).
- **The player's clock ran at about half speed on the phone** until `3d576b07`: no high resolution timers, so a 10 ms timer came late and the missed ticks were lost (a hold of 0.5 s
  took 1.25 s, now about 0.6 s). It counts by CLOCK_MONOTONIC now. The stand-in phone can not show this. Waits tuned by feel before that were doubled on purpose.
- A hold is timed by the touch driver: the player can be busy for a second (loading a cover) and would take a hold for a tap. The rig tests it.
- A sleep 28 s after the start fails with -110 (the modem does not report RUN yet); at 148 s it works. The player tries again after 10 s. It never sleeps with the cable in.
- **Bluetooth chip works** (2027-01-01, patches 21 and 22, `b592577f`, `logs/bt1`, `logs/bt2`): TI BRF6350 on UART1DM, driver `hci_ll`, reports version 5.3.53, Bluetooth 2.1. Start file:
  `eris-player/firmware/ti-connectivity/TIInit_5.3.53.bts` on the SD card, 49 bytes, our own (made by `rockbox/bt/build.sh`): only switches the chip's sleep mode off.
  **HTC's script (`brf6350.bin`) makes the chip die** at the first use of the cipher (pairing, seen 5 times, `logs/bt3`, `logs/bt4`). Not the line speed, sleep mode or serial port: its registers were idle and empty.
  Without the script it works. Which part of it is to blame was not tried. Unbinding a dead chip can hang the shell for good: restart the phone.
  Off at the start: `echo 0 > /sys/module/hci_uart/parameters/ti_off; echo serial0-0 > /sys/bus/serial/drivers/hci-ti/bind`; `unbind` switches it off. 921600 baud; `ti_speed` tries others.
- **`eris-bt`** (`rockbox/bt/`, own code instead of BlueZ): searches, pairs, sends music (A2DP, SBC). Commands through `/tmp/bt/ctl`, result in `/tmp/bt/state`, samples into `/tmp/bt/pcm`.
  **Proven on the phone with a real speaker** (2027-01-01 21:39, `b6eead94`, `logs/bt4`): pairing (PIN 0000 and the modern way), encryption, music at 327 kbit/s heard by Tom, about 15 % CPU,
  reconnecting with the saved key in under a second. `ERIS_BT_SSP=0` forces the PIN way. Not in the player yet. The speaker opens the channel for its buttons (AVRCP, PSM 0x17); we refuse it so far.
  Tools: `logs/session-tools/bt-trace.ps1` (all traffic with the chip), `eris-put.ps1` (files over serial). Patch 23 gives the test kernel `/dev/mem`.
- **On the phone since 2027-01-01 19:50:** `eris-player-boot.img` of `81def97d`, player of `86917c3d`, deep sleep on by default. Headphones work (Tom), unplugging pauses.
  Headphone amplifier: TPA6130A2, I2C 0x60, power GPIO 89, plug GPIO 27 low = in; `/sys/module/desirec_hpamp/parameters/volume` (54 = 0 dB, HTC 62).
- **Loud bass distorted** because the equalizer presets boosted without headroom: each preset now turns the music down by what it boosts. "Much better" (Tom).
- **Nothing but pause and stop may interrupt the music** (Tom). Waking the screen did: one thread drew, read the card and fed the sound, with 0.09 s in reserve.
  Since `05672cd1` a thread of its own (SCHED_FIFO 50) feeds it, 0.19 s in reserve: 168 s with 4 real screen power-downs and menus, 0 gaps (`logs/player10`).
  The test rig hangs the screen for 0.6 s in a song and fails at a gap; the old player fails it. The panel powers down about 3 s after the key:
  `/sys/class/graphics/fb0/blank` shows it, `bl_power` does not.
- Not tried: USB coming
  back after eject and replug (`ci_hdrc_hero.vbus_follow=1`), only `Music` visible on the PC (the rest is hidden + system).
- MR6 for comparisons: `Install-ErisTestBoot.ps1 -Restore -Force -NoReboot`, then `adb shell "sync; /sbin/reboot"`; adb is root after 31 s, `adb reboot recovery` works.
  `adb push FOLDER` puts it inside an existing folder of that name: push to the parent.
- Work files (flash, serial and build scripts, Rockbox and kernel patch trees) are saved in `logs/session-tools/` (not in git).
- Player on the phone: unpack `eris-player-sdcard.zip` into the root of the SD card, music anywhere on it, flash `eris-player-boot.img`.
- **Next tests, one image each:** `boot.img` of 9210d75a (modem link) > `boot-sound.img` > `boot-gpu.img` (measure speed) > player. The phone was left on
  the white screen of 45ae1f8c at 22:44 on 2026-12-31 and needs Volume Down through a restart, then Volume Up.
- In the USB shell: `echo 1 > /tmp/stay` keeps the test system up to 600 s, `rm /tmp/stay` ends it.
- **Logs cut at about 21 KB:** recovery's error correction puts back the length of its own last log. Before a test, write about 70 KB to
  `/dev/kmsg` in recovery; then up to about 90 KB of our log can be read.
- After that reset HBOOT starts `boot` again, not recovery. Hold Volume Down through a restart, then Volume Up: the log survives.
- `last_kmsg.txt` can hold the ends of older boots after the newest one: look at where the time stamps jump back.
- RA recovery's adbd does not know `adb reboot` ("error: closed"), so `Install-ErisTestBoot.ps1` does not restart the phone. Use
  `-NoReboot`, then `adb shell "sync; /sbin/reboot"`. Its FLASH prompt needs a real window; piped text is refused.
- The original boot partition is saved in `phone-backup\boot-original.img`. The phone's `boot` now holds the test image, not MR6.
- Step 3 proven from MR6: `adb reboot recovery` reaches recovery by itself, adb answers after 27 s (same `PID_0C98`).
- Step 4 proven: `last_kmsg.txt` held MR6's whole log (1,315 lines, "No errors detected"), ending in `Restarting system
  with command 'recovery'`. Both are proven for HTC's 2.6.29 kernel only, not yet for ours.
- The webcam (Brio 101) sees the phone. Single stills with ffmpeg (`-f dshow -vcodec mjpeg -video_size 1920x1080 -t 3
  -update 1`) work; `-vf fps=1/2` saved no pictures. Always give ffmpeg a time limit.
- "Device Descriptor Request Failed" (Code 43) was dirt in the phone's USB port. Cleaning it fixed it; no driver was changed.
- adb on this PC comes from WinGet, not `C:\platform-tools`. Pass it to every tool with `-AdbPath`:
  `"$env:LOCALAPPDATA\Microsoft\WinGet\Packages\Google.PlatformTools_Microsoft.Winget.Source_8wekyb3d8bbwe\platform-tools\adb.exe"`
- This phone: **two memory chips** (RAM `11200000-17ffffff` and `20000000-257fffff`, 198 MB), panel type 4, MicroP 01 11,
  32 GB SDHC card. AMSS 4410 is taken from the config of the kernel MR6 runs, not read from the modem.
- `Get-ErisInfo.ps1`: always pass `-OutputFolder` inside `phone-backup\`. Its default folder is not covered by `.gitignore`.

**1. See the phone.** `C:\platform-tools\adb.exe devices` while MR6 runs. Then `.\tools\Get-ErisInfo.ps1 -AdbPath
C:\platform-tools\adb.exe` (read-only).

**2. Compare the report with what the kernel assumes.** Stop and think if any of these differ:
| Look for | Expected | If different |
|---|---|---|
| `/proc/cpuinfo` Hardware | `desirec` | the tools refuse to run |
| `/proc/mtd` "boot" | `00280000 00020000` | the image size limit is wrong |
| `/proc/iomem` "System RAM" | starts `11200000` | **do not flash**: the memory map is wrong |
| End of that RAM | see the two layouts in `docs/HARDWARE.md` | note which one this phone has |
| dmesg: panel type | 4, 6 or 11 | another number: picture without panel setup, still worth trying |
| AMSS version | 4410 | the modem interface numbers may differ |

**3. Test the way back.** From MR6: `adb reboot recovery`. Does it land in recovery by itself? The test kernel ends
the same way (restart reason `0x77665502`). If it does not, every test needs Volume Down + Power instead.

**4. Try the tools without flashing.** In recovery: `.\tools\Get-ErisLog.ps1`. `last_kmsg.txt` should hold the end of
MR6's kernel log. This is how a failed start will be read, so it must work first.

**5. First test boot.** Download `eris-kernel` from the newest green Actions run into `out\`, check it against its
`SHA256SUMS`, ask Tom, then:
```
.\tools\Install-ErisTestBoot.ps1 -Image .\out\eris-test-boot.img
.\tools\Get-ErisLog.ps1 -WaitSeconds 420
```
The first run also saves the original boot partition to `phone-backup\boot-original.img`. The phone should show kernel text,
then "DROID ERIS: LINUX IS RUNNING", take touches and keys for 3 minutes, and restart into recovery. While it runs,
`.\tools\Connect-ErisSerial.ps1 -Command 'dmesg | tail'` may reach a shell over USB (Tom's USB adapter must carry data).
To go back to MR6 at any time: recovery, then `.\tools\Install-ErisTestBoot.ps1 -Restore`.

**6. Fix what does not work**, in this order: starts at all > log readable > screen > restart to recovery > SD card >
touch and keys > USB > battery > Wi-Fi. SD card, screen, touch and USB are enough for Android.

**7. Android.** See below.

## Reading a failed boot
Leave the battery in: the log is in RAM. Wait 2 minutes (a watchdog restarts a hung kernel after 30 s, and after 600 s
in any case), then get into recovery and run `Get-ErisLog.ps1`.

| What happens | Likely meaning |
|---|---|
| HTC logo stays, restarts on its own, log shows our kernel | It ran. Read the end of `last_kmsg.txt` |
| HTC logo stays, restarts, no log of ours | Died before the log was set up, or recovery did not accept the log (`recovery-dmesg.txt` says what it found) |
| HTC logo stays for ever | Died before the watchdog: memory map or unpacking. Pull the battery, go to recovery, restore |
| Green light on, screen black | Linux runs, the display does not. Look for `hero_mddi` in the log |
| White or scrambled screen | Panel setup. Try `hero_mddi.reinit=1` |
| Lands in the bootloader instead of recovery | HBOOT 1.46 ignores the restart reason (unproven) |

The log area at physical 0x7a0000 is limited to 114,432 bytes of text because recovery's own kernel reserves
the rest for error correction and would otherwise not find it.

### Kernel command line switches (last argument of `boot/pack_eris.py`, in `ci/build-kernel.sh`)
| Switch | Test image | Meaning |
|---|---|---|
| `eris.stay=N` | 180 | seconds before the restart into recovery; creating `/tmp/stay` over serial keeps it up |
| `hero_crumb.wdog=N` | 30 | restart a hung kernel after N s |
| `hero_crumb.life=N` | 600 | restart after N s whatever happens; 0 or absent = never |
| `hero_mddi.reinit=1` | off | run HTC's whole panel start-up instead of keeping the bootloader's |
| `hero_mddi.panel_power_off=1` | 0 | cut panel power when the screen sleeps. Only after waking works |
| `hero_acpu.enable=1` | 0 | CPU speed changes. Turn on early: without it the CPU stays at the bootloader's speed |
| `ci_hdrc_hero.vbus_follow=1` | 0 | turn USB off without a cable (power saving) |

## What was checked without the phone
- Both kernels compile; the device tree differs from the Hero's only in the intended places.
- Touch: the decoder gives HTC's result for 4,000,000 random reports (`tests/`, runs in every build).
- Screen: the start and sleep command lists for panel types 4 and 6 equal HTC's. Type 11 was only read, not run.
- The test image was started in a CPU emulator (`tests/emulator/`) at the Eris addresses, with both RAM layouts and with the
  bootloader's memory tag missing. It read the panel type and memory size correctly, sent a readable boot log to the simulated panel,
  identified a simulated touch controller, and got as far as starting `/init`. A crash asks for a restart into recovery.
- In the emulator many runs stop at a random point in ordinary Linux code, a different one each time. Taken for
  an emulator fault, not proven. If the phone also stops at random places, remember this.
- `boot/init` was run by itself with a PC busybox: messages, countdown and restart work. It has never run on the kernel.
- **Never exercised at all:** SD card, USB, Wi-Fi, sound, battery, real touches, and everything the modem answers.
- The PowerShell tools were run against a simulated phone (wrong phone, wrong image, failed write, restore). The
  serial tool was only syntax-checked.

## Step 7: Android
Nothing has been built for this yet. HeroNougat does not need to be compiled again: take its release zip
(`outhud/heronougat`, 1.0-beta7, the version whose kernel is used here; Tom downloads it) and change:
1. **`boot.img`**: keep its ramdisk, replace the kernel with `zImage` + `eris.dtb`, use the Eris addresses
   (`boot/pack_eris.py` has them), and keep the original command line plus what the Eris needs. Limit: 2,621,440 bytes, and 512
   characters of command line. Leave `androidboot.hardware=hero` as it is: the init scripts are named after it.
   In `default.prop`: `ro.product.model=Droid Eris`.
2. **`system.img`** (ext4): replace `/system/lib/modules/*.ko` with the Eris modules and regenerate
   `/system/etc/init/hero-modules.rc` (HeroNougat's `release/modules-rc.py`). Needs Linux: do it in GitHub Actions.
3. **The installer** `META-INF/.../update-binary` checks `Hardware: hero` and wants ClockworkMod 2.5.0.7. Do not patch it
   into passing. Copy `heroart/` to the SD card by hand and flash `boot.img` with our tool.
4. **HTC's files**: HeroNougat accepts four files by SHA-256 (Wi-Fi firmware, microphone table, camera, GPU library).
   Copy the Eris versions with `adb pull` (paths in HeroNougat's `release/installer/update-binary`) and compare them with
   `Get-FileHash` against its `release/known-vendor.sha256`. Start without them (software drawing, no Wi-Fi), then add Wi-Fi
   firmware first. The camera library is for another sensor: leave the camera off.
5. **First start** with the GPU composer off (`HWC=0` in HeroNougat's `make-boot.sh` shows which properties and switches):
   the Eris device tree has no GPU node yet. Its memory depends on the RAM layout; see `docs/HARDWARE.md`.
6. The radio library expects a GSM modem. Set `hero.ril.autostart=0`. Calls and mobile data are not a goal: Verizon
   has shut its CDMA network down.

Known limits of HeroNougat itself: no WebView (apps that show web pages inside themselves will not work), Bluetooth
not working, Android 7.1 apps built for ARMv7 only will not run on this ARMv6 processor.

Android expects the SD card to hold about 1.6 GB of images.
