package org.b1051c.einkctl;

import android.content.Context;
import android.service.quicksettings.TileService;

/**
 * GPU rendering (global): the shim converts colors on the GPU instead of the CPU (experimental). Default ON (the pref, when never stored); OFF = CPU.
 * ON writes the variant props first and vendor.debug.hwc.shim.gpu 2 last (Eink.applyGpu); OFF writes gpu 0 first.
 * The shim props are runtime props (lost at reboot), so Eink.applyAll re-applies the state from the pref on every
 * keeper start, and the ON write waits for sys.boot_completed. Needs shim dither mode smooth 2 (set by the module
 * at boot, not by this app). A shim without GPU support never reads these props.
 */
public class TileGpu extends TileService {
    static final String PREF = "gpu_live", PROP = "vendor.debug.hwc.shim.gpu";
    static final boolean DEFAULT = true;   // the one default for every read of PREF; a stored value (true or false) always wins
    /** persist.b1051c.gpu_boost, read by einkd: GPU clock OPP index while GPU rendering is on; -1 = no boost. */
    static final String BOOST_PROP = "persist.b1051c.gpu_boost";
    /** Crash guard, set to 1 by einkd after a composer restart while GPU mode was on; cleared by a user toggle. */
    static final String BLOCK_PROP = "persist.b1051c.gpu_block";
    static final int BOOST_ON = 20, BOOST_OFF = -1;
    /** Capability flag the module publishes in post-fs-data (modules from 0.1.66 on): 1 = the shim supports GPU rendering. Runtime prop,
     *  not readable by the app itself on this device (unrooted getprop returns empty), so it is read as root like BLOCK_PROP. */
    static final String CAP_PROP = "vendor.debug.b1051c.gpu_cap";
    static final String NO_CAP_SUB = "Needs module 0.1.66 or newer";
    static final String NO_CAP_NOTE = "GPU rendering needs module 0.1.66 or newer.";

    /** Last known capability: null = not read yet (taps are ignored, nothing is shown as on), TRUE / FALSE after a root read. */
    private static volatile Boolean cap;

    /** Last known crash-guard state (einkd set the block): the tile shows off and a tap re-arms instead of switching off. */
    private static volatile boolean blocked;
    static final String BLOCKED_SUB = "Turned off after a display crash. Tap to try again.";

    @Override public void onStartListening() { update(); }
    @Override public void onTileAdded() { update(); }

    @Override
    public void onClick() {
        if (!Boolean.TRUE.equals(cap)) { update(); return; }   // no module support (or not known yet): nothing is written, the stored choice stays
        set(this, blocked || !on(this));    // blocked (pref on, but off in fact): the tap tries again, it does not switch off
        blocked = false;
        update();
    }

    static boolean on(Context c) { return Eink.prefs(c).getBoolean(PREF, DEFAULT); }

    static void set(Context c, boolean v) {
        Eink.prefs(c).edit().putBoolean(PREF, v).apply();
        Eink.applyGpu(c, true);
    }

    /** True once a root read has shown the module's capability flag; false while unknown or when the module has no GPU support. */
    static boolean capable() { return Boolean.TRUE.equals(cap); }

    /**
     * Reads the capability flag and the crash-guard flag as root, in one call (persist and vendor props are not readable by
     * the app), and reports (capable, blocked) on the main thread. blocked is only meaningful when capable.
     */
    static void readState(java.util.function.BiConsumer<Boolean, Boolean> done) {
        android.os.Handler h = new android.os.Handler(android.os.Looper.getMainLooper());
        Root.async("echo \"$(getprop " + CAP_PROP + ") $(getprop " + BLOCK_PROP + ")\"", out -> {
            if (out.startsWith("ERR")) return;      // root unavailable / timeout: keep the last known state, show nothing new
            String[] t = out.trim().split("\\s+", -1);
            boolean c = t.length > 0 && "1".equals(t[0]);
            boolean b = c && t.length > 1 && "1".equals(t[1]);
            cap = c;
            h.post(() -> done.accept(c, b));
        });
    }

    private void update() {
        // Before the first read returns the tile keeps what it showed last (it is only ever written after a read), so a
        // wrong "on" is never drawn from the pref alone; the read itself writes nothing.
        readState((c, b) -> {
            if (!c) { blocked = false; Tiles.show(this, "GPU", NO_CAP_SUB, false, true); return; }
            if (!on(this)) { blocked = false; Tiles.show(this, "GPU", "off", false); return; }
            blocked = b;
            Tiles.show(this, "GPU", b ? BLOCKED_SUB : "on", !b);
        });
    }
}
