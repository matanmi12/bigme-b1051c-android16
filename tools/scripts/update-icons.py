#!/usr/bin/env python3
"""One command to (re)build the InKognito icon module (own artwork: work/icons-inkognito-min; nothing from work/icons-bigme).

  python3 -I tools/scripts/update-icons.py            # dev module: list apps over adb, build, stage with Magisk (then reboot)
  python3 -I tools/scripts/update-icons.py --dry-run  # only show the plan
  python3 -I tools/scripts/update-icons.py --rom-offline   # ROM module b1051c-icons-v<next>-rom1.zip, NO adb
  python3 -I tools/scripts/update-icons.py --derive-targets OLD_ROM_ICON_MODULE.zip   # (re)write the offline target table

Dev flow: list launchable apps over adb -> icon per mapping.json of the set -> pull base + split APKs ->
build_icon_overlays.py (static RROs) -> work/icons-bigme/module/b1051c-icons (version +1; that dir is only the dev module's
staging place) -> zip -> magisk --install-module. Run it again after installing apps or after a Play update breaks an icon.
ROM flow: the targets of every overlay (resource names + configs of each app's launcher icon, and the calendar dynamic-icon
arrays) come from work/icons-inkognito-min/overlay-targets.json, derived once from the previous ROM module; the module holds
exactly the mapping's packages that can be overlaid (not the pack-only Chrome, Files, Drive), one RRO each, plus nothing else.
After the reboot: clear the launcher icon cache (force-stop launcher, delete databases/app_icons.db*).
"""
import glob, importlib.util, json, os, re, shutil, subprocess, sys, tempfile, zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import iconset

BIGME = iconset.BIGME
MOD = BIGME + "/work/icons-bigme/module/b1051c-icons"      # dev module staging dir only (not an icon input)
KEYS = BIGME + "/work/sysui/keys"
BUILD = BIGME + "/tools/scripts/build_icon_overlays.py"
ROMMODS = BIGME + "/work/rom/modules"
TARGETS = iconset.SET + "/overlay-targets.json"


def sh(*a, **kw):
    return subprocess.run(a, check=True, capture_output=True, text=True, **kw).stdout


def adb(cmd):
    return sh("adb", "shell", cmd).replace("\r", "")


def overlays_mod():
    spec = importlib.util.spec_from_file_location("build_icon_overlays", BUILD)
    m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
    return m


def derive_targets(old_zip):
    """Resource names + configs the previous ROM module's overlays cover (read from the overlay APKs' resource tables)."""
    bo = overlays_mod()
    tmp = tempfile.mkdtemp(prefix="derive-")
    zipfile.ZipFile(old_zip).extractall(tmp)
    out = {}
    for f in sorted(glob.glob(tmp + "/system/product/overlay/B1051cIcon_*.apk")):
        man = sh(bo.AAPT2, "dump", "xmltree", "--file", "AndroidManifest.xml", f)
        pkg = re.search(r'targetPackage[^=]*="([^"]+)"', man).group(1)
        res = bo.resources(f)
        targets, dyn = [], {}
        for rid, (typ, name, cfgs) in sorted(res.items()):
            if typ in ("drawable", "mipmap") and not name.startswith("b1051c_icon"):
                targets.append([typ, name, sorted({re.sub(r"-?v26$", "", c) for c in cfgs})])
            elif typ == "array":
                dump = sh(bo.AAPT2, "dump", "resources", f)
                m = re.search(r"resource %s array/\S+\n\s*\(\) \(array\) size=(\d+)" % rid, dump)
                dyn[name] = int(m.group(1))
        out[pkg] = {"targets": targets, "dyn": dyn}
    shutil.rmtree(tmp)
    json.dump(out, open(TARGETS, "w"), indent=1, sort_keys=True)
    print(f"wrote {TARGETS}: {len(out)} packages")


def next_rom_version():
    """Next free module version across ROM zips, the dev module and its staged zips: (major, minor, patch, versionCode)."""
    vers = [tuple(map(int, m.groups())) for f in glob.glob(ROMMODS + "/b1051c-icons-v*.zip") + glob.glob(os.path.dirname(MOD) + "/b1051c-icons-v*.zip")
            for m in [re.search(r"icons-v(\d+)\.(\d+)\.(\d+)", f)] if m]
    prop = open(os.path.join(MOD, "module.prop")).read()
    vers.append(tuple(map(int, re.search(r"^version=(\d+)\.(\d+)\.(\d+)", prop, re.M).groups())))
    code = int(re.search(r"^versionCode=(\d+)", prop, re.M).group(1))
    for f in glob.glob(ROMMODS + "/b1051c-icons-v*-rom1.zip"):
        c = re.search(r"^versionCode=(\d+)", zipfile.ZipFile(f).read("module.prop").decode(), re.M)
        if c: code = max(code, int(c.group(1)))
    ma, mi, pa = max(vers)
    return ma, mi, pa + 1, code + 1


