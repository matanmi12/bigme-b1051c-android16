package org.b1051c.einkctl;

import android.content.Context;
import android.content.SharedPreferences;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Light and color presets with stable ids, editable values and user-made presets (0.16.5).
 *
 * Predefined presets keep their factory values in code (Eink.LIGHT_PRESETS / Eink.PRESETS); the user's edits are stored
 * as overrides, so "Reset to default" just drops the override. Custom presets are stored whole. Everything that points
 * at a preset (the global selection, per-app rows, Night mode) stores its id, never a name or a list position.
 * Ids: predefined = fixed strings (see IDS); custom = "u" + a counter that only grows (never reused). "custom" is the
 * Custom slot (the sliders), not a preset: it has no values of its own and is not editable.
 *
 * Storage: pref "preset_store" (JSON, "v" = 1):
 *   {"v":1,
 *    "light":{"seq":2,"edits":{"night":{"cold":80,"warm":140}},"custom":[{"id":"u1","name":"Desk","cold":150,"warm":120}]},
 *    "color":{"seq":1,"edits":{"magazine":{"refresh":..,"vivid":60,..}},"custom":[{"id":"u1","name":"Reading","vivid":20,
 *             "contrast":0,"cbright":0,"mode":4,"refresh":-2147483648,"autoclean":-1,"shake":-1,"oksat":60,"black":20}]}}
 * and the global selections "light_sel" / "color_sel" (ids). Older installs (pref "presets" by name, "profile" and
 * "light_preset" by index, per-app "preset" by name) are migrated once, the first time the store is read.
 */
final class Presets {
    private Presets() {}

    static final int LIGHT = 0, COLOR = 1;
    static final String STORE = "preset_store", SEL_LIGHT = "light_sel", SEL_COLOR = "color_sel", CUSTOM = "custom";
    static final int VERSION = 1, MAX_NAME = 30, CUSTOM_INDEX = 4;
    /** Light fields. */
    static final int L_COLD = 0, L_WARM = 1;
    /** Color fields: Eink.PRESETS layout (refresh mode or UNSET, vivid, contrast, brightness, stock color table,
     *  auto clean -1/0/1, anti-shake -1/0/1, color boost -1 = the global setting) plus Darker text (-1 = global). */
    static final int C_REFRESH = 0, C_VIVID = 1, C_CONTRAST = 2, C_CBRIGHT = 3, C_MODE = 4, C_CLEAN = 5, C_SHAKE = 6,
            C_OKSAT = 7, C_BLACK = 8;

    /** Predefined ids, in the order of Eink.LIGHT_NAMES / Eink.PROFILE_NAMES (index 4 = the Manual slot). */
    static final String[][] IDS = {{"morning", "night", "bed", "color", CUSTOM}, {"default", "magazine", "comic", "video", CUSTOM}};
    private static final String[][] KEYS = {{"cold", "warm"},
            {"refresh", "vivid", "contrast", "cbright", "mode", "autoclean", "shake", "oksat", "black"}};
    private static final String[] KIND = {"light", "color"};

    static final class Profile {
        final int kind;
        final String id, name;
        final boolean predefined, modified;
        final int[] v;

        Profile(int kind, String id, String name, boolean predefined, boolean modified, int[] v) {
            this.kind = kind; this.id = id; this.name = name; this.predefined = predefined; this.modified = modified; this.v = v;
        }

        /** The Custom slot: the sliders, no values of its own. */
        boolean slot() { return CUSTOM.equals(id); }
    }

    // ---- factory ------------------------------------------------------------------------------------
    static int[] factory(int kind, int idx) {
        if (kind == LIGHT) return Eink.LIGHT_PRESETS[idx].clone();
        int[] v = Arrays.copyOf(Eink.PRESETS[idx], 9);
        v[C_BLACK] = -1;
        return v;
    }

    private static int[] blank(int kind) {
        return kind == LIGHT ? new int[] {0, 0} : new int[] {Eink.UNSET, 0, 0, 0, 4, -1, -1, -1, -1};
    }

