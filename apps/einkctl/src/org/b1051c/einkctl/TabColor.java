package org.b1051c.einkctl;

import android.content.SharedPreferences;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import java.util.List;
import java.util.function.IntConsumer;

/**
 * Color tab. Left: test sample, Darker text, Bold text, Save preset, Edit presets. Right: Color preset cards (the
 * predefined presets, the Manual slot, then the user's own presets in creation order) and the sliders Vivid, Contrast,
 * Brightness, Color boost.
 * Presets are selected by id (Presets). The sliders show the values in effect; moving Vivid / Contrast / Brightness (or
 * a Color boost / Darker text value that the preset itself sets) copies what is shown into the Manual slot (global
 * prefs vivid / contrast / cbright / ok_sat / level_black) and switches to it. "Edit presets" opens PresetsActivity.
 */
final class TabColor {
    private TabColor() {}

    static View build(MainActivity a, Ink.Pal k) {
        SharedPreferences p = a.p;
        LinearLayout[] col = new LinearLayout[2];
        LinearLayout body = Ui.twoCols(a, 0.45f, col);
        LinearLayout left = col[0], right = col[1];

        Ui.Slider[] sl = new Ui.Slider[5];                           // vivid, contrast, brightness, boost, darker text
        FrameLayout presetBox = new FrameLayout(a);
        Ui.Choices[] pg = new Ui.Choices[1];
        Runnable[] rebuild = new Runnable[1];

        // moving a slider while a preset is active = Custom, starting from what is shown
        Runnable toCustom = () -> {
            p.edit().putInt("vivid", sl[0].bar.getProgress()).putInt("contrast", sl[1].bar.getProgress())
                    .putInt("cbright", sl[2].bar.getProgress()).putInt("ok_sat", sl[3].bar.getProgress())
                    .putInt("level_black", sl[4].bar.getProgress()).apply();
            Eink.selectProfile(a, Presets.CUSTOM);
            showValues(a, p, sl);
            pg[0].select(Presets.CUSTOM_INDEX);
        };
        IntConsumer custom = v -> {
            if (Presets.CUSTOM.equals(Presets.selected(a, Presets.COLOR))) Eink.applyImage(a);
            else toCustom.run();
        };
        // Color boost / Darker text: a preset that leaves them at "global" only writes ok_sat / level_black (the Slider
        // did) and applies; a preset that sets its own value gives way to Custom, like Vivid / Contrast / Brightness.
        IntConsumer shim = v -> {
            Presets.Profile cur = Presets.current(a, Presets.COLOR);
            if (cur != null && !cur.slot() && (cur.v[Presets.C_OKSAT] >= 0 || cur.v[Presets.C_BLACK] >= 0)) toCustom.run();
            else Profiles.apply(a, AppProfileService.currentPackage(), false);
        };

        rebuild[0] = () -> {
            presetBox.removeAllViews();
            List<Presets.Profile> ps = Presets.list(a, Presets.COLOR);
            String[] names = new String[ps.size()], subs = new String[ps.size()];
            for (int i = 0; i < names.length; i++) { names[i] = ps.get(i).name; subs[i] = Presets.sub(ps.get(i), true); }
            pg[0] = Ui.choices(a, k, names, subs, Presets.indexOf(ps, Presets.selected(a, Presets.COLOR)), 2, 60, i -> {
                Eink.selectProfile(a, ps.get(i).id);
                showValues(a, p, sl);
            }).optionalSubs();
            presetBox.addView(pg[0]);
        };
        rebuild[0].run();

        left.addView(Ui.sample(a, k, false));
        left.addView(Ui.slider(a, k, p, "Darker text (0 = off)", "level_black", 0, 60, 0, k.sliderCold, shim),
                Ui.lp(a, 0, 6));
        sl[4] = (Ui.Slider) left.getChildAt(left.getChildCount() - 1);
        left.addView(Ui.grid(a, 2, 10, 52,
                Ui.chip(a, k, "Bold text", Eink.secureInt(a, "font_weight_adjustment", 0) > 0,
                        v -> Eink.putSecure(a, "font_weight_adjustment", v ? 300 : 0)),
                Ui.pillButton(a, k, "Save preset", () -> TabLight.askName(a, "New color preset", "", n -> {
                    // the shown values are what is saved (Color boost and Darker text too)
                    int[] v = {Eink.UNSET, sl[0].bar.getProgress(), sl[1].bar.getProgress(), sl[2].bar.getProgress(), 4, -1, -1,
                            sl[3].bar.getProgress(), sl[4].bar.getProgress()};
                    String id = Presets.create(a, Presets.COLOR, n, v);
                    Eink.selectProfile(a, id);
                    rebuild[0].run();
                    showValues(a, p, sl);
                    android.widget.Toast.makeText(a, "Saved \"" + Presets.nameOfRef(a, Presets.COLOR, id) + "\"", android.widget.Toast.LENGTH_SHORT).show();
                }))), Ui.lp(a, 0, 10));
        left.addView(Ui.pillButton(a, k, "Edit presets", () -> a.startActivity(new android.content.Intent(a, PresetsActivity.class)
                .putExtra(PresetsActivity.EXTRA_KIND, Presets.COLOR))), Ui.lp(a, 52, 8));
        left.addView(Ui.note(a, k, "Moving Vivid, Contrast or Brightness switches to Manual. Edit presets changes the values of any preset or makes your own. Bold text applies to all apps."));

        right.addView(Ui.label(a, k, "Color preset"));
        right.addView(presetBox);
        right.addView(Ui.label(a, k, "Adjust"));
        sl[0] = Ui.slider(a, k, p, "Vivid", "vivid", 0, 100, 0, k.sliderCold, custom);
        sl[1] = Ui.slider(a, k, p, "Contrast", "contrast", 0, 100, 0, k.sliderCold, custom);
        sl[2] = Ui.slider(a, k, p, "Brightness", "cbright", 0, 100, 0, k.sliderCold, custom);
        sl[3] = Ui.slider(a, k, p, "Color boost (%)", "ok_sat", 0, 150, Eink.OK_SAT, k.sliderCold, shim);
        for (int i = 0; i < 4; i++) right.addView(sl[i]);
        showValues(a, p, sl);
        return body;
    }

    /** Show the values in effect: the active preset's own values, and for what it leaves at "global" (and for the
     *  Custom slot) the saved slider values. */
    private static void showValues(MainActivity a, SharedPreferences p, Ui.Slider[] sl) {
        Presets.Profile cur = Presets.current(a, Presets.COLOR);
        int[] v = cur.v;
        String[] keys = {"vivid", "contrast", "cbright"};
        for (int i = 0; i < 3; i++) sl[i].setValue(!cur.slot() && v[i + 1] >= 0 ? v[i + 1] : p.getInt(keys[i], 0));
        sl[3].setValue(v[Presets.C_OKSAT] >= 0 ? v[Presets.C_OKSAT] : p.getInt("ok_sat", Eink.OK_SAT));
        sl[4].setValue(v[Presets.C_BLACK] >= 0 ? v[Presets.C_BLACK] : p.getInt("level_black", 0));
    }
}
