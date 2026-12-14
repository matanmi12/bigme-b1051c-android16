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

        left.addView(Ui.label(a, k, "Finger scrolling"));
        left.addView(Ui.choices(a, k, Profiles.SCROLL_NAMES, Profiles.SCROLL_SUBS,
                Math.max(0, Eink.stepIndex(Profiles.SCROLL_VALUES, Profiles.scrollOr(p.getInt("scroll", Profiles.SCROLL_DEFAULT_FINGER), Profiles.SCROLL_DEFAULT_FINGER))), 2, 64, i -> {
            p.edit().putInt("scroll", Profiles.SCROLL_VALUES[i]).apply();
            Eink.applyRefreshMode(a);
        }));
        left.addView(Ui.label(a, k, "Pen scrolling"));
        left.addView(Ui.choices(a, k, Profiles.SCROLL_NAMES, Profiles.SCROLL_SUBS,
                Math.max(0, Eink.stepIndex(Profiles.SCROLL_VALUES, Profiles.scrollOr(p.getInt("scroll_pen", Profiles.SCROLL_DEFAULT_PEN), Profiles.SCROLL_DEFAULT_PEN))), 2, 64, i -> {
            p.edit().putInt("scroll_pen", Profiles.SCROLL_VALUES[i]).apply();
            Eink.applyRefreshMode(a);
        }));

        left.addView(Ui.label(a, k, "Scroll refresh"));
        String[] cleanTitles = {"Redraw", "Full", "Off"};            // titles short enough for three columns
        String[] cleanSubs = {"No flash", "With flash", "Vendor only"};   // scroll_clean 2 / 1 (GC16) / 0 (vendor only)
        left.addView(Ui.choices(a, k, cleanTitles, cleanSubs,
                Math.max(0, Eink.stepIndex(TileScrollClean.VALUES, TileScrollClean.value(a))), 3, 60,
                i -> TileScrollClean.set(a, TileScrollClean.VALUES[i])));

        left.addView(Ui.chip(a, k, "Smooth scrolling", TileSmoothScroll.on(a), v -> TileSmoothScroll.set(a, v)),
                Ui.lp(a, 52, 8));
        left.addView(Ui.note(a, k, "Smooth scrolling: about 25 to 30 screen updates per second instead of 6 in Fast and Extreme. Uses more battery while the screen is moving."));

        left.addView(Ui.label(a, k, "Navigation buttons"));
        left.addView(Ui.choices(a, k, Eink.NAV_NAMES, null,
                Math.max(0, Eink.stepIndex(Eink.NAV_MODES, p.getInt("nav_mode", 178))), 2, 60, i -> {
            p.edit().putInt("nav_mode", Eink.NAV_MODES[i]).apply();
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

        right.addView(Ui.label(a, k, "Video"));
        right.addView(Ui.choices(a, k, Eink.VIDEO_NAMES, null,
                Math.max(0, Eink.stepIndex(Eink.VIDEO_MODES, p.getInt("video_mode", 179))), 2, 60, i -> {
            p.edit().putInt("video_mode", Eink.VIDEO_MODES[i]).apply();
            Eink.applySystemModes(a);
        }));

        right.addView(Ui.label(a, k, "Rendering"));
        final String gpuText = "GPU rendering: converts colors on the GPU (experimental). Uses less CPU.";
        android.widget.TextView gpuNote = Ui.note(a, k, gpuText);
        // Shown off until the module's capability flag has been read as root (a few ms): never a wrong "on". Taps without
        // support do not touch the stored choice, so after a module update the previous choice (or the default) applies.
        final Ui.Card[] chipRef = new Ui.Card[1];
        Ui.Card gpuChip = Ui.chip(a, k, "GPU rendering", TileGpu.capable() && TileGpu.on(a), v -> {
            if (!TileGpu.capable()) { chipRef[0].set(false); return; }
            TileGpu.set(a, v);
            gpuNote.setText(gpuText);
        });
        chipRef[0] = gpuChip;
        right.addView(gpuChip, Ui.lp(a, 52, 0));
        right.addView(gpuNote);
        TileGpu.readState((c, b) -> {
            if (!c) { gpuChip.set(false); gpuNote.setText(TileGpu.NO_CAP_NOTE); return; }
            gpuChip.set(TileGpu.on(a) && !b);   // crash guard: einkd blocked GPU mode after a display crash (the pref stays on): show the real state
            gpuNote.setText(b && TileGpu.on(a) ? TileGpu.BLOCKED_SUB : gpuText);   // a tap now reports on = try again (clears the block and re-arms)
        });

        return body;
    }
}