    /** Clamp to the ranges of the editor (an import or hand edit never reaches the apply paths out of range). */
    static int[] sanitize(int kind, int[] in) {
        int[] v = in.clone();
        if (kind == LIGHT) {
            v[L_COLD] = Eink.clamp(v[L_COLD], 0, Eink.FL_MAX);
            v[L_WARM] = Eink.clamp(v[L_WARM], 0, Eink.FL_MAX);
            return v;
        }
        v[C_REFRESH] = v[C_REFRESH] == Eink.UNSET ? Eink.UNSET : Eink.normMode(v[C_REFRESH]);
        for (int i = C_VIVID; i <= C_CBRIGHT; i++) v[i] = Eink.clamp(v[i], 0, 100);
        v[C_MODE] = Eink.clamp(v[C_MODE], 0, 4);
        v[C_CLEAN] = Eink.clamp(v[C_CLEAN], -1, 1);
        v[C_SHAKE] = Eink.clamp(v[C_SHAKE], -1, 1);
        v[C_OKSAT] = v[C_OKSAT] < 0 ? -1 : Eink.clamp(v[C_OKSAT], 0, 150);
        v[C_BLACK] = v[C_BLACK] < 0 ? -1 : Eink.clamp(v[C_BLACK], 0, 60);
        return v;
    }

    // ---- store --------------------------------------------------------------------------------------
    private static void put(JSONObject o, String k, Object v) {
        try { o.put(k, v); } catch (org.json.JSONException ignored) {}
    }

    private static JSONObject empty() {
        JSONObject o = new JSONObject();
        put(o, "v", VERSION);
        for (String k : KIND) {
            JSONObject j = new JSONObject();
            put(j, "seq", 0);
            put(o, k, j);
        }
        return o;
    }

    /** The parsed store; the first call after an update migrates the old formats. */
    static synchronized JSONObject store(Context c) {
        SharedPreferences p = Eink.prefs(c);
        String s = p.getString(STORE, null);
        if (s != null) {
            try {
                JSONObject o = new JSONObject(s);
                if (o.optInt("v") <= VERSION) {
                    for (String k : KIND) if (o.optJSONObject(k) == null) put(o, k, new JSONObject());
                    return o;
                }
            } catch (Exception ignored) {}
        }
        return migrate(c, p);
    }

    /** Call early (keeper start) so a selection made before the first read cannot be overwritten by the migration. */
    static void ensure(Context c) { store(c); }

    private static void save(Context c, JSONObject o) { Eink.prefs(c).edit().putString(STORE, o.toString()).apply(); }

    private static JSONObject kindObj(JSONObject s, int kind) {
        JSONObject k = s.optJSONObject(KIND[kind]);
        if (k == null) { k = new JSONObject(); put(s, KIND[kind], k); }
        return k;
    }

    private static JSONArray customArr(JSONObject k) {
        JSONArray a = k.optJSONArray("custom");
        if (a == null) { a = new JSONArray(); put(k, "custom", a); }
        return a;
    }

    private static String newId(JSONObject k) {
        int n = k.optInt("seq", 0) + 1;
        put(k, "seq", n);
        return "u" + n;
    }

    // ---- reading ------------------------------------------------------------------------------------
    private static int[] fromJson(int kind, JSONObject j, int[] base) {
        int[] v = base.clone();
        for (int f = 0; f < v.length; f++) if (j.has(KEYS[kind][f])) v[f] = j.optInt(KEYS[kind][f], v[f]);
        return sanitize(kind, v);
    }

    private static JSONObject toJson(int kind, int[] v, boolean withMode) {
        JSONObject j = new JSONObject();
        for (int f = 0; f < v.length; f++) if (withMode || kind == LIGHT || f != C_MODE) put(j, KEYS[kind][f], v[f]);
        return j;
    }

    /** Every preset of a kind in stable order: the predefined ones, the Manual slot, then the custom ones in creation order. */
    static List<Profile> list(Context c, int kind) {
        JSONObject k = kindObj(store(c), kind);
        JSONObject edits = k.optJSONObject("edits");
        List<Profile> out = new ArrayList<>();
        for (int i = 0; i < IDS[kind].length; i++) {
            int[] f = factory(kind, i), v = f.clone();
            JSONObject e = i < CUSTOM_INDEX && edits != null ? edits.optJSONObject(IDS[kind][i]) : null;
            if (e != null) v = fromJson(kind, e, f);
            if (e != null && kind == COLOR) v[C_MODE] = f[C_MODE];                  // the stock color table is not editable
            String name = kind == LIGHT ? Eink.LIGHT_NAMES[i] : Eink.PROFILE_NAMES[i];
            out.add(new Profile(kind, IDS[kind][i], name, true, !Arrays.equals(v, f), v));
        }
        JSONArray a = customArr(k);
        for (int i = 0; i < a.length(); i++) {
            JSONObject u = a.optJSONObject(i);
            if (u == null || u.optString("id").isEmpty()) continue;
            out.add(new Profile(kind, u.optString("id"), u.optString("name", "Preset"), false, false, fromJson(kind, u, blank(kind))));
        }
        return out;
    }

