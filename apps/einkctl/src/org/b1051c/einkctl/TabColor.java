package org.b1051c.einkctl;

import android.app.AlertDialog;
import android.content.SharedPreferences;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.util.function.IntConsumer;
import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Color tab. Left: test sample, Darker text, Bold text, Save preset. Right: Color preset cards (built-in presets,
 * Custom, then the saved user presets) and the sliders Vivid, Contrast, Brightness, Color boost.
 * A user preset is loaded into the global Custom slot (profile 4: vivid / contrast / cbright / ok_sat / level_black);
 * the UI-only pref "ui_color_preset" remembers which saved preset is highlighted while its values are untouched.
 */
final class TabColor {
    private TabColor() {}

    private static final String UI_PRESET = "ui_color_preset";

    static View build(MainActivity a, Ink.Pal k) {
        SharedPreferences p = a.p;
        LinearLayout[] col = new LinearLayout[2];
        LinearLayout body = Ui.twoCols(a, 0.45f, col);
        LinearLayout left = col[0], right = col[1];

        Ui.Slider[] sl = new Ui.Slider[5];                           // vivid, contrast, brightness, boost, darker text
        FrameLayout presetBox = new FrameLayout(a);
        Ui.Choices[] pg = new Ui.Choices[1];
        Runnable[] rebuild = new Runnable[1];
        TextView[] delBtn = new TextView[1];
        // Delete preset is enabled only while a saved preset card is highlighted
        Runnable updDel = () -> {
            if (delBtn[0] == null) return;
            boolean on = userSel(a, p) >= 0;
            delBtn[0].setEnabled(on);
            delBtn[0].setTextColor(on ? k.ink : k.muted);
        };

        // moving a slider while a preset is highlighted = Custom, starting from what is shown
        Runnable toCustom = () -> {
            if (p.getInt("profile", 0) == 4 && p.getString(UI_PRESET, "").isEmpty()) return;   // already Custom
            p.edit().putInt("vivid", sl[0].bar.getProgress()).putInt("contrast", sl[1].bar.getProgress())
                    .putInt("cbright", sl[2].bar.getProgress()).remove(UI_PRESET).apply();
            Eink.selectProfile(a, 4);
            showValues(p, sl);
            pg[0].select(4);
            updDel.run();
        };
        IntConsumer custom = v -> {
            if (p.getInt("profile", 0) == 4 && p.getString(UI_PRESET, "").isEmpty()) Eink.applyImage(a);
            else toCustom.run();
        };
        // Color boost / Darker text: as in 0.15.28 they only write ok_sat / level_black (the Slider did) and apply; a selected
        // built-in preset or Custom stays. Only a highlighted saved preset gives way to Custom (profile is already 4).
        IntConsumer shim = v -> {
            if (!p.getString(UI_PRESET, "").isEmpty()) {
                p.edit().remove(UI_PRESET).apply();
                pg[0].select(4);
                updDel.run();
            }
            Profiles.apply(a, AppProfileService.currentPackage(), false);
        };

        rebuild[0] = () -> {
            presetBox.removeAllViews();
            String[] names = Profiles.presetNames(a);
            String[] subs = new String[names.length];
            for (int i = 0; i < Eink.PROFILE_NAMES.length; i++) subs[i] = Eink.presetSub(i);
            JSONArray us = Profiles.userPresets(a);
            for (int i = 0; i < us.length(); i++) {
                JSONObject u = us.optJSONObject(i);
                subs[Eink.PROFILE_NAMES.length + i] = Eink.valuesSub(u.optInt("vivid"), u.optInt("contrast"), u.optInt("cbright"));
            }
            int us0 = userSel(a, p);
            int cur = us0 >= 0 ? Eink.PROFILE_NAMES.length + us0
                    : Eink.clamp(p.getInt("profile", 0), 0, Eink.PROFILE_NAMES.length - 1);
            pg[0] = Ui.choices(a, k, names, subs, cur, 2, 60, i -> {
                if (i < Eink.PROFILE_NAMES.length) {
                    p.edit().remove(UI_PRESET).apply();
                    Eink.selectProfile(a, i);
                    showValues(p, sl);
                } else {
                    loadUser(a, p, i - Eink.PROFILE_NAMES.length, sl);
                }
                updDel.run();
            }).optionalSubs();
            presetBox.addView(pg[0]);
            updDel.run();
        };
        rebuild[0].run();

        left.addView(Ui.sample(a, k, false));
        left.addView(Ui.slider(a, k, p, "Darker text (0 = off)", "level_black", 0, 60, 0, k.sliderCold, shim),
                Ui.lp(a, 0, 6));
        sl[4] = (Ui.Slider) left.getChildAt(left.getChildCount() - 1);
        TextView del = Ui.pillButton(a, k, "Delete preset", () -> deletePreset(a, p, rebuild[0]));
        delBtn[0] = del;
        left.addView(Ui.grid(a, 2, 10, 52,
                Ui.chip(a, k, "Bold text", Eink.secureInt(a, "font_weight_adjustment", 0) > 0,
                        v -> Eink.putSecure(a, "font_weight_adjustment", v ? 300 : 0)),
                Ui.pillButton(a, k, "Save preset", () -> savePreset(a, p, sl, rebuild[0])), del), Ui.lp(a, 0, 10));
        updDel.run();
        left.addView(Ui.note(a, k, "Moving Vivid, Contrast or Brightness switches to Custom. Bold text applies to all apps."));

        right.addView(Ui.label(a, k, "Color preset"));
        right.addView(presetBox);
        right.addView(Ui.label(a, k, "Adjust"));
        sl[0] = Ui.slider(a, k, p, "Vivid", "vivid", 0, 100, 0, k.sliderCold, custom);
        sl[1] = Ui.slider(a, k, p, "Contrast", "contrast", 0, 100, 0, k.sliderCold, custom);
        sl[2] = Ui.slider(a, k, p, "Brightness", "cbright", 0, 100, 0, k.sliderCold, custom);
        sl[3] = Ui.slider(a, k, p, "Color boost (%)", "ok_sat", 0, 150, Eink.OK_SAT, k.sliderCold, shim);
        for (int i = 0; i < 4; i++) right.addView(sl[i]);
        showValues(p, sl);
        return body;
    }

