package org.b1051c.einkctl;

import android.content.SharedPreferences;
import android.view.View;
import android.widget.LinearLayout;

/** Motion tab: refresh modes while scrolling, for the navigation row, video and keyboard, plus typing options. */
final class TabMotion {
    private TabMotion() {}

    static View build(MainActivity a, Ink.Pal k) {
        SharedPreferences p = a.p;
        LinearLayout[] col = new LinearLayout[2];
        LinearLayout body = Ui.twoCols(a, 0.5f, col);
        LinearLayout left = col[0], right = col[1];

        left.addView(Ui.label(a, k, "While scrolling"));
        left.addView(Ui.choices(a, k, Profiles.SCROLL_NAMES, null,
                Math.max(0, Eink.stepIndex(Profiles.SCROLL_VALUES, p.getInt("scroll", 178))), 3, 60, i -> {
            p.edit().putInt("scroll", Profiles.SCROLL_VALUES[i]).apply();
            Eink.applyRefreshMode(a);
        }));

        left.addView(Ui.label(a, k, "Scroll refresh"));
        String[] cleanTitles = {"Redraw", "Full", "Off"};            // titles short enough for three columns
        String[] cleanSubs = {"No flash", "With flash", "Vendor only"};   // scroll_clean 2 / 1 (GC16) / 0 (vendor only)
        left.addView(Ui.choices(a, k, cleanTitles, cleanSubs,
                Math.max(0, Eink.stepIndex(TileScrollClean.VALUES, TileScrollClean.value(a))), 3, 60,
                i -> TileScrollClean.set(a, TileScrollClean.VALUES[i])));

        left.addView(Ui.label(a, k, "Navigation buttons"));
        left.addView(Ui.choices(a, k, Eink.NAV_NAMES, null,
                Math.max(0, Eink.stepIndex(Eink.NAV_MODES, p.getInt("nav_mode", 178))), 2, 60, i -> {
            p.edit().putInt("nav_mode", Eink.NAV_MODES[i]).apply();
            Eink.applySystemModes(a);
        }));

        left.addView(Ui.label(a, k, "Video"));
        left.addView(Ui.choices(a, k, Eink.VIDEO_NAMES, null,
                Math.max(0, Eink.stepIndex(Eink.VIDEO_MODES, p.getInt("video_mode", 179))), 2, 60, i -> {
            p.edit().putInt("video_mode", Eink.VIDEO_MODES[i]).apply();
            Eink.applySystemModes(a);
        }));

        right.addView(Ui.label(a, k, "Keyboard typing"));
        right.addView(Ui.choices(a, k, Eink.IME_NAMES, null,
                Math.max(0, Eink.stepIndex(Eink.IME_MODES, p.getInt("ime_mode", 178))), 2, 60, i -> {
            p.edit().putInt("ime_mode", Eink.IME_MODES[i]).apply();
            Eink.applySystemModes(a);
        }));

        right.addView(Ui.label(a, k, "Keyboard swipe"));
        right.addView(Ui.choices(a, k, Eink.IME_SWIPE_NAMES, null,
                Math.max(0, Eink.stepIndex(Eink.IME_SWIPE_MODES, p.getInt("ime_swipe_mode", 16))), 2, 60, i -> {
            p.edit().putInt("ime_swipe_mode", Eink.IME_SWIPE_MODES[i]).apply();
            Eink.applySystemModes(a);
        }));

        right.addView(Ui.label(a, k, "Typing and pen"));
        right.addView(Ui.chip(a, k, "Fast while keyboard open", p.getBoolean("ime_fast", true), v -> {
            p.edit().putBoolean("ime_fast", v).apply();
            Eink.applyRefreshMode(a);
        }), Ui.lp(a, 52, 0));
        right.addView(Ui.chip(a, k, "Clean after typing", p.getBoolean("ime_clean", true), v -> {
            p.edit().putBoolean("ime_clean", v).apply();
            Eink.applySystemModes(a);
        }), Ui.lp(a, 52, 8));
        right.addView(Ui.chip(a, k, "Ignore touch near pen", p.getBoolean("pen_palm", true), v -> {
            p.edit().putBoolean("pen_palm", v).apply();
            Root.async("setprop persist.b1051c.pen_palm " + (v ? 1 : 0));
        }), Ui.lp(a, 52, 8));
        return body;
    }
}
