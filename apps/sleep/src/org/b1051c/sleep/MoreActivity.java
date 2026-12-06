package org.b1051c.sleep;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.pm.PackageManager;
import android.os.Bundle;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/**
 * The less common settings, moved here as they were from the old single screen:
 *  - Shutdown: E-Ink Control draws the picture; the choice is Settings.Secure b1051c_shutdown_screen.
 *  - Power while asleep (0.2.0): Wi-Fi off after N minutes, power-off after N hours (Power).
 *  - Apps in the background (Restrict), Settings file (Backup).
 */
public class MoreActivity extends Activity {
    private static final String EINKCTL = "org.b1051c.einkctl";
    private static final String[] SHUTDOWN_VALUES = {"anim_bw", "logo_cream", "black", "off"};
    private static final String[] SHUTDOWN_LABELS = {"InKognito: color to black-and-white (animation)", "InKognito logo (color)",
            "Black", "Off (keep the last screen)"};
    private static final int[] WIFI_VALS = {0, 5, 15, 30, 60};
    private static final String[] WIFI_NAMES = {"Keep Wi-Fi on", "Off after 5 minutes", "Off after 15 minutes", "Off after 30 minutes", "Off after an hour"};
    private static final int[] OFF_VALS = {0, 6, 12, 24, 48, 72};
    private static final String[] OFF_NAMES = {"Never", "After 6 hours asleep", "After 12 hours asleep", "After a day asleep", "After 2 days asleep", "After 3 days asleep"};

    private static final int[] TIMEOUT_VALS = {30000, 60000, 120000, 300000, 600000, 1800000};
    private static final String[] TIMEOUT_NAMES = {"30 seconds", "1 minute", "2 minutes", "5 minutes", "10 minutes", "30 minutes"};

    private Prefs prefs;
    private Ink.Pal pal;
    private Ui.Card cTimeout, cShutdown, cWifi, cOff, cApps;
    private TextView powerLine;

    // No uiMode in the manifest configChanges: Android's Dark theme recreates the screen with the night palette.
    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        prefs = new Prefs(this);
        pal = Ink.pal(this);

        ScrollView sv = new ScrollView(this);
        sv.setBackgroundColor(pal.paper);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        int pad = Ui.dp(this, 18);
        root.setPadding(pad, pad, pad, pad);
        sv.setOnApplyWindowInsetsListener((v, ins) -> {
            android.graphics.Insets bars = ins.getInsets(android.view.WindowInsets.Type.systemBars()
                    | android.view.WindowInsets.Type.displayCutout());
            root.setPadding(pad + bars.left, pad + bars.top, pad + bars.right, pad + bars.bottom);
            return android.view.WindowInsets.CONSUMED;
        });
        sv.addView(root);
        setContentView(sv);

        root.addView(Ui.header(this, pal, "More", "‹ Back", this::finish, true));

        root.addView(Ui.label(this, pal, "When the tablet shuts down or sleeps"));
        cTimeout = Ui.card(this, pal, "Screen timeout", "", false, this::chooseTimeout);
        cShutdown = Ui.card(this, pal, "Shutdown", "", false, this::chooseShutdown);
        cWifi = Ui.card(this, pal, "Wi-Fi while asleep", "", false, this::chooseWifi);
        cOff = Ui.card(this, pal, "Power off", "", false, this::chooseOff);
        cApps = Ui.card(this, pal, "Apps in the background", "", false, this::chooseRestricted);
        root.addView(Ui.grid(this, 2, 10, 112, cTimeout, cShutdown, cWifi, cOff, cApps));

        root.addView(Ui.label(this, pal, "Settings file"));
        Ui.Card cExport = Ui.card(this, pal, "Export settings", "Save to a file", false, this::export);
        Ui.Card cImport = Ui.card(this, pal, "Import settings", "Replace from the file", false, this::importAsk);
        root.addView(Ui.row(this, 10, 84, cExport, cImport));

        root.addView(Ui.note(this, pal, "Screen timeout: how long the screen stays on without touch before the tablet sleeps. "
                + "Shutdown: drawn by E-Ink Control when the tablet shuts down or reboots; follows the Dark theme. "
                + "Wi-Fi comes back on at wake; a Wi-Fi you switched off yourself stays off. To power off, the screen wakes for a moment "
                + "with the light off so the shutdown picture reaches the panel; starting again takes a long press of the power button. "
                + "Apps on the background list still work as usual but do nothing while off screen (Android's \"Restricted\" level). "
                + "The settings file is " + Backup.exportFile(this) + "; a picked picture is not part of it."));
        powerLine = Ui.note(this, pal, "");
        root.addView(powerLine);