    /** By id; a legacy or hand-written reference may also be a name (case ignored). Null when nothing matches. */
    static Profile find(Context c, int kind, String ref) {
        if (ref == null || ref.isEmpty()) return null;
        List<Profile> l = list(c, kind);
        for (Profile p : l) if (p.id.equals(ref)) return p;
        if (CUSTOM.equalsIgnoreCase(ref)) for (Profile p : l) if (p.slot()) return p;   // the slot's old name "Custom" still works
        for (Profile p : l) if (p.name.equalsIgnoreCase(ref)) return p;
        return null;
    }

    static String nameOfRef(Context c, int kind, String ref) {
        Profile p = find(c, kind, ref);
        return p == null ? ref : p.name;
    }

    /** The globally selected preset's id (a missing or deleted one reads as Default / the Manual slot). */
    static String selected(Context c, int kind) {
        store(c);
        String id = Eink.prefs(c).getString(kind == LIGHT ? SEL_LIGHT : SEL_COLOR, null);
        Profile p = find(c, kind, id);
        return p != null ? p.id : kind == LIGHT ? CUSTOM : IDS[COLOR][0];
    }

    static Profile current(Context c, int kind) { return find(c, kind, selected(c, kind)); }

    /** Index of an id in list(). */
    static int indexOf(List<Profile> l, String id) {
        for (int i = 0; i < l.size(); i++) if (l.get(i).id.equals(id)) return i;
        return 0;
    }

    /** The current slider values as preset values (what "New preset" copies when the Manual slot is active). */
    static int[] fromSliders(Context c, int kind) {
        SharedPreferences p = Eink.prefs(c);
        if (kind == LIGHT) return new int[] {p.getInt("cold", 40), p.getInt("warm", 40)};
        return new int[] {Eink.UNSET, p.getInt("vivid", 0), p.getInt("contrast", 0), p.getInt("cbright", 0), 4, -1, -1,
                p.getInt("ok_sat", Eink.OK_SAT), p.getInt("level_black", 0)};
    }

    /** One-line values of a preset (list cards, tiles). */
    static String sub(Profile p, boolean flagEdited) {
        String s;
        if (p.slot()) s = p.kind == LIGHT ? "Your own mix" : "Your sliders";
        else if (p.kind == LIGHT) s = "cold " + p.v[L_COLD] + " · warm " + p.v[L_WARM];
        else s = p.predefined ? Eink.presetSub(p.v) : Eink.valuesSub(p.v[C_VIVID], p.v[C_CONTRAST], p.v[C_CBRIGHT]);
        return flagEdited && p.modified ? s + " · edited" : s;
    }

    // ---- writing ------------------------------------------------------------------------------------
    /** Names are trimmed, limited to MAX_NAME, never empty, and made unique (case ignored) by a numeric suffix. */
    static String uniqueName(Context c, int kind, String raw, String ignoreId) {
        String base = raw == null ? "" : raw.trim().replaceAll("\\s+", " ");
        if (base.length() > MAX_NAME) base = base.substring(0, MAX_NAME).trim();
        if (base.isEmpty()) base = "Preset";
        Set<String> taken = new HashSet<>();
        for (Profile p : list(c, kind)) if (!p.id.equals(ignoreId)) taken.add(p.name.toLowerCase());
        taken.add("manual"); taken.add("custom");                       // the slider slot's name, now and before 0.16.11
        if (!taken.contains(base.toLowerCase())) return base;
        for (int n = 2; ; n++) {
            String suf = " " + n;
            String b = base.length() + suf.length() > MAX_NAME ? base.substring(0, MAX_NAME - suf.length()).trim() : base;
            if (!taken.contains((b + suf).toLowerCase())) return b + suf;
        }
    }

    /** A new custom preset with these values (a color one keeps the stock color table of v); returns its id. */
    static synchronized String create(Context c, int kind, String name, int[] v) {
        JSONObject s = store(c), k = kindObj(s, kind);
        String id = newId(k);
        JSONObject u = toJson(kind, sanitize(kind, v), true);
        put(u, "id", id);
        put(u, "name", uniqueName(c, kind, name, null));
        customArr(k).put(u);
        save(c, s);
        return id;
    }

    static synchronized void rename(Context c, int kind, String id, String name) {
        JSONObject s = store(c);
        JSONArray a = customArr(kindObj(s, kind));
        String n = uniqueName(c, kind, name, id);
        for (int i = 0; i < a.length(); i++) if (id.equals(a.optJSONObject(i).optString("id"))) put(a.optJSONObject(i), "name", n);
        save(c, s);
    }

