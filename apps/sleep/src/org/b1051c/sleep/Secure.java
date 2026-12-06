package org.b1051c.sleep;

import android.content.Context;
import android.provider.Settings;

/** Settings.Secure keys shared with the SystemUI plugin (lock screen look) and E-Ink Control (shutdown picture).
 *  WRITE_SECURE_SETTINGS is granted with `pm grant`; without it the write goes through root. */
final class Secure {
    static final String LOCK_STYLE = "b1051c_lock_style";        // 1 InKognito (default), 0 Android's lock screen
    static final String LOCK_SCRIM = "b1051c_lock_scrim";        // 1 none: written once by the 0.3.0 migration, no longer in the UI
    static final String LOCK_BATTERY = "b1051c_lock_battery";    // 1 (default) battery level after the date (plugin 0.4.9+)
    static final String LOCK_NOTIFS = "lock_screen_show_notifications";   // Android's own: 1 (default) show, 0 hide on the live lock screen
    static final String SHUTDOWN = "b1051c_shutdown_screen";     // anim_bw | logo_cream | black | off (E-Ink Control draws it)

    static final String SCREEN_OFF = "screen_off_timeout";       // Settings.System, ms: Android's own screen timeout

    static final String DOUBLE_LINE_CLOCK = "lockscreen_use_double_line_clock";   // Android's own: 0 = always the small clock

    private Secure() {}

    /** InKognito style needs Android's small lock clock (it is the one the plugin restyles at the sleep text's anchor), so
     *  the double-line-clock setting is forced to 0 and the previous value is remembered; Android's lock screen gets it back. */
    static void applyClockForStyle(Context c, Prefs p, int style) {
        boolean saved = p.p.contains(Prefs.S_DL_PREV);
        if (style == 1) {
            if (!saved) {
                String cur = getString(c, DOUBLE_LINE_CLOCK);
                p.p.edit().putString(Prefs.S_DL_PREV, cur == null ? "-" : cur).apply();
            }
            if (getInt(c, DOUBLE_LINE_CLOCK, 1) != 0) putInt(c, DOUBLE_LINE_CLOCK, 0);
        } else if (saved) {
            String prev = p.p.getString(Prefs.S_DL_PREV, "-");
            if ("-".equals(prev)) Root.async("settings delete secure " + DOUBLE_LINE_CLOCK);
            else putString(c, DOUBLE_LINE_CLOCK, prev);
            p.p.edit().remove(Prefs.S_DL_PREV).apply();
        }
    }

    static int getInt(Context c, String key, int def) {
        try { return Settings.Secure.getInt(c.getContentResolver(), key, def); } catch (SecurityException e) { return def; }
    }

    static String getString(Context c, String key) {
        try { return Settings.Secure.getString(c.getContentResolver(), key); } catch (SecurityException e) { return null; }
    }

    static void putInt(Context c, String key, int v) {
        try { Settings.Secure.putInt(c.getContentResolver(), key, v); }
        catch (SecurityException e) { Root.async("settings put secure " + key + " " + v); }
    }

    static void putString(Context c, String key, String v) {
        try { Settings.Secure.putString(c.getContentResolver(), key, v); }
        catch (SecurityException e) { Root.async("settings put secure " + key + " '" + v.replace("'", "") + "'"); }
    }

    /** Settings.System (screen_off_timeout): reading needs no permission; writing needs WRITE_SETTINGS, else root. */
    static int getSystemInt(Context c, String key, int def) {
        try { return Settings.System.getInt(c.getContentResolver(), key, def); } catch (SecurityException e) { return def; }
    }

    /** Blocking when it goes through root: call off the UI thread. */
    static void putSystemInt(Context c, String key, int v) {
        try { if (Settings.System.putInt(c.getContentResolver(), key, v)) return; } catch (SecurityException e) { /* fall through */ }
        Root.run("settings put system " + key + " " + v);
    }
}
