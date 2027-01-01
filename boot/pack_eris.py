#!/usr/bin/env python3
"""zImage + Droid Eris device tree + ramdisk folder -> Android boot image, with every layout check that can be
made without the phone. Exits with an error rather than write an image that cannot fit or cannot start.

usage: pack_eris.py ZIMAGE DTB INIT BUSYBOX OUT.img BUILD_NAME [extra kernel arguments; file:NAME=PATH puts a program into the ramdisk]
"""
import hashlib, lzma, struct, subprocess, sys, tempfile, pathlib

BASE = 0x11200000                       # HTC 2.6.29 desirec; BOARD_KERNEL_BASE of the Eris ROMs
KERNEL, RAMDISK, TAGS, SECOND = BASE + 0x8000, BASE + 0x01000000, BASE + 0x100, BASE + 0x00F00000
RAM_END = 0x18000000                    # end of the RAM both layouts have
PAGE, BOOT_PARTITION = 2048, 2621440    # /proc/mtd "boot" = 0x280000

def die(msg):
    sys.exit("pack_eris.py: ERROR: " + msg)

def cpio(entries):
    out, ino = bytearray(), 300000
    def rec(name, mode, data=b"", rdev=(0, 0)):
        nonlocal ino
        ino += 1
        n = name.encode() + b"\0"
        f = (ino, mode, 0, 0, 1, 0, len(data), 0, 0, rdev[0], rdev[1], len(n), 0)
        out.extend(b"070701" + b"".join(b"%08X" % v for v in f) + n)
        out.extend(b"\0" * (-len(out) % 4))
        out.extend(data)
        out.extend(b"\0" * (-len(out) % 4))
    for e in entries:
        rec(*e)
    rec("TRAILER!!!", 0)
    return bytes(out)

def main():
    if len(sys.argv) < 7:
        sys.exit(__doc__)
    zimage, dtb, init, busybox, out, build = sys.argv[1:7]
    extra = [a for a in sys.argv[7:] if not a.startswith("file:")]
    files = [a[5:].split("=", 1) for a in sys.argv[7:] if a.startswith("file:")]

    raw = cpio([
        ("bin", 0o040755), ("dev", 0o040755), ("proc", 0o040755), ("sys", 0o040755),
        ("dev/console", 0o020600, b"", (5, 1)), ("dev/null", 0o020666, b"", (1, 3)),
        ("bin/busybox", 0o100755, pathlib.Path(busybox).read_bytes()),
        ("init", 0o100755, pathlib.Path(init).read_bytes().replace(b"\r\n", b"\n")),
    ] + [(name, 0o100755, pathlib.Path(path).read_bytes()) for name, path in files])
    # No hero_crumb.smsm=9 any more: patch 6 opens the modem's channels, so the full announcement should be fine now.
    # If the phone resets about 1 s after the start again, put it back (test boots 1 to 3).
    cmd = ("console=tty0 printk.devkmsg=on no_console_suspend=1 panic=1 nohz=off highres=off consoleblank=0 "
           "hero_crumb.wdog=30 hero_crumb.life=600 hero_acpu.enable=0 hero_mddi.panel_power_off=0 "
           "ci_hdrc_hero.vbus_follow=0 smd_rpcrouter.trace=1 g_acm_ms.removable=1 eris.build=" + build)
    # an extra argument replaces the one of the same name: the line has room for 511 characters
    names = {a.split("=", 1)[0] for a in extra}
    cmd = " ".join([a for a in cmd.split() if a.split("=", 1)[0] not in names] + extra)
    build_image(zimage, dtb, compress(raw), cmd, "eris-test", out)

def compress(raw):
    filters = [{"id": lzma.FILTER_ARM}, {"id": lzma.FILTER_LZMA2, "preset": 9 | lzma.PRESET_EXTREME, "dict_size": 1 << 20}]
    return lzma.compress(raw, lzma.FORMAT_XZ, lzma.CHECK_CRC32, filters=filters)

def build_image(zimage, dtb, rd, cmd, name, out):
    """Every layout check, then the image. cmd: the kernel command line, name: up to 15 characters"""
    z = pathlib.Path(zimage).read_bytes()
    if struct.unpack_from("<I", z, 0x24)[0] != 0x016F2818:
        die("not a zImage: " + zimage)
    cmd = cmd.encode()
    with tempfile.TemporaryDirectory() as td:
        d = pathlib.Path(td) / "eris.dtb"
        d.write_bytes(pathlib.Path(dtb).read_bytes())
        for prop, val in (("linux,initrd-start", RAMDISK), ("linux,initrd-end", RAMDISK + len(rd))):
            subprocess.run(["fdtput", "-t", "x", str(d), "/chosen", prop, "%x" % val], check=True)
        t = d.read_bytes()
    if b"htc,desirec\0" not in t:
        die("the device tree is not the Droid Eris one")
    kern = z + t

    # The kernel unpacks to KERNEL and first moves itself out of the way, above the unpacked image.
    # Its table (arch/arm/boot/compressed/vmlinux.lds.S) says where the size is stored, and the size of the bss.
    if struct.unpack_from("<I", z, 0x34)[0] != 0x45454545:
        die("zImage has no size table")
    table = struct.unpack_from("<I", z, 0x38)[0]
    words, tag, where, bss = struct.unpack_from("<4I", z, table)
    if tag != 0x5A534C4B:
        die("zImage size table not understood")
    unpacked = struct.unpack_from("<I", z, where)[0] + bss
    if not 2 << 20 < unpacked < 14 << 20:
        die("implausible unpacked kernel size %d" % unpacked)
    top = KERNEL + unpacked + len(kern) + (1 << 20)
    if top > RAMDISK:
        die("unpacking would reach the ramdisk (0x%08x > 0x%08x)" % (top, RAMDISK))
    if RAMDISK + len(rd) > RAM_END:
        die("ramdisk ends outside RAM")

    if len(cmd) >= 512:
        die("kernel command line too long (%d)" % len(cmd))

    sha = hashlib.sha1()
    for part in (kern, rd, b""):
        sha.update(part + struct.pack("<I", len(part)))
    hdr = b"ANDROID!" + struct.pack("<10I", len(kern), KERNEL, len(rd), RAMDISK, 0, SECOND, TAGS, PAGE, 0, 0)
    hdr += name.encode()[:15].ljust(16, b"\0") + cmd.ljust(512, b"\0") + sha.digest() + b"\0" * 12
    pad = lambda b: b + b"\0" * (-len(b) % PAGE)
    img = pad(hdr) + pad(kern) + pad(rd)
    print("kernel %d (unpacks to %d), ramdisk %d, image %d of %d bytes" % (len(kern), unpacked, len(rd), len(img), BOOT_PARTITION))
    print("cmdline (%d): %s" % (len(cmd), cmd.decode()))
    if len(img) > BOOT_PARTITION:
        die("image is %d bytes too big for the boot partition" % (len(img) - BOOT_PARTITION))
    pathlib.Path(out).write_bytes(img)
    print("sha256 %s  %s" % (hashlib.sha256(img).hexdigest(), out))

if __name__ == "__main__":
    main()
