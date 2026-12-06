package org.b1051c.einkctl;

import android.content.SharedPreferences;
import android.view.View;
import android.widget.LinearLayout;
import java.util.function.IntConsumer;

/** Light tab: front light on / follow, presets, cold / warm / warmth sliders, Night Light. */
final class TabLight {
    private TabLight() {}

    static View build(MainActivity a, Ink.Pal k) {
        SharedPreferences p = a.p;
        LinearLayout[] col = new LinearLayout[2];
        LinearLayout body = Ui.twoCols(a, 0.5f, col);
        LinearLayout left = col[0], right = col[1];

        left.addView(Ui.label(a, k, "Front light"));
        left.addView(Ui.grid(a, 1, 10, 52,
                Ui.chip(a, k, "On", p.getBoolean("light_on", false), v -> {
                    p.edit().putBoolean("light_on", v).apply();
                    Eink.applyFrontlight(a);
                }),
                Ui.chip(a, k, "Follow brightness", p.getBoolean("link_brightness", false), v -> {
                    p.edit().putBoolean("link_brightness", v).apply();
                    Eink.applyFrontlight(a);
                })));

        left.addView(Ui.label(a, k, "Preset"));
        String[] names = Eink.LIGHT_NAMES;
        String[] subs = new String[names.length];
        for (int i = 0; i < names.length; i++) subs[i] = Eink.lightSub(i);
        Ui.Slider[] fl = new Ui.Slider[2];                           // cold, warm
        Ui.Choices[] presets = new Ui.Choices[1];
        presets[0] = Ui.choices(a, k, names, subs, Eink.lightPreset(a), 2, 112, i -> {
            Eink.selectLight(a, i);
            fl[0].bar.setProgress(p.getInt("cold", 40));
            fl[1].bar.setProgress(p.getInt("warm", 40));
        });
        left.addView(presets[0]);

        IntConsumer lightCustom = v -> {                             // moving a slider = Custom
            if (Eink.lightPreset(a) != Eink.LIGHT_CUSTOM) {
                p.edit().putInt("light_preset", Eink.LIGHT_CUSTOM).apply();
                presets[0].select(Eink.LIGHT_CUSTOM);
            }
            if (p.getBoolean("light_on", false)) Eink.applyFrontlight(a);
        };
        right.addView(Ui.label(a, k, "Levels"));
        fl[0] = Ui.slider(a, k, p, "Cold (white)", "cold", 0, Eink.FL_MAX, 40, k.sliderCold, lightCustom);
        fl[1] = Ui.slider(a, k, p, "Warm (amber)", "warm", 0, Eink.FL_MAX, 40, k.sliderWarm, lightCustom);
        right.addView(fl[0]);
        right.addView(fl[1]);
        right.addView(Ui.slider(a, k, p, "Warmth when following", "warmth", 0, 100, 50, k.sliderCold,
                v -> Eink.applyFrontlight(a)));
        right.addView(Ui.note(a, k, "Warmth: 0 cold, 100 warm. Moving a slider switches to Custom."));
        right.addView(Ui.pillButton(a, k, "Night Light settings", () -> {
            try { a.startActivity(new android.content.Intent(android.provider.Settings.ACTION_NIGHT_DISPLAY_SETTINGS)); }
            catch (android.content.ActivityNotFoundException e) { /* Night Light hidden (framework overlay < 1.3) */ }
        }), Ui.lp(a, 52, 10));
        return body;
    }
}