    /** Index in the user presets of the highlighted one, or -1 (also when its values were changed from outside). */
    private static int userSel(MainActivity a, SharedPreferences p) {
        String n = p.getString(UI_PRESET, "");
        if (n.isEmpty() || p.getInt("profile", 0) != 4) return -1;
        JSONArray us = Profiles.userPresets(a);
        for (int i = 0; i < us.length(); i++) {
            JSONObject u = us.optJSONObject(i);
            if (u != null && n.equals(u.optString("name")) && same(u, p)) return i;
        }
        return -1;
    }

    private static boolean same(JSONObject u, SharedPreferences p) {
        return u.optInt("vivid") == p.getInt("vivid", 0) && u.optInt("contrast") == p.getInt("contrast", 0)
                && u.optInt("cbright") == p.getInt("cbright", 0)
                && u.optInt("ok_sat", Eink.OK_SAT) == p.getInt("ok_sat", Eink.OK_SAT)
                && u.optInt("black", 0) == p.getInt("level_black", 0);
    }

    /** Load user preset i into the Custom slot, apply it and show its values on all five sliders. */
    private static void loadUser(MainActivity a, SharedPreferences p, int i, Ui.Slider[] sl) {
        JSONObject u = Profiles.userPresets(a).optJSONObject(i);
        if (u == null) return;
        p.edit().putInt("vivid", u.optInt("vivid")).putInt("contrast", u.optInt("contrast"))
                .putInt("cbright", u.optInt("cbright")).putInt("ok_sat", u.optInt("ok_sat", Eink.OK_SAT))
                .putInt("level_black", u.optInt("black", 0)).putString(UI_PRESET, u.optString("name")).apply();
        Eink.selectProfile(a, 4);
        Profiles.apply(a, AppProfileService.currentPackage(), false);
        showValues(p, sl);
    }

    private static void savePreset(MainActivity a, SharedPreferences p, Ui.Slider[] sl, Runnable rebuild) {
        android.widget.EditText name = new android.widget.EditText(a);
        name.setHint("Preset name");
        new AlertDialog.Builder(a).setTitle("New color preset").setView(name)
                .setPositiveButton("Save", (d, w) -> {
                    String n = name.getText().toString().trim();
                    if (n.isEmpty()) return;
                    // the shown values are what is saved (Color boost and Darker text too)
                    p.edit().putInt("ok_sat", sl[3].bar.getProgress()).putInt("level_black", sl[4].bar.getProgress()).apply();
                    Profiles.saveUserPreset(a, n, sl[0].bar.getProgress(), sl[1].bar.getProgress(), sl[2].bar.getProgress(), 0);
                    JSONArray us = Profiles.userPresets(a);
                    for (int i = 0; i < us.length(); i++)
                        if (n.equals(us.optJSONObject(i).optString("name"))) loadUser(a, p, i, sl);
                    rebuild.run();
                    android.widget.Toast.makeText(a, "Saved \"" + n + "\"", android.widget.Toast.LENGTH_SHORT).show();
                })
                .setNegativeButton("Cancel", null).show();
    }

    private static void deletePreset(MainActivity a, SharedPreferences p, Runnable rebuild) {
        String name = p.getString(UI_PRESET, "");
        if (name.isEmpty()) return;
        int n = Profiles.presetUsers(a, name);
        new AlertDialog.Builder(a).setTitle("Delete \"" + name + "\"?")
                .setMessage("Apps that use it: " + n + (n > 0 ? ". They go back to the global colors." : "."))
                .setPositiveButton("Delete", (d, w) -> {
                    Profiles.removeUserPreset(a, name);
                    p.edit().remove(UI_PRESET).apply();               // profile stays 4 with the current values: Custom
                    rebuild.run();
                    android.widget.Toast.makeText(a, "Deleted \"" + name + "\"", android.widget.Toast.LENGTH_SHORT).show();
                })
                .setNegativeButton("Cancel", null).show();
    }

    /** Show the values in effect: a preset's own vivid / contrast / brightness (Custom: the saved slider values),
     *  and the global Color boost / Darker text (built-in presets do not define them). */
    private static void showValues(SharedPreferences p, Ui.Slider[] sl) {
        int[] v = Eink.PRESETS[Eink.clamp(p.getInt("profile", 0), 0, Eink.PRESETS.length - 1)];
        String[] keys = {"vivid", "contrast", "cbright"};
        for (int i = 0; i < 3; i++) sl[i].setValue(v[i + 1] >= 0 ? v[i + 1] : p.getInt(keys[i], 0));
        sl[3].setValue(p.getInt("ok_sat", Eink.OK_SAT));
        sl[4].setValue(p.getInt("level_black", 0));
    }
}
