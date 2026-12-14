package org.b1051c.einkctl;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Typeface;
import android.os.Bundle;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;

/** E-Ink Control: a shell (header, accessibility banner, tab row, one tab's content). Each tab is its own class. */
public class MainActivity extends Activity {
    static final String[] TAB_NAMES = {"Light", "Refresh", "Color", "Motion", "Apps", "System"};
    SharedPreferences p;
    private Ink.Pal pal;
    private LinearLayout root, content;
    private int tab;
    /** The Apps tab's cards by profile key, so returning from ProfileActivity refreshes their summaries in place. */
    final java.util.Map<String, Ui.Card> appCards = new java.util.HashMap<>();

    // No uiMode in the manifest configChanges: Android's Dark theme recreates the screen with the night palette.
    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        p = Eink.prefs(this);
        pal = Ink.pal(this);
        startForegroundService(new Intent(this, KeeperService.class));
        AppProfileService.recover(this, "settings screen");

        ScrollView sv = new ScrollView(this);
        sv.setBackgroundColor(pal.paper);
        root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        int pad = Ui.dp(this, 18);
        root.setPadding(pad, pad, pad, pad);
        // Android 15+ draws targetSdk 35 apps edge to edge: keep the content clear of the status bar and the taskbar
        sv.setOnApplyWindowInsetsListener((v, ins) -> {
            android.graphics.Insets bars = ins.getInsets(android.view.WindowInsets.Type.systemBars()
                    | android.view.WindowInsets.Type.displayCutout());
            root.setPadding(pad + bars.left, pad + bars.top, pad + bars.right, pad + bars.bottom);
            return android.view.WindowInsets.CONSUMED;
        });
        sv.addView(root);
        setContentView(sv);

        root.addView(Ui.header(this, pal, "E-Ink Control", null, null, false));

        // The accessibility service carries half the features (review 2026-10-21): show its state, offer the switch
        if (!AppProfileService.running()) {
            boolean enabled = AppProfileService.enabledInSettings(this);
            root.addView(Ui.note(this, pal, enabled
                    ? "The E-Ink Control accessibility service is enabled but not connected right now. It reconnects by itself within a few seconds, or after a reboot."
                    : "The E-Ink Control accessibility service is off. Per-app profiles, Fast while typing, the refresh button and the shutdown picture need it."));
            if (!enabled) root.addView(Ui.pillButton(this, pal, "Turn the accessibility service on", () -> {
                AppProfileService.enable(this);
                new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(() -> { if (!isDestroyed()) recreate(); }, 1500);
            }), Ui.lp(this, 52, 6));
        }

