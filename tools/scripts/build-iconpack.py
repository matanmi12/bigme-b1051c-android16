#!/usr/bin/env python3
"""InKognito icon pack for Lawnchair (ADW/Nova appfilter format), built from work/icons-inkognito-min (own artwork).

  python3 -I tools/scripts/build-iconpack.py           # render frames on the device, build, install
  python3 -I tools/scripts/build-iconpack.py --no-install
  python3 -I tools/scripts/build-iconpack.py --rom     # the pack that ships in the ROM -> work/rom/iconpack/InKognitoIconPack-rom-<date>.apk
  python3 -I tools/scripts/build-iconpack.py --rom --no-device   # same, no adb: exactly the set's mapping.json components

Since 2026-11-28 no input comes from work/icons-bigme (iconset.guard fails the build if one does). Without a drawing in the
set, an app still gets the device-rendered frame (E-Ink Control IconFrames, our superellipse); --no-device has no frames, so
apps outside the mapping (e.g. Lawnchair itself) are left out until a device run.

--rom (2026-11-12): the pack of alpha 2..7 was the developer's own pack, so its appfilter named every app installed
on the developer's tablet. The ROM pack covers only (a) system apps and the apps the ROM itself installs, as found
on the connected tablet, and (b) the fixed list ROM_KNOWN below: widely used apps the icon set has a drawing for, with the
launcher component each of them really has. An app a user installed is never read into it.

Per launchable app (component):
  - the icon set's drawing (work/icons-inkognito-min/mapping.json) as a VectorDrawable, unless the package is a launcher (owner: launchers keep their own icon, ring only);
  - otherwise the app's own icon in our superellipse frame + ring, rendered on the device by E-Ink Control
    (am broadcast ... RENDER_FRAMES -> files/frames).
Lawnchair does not implement iconback/iconmask/iconupon (docs, 2026-10), so apps installed later need a re-run;
no reboot. Select the pack once in Lawnchair settings.
"""
import json, os, re, shutil, subprocess, sys, tempfile, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import iconset
BIGME = iconset.BIGME
OUTDIR = BIGME + "/work/rom/iconpack"
SDK = "/opt/homebrew/share/android-commandlinetools"
BT = SDK + "/build-tools/36.0.0"
AJ = SDK + "/platforms/android-35/android.jar"
KS = BIGME + "/work/app/debug.keystore"
PKG = "org.b1051c.iconpack"
LAUNCHERS = {"app.lawnchair", "com.android.launcher3"}
# apps the ROM installs by itself (provision-stage2.sh APPS) besides the system image
ROM_APPS = {"app.lawnchair", "org.koreader.launcher", "com.topjohnwu.magisk", "org.b1051c.einkctl", "org.b1051c.sleep"}
# package, launcher activity: generic, widely used apps with a drawing in the icon set (mapping.json); components as installed from
# Google Play / the GSI in 2026-10. Phone and Messaging are hidden by default since beta 1 but can be turned back on.
ROM_KNOWN = [
    ("com.amazon.kindle", "com.amazon.kindle.UpgradePage"),
    ("com.android.chrome", "com.google.android.apps.chrome.Main"),
    ("com.android.dialer", "com.android.dialer.main.impl.MainActivity"),
    ("com.android.messaging", "com.android.messaging.ui.conversationlist.ConversationListActivity"),
    ("com.google.android.apps.bard", "com.google.android.apps.bard.shellapp.BardEntryPointActivity"),
    ("com.google.android.apps.chromecast.app", "com.google.android.apps.chromecast.app.DiscoveryActivity"),
    ("com.google.android.apps.docs", "com.google.android.apps.docs.app.NewMainProxyActivity"),
    ("com.google.android.apps.docs.editors.docs", "com.google.android.apps.docs.app.NewMainProxyActivity"),
    ("com.google.android.apps.photos", "com.google.android.apps.photos.home.HomeActivity"),
    ("com.google.android.calendar", "com.android.calendar.AllInOneActivity"),
    ("com.google.android.gm", "com.google.android.gm.ConversationListActivityGmail"),
    ("com.google.android.googlequicksearchbox", "com.google.android.googlequicksearchbox.SearchActivity"),
    ("com.google.android.keep", "com.google.android.keep.activities.BrowseActivity"),
]


