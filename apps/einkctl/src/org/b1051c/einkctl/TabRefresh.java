package org.b1051c.einkctl;

import android.content.SharedPreferences;
import android.view.View;
import android.widget.LinearLayout;

/** Refresh tab: test sample, Clear screen, full-refresh sliders, refresh modes and the image / clean switches. */
final class TabRefresh {
    private TabRefresh() {}

    static View build(MainActivity a, Ink.Pal k) {
        SharedPreferences p = a.p;
        LinearLayout[] col = new LinearLayout[2];
        LinearLayout body = Ui.twoCols(a, 0.45f, col);
        LinearLayout left = col[0], right = col[1];

        left.addView(Ui.sample(a, k, true));
        left.addView(Ui.primaryButton(a, k, "Clear screen", () -> Eink.clearScreen(a)), Ui.lp(a, 56, 10));
        left.addView(Ui.slider(a, k, p, "Full refresh every N updates", "clean_every", 0, 50, 0, k.sliderCold,
                v -> Eink.applyImage(a)));
        left.addView(Ui.slider(a, k, p, "Every N updates while dark", "n_dark", 0, 50, 0, k.sliderCold,
                v -> Eink.applyRefreshMode(a)));
        left.addView(Ui.note(a, k, "0 = off. While dark, 0 = same as above."));

        right.addView(Ui.label(a, k, "Refresh mode"));
        right.addView(Ui.choices(a, k, Eink.MODE_TITLES, Eink.MODE_SUBS, Eink.modeIndex(p.getInt("mode", 0)), 2, 72, i -> {
            p.edit().putInt("mode", Eink.MODES[i]).apply();
            Eink.applyRefreshMode(a);
        }));

        right.addView(Ui.label(a, k, "Options"));
        right.addView(Ui.grid(a, 2, 10, 52,
                Ui.chip(a, k, "Auto clean", p.getBoolean("auto_clean", false), v -> {
                    p.edit().putBoolean("auto_clean", v).apply();
                    Eink.applyImage(a);
                }),
                Ui.chip(a, k, "Anti-shake", p.getBoolean("anti_flicker", false), v -> {
                    p.edit().putBoolean("anti_flicker", v).apply();
                    Eink.applyImage(a);
                }),
                Ui.chip(a, k, "Color restoration", p.getBoolean("color_restoration", false), v -> {
                    p.edit().putBoolean("color_restoration", v).apply();
                    Eink.applyImage(a);
                }),
                Ui.chip(a, k, "Anti-aliasing", p.getBoolean("anti_alias", false), v -> {
                    p.edit().putBoolean("anti_alias", v).apply();
                    Eink.applyRefreshMode(a);
                }),
                Ui.chip(a, k, "Home clean", p.getBoolean("home_clean", true),
                        v -> p.edit().putBoolean("home_clean", v).apply()),
                Ui.chip(a, k, "Clean on dark", p.getBoolean("clean_on_dark", true),
                        v -> p.edit().putBoolean("clean_on_dark", v).apply()),
                Ui.chip(a, k, "Refresh button", p.getBoolean("nav_refresh", true), v -> {
                    p.edit().putBoolean("nav_refresh", v).apply();
                    AppProfileService.navChanged();
                })));
        return body;
    }
}
