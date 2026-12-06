#!/usr/bin/env python3
"""Tests for inkognito.py (developer side, not in the release zip). Never runs the real adb or mtkclient: PATH is
reduced to dev-tests/mockbin + system dirs and every device call goes to the mocks, which log each call.

  python3 -I dev-tests/test_inkognito.py unit   formats and guards on the real images (private inputs, read-only)
  python3 -I dev-tests/test_inkognito.py cli    --dry-run and argument scenarios: no mock may be called
  python3 -I dev-tests/test_inkognito.py sim    install -> update -> restore-stock on a simulated tablet
                                                (a sparse disk image filled from the stock dump; ~25 GB temp space)
Inputs (private, read-only): BIGME/BIGME_B1051C_system_dump (stock fw 4.9.0, slot b), the tested boot and logo images
(work/rom/out/images, the ones the kit was made from; TEST_TESTED_IMAGES overrides), a device backup (TEST_DEVICE_BACKUP, from tools/scripts/backup-device.sh), and a release folder (TEST_REL) made by
build-rom.py release.
"""
import contextlib, hashlib, io, os, re, shutil, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.dirname(HERE)
BIGME = os.environ.get("BIGME") or os.path.abspath(os.path.join(SRC, "../../.."))   # work/rom/release-src -> repo root
DUMP = os.path.join(BIGME, "BIGME_B1051C_system_dump")
# boot.img / logo.img as tested on hardware (kit.json release_boot / release_logo). The alpha 2 release folder that
# held them was deleted on 2026-11-10; build-rom.py kit reads the same pair from work/rom/out/images.
ALPHA2 = os.environ.get("TEST_TESTED_IMAGES") or os.path.join(BIGME, "work/rom/out/images")
REL = os.environ.get("TEST_REL")
DEV = os.environ.get("TEST_DEVICE_BACKUP")
WORK = os.environ.get("TEST_WORK") or tempfile.mkdtemp(prefix="inkognito-tests-")
os.makedirs(WORK, exist_ok=True)
sys.dont_write_bytecode = True                        # never leave __pycache__ in a release folder
sys.path.insert(0, REL or SRC)
import inkognito as ik  # noqa: E402

KIT = os.path.join(REL, "kit") if REL else os.path.join(BIGME, "work/rom/out/kit")
P = F = 0


def ok(name, cond, detail=""):
    global P, F
    if cond:
        P += 1; print("PASS", name)
    else:
        F += 1; print("FAIL", name, detail)


def raises(name, fn, text=""):
    try:
        fn()
    except ik.Stop as e:
        ok(name, text.lower() in str(e).lower(), "message: %s" % e)
        return
    ok(name, False, "no Stop raised")


def rd(path):
    return open(path, "rb").read()


def sha(b):
    return hashlib.sha256(b).hexdigest()


# ---- progress meter (needs no private input) ---------------------------------------------------------------------
# Lines copied from the installer logs of the install test and the restore-stock run on 2026-11-11 (mtkclient ends
# each with "\r"; the installer's text pipe delivers them as lines).
REAL = {
    "first_read": "Done |----------| 0.0% Read: (0x10000/0x300000000),0.00 MB/s\n",
    "read_start": "Progress: |----------| 0.0% Read: (0x20000/0x300000000), 11.83 MB/s 03m:43s left \n",
    "read_10": "Progress: |█---------| 10.0% Read: (0x4C6B0000/0x300000000), 23.09 MB/s 07m:13s left \n",
    "read_25": "Progress: |██--------| 25.0% Read: (0xBF9E0000/0x300000000), 25.12 MB/s 06m:00s left \n",
    "read_50": "Progress: |█████-----| 50.0% Read: (0x17F9E0000/0x300000000), 24.12 MB/s 04m:01s left \n",
    "read_999": "Progress: |██████████| 99.9% Read: (0x2FEDA0000/0x300000000), 28.8 MB/s  \n",
    "read_end": "Progress: |██████████| 100.0% Read: (0x300000000/0x300000000), 27.14 MB/s  \n",
    "read_noleft": "Progress: |████------| 38.0% Read: (0xF30000/0x2800000), 27.85 MB/s  \n",
    "read_secs": "Progress: |███-------| 30.0% Read: (0x2B800000/0x913D2000), 29.89 MB/s 59s left \n",
    "first_write": "Done |----------| 0.1% Write: (0x200000/0x913D2000),0.00 MB/s\n",
    "write_start": "Progress: |----------| 0.2% Write: (0x400000/0x913D2000), 14.06 MB/s 02m:42s left \n",
    "write_117": "Progress: |█---------| 11.7% Write: (0x11000000/0x913D2000), 7.41 MB/s 04m:32s left \n",
    "write_50": "Progress: |█████-----| 50.0% Write: (0x48A00000/0x913D2000), 7.82 MB/s 02m:34s left \n",
    "write_end": "Progress: |██████████| 100.0% Write: (0x913D2000/0x913D2000), 6.86 MB/s  \n",
    "small_write": "Progress: |█---------| 10.0% Write: (0x400000/0x2800000), 13.85 MB/s 02s left \n",
    "small_end": "Progress: |██████████| 100.0% Write: (0x2800000/0x2800000), 7.35 MB/s  \n",
    "restore_write": "Progress: |----------| 0.1% Write: (0x400000/0x12D780000), 14.01 MB/s 05m:38s left \n",
}
OTHER = ['DaHandler - Dumping partition "super"\n', "Main - Handling da commands ...\n", "\n",
         "DaHandler - Dumped sector 323584 with sector count 3145728 as /x/super.bin.\n",
         "Wrote /x/system.img to offset 0x72d00000 with length 0x913d2000.\n", "Progress report follows\n",
         "Preloader - \tMem write auth:\t\tFalse\n"]


class Clock:
    def __init__(self):
        self.t = 100.0

    def __call__(self):
        return self.t


