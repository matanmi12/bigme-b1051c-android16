package org.b1051c.einkctl;

import android.app.Activity;
import android.os.Bundle;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import java.util.Arrays;
import org.json.JSONException;
import org.json.JSONObject;

/**
 * The per-app profile editor (was a dialog in MainActivity). Every change is written at once: the same JSON the old
 * Save button built (only the ten editor fields), Profiles.put, then Profiles.apply for the app in front. Reset
 * stores an empty profile (which removes the pref key), as the old Reset did.
 */
public class ProfileActivity extends Activity {
    static final String EXTRA_KEY = "key", EXTRA_LABEL = "label";
    private static final String[] TRI = {"Use global", "On", "Off"};
    private static final int[] NS = {0, 1, 2, 3, 4, 5, 6, 8, 10, 15, 20, 30};

    private String key, label;
    private Ink.Pal pal;
    private LinearLayout root, body;

    // the selection per field, index 0 = Use global
    private int refreshSel, presetSel, greySel, invertSel, hcSel, nSel, shakeSel, satSel, blackSel, scrollSel, scrollPenSel;
    private java.util.List<Presets.Profile> presets;
    private int[] satSteps, blackSteps;

    // No uiMode in the manifest configChanges (as MainActivity): Android's Dark theme recreates the screen.
    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        key = getIntent().getStringExtra(EXTRA_KEY);
        label = getIntent().getStringExtra(EXTRA_LABEL);
        if (key == null) { finish(); return; }
        if (label == null) label = key;
        pal = Ink.pal(this);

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