def rom_offline():
    if not os.path.isfile(TARGETS): sys.exit("no %s: run with --derive-targets <previous ROM icon module zip> first" % TARGETS)
    spec = json.load(open(TARGETS))
    bo = overlays_mod()
    by_pkg = {m["package"]: m for m in iconset.mapping()}
    days = iconset.calendar_days()
    ma, mi, pa, code = next_rom_version()
    ver = f"{ma}.{mi}.{pa}-rom1"
    zipf = os.path.join(ROMMODS, f"b1051c-icons-v{ver}.zip")
    if os.path.exists(zipf): sys.exit("never overwrite a versioned file: " + zipf)
    tmp = tempfile.mkdtemp(prefix="icons-rom-")
    stage, built = os.path.join(tmp, "module"), os.path.join(tmp, "built")
    os.makedirs(built)
    prev = sorted(glob.glob(ROMMODS + "/b1051c-icons-v*-rom1.zip"))[-1]
    with zipfile.ZipFile(prev) as z:     # Magisk installer scripts only
        for n in z.namelist():
            if n.startswith("META-INF/") and not n.endswith("/"):
                os.makedirs(os.path.dirname(os.path.join(stage, n)), exist_ok=True)
                open(os.path.join(stage, n), "wb").write(z.read(n))
    ov = os.path.join(stage, "system/product/overlay"); os.makedirs(ov)
    key, cert = KEYS + "/testkey.pk8", KEYS + "/testkey.x509.pem"
    pkgs = []
    for pkg, m in sorted(by_pkg.items()):
        if pkg in iconset.PACK_ONLY: continue
        src = iconset.icon_for(pkg, by_pkg)
        if pkg not in spec: sys.exit(f"{pkg}: in the mapping but not in {TARGETS} (needs a device run of update-icons.py)")
        t = spec[pkg]
        r = bo.emit(pkg, src, [(a, b, c) for a, b, c in t["targets"]], t["dyn"], built, key, cert, False,
                    days if pkg == bo.CAL else None)
        shutil.copy(r, ov); pkgs.append(pkg)
    open(os.path.join(stage, "module.prop"), "w").write(
        "id=b1051c-icons\nname=InKognito app icons\nversion=%s\nversionCode=%d\nauthor=matanmi12\n"
        "description=Static RROs that give installed apps the InKognito launcher icons (own artwork, work/icons-inkognito-min). "
        "Disable: touch /data/adb/modules/b1051c-icons/disable\n" % (ver, code))
    sh("zip", "-q", "-r", "-X", zipf, "module.prop", "META-INF", "system", cwd=stage)
    print(f"built {zipf} ({len(pkgs)} overlays, version {ver}, versionCode {code})")
    shutil.rmtree(tmp)


def pick(pkg, by_pkg):
    return iconset.icon_for(pkg, by_pkg)


def main():
    if "--derive-targets" in sys.argv: return derive_targets(sys.argv[sys.argv.index("--derive-targets") + 1])
    if "--rom-offline" in sys.argv: return rom_offline()
    dry = "--dry-run" in sys.argv
    by_pkg = {m["package"]: m for m in iconset.mapping()}
    out = adb("cmd package query-activities --brief -a android.intent.action.MAIN -c android.intent.category.LAUNCHER")
    pkgs = sorted({l.strip().split("/")[0] for l in out.splitlines() if "/" in l})
    choices = {p: pick(p, by_pkg) for p in pkgs}
    for p in pkgs: print(f"{p:45s} {os.path.relpath(choices[p], iconset.SET) if choices[p] else '— (squircle only)'}")
    choices = {p: c for p, c in choices.items() if c}
    if dry: return
    tmp = tempfile.mkdtemp(prefix="icons-")
    apks, built = os.path.join(tmp, "apks"), os.path.join(tmp, "built")
    os.makedirs(apks)
    for p in choices:
        for path in [l[len("package:"):] for l in adb("pm path " + p).split() if l.startswith("package:")]:
            name = p + ".apk" if path.endswith("/base.apk") or "/split_" not in path else p + "__" + os.path.basename(path)
            sh("adb", "pull", path, os.path.join(apks, name))
    json.dump(choices, open(os.path.join(tmp, "choices.json"), "w"), indent=1)
    print(sh(sys.executable, "-I", BUILD, "--choices", os.path.join(tmp, "choices.json"), "--apks", apks, "--out", built,
             "--key", KEYS + "/testkey.pk8", "--cert", KEYS + "/testkey.x509.pem",
             "--days", iconset.SET + "/xml/calendar_day"))
    ov = os.path.join(MOD, "system/product/overlay")
    for f in os.listdir(ov):
        if f.startswith("B1051cIcon_") and f.endswith(".apk"): os.remove(os.path.join(ov, f))
    for f in os.listdir(built):
        if f.endswith(".apk"): shutil.copy(os.path.join(built, f), ov)
    prop = open(os.path.join(MOD, "module.prop")).read()
    major, minor, patch = map(int, re.search(r"^version=(\d+)\.(\d+)\.(\d+)", prop, re.M).groups())
    code = int(re.search(r"^versionCode=(\d+)", prop, re.M).group(1)) + 1
    ver = f"{major}.{minor}.{patch + 1}"
    prop = re.sub(r"^version=.*", "version=" + ver, prop, flags=re.M)
    prop = re.sub(r"^versionCode=.*", f"versionCode={code}", prop, flags=re.M)
    open(os.path.join(MOD, "module.prop"), "w").write(prop)
    zipf = os.path.join(os.path.dirname(MOD), f"b1051c-icons-v{ver}.zip")
    sh("zip", "-q", "-r", "-X", zipf, ".", "-x", "*.DS_Store", cwd=MOD)
    sh("adb", "push", zipf, "/data/local/tmp/")
    # as root: with adb unrooted the shell user cannot even see /data/adb (2026-10-22: 0.1.7 was reported staged and never was)
    print(adb("su -c '/data/adb/magisk/magisk --install-module /data/local/tmp/" + os.path.basename(zipf) + " 2>&1 | tail -1'"))
    if f"version={ver}" not in adb("su -c 'cat /data/adb/modules_update/b1051c-icons/module.prop'"):
        sys.exit(f"b1051c-icons v{ver} was NOT staged (see the line above); zip: {zipf}")
    print(f"staged b1051c-icons v{ver} ({len(os.listdir(ov))} overlays): reboot to apply, then clear the launcher icon cache")
    shutil.rmtree(tmp)


if __name__ == "__main__":
    main()