def meter():
    pp = ik.parse_progress
    ok("progress: every real line parses", all(pp(l) for l in REAL.values()), [k for k, l in REAL.items() if not pp(l)])
    ok("progress: other mtkclient lines do not parse", not any(pp(l) for l in OTHER))
    r = pp(REAL["read_10"])
    ok("progress: read line fields", r == {"kind": "read", "pct": 10.0, "done": 0x4C6B0000, "total": 0x300000000,
                                           "speed": 23.09 * (1 << 20), "left": 7 * 60 + 13}, r)
    w = pp(REAL["write_117"])
    ok("progress: write line fields", (w["kind"], w["pct"], w["done"], w["total"], w["left"]) ==
       ("write", 11.7, 0x11000000, 0x913D2000, 4 * 60 + 32), w)
    ok("progress: no time left printed -> None", pp(REAL["read_noleft"])["left"] is None and pp(REAL["read_end"])["left"] is None)
    ok("progress: seconds only", pp(REAL["read_secs"])["left"] == 59)
    ok("progress: first line of a transfer ('Done', no space before the speed)",
       pp(REAL["first_write"])["done"] == 0x200000 and pp(REAL["first_write"])["speed"] == 0)
    h = pp("Progress: |----------| 0.1% Read: (0x400000/0x1a7aff8000), 512.0 KB/s 02h:05m:09s left \n")
    ok("progress: hours and KB/s (mtkclient's other formats)", h and h["left"] == 7509 and h["speed"] == 512 * 1024, h)
    ok("progress: 0B/s", pp("Progress: |----------| 0.1% Read: (0x400000/0x2800000), 0B/s  \n")["speed"] == 0)
    ok("sizes", (ik.fmt_size(0x11000000), ik.fmt_size(0x913D2000), ik.fmt_size(0x300000000)) == ("272 MB", "2.27 GB", "12.00 GB"),
       (ik.fmt_size(0x11000000), ik.fmt_size(0x913D2000), ik.fmt_size(0x300000000)))
    ok("time left", (ik.fmt_left(3), ik.fmt_left(42), ik.fmt_left(272), ik.fmt_left(3600 + 29 * 60)) ==
       ("~5 s left", "~40 s left", "~5 min left", "~1 h 29 min left"), ik.fmt_left(272))

    # terminal: the system write of the install test, replayed with a clock (7.4 MB/s as on the tablet)
    c, o = Clock(), io.StringIO()
    m = ik.Meter("system_b part 1", out=o, tty=True, clock=c, width=100)
    seq = [("first_write", 0), ("write_start", 0.3), ("write_117", 36.5), ("write_50", 155.0), ("write_end", 338.0)]
    for k, t in seq:
        c.t = 100.0 + t
        ok("meter tty: %s consumed" % k, m.feed(REAL[k]) is True)
    ok("meter tty: other lines are not consumed", not any(m.feed(l) for l in OTHER))
    m.close()
    v = o.getvalue()
    frames = [f.rstrip() for f in v.split("\r") if f.strip()]
    ok("meter tty: one self-updating line (\\r, a single newline at the end)", v.count("\n") == 1 and v.endswith("\n") and v.count("\r") >= 4, repr(v))
    ok("meter tty: live line = name, percent, done / total, speed, time left",
       "    writing system_b part 1: 11% (272 MB / 2.27 GB), 7.4 MB/s, ~5 min left" in frames, frames)
    ok("meter tty: half way", "    writing system_b part 1: 50% (1.13 GB / 2.27 GB), 7.5 MB/s, ~3 min left" in frames, frames)
    ok("meter tty: summary stays after a long transfer",
       frames[-1] == "    writing system_b part 1: 100% (2.27 GB) in 5 min 38 s, 6.9 MB/s", frames[-1])
    ok("meter tty: no mtkclient text on the screen", "Progress" not in v and "█" not in v and "Done |" not in v)
    raw = [f.rstrip("\n") for f in v.split("\r")[1:]]
    ok("meter tty: every redraw covers the line before it", all(len(b) >= len(a.rstrip()) for a, b in zip(raw, raw[1:])), raw)

    # terminal: a short transfer (boot, 40 MB, 5 s) shows its line and then clears it; tiny ones show nothing
    c, o = Clock(), io.StringIO()
    m = ik.Meter("boot_b", out=o, tty=True, clock=c, width=100)
    m.feed("Done |----------| 5.0% Write: (0x200000/0x2800000),0.00 MB/s\n"); c.t += 0.5
    m.feed(REAL["small_write"]); c.t += 5
    m.feed(REAL["small_end"]); m.close()
    v = o.getvalue()
    ok("meter tty: short transfer leaves no line behind", "writing boot_b: 10% (4 MB / 40 MB)" in v and "\n" not in v
       and v.endswith("\r") and v.rsplit("\r", 2)[-2].strip() == "", repr(v))
    o = io.StringIO()
    m = ik.Meter("vbmeta_b", out=o, tty=True, clock=Clock(), width=100)
    for l in ("Done |██--------| 25.0% Write: (0x200000/0x800000),0.00 MB/s\n",
              "Progress: |█████-----| 50.0% Write: (0x400000/0x800000), 13.71 MB/s  \n",
              "Progress: |██████████| 100.0% Write: (0x800000/0x800000), 7.57 MB/s  \n"):
        m.feed(l)
    m.close()
    ok("meter tty: an 8 MB transfer prints nothing", o.getvalue() == "", repr(o.getvalue()))

    # terminal: readback is called "checking"; a narrow terminal never wraps; an aborted transfer keeps its line
    c, o = Clock(), io.StringIO()
    m = ik.Meter("system_b part 1", verify=True, out=o, tty=True, clock=c, width=40)
    m.feed("Done |----------| 0.0% Read: (0x10000/0x913D2000),0.00 MB/s\n"); c.t += 20
    m.feed(REAL["read_secs"]); m.close()
    v = o.getvalue()
    ok("meter tty: readback = checking", "checking system_b part 1: 30%" in v, repr(v))
    ok("meter tty: cut to the terminal width", max(len(f) for f in v.replace("\n", "").split("\r")) <= 39, repr(v))
    ok("meter tty: a transfer that stops early keeps its last line", v.endswith("\n") and v.count("\n") == 1)

    # no terminal (pipe): the backup read of the install test; partition names come from mtkclient's own lines
    c, o = Clock(), io.StringIO()
    m = ik.Meter(None, out=o, tty=False, clock=c)
    m.feed('DaHandler - Dumping partition "boot_a"\n')
    for l in ("Done |----------| 0.2% Read: (0x10000/0x2800000),0.00 MB/s\n", REAL["read_noleft"],
              "Progress: |██████████| 100.0% Read: (0x2800000/0x2800000), 25.26 MB/s  \n"):
        m.feed(l)
    m.feed('DaHandler - Dumping partition "boot_b"\n')        # same size as boot_a: must count as a new transfer
    for l in ("Done |----------| 0.2% Read: (0x10000/0x2800000),0.00 MB/s\n",
              "Progress: |██████████| 100.0% Read: (0x2800000/0x2800000), 28.09 MB/s  \n"):
        m.feed(l)
    ok("meter pipe: short transfers print nothing", o.getvalue() == "", repr(o.getvalue()))
    m.feed(OTHER[0])
    total = 0x300000000
    m.feed(REAL["first_read"])
    for i in range(1, 2000):                              # 0.05 % steps like the real run, 27 MB/s
        c.t += 0.2275
        done = total * i // 2000
        m.feed("Progress: |----------| %.1f%% Read: (0x%X/0x%X), 27.0 MB/s 01m:00s left \n" % (100.0 * done / total, done, total))
    c.t += 0.2275
    m.feed("Progress: |██████████| 100.0% Read: (0x2FFFF0000/0x300000000), 27.0 MB/s  \n")   # rounds to 100.0 before the end
    m.feed(REAL["read_end"]); m.close()
    lines = o.getvalue().splitlines()
    ok("meter pipe: a line every 10 % and a summary (10 lines), no \\r", len(lines) == 10 and "\r" not in o.getvalue(), lines)
    ok("meter pipe: first line", lines[0] == "    reading super: 10% (1.20 GB / 12.00 GB), 27.0 MB/s, ~7 min left", lines[0])
    ok("meter pipe: 90 %", lines[8].startswith("    reading super: 90% (10.80 GB / 12.00 GB), 27.0 MB/s, ~"), lines[8])
    ok("meter pipe: summary", lines[9] == "    reading super: 100% (12.00 GB) in 7 min 35 s, 27.0 MB/s", lines[9])

    # Mtk._run with a stand-in for mtkclient that prints the real lines the way mtkclient does (overwriting with \r):
    # the log keeps every line, the screen gets the meter, the returned text and error tail carry no progress lines
    fake = os.path.join(WORK, "fake-mtk.py")
    body = [OTHER[1], OTHER[0], REAL["first_read"], REAL["read_start"], REAL["read_10"], REAL["read_25"], REAL["read_50"],
            REAL["read_999"], REAL["read_end"], OTHER[3]]
    open(fake, "w", encoding="utf-8").write(
        "import sys\nsys.stdout.reconfigure(encoding='utf-8')\nfor l in %r:\n"
        "    if l.startswith(('Progress', 'Done |')):\n        sys.stdout.write('\\r' + l.rstrip('\\n'))\n"
        "        if '100.0%%' in l: sys.stdout.write('\\n')\n    else:\n        sys.stdout.write(l)\n"
        "    sys.stdout.flush()\nsys.exit(int(sys.argv[-1]) if sys.argv[-1].isdigit() else 0)\n" % (body,))
    for rc in (0, 3):
        log = os.path.join(WORK, "run-%d.log" % rc)
        open(log, "w").close()
        mt = ik.Mtk([sys.executable, "-I", fake], os.path.join(WORK, "run-session-%d" % rc), False, log)
        mt.connected = True
        scr, text, err = io.StringIO(), None, None
        with contextlib.redirect_stdout(scr):
            try:
                text = mt._run(["r", "super", "x.bin", str(rc)])
            except ik.Stop as e:
                err = str(e)
        logged = open(log, encoding="utf-8").read()
        ok("run (exit %d): the log has every mtkclient line, progress included" % rc,
           all(l.strip() in logged for l in body) and logged.count("Progress: |") == 6 and logged.startswith("+ mtk r super x.bin"), logged[:300])
        ok("run (exit %d): the screen shows the meter, not mtkclient's lines" % rc,
           "Progress" not in scr.getvalue() and "    reading super: 10% (1.19 GB / 12.00 GB)" in scr.getvalue(), scr.getvalue())
        if rc == 0:
            ok("run: returned text has the other lines only", text is not None and "Progress" not in text and "Dumping partition" in text, text)
        else:
            ok("run: a failure reports mtkclient's last real lines, not progress lines",
               err and "exit 3" in err and "Dumped sector" in err and "Progress" not in err, err)


