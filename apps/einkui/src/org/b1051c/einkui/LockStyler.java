package org.b1051c.einkui;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.text.Layout;
import android.text.TextPaint;
import android.text.format.DateFormat;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.TextView;
import java.util.Locale;
import java.util.WeakHashMap;

/**
 * The InKognito lock screen (ROADMAP wave 3 §7, owner 2026-10-22: "the custom lock screen feature"), on top of the
 * stock keyguard inside the shade window:
 *  - the clock (small or large) in the display face (Lilita One) and the page's display colour;
 *  - a date line of our own under the clock (the GSI has no smartspace, so the stock lock screen shows no date), with
 *    the battery level after it (0.4.9, ROADMAP wave 5; Settings.Secure b1051c_lock_battery 0 = date only);
 *  - the bottom-left shortcut hidden (nothing useful behind it on this tablet);
 *  - a page-colour pill behind the bottom indication ("Charged"): the wallpaper's paw prints sit right behind it
 *    (owner 2026-10-22, the "C" of "Charged" on a black print).
 * Since 0.4.11 the small clock and the date line are sized and placed like the text block of the Lock & Sleep picture
 * (page 1860 px wide: block at 332,53, clock 64 px, date 34 px, 8 px gap; see sleep Renderer) and carry the same
 * outline (a real 6 px round-join stroke in the page colour under the fill in the display colour, drawn by our own
 * views), because the same picture (a book cover) is the lock wallpaper. The large clock keeps its stock size/place.
 * Only on the bare lock screen: not with the shade open, not on the bouncer, not in the vanilla mode. Everything is
 * re-asserted on every frame (SystemUI re-applies its own colours on clock and theme changes) and undone when the
 * style is off or the plugin is destroyed. Settings.Secure b1051c_lock_style 0 = Android's, 1 = InKognito (default).
 */
final class LockStyler {
    static final String KEY = "b1051c_lock_style", KEY_BATTERY = "b1051c_lock_battery";

    private final ViewGroup root;
    private final Context sysui;
    private final int idClock, idClockLarge, idStart, idDate, idIndication;
    private final float density;
    private Typeface display, text;
    // sleep picture's text block (sleep Renderer BLOCK_X/BLOCK_Y/GAP_PX, Scene sizes), on the 1860 px wide portrait page
    private static final float PAGE_W = 1860f, BLOCK_X = 332f, BLOCK_Y = 53f, CLOCK_PX = 64f, DATE_PX = 34f, GAP_PX = 8f,
            STROKE_PX = 6f, GLOW_STROKE_PX = 18f, GLOW_BLUR_PX = 14f;   // the halo of the sleep Renderer (page px)

    /** A TextView that draws its text twice: a round-join stroke in `outline`, then the normal fill on top. Padding
     *  keeps the stroke inside the view; single line, top-left (the only way this class uses it). */
    private static final class Outlined extends TextView {
        private int outline;
        private float stroke;
        Outlined(Context c) { super(c); }

        /** Returns the padding in use (px). */
        int style(int outlineColor, float strokePx) {
            float gk = strokePx / STROKE_PX;   // window px per page px
            int pad = (int) Math.ceil(Math.max(strokePx / 2f, GLOW_STROKE_PX * gk / 2f + GLOW_BLUR_PX * gk * 1.6f)) + 1;
            if (outline != outlineColor || stroke != strokePx || getPaddingLeft() != pad) {
                outline = outlineColor; stroke = strokePx;
                setPadding(pad, pad, pad, pad);
                invalidate();
            }
            return pad;
        }

        @Override protected void onDraw(Canvas cv) {
            Layout l = getLayout();
            if (l == null || stroke <= 0f) { super.onDraw(cv); return; }
            TextPaint p = getPaint();
            int oc = p.getColor(); Paint.Style os = p.getStyle(); float ow = p.getStrokeWidth(); Paint.Join oj = p.getStrokeJoin();
            cv.save();
            cv.translate(getCompoundPaddingLeft(), getExtendedPaddingTop());
            float gk = stroke / STROKE_PX;
            // soft halo in the outline (page) color, twice for density
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(GLOW_STROKE_PX * gk); p.setStrokeJoin(Paint.Join.ROUND); p.setColor(outline);
            p.setMaskFilter(new android.graphics.BlurMaskFilter(GLOW_BLUR_PX * gk, android.graphics.BlurMaskFilter.Blur.NORMAL));
            l.draw(cv);
            l.draw(cv);
            p.setMaskFilter(null);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(stroke); p.setStrokeJoin(Paint.Join.ROUND); p.setColor(outline);
            l.draw(cv);
            p.setStyle(Paint.Style.FILL); p.setStrokeWidth(ow); p.setStrokeJoin(oj); p.setColor(getCurrentTextColor());
            l.draw(cv);
            cv.restore();
            p.setStyle(os); p.setColor(oc);
        }
    }