        tab = Eink.clamp(p.getInt("ui_tab", 0), 0, TAB_NAMES.length - 1);
        root.addView(Ui.tabs(this, pal, TAB_NAMES, tab, i -> {
            tab = i;
            p.edit().putInt("ui_tab", i).apply();
            showTab();
        }), Ui.lp(this, 0, 10));
        content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        root.addView(content, Ui.lp(this, 0, 10));
        live = this;
        showTab();
        if (dpiWant >= 0) showDpiDialog();                          // recreated mid-countdown
    }

    /** The tab's own screens ask for a rebuild after the preset lists changed. */
    void refreshTab() { showTab(); }

    /** Rebuild the content for the selected tab (state is read from the prefs again). */
    private void showTab() {
        content.removeAllViews();
        appCards.clear();
        View v;
        switch (tab) {
            case 0: v = TabLight.build(this, pal); break;
            case 1: v = TabRefresh.build(this, pal); break;
            case 2: v = TabColor.build(this, pal); break;
            case 3: v = TabMotion.build(this, pal); break;
            case 4: v = TabApps.build(this, pal); break;
            default: v = TabSystem.build(this, pal); break;
        }
        content.addView(v);
    }

    private boolean paused;

    @Override
    protected void onPause() {
        paused = true;
        super.onPause();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (paused && (tab == 0 || tab == 2) && content != null) showTab();   // the preset editor may have changed the lists
        paused = false;
        for (java.util.Map.Entry<String, Ui.Card> e : appCards.entrySet())
            e.getValue().setSubtitle(Profiles.summary(this, Profiles.get(this, e.getKey())));
    }

    int dpiCurrent = Eink.dpiDefault();
    SeekBar dpiBar;
    TextView dpiLabel;

    // The "keep?" countdown belongs to the process, not to this activity (review 2026-10-21): a Dark theme or Bold
    // switch recreates the activity (uiMode / fontWeight are not in configChanges) and the user can swipe it away, and
    // a dialog dismissed after that crashed the whole process (keeper and accessibility service included) before the
    // revert ran. Now a destroyed activity only drops its dialog, a recreated one shows it again with the time left,
    // and the revert always runs.
    private static final android.os.Handler dpiH = new android.os.Handler(android.os.Looper.getMainLooper());
    static int dpiWant = -1, dpiPrev, dpiLeft;          // dpiWant >= 0 while a countdown runs
    private static Runnable dpiTick;
    private static MainActivity live;                            // the activity on screen, null when there is none
    private AlertDialog dpiDialog;

    static String dpiText(int dpi) {
        return "DPI: " + dpi + (dpi == Eink.dpiDefault() ? "  (default)" : "  (default " + Eink.dpiDefault() + ")");
    }

    private static String dpiMessage() { return "Going back to " + dpiPrev + " dpi in " + dpiLeft + " s"; }

    /** Apply a density with a 15 s "keep?" countdown; anything but Keep restores the previous value. */
    void applyDpi(int want) {
        int prev = dpiWant >= 0 ? dpiPrev : dpiCurrent;          // a second choice mid-countdown still goes back to the original
        dpiCancel();
        if (want == prev) {
            if (dpiCurrent != prev) Eink.setDpi(prev);           // back to the original before Keep: a plain revert
            dpiCurrent = prev;
            if (dpiLabel != null) dpiLabel.setText(dpiText(prev));
            if (dpiBar != null) dpiBar.setProgress(prev / 10);
            return;
        }
        Eink.setDpi(want);
        dpiWant = want; dpiPrev = prev; dpiLeft = 15;
        dpiTick = new Runnable() {
            @Override public void run() {
                if (dpiWant < 0) return;
                if (--dpiLeft <= 0) { dpiRevert(); return; }
                MainActivity a = live;
                if (a != null && a.dpiDialog != null && a.dpiDialog.isShowing()) a.dpiDialog.setMessage(dpiMessage());
                dpiH.postDelayed(this, 1000);
            }
        };
        dpiH.postDelayed(dpiTick, 1000);
        showDpiDialog();
    }

    private void showDpiDialog() {
        dismissDpiDialog();
        dpiDialog = new AlertDialog.Builder(this)
                .setTitle("Keep " + dpiWant + " dpi?")
                .setMessage(dpiMessage())
                .setPositiveButton("Keep", (x, w) -> dpiKeep())
                .setNegativeButton("Go back", (x, w) -> dpiRevert())
                .setCancelable(false)
                .create();
        dpiDialog.show();
        Ink.bodyWeight(dpiDialog);                               // the countdown's setMessage keeps this TextView
    }

    private void dismissDpiDialog() {
        AlertDialog d = dpiDialog;
        dpiDialog = null;
        if (d == null || !d.isShowing()) return;
        try { d.dismiss(); } catch (RuntimeException ignored) {} // its window is already gone
    }

    /** Stop the countdown; the live activity's dialog goes with it. */
    private static void dpiCancel() {
        dpiWant = -1;
        if (dpiTick != null) dpiH.removeCallbacks(dpiTick);
        dpiTick = null;
        MainActivity a = live;
        if (a != null) a.dismissDpiDialog();
    }

    private static void dpiKeep() {
        int want = dpiWant;
        if (want < 0) return;
        dpiCancel();
        MainActivity a = live;
        if (a != null) { a.dpiCurrent = want; if (a.dpiLabel != null) a.dpiLabel.setText(dpiText(want)); }
    }

    private static void dpiRevert() {
        int prev = dpiPrev;
        dpiCancel();
        Eink.setDpi(prev);
        MainActivity a = live;
        if (a != null) { a.dpiCurrent = prev; if (a.dpiBar != null) a.dpiBar.setProgress(prev / 10); if (a.dpiLabel != null) a.dpiLabel.setText(dpiText(prev)); }
    }

    @Override
    protected void onDestroy() {
        dismissDpiDialog();                                      // the countdown itself keeps running (see applyDpi)
        if (live == this) live = null;
        super.onDestroy();
    }
}
