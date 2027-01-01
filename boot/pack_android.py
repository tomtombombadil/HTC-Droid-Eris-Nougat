#!/usr/bin/env python3
"""HeroNougat's boot.img -> the Droid Eris one: same ramdisk with a changed default.prop, Eris kernel and addresses.

usage: pack_android.py HERO_BOOT.img ZIMAGE DTB OUT.img BUILD_NAME [extra kernel arguments]
"""
import lzma, struct, sys, pathlib
from pack_eris import build_image, compress, die

# Software drawing, no radio, no camera. None = remove the line.
# ro.hero.oc_max: init allows overclocking up to this at every start. Not set: 528 MHz until somebody writes 1 to
# /sys/module/hero_acpu/parameters/oc_allow. Set it to the highest speed that passed the tests on the phone.
PROPS = {
    "ro.product.model": "Droid Eris",
    "ro.hardware.hwcomposer": None,	# gralloc.herohw3d stays: without /dev/msm_hw3dm it draws in software
    "ro.hero.hwc_fb565": None, "ro.hero.hwc_fb_buffers": None,
    "ro.hero.oc_max": None, "ro.hero.camera": "0", "hero.ril.autostart": "0",
}
# msm7k_audio.enable=1: sound, over the modem link (patch 6). hero_crumb.smsm=9 would turn that link off again.
CMD = ("printk.devkmsg=on no_console_suspend=1 panic=1 nohz=off highres=off hero_crumb.wdog=30 "
       "hero_clk.ebi1_min_khz=160000 hero_acpu.oc_khz=691200 hero_mddi.panel_power_off=0 ci_hdrc_hero.vbus_follow=0 "
       "androidboot.hardware=hero androidboot.selinux=permissive msm7k_audio.enable=1 hero.dir=heroart "
       "firmware_class.path=/system/etc/firmware eris.build=")

# With msm_hw3d.pool_kb among the extra arguments the graphics chip puts the windows together (HeroNougat's composer).
# hero.hwc.library: HTC's library from the phone itself, changed by tools/Convert-ErisGpuLibrary.ps1, copied there by hand.
if any(a.startswith("msm_hw3d.pool_kb=") for a in sys.argv[6:]):
    for k in ("ro.hardware.hwcomposer", "ro.hero.hwc_fb565", "ro.hero.hwc_fb_buffers"):
        del PROPS[k]
    ADD = ["hero.hwc.library=/data/eris-gpu/libGLES_qcom.so"]
else:
    ADD = []

def change_props(data):
    out, seen = [], set()
    for line in data.decode().splitlines():
        key = line.partition("=")[0]
        if key in PROPS and not line.startswith("#"):
            seen.add(key)
            if PROPS[key] is None:
                continue
            line = key + "=" + PROPS[key]
        out.append(line)
    if seen != set(PROPS):
        die("default.prop has no " + ", ".join(sorted(set(PROPS) - seen)))
    return ("\n".join(out + ADD) + "\n").encode()

def main():
    if len(sys.argv) < 6:
        sys.exit(__doc__)
    hero, zimage, dtb, out, build = sys.argv[1:6]
    b = pathlib.Path(hero).read_bytes()
    if b[:8] != b"ANDROID!":
        die("not a boot image: " + hero)
    ksize, rsize, page = (struct.unpack_from("<I", b, o)[0] for o in (8, 16, 36))
    at = page + -(-ksize // page) * page
    raw = lzma.decompress(b[at:at + rsize])

    # copy the cpio entry by entry; only default.prop changes
    new, p, changed = bytearray(), 0, 0
    while True:
        if raw[p:p + 6] != b"070701":
            die("ramdisk not understood at %d" % p)
        f = [int(raw[p + 6 + 8 * i:p + 14 + 8 * i], 16) for i in range(13)]
        name = raw[p + 110:p + 110 + f[11]]
        d = -(-(p + 110 + f[11]) // 4) * 4
        data = raw[d:d + f[6]]
        p = -(-(d + f[6]) // 4) * 4
        if name == b"default.prop\0":
            data = change_props(data)
            f[6], changed = len(data), changed + 1
        new += b"070701" + b"".join(b"%08x" % v for v in f) + name
        new += b"\0" * (-len(new) % 4)
        new += data
        new += b"\0" * (-len(new) % 4)
        if name == b"TRAILER!!!\0":
            break
    if changed != 1:
        die("default.prop found %d times" % changed)
    build_image(zimage, dtb, compress(bytes(new)), " ".join([CMD + build] + sys.argv[6:]), "eris-android", out)

main()