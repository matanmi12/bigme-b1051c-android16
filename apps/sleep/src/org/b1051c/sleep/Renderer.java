package org.b1051c.sleep;

import android.app.WallpaperManager;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.os.BatteryManager;
import android.text.format.DateFormat;
import android.util.Log;
import java.io.File;
import java.io.FileOutputStream;
import java.nio.ByteBuffer;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * The sleep picture, rendered ahead of time: the panel's raw frame (2480x1860 RGBX, 4 B/px, R,G,B,A, pitch 9920) is
 * composed here, written to the app's files dir, copied as root to /data/vendor/b1051c/sleep/frame.rgbx (readable by
 * the HWC composer) and announced with the counter prop vendor.debug.hwc.shim.standby. The HWC shim commits that frame
 * as one GC16 when SurfaceFlinger turns the panel off, so the bistable panel keeps it while the tablet sleeps.
 * The portrait page (1860x2480) is drawn into the raw landscape buffer with SurfaceFlinger's ROT_270:
 * raw[Y][X] = page[y = X][x = 1859 - Y] (pref "rot" = 90 gives the opposite mapping, for the device check).
 */
final class Renderer {
    static final String TAG = "sleep";
    static final String DIR = "/data/vendor/b1051c/sleep";
    static final String FRAME = DIR + "/frame.rgbx";
    static final String PROP = "vendor.debug.hwc.shim.standby";
    static final int W = 2480, H = 1860, BYTES = W * H * 4;
    // The InKognito text block: top-left at (332, 53), where the keyguard's small clock sits (LockStyler in the SystemUI
    // plugin mirrors DATE_PX = 64, LINE2_PX = 34, STROKE_PX = 6 and the anchor). Every text is drawn twice: a stroke pass
    // in the page color (STROKE_PX wide, round join and cap), then the fill in the display color.
    static final float BLOCK_X = 332f, BLOCK_Y = 53f, DATE_PX = 64f, LINE2_PX = 34f, STROKE_PX = 6f, GAP_PX = 8f,
            GLOW_STROKE_PX = 18f, GLOW_BLUR_PX = 14f;   // the soft halo behind texts on a picture (einkui LockStyler mirrors these)
    // the time of sleep is written later by the shim: with module 0.1.59+ (clock.bin CK2) as glow + outline + fill like the
    // text before it; with 0.1.48..0.1.58 as plain glyphs, so a small page-color plate behind the time box only, when a
    // picture is behind
    static final float TIME_PLATE_PAD_X = 10f, TIME_PLATE_PAD_Y = 4f, TIME_PLATE_R = 10f;
    // Android's lock screen replica: stock-like sans text (white with a soft dark shadow) over the wallpaper
    static final float ANDROID_DATE_PX = 60f, ANDROID_BATTERY_PX = 40f, ANDROID_DATE_Y = 330f, ANDROID_BATTERY_FROM_BOTTOM = 260f;
    static final String WP_COPY = "lockwp.img";   // files/: root copy of the current lock (else home) wallpaper

