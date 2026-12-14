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
        // the predefined presets (values editable), the Manual slot, then the user's own presets in creation order
        java.util.List<Presets.Profile> ps = Presets.list(a, Presets.LIGHT);
        String[] names = new String[ps.size()], subs = new String[ps.size()];
        for (int i = 0; i < names.length; i++) { names[i] = ps.get(i).name; subs[i] = Presets.sub(ps.get(i), true); }
        Ui.Slider[] fl = new Ui.Slider[2];                           // cold, warm
        Ui.Choices[] presets = new Ui.Choices[1];
        presets[0] = Ui.choices(a, k, names, subs, Presets.indexOf(ps, Presets.selected(a, Presets.LIGHT)), 2, 112, i -> {
            Eink.selectLight(a, ps.get(i).id);
            fl[0].bar.setProgress(p.getInt("cold", 40));
            fl[1].bar.setProgress(p.getInt("warm", 40));
        });
        left.addView(presets[0]);
        left.addView(Ui.grid(a, 2, 10, 52,
                Ui.pillButton(a, k, "Save as preset", () -> askName(a, "New light preset", "", n -> {
                    String id = Presets.create(a, Presets.LIGHT, n, Presets.fromSliders(a, Presets.LIGHT));
                    Eink.selectLight(a, id);
                    a.refreshTab();
                })),
                Ui.pillButton(a, k, "Edit presets", () -> a.startActivity(new android.content.Intent(a, PresetsActivity.class)
                        .putExtra(PresetsActivity.EXTRA_KIND, Presets.LIGHT)))), Ui.lp(a, 0, 10));

        IntConsumer lightCustom = v -> {                             // moving a slider = Manual
            if (!Presets.CUSTOM.equals(Presets.selected(a, Presets.LIGHT))) {
                p.edit().putString(Presets.SEL_LIGHT, Presets.CUSTOM).apply();
                presets[0].select(Presets.CUSTOM_INDEX);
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
        right.addView(Ui.note(a, k, "Warmth: 0 cold, 100 warm. Moving a slider switches to Manual. Save as preset keeps the current levels; Edit presets changes the values of any preset."));
        right.addView(Ui.pillButton(a, k, "Night Light settings", () -> {
            try { a.startActivity(new android.content.Intent(android.provider.Settings.ACTION_NIGHT_DISPLAY_SETTINGS)); }
            catch (android.content.ActivityNotFoundException e) { /* Night Light hidden (framework overlay < 1.3) */ }
        }), Ui.lp(a, 52, 10));
        return body;
    }

    /** A name dialog (limited to Presets.MAX_NAME; an empty name is refused, a duplicate gets a number). */
    static void askName(android.app.Activity a, String title, String initial, java.util.function.Consumer<String> done) {
        android.widget.EditText name = new android.widget.EditText(a);
        name.setHint("Preset name");
        name.setText(initial);
        name.setFilters(new android.text.InputFilter[] {new android.text.InputFilter.LengthFilter(Presets.MAX_NAME)});
        new android.app.AlertDialog.Builder(a).setTitle(title).setView(name)
                .setPositiveButton("Save", (d, w) -> {
                    String n = name.getText().toString().trim();
                    if (n.isEmpty()) { android.widget.Toast.makeText(a, "Give the preset a name", android.widget.Toast.LENGTH_SHORT).show(); return; }
                    done.accept(n);
                })
                .setNegativeButton("Cancel", null).show();
    }
}