# ---- unit ---------------------------------------------------------------------------------------------------------
def unit():
    meter()
    gapps_unit()
    stock, tested = rd(os.path.join(DUMP, "boot_b.bin")), rd(os.path.join(ALPHA2, "boot.img"))
    info = ik.kit_info(KIT)
    ok("classify stock", ik.classify_boot(stock, KIT) == "stock")
    ok("classify tested InKognito boot", ik.classify_boot(tested, KIT) == "inkognito")
    ok("classify magisk-only (WRITE 4 image)",
       ik.classify_boot(rd(os.path.join(BIGME, "work/sdcard/boot_b_backup_magisk_2026-10-18.bin")), KIT) == "magisk")
    b = ik.build_boot(stock, KIT)
    q, t = ik.boot_parse(b), ik.boot_parse(tested)
    ok("boot from stock: ramdisk == tested", ik.gunzip(q["ramdisk"]) == ik.gunzip(t["ramdisk"]))
    ok("boot from stock: kernel/dtb == tested", q["kernel"] == t["kernel"] and q["dtb"] == t["dtb"])
    ok("boot from stock: AVB vbmeta blob == tested", q["avb"]["vbmeta"] == t["avb"]["vbmeta"])
    ok("boot from stock: 40 MiB", len(b) == 0x2800000)
    ok("boot from the tested InKognito boot (update) == boot from stock", ik.gunzip(ik.boot_parse(ik.build_boot(tested, KIT))["ramdisk"])
       == ik.gunzip(q["ramdisk"]))
    raises("boot refuses a Magisk-only image",
           lambda: ik.build_boot(rd(os.path.join(BIGME, "work/sdcard/boot_b_backup_magisk_2026-10-18.bin")), KIT), "not the stock")
    bad = bytearray(stock); bad[4096 + 100] ^= 1        # one kernel byte
    raises("boot refuses a changed kernel", lambda: ik.build_boot(bytes(bad), KIT), "not the stock")
    sv = rd(os.path.join(DUMP, "vbmeta_b.bin"))
    ok("vbmeta: stock -> flag, 1 byte", sha(ik.build_vbmeta(sv, KIT)) == info["out"]["vbmeta"]
       and sum(x != y for x, y in zip(sv, ik.build_vbmeta(sv, KIT))) == 1)
    ok("vbmeta: already flagged stays", ik.build_vbmeta(ik.build_vbmeta(sv, KIT), KIT) == ik.build_vbmeta(sv, KIT))
    raises("vbmeta refuses another vbmeta", lambda: ik.build_vbmeta(rd(os.path.join(DUMP, "vbmeta_a.bin")), KIT), "not the stock")
    sl = rd(os.path.join(DUMP, "logo.bin"))
    ok("logo: stock -> tested, byte-identical", ik.build_logo(sl, KIT) == rd(os.path.join(ALPHA2, "logo.img")))
    raises("logo refuses a custom logo", lambda: ik.build_logo(sl[:100] + b"x" + sl[101:], KIT), "--no-logo")
    head = rd(os.path.join(DUMP, "super.bin"))[:0x100000] if os.path.getsize(os.path.join(DUMP, "super.bin")) else b""
    r, _ = ik.system_ranges(head, "b", 2437349376)
    ok("super: system_b = super+0x23d00000 (WRITE 2 offset)", r == [(0x23d00000, 2437349376)], r)
    r2, _ = ik.system_ranges(head, "b", 0x12d780000 + 4096)   # system_b has 5 extents; the 2nd is at 0x23c80000
    ok("super: image past extent 0 continues in extent 1", r2 == [(0x23d00000, 0x12d780000), (0x23c80000, 4096)], r2)
    total = sum(n for _, n in ik.lp_partitions(head, 1)[0]["system_b"])
    raises("super: image larger than system_b", lambda: ik.system_ranges(head, "b", total + 4096), "needs")
    mms = struct.unpack_from("<I", head, 4096 + 40)[0]
    stale = bytearray(head); b0, b1 = 4096 + 8192, 4096 + 8192 + mms
    stale[b1:b1 + mms] = head[b0:b0 + mms]             # slot-B view replaced by the stale slot-0 table (Phase A)
    raises("super: stale table (vendor_b missing) stops", lambda: ik.system_ranges(bytes(stale), "b", 4096), "vendor_b")
    misc = rd(os.path.join(DUMP, "misc.bin"))
    ok("misc: dump slot b", ik.misc_slot(misc) == "b")
    m = bytearray(misc); m[0x8000:0x8008] = bytes([2]) + struct.pack("<I", 0x56740AB0) + bytes([3, 0, 0])
    ok("misc: VAB merging detected", ik.misc_vab_status(bytes(m)) == 3)
    if DEV:
        dm = rd(os.path.join(DEV, "misc.bin"))
        ok("device backup: slot b, VAB none", ik.misc_slot(dm) == "b" and ik.misc_vab_status(dm) == 0)
        ok("device backup: boot_b is InKognito", ik.classify_boot(rd(os.path.join(DEV, "boot_b.bin")), KIT) == "inkognito")
        with open(os.path.join(DEV, "super.bin"), "rb") as f:
            dh = f.read(0x100000)
        ok("device backup: system_b range unchanged", ik.system_ranges(dh, "b", 2437349376)[0] == [(0x23d00000, 2437349376)])
    # guards
    mt = ik.Mtk(["false"], WORK, True, os.path.join(WORK, "guard.log"))
    raises("guard: seccfg", lambda: mt.write_part("seccfg", "/dev/null"), "refusing")
    raises("guard: waveform", lambda: mt.read_parts(["waveform"], ["/dev/null"]), "refusing")
    raises("guard: lk_a", lambda: mt.write_part("lk_a", "/dev/null"), "refusing")
    raises("guard: boot_a not on the write list", lambda: mt.write_part("boot_a", "/dev/null"), "write list")
    mt.allowed_ranges = [(0x4f000000 + 0x23d00000, 4096)]
    raises("guard: range outside system_b", lambda: mt.write_range(0x4f000000, 4096, "/dev/null"), "write list")
    raises("guard: range overlapping the end", lambda: mt.write_range(0x4f000000 + 0x23d00000, 8192, "/dev/null"), "write list")
    luts()