    private Outlined date;
    private String dateText = "";
    private long dateAt;
    private boolean ticking;
    /** Clock views we touched -> {ColorStateList colours, Typeface}. */
    private final WeakHashMap<TextView, Object[]> clocks = new WeakHashMap<>();
    private final WeakHashMap<View, Boolean> hiddenStarts = new WeakHashMap<>();
    /** Indication views we gave a pill -> their own background (usually null). */
    private final WeakHashMap<View, android.graphics.drawable.Drawable> pills = new WeakHashMap<>();
    private int errors;

    private static void findAll(View v, int id, java.util.List<View> out) {
        if (v.getId() == id) out.add(v);
        if (v instanceof ViewGroup) {
            ViewGroup g = (ViewGroup) v;
            for (int i = 0; i < g.getChildCount(); i++) findAll(g.getChildAt(i), id, out);
        }
    }

    LockStyler(Context sysui, Context plugin, ViewGroup root) {
        this.root = root;
        this.sysui = sysui;
        density = root.getResources().getDisplayMetrics().density;
        idClock = id("lockscreen_clock_view");
        idClockLarge = id("lockscreen_clock_view_large");
        idStart = id("start_button");
        idIndication = id("keyguard_indication_text_bottom");
        idDate = View.generateViewId();
        try {
            display = Typeface.createFromAsset(plugin.getAssets(), "fonts/LilitaOne-Regular.ttf");
            text = Typeface.createFromAsset(plugin.getAssets(), "fonts/Rubik-Medium.ttf");
        } catch (RuntimeException e) {
            Log.w(EinkOverlayPlugin.TAG, "lock screen fonts missing, system fonts", e);
        }
    }

    private int id(String name) { return root.getResources().getIdentifier(name, "id", "com.android.systemui"); }

    private final BroadcastReceiver tick = new BroadcastReceiver() {
        @Override public void onReceive(Context c, Intent i) { dateAt = 0; root.invalidate(); }
    };

    /** One frame of the shade window. `on` = the style applies now (lock screen bare, styled mode, setting on). */
    void frame(boolean on, Palette.Tokens tok) {
        try {
            if (!on) { restore(); return; }
            // the stock clock (AnimatableClockView) draws its own glyphs with its own paint: setTypeface / setTextColor
            // do not reach the panel (tried 2026-10-22). So it is kept invisible, and a clock of our own mirrors its
            // text, size and place in the display face and colour.
            TextView stock = null;
            for (int id : new int[] {idClockLarge, idClock}) {
                View v = id != 0 ? root.findViewById(id) : null;
                if (!(v instanceof TextView) || !attached(v) || v.getWidth() == 0) continue;
                TextView tv = (TextView) v;
                if (!clocks.containsKey(tv)) clocks.put(tv, new Object[] {tv.getVisibility()});
                if (tv.getVisibility() == View.VISIBLE) tv.setVisibility(View.INVISIBLE);
                if (stock == null) stock = tv;
            }
            // every view with the shortcut id (the layout can hold more than one): SystemUI animates it back in
            // (alpha, visibility), so both are forced every frame
            java.util.ArrayList<View> starts = new java.util.ArrayList<>();
            if (idStart != 0) findAll(root, idStart, starts);
            for (View sb : starts) {
                if (sb.getVisibility() == View.VISIBLE) sb.setVisibility(View.INVISIBLE);
                if (sb.getAlpha() != 0f) sb.setAlpha(0f);
                hiddenStarts.put(sb, Boolean.TRUE);
            }
            if (stock != null) { showClock(stock, tok.display, tok.page); showDate(stock, tok.date, tok.page); }
            else { hideClock(); hideDate(); }
            java.util.ArrayList<View> marks = new java.util.ArrayList<>();
            if (idIndication != 0) findAll(root, idIndication, marks);
            for (View v : marks) pill(v, tok.page);
        } catch (Throwable t) {
            if (errors++ < 5) Log.w(EinkOverlayPlugin.TAG, "lock screen frame failed", t);
        }
    }