    /** New values for a preset. A predefined one stores only what differs from the factory (equal = no override). */
    static synchronized void setValues(Context c, int kind, String id, int[] nv) {
        int[] v = sanitize(kind, nv);
        JSONObject s = store(c), k = kindObj(s, kind);
        int pi = Arrays.asList(IDS[kind]).indexOf(id);
        if (pi >= 0) {
            if (pi == CUSTOM_INDEX) return;
            int[] f = factory(kind, pi);
            if (kind == COLOR) v[C_MODE] = f[C_MODE];
            JSONObject edits = k.optJSONObject("edits");
            if (edits == null) { edits = new JSONObject(); put(k, "edits", edits); }
            if (Arrays.equals(v, f)) edits.remove(id); else put(edits, id, toJson(kind, v, false));
        } else {
            JSONArray a = customArr(k);
            for (int i = 0; i < a.length(); i++) {
                JSONObject u = a.optJSONObject(i);
                if (u == null || !id.equals(u.optString("id"))) continue;
                int[] old = fromJson(kind, u, blank(kind));
                if (kind == COLOR) v[C_MODE] = old[C_MODE];
                for (int f = 0; f < v.length; f++) put(u, KEYS[kind][f], v[f]);
            }
        }
        save(c, s);
    }

    static synchronized void reset(Context c, int kind, String id) {
        JSONObject s = store(c);
        JSONObject edits = kindObj(s, kind).optJSONObject("edits");
        if (edits != null) edits.remove(id);
        save(c, s);
    }

    /** How many per-app / system profile rows use a color preset. */
    static int appUsers(Context c, String id) {
        int n = 0;
        for (String key : new ArrayList<>(Eink.prefs(c).getAll().keySet()))
            if (key.startsWith("profile:") && id.equals(Profiles.get(c, key.substring(8)).optString(Profiles.F_PRESET, null))) n++;
        return n;
    }

    /**
     * Delete a custom preset; returns a sentence for the user. Fallbacks: a per-app row that used it goes back to
     * "Use global" (its preset field is removed); if it was the active one, the Manual slot takes over with the same
     * values (colors: its values are copied into the sliders; light: the sliders already hold its cold / warm), so
     * nothing changes on the screen. Night mode only references predefined ids (and falls back to the Manual slot).
     */
    static String delete(Context c, int kind, String id) {   // not synchronized: Profiles.apply below takes its own lock first
        Profile pr = find(c, kind, id);
        if (pr == null || pr.predefined) return "";
        synchronized (Presets.class) {
            JSONObject s = store(c);
            JSONArray a = customArr(kindObj(s, kind)), out = new JSONArray();
            for (int i = 0; i < a.length(); i++) if (!id.equals(a.optJSONObject(i).optString("id"))) out.put(a.opt(i));
            put(kindObj(s, kind), "custom", out);
            save(c, s);
        }
        SharedPreferences p = Eink.prefs(c);
        StringBuilder msg = new StringBuilder("Deleted \"" + pr.name + "\".");
        if (kind == COLOR) {
            int n = 0;
            for (String key : new ArrayList<>(p.getAll().keySet())) {
                if (!key.startsWith("profile:")) continue;
                JSONObject o = Profiles.get(c, key.substring(8));
                if (id.equals(o.optString(Profiles.F_PRESET, null))) { o.remove(Profiles.F_PRESET); Profiles.put(c, key.substring(8), o); n++; }
            }
            if (n > 0) msg.append(" ").append(n).append(n == 1 ? " app uses" : " apps use").append(" the global colors now.");
        }
        if (id.equals(p.getString(kind == LIGHT ? SEL_LIGHT : SEL_COLOR, null))) {
            SharedPreferences.Editor e = p.edit().putString(kind == LIGHT ? SEL_LIGHT : SEL_COLOR, CUSTOM);
            if (kind == COLOR) {
                e.putInt("vivid", pr.v[C_VIVID]).putInt("contrast", pr.v[C_CONTRAST]).putInt("cbright", pr.v[C_CBRIGHT])
                        .putInt("ok_sat", pr.v[C_OKSAT] >= 0 ? pr.v[C_OKSAT] : p.getInt("ok_sat", Eink.OK_SAT))
                        .putInt("level_black", pr.v[C_BLACK] >= 0 ? pr.v[C_BLACK] : p.getInt("level_black", 0));
            }
            e.apply();
            msg.append(" It was active: Manual keeps the same values.");
            if (kind == COLOR) Profiles.apply(c, AppProfileService.currentPackage(), true);
        } else if (kind == COLOR) {
            Profiles.apply(c, AppProfileService.currentPackage(), true);
        }
        return msg.toString();
    }