# ---- the stock color tables (g_c001 / g_c002) from the user's own firmware ---------------------------------------
def luts():
    bmpdir = os.path.join(BIGME, "work/shim/lut")                     # the two stock BMPs (private input)
    raws = [ik.bmp_to_rgb(rd(os.path.join(bmpdir, n + ".bmp"))) for n in ik.LUT_NAMES]
    ok("luts: BMP -> raw RGB has the pinned SHA-256 (the bytes the shim was tested with)", [sha(r) for r in raws] == list(ik.LUT_SHA256))
    ok("luts: raw layout 786432 bytes, first pixel = bottom-left BMP pixel's RGB",
       len(raws[0]) == ik.LUT_BYTES == 786432 and raws[0][:3] == bytes(reversed(rd(os.path.join(bmpdir, "g_c001.bmp"))[54 + 511 * 2048:54 + 511 * 2048 + 3])))
    ok("luts: the stock dump's super (system_b, ext4 inside the dynamic partition) gives the same tables",
       ik.luts_check(ik.luts_from_backup(ik.Backup(DUMP))) == raws)
    if os.path.isfile(os.path.join(BIGME, "work/super/system_b.img")):
        with open(os.path.join(BIGME, "work/super/system_b.img"), "rb") as fh:
            def rdimg(off, n):
                fh.seek(off); return fh.read(n)
            ok("luts: an extracted system image gives the same tables", ik.luts_from_system(rdimg) == raws)
    ok("luts: check accepts the tested tables", ik.luts_check(raws) == raws)
    flipped = bytearray(raws[1]); flipped[1000] ^= 1
    raises("luts: one flipped byte is refused", lambda: ik.luts_check([raws[0], bytes(flipped)]), "not the table")
    raises("luts: wrong size is refused", lambda: ik.luts_check([raws[0][:-1], raws[1]]), "not the table")
    raises("luts: not a BMP", lambda: ik.bmp_to_rgb(b"hello" * 100), "not a bmp")
    bad = bytearray(rd(os.path.join(bmpdir, "g_c001.bmp"))); bad[18:22] = struct.pack("<i", 256)
    raises("luts: BMP of the wrong size", lambda: ik.bmp_to_rgb(bytes(bad)), "512x512")
    raises("luts: truncated BMP", lambda: ik.bmp_to_rgb(rd(os.path.join(bmpdir, "g_c001.bmp"))[:5000]), "512x512")
    raises("luts: random bytes are not ext4", lambda: ik.luts_from_system(lambda o, n: bytes(n)), "not an ext4")
    raises("luts: all 0xff is not ext4 either", lambda: ik.luts_from_system(lambda o, n: b"\xff" * n), "not an ext4")
    # a real (small) ext4 made with mke2fs -d: our reader against files of known content, missing files, no stock names
    mk = shutil.which("mke2fs", path="/opt/homebrew/opt/e2fsprogs/sbin:/usr/sbin:/sbin:/usr/bin")
    if mk:
        root = os.path.join(WORK, "ext4root"); shutil.rmtree(root, ignore_errors=True)
        os.makedirs(os.path.join(root, "system/etc")); os.makedirs(os.path.join(root, "system/other"))
        synth = []
        for n in (1, 2):                                          # synthetic 512x512 32-bpp BMPs (not Bigme data)
            hdr = b"BM" + struct.pack("<IHHI", 54 + 512 * 512 * 4, 0, 0, 54) + struct.pack("<IiiHHIIiiII", 40, 512, 512, 1, 32, 0, 512 * 512 * 4, 2835, 2835, 0, 0)
            body = bytes((x * 3 + y * 5 + n * 11) & 255 for y in range(512) for x in range(512) for _ in range(4))
            open(os.path.join(root, "system/etc/g_c00%d" % n), "wb").write(hdr + body); synth.append(hdr + body)
        for i in range(300):                                      # a directory big enough to need several blocks
            open(os.path.join(root, "system/other/f%03d" % i), "wb").write(b"x")
        for i in range(300):
            open(os.path.join(root, "system/etc/pad%03d.xml" % i), "wb").write(b"y" * i)
        img = os.path.join(WORK, "tiny-ext4.img")
        subprocess.run([mk, "-q", "-F", "-t", "ext4", "-O", "^has_journal", "-b", "4096", "-d", root, img, "16M"], check=True, stdout=subprocess.DEVNULL)
        with open(img, "rb") as fh:
            def rdt(off, n):
                fh.seek(off); return fh.read(n)
            got = ik.luts_from_system(rdt)
            ok("luts: ext4 reader finds /system/etc/g_c001 and g_c002 in a directory of 300+ entries and decodes them",
               got == [ik.bmp_to_rgb(x) for x in synth])
            fs = ik.Ext4(rdt)
            ok("luts: ext4 reader: a file by name, size and content", fs.read_file("/system/etc/pad123.xml") == b"y" * 123)
            ok("luts: ext4 reader: missing file -> None, directory is not a file",
               fs.read_file("/system/etc/nope") is None and fs.read_file("/system/etc") is None and fs.read_file("/nope/x") is None)
            raises("luts: synthetic tables fail the pin (never installed)", lambda: ik.luts_check(got), "not the table")
        shutil.rmtree(root)
        os.remove(img)
    else:
        print("SKIP luts: ext4 reader on a made image (mke2fs not found)")
    # cli: sources, outputs, push through the mock adb
    out = os.path.join(WORK, "luts-out")
    shutil.rmtree(out, ignore_errors=True)
    rc, txt = cli_run(["luts", "--bmp-dir", bmpdir, "--out", out])
    ok("luts cli: --bmp-dir writes both files with the pinned hashes",
       rc == 0 and [sha(rd(os.path.join(out, n + ".rgb"))) for n in ik.LUT_NAMES] == list(ik.LUT_SHA256) and "--push" in txt, txt[-500:])
    out2 = os.path.join(WORK, "luts-out2")
    shutil.rmtree(out2, ignore_errors=True)
    rc, txt = cli_run(["luts", "--backup", DUMP, "--out", out2])
    ok("luts cli: --backup (the stock dump) writes the same files", rc == 0 and rd(os.path.join(out2, "g_c001.rgb")) == rd(os.path.join(out, "g_c001.rgb")), txt[-500:])
    rc, txt = cli_run(["luts"])
    ok("luts cli: no source -> STOP, rc 1", rc == 1 and "exactly one source" in txt, txt[-300:])
    rc, txt = cli_run(["luts", "--backup", DUMP, "--bmp-dir", bmpdir])
    ok("luts cli: two sources -> STOP, rc 1", rc == 1 and "exactly one source" in txt, txt[-300:])
    rc, txt = cli_run(["luts", "--bmp-dir", os.path.join(WORK, "nonexistent")])
    ok("luts cli: missing files -> STOP, rc 1", rc == 1 and "not found" in txt, txt[-300:])
    other = os.path.join(WORK, "otherbmp"); shutil.rmtree(other, ignore_errors=True); os.makedirs(other)
    b = bytearray(rd(os.path.join(bmpdir, "g_c001.bmp"))); b[60] ^= 1
    open(os.path.join(other, "g_c001.bmp"), "wb").write(bytes(b)); shutil.copy(os.path.join(bmpdir, "g_c002.bmp"), other)
    shutil.rmtree(out2, ignore_errors=True)
    rc, txt = cli_run(["luts", "--bmp-dir", other, "--out", out2])
    ok("luts cli: tables of another firmware -> STOP, nothing written", rc == 1 and "SHA-256 differs" in txt and not os.path.exists(out2), txt[-400:])
    log = os.path.join(WORK, "mock-calls.log"); open(log, "w").close()
    rc, txt = cli_run(["luts", "--bmp-dir", bmpdir, "--out", out, "--push", "--dry-run"])
    ok("luts cli: --push --dry-run prints the adb calls and calls no mock",
       rc == 0 and "push" in txt and "/data/local/tmp/b1051c-lut" in txt and os.path.getsize(log) == 0, txt[-500:])
    st = os.path.join(WORK, "mock-state"); shutil.rmtree(os.path.join(st, "lut-drop"), ignore_errors=True)
    rc, txt = cli_run(["luts", "--bmp-dir", bmpdir, "--out", out, "--push"])
    calls = open(log).read()
    ok("luts cli: --push: mkdir, then one push per file; the drop box holds the exact files; restart hint",
       rc == 0 and "shell mkdir -p /data/local/tmp/b1051c-lut" in calls and calls.count("MOCK adb push ") == 2
       and [sha(rd(os.path.join(st, "lut-drop", n + ".rgb"))) for n in ik.LUT_NAMES] == list(ik.LUT_SHA256) and "Restart the tablet ONCE" in txt, txt[-500:] + calls)
    # the module's post-fs-data step, on a sandbox tree (LUT_ROOT) with the real hashes
    modsh = os.path.join(BIGME, "work/module/b1051c-eink-compat/post-fs-data.sh")
    src = open(modsh).read()
    a0, a1 = src.index("# Stock color LUTs g_c001"), src.index("lut_install\n", src.index("lut_install() {")) + len("lut_install\n")
    ok("module: LUT step is in post-fs-data.sh", a0 > 0 and a1 > a0)
    box = os.path.join(WORK, "modbox"); shutil.rmtree(box, ignore_errors=True); os.makedirs(box)
    open(os.path.join(box, "lut-step.sh"), "w").write(src[a0:a1])
    os.makedirs(os.path.join(box, "bin"))
    for name, body in (("log", 'echo "$*" >> "$BOXLOG"\n'), ("restorecon", "exit 0\n"),
                       ("sha256sum", 'exec /usr/bin/shasum -a 256 "$@"\n')):
        open(os.path.join(box, "bin", name), "w").write("#!/bin/sh\n" + body); os.chmod(os.path.join(box, "bin", name), 0o755)
    def lutstep(root, tag):
        e = dict(os.environ, PATH=os.path.join(box, "bin") + ":/usr/bin:/bin", LUT_ROOT=root, BOXLOG=os.path.join(box, "log-" + tag))
        r = subprocess.run(["/bin/sh", os.path.join(box, "lut-step.sh")], env=e, capture_output=True, text=True)
        return r.returncode, (open(e["BOXLOG"]).read() if os.path.exists(e["BOXLOG"]) else "")
    good = [os.path.join(out, n + ".rgb") for n in ik.LUT_NAMES]
    def put(root, rel, data):
        p = os.path.join(root, rel); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, "wb").write(data); return p
    dst, keep, drop = "data/vendor/b1051c/color", "data/adb/b1051c/lut", "data/local/tmp/b1051c-lut"
    r1 = os.path.join(box, "r1")                                      # nothing at all: rc 0, no file, one warning
    rc, lg = lutstep(r1, "none")
    ok("module: no LUT files -> rc 0, nothing where the composer reads, warning logged",
       rc == 0 and not os.path.exists(os.path.join(r1, dst, "g_c001.rgb")) and "0 of 2 present" in lg, lg)
    for n in ik.LUT_NAMES: put(r1, drop + "/" + n + ".rgb", rd(os.path.join(out, n + ".rgb")))
    rc, lg = lutstep(r1, "drop")                                      # a good drop box
    ok("module: good drop box -> installed for the composer, private copy kept, drop box emptied",
       rc == 0 and all(rd(os.path.join(r1, dst, n + ".rgb")) == rd(os.path.join(out, n + ".rgb")) for n in ik.LUT_NAMES)
       and all(os.path.isfile(os.path.join(r1, keep, n + ".rgb")) for n in ik.LUT_NAMES)
       and not os.path.exists(os.path.join(r1, drop, "g_c001.rgb")) and "installed from the drop box" in lg and "of 2 present" not in lg, lg)
    os.remove(os.path.join(r1, dst, "g_c001.rgb"))
    put(r1, dst + "/g_c002.rgb", b"junk")
    rc, lg = lutstep(r1, "heal")                                      # later boots: missing / wrong destination healed from the kept copy
    ok("module: later boot restores a missing or wrong destination file from the kept copy",
       rc == 0 and all(rd(os.path.join(r1, dst, n + ".rgb")) == rd(os.path.join(out, n + ".rgb")) for n in ik.LUT_NAMES), lg)
    put(r1, drop + "/g_c001.rgb", b"x" * 786432)                      # right size, wrong hash: ignored, kept copy stays
    rc, lg = lutstep(r1, "badhash")
    ok("module: wrong-hash drop is ignored and removed, the good file stays",
       rc == 0 and "ignored" in lg and rd(os.path.join(r1, dst, "g_c001.rgb")) == rd(os.path.join(out, "g_c001.rgb"))
       and not os.path.exists(os.path.join(r1, drop, "g_c001.rgb")), lg)
    put(r1, keep + "/g_c002.rgb", b"damaged")                         # kept copy damaged: the file for the composer is removed (never wrong)
    rc, lg = lutstep(r1, "badkeep")
    ok("module: damaged kept copy -> no wrong file left for the composer, 1 of 2 warning",
       rc == 0 and not os.path.exists(os.path.join(r1, dst, "g_c002.rgb")) and os.path.isfile(os.path.join(r1, dst, "g_c001.rgb")) and "1 of 2 present" in lg, lg)
    r2 = os.path.join(box, "r2"); put(r2, drop + "/g_c001.rgb", b"short")   # wrong size only
    rc, lg = lutstep(r2, "short")
    ok("module: short drop file is ignored", rc == 0 and "ignored" in lg and not os.path.exists(os.path.join(r2, dst, "g_c001.rgb")), lg)
    shutil.rmtree(box)