    /** A page-colour pill over the view's bounds; the colour follows the theme. */
    private void pill(View v, int color) {
        if (!pills.containsKey(v)) pills.put(v, v.getBackground());
        android.graphics.drawable.Drawable bg = v.getBackground();
        if (bg instanceof android.graphics.drawable.GradientDrawable && bg != pills.get(v)) {
            android.graphics.drawable.GradientDrawable g = (android.graphics.drawable.GradientDrawable) bg;
            ColorStateList c = g.getColor();
            if (c == null || c.getDefaultColor() != color) g.setColor(color);
            return;
        }
        android.graphics.drawable.GradientDrawable g = new android.graphics.drawable.GradientDrawable();
        g.setColor(color);
        g.setCornerRadius(1000f);  // clamped to half the height: a pill
        v.setBackground(g);
    }

    private void unpill() {
        try {
            for (View v : pills.keySet().toArray(new View[0])) v.setBackground(pills.remove(v));
        } catch (Throwable t) {
            if (errors++ < 5) Log.w(EinkOverlayPlugin.TAG, "lock screen pill restore failed", t);
        }
    }

    /** Visible as far as the view tree goes, ignoring INVISIBLE on the view itself (we set that). */
    private boolean attached(View v) {
        if (v.getVisibility() == View.GONE) return false;
        for (android.view.ViewParent p = v.getParent(); p instanceof View; p = p.getParent())
            if (((View) p).getVisibility() != View.VISIBLE) return false;
        return v.isAttachedToWindow();
    }

    private Outlined clock;