def run(*a, **kw):
    return subprocess.run(a, check=True, capture_output=True, text=True, **kw).stdout


def adb(cmd):
    return run("adb", "shell", cmd)


def set_source(pkg, by_pkg):
    """Vector from the icon set for a package, or None (launchers keep their own icon; PNG-only entries are module-only)."""
    if pkg in LAUNCHERS or pkg in iconset.NO_PACK: return None
    m = by_pkg.get(pkg)
    return m["xml"] if m else None


def device_index(tmp, rom, by_pkg):
    adb("rm -f /data/user/0/org.b1051c.einkctl/files/frames/index.json; am broadcast -n org.b1051c.einkctl/.ActionReceiver "
        "-a org.b1051c.einkctl.RENDER_FRAMES >/dev/null")
    for _ in range(60):
        if "index.json" in adb("ls /data/user/0/org.b1051c.einkctl/files/frames 2>/dev/null"): break
        time.sleep(1)
    with open(os.path.join(tmp, "frames.tar"), "wb") as f:
        f.write(subprocess.run(["adb", "exec-out", "tar -C /data/user/0/org.b1051c.einkctl/files -cf - frames"],
                               check=True, capture_output=True).stdout)
    run("tar", "-xf", os.path.join(tmp, "frames.tar"), "-C", tmp)
    index = json.load(open(os.path.join(tmp, "frames", "index.json")))
    if rom:
        sys_pk = {l.split(":", 1)[1].strip() for l in adb("pm list packages -s").splitlines() if ":" in l}
        keep = [e for e in index if e["package"] in sys_pk | ROM_APPS]
        for e in index:
            if e not in keep: print(f"{e['package']:45s} left out (--rom: not a system or ROM app)")
        index = keep
        have = {(e["package"], e["activity"]) for e in index}
        for pk, act in ROM_KNOWN:
            if (pk, act) in have: continue
            if not set_source(pk, by_pkg):
                print(f"{pk:45s} left out (--rom: no drawing in the icon set)"); continue
            index.append({"package": pk, "activity": act, "file": None})
    return index