# ---- cli (dry runs: no mock may be called) ------------------------------------------------------------------------
def env():
    e = dict(os.environ, PYTHONDONTWRITEBYTECODE="1", PATH=os.path.join(HERE, "mockbin") + ":/usr/bin:/bin:/usr/sbin:/sbin",
             MOCK_LOG=os.path.join(WORK, "mock-calls.log"), MOCK_STATE=os.path.join(WORK, "mock-state"))
    return e


def cli_run(args, stdin="", extra_env=None):
    e = env(); e.update(extra_env or {})
    p = subprocess.run([sys.executable, "-I", os.path.join(REL, "inkognito.py")] + args, cwd=WORK, env=e,
                       input=stdin, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    return p.returncode, p.stdout


def cli():
    log = os.path.join(WORK, "mock-calls.log")
    open(log, "w").close()
    mb = os.path.join(HERE, "mockbin")
    ok("mocks first in PATH", shutil.which("adb", path=env()["PATH"]) == os.path.join(mb, "adb")
       and shutil.which("mtk", path=env()["PATH"]) == os.path.join(mb, "mtk"))
    cases = [("help", ["--help"], 0), ("install dry", ["install", "--dry-run"], 0),
             ("install dry skip-adb no-logo", ["install", "--dry-run", "--skip-adb", "--slot", "b", "--no-logo"], 0),
             ("update dry", ["update", "--dry-run", "--variant", "gapps"], 0),
             ("restore dry", ["restore-stock", "--dry-run", "--backup", DUMP, "--slot", "b"], 0),
             ("backup dry", ["backup", "--dry-run"], 0),
             ("bad slot", ["install", "--dry-run", "--slot", "c"], 2),
             ("unknown option", ["install", "--frobnicate"], 2),
             ("restore without backup", ["restore-stock", "--dry-run"], 1)]
    for name, args, want in cases:
        rc, out = cli_run(args)
        open(os.path.join(WORK, "out-%s.txt" % name.replace(" ", "-")), "w").write(out)
        ok("cli: %s (rc %d)" % (name, rc), rc == want, out[-400:])
    rc, out = cli_run(["install", "--dry-run", "--variant", "gapps"])
    order = [l for l in out.splitlines() if "[dry-run]" in l and re.search(r"[/ ]mtk ", l)]
    ok("cli: install ends with what to do next (USB debugging prompt, one restart after setup, USB debugging off)",
       all(t in out for t in ('"Allow USB debugging?"', "restart the tablet ONCE", "turn USB debugging off", "hold the power button for 3 to 5 seconds")), out[-900:])
    rc_u, out_u = cli_run(["update", "--dry-run", "--variant", "gapps"])
    ok("cli: update does not ask for the extra restart", rc_u == 0 and "restart the tablet ONCE" not in out_u and "Your apps and settings stay" in out_u, out_u[-500:])
    ok("cli: the banner names this release", ik.RELEASE_NAME in out and re.match(r"InKognito-B1051CPro-((alpha|beta|rc)\d+|v\d+\.\d+)-\d{8}$", ik.RELEASE_NAME), out[:200])
    ok("cli: dry-run prints printgpt first and reset last", order and "printgpt" in order[0] and order[-1].rstrip().endswith("reset"), order[:2])
    ok("cli: dry-run writes zeros to metadata", any("mtk w metadata " in l for l in order))
    ok("cli: dry-run without a backup shows no concrete super offset", "<super + system_b offset" in out and "wo 0x4f000000 " not in out)
    rc, out = cli_run(["install", "--dry-run", "--skip-adb", "--variant", "gapps", "--backup", DUMP])
    ok("cli: dry-run with --backup computes the real system_b offset",
       rc == 0 and "wo 0x72d00000 %#x " % os.path.getsize(os.path.join(REL, "system.img")) in out, out[-600:])
    ok("cli: no mock was called by any dry run", os.path.getsize(log) == 0, open(log).read()[:300])
    # damaged release file
    k = os.path.join(REL, "kit", "boot", "magiskinit")
    keep = rd(k)
    try:
        open(k, "ab").write(b"x")
        rc, out = cli_run(["install", "--dry-run"])
        ok("cli: damaged kit file -> MISMATCH, rc 1", rc == 1 and "MISMATCH" in out, out[-300:])
    finally:
        open(k, "wb").write(keep)
    gapps_cli()


# ---- Google apps built on the user's computer (gapps): a LOCAL fixture archive and a fake pin, never the real download ----
GX = {"privapp": '<?xml version="1.0" encoding="utf-8"?>\n<permissions>\n  <privapp-permissions package="com.google.android.gms"><permission name="android.permission.A"/></privapp-permissions>\n'
                 '  <privapp-permissions package="com.google.android.gsf"><permission name="android.permission.B"/></privapp-permissions>\n'
                 '  <privapp-permissions package="com.other.app"><permission name="android.permission.C"/></privapp-permissions>\n</permissions>\n',
      "sysconfig": '<config>\n  <allow-in-power-save package="com.google.android.gms"/>\n  <allow-in-power-save package="com.other.app"/>\n'
                   '  <allow-implicit-broadcast action="x.y"/>\n  <backup-transport-whitelisted-service service="com.google.android.gms/.Backup"/>\n'
                   '  <backup-transport-whitelisted-service service="com.other.app/.Backup"/>\n  <feature name="x"/>\n</config>\n',
      "hiddenapi": '<config>\n  <hidden-api-whitelisted-app package="com.google.android.gsf"/>\n  <hidden-api-whitelisted-app package="com.other.app"/>\n</config>\n',
      "exceptions": '<exceptions>\n  <exception package="com.google.android.apps.restore" sha256-cert-digest="AA:BB"><permission name="p" fixed="false"/></exception>\n'
                    '  <exception package="com.other.app"><permission name="q"/></exception>\n</exceptions>\n'}


def gapps_fixture(d, tag="FIXTURE", bad=None, drop=None, truncate=False):
    """A fake 'MindTheGapps' zip with the member layout of the pinned release and a pin file that matches it.
    bad: member whose pinned hash is wrong; drop: member left out of the zip. Returns (zip path, pin file, pin dict)."""
    import json as _j, zipfile as _z
    os.makedirs(d, exist_ok=True)
    pin = ik.GAPPS_PIN
    name = "MindTheGapps-%s.zip" % tag
    zp = os.path.join(d, "src-" + name)
    files = {}
    with _z.ZipFile(zp, "w", _z.ZIP_DEFLATED) as z:
        for m in pin["copy"]:
            data = (m + "\n").encode() * 50 + os.urandom(64)
            files[m] = sha(data)
            if m != drop:
                z.writestr(m, data)
        for m, (mode, *_) in pin["trim"].items():
            data = GX[mode].encode()
            files[m] = sha(data)
            if m != drop:
                z.writestr(m, data)
        z.writestr("system/product/app/Unused/Unused.apk", b"not used by the module")
    if bad:
        files[bad] = "0" * 64
    raw = rd(zp)
    if truncate:
        raw = raw[:len(raw) // 2]
        open(zp, "wb").write(raw)
    fix = {"name": name, "label": "MindTheGapps-" + tag, "url": "file://" + zp, "sha256": sha(rd(zp)), "size": os.path.getsize(zp),
           "release_page": "https://example.invalid/fixture", "files": files}
    pf = os.path.join(d, "pin-%s.json" % tag)
    open(pf, "w").write(_j.dumps(fix))
    if truncate:                                   # pin describes the whole archive, the file on disk is cut off
        fix["sha256"] = "1" * 64
        open(pf, "w").write(_j.dumps(fix))
    return zp, pf, dict(pin, **fix)


def with_pin(pf):
    class Ctx:
        def __enter__(self):
            self.old = os.environ.get(ik.GAPPS_PIN_ENV); os.environ[ik.GAPPS_PIN_ENV] = pf
        def __exit__(self, *a):
            os.environ.pop(ik.GAPPS_PIN_ENV, None)
            if self.old is not None:
                os.environ[ik.GAPPS_PIN_ENV] = self.old
    return Ctx()


def gapps_unit():
    with contextlib.redirect_stdout(io.StringIO()) as buf:
        _gapps_unit()
    for line in buf.getvalue().splitlines():
        if line.startswith(('PASS', 'FAIL')):
            print(line)


def _gapps_unit():
    import json as _j, zipfile as _z
    box = os.path.join(WORK, "gapps-unit")
    shutil.rmtree(box, ignore_errors=True)
    pin = ik.GAPPS_PIN
    ok("gapps pin: official GitHub release asset, https, 64-hex SHA-256",
       pin["url"].startswith("https://github.com/MindTheGapps/16.0.0-arm64/releases/download/") and re.fullmatch(r"[0-9a-f]{64}", pin["sha256"])
       and pin["url"].endswith(pin["name"]) and pin["size"] > 4e8)
    ok("gapps pin: every member the module uses is pinned, the swipe library comes from the same download",
       set(pin["copy"]) | set(pin["trim"]) == set(pin["files"]) and "system/product/lib64/libjni_latinimegoogle.so" in pin["copy"]
       and all(re.fullmatch(r"[0-9a-f]{64}", h) for h in pin["files"].values()))
    # XML subsets
    for mode, kept, dropped in (("privapp", [b"com.google.android.gms", b"com.google.android.gsf"], [b"com.other.app"]),
                                ("sysconfig", [b"com.google.android.gms", b"x.y", b"gms/.Backup"], [b"com.other", b'name="x"']),
                                ("hiddenapi", [b"com.google.android.gsf"], [b"com.other.app"]),
                                ("exceptions", [b"com.google.android.apps.restore", b'fixed="false"'], [b"com.other.app"])):
        out = ik.gapps_trim_xml(mode, GX[mode].encode(), "LABEL member.xml", ["com.google.android.gms", "com.google.android.gsf", "com.google.android.apps.restore"])
        ok("gapps trim %s: keeps %s, drops the rest" % (mode, [k.decode() for k in kept][:1]),
           out.startswith(b'<?xml version="1.0" encoding="utf-8"?>\n') and all(k in out for k in kept) and not any(k in out for k in dropped) and b"LABEL member.xml" in out, out)
    import xml.etree.ElementTree as ET
    if hasattr(ET, "indent"):                     # 3.9+: the 3.8 fallback gives the same layout
        r = ET.fromstring(GX["sysconfig"]); [setattr(e, "tail", None) for e in r]
        c = ET.Element(r.tag); c.append(ET.Comment(" x ")); [c.append(e) for e in list(r)[:2]]
        a, b = ET.fromstring(ET.tostring(c)), ET.fromstring(ET.tostring(c))
        ET.indent(a, space="    "); ik._indent(b)
        ok("gapps trim: own indent() == ElementTree.indent()", ET.tostring(a) == ET.tostring(b))
    raises("gapps trim: broken XML is a clear stop", lambda: ik.gapps_trim_xml("privapp", b"<permissions", "L", ["a"]), "not valid xml")
    # download + build from the fixture
    zp, pf, fpin = gapps_fixture(box)
    cache = os.path.join(box, "cache")
    with with_pin(pf):
        got = ik.gapps_download(ik.gapps_pin(), cache)
        ok("gapps download: file:// fixture, verified and moved into the cache", rd(got) == rd(zp) and not os.path.exists(got + ".part"))
        os.unlink(zp)                              # the cache must serve the second call: nothing is downloaded again
        ok("gapps download: a cached, verified file is reused (source gone)", ik.gapps_download(ik.gapps_pin(), cache) == got)
        mod = os.path.join(box, "mod.zip")
        ik.gapps_build_module(got, ik.gapps_pin(), mod)
    z = _z.ZipFile(mod)
    names = set(z.namelist())
    ok("gapps module: skeleton + the pinned members + SHA256SUMS, nothing else from the archive",
       {"module.prop", "customize.sh", "post-fs-data.sh", "system.prop", "SHA256SUMS", "META-INF/com/google/android/update-binary",
        "system/system_ext/priv-app/Provision/.replace"} <= names
       and set(fpin["copy"]) | set(fpin["trim"]) <= names and "system/product/app/Unused/Unused.apk" not in names)
    ok("gapps module: module.prop is b1051c-gapps", b"id=b1051c-gapps" in z.read("module.prop").split(b"\n"))
    ok("gapps module: copied files are byte-identical to the archive's, subsets are subsets",
       all(sha(z.read(m)) == fpin["files"][m] for m in fpin["copy"]) and b"com.other.app" not in z.read(sorted(fpin["trim"])[0]))
    sums = dict((l.split("  ", 1)[1], l.split("  ", 1)[0]) for l in z.read("SHA256SUMS").decode().splitlines())
    ok("gapps module: SHA256SUMS inside the module matches its files", all(sha(z.read(n)) == h for n, h in sums.items()) and len(sums) == len(names) - 1)
    z.close()
    with with_pin(pf):
        mod2 = os.path.join(box, "mod2.zip")
        ik.gapps_build_module(got, ik.gapps_pin(), mod2)
    ok("gapps module: building twice gives the same file", sha(rd(mod)) == sha(rd(mod2)))
    ok("gapps module: --module check accepts it", ik.gapps_module_ok(mod) is None)
    raises("gapps module: --module rejects a stranger", lambda: ik.gapps_module_ok(zp if os.path.exists(zp) else got), "not a b1051c-gapps module")
    # failures: nothing half-built stays behind
    zp2, pf2, _ = gapps_fixture(box, "BADHASH")
    d2 = _j.load(open(pf2)); d2["sha256"] = "2" * 64; open(pf2, "w").write(_j.dumps(d2))
    c2 = os.path.join(box, "cache-bad")
    with with_pin(pf2):
        raises("gapps download: wrong SHA-256 is refused", lambda: ik.gapps_download(ik.gapps_pin(), c2), "not the pinned")
    ok("gapps download: the refused file is deleted", not any(os.path.exists(os.path.join(c2, n)) for n in os.listdir(c2)) if os.path.isdir(c2) else True)
    zp3, pf3, _ = gapps_fixture(box, "GONE")
    os.unlink(zp3)
    with with_pin(pf3):
        raises("gapps download: unreachable source is a clear stop (no tablet change, what to do)",
               lambda: ik.gapps_download(ik.gapps_pin(), os.path.join(box, "cache-gone")), "nothing on the tablet was changed")
        try:
            ik.gapps_download(ik.gapps_pin(), os.path.join(box, "cache-gone"))
        except ik.Stop as e:
            ok("gapps download: failure text names the file option and the later command", "--gapps-zip" in str(e) and "python inkognito.py gapps" in str(e), str(e))
    zp4, pf4, _ = gapps_fixture(box, "TRUNC", truncate=True)
    with with_pin(pf4):
        raises("gapps download: a cut-off download is refused", lambda: ik.gapps_download(ik.gapps_pin(), os.path.join(box, "cache-trunc")), "not the pinned")
    raises("gapps download: non-https address is refused without the test hook",
           lambda: ik.gapps_download(dict(pin, url="http://example.invalid/x.zip"), os.path.join(box, "cache-http")), "non-https")
    zp5, pf5, _ = gapps_fixture(box, "MEMBER", bad="system/product/priv-app/GmsCore/GmsCore.apk")
    m5 = os.path.join(box, "m5.zip")
    with with_pin(pf5):
        raises("gapps build: a member that differs from its pinned hash stops the build",
               lambda: ik.gapps_build_module(zp5, ik.gapps_pin(), m5), "pinned sha-256")
    ok("gapps build: no module or .part is left after a failed build", not os.path.exists(m5) and not os.path.exists(m5 + ".part"))
    zp6, pf6, _ = gapps_fixture(box, "MISSING", drop="system/product/lib64/libjni_latinimegoogle.so")
    with with_pin(pf6):
        raises("gapps build: a missing member means 'not the expected release'",
               lambda: ik.gapps_build_module(zp6, ik.gapps_pin(), os.path.join(box, "m6.zip")), "not the expected mindthegapps")
    raises("gapps zip: --gapps-zip with another file is refused (SHA-256)", lambda: ik.gapps_check_zip(zp6, ik.GAPPS_PIN), "mismatch")
    raises("gapps zip: --gapps-zip that does not exist", lambda: ik.gapps_check_zip(os.path.join(box, "nope.zip"), ik.GAPPS_PIN), "does not exist")
    # skeleton integrity (the release's SHA256SUMS covers gapps-module/)
    prop = os.path.join(ik.GAPPS_DIR, "module.prop")
    keep = rd(prop)
    try:
        if os.path.isfile(os.path.join(ik.HERE, "SHA256SUMS")):
            open(prop, "ab").write(b"#x\n")
            raises("gapps skeleton: a changed module file is a SHA-256 MISMATCH", ik.gapps_skeleton_files, "mismatch")
    finally:
        open(prop, "wb").write(keep)
    ok("gapps skeleton: ours only, no Google binary in gapps-module/",
       all(os.path.getsize(os.path.join(r, f)) < 100000 for r, _, fs in os.walk(ik.GAPPS_DIR) for f in fs))
    # one image in the release: --variant is accepted and ignored
    tmp = os.path.join(box, "one-image"); os.makedirs(tmp)
    open(os.path.join(tmp, "system.img"), "wb").write(b"x")
    old = ik.HERE; ik.HERE = tmp
    try:
        r = ik.Run.__new__(ik.Run); r.a = type("A", (), {"variant": "nogapps"})(); r.dry = True
        ok("one system image: --variant nogapps still picks it", os.path.basename(r.system_image()) == "system.img")
    finally:
        ik.HERE = old
    shutil.rmtree(box, ignore_errors=True)


def gapps_cli():
    box = os.path.join(WORK, "gapps-cli")
    shutil.rmtree(box, ignore_errors=True)
    os.makedirs(box)
    log = os.path.join(WORK, "mock-calls.log")
    state = os.path.join(WORK, "mock-state")
    zp, pf, fpin = gapps_fixture(box)
    cache = os.path.join(box, "cache")
    pe = {ik.GAPPS_PIN_ENV: pf}

    def calls():
        return open(log).read() if os.path.exists(log) else ""

    def reset():
        open(log, "w").close(); shutil.rmtree(state, ignore_errors=True)

    reset()
    rc, out = cli_run(["gapps", "--dry-run"])
    ok("gapps cli: dry-run shows the official URL and the pinned SHA-256, downloads nothing, calls no mock",
       rc == 0 and ik.GAPPS_PIN["url"] in out and ik.GAPPS_PIN["sha256"] in out and "would download" in out and calls() == "", out[-700:])
    rc, out = cli_run(["install", "--dry-run", "--gapps"])
    ok("gapps cli: install --dry-run --gapps plans the download and the follow-up, calls no mock",
       rc == 0 and "would download" in out and "python inkognito.py gapps" in out and calls() == "", out[-900:])
    rc, out = cli_run(["install", "--dry-run"])
    ok("gapps cli: install without --gapps says nothing about Google downloads", rc == 0 and "would download" not in out and "Google    :" not in out, out[-400:])
    reset()
    rc, out = cli_run(["gapps", "--build-only", "--gapps-cache", cache], extra_env=pe)
    mod = os.path.join(cache, "b1051c-gapps-%s.zip" % fpin["label"])
    ok("gapps cli: --build-only downloads (fixture), builds the module, does not touch adb", rc == 0 and os.path.isfile(mod) and calls() == "", out[-800:])
    rc, out = cli_run(["gapps", "--build-only", "--gapps-cache", cache], extra_env=pe)
    ok("gapps cli: second run reuses the verified download", rc == 0 and "already downloaded and verified" in out, out[-500:])
    rc, out = cli_run(["gapps", "--build-only", "--gapps-zip", os.path.join(box, "nope.zip"), "--gapps-cache", cache])
    ok("gapps cli: --gapps-zip that is not there -> STOP, rc 1", rc == 1 and "STOP" in out and "does not exist" in out, out[-300:])

    # onto the (mock) tablet
    reset()
    rc, out = cli_run(["gapps", "--gapps-cache", cache], extra_env=pe)
    c = calls()
    ok("gapps cli: install on a rooted tablet: push, Magisk install, restart", rc == 0 and "push " in c and "magisk --install-module" in c
       and "MOCK adb reboot" in c and os.path.isfile(os.path.join(state, "gapps-staged")) and os.path.isfile(os.path.join(state, "gapps-cleaned")), out[-800:] + c[-600:])
    ok("gapps cli: the module sent is the one built here", rd(os.path.join(state, "gapps-pushed.zip")) == rd(mod))
    ok("gapps cli: no partition tool was used", "MOCK mtk" not in c)
    ok("gapps cli: provisioned=0 -> Google setup replaces Android's setup, no reset of setup flags", "Google setup appears" in out and not os.path.exists(os.path.join(state, "setup-reopened")))
    reset()
    rc, out = cli_run(["gapps", "--gapps-cache", cache], extra_env=dict(pe, MOCK_GAPPS_PRESENT="1"))
    ok("gapps cli: a tablet that has the module keeps it (no push, no restart, no re-download)",
       rc == 0 and "already installed" in out and "push " not in calls() and "reboot" not in calls() and "would" not in out, out[-500:])
    reset()
    rc, out = cli_run(["gapps", "--module", mod, "--reinstall"], extra_env=dict(MOCK_GAPPS_PRESENT="1"))
    ok("gapps cli: --reinstall --module replaces it", rc == 0 and "push " in calls() and os.path.isfile(os.path.join(state, "gapps-staged")), out[-500:])
    reset()
    rc, out = cli_run(["gapps", "--module", mod], extra_env=dict(MOCK_UID="2000"))
    ok("gapps cli: no root and no su -> clear STOP, nothing pushed", rc == 1 and "no root access" in out and "push " not in calls(), out[-400:])
    reset()
    rc, out = cli_run(["gapps", "--module", mod], extra_env=dict(MOCK_UID="2000", MOCK_ROOT="1"))
    ok("gapps cli: adb root is tried when adb shell is not root", rc == 0 and "MOCK adb root" in calls() and "push " in calls(), out[-400:])
    reset()
    rc, out = cli_run(["gapps", "--module", mod], extra_env=dict(MOCK_UID="2000", MOCK_SU="0"))
    ok("gapps cli: falls back to su -c", rc == 0 and "su -c" in calls() and "push " in calls(), out[-400:])
    reset()
    rc, out = cli_run(["gapps", "--module", mod], extra_env=dict(MOCK_MAGISK="0"))
    ok("gapps cli: a tablet without Magisk -> STOP", rc == 1 and "Magisk is not on this tablet" in out and "push " not in calls(), out[-300:])
    reset()
    rc, out = cli_run(["gapps", "--module", mod], extra_env=dict(MOCK_PROVISIONED="1"))
    ok("gapps cli: setup already finished -> says Google setup will not appear, does not reset it",
       rc == 0 and "already finished" in out and not os.path.exists(os.path.join(state, "setup-reopened")), out[-500:])
    reset()
    rc, out = cli_run(["gapps", "--module", mod, "--reopen-setup"], extra_env=dict(MOCK_PROVISIONED="1"))
    ok("gapps cli: --reopen-setup resets the two setup flags", rc == 0 and os.path.isfile(os.path.join(state, "setup-reopened")), out[-500:])
    reset()
    rc, out = cli_run(["gapps", "--module", mod], extra_env=dict(MOCK_INSTALL_FAIL="1"))
    ok("gapps cli: a failing Magisk install stops before the restart", rc == 1 and "reboot" not in calls(), out[-400:])
    # failures never reach the tablet
    reset()
    zpb, pfb, _ = gapps_fixture(box, "BAD")
    import json as _j
    d = _j.load(open(pfb)); d["sha256"] = "3" * 64; open(pfb, "w").write(_j.dumps(d))
    rc, out = cli_run(["install", "--gapps", "--gapps-cache", os.path.join(box, "cache-bad")], extra_env={ik.GAPPS_PIN_ENV: pfb})
    ok("gapps cli: install --gapps with a bad hash stops BEFORE adb or mtk is touched, tablet unchanged, offers the no-Google install",
       rc == 1 and "Nothing on the tablet was changed" in out and "not the pinned" in out and calls() == "", out[-700:] + calls()[:200])
    zpg, pfg, _ = gapps_fixture(box, "NOSRC")
    os.unlink(zpg)
    rc, out = cli_run(["install", "--gapps", "--gapps-cache", os.path.join(box, "cache-nosrc")], extra_env={ik.GAPPS_PIN_ENV: pfg})
    ok("gapps cli: install --gapps offline (source unreachable) stops BEFORE adb or mtk, with what to do",
       rc == 1 and "the download failed" in out and "--gapps-zip" in out and calls() == "", out[-700:])
    rc, out = cli_run(["install", "--dry-run", "--skip-adb", "--slot", "b"])
    ok("gapps cli: the plain install (no Google) is unaffected and calls no mock", rc == 0 and calls() == "", out[-300:])
    shutil.rmtree(box, ignore_errors=True)


# ---- sim: the whole install / update / restore on a disk image -----------------------------------------------------
def sim():
    disk = os.path.join(WORK, "tablet.img")
    gpt = ik.GPT
    size = gpt["userdata"][0] + ik.USERDATA_HEAD + (1 << 20)
    with open(disk, "wb") as f:
        f.truncate(size)
    print("filling the simulated tablet from the stock dump ...")
    with open(disk, "r+b") as d:
        for p in ik.BACKUP_PARTS:
            with open(os.path.join(DUMP, p + ".bin"), "rb") as s:
                d.seek(gpt[p][0])
                for c in iter(lambda: s.read(1 << 24), b""):
                    d.write(c)
        d.seek(gpt["userdata"][0]); d.write(b"\xa5" * ik.USERDATA_HEAD)      # "old user data"

    def region(name=None, off=None, n=None):
        off, n = (gpt[name] if name else (off, n))
        with open(disk, "rb") as f:
            f.seek(off); return f.read(n)

    before = {p: sha(region(p)) for p in ("boot_a", "vbmeta_a", "dtbo_a", "dtbo_b", "misc")}
    e = {"MOCK_DISK": disk}
    bk = os.path.join(WORK, "B1051C-backup")
    rc, out = cli_run(["install", "--skip-adb", "--variant", "gapps", "--backup", bk, "--work", os.path.join(WORK, "w-install")],
                      stdin="FLASH\n", extra_env=e)
    open(os.path.join(WORK, "out-sim-install.txt"), "w").write(out)
    ok("sim install rc 0", rc == 0, out[-800:])
    info = ik.kit_info(KIT)
    sysimg = rd(os.path.join(REL, "system.img"))
    sup = gpt["super"][0]
    ok("sim: boot_b is the InKognito boot", ik.classify_boot(region("boot_b"), KIT) == "inkognito")
    ok("sim: vbmeta_b flagged", sha(region("vbmeta_b")) == info["out"]["vbmeta"])
    ok("sim: logo InKognito", sha(region("logo")) == info["out"]["logo"])
    ok("sim: system_b holds system.img", region(off=sup + 0x23d00000, n=len(sysimg)) == sysimg)
    ok("sim: metadata zero", region("metadata").count(0) == gpt["metadata"][1])
    ok("sim: userdata head zero", region(off=gpt["userdata"][0], n=ik.USERDATA_HEAD).count(0) == ik.USERDATA_HEAD)
    ok("sim: slot A, dtbo and misc untouched", all(sha(region(p)) == h for p, h in before.items()))
    ok("sim: super LP metadata untouched", region(off=sup, n=0x100000) == rd(os.path.join(DUMP, "super.bin"))[:0x100000])
    ok("sim: backup made with SHA256SUMS", os.path.isfile(os.path.join(bk, "SHA256SUMS")))
    ok("sim: install saved the stock color tables from the backup (pinned hashes) and says how to send them",
       [sha(rd(os.path.join(bk, "color-luts", n + ".rgb"))) for n in ik.LUT_NAMES] == list(ik.LUT_SHA256)
       and "luts --backup" in out and "color tables are saved" in out, out[-1500:])
    # progress meter, output piped (no terminal): a line every 10 % for the long transfers, mtkclient's own lines only in the log
    ilog = open(os.path.join(WORK, "w-install", "inkognito.log"), encoding="utf-8").read()
    ok("sim: backup progress on the screen, by partition", "    reading super: 10% (1.20 GB / 12.00 GB)" in out and "    reading super: 100% (12.00 GB) in " in out, out[:1500])
    ok("sim: system write and readback progress", "    writing system_b part 1: 50% (" in out and "    checking system_b part 1: 50% (" in out, out[-2500:])
    ok("sim: short transfers print no progress", "boot_b: 10%" not in out and "userdata head: 10%" not in out)
    ok("sim: mtkclient's progress lines stay in the log, none on the screen",
       "Progress: |" not in out and "Done |" not in out and ilog.count("Progress: |") >= 20 * 20 and "Done |" in ilog, ilog[:400])

    rc, out = cli_run(["update", "--skip-adb", "--variant", "gapps", "--work", os.path.join(WORK, "w-update")], stdin="FLASH\n", extra_env=e)
    open(os.path.join(WORK, "out-sim-update.txt"), "w").write(out)
    ok("sim update rc 0", rc == 0, out[-800:])
    ok("sim update: boot/vbmeta/logo up to date, not written", out.count("already up to date") == 3, out[-800:])
    ok("sim update: no data wipe", "Erasing user data" not in out)
    ok("sim update: tells how to send the color tables once", "python inkognito.py luts --backup" in out, out[-600:])

    # Google apps at install time: a bad pin stops before any write; a good one builds the module, flashes the same image
    gbox = os.path.join(WORK, "gapps-sim")
    shutil.rmtree(gbox, ignore_errors=True)
    zpb, pfb, _ = gapps_fixture(gbox, "SIMBAD")
    import json as _j
    d_ = _j.load(open(pfb)); d_["sha256"] = "4" * 64; open(pfb, "w").write(_j.dumps(d_))
    sys_before = region(off=sup + 0x23d00000, n=len(sysimg))
    rc, out = cli_run(["update", "--skip-adb", "--gapps", "--gapps-cache", os.path.join(gbox, "c-bad"), "--work", os.path.join(WORK, "w-update-gbad")],
                      stdin="FLASH\n", extra_env=dict(e, **{ik.GAPPS_PIN_ENV: pfb}))
    ok("sim update --gapps with a bad hash: rc 1, nothing written", rc == 1 and "Nothing on the tablet was changed" in out and "==> Writing" not in out
       and region(off=sup + 0x23d00000, n=len(sysimg)) == sys_before, out[-600:])
    zpg, pfg, gpin = gapps_fixture(gbox, "SIMGOOD")
    rc, out = cli_run(["update", "--skip-adb", "--gapps", "--gapps-cache", os.path.join(gbox, "c-good"), "--work", os.path.join(WORK, "w-update-g")],
                      stdin="FLASH\n", extra_env=dict(e, **{ik.GAPPS_PIN_ENV: pfg}))
    gmod = os.path.join(gbox, "c-good", "b1051c-gapps-%s.zip" % gpin["label"])
    ok("sim update --gapps: rc 0, module built before the write, Google line in the confirmation, follow-up command printed",
       rc == 0 and os.path.isfile(gmod) and out.index("Building the module") < out.index("==> Writing") and "Google    : not written now" in out
       and "python inkognito.py gapps --gapps-cache" in out and "Erasing user data" not in out, out[-1200:])
    ok("sim update --gapps: system_b is still exactly the release image (no Google file written into it)",
       region(off=sup + 0x23d00000, n=len(sysimg)) == sysimg)
    shutil.rmtree(gbox, ignore_errors=True)

    rc, out = cli_run(["install", "--skip-adb", "--variant", "gapps", "--work", os.path.join(WORK, "w-again")], stdin="FLASH\n", extra_env=e)
    ok("sim: install over InKognito is refused (use update)", rc == 1 and "update" in out, out[-400:])

    os.environ["MOCK_CORRUPT_READ"] = ""
    rc, out = cli_run(["restore-stock", "--skip-adb", "--backup", bk, "--work", os.path.join(WORK, "w-restore")], stdin="RESTORE\n", extra_env=e)
    open(os.path.join(WORK, "out-sim-restore.txt"), "w").write(out)
    ok("sim restore rc 0", rc == 0, out[-800:])
    for p in ("boot_b", "vbmeta_b", "logo", "boot_a", "vbmeta_a", "misc"):
        ok("sim restore: %s == stock dump" % p, region(p) == rd(os.path.join(DUMP, p + ".bin")))
    ok("sim restore: system_b == stock dump",
       sha(region(off=sup + 0x23d00000, n=0x12d780000)) == sha(rd(os.path.join(DUMP, "super.bin"))[0x23d00000:0x23d00000 + 0x12d780000]))

    rc, out = cli_run(["install", "--skip-adb", "--variant", "gapps", "--backup", bk, "--work", os.path.join(WORK, "w-corrupt")],
                      stdin="FLASH\n", extra_env=dict(e, MOCK_CORRUPT_READ="boot_b"))
    ok("sim: readback mismatch stops with a restore hint", rc == 1 and ("changed since this backup" in out or "READBACK" in out), out[-500:])
    os.unlink(disk)


if __name__ == "__main__":
    what = sys.argv[1:] or ["unit", "cli"]
    print("work dir:", WORK)
    for w in what:
        {"unit": unit, "cli": cli, "sim": sim, "luts": luts}[w]()
    print("passed=%d failed=%d" % (P, F))
    sys.exit(1 if F else 0)
