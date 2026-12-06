"""The shipped icon set: work/icons-inkognito-min (own artwork, MIT). Shared by build-iconpack.py and update-icons.py.

Package -> icon comes from the set's mapping.json (VectorDrawables in xml/, dated calendar days in xml/calendar_day/,
the webview shell as PNG only). Nothing is ever read from work/icons-bigme (Bigme's proprietary art): guard() fails the build.
"""
import json, os, sys

BIGME = "~/Desktop/Bigme"
SET = BIGME + "/work/icons-inkognito-min"
FORBIDDEN = BIGME + "/work/icons-bigme"
PACK_ONLY = {"com.android.chrome", "com.android.documentsui", "com.google.android.apps.docs"}   # cannot be overlaid (overlayable / config split)
NO_PACK = {"org.chromium.webview_shell"}                                                          # module only (PNG, no vector)


def guard(path):
    for p in (os.path.abspath(path), os.path.realpath(path)):
        if p == FORBIDDEN or p.startswith(FORBIDDEN + "/"):
            sys.exit("refusing input under work/icons-bigme: " + path)
    return path


def mapping():
    """[{package, component, icon, label, section, xml|None, png}], absolute paths, guarded and checked to exist."""
    out = []
    for m in json.load(open(guard(SET + "/mapping.json")))["icons"]:
        m = dict(m)
        for k in ("xml", "png"):
            if m.get(k):
                m[k] = guard(os.path.join(SET, m[k]))
                if not os.path.isfile(m[k]): sys.exit("icon set is missing " + m[k])
        out.append(m)
    return out


def icon_for(pkg, by_pkg):
    """The vector (or PNG when the set has no vector) for a package, or None."""
    m = by_pkg.get(pkg)
    return (m["xml"] or m["png"]) if m else None


def calendar_days():
    d = guard(SET + "/xml/calendar_day")
    days = {n: os.path.join(d, "cal_%d.xml" % n) for n in range(1, 32)}
    for f in days.values():
        if not os.path.isfile(f): sys.exit("icon set is missing " + f)
    return days
