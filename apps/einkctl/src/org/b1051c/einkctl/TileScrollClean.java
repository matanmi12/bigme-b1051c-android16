package org.b1051c.einkctl;

import android.content.Context;
import android.service.quicksettings.TileService;

/**
 * Scroll refresh (global): what the HWC shim does when a finger scroll ends in a quality mode (HD 256, Regal).
 * vendor.debug.hwc.shim.scroll_clean, read live by the shim: 2 = redraw the frame in the app's own mode, no flash
 * (the eink-compat module's boot default); 1 = full refresh (GC16, one flash); 0 = vendor only, no extra clean-up.
 * A tap cycles 2 -> 1 -> 0 -> 2. The pref is only written by a tap (or the main screen), so until then the module's
 * boot value stays untouched; afterwards Eink.applyAll re-applies it at every boot / app start.
 */
public class TileScrollClean extends TileService {
    static final String PREF = "scroll_clean", PROP = "vendor.debug.hwc.shim.scroll_clean";
    static final int DEFAULT = 2;                                   // = the module's post-fs-data.sh value
    static final int[] VALUES = {2, 1, 0};                          // cycle order
    static final String[] NAMES = {"Redraw", "Full refresh", "Off"};

    @Override public void onStartListening() { update(); }

    @Override
    public void onClick() {
        int i = Eink.stepIndex(VALUES, value(this));
        set(this, VALUES[(Math.max(0, i) + 1) % VALUES.length]);
        update();
    }

    static int value(Context c) { return Eink.prefs(c).getInt(PREF, DEFAULT); }

    static void set(Context c, int v) {
        Eink.prefs(c).edit().putInt(PREF, v).apply();
        Eink.applyScrollClean(c);
    }

    private void update() {
        int v = value(this);
        Tiles.show(this, "Scroll refresh", NAMES[Math.max(0, Eink.stepIndex(VALUES, v))], v != 0);
    }
}