        root.addView(Ui.header(this, pal, label, "‹ Back", this::finish, true));
        body = new LinearLayout(this);
        body.setOrientation(LinearLayout.VERTICAL);
        root.addView(body, Ui.lp(this, 0, 6));
        build();
    }

    /** Read the stored profile and (re)build the two columns. */
    private void build() {
        body.removeAllViews();
        JSONObject o = Profiles.get(this, key);
        refreshSel = o.has(Profiles.F_REFRESH) ? 1 + Eink.modeIndex(o.optInt(Profiles.F_REFRESH)) : 0;
        presets = Presets.list(this, Presets.COLOR);
        presetSel = 0;
        Presets.Profile ref = Presets.find(this, Presets.COLOR, o.optString(Profiles.F_PRESET, null));   // stored as an id
        if (ref != null) presetSel = 1 + Presets.indexOf(presets, ref.id);
        greySel = tri(o, Profiles.F_GREY);
        invertSel = tri(o, Profiles.F_INVERT);
        hcSel = tri(o, Profiles.F_HC);
        shakeSel = tri(o, Profiles.F_SHAKE);
        nSel = 0;
        for (int i = 0; i < NS.length; i++) if (o.has(Profiles.F_N) && NS[i] == o.optInt(Profiles.F_N)) nSel = i + 1;
        satSteps = steps(Eink.SAT_VALUES, o, Profiles.F_SAT);
        blackSteps = steps(Eink.TEXT_VALUES, o, Profiles.F_BLACK);
        satSel = stepSel(satSteps, o, Profiles.F_SAT);
        blackSel = stepSel(blackSteps, o, Profiles.F_BLACK);
        scrollSel = o.has(Profiles.F_SCROLL) ? 1 + Math.max(0, Eink.stepIndex(Profiles.SCROLL_VALUES, o.optInt(Profiles.F_SCROLL))) : 0;
        scrollPenSel = o.has(Profiles.F_SCROLL_PEN) ? 1 + Math.max(0, Eink.stepIndex(Profiles.SCROLL_VALUES, o.optInt(Profiles.F_SCROLL_PEN))) : 0;

        String[] modes = withGlobal(Eink.MODE_NAMES);
        String[] presetNames = new String[presets.size()];
        for (int i = 0; i < presetNames.length; i++) presetNames[i] = presets.get(i).name;
        String[] presetOpts = withGlobal(presetNames);
        String[] nOpts = new String[NS.length + 1];
        nOpts[0] = "Use global";
        for (int i = 0; i < NS.length; i++) nOpts[i + 1] = NS[i] == 0 ? "Off" : "Every " + NS[i];

        LinearLayout[] col = new LinearLayout[2];
        LinearLayout two = Ui.twoCols(this, 0.5f, col);
        body.addView(two);
        LinearLayout l = col[0], r = col[1];

        longField(l, "Refresh mode", modes, () -> refreshSel, i -> refreshSel = i);
        longField(l, "Colors preset", presetOpts, () -> presetSel, i -> presetSel = i);
        longField(l, "Full refresh every N", nOpts, () -> nSel, i -> nSel = i);
        shortField(l, "Grayscale", TRI, greySel, i -> greySel = i);
        shortField(l, "Inverted colors", TRI, invertSel, i -> invertSel = i);
        shortField(l, "High-contrast text", TRI, hcSel, i -> hcSel = i);
        shortField(l, "Anti-shake", TRI, shakeSel, i -> shakeSel = i);
        shortField(r, "Color boost", stepNames(satSteps, Eink.SAT_VALUES, Eink.SAT_TITLES, " %"),
                stepSubs(satSteps, Eink.SAT_VALUES, Eink.SAT_SUBS), satSel, i -> satSel = i);
        shortField(r, "Darker text", stepNames(blackSteps, Eink.TEXT_VALUES, Eink.TEXT_TITLES, ""),
                stepSubs(blackSteps, Eink.TEXT_VALUES, Eink.TEXT_SUBS), blackSel, i -> blackSel = i);
        String[] scrollOpts = new String[Profiles.SCROLL_NAMES.length + 1], scrollSubs = new String[scrollOpts.length];
        scrollOpts[0] = "Use global";
        System.arraycopy(Profiles.SCROLL_NAMES, 0, scrollOpts, 1, Profiles.SCROLL_NAMES.length);
        System.arraycopy(Profiles.SCROLL_SUBS, 0, scrollSubs, 1, Profiles.SCROLL_SUBS.length);
        shortField(r, "Finger scrolling", scrollOpts, scrollSubs, scrollSel, i -> scrollSel = i);
        shortField(r, "Pen scrolling", scrollOpts, scrollSubs, scrollPenSel, i -> scrollPenSel = i);

        body.addView(Ui.note(this, pal, "Use global = the setting from the other tabs"
                + (Profiles.RECENTS.equals(key) || Profiles.homePackages(this).contains(key)
                        ? " (for the home screen and Recents: the Home screen row first, then the global setting)" : "")
                + ". Inverted colors is skipped while Dark theme is on. A Colors preset also suggests a refresh mode."));
        body.addView(Ui.pillButton(this, pal, "Reset", () -> {
            Profiles.put(this, key, new JSONObject());
            Profiles.apply(this, AppProfileService.currentPackage(), true);
            build();
        }), Ui.lp(this, 52, 8));
    }

    private interface IntGet { int get(); }

    /** A long list: one card showing the current value, opening a choice dialog. */
    private void longField(LinearLayout col, String title, String[] opts, IntGet cur, java.util.function.IntConsumer set) {
        Ui.Card[] self = new Ui.Card[1];
        self[0] = Ui.card(this, pal, title, opts[cur.get()], false, () ->
                Ui.choose(this, title, opts, cur.get(), i -> {
                    set.accept(i);
                    self[0].setSubtitle(opts[i]);
                    save();
                }));
        self[0].subLines(1);
        self[0].setMinimumHeight(Ui.dp(this, 68));
        col.addView(self[0], Ui.lp(this, 0, 10));
    }

    /** A short list: a label and cards, Use global first. */
    private void shortField(LinearLayout col, String title, String[] opts, int cur, java.util.function.IntConsumer set) {
        shortField(col, title, opts, null, cur, set);
    }

    /** subs = a subtitle per option (null entries: none; subs null: split "X (Y)" names), as in the tile dialogs. */
    private void shortField(LinearLayout col, String title, String[] opts, String[] subs, int cur, java.util.function.IntConsumer set) {
        col.addView(Ui.label(this, pal, title));
        int cols = opts.length <= 3 ? opts.length : opts.length == 5 ? 3 : 2;
        col.addView(Ui.choices(this, pal, opts, subs, cur, cols, 56, i -> { set.accept(i); save(); }));
    }

    /** The same JSON the old dialog's Save built, written now. */
    private void save() {
        JSONObject x = new JSONObject();
        try {
            if (refreshSel > 0) x.put(Profiles.F_REFRESH, Eink.MODES[refreshSel - 1]);
            if (presetSel > 0) x.put(Profiles.F_PRESET, presets.get(presetSel - 1).id);
            putTri(x, Profiles.F_GREY, greySel);
            putTri(x, Profiles.F_INVERT, invertSel);
            putTri(x, Profiles.F_HC, hcSel);
            if (nSel > 0) x.put(Profiles.F_N, NS[nSel - 1]);
            putTri(x, Profiles.F_SHAKE, shakeSel);
            if (satSel > 0) x.put(Profiles.F_SAT, satSteps[satSel - 1]);
            if (blackSel > 0) x.put(Profiles.F_BLACK, blackSteps[blackSel - 1]);
            if (scrollSel > 0) x.put(Profiles.F_SCROLL, Profiles.SCROLL_VALUES[scrollSel - 1]);
            if (scrollPenSel > 0) x.put(Profiles.F_SCROLL_PEN, Profiles.SCROLL_VALUES[scrollPenSel - 1]);
        } catch (JSONException ignored) {}
        Profiles.put(this, key, x);
        Profiles.apply(this, AppProfileService.currentPackage(), true);
    }

    private static String[] withGlobal(String[] names) {
        String[] out = new String[names.length + 1];
        out[0] = "Use global";
        System.arraycopy(names, 0, out, 1, names.length);
        return out;
    }

    /** The editor's steps for an int field, plus the profile's own value when it is not one of them (set by an
     *  import or an older build), so opening and changing another field never changes it. */
    private static int[] steps(int[] base, JSONObject o, String f) {
        if (!o.has(f) || Eink.stepIndex(base, o.optInt(f)) >= 0) return base;
        int[] s = Arrays.copyOf(base, base.length + 1);
        s[base.length] = o.optInt(f);
        return s;
    }

    private static String[] stepNames(int[] steps, int[] base, String[] names, String unit) {
        String[] out = new String[steps.length + 1];
        out[0] = "Use global";
        for (int i = 0; i < steps.length; i++) out[i + 1] = i < base.length ? names[i] : steps[i] + unit;
        return out;
    }

    private static String[] stepSubs(int[] steps, int[] base, String[] subs) {
        String[] out = new String[steps.length + 1];
        for (int i = 0; i < steps.length; i++) out[i + 1] = i < base.length ? subs[i] : null;
        return out;
    }

    private static int stepSel(int[] steps, JSONObject o, String f) {
        return o.has(f) ? 1 + Eink.stepIndex(steps, o.optInt(f)) : 0;
    }

    private static int tri(JSONObject o, String f) { return !o.has(f) ? 0 : o.optBoolean(f) ? 1 : 2; }

    private static void putTri(JSONObject x, String f, int sel) throws JSONException {
        if (sel == 1) x.put(f, true);
        else if (sel == 2) x.put(f, false);
    }
}
