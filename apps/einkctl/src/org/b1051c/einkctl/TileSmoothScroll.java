package org.b1051c.einkctl;

import android.content.Context;
import android.service.quicksettings.TileService;

/**
 * Smooth scroll (global): vendor.debug.hwc.shim.scroll_wait_ms, read live by the shim (eink-compat 0.1.62+). The vendor
 * display HAL waits 120 ms after every frame while scrolling (about 6 updates per second); 0 removes that wait (about 25
 * per second) at the cost of roughly double display-compositor CPU while the screen is moving. -1 = stock behavior.
 * Default ON (= the module's post-fs-data.sh value). Eink.applyAll re-applies it at every boot / app start; on an
 * older module without the knob the property is simply never read, so setting it is harmless.
 */
public class TileSmoothScroll extends TileService {
    static final String PREF = "smooth_scroll", PROP = "vendor.debug.hwc.shim.scroll_wait_ms";
    static final boolean DEFAULT = true;

    @Override public void onStartListening() { update(); }
    @Override public void onTileAdded() { update(); }

    @Override
    public void onClick() {
        set(this, !on(this));
        update();
    }

    static boolean on(Context c) { return Eink.prefs(c).getBoolean(PREF, DEFAULT); }

    static void set(Context c, boolean v) {
        Eink.prefs(c).edit().putBoolean(PREF, v).apply();
        Eink.applySmoothScroll(c);
    }

    private void update() {
        boolean v = on(this);
        Tiles.show(this, "Smooth", v ? "on" : "off", v);
    }
}