def main():
    rom = "--rom" in sys.argv
    nodev = "--no-device" in sys.argv
    install = "--no-install" not in sys.argv and not nodev
    if nodev and not rom: sys.exit("--no-device only makes sense with --rom")
    entries = iconset.mapping()
    by_pkg = {m["package"]: m for m in entries}
    days = iconset.calendar_days()

    # 1. fresh frames from the device (or, with --no-device, the set's own component list)
    tmp = tempfile.mkdtemp(prefix="iconpack-")
    if nodev:
        index = [{"package": m["package"], "activity": m["component"], "file": None}
                 for m in entries if m["package"] not in iconset.NO_PACK]
    else:
        index = device_index(tmp, rom, by_pkg)

    # 2. resources + appfilter
    res = os.path.join(tmp, "res")
    for d in ("drawable", "drawable-nodpi", "xml", "values"): os.makedirs(os.path.join(res, d))
    items, drawables, vec_for = [], [], {}
    for n, e in enumerate(sorted(index, key=lambda e: (e["package"], e["activity"]))):
        comp = "ComponentInfo{%s/%s}" % (e["package"], e["activity"])
        src = set_source(e["package"], by_pkg)
        if src:
            name = vec_for.get(src)
            if not name:
                name = vec_for[src] = "bigme_%d" % len(vec_for)
                x = open(src, encoding="utf-8").read()
                for k, v in (("0", "linear"), ("1", "radial"), ("2", "sweep")): x = x.replace('android:type="%s"' % k, 'android:type="%s"' % v)
                open(os.path.join(res, "drawable", name + ".xml"), "w", encoding="utf-8").write(x)
                drawables.append(name)
            how = "set " + os.path.relpath(src, iconset.SET)
        else:
            name = "frame_%d" % n
            shutil.copy(os.path.join(tmp, "frames", e["file"]), os.path.join(res, "drawable-nodpi", name + ".png"))
            drawables.append(name)
            how = "frame"
        items.append('    <item component="%s" drawable="%s" />' % (comp, name))
        if e["package"] == "com.google.android.calendar":
            # Lawnchair's dynamic calendar: <prefix>1..31 (no zero padding); the set has a dated variant per day
            # (xml/calendar_day/cal_<d>.xml). Without a vector, the same frame every day.
            use_dated = bool(src)
            for day in range(1, 32):
                if use_dated:
                    shutil.copy(days[day], os.path.join(res, "drawable", "cal_%d.xml" % day))
                else:
                    shutil.copy(os.path.join(res, "drawable" if src else "drawable-nodpi", name + (".xml" if src else ".png")),
                                os.path.join(res, "drawable" if src else "drawable-nodpi", "cal_%d%s" % (day, ".xml" if src else ".png")))
            items.append('    <calendar component="%s" prefix="cal_" />' % comp)
        print(f"{e['package']:45s} {how}")
    open(os.path.join(res, "xml", "appfilter.xml"), "w").write("<resources>\n" + "\n".join(items) + "\n</resources>\n")
    open(os.path.join(res, "xml", "drawable.xml"), "w").write(
        "<resources>\n" + "".join('    <item drawable="%s" />\n' % d for d in drawables) + "</resources>\n")
    open(os.path.join(res, "values", "strings.xml"), "w").write(
        '<resources><string name="app_name">InKognito icons</string></resources>\n')
    man = os.path.join(tmp, "AndroidManifest.xml")
    open(man, "w").write(f'''<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="{PKG}">
    <application android:label="@string/app_name" android:hasCode="false" android:allowBackup="false">
        <!-- discovery only (Lawnchair / ADW / Nova icon-pack intents); never launched -->
        <activity android:name="android.app.Activity" android:exported="true" android:label="@string/app_name">
            <intent-filter>
                <action android:name="org.adw.ActivityStarter.THEMES" />
                <action android:name="com.novalauncher.THEME" />
                <category android:name="android.intent.category.DEFAULT" />
            </intent-filter>
        </activity>
    </application>
</manifest>
''')

    # 3. build, sign, install
    code = int(time.time()) // 60
    run(BT + "/aapt2", "compile", "--dir", res, "-o", os.path.join(tmp, "res.zip"))
    run(BT + "/aapt2", "link", "-o", os.path.join(tmp, "u.apk"), "-I", AJ, "--manifest", man, os.path.join(tmp, "res.zip"),
        "--min-sdk-version", "31", "--target-sdk-version", "35", "--version-code", str(code), "--version-name", "1." + str(code))
    run(BT + "/zipalign", "-f", "-p", "4", os.path.join(tmp, "u.apk"), os.path.join(tmp, "a.apk"))
    os.makedirs(OUTDIR, exist_ok=True)
    out = os.path.join(OUTDIR, "InKognitoIconPack-rom-%s.apk" % time.strftime("%Y%m%d") if rom else "InKognitoIconPack-dev.apk")
    if rom and os.path.exists(out): sys.exit("never overwrite a versioned file: " + out)
    run(BT + "/apksigner", "sign", "--ks", KS, "--ks-pass", "pass:android", "--ks-key-alias", "einkctl", "--out", out,
        os.path.join(tmp, "a.apk"))
    print(f"built {out} ({len(items)} entries, {len(vec_for)} drawings from the icon set)")
    if install:
        print(run("adb", "install", "-r", "--no-incremental", out).strip().splitlines()[-1])
    shutil.rmtree(tmp)


if __name__ == "__main__":
    main()
