package org.b1051c.sleep;

import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Lock & Sleep (0.3.1): one page, two columns. Left: a live preview of the lock picture. Right: Lock picture
 * (InKognito or Android's lock screen), Picture (badge, my picture, folder, book cover), Fill, Show. The rest
 * (shutdown picture, power while asleep, background apps, settings file) is on MoreActivity.
 *  - InKognito: Renderer draws the panel's raw frame (date, battery, time of sleep over the picture); the page is also
 *    Android's lock wallpaper. Android's lock screen: the frame is a drawn replica (wallpaper + date + battery).
 *  - The SystemUI plugin reads Settings.Secure b1051c_lock_style (1 InKognito, 0 Android) and b1051c_lock_battery.
 */
public class MainActivity extends Activity {
    private static final int REQ_PICK = 11, REQ_PERM = 12, REQ_FOLDER = 13;
    private static final String EINKCTL = "org.b1051c.einkctl";

    private Prefs prefs;
    private Ink.Pal pal;
    private LinearLayout root;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final ExecutorService previewExec = Executors.newSingleThreadExecutor(r -> new Thread(r, "sleep-preview"));
    private final Runnable previewRun = this::drawPreview;
    private ImageView previewView;
    private Bitmap previewBitmap;
    private volatile int previewGen;

    private Ui.Card cInk, cAndroid, cBadge, cMine, cFolder, cCover, cFit, cFill, chipTime, cNotifShow, cNotifHide;
    private View pictureGroup, fillGroup;
    private TextView context, hint, status;
    private LinearLayout buttons, leftCol, rightCol, extras;
    private TextView btnA, btnB;
    private Runnable actA, actB;

    // No uiMode in the manifest configChanges: Android's Dark theme recreates the screen with the night palette.
    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        Prefs.migrate(this);
        prefs = new Prefs(this);
        pal = Ink.pal(this);
        Secure.applyClockForStyle(this, prefs, Renderer.lockStyle(this));

        ScrollView sv = new ScrollView(this);
        sv.setBackgroundColor(pal.paper);
        root = new LinearLayout(this);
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

        root.addView(Ui.header(this, pal, "Lock & Sleep", "More", () -> startActivity(new Intent(this, MoreActivity.class)), false));

        LinearLayout body = new LinearLayout(this);
        body.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        bp.topMargin = Ui.dp(this, 10);
        root.addView(body, bp);

        // ---- left: the live preview ----------------------------------------------------------------------------
        LinearLayout left = new LinearLayout(this);
        left.setOrientation(LinearLayout.VERTICAL);
        Ui.AspectBox box = new Ui.AspectBox(this);
        box.setBackground(Ink.shape(this, pal.card, 6, pal.line));
        int fp = Ui.dp(this, 4);
        box.setPadding(fp, fp, fp, fp);
        previewView = new ImageView(this);
        previewView.setScaleType(ImageView.ScaleType.FIT_CENTER);
        box.addView(previewView, new android.widget.FrameLayout.LayoutParams(-1, -1));
        left.addView(box, new LinearLayout.LayoutParams(-1, -2));
        leftCol = left;
        LinearLayout.LayoutParams ll = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 0.45f);
        ll.rightMargin = Ui.dp(this, 18);
        body.addView(left, ll);

        // ---- right: the choices ------------------------------------------------------------------------------------
        LinearLayout right = new LinearLayout(this);
        right.setOrientation(LinearLayout.VERTICAL);
        body.addView(right, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 0.55f));
        rightCol = right;

        right.addView(Ui.label(this, pal, "Lock picture"));
        cInk = Ui.card(this, pal, "InKognito", "Your picture, date, time", false, () -> setStyle(1));
        cAndroid = Ui.card(this, pal, "Android's lock screen", "Wallpaper and date", false, () -> setStyle(0));
        right.addView(Ui.row(this, 10, 120, cInk, cAndroid));

        LinearLayout pg = new LinearLayout(this);
        pg.setOrientation(LinearLayout.VERTICAL);
        pictureGroup = pg;
        right.addView(pg);
        pg.addView(Ui.label(this, pal, "Picture"));
        cBadge = Ui.card(this, pal, "Badge", "Built in", false, () -> setMode(Prefs.MODE_PICTURE, Prefs.SRC_BUILTIN));
        cMine = Ui.card(this, pal, "My picture", "From a file", false, () -> {
            if (prefs.file().isEmpty()) pick(); else setMode(Prefs.MODE_PICTURE, Prefs.SRC_FILE);
        });
        cFolder = Ui.card(this, pal, "Folder", "One per wake", false, () -> setMode(Prefs.MODE_FOLDER, null));
        cFolder.setOnLongClickListener(v -> { useFolder(Prefs.FOLDER_DEFAULT); return true; });
        cCover = Ui.card(this, pal, "Book cover", "From KOReader", false, () -> setMode(Prefs.MODE_COVER, null));
        pg.addView(Ui.grid(this, 2, 10, 96, cBadge, cMine, cFolder, cCover));
        context = Ui.note(this, pal, "…");
        pg.addView(context);
        hint = Ui.note(this, pal, "");
        hint.setTextSize(13);
        pg.addView(hint);
        btnA = Ui.pillButton(this, pal, "", () -> { if (actA != null) actA.run(); });
        btnB = Ui.pillButton(this, pal, "", () -> { if (actB != null) actB.run(); });
        for (TextView t : new TextView[] {btnA, btnB}) {
            t.setSingleLine(true);
            t.setTextSize(15);
            t.setPadding(Ui.dp(this, 8), 0, Ui.dp(this, 8), 0);
        }
        buttons = Ui.row(this, 10, 52, btnA, btnB);
        LinearLayout.LayoutParams bl = new LinearLayout.LayoutParams(-1, -2);
        bl.topMargin = Ui.dp(this, 8);
        pg.addView(buttons, bl);

        LinearLayout fg = new LinearLayout(this);
        fg.setOrientation(LinearLayout.VERTICAL);
        fillGroup = fg;
        right.addView(fg);
        fg.addView(Ui.label(this, pal, "Fill"));
        cFit = Ui.card(this, pal, "Fit", "Whole picture", false, () -> setScale(Prefs.SCALE_FIT));
        cFill = Ui.card(this, pal, "Fill", "Crop to the page", false, () -> setScale(Prefs.SCALE_FILL));
        fg.addView(Ui.row(this, 10, 104, cFit, cFill));

        // Show + Notifications sit under the preview (left); in Android style, where the right column is short, they move
        // to the right column (refreshAll).
        extras = new LinearLayout(this);
        extras.setOrientation(LinearLayout.VERTICAL);
        extras.addView(Ui.label(this, pal, "Show"));
        Ui.Card chipDate = Ui.chip(this, pal, "Date", prefs.showDate(), v -> { prefs.p.edit().putBoolean(Prefs.SHOW_DATE, v).apply(); rerender(); });
        Ui.Card chipBattery = Ui.chip(this, pal, "Battery", prefs.showBattery(), v -> {
            prefs.p.edit().putBoolean(Prefs.SHOW_BATTERY, v).apply();
            Secure.putInt(this, Secure.LOCK_BATTERY, v ? 1 : 0);   // one toggle for the panel frame and the live lock screen
            rerender();
        });
        chipTime = Ui.chip(this, pal, "Time", prefs.showTime(), v -> { prefs.p.edit().putBoolean(Prefs.SHOW_TIME, v).apply(); rerender(); });
        for (Ui.Card ch : new Ui.Card[] {chipDate, chipBattery, chipTime}) ch.setPadding(Ui.dp(this, 4), Ui.dp(this, 8), Ui.dp(this, 4), Ui.dp(this, 8));
        extras.addView(Ui.row(this, 8, 50, chipDate, chipBattery, chipTime));

        extras.addView(Ui.label(this, pal, "Notifications"));
        cNotifShow = Ui.card(this, pal, "Show", null, false, () -> setNotifs(1));
        cNotifHide = Ui.card(this, pal, "Hide", null, false, () -> setNotifs(0));
        extras.addView(Ui.row(this, 10, 52, cNotifShow, cNotifHide));
        TextView notifHint = Ui.note(this, pal, "On the lock screen after waking. The sleeping panel never shows them.");
        notifHint.setTextSize(13);
        extras.addView(notifHint);
        leftCol.addView(extras);

        status = Ui.note(this, pal, "…");
        status.setTextSize(13);
        LinearLayout.LayoutParams sl = new LinearLayout.LayoutParams(-1, -2);
        sl.topMargin = Ui.dp(this, 10);
        root.addView(status, sl);

        refreshAll();
    }

    @Override
    protected void onResume() {
        super.onResume();
        refreshAll();
        showStatus();
        schedulePreview();
    }

    @Override
    protected void onDestroy() {
        ui.removeCallbacksAndMessages(null);
        previewGen++;
        previewExec.shutdown();
        super.onDestroy();
    }

    private boolean androidStyle() { return Renderer.lockStyle(this) == 0; }

    private void setNotifs(int v) {
        Secure.putInt(this, Secure.LOCK_NOTIFS, v);
        cNotifShow.set(v == 1);
        cNotifHide.set(v == 0);
    }

    private void setStyle(int style) {
        Secure.putInt(this, Secure.LOCK_STYLE, style);
        Secure.applyClockForStyle(this, prefs, style);
        refreshAll();
        rerender();
    }

    private void setMode(String mode, String source) {
        android.content.SharedPreferences.Editor e = prefs.p.edit().putString(Prefs.MODE, mode);
        if (source != null) e.putString(Prefs.SOURCE, source);
        e.apply();
        refreshAll();
        rerender();
    }

    private void setScale(String s) {
        prefs.p.edit().putString(Prefs.SCALE, s).apply();
        refreshAll();
        rerender();
    }

    private void rerender() {
        Renderer.request(this, "settings");
        schedulePreview();
        ui.postDelayed(() -> { if (!isDestroyed()) showStatus(); }, 2500);
    }

    /** Selection, visibility and the context line from the current settings. */
    private void refreshAll() {
        boolean droid = androidStyle();
        cInk.set(!droid);
        cAndroid.set(droid);
        pictureGroup.setVisibility(droid ? View.GONE : View.VISIBLE);
        fillGroup.setVisibility(droid ? View.GONE : View.VISIBLE);
        chipTime.setVisibility(droid ? View.GONE : View.VISIBLE);
        LinearLayout home = droid ? rightCol : leftCol;
        if (extras.getParent() != home) {
            ((android.view.ViewGroup) extras.getParent()).removeView(extras);
            home.addView(extras);
        }
        String mode = prefs.mode();
        boolean file = Prefs.SRC_FILE.equals(prefs.source());
        cBadge.set(Prefs.MODE_PICTURE.equals(mode) && !file);
        cMine.set(Prefs.MODE_PICTURE.equals(mode) && file);
        cFolder.set(Prefs.MODE_FOLDER.equals(mode));
        cCover.set(Prefs.MODE_COVER.equals(mode));
        cFit.set(Prefs.SCALE_FIT.equals(prefs.scale()));
        cFill.set(Prefs.SCALE_FILL.equals(prefs.scale()));
        boolean notifs = Secure.getInt(this, Secure.LOCK_NOTIFS, 1) != 0;
        cNotifShow.set(notifs);
        cNotifHide.set(!notifs);
        showContext();
    }

    private void buttons(String a, Runnable ra, String b, Runnable rb) {
        actA = ra;
        actB = rb;
        btnA.setText(a == null ? "" : a);
        btnB.setText(b == null ? "" : b);
        btnA.setVisibility(a == null ? View.GONE : View.VISIBLE);
        btnB.setVisibility(b == null ? View.GONE : View.VISIBLE);
        buttons.setVisibility(a == null && b == null ? View.GONE : View.VISIBLE);
    }

    private void showContext() {
        String mode = prefs.mode();
        hint.setVisibility(View.GONE);
        if (Prefs.MODE_FOLDER.equals(mode)) {
            boolean granted = checkSelfPermission(android.Manifest.permission.READ_MEDIA_IMAGES) == PackageManager.PERMISSION_GRANTED;
            int n = Pictures.folderPictures(prefs.folder()).size();
            String last = prefs.p.getString(Prefs.S_FOLDER_LAST, "");
            context.setText(prefs.folder() + "\n" + n + (n == 1 ? " picture" : " pictures") + ", the next one on each wake."
                    + (last.isEmpty() ? "" : " Now: " + last)
                    + (granted ? "" : " Photo access is off: shared folders may look empty."));
            if (!prefs.folder().equals(Prefs.FOLDER_DEFAULT)) {
                hint.setText("Long-press Folder to go back to the default folder.");
                hint.setVisibility(View.VISIBLE);
            }
            buttons("Choose folder…", this::pickFolder,
                    granted ? "Next picture" : "Allow photo access",
                    granted ? () -> { Renderer.request(this, "next-button", true); schedulePreviewSoon(); }
                            : () -> requestPermissions(new String[]{android.Manifest.permission.READ_MEDIA_IMAGES}, REQ_PERM));
        } else if (Prefs.MODE_COVER.equals(mode)) {
            String title = prefs.p.getString(Prefs.S_COVER_TITLE, "");
            long at = prefs.p.getLong(Prefs.S_COVER_AT, 0);
            context.setText(Cover.file(this).isFile()
                    ? "Cover: " + (title.isEmpty() ? "(no title)" : title) + ", " + android.text.format.DateUtils.getRelativeTimeSpanString(at) + "."
                    : "No cover yet: open a book in KOReader. Until then the badge is shown.");
            buttons(null, null, null, null);
        } else if (Prefs.SRC_FILE.equals(prefs.source())) {
            context.setText(prefs.file().isEmpty() ? "No picture picked yet." : "Picture: " + prefs.file());
            buttons("Pick an image…", this::pick, null, null);
        } else {
            context.setText("The InKognito badge: cream, or black in the Dark theme.");
            buttons(null, null, null, null);
        }
    }

    private void schedulePreviewSoon() { ui.postDelayed(() -> { if (!isDestroyed()) { showContext(); schedulePreview(); } }, 1500); }

    /** Debounced: ~300 ms after the last change, drawn on a background thread. */
    private void schedulePreview() {
        ui.removeCallbacks(previewRun);
        ui.postDelayed(previewRun, 300);
    }

    private void drawPreview() {
        if (isDestroyed()) return;
        int gen = ++previewGen;
        try {
            previewExec.execute(() -> {
                Bitmap b;
                try { b = Renderer.preview(this, 0.55f); }
                catch (Throwable t) { b = null; android.util.Log.w(Renderer.TAG, "preview", t); }
                Bitmap bm = b;
                runOnUiThread(() -> {
                    if (bm == null) return;
                    if (isDestroyed() || gen != previewGen) { bm.recycle(); return; }
                    Bitmap old = previewBitmap;
                    previewBitmap = bm;
                    previewView.setImageBitmap(bm);
                    if (old != null) previewView.postDelayed(old::recycle, 2000);   // not while the old frame may still draw
                });
            });
        } catch (java.util.concurrent.RejectedExecutionException ignored) {}
    }

    private void showStatus() {
        StringBuilder s = new StringBuilder();
        int seq = prefs.p.getInt(Prefs.S_STANDBY, 0);
        long at = prefs.p.getLong(Prefs.S_RENDERED_AT, 0);
        String err = prefs.p.getString(Prefs.S_LAST_ERROR, "");
        if (seq <= 0 || at == 0) s.append("Not rendered yet.");
        else s.append("Frame #").append(seq).append(", ").append(android.text.format.DateUtils.getRelativeTimeSpanString(at)).append(".");
        if (!err.isEmpty()) s.append("  Last error: ").append(err);
        String clock = prefs.p.getString(Prefs.S_CLOCK, "");
        if (clock.startsWith("needs")) s.append("  Time: ").append(clock).append(".");
        String relay = relay();
        if (!relay.isEmpty()) s.append("  ").append(relay);
        status.setText(s);
    }

    /** E-Ink Control 0.15.11 (build 61) relays wake, battery, date and theme changes; "" when all is well. */
    private String relay() {
        try {
            android.content.pm.PackageInfo pi = getPackageManager().getPackageInfo(EINKCTL, 0);
            return pi.getLongVersionCode() >= 61 ? "" : "E-Ink Control " + pi.versionName + " is too old (0.15.11+ needed).";
        } catch (PackageManager.NameNotFoundException e) {
            return "E-Ink Control is missing: the picture only updates when this app runs.";
        }
    }

    private void pick() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("image/*");
        try { startActivityForResult(i, REQ_PICK); }
        catch (android.content.ActivityNotFoundException e) {
            android.widget.Toast.makeText(this, "No file picker on this system", android.widget.Toast.LENGTH_LONG).show();
        }
    }

    /** Android's own folder picker, opened at the current folder. */
    private void pickFolder() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        android.net.Uri start = Pictures.pathToDocument(prefs.folder());
        if (start != null) i.putExtra(android.provider.DocumentsContract.EXTRA_INITIAL_URI, start);
        try { startActivityForResult(i, REQ_FOLDER); }
        catch (android.content.ActivityNotFoundException e) {
            android.widget.Toast.makeText(this, "No folder picker on this system", android.widget.Toast.LENGTH_LONG).show();
        }
    }

    private void useFolder(String f) {
        prefs.p.edit().putString(Prefs.FOLDER, f).putString(Prefs.MODE, Prefs.MODE_FOLDER).putInt(Prefs.S_FOLDER_INDEX, 0).apply();
        refreshAll();
        rerender();
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req == REQ_FOLDER) {
            if (res != RESULT_OK || data == null || data.getData() == null) return;
            String path = Pictures.treePath(data.getData());
            if (path == null) {
                android.widget.Toast.makeText(this, "Pick a folder on the tablet or the SD card", android.widget.Toast.LENGTH_LONG).show();
                return;
            }
            useFolder(path);
            return;
        }
        if (req != REQ_PICK || res != RESULT_OK || data == null || data.getData() == null) { refreshAll(); return; }
        android.net.Uri uri = data.getData();
        new Thread(() -> {
            String msg = null;
            try {
                String name = Pictures.importUri(this, uri);
                prefs.p.edit().putString(Prefs.MODE, Prefs.MODE_PICTURE).putString(Prefs.SOURCE, Prefs.SRC_FILE).putString(Prefs.FILE, name).apply();
                Renderer.request(this, "picked");
            } catch (Exception e) {
                msg = "Could not read the picture: " + e.getMessage();
            }
            String m = msg;
            runOnUiThread(() -> {
                if (isDestroyed()) return;
                refreshAll();
                if (m != null) android.widget.Toast.makeText(this, m, android.widget.Toast.LENGTH_LONG).show();
                schedulePreview();
                ui.postDelayed(() -> { if (!isDestroyed()) showStatus(); }, 2500);
            });
        }).start();
    }

    @Override
    public void onRequestPermissionsResult(int req, String[] perms, int[] results) {
        super.onRequestPermissionsResult(req, perms, results);
        if (req == REQ_PERM) { refreshAll(); rerender(); }
    }
}
