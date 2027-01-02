# Droid Eris hardware

Source unless noted: HTC's 2.6.29 kernel source for `desirec`, in
[Conap30/htc_kernel_desirec_cfs](https://github.com/Conap30/htc_kernel_desirec_cfs) (`arch/arm/mach-msm/board-desirec*`).
The 2.6.35 tree (workshed64/desirec-kernel-2.6.35) agrees on pins but has the Hero's memory addresses, which are wrong.

## Processor and memory
MSM7600, ARM1136 (ARMv6, no floating-point unit), 528 MHz, 288 MB RAM in total. The modem owns 0x10000000-0x111fffff.

| | One memory chip ("mono") | Two memory chips ("dual") |
|---|---|---|
| Bootloader tag 0x4d534d76 | not 0 | 0 |
| Linux RAM | 0x11200000-0x1d7fffff | 0x11200000-0x17ffffff and 0x20000000-0x257fffff |
| GPU, video, camera memory | 0x1d800000 and up | 0x25800000 and up |

The device tree lists only the first 110 MB, which both layouts have. `board-desirec.c` adds the other 88 MB when the
bootloader's tag says where it is. If the tag is missing, Linux runs with only the first 110 MB.

| Boot image part | Address |
|---|---|
| Tags | 0x11200100 |
| Kernel | 0x11208000 |
| Second stage | 0x12100000 |
| Ramdisk | 0x12200000 |

Restart reasons (written to shared memory for the bootloader): 0x77665500 bootloader, 0x77665502 recovery,
0x776655aa normal start.

## Screen
320 x 480, MDDI, RGB565. Panel type from bootloader tag 0x4d534d74: 4 (`HEROC_EID_BOTTOM`), 6 (`HEROC_TPO`), 11 (`EIDII`).
Reset GPIO 26, tearing signal GPIO 97. Power: `synt` (regulator 14, pulldown 14, 2.6 V) and `gp5` (regulator 22, pulldown 21, 2.85 V).

**Trap:** regulator `gp4` (7) powers the screen on the Hero, but the 32 kHz clock of Wi-Fi and Bluetooth on the Eris (1.8 V).
On the Hero that clock is on `rftx`.

## Input
| Part | Connection |
|---|---|
| Melfas touch panel | I2C 0x22, interrupt GPIO 36 (low), enable 109, wake 80 |
| Home, Menu, Back, Search | not real buttons: a strip of the touch panel, centres at x = 30, 112, 215, 295 |
| Trackball | up 94, down 90, left 39, right 37, power 88 |
| Volume, Send, trackball press | matrix: columns 35, 34, 33; rows 42, 41, 40 |
| Power / End | GPIO 20 |

## The rest
| Part | Connection |
|---|---|
| SD card | card detect GPIO 38 |
| Wi-Fi (TI WL1251) | enable GPIO 102, interrupt 29 |
| Bluetooth (TI BRF6350, version 5.3.53) | UART1DM at 0xa0200000, shutdown GPIO 101, pins 43 to 46 |
| USB PHY | reset GPIO 100 |
| MicroP (lights, light sensor) | I2C 0x66, firmware 01 11, interrupt GPIO 21; green light pin 3, amber pin 5 |
| Camera | Samsung S5K3E2FX. No driver in the new kernel |
| Modem interface | AMSS 4410 |