    private static final ExecutorService EXEC = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "sleep-render");
        t.setPriority(Thread.MIN_PRIORITY);
        return t;
    });

    private Renderer() {}

    /** Queue a render (coalesced by the signature check inside). `advance` = a wake: the next picture of a folder. */
    static void request(Context c, String why, boolean advance) {
        Context app = c.getApplicationContext();
        EXEC.execute(() -> {
            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_BACKGROUND);
            try { render(app, why, advance, false, 0, null); }
            catch (Throwable t) { Log.w(TAG, "render failed (" + why + ")", t); }
        });
    }

    static void request(Context c, String why) { request(c, why, false); }

    private static boolean isNight(Context c, String themeOverride) {
        return themeOverride != null ? "dark".equals(themeOverride)
                : (c.getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES;
    }

    /** Theme-correct palette, also for the debug override. */
    private static Ink.Pal palette(Context c, String themeOverride, boolean night) {
        Context tc = c;
        if (themeOverride != null) {
            Configuration conf = new Configuration(c.getResources().getConfiguration());
            conf.uiMode = (conf.uiMode & ~Configuration.UI_MODE_NIGHT_MASK) | (night ? Configuration.UI_MODE_NIGHT_YES : Configuration.UI_MODE_NIGHT_NO);
            tc = c.createConfigurationContext(conf);
        }
        return Ink.pal(tc);
    }

    static int lockStyle(Context c) { return Secure.getInt(c, Secure.LOCK_STYLE, 1) == 0 ? 0 : 1; }

    /** Identity of what Android's lock screen shows: the lock wallpaper's id, else (no separate lock wallpaper: -1) the
     *  home wallpaper's id offset by 1,000,000. */
    private static int lockWallpaperId(Context c) {
        try {
            WallpaperManager wm = c.getSystemService(WallpaperManager.class);
            int id = wm.getWallpaperId(WallpaperManager.FLAG_LOCK);
            return id > 0 ? id : 1_000_000 + Math.max(0, wm.getWallpaperId(WallpaperManager.FLAG_SYSTEM));
        } catch (RuntimeException e) { return -1; }
    }

    /** The current lock wallpaper (else the home wallpaper) copied as root from the system's folder into files/lockwp.img,
     *  once per wallpaper id. Null when the system has none as a file (a default or live wallpaper). Not on the UI thread. */
    static File androidWallpaper(Context c, int id) {
        Prefs p = new Prefs(c);
        File dst = new File(c.getFilesDir(), WP_COPY);
        if (p.p.getInt(Prefs.S_WP_COPY_ID, -1) == id) return dst.isFile() ? dst : null;
        int uid = android.os.Process.myUid();
        String d = dst.getAbsolutePath(), dir = c.getFilesDir().getAbsolutePath();
        String r = Root.run("D=" + d + "; U=/data/system/users/0; S=; for f in wallpaper_lock wallpaper_lock_orig wallpaper wallpaper_orig; do "
                + "[ -s $U/$f ] && S=$U/$f && break; done; [ -n \"$S\" ] || { echo none; exit 0; }; cp -f $S $D.tmp && chown "
                + uid + ":" + uid + " $D.tmp && chmod 0600 $D.tmp && chcon $(stat -c %C " + dir + ") $D.tmp && mv -f $D.tmp $D && echo ok");
        if ("none".equals(r)) { dst.delete(); p.p.edit().putInt(Prefs.S_WP_COPY_ID, id).apply(); return null; }
        if (!"ok".equals(r)) { Log.w(TAG, "wallpaper copy: " + r); return dst.isFile() ? dst : null; }
        p.p.edit().putInt(Prefs.S_WP_COPY_ID, id).apply();
        return dst;
    }

    /** What Android style draws behind the date: the wallpaper copy (page color when there is none). */
    private static Pictures.Choice androidChoice(Context c, int id) {
        File f = androidWallpaper(c, id);
        return f == null ? null : new Pictures.Choice("wallpaper #" + id, f);
    }

    private static String choiceKey(Pictures.Choice ch) {
        return ch == null ? "(none)" : ch.name + (ch.file != null ? "@" + ch.file.lastModified() : "");
    }

    /** Run a render now on the calling thread; returns a one-line result for logs and the debug receiver. */
    static synchronized String render(Context c, String why, boolean advance, boolean png, int rotOverride, String themeOverride) {
        long t0 = android.os.SystemClock.uptimeMillis();
        Prefs.migrate(c);
        Prefs p = new Prefs(c);
        String mode = p.mode();
        int style = lockStyle(c);
        Secure.applyClockForStyle(c, p, style);
        if (style == 0) clearOurLockWallpaper(c, p);   // Android's lock screen again: our wallpaper goes
        boolean night = isNight(c, themeOverride);
        int rot = rotOverride != 0 ? rotOverride : p.rot();
        String date = p.showDate() ? dateText(c) : "";
        String battery = p.showBattery() ? batteryText(c) : "";
        boolean h24 = DateFormat.is24HourFormat(c);
        int clockLevel = style == 1 && p.showTime() ? Clock.shimLevel() : 0;   // 2 = CK2 (outlined), 1 = CK1 (plate), 0 = none
        boolean time = clockLevel > 0;   // the shim writes the time at power-off (Clock)
        int wpId = style == 0 ? lockWallpaperId(c) : 0;   // in InKognito style our own lock wallpaper changes it: not in the signature
        Pictures.Choice choice = style == 1 ? Pictures.choose(c, p, night, advance) : null;   // names only: no decode before the skip check
        String name = style == 0 ? "wallpaper #" + wpId : choice == null ? "(none)" : choice.name;
        String sig = style + "|" + wpId + "|" + mode + "|" + p.source() + "|" + name + "|" + (night ? "dark" : "light") + "|" + p.scale() + "|" + date + "|"
                + battery + "|" + (time ? Clock.zoneKey(h24) + "/c" + clockLevel : "-") + "|" + rot + "|" + BuildInfo.CODE;
        p.p.edit().putString(Prefs.S_CLOCK, style == 0 || !p.showTime() ? "off" : time ? "on" : "needs eink-compat 0.1.48").apply();
        long boot = Prefs.bootEpoch();
        if (!advance && !png && themeOverride == null && rotOverride == 0 && sig.equals(p.p.getString(Prefs.S_SIG, ""))
                && p.p.getLong(Prefs.S_BOOT, -1) == boot && p.p.getInt(Prefs.S_STANDBY, 0) > 0) {
            Log.i(TAG, "unchanged, skipped (" + why + ")");
            return "unchanged";
        }
        if (style == 0) choice = androidChoice(c, wpId);
        Bitmap pic = Pictures.load(c, choice);
        Ink.Pal pal = palette(c, themeOverride, night);
        Scene s = new Scene(pal, pic, style == 0 ? Prefs.SCALE_FILL : p.scale(), date, battery, time, h24, null, Ink.display(c),
                Ink.font(c, 500), style == 0);
        s.clock2 = clockLevel >= 2;

        Bitmap frame = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888);
        Canvas cv = new Canvas(frame);
        if (rot == 90) { cv.translate(W, 0); cv.rotate(90); } else { cv.translate(0, H); cv.rotate(270); }
        s.draw(cv, 1f);
        String result;
        boolean published = false;
        try {
            File tmp = new File(c.getFilesDir(), "frame.rgbx.tmp"), ctmp = new File(c.getFilesDir(), "clock.bin.tmp");
            ByteBuffer buf = ByteBuffer.allocateDirect(BYTES);
            if (frame.getRowBytes() != W * 4) throw new IllegalStateException("row bytes " + frame.getRowBytes());
            frame.copyPixelsToBuffer(buf);
            buf.rewind();
            try (FileOutputStream o = new FileOutputStream(tmp)) { o.getChannel().write(buf); }
            int seq = Math.max(1, p.p.getInt(Prefs.S_STANDBY, 0) + 1);
            if (p.p.getLong(Prefs.S_BOOT, -1) != boot) seq = 1;
            // clock.bin carries the frame's counter: it is in place before the counter announces the frame
            byte[] clock = s.spot == null ? null : clockLevel >= 2 ? Clock.build2(s.spot, seq, h24, rot, pal.display, pal.paper, pic != null)
                    : Clock.build(s.spot, seq, h24, rot, pal.display);
            if (clock != null) try (FileOutputStream o = new FileOutputStream(ctmp)) { o.write(clock); }
            String clockCmd = clock != null
                    ? " && cp -f $C $D/clock.bin.tmp && chown root:root $D/clock.bin.tmp && chmod 0644 $D/clock.bin.tmp && mv -f $D/clock.bin.tmp $D/clock.bin"
                    : " && rm -f $D/clock.bin";
            String cmd = "D=" + DIR + "; S=" + tmp.getAbsolutePath() + "; C=" + ctmp.getAbsolutePath()
                    + "; mkdir -p $D && chown root:root /data/vendor/b1051c $D"
                    + " && chmod 0755 /data/vendor/b1051c $D && cp -f $S $D/frame.rgbx.tmp && chown root:root $D/frame.rgbx.tmp"
                    + " && chmod 0644 $D/frame.rgbx.tmp && [ \"$(stat -c %s $D/frame.rgbx.tmp)\" = " + BYTES + " ]" + clockCmd
                    + " && mv -f $D/frame.rgbx.tmp $D/frame.rgbx && restorecon -R /data/vendor/b1051c >/dev/null 2>&1; setprop " + PROP + " " + seq + " && echo ok";
            String r = Root.run(cmd);
            tmp.delete();
            ctmp.delete();
            boolean ok = "ok".equals(r);
            published = ok;
            p.p.edit().putString(Prefs.S_SIG, ok ? sig : "").putInt(Prefs.S_STANDBY, ok ? seq : 0).putLong(Prefs.S_BOOT, boot)
                    .putLong(Prefs.S_RENDERED_AT, System.currentTimeMillis()).putString(Prefs.S_LAST_FILE, name)
                    .putString(Prefs.S_LAST_ERROR, ok ? "" : ("publish: " + r)).putLong(Prefs.S_LAST_MS, android.os.SystemClock.uptimeMillis() - t0).apply();
            result = (ok ? "frame #" + seq : "publish failed: " + r) + " " + name + " " + (night ? "dark" : "light") + " rot " + rot + " "
                    + (android.os.SystemClock.uptimeMillis() - t0) + " ms";
            Log.i(TAG, "rendered (" + why + "): " + result);
        } catch (Exception e) {
            p.p.edit().putString(Prefs.S_LAST_ERROR, "write: " + e).apply();
            Log.w(TAG, "write failed", e);
            result = "write failed: " + e;
        } finally {
            frame.recycle();
        }
        if (png) {
            try { savePng(c, s, new File(c.getFilesDir(), "preview.png")); } catch (Exception e) { Log.w(TAG, "preview png: " + e); }
        }
        if (pic != null) pic.recycle();
        if (published && style == 1 && themeOverride == null && rotOverride == 0) {
            try { syncLockWallpaper(c, p, choice, night, advance); }
            catch (Throwable t) { Log.w(TAG, "lock wallpaper", t); p.p.edit().putString(Prefs.S_LAST_ERROR, "lock wallpaper: " + t).apply(); }
        }
        return result;
    }

    // ---- InKognito style: the same page (no text) is Android's lock wallpaper -------------------------------------

    private static String lockSig(Pictures.Choice ch, String scale, boolean night) {
        return choiceKey(ch) + "|" + scale + "|" + (night ? "dark" : "light");
    }

    /** After a frame was published in InKognito style. A wake in folder mode (advance) only notes the new page as
     *  pending: the wallpaper changes when the SLEEP broadcast arrives, so after the wake the lock screen still shows
     *  the picture that was on the panel. A pending page stays pending while it is the one being rendered; anything
     *  else (the user changed a setting) is applied at once. */
    private static void syncLockWallpaper(Context c, Prefs p, Pictures.Choice choice, boolean night, boolean advance) {
        String sig = lockSig(choice, p.scale(), night);
        String cur = p.p.getString(Prefs.S_LOCK_WP, ""), pend = p.p.getString(Prefs.S_LOCK_PENDING, "");
        if (sig.equals(cur)) {
            if (!pend.isEmpty()) p.p.edit().putString(Prefs.S_LOCK_PENDING, "").apply();
        } else if (advance || (!pend.isEmpty() && sig.equals(pend))) {
            p.p.edit().putString(Prefs.S_LOCK_PENDING, sig).apply();
        } else {
            setLockWallpaper(c, p, choice, night, sig);
        }
    }

    /** SLEEP broadcast: apply the wallpaper a wake left pending (the folder's current picture). */
    static synchronized void applyPendingLockWallpaper(Context c) {
        Prefs p = new Prefs(c);
        if (p.p.getString(Prefs.S_LOCK_PENDING, "").isEmpty() || lockStyle(c) != 1) return;
        try {
            boolean night = isNight(c, null);
            Pictures.Choice choice = Pictures.choose(c, p, night, false);
            setLockWallpaper(c, p, choice, night, lockSig(choice, p.scale(), night));
        } catch (Throwable t) { Log.w(TAG, "pending lock wallpaper", t); }
    }

    /** The framework's config_wallpaperMaxScale (the zoom the lock screen applies to a static wallpaper); 1.1 if unreadable. */
    static float wallpaperZoom(Context c) {
        try {
            int id = c.getResources().getIdentifier("config_wallpaperMaxScale", "dimen", "android");
            android.util.TypedValue tv = new android.util.TypedValue();
            c.getResources().getValue(id, tv, true);
            float z = tv.getFloat();
            if (z >= 1f && z <= 1.5f) return z;
        } catch (Throwable ignored) { }
        return 1.1f;
    }

    private static void setLockWallpaper(Context c, Prefs p, Pictures.Choice choice, boolean night, String sig) {
        Bitmap pic = Pictures.load(c, choice);
        Bitmap page = Bitmap.createBitmap(Pictures.PAGE_W, Pictures.PAGE_H, Bitmap.Config.ARGB_8888);
        try {
            // SystemUI's ImageWallpaper shows a static wallpaper zoomed by config_wallpaperMaxScale (1.1 here) about the
            // center and an app cannot turn that off, so the page is drawn inset by that factor: it then lands 1:1.
            float inv = 1f / wallpaperZoom(c);
            Canvas cv = new Canvas(page);
            cv.translate(Pictures.PAGE_W * (1f - inv) / 2f, Pictures.PAGE_H * (1f - inv) / 2f);
            new Scene(palette(c, null, night), pic, p.scale(), "", "", false, false, null, null, null, false).draw(cv, inv);
            c.getSystemService(WallpaperManager.class).setBitmap(page, null, false, WallpaperManager.FLAG_LOCK);
            p.p.edit().putString(Prefs.S_LOCK_WP, sig).putString(Prefs.S_LOCK_PENDING, "").apply();
            Log.i(TAG, "lock wallpaper set: " + sig);
        } catch (java.io.IOException e) {
            Log.w(TAG, "setBitmap(lock) failed", e);
            p.p.edit().putString(Prefs.S_LAST_ERROR, "lock wallpaper: " + e).apply();
        } finally {
            page.recycle();
            if (pic != null) pic.recycle();
        }
    }

    /** Switched to Android's lock screen: take our wallpaper off (once, and only if we had set it). */
    private static void clearOurLockWallpaper(Context c, Prefs p) {
        if (p.p.getString(Prefs.S_LOCK_WP, "").isEmpty() && p.p.getString(Prefs.S_LOCK_PENDING, "").isEmpty()) return;
        if (!p.p.getString(Prefs.S_LOCK_WP, "").isEmpty()) {
            try { c.getSystemService(WallpaperManager.class).clear(WallpaperManager.FLAG_LOCK); }
            catch (java.io.IOException | RuntimeException e) { Log.w(TAG, "clear(lock) failed", e); }
        }
        p.p.edit().putString(Prefs.S_LOCK_WP, "").putString(Prefs.S_LOCK_PENDING, "").apply();
    }

    // ---- preview ---------------------------------------------------------------------------------------------------

    private static String prevKey;      // decoded picture cache of the live preview: name + file time + theme
    private static Bitmap prevPic;

    /** A portrait preview of the current settings, scaled from the page (the settings screen's live preview). The
     *  decoded picture is cached (name + file mtime + theme), so a change of a toggle does not decode again. */
    static synchronized Bitmap preview(Context c, float scale) {
        Prefs p = new Prefs(c);
        int style = lockStyle(c);
        boolean night = isNight(c, null);
        Pictures.Choice choice = style == 1 ? Pictures.choose(c, p, night, false) : androidChoice(c, lockWallpaperId(c));
        String key = style + "|" + choiceKey(choice) + "|" + (night ? "dark" : "light");
        if (!key.equals(prevKey)) {
            if (prevPic != null) prevPic.recycle();
            prevPic = Pictures.load(c, choice);
            prevKey = key;
        }
        int clockLevel = style == 1 && p.showTime() ? Clock.shimLevel() : 0;
        boolean time = clockLevel > 0, h24 = DateFormat.is24HourFormat(c);
        String sample = h24 ? DateFormat.format("HH:mm", System.currentTimeMillis()).toString()
                : DateFormat.format("h:mm a", System.currentTimeMillis()).toString().toUpperCase(Locale.ROOT);
        Scene s = new Scene(Ink.pal(c), prevPic, style == 0 ? Prefs.SCALE_FILL : p.scale(), p.showDate() ? dateText(c) : "",
                p.showBattery() ? batteryText(c) : "", time, h24, sample, Ink.display(c), Ink.font(c, 500), style == 0);
        s.clock2 = clockLevel >= 2;
        Bitmap b = Bitmap.createBitmap(Math.round(Pictures.PAGE_W * scale), Math.round(Pictures.PAGE_H * scale), Bitmap.Config.ARGB_8888);
        s.draw(new Canvas(b), scale);
        return b;
    }

    private static void savePng(Context c, Scene s, File out) throws java.io.IOException {
        Bitmap b = Bitmap.createBitmap(Pictures.PAGE_W / 2, Pictures.PAGE_H / 2, Bitmap.Config.ARGB_8888);
        s.draw(new Canvas(b), 0.5f);
        try (FileOutputStream o = new FileOutputStream(out)) { b.compress(Bitmap.CompressFormat.PNG, 90, o); }
        b.recycle();
    }

    static String dateText(Context c) {
        Locale l = c.getResources().getConfiguration().getLocales().get(0);
        return DateFormat.format(DateFormat.getBestDateTimePattern(l, "EEEEdMMMM"), System.currentTimeMillis()).toString();
    }

    /** "87 %" or "87 % · charging"; bucketed to 5 % above 20 % so a 1 % tick does not re-render the frame. */
    static String batteryText(Context c) {
        Intent i = c.registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
        if (i == null) return "";
        int level = i.getIntExtra(BatteryManager.EXTRA_LEVEL, -1), scale = i.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
        if (level < 0 || scale <= 0) return "";
        int pct = level * 100 / scale;
        if (pct > 20) pct = (pct / 5) * 5;
        boolean plugged = i.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0) != 0;
        return pct + " %" + (plugged ? " · charging" : "");
    }

    /** What is drawn, in portrait page coordinates; the canvas transform decides the raw layout. InKognito style: date
     *  and a second line top-left, outlined in the page color; with `time`, line 2 ends in "asleep since" and then the
     *  time: `sample` in a preview, else an empty box noted in `spot` (k = 1) that the shim fills at power-off (on a
     *  small page-color plate when a picture is behind). `androidStyle`: a replica of Android's lock screen. */
    static final class Scene {
        final Ink.Pal pal; final Bitmap pic; final String scale, date, battery, sample; final boolean time, h24, androidStyle;
        final android.graphics.Typeface display, text;
        Clock.Spot spot;
        boolean clock2;   // the shim draws the time with glow + outline (CK2): no plate, and a preview sample gets the same treatment
        Scene(Ink.Pal pal, Bitmap pic, String scale, String date, String battery, boolean time, boolean h24, String sample,
              android.graphics.Typeface display, android.graphics.Typeface text, boolean androidStyle) {
            this.pal = pal; this.pic = pic; this.scale = scale; this.date = date; this.battery = battery; this.time = time;
            this.h24 = h24; this.sample = sample; this.display = display; this.text = text; this.androidStyle = androidStyle;
        }

        private void outlined(Canvas cv, String t, float x, float y, Paint fill, float k) {
            Paint st = new Paint(fill);
            st.setStyle(Paint.Style.STROKE);
            st.setStrokeWidth(STROKE_PX * k);
            st.setStrokeJoin(Paint.Join.ROUND);
            st.setStrokeCap(Paint.Cap.ROUND);
            st.setColor(pal.paper);
            cv.drawText(t, x, y, st);
            cv.drawText(t, x, y, fill);
        }

        /** Soft halo in the page color behind a text drawn over a picture (wide stroke, blurred, twice for density). */
        private void glow(Canvas cv, String t, float x, float y, Paint fill, float k) {
            Paint g = new Paint(fill);
            g.setStyle(Paint.Style.STROKE);
            g.setStrokeWidth(GLOW_STROKE_PX * k);
            g.setStrokeJoin(Paint.Join.ROUND);
            g.setStrokeCap(Paint.Cap.ROUND);
            g.setColor(pal.paper);
            g.setMaskFilter(new android.graphics.BlurMaskFilter(GLOW_BLUR_PX * k, android.graphics.BlurMaskFilter.Blur.NORMAL));
            cv.drawText(t, x, y, g);
            cv.drawText(t, x, y, g);
        }

        void draw(Canvas cv, float k) {
            cv.drawColor(pal.paper);
            float pw = Pictures.PAGE_W * k, ph = Pictures.PAGE_H * k;
            if (pic != null) {
                float f = Prefs.SCALE_FILL.equals(scale) ? Math.max(pw / pic.getWidth(), ph / pic.getHeight())
                                                         : Math.min(pw / pic.getWidth(), ph / pic.getHeight());
                float dw = pic.getWidth() * f, dh = pic.getHeight() * f;
                RectF dst = new RectF((pw - dw) / 2f, (ph - dh) / 2f, (pw + dw) / 2f, (ph + dh) / 2f);
                Paint pp = new Paint(Paint.FILTER_BITMAP_FLAG);
                cv.save();
                cv.clipRect(0, 0, pw, ph);
                cv.drawBitmap(pic, null, dst, pp);
                cv.restore();
            }
            if (androidStyle) { drawAndroid(cv, k, pw, ph); return; }
            if (date.isEmpty() && battery.isEmpty() && !time) return;
            Paint dp = new Paint(Paint.ANTI_ALIAS_FLAG);
            dp.setTypeface(display);
            dp.setTextSize(DATE_PX * k);
            dp.setColor(pal.display);
            Paint bp = new Paint(Paint.ANTI_ALIAS_FLAG);
            bp.setTypeface(text);
            bp.setTextSize(LINE2_PX * k);
            bp.setColor(pal.display);
            bp.setLetterSpacing(0.03f);
            Paint.FontMetrics dfm = dp.getFontMetrics(), bfm = bp.getFontMetrics();
            String line2 = !time ? battery : battery.isEmpty() ? "Asleep since " : battery + " · asleep since ";
            // layout first: the top of the date's glyphs at BLOCK_Y, line 2 under it
            float y = BLOCK_Y * k, yDate = 0, y2 = 0;
            if (!date.isEmpty()) { yDate = y - dfm.ascent; y = yDate + dfm.descent + GAP_PX * k; }
            if (!line2.isEmpty()) y2 = y - bfm.ascent;
            float x2 = (BLOCK_X + 3f) * k;
            if (pic != null) {
                if (!date.isEmpty()) glow(cv, date, BLOCK_X * k, yDate, dp, k);
                if (!line2.isEmpty()) glow(cv, line2, x2, y2, bp, k);
            }
            if (!date.isEmpty()) outlined(cv, date, BLOCK_X * k, yDate, dp, k);
            if (!line2.isEmpty()) {
                outlined(cv, line2, x2, y2, bp, k);
                if (time) {
                    float tx = x2 + bp.measureText(line2);
                    if (clock2) {
                        if (sample != null) {
                            if (pic != null) glow(cv, sample, tx, y2, bp, k);
                            outlined(cv, sample, tx, y2, bp, k);
                        } else if (k == 1f) spot = new Clock.Spot(tx, y2, new Paint(bp));
                    } else {
                    if (pic != null) {
                        Paint plate = new Paint(Paint.ANTI_ALIAS_FLAG);
                        plate.setColor(pal.paper);
                        cv.drawRoundRect(tx - TIME_PLATE_PAD_X * k, y2 + bfm.ascent - TIME_PLATE_PAD_Y * k,
                                tx + Clock.widest(bp, h24) + TIME_PLATE_PAD_X * k, y2 + bfm.descent + TIME_PLATE_PAD_Y * k,
                                TIME_PLATE_R * k, TIME_PLATE_R * k, plate);
                    }
                    if (sample != null) cv.drawText(sample, tx, y2, bp);
                    else if (k == 1f) spot = new Clock.Spot(tx, y2, new Paint(bp));
                    }
                }
            }
        }

        /** True when the wallpaper is bright on average (a 24 x 24 sample of its pixels; none = the page color). */
        private boolean lightWallpaper() {
            if (pic == null) return android.graphics.Color.luminance(pal.paper) > 0.5f;
            double sum = 0;
            int n = 0;
            for (int j = 0; j < 24; j++) for (int i = 0; i < 24; i++, n++)
                sum += android.graphics.Color.luminance(pic.getPixel((i * 2 + 1) * pic.getWidth() / 48, (j * 2 + 1) * pic.getHeight() / 48));
            return sum / n > 0.55;
        }

        /** Android's keyguard, redrawn: date centered near the top, battery line near the bottom, white sans text with
         *  a soft dark shadow (the wallpaper is arbitrary). No notifications: this is a drawing, not a screenshot. */
        private void drawAndroid(Canvas cv, float k, float pw, float ph) {
            Paint tp = new Paint(Paint.ANTI_ALIAS_FLAG);
            tp.setTypeface(android.graphics.Typeface.DEFAULT);
            tp.setTextAlign(Paint.Align.CENTER);
            if (lightWallpaper()) tp.setColor(0xFF000000);   // like Android: dark text on a light wallpaper
            else { tp.setColor(0xFFFFFFFF); tp.setShadowLayer(10f * k, 0, 2f * k, 0xB0000000); }
            if (!date.isEmpty()) {
                tp.setTextSize(ANDROID_DATE_PX * k);
                cv.drawText(date, pw / 2f, ANDROID_DATE_Y * k, tp);
            }
            if (!battery.isEmpty()) {
                tp.setTextSize(ANDROID_BATTERY_PX * k);
                cv.drawText(battery, pw / 2f, ph - ANDROID_BATTERY_FROM_BOTTOM * k, tp);
            }
        }
    }
}