        refresh();
    }

    @Override
    protected void onResume() {
        super.onResume();
        refresh();
    }

    private void refresh() {
        cTimeout.setSubtitle(timeoutLabel(timeoutNow()));
        cShutdown.setSubtitle(SHUTDOWN_LABELS[shutdownIndex()]);
        cWifi.setSubtitle(WIFI_NAMES[indexOf(WIFI_VALS, prefs.wifiSleepMin(), 2)]);
        cOff.setSubtitle(OFF_NAMES[indexOf(OFF_VALS, prefs.powerOffHours(), 0)]);
        showRestricted();
        showPower();
    }

    private int shutdownIndex() {
        String cur = Secure.getString(this, Secure.SHUTDOWN);
        if ("logo_white".equals(cur)) cur = "logo_cream";
        int sel = 0;
        for (int i = 0; i < SHUTDOWN_VALUES.length; i++) if (SHUTDOWN_VALUES[i].equals(cur)) sel = i;
        return sel;
    }

    private void chooseShutdown() {
        Ui.choose(this, "Screen left on the panel after power-off / during a reboot", SHUTDOWN_LABELS, shutdownIndex(), pos -> {
            Secure.putString(this, Secure.SHUTDOWN, SHUTDOWN_VALUES[pos]);
            refresh();
        });
    }

    private int timeoutNow() { return Secure.getSystemInt(this, Secure.SCREEN_OFF, 60000); }

    private static String timeoutLabel(int ms) {
        for (int i = 0; i < TIMEOUT_VALS.length; i++) if (TIMEOUT_VALS[i] == ms) return TIMEOUT_NAMES[i];
        if (ms % 60000 == 0) return (ms / 60000) + " minutes";
        if (ms % 1000 == 0) return (ms / 1000) + " seconds";
        return ms + " ms";
    }

    private void chooseTimeout() {
        Ui.choose(this, "Screen timeout", TIMEOUT_NAMES, indexOf(TIMEOUT_VALS, timeoutNow(), -1), pos -> new Thread(() -> {
            Secure.putSystemInt(this, Secure.SCREEN_OFF, TIMEOUT_VALS[pos]);
            runOnUiThread(() -> { if (!isDestroyed()) refresh(); });
        }).start());
    }

    private void chooseWifi() {
        Ui.choose(this, "Wi-Fi while asleep", WIFI_NAMES, indexOf(WIFI_VALS, prefs.wifiSleepMin(), 2), pos -> {
            prefs.p.edit().putInt(Prefs.WIFI_SLEEP_MIN, WIFI_VALS[pos]).apply();
            refresh();
        });
    }

    private void chooseOff() {
        Ui.choose(this, "Power off", OFF_NAMES, indexOf(OFF_VALS, prefs.powerOffHours(), 0), pos -> {
            prefs.p.edit().putInt(Prefs.POWER_OFF_H, OFF_VALS[pos]).apply();
            refresh();
        });
    }

    private static int indexOf(int[] vals, int v, int def) {
        for (int i = 0; i < vals.length; i++) if (vals[i] == v) return i;
        return def;
    }

    private void showRestricted() {
        java.util.Set<String> l = Restrict.list(this);
        if (l.isEmpty()) { cApps.setSubtitle("None kept out"); return; }
        StringBuilder sb = new StringBuilder();
        android.content.pm.PackageManager pm = getPackageManager();
        boolean first = true;
        for (String p : l) {
            String label;
            try { label = String.valueOf(pm.getApplicationLabel(pm.getApplicationInfo(p, 0))); }
            catch (PackageManager.NameNotFoundException e) { label = p + " (not installed)"; }
            sb.append(first ? "" : ", ").append(label);
            first = false;
        }
        cApps.setSubtitle(sb.toString());
    }

    private void chooseRestricted() {
        java.util.List<Restrict.App> apps = Restrict.candidates(this);
        java.util.Set<String> cur = Restrict.list(this);
        String[] labels = new String[apps.size()];
        boolean[] on = new boolean[apps.size()];
        for (int i = 0; i < apps.size(); i++) { labels[i] = apps.get(i).label; on[i] = cur.contains(apps.get(i).pkg); }
        Ink.bodyWeight(new AlertDialog.Builder(this).setTitle("Keep out of the background")
                .setMultiChoiceItems(labels, on, (d, w, checked) -> on[w] = checked)
                .setPositiveButton("Save", (d, w) -> {
                    java.util.Set<String> now = new java.util.TreeSet<>();
                    for (String p : cur) {                          // apps not offered now (uninstalled) stay as they are
                        boolean offered = false;
                        for (Restrict.App a : apps) if (a.pkg.equals(p)) offered = true;
                        if (!offered) now.add(p);
                    }
                    for (int i = 0; i < apps.size(); i++) if (on[i]) now.add(apps.get(i).pkg);
                    new Thread(() -> {
                        String r = Restrict.save(this, now);
                        runOnUiThread(() -> {
                            if (isDestroyed()) return;
                            android.widget.Toast.makeText(this, r, android.widget.Toast.LENGTH_LONG).show();
                            showRestricted();
                            showPower();
                        });
                    }).start();
                })
                .setNegativeButton("Cancel", null).create()).show();
    }

    private void showPower() {
        String log = prefs.p.getString(Prefs.S_POWER_LOG, "");
        powerLine.setText((log.isEmpty() ? "Nothing done yet." : "Last actions:\n" + log)
                + (relayCode() >= 71 ? "" : "\nNeeds E-Ink Control 0.15.21 or newer (it tells this app when the screen goes off)."));
    }

    private long relayCode() {
        try { return getPackageManager().getPackageInfo(EINKCTL, 0).getLongVersionCode(); }
        catch (PackageManager.NameNotFoundException e) { return 0; }
    }

    private void export() {
        new Thread(() -> {
            String r = Backup.exportSettings(this);
            runOnUiThread(() -> android.widget.Toast.makeText(this, r, android.widget.Toast.LENGTH_LONG).show());
        }).start();
    }

    private void importAsk() {
        Ink.bodyWeight(new AlertDialog.Builder(this)
                .setMessage("Replace the Lock & Sleep settings with " + Backup.exportFile(this) + "?")
                .setPositiveButton("Import", (d, w) -> new Thread(() -> {
                    String r = Backup.importSettings(this);
                    runOnUiThread(() -> { android.widget.Toast.makeText(this, r, android.widget.Toast.LENGTH_LONG).show(); recreate(); });
                }).start())
                .setNegativeButton("Cancel", null).show());
    }
}
