package org.b1051c.einkctl;

import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;

/** System tab: DPI, notification shade, Dark theme, Lock & Sleep / Setup / Export / Import, e-ink broadcasts, status. */
final class TabSystem {
    private TabSystem() {}

    static View build(MainActivity a, Ink.Pal k) {
        SharedPreferences p = a.p;
        LinearLayout[] col = new LinearLayout[2];
        LinearLayout body = Ui.twoCols(a, 0.5f, col);
        LinearLayout left = col[0], right = col[1];

        // ---- left: display density, notification shade ------------------------------------------------------
        left.addView(Ui.label(a, k, "Display density"));
        TextView dpiLabel = new TextView(a);
        dpiLabel.setTextSize(16);
        dpiLabel.setTextColor(k.ink);
        dpiLabel.setTypeface(Ink.font(a, 400));
        dpiLabel.setPadding(Ui.dp(a, 2), 0, 0, 0);
        dpiLabel.setText(MainActivity.dpiWant >= 0 ? MainActivity.dpiText(MainActivity.dpiWant) : "DPI: …");
        SeekBar dpiBar = new SeekBar(a);
        dpiBar.setMin(Eink.DPI_MIN / 10);
        dpiBar.setMax(Eink.DPI_MAX / 10);                            // steps of 10 dpi
        Ink.styleSeekBar(dpiBar, k, k.sliderCold);
        dpiBar.setEnabled(false);
        dpiBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            private boolean touching;
            private final Runnable apply = () -> a.applyDpi(dpiBar.getProgress() * 10);
            @Override public void onProgressChanged(SeekBar s, int v, boolean user) {
                if (user) dpiLabel.setText("DPI: " + v * 10 + "  (release to apply)");
                if (user && !touching) { s.removeCallbacks(apply); s.postDelayed(apply, 600); }   // keyboard / TalkBack
            }
            @Override public void onStartTrackingTouch(SeekBar s) { touching = true; s.removeCallbacks(apply); }
            @Override public void onStopTrackingTouch(SeekBar s) { touching = false; apply.run(); }
        });
        a.dpiLabel = dpiLabel;
        a.dpiBar = dpiBar;
        left.addView(dpiLabel);
        left.addView(dpiBar);
        left.addView(Ui.pillButton(a, k, "Reset to " + Eink.dpiDefault() + " dpi", () -> a.applyDpi(Eink.dpiDefault())), Ui.lp(a, 52, 4));
        left.addView(Ui.note(a, k, "Applies to all apps. Asks to keep the change, else goes back after 15 s."));
        new Thread(() -> {
            int dpiNow = Eink.currentDpi();
            a.runOnUiThread(() -> {
                a.dpiCurrent = dpiNow > 0 ? dpiNow : Eink.dpiDefault();
                if (MainActivity.dpiWant < 0) dpiLabel.setText(MainActivity.dpiText(a.dpiCurrent));
                dpiBar.setProgress(Math.round(a.dpiCurrent / 10f));
                dpiBar.setEnabled(true);
            });
        }).start();

        // Notification shade (E-Ink SystemUI plugin). The forced "E-ink light" / "E-ink dark" choices (1 / 2) are off
        // the screen (2026-10-20: Android's Dark theme is the one master switch); the key still takes them over adb.
        left.addView(Ui.label(a, k, "Notification shade"));
        String[] shadeNames = {"E-ink", "Android"};
        String[] shadeSubs = {"Follows theme", null};
        int[] shadeVals = {0, -1};
        int curShade = Eink.secureInt(a, "b1051c_shade_theme", 0);
        int shadeSel = -1;
        for (int i = 0; i < shadeVals.length; i++) if (shadeVals[i] == curShade) shadeSel = i;
        left.addView(Ui.choices(a, k, shadeNames, shadeSubs, shadeSel, 2, 64,
                i -> Eink.putSecure(a, "b1051c_shade_theme", shadeVals[i])));
        // the plugin's default outline: 2.5 dp with the InKognito colors, 1.5 dp plain
        boolean inkShade = Eink.secureInt(a, "b1051c_shade_palette", 1) != 0;
        int strokeNow = Eink.secureInt(a, "b1051c_shade_stroke", -1);
        if (strokeNow <= 0) strokeNow = inkShade ? 25 : 15;
        left.addView(Ui.chip(a, k, "InKognito colors", inkShade,
                v -> Eink.putSecure(a, "b1051c_shade_palette", v ? 1 : 0)), Ui.lp(a, 52, 8));
        TextView strokeLabel = new TextView(a);
        strokeLabel.setText("Outline width: " + strokeNow / 10f + " dp");
        strokeLabel.setTextSize(16);
        strokeLabel.setTextColor(k.ink);
        strokeLabel.setTypeface(Ink.font(a, 400));
        strokeLabel.setPadding(Ui.dp(a, 2), Ui.dp(a, 6), 0, 0);
        SeekBar stroke = new SeekBar(a);
        stroke.setMin(5);
        stroke.setMax(40);
        stroke.setProgress(strokeNow);
        Ink.styleSeekBar(stroke, k, k.sliderCold);
        stroke.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            private boolean touching;
            private final Runnable apply = () -> Eink.putSecure(a, "b1051c_shade_stroke", stroke.getProgress());
            @Override public void onProgressChanged(SeekBar s, int v, boolean user) {
                strokeLabel.setText("Outline width: " + v / 10f + " dp");
                if (user && !touching) { s.removeCallbacks(apply); s.postDelayed(apply, 400); }   // keyboard / TalkBack
            }
            @Override public void onStartTrackingTouch(SeekBar s) { touching = true; s.removeCallbacks(apply); }
            @Override public void onStopTrackingTouch(SeekBar s) { touching = false; apply.run(); }
        });
        left.addView(strokeLabel);
        left.addView(stroke);
        if (curShade == 1 || curShade == 2) left.addView(Ui.note(a, k, "The shade is forced "
                + (curShade == 1 ? "light" : "dark") + " (set over adb). Choose an option to follow Dark theme again."));

        // ---- right: Dark theme, actions, broadcasts, status -------------------------------------------------
        right.addView(Ui.label(a, k, "Follow Dark theme"));
        right.addView(Ui.grid(a, 2, 10, 52,
                Ui.chip(a, k, "Wallpaper", p.getBoolean(ThemeSync.K_WALLPAPER, true), v -> {
                    p.edit().putBoolean(ThemeSync.K_WALLPAPER, v).apply();
                    if (v) ThemeSync.followOn(a, true);
                }),
                Ui.chip(a, k, "Keyboard", p.getBoolean(ThemeSync.K_KEYBOARD, true), v -> {
                    p.edit().putBoolean(ThemeSync.K_KEYBOARD, v).apply();
                    if (v) ThemeSync.followOn(a, false);
                })));
        right.addView(Ui.pillButton(a, k, "Re-apply the theme now", () -> ThemeSync.request(a, "button", true)), Ui.lp(a, 52, 8));

        right.addView(Ui.label(a, k, "Tools"));
        // Lock screen, sleep picture and shutdown picture live in the Lock & Sleep app
        Intent sleepApp = a.getPackageManager().getLaunchIntentForPackage(SleepRelay.PKG);
        TextView setup = Ui.pillButton(a, k, "Setup", () -> a.startActivity(new Intent(a, SetupActivity.class)));
        TextView lockSleep = sleepApp != null ? Ui.pillButton(a, k, "Lock & Sleep", () -> a.startActivity(sleepApp)) : null;
        TextView export = Ui.pillButton(a, k, "Export settings", () -> new Thread(() -> {
            String r = Eink.exportSettings(a);
            a.runOnUiThread(() -> android.widget.Toast.makeText(a, r, android.widget.Toast.LENGTH_LONG).show());
        }).start());
        TextView imp = Ui.pillButton(a, k, "Import settings", () -> Ink.bodyWeight(new AlertDialog.Builder(a)
                .setMessage("Replace all E-Ink Control settings with " + Eink.exportFile(a) + "?")
                .setPositiveButton("Import", (d, w) -> new Thread(() -> {
                    String r = Eink.importSettings(a);
                    a.runOnUiThread(() -> { android.widget.Toast.makeText(a, r, android.widget.Toast.LENGTH_LONG).show(); a.recreate(); });
                }).start())
                .setNegativeButton("Cancel", null).show()));
        right.addView(lockSleep != null ? Ui.grid(a, 2, 10, 52, lockSleep, setup, export, imp)
                : Ui.grid(a, 2, 10, 52, setup, export, imp));
        right.addView(Ui.toggleCard(a, k, "Refresh requests from apps", "Tasker and e-ink apps can refresh the screen",
                p.getBoolean("compat_broadcasts", true),
                v -> p.edit().putBoolean("compat_broadcasts", v).apply()), Ui.lp(a, 0, 10));

        TextView status = Ui.note(a, k, "…");
        right.addView(status);
        right.addView(Ui.note(a, k, "Shutdown picture: " + ShutdownScreen.LABELS[ShutdownScreen.index(a)] + " (set in Lock & Sleep)."));
        new Thread(() -> {
            boolean dsu = Eink.runningDsu();
            String txt = (dsu ? "Running: stock (dynamic system)" : "Running: Android 16 (TrebleDroid)");
            a.runOnUiThread(() -> status.setText(txt));
        }).start();
        return body;
    }
}
