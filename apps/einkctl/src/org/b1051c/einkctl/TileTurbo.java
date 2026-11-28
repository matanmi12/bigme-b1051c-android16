package org.b1051c.einkctl;

import android.service.quicksettings.TileService;

/**
 * Turbo (global on/off): the HWC shim's colour pass runs on 8 worker threads instead of its default 4. Faster
 * scrolling, more battery while the screen is moving. The shim reads vendor.debug.hwc.shim.color_threads on every
 * frame, so a change is immediate. The property is lost at reboot: the keeper re-applies it (Eink.applyTurbo).
 */
public class TileTurbo extends TileService {
    static final String PREF = "turbo", PROP = "vendor.debug.hwc.shim.color_threads";

    @Override public void onStartListening() { update(); }

    @Override
    public void onClick() {
        Eink.prefs(this).edit().putBoolean(PREF, !Eink.prefs(this).getBoolean(PREF, false)).apply();
        Eink.applyTurbo(this);
        update();
    }

    private void update() {
        boolean on = Eink.prefs(this).getBoolean(PREF, false);
        Tiles.show(this, "Turbo", on ? "faster scrolling" : "off", on);
    }
}