    // ---- migration (0.16.4 and older -> store) --------------------------------------------------------
    private static JSONObject migrate(Context c, SharedPreferences p) {
        JSONObject s = empty();
        JSONObject k = kindObj(s, COLOR);
        Map<String, String> nameToId = new HashMap<>();
        String[] oldNames = {"Default", "Magazine", "Comic", "Video", "Custom"};   // the names 0.16.4 stored (the slot was "Custom")
        for (int i = 0; i < oldNames.length; i++) nameToId.put(oldNames[i], IDS[COLOR][i]);
        JSONArray old;
        try { old = new JSONArray(p.getString("presets", "[]")); } catch (Exception e) { old = new JSONArray(); }
        Map<String, JSONObject> userByName = new HashMap<>();
        for (int i = 0; i < old.length(); i++) {
            JSONObject u = old.optJSONObject(i);
            if (u == null || u.optString("name").isEmpty() || nameToId.containsKey(u.optString("name"))) continue;
            int[] v = blank(COLOR);
            v[C_REFRESH] = u.optInt("refresh") != 0 ? u.optInt("refresh") : Eink.UNSET;
            v[C_VIVID] = u.optInt("vivid"); v[C_CONTRAST] = u.optInt("contrast"); v[C_CBRIGHT] = u.optInt("cbright");
            v[C_MODE] = u.optInt("mode", 4);
            v[C_OKSAT] = u.optInt("ok_sat", Eink.OK_SAT);
            v[C_BLACK] = u.optInt("black", 0);
            JSONObject j = toJson(COLOR, sanitize(COLOR, v), true);
            String id = newId(k);
            put(j, "id", id);
            put(j, "name", u.optString("name"));
            customArr(k).put(j);
            nameToId.put(u.optString("name"), id);
            userByName.put(u.optString("name"), u);
        }
        SharedPreferences.Editor e = p.edit();
        // per-app / system rows: the preset name becomes its id (an unknown name is dropped = Use global)
        for (String key : new ArrayList<>(p.getAll().keySet())) {
            if (!key.startsWith("profile:")) continue;
            JSONObject o = Profiles.get(c, key.substring(8));
            if (!o.has(Profiles.F_PRESET)) continue;
            String id = nameToId.get(o.optString(Profiles.F_PRESET));
            if (id == null) o.remove(Profiles.F_PRESET); else put(o, Profiles.F_PRESET, id);
            e.putString(key, o.toString());
        }
        // selections (only if a newer build has not set them already)
        int prof = 0, lp = Presets.CUSTOM_INDEX;
        try { prof = p.getInt("profile", 0); } catch (ClassCastException ignored) {}
        try { lp = p.getInt("light_preset", CUSTOM_INDEX); } catch (ClassCastException ignored) {}
        String colorSel = IDS[COLOR][Eink.clamp(prof, 0, CUSTOM_INDEX)];
        String ui = p.getString("ui_color_preset", "");
        JSONObject u = userByName.get(ui);
        if (prof == CUSTOM_INDEX && u != null && nameToId.containsKey(ui)
                && u.optInt("vivid") == p.getInt("vivid", 0) && u.optInt("contrast") == p.getInt("contrast", 0)
                && u.optInt("cbright") == p.getInt("cbright", 0) && u.optInt("ok_sat", Eink.OK_SAT) == p.getInt("ok_sat", Eink.OK_SAT)
                && u.optInt("black", 0) == p.getInt("level_black", 0))
            colorSel = nameToId.get(ui);                                   // a saved preset was highlighted and untouched
        if (!p.contains(SEL_COLOR)) e.putString(SEL_COLOR, colorSel);
        if (!p.contains(SEL_LIGHT)) e.putString(SEL_LIGHT, IDS[LIGHT][Eink.clamp(lp, 0, CUSTOM_INDEX)]);
        e.putString(STORE, s.toString()).remove("presets").remove("profile").remove("light_preset").remove("ui_color_preset");
        e.apply();
        return s;
    }

    /** Legacy light preset index (Night mode's saved state from 0.16.4) to an id. */
    static String lightIdFromIndex(int i) { return IDS[LIGHT][Eink.clamp(i, 0, CUSTOM_INDEX)]; }
}
