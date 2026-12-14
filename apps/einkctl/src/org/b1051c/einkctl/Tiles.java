package org.b1051c.einkctl;

import android.app.AlertDialog;
import android.content.Context;
import android.content.pm.PackageManager;
import android.graphics.Typeface;
import android.service.quicksettings.Tile;
import android.service.quicksettings.TileService;
import android.text.SpannableStringBuilder;
import android.text.Spanned;
import android.text.style.RelativeSizeSpan;
import android.text.style.StyleSpan;
import android.widget.TextView;
import java.util.function.IntConsumer;
import org.json.JSONObject;

/** Quick Settings tiles. Each is its own small TileService (Android binds one service per tile). */
final class Tiles {
    private Tiles() {}

    static void show(TileService s, String label, String sub, boolean active) { show(s, label, sub, active, false); }

    /** unavailable = Tile.STATE_UNAVAILABLE (greyed, taps still reach onClick but the tile says it cannot be used). */
    static void show(TileService s, String label, String sub, boolean active, boolean unavailable) {
        AppProfileService.recover(s, "tile");    // the shade is open: a chance to recover from Active apps -> Stop
        Tile t = s.getQsTile();
        if (t == null) return;
        t.setLabel(label);
        t.setSubtitle(sub);
        t.setState(unavailable ? Tile.STATE_UNAVAILABLE : active ? Tile.STATE_ACTIVE : Tile.STATE_INACTIVE);
        t.setStateDescription(sub);                     // TalkBack reads the mode / preset / level (review 2026-10-21)
        t.updateTile();
    }

    /**
     * Pick one of several modes from a small list over the shade (owner 2026-10-18: cycling on tap is unreadable on
     * e-ink, you can't see what you are switching to). The items are a grid of cards, the current one selected; a tap
     * applies it and closes. TileDialog follows the Dark theme (values-night); the cards and the custom title take
     * their palette and fonts from the dialog's own themed context, not the service's.
     */
    static void choose(TileService s, String title, String note, String[] items, int checked, IntConsumer pick) {
        choose(s, title, note, items, null, checked, pick);
    }

    /** titles / subs = what each card shows (the same text as the same option in the app); subs null = split items. */
    static void choose(TileService s, String title, String note, String[] items, String[] subs, int checked, IntConsumer pick) {
        AlertDialog.Builder b = new AlertDialog.Builder(s, R.style.TileDialog)
                .setNegativeButton("Cancel", null);
        Context dc = b.getContext();                   // themed with TileDialog: Ink.pal / fonts resolve the night palette
        Ink.Pal pal = Ink.pal(dc);
        AlertDialog[] self = new AlertDialog[1];
        android.view.View[] cards = new android.view.View[items.length];
        for (int i = 0; i < cards.length; i++) {
            final int which = i;
            String[] ts = subs == null ? Ui.titleSub(items[i]) : new String[] {items[i], subs[i]};
            Ui.Card c = Ui.card(dc, pal, ts[0], ts[1], i == checked, () -> {
                if (self[0] != null) self[0].dismiss();
                pick.accept(which);
            });
            c.setGravity(android.view.Gravity.CENTER_VERTICAL);
            c.setPadding(Ui.dp(dc, 9), Ui.dp(dc, 5), Ui.dp(dc, 9), Ui.dp(dc, 5));   // compact: all seven modes + note fit
            cards[i] = c;
        }
        int cardPad = Ui.dp(dc, 16);
        android.widget.ScrollView sv = new android.widget.ScrollView(dc);
        sv.setPadding(cardPad, Ui.dp(dc, 4), cardPad, 0);
        sv.addView(Ui.grid(dc, 2, 8, 56, cards));   // compact: seven modes plus a two-line note must fit the dialog
        b.setView(sv);
        if (note == null) {
            b.setTitle(title);
        } else {
            SpannableStringBuilder t = new SpannableStringBuilder(title);
            t.setSpan(new StyleSpan(Typeface.BOLD), 0, t.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
            int at = t.length();
            t.append("\n").append(note);
            t.setSpan(new RelativeSizeSpan(0.75f), at, t.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
            TextView tv = new TextView(dc);
            int pad = Math.round(24 * s.getResources().getDisplayMetrics().density);
            tv.setPadding(pad, pad * 2 / 3, pad, pad / 6);
            tv.setTextSize(20);
            tv.setTextColor(Ink.pal(dc).ink);
            tv.setTypeface(Ink.font(dc, 400));
            tv.setText(t);
            b.setCustomTitle(tv);
        }
        self[0] = b.create();
        self[0].setCancelable(true);                    // Back and a tap outside close it (checked on the device)
        self[0].setCanceledOnTouchOutside(true);
        s.showDialog(self[0]);
    }

    /** The app behind the shade (null if unknown) as the user knows it: its label, or "The home screen" for launchers
     *  that have no profile of their own (the home-screen profile applies to them). */
    static String foregroundName(TileService s) {
        String pkg = AppProfileService.appPackage();
        if (pkg == null || pkg.isEmpty()) return null;
        if (Profiles.RECENTS.equals(pkg)) return "Recents";
        if (Profiles.get(s, pkg).length() == 0 && Profiles.homePackages(s).contains(pkg)) return "The home screen";
        return label(s, pkg);
    }

    /** The preset name the app behind the shade gets from its own (or the home-screen) profile, or null. */
    static String foregroundPreset(TileService s) {
        Object v = foregroundField(s, Profiles.F_PRESET);
        return v == null ? null : v.toString();
    }

    /** The value of a profile field the app behind the shade gets from its own (or the home-screen) profile, or null. */
    static Object foregroundField(TileService s, String f) {
        String pkg = AppProfileService.appPackage();
        if (pkg == null || pkg.isEmpty()) return null;
        JSONObject o = Profiles.get(s, pkg);
        if (o.has(f)) return o.opt(f);
        o = Profiles.get(s, Profiles.SYSTEM);
        return (Profiles.homePackages(s).contains(pkg) || Profiles.RECENTS.equals(pkg)) && o.has(f) ? o.opt(f) : null;
    }

    private static String label(TileService s, String pkg) {
        try {
            PackageManager pm = s.getPackageManager();
            return pm.getApplicationLabel(pm.getApplicationInfo(pkg, 0)).toString();
        } catch (Exception e) {
            return pkg;
        }
    }
}
