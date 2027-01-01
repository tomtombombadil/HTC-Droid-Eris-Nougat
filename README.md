# EriSonic and Android 7.1 for the HTC Droid Eris

A port of [HeroNougat](https://github.com/outhud/heronougat) (Android 7.1.2 on Linux 7.3.8, made for the GSM HTC Hero)
to the Verizon **HTC Droid Eris** (`desirec`).

**Status 2026-12-31: Android 7.1.2 starts on the phone and reaches the home screen.** It is a test build: no sound, camera, battery level
or graphics chip yet. What works and **how long the first start takes**: [docs/RELEASE-NOTES.md](docs/RELEASE-NOTES.md). Android is very slow on
this phone, so there is **EriSonic**: firmware that turns the phone into a music player with a pocket player's interface,
deep sleep and its own start screen. It is built on the same kernel and [Rockbox](https://www.rockbox.org), and runs on the phone as a test build. Do not flash anything
before the first four steps in [CLAUDE.md](CLAUDE.md) are done.

| Folder | What |
|---|---|
| `patches/` | The Eris changes to the HeroNougat kernel: touch panel, screen, LEDs, board and memory layout |
| `boot/` | A small test system that shows whether the kernel works, without Android |
| `tools/` | PowerShell scripts for the PC the phone is connected to |
| `rockbox/` | EriSonic, the music player that replaces Android on the phone: patch, build script, and its test on a stand-in phone |
| `ci/`, `.github/` | The build, which runs on GitHub Actions. Results: Actions > build > newest run > `eris-kernel` |
| `docs/HARDWARE.md` | What is known about the Eris hardware, and where each fact comes from |
| `docs/RELEASE-NOTES.md` | What works, what does not, and the measured start-up times |
| `CLAUDE.md` | Working instructions for Claude Code: rules, steps, and how to read a failed start |

## On the PC
1. Install Git, Claude Code, and Google's platform-tools in `C:\platform-tools`.
2. Clone this repository, open a PowerShell window in the folder, and start `claude`.
3. Say: *Read CLAUDE.md and start with step 1.*

Kernel patches: GPL-2.0, as the kernel. EriSonic: GPL-2.0 or later, as Rockbox, which plays the music. HTC's own files are not in this repository and must not be added to it.
