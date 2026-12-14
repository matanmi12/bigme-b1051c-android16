package org.b1051c.einkctl;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.SharedPreferences;
import android.os.Bundle;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.util.ArrayList;
import java.util.List;

/**
 * The preset manager for one kind (EXTRA_KIND = Presets.LIGHT or Presets.COLOR): a list of every preset (predefined ones
 * first, then the user's own in creation order) and an editor for one preset. Every change is stored at once. While the
 * edited preset is the active one, the new values are applied live (the front light itself; for colors the same apply
 * path as selecting it, with the test sample on screen).
 * Predefined presets: every value can be changed ("edited" is shown), "Reset to default" drops the changes; they cannot
 * be renamed or deleted. Own presets: rename, "New from this", delete (with a confirm).
 */
public class PresetsActivity extends Activity {
    static final String EXTRA_KIND = "kind";

    private int kind;
    private Ink.Pal pal;
    private LinearLayout root, body;
    private String editing;                // preset id, null = the list
    private int[] cur;                     // the editor's values
    private SharedPreferences scratch;     // the Slider keeps its value in a prefs file; this one is private to the editor
    private TextView status, resetBtn;

    // No uiMode in the manifest configChanges (as ProfileActivity): Android's Dark theme recreates the screen.
    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        kind = getIntent().getIntExtra(EXTRA_KIND, Presets.COLOR) == Presets.LIGHT ? Presets.LIGHT : Presets.COLOR;
        pal = Ink.pal(this);
        scratch = getSharedPreferences("preset_edit", MODE_PRIVATE);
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
        if (b != null) editing = b.getString("editing");
        show();
    }

    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        if (editing != null) out.putString("editing", editing);
    }

    @Override
    public void onBackPressed() { back(); }

    private void back() {
        if (editing != null) { editing = null; show(); } else finish();
    }

    private String kindName() { return kind == Presets.LIGHT ? "Light" : "Color"; }

    private void show() {
        root.removeAllViews();
        Presets.Profile pr = editing == null ? null : Presets.find(this, kind, editing);
        if (editing != null && (pr == null || pr.slot())) { editing = null; pr = null; }
        String title = pr == null ? kindName() + " presets" : pr.name + (pr.modified ? " (edited)" : "");
        root.addView(Ui.header(this, pal, title, "‹ Back", this::back, true));
        body = new LinearLayout(this);
        body.setOrientation(LinearLayout.VERTICAL);
        root.addView(body, Ui.lp(this, 0, 6));
        if (pr == null) list(); else editor(pr);
    }

    // ---- the list -----------------------------------------------------------------------------------
    private void list() {
        List<Presets.Profile> ps = Presets.list(this, kind);
        String sel = Presets.selected(this, kind);
        List<View> cards = new ArrayList<>();
        for (Presets.Profile p : ps) {
            if (p.slot()) continue;                                  // the Manual slot is the sliders: nothing to edit
            Ui.Card c = Ui.card(this, pal, p.name, Presets.sub(p, true), p.id.equals(sel), () -> { editing = p.id; show(); });
            c.subLines(2);
            c.wrapTitle();
            cards.add(c);
        }
        body.addView(Ui.grid(this, 3, 10, 84, false, cards.toArray(new View[0])));
        body.addView(Ui.note(this, pal, "Tap a preset to change its values. The highlighted preset is the active one. "
                + "Changed predefined presets show \"edited\" and can be reset. New preset starts from the active preset."));
        body.addView(Ui.pillButton(this, pal, "New preset", () -> {
            Presets.Profile base = Presets.current(this, kind);
            int[] v = base.slot() ? Presets.fromSliders(this, kind) : base.v;
            TabLight.askName(this, "New " + kindName().toLowerCase() + " preset", "", n -> {
                editing = Presets.create(this, kind, n, v);
                show();
            });
        }), Ui.lp(this, 52, 10));
    }

    // ---- the editor ---------------------------------------------------------------------------------
    private void editor(Presets.Profile pr) {
        cur = pr.v.clone();
        LinearLayout[] col = new LinearLayout[2];
        LinearLayout two = Ui.twoCols(this, 0.4f, col);
        body.addView(two);
        LinearLayout l = col[0], r = col[1];

        if (kind == Presets.COLOR) l.addView(Ui.sample(this, pal, false));   // the same test card as the Color tab
        status = Ui.note(this, pal, "");
        l.addView(status);
        l.addView(Ui.pillButton(this, pal, "Use now", () -> {
            if (kind == Presets.LIGHT) Eink.selectLight(this, pr.id); else Eink.selectProfile(this, pr.id);
            android.widget.Toast.makeText(this, "\"" + pr.name + "\" is active", android.widget.Toast.LENGTH_SHORT).show();
        }), Ui.lp(this, 52, 8));
        l.addView(Ui.pillButton(this, pal, "New from this", () ->
                TabLight.askName(this, "New preset from \"" + pr.name + "\"", "", n -> {
                    editing = Presets.create(this, kind, n, cur);
                    show();
                })), Ui.lp(this, 52, 8));
        if (pr.predefined) {
            resetBtn = Ui.pillButton(this, pal, "Reset to default", () -> {
                Presets.reset(this, kind, pr.id);
                if (pr.id.equals(Presets.selected(this, kind))) liveApply();
                show();
            });
            l.addView(resetBtn, Ui.lp(this, 52, 8));
        } else {
            resetBtn = null;
            l.addView(Ui.pillButton(this, pal, "Rename", () ->
                    TabLight.askName(this, "Rename preset", pr.name, n -> {
                        Presets.rename(this, kind, pr.id, n);
                        show();
                    })), Ui.lp(this, 52, 8));
            l.addView(Ui.pillButton(this, pal, "Delete", () -> confirmDelete(pr)), Ui.lp(this, 52, 8));
        }
        updateStatus(pr);

        if (kind == Presets.LIGHT) lightFields(r); else colorFields(r, pr);
    }

    private void confirmDelete(Presets.Profile pr) {
        int n = kind == Presets.COLOR ? Presets.appUsers(this, pr.id) : 0;
        boolean active = pr.id.equals(Presets.selected(this, kind));
        String msg = (active ? "It is the active preset: Manual keeps the same values. " : "")
                + (n > 0 ? n + (n == 1 ? " app uses" : " apps use") + " it and will use the global colors." : (active ? "" : "No app uses it."));
        new AlertDialog.Builder(this).setTitle("Delete \"" + pr.name + "\"?").setMessage(msg.trim())
                .setPositiveButton("Delete", (d, w) -> {
                    String done = Presets.delete(this, kind, pr.id);
                    android.widget.Toast.makeText(this, done, android.widget.Toast.LENGTH_LONG).show();
                    editing = null;
                    show();
                })
                .setNegativeButton("Cancel", null).show();
    }

    /** A slider that edits cur[idx]; its value lives in the private scratch prefs, not in the app's settings. */
    private Ui.Slider slider(String label, String key, int min, int max, int init, int fill, int idx) {
        scratch.edit().putInt(key, init).commit();
        return Ui.slider(this, pal, scratch, label, key, min, max, init, fill, v -> { cur[idx] = v; changed(); });
    }

    private void lightFields(LinearLayout r) {
        r.addView(Ui.label(this, pal, "Levels"));
        r.addView(slider("Cold (white)", "cold", 0, Eink.FL_MAX, cur[Presets.L_COLD], pal.sliderCold, Presets.L_COLD));
        r.addView(slider("Warm (amber)", "warm", 0, Eink.FL_MAX, cur[Presets.L_WARM], pal.sliderWarm, Presets.L_WARM));
        r.addView(Ui.note(this, pal, "Raw levels 0 to " + Eink.FL_MAX + ". While this preset is active, the front light follows the sliders. Night Light moves between the Night and Bed presets."));
    }

    private void colorFields(LinearLayout r, Presets.Profile pr) {
        r.addView(Ui.label(this, pal, "Colors"));
        r.addView(slider("Vivid", "vivid", 0, 100, cur[Presets.C_VIVID], pal.sliderCold, Presets.C_VIVID));
        r.addView(slider("Contrast", "contrast", 0, 100, cur[Presets.C_CONTRAST], pal.sliderCold, Presets.C_CONTRAST));
        r.addView(slider("Brightness", "cbright", 0, 100, cur[Presets.C_CBRIGHT], pal.sliderCold, Presets.C_CBRIGHT));
        SharedPreferences g = Eink.prefs(this);
        globalSlider(r, "Color boost (%)", "ok_sat", 0, 150, Presets.C_OKSAT, g.getInt("ok_sat", Eink.OK_SAT), "Use global color boost");
        globalSlider(r, "Darker text", "level_black", 0, 60, Presets.C_BLACK, g.getInt("level_black", 0), "Use global darker text");

        r.addView(Ui.label(this, pal, "Also sets"));
        String[] modeLabels = new String[Eink.MODE_NAMES.length + 1];
        int[] modeValues = new int[modeLabels.length];
        modeLabels[0] = "Don't change";
        modeValues[0] = Eink.UNSET;
        for (int i = 0; i < Eink.MODES.length; i++) { modeLabels[i + 1] = Eink.MODE_NAMES[i]; modeValues[i + 1] = Eink.MODES[i]; }
        int mi = cur[Presets.C_REFRESH] == Eink.UNSET ? 0 : 1 + Eink.modeIndex(cur[Presets.C_REFRESH]);
        Ui.Card refresh = Ui.card(this, pal, "Refresh mode", modeLabels[mi], false, null);
        refresh.setOnClickListener(v -> {
            int now = cur[Presets.C_REFRESH] == Eink.UNSET ? 0 : 1 + Eink.modeIndex(cur[Presets.C_REFRESH]);
            Ui.choose(this, "Refresh mode", modeLabels, now, i -> {
                cur[Presets.C_REFRESH] = modeValues[i];
                refresh.setSubtitle(modeLabels[i]);
                changed();
            });
        });
        r.addView(refresh, Ui.lp(this, 68, 4));
        String[] tri = {"Don't change", "On", "Off"};
        r.addView(Ui.label(this, pal, "Anti-shake"));
        r.addView(Ui.choices(this, pal, tri, null, triSel(cur[Presets.C_SHAKE]), 3, 56, i -> { cur[Presets.C_SHAKE] = triVal(i); changed(); }));
        r.addView(Ui.label(this, pal, "Auto clean"));
        r.addView(Ui.choices(this, pal, tri, null, triSel(cur[Presets.C_CLEAN]), 3, 56, i -> { cur[Presets.C_CLEAN] = triVal(i); changed(); }));
        r.addView(Ui.note(this, pal, "Color table: " + Eink.PROFILE_NAMES[cur[Presets.C_MODE]]
                + " (the stock table; not editable). Refresh mode, Anti-shake and Auto clean change those settings when the preset is picked; "
                + "per-app, the refresh mode and anti-shake only apply where the app does not set its own."));
    }

    /** Color boost / Darker text: a slider plus a chip "use the global value" (cur = -1). */
    private void globalSlider(LinearLayout r, String label, String key, int min, int max, int idx, int global, String chipLabel) {
        boolean useGlobal = cur[idx] < 0;
        Ui.Slider s = slider(label, key, min, max, useGlobal ? global : cur[idx], pal.sliderCold, idx);
        s.bar.setEnabled(!useGlobal);
        s.setAlpha(useGlobal ? 0.5f : 1f);
        r.addView(s);
        r.addView(Ui.chip(this, pal, chipLabel, useGlobal, v -> {
            cur[idx] = v ? -1 : s.bar.getProgress();
            s.bar.setEnabled(!v);
            s.setAlpha(v ? 0.5f : 1f);
            changed();
        }), Ui.lp(this, 48, 2));
    }

    private static int triSel(int v) { return v < 0 ? 0 : v == 1 ? 1 : 2; }
    private static int triVal(int sel) { return sel == 0 ? -1 : sel == 1 ? 1 : 0; }

    private void changed() {
        Presets.setValues(this, kind, editing, cur);
        if (editing.equals(Presets.selected(this, kind))) liveApply();
        Presets.Profile pr = Presets.find(this, kind, editing);
        if (pr != null) updateStatus(pr);
    }

    /** The edited preset is the active one: apply its new values now. */
    private void liveApply() {
        if (kind == Presets.LIGHT) {
            Presets.Profile pr = Presets.find(this, kind, editing);
            if (pr == null) return;
            SharedPreferences g = Eink.prefs(this);
            g.edit().putInt("cold", pr.v[Presets.L_COLD]).putInt("warm", pr.v[Presets.L_WARM]).apply();
            if (g.getBoolean("light_on", false)) Eink.applyFrontlight(this);
        } else {
            Eink.selectProfile(this, editing);
        }
    }

    private void updateStatus(Presets.Profile pr) {
        if (status == null) return;
        String s = pr.predefined ? (pr.modified ? "Edited. The factory values are kept: Reset to default brings them back."
                : "Factory values.") : "Your own preset.";
        status.setText(s);
        if (resetBtn != null) {
            resetBtn.setEnabled(pr.modified);
            resetBtn.setAlpha(pr.modified ? 1f : 0.5f);
        }
    }
}