    private void showClock(TextView stock, int color, int outline) {
        if (clock == null) {
            clock = new Outlined(sysui);
            clock.setId(View.generateViewId());
            if (display != null) clock.setTypeface(display);
            clock.setIncludeFontPadding(false);
            clock.setClickable(false);
            clock.setFocusable(false);
            clock.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        }
        CharSequence t = stock.getText();
        if (t != null && !t.toString().contentEquals(clock.getText())) clock.setText(t.toString());
        boolean large = stock.getId() == idClockLarge;
        float k = pageScale();
        // small clock: the sleep picture's size (64 px on the page); large clock: as the stock one
        float px = large ? stock.getTextSize() : CLOCK_PX * k;
        if (Math.abs(clock.getTextSize() - px) > 0.5f) clock.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, px);
        if (clock.getCurrentTextColor() != color) clock.setTextColor(color);
        float spacing = large ? 0.9f : 1f;
        if (clock.getLineSpacingMultiplier() != spacing) clock.setLineSpacing(0f, spacing);
        int pad = clock.style(outline, STROKE_PX * k);
        if (large) {
            int[] loc = new int[2];
            stock.getLocationInWindow(loc);
            place(clock, true, loc[0] - pad, loc[1] - pad);
        } else {
            // the block's anchor: the top of the font box (as the sleep picture lays it out) at the page's 332,53
            place(clock, false, Math.round(BLOCK_X * k) - pad, Math.round(BLOCK_Y * k) - pad);
        }
    }

    /** Window px per page px (the sleep picture is 1860 px wide in portrait; the window may be scaled). */
    private float pageScale() {
        int w = Math.min(root.getWidth(), root.getHeight());
        return w > 0 ? w / PAGE_W : 1f;
    }

    private void hideClock() {
        if (clock != null && clock.getVisibility() != View.GONE) clock.setVisibility(View.GONE);
    }

    /** Our view at (left, top) in the window (left ignored when centred), attached to the root once, shown. */
    private void place(View v, boolean centred, int left, int top) {
        FrameLayout.LayoutParams lp = v.getLayoutParams() instanceof FrameLayout.LayoutParams
                ? (FrameLayout.LayoutParams) v.getLayoutParams()
                : new FrameLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        int gravity = centred ? (Gravity.TOP | Gravity.CENTER_HORIZONTAL) : (Gravity.TOP | Gravity.LEFT);
        int ml = centred ? 0 : left;
        if (lp.gravity != gravity || lp.topMargin != top || lp.leftMargin != ml) {
            lp.gravity = gravity; lp.topMargin = top; lp.leftMargin = ml;
            v.setLayoutParams(lp);
        }
        if (v.getParent() != root) {
            if (v.getParent() != null) ((ViewGroup) v.getParent()).removeView(v);
            root.addView(v, lp);
        }
        if (v.getVisibility() != View.VISIBLE) v.setVisibility(View.VISIBLE);
    }

    private void showDate(TextView clock, int color, int outline) {
        if (date == null) {
            date = new Outlined(sysui);
            date.setId(idDate);
            if (text != null) date.setTypeface(text);
            date.setLetterSpacing(0.03f);
            date.setIncludeFontPadding(false);   // the top of the layout = the font box's ascent, as in the sleep picture
            date.setSingleLine(true);
            date.setClickable(false);
            date.setFocusable(false);
            date.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        }
        long now = android.os.SystemClock.uptimeMillis();
        if (now - dateAt > 30_000) {
            dateAt = now;
            Locale l = sysui.getResources().getConfiguration().getLocales().get(0);
            String pattern = DateFormat.getBestDateTimePattern(l, "EEEEdMMMM");
            String s = DateFormat.format(pattern, System.currentTimeMillis()).toString();
            int pct = android.provider.Settings.Secure.getInt(sysui.getContentResolver(), KEY_BATTERY, 1) == 1 ? battery() : -1;
            if (pct >= 0) s += " · " + pct + " %";   // as on the sleep picture; "Charging" stays in the bottom line
            if (!s.equals(dateText)) { dateText = s; date.setText(s); }
        }
        if (date.getCurrentTextColor() != color) date.setTextColor(color);
        boolean large = clock.getId() == idClockLarge;
        float k = pageScale();
        float dpx = large ? android.util.TypedValue.applyDimension(android.util.TypedValue.COMPLEX_UNIT_SP, 19f,
                root.getResources().getDisplayMetrics()) : DATE_PX * k;   // large clock: the old 19 sp line
        if (Math.abs(date.getTextSize() - dpx) > 0.5f) date.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, dpx);
        int pad = date.style(outline, STROKE_PX * k);
        if (large) {
            // centred under a large clock, as before
            int[] loc = new int[2];
            clock.getLocationInWindow(loc);
            int h = this.clock != null && this.clock.getHeight() > 0 ? this.clock.getHeight() : clock.getHeight();
            place(date, true, loc[0] + Math.round(3 * density) - pad, loc[1] + h + Math.round(2 * density) - pad);
        } else {
            // line 2 of the sleep block: under the clock's font box (descent) + 8 px, 3 px in from the clock
            Paint.FontMetrics cfm = this.clock != null ? this.clock.getPaint().getFontMetrics() : new Paint.FontMetrics();
            float top = BLOCK_Y * k + (cfm.descent - cfm.ascent) + GAP_PX * k;
            place(date, false, Math.round((BLOCK_X + 3f) * k) - pad, Math.round(top) - pad);
        }
        if (!ticking) {
            IntentFilter f = new IntentFilter(Intent.ACTION_TIME_TICK);
            f.addAction(Intent.ACTION_TIME_CHANGED);
            f.addAction(Intent.ACTION_TIMEZONE_CHANGED);
            f.addAction(Intent.ACTION_DATE_CHANGED);
            try { sysui.registerReceiver(tick, f); ticking = true; } catch (RuntimeException ignored) {}
        }
    }

    /** The level from the sticky ACTION_BATTERY_CHANGED (no receiver kept: the minute tick re-reads it), or -1. */
    private int battery() {
        Intent i = sysui.registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
        if (i == null) return -1;
        int level = i.getIntExtra(android.os.BatteryManager.EXTRA_LEVEL, -1), scale = i.getIntExtra(android.os.BatteryManager.EXTRA_SCALE, 100);
        return level < 0 || scale <= 0 ? -1 : level * 100 / scale;
    }

    private void hideDate() {
        if (date != null && date.getVisibility() != View.GONE) date.setVisibility(View.GONE);
    }

    /** Put the stock lock screen back (style off, shade open, unlocked, destroy). */
    void restore() {
        unpill();
        hideDate();
        hideClock();
        for (View sb : hiddenStarts.keySet().toArray(new View[0])) {
            hiddenStarts.remove(sb);
            if (sb.getVisibility() == View.INVISIBLE) sb.setVisibility(View.VISIBLE);
            if (sb.getAlpha() == 0f) sb.setAlpha(1f);
        }
        for (TextView tv : clocks.keySet().toArray(new TextView[0])) {
            clocks.remove(tv);
            if (tv.getVisibility() == View.INVISIBLE) tv.setVisibility(View.VISIBLE);
        }
    }

    void destroy() {
        restore();
        for (TextView v : new Outlined[] {date, clock})
            if (v != null && v.getParent() != null) ((ViewGroup) v.getParent()).removeView(v);
        date = null; clock = null;
        if (ticking) { try { sysui.unregisterReceiver(tick); } catch (RuntimeException ignored) {} ticking = false; }
    }

    private static final android.graphics.Rect TMP = new android.graphics.Rect();
    private static boolean onScreen(View v) {
        return v != null && v.isShown() && v.getAlpha() > 0.01f && v.getGlobalVisibleRect(TMP) && TMP.height() > 0;
    }
}
