package org.b1051c.einkctl;

import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.view.View;
import android.widget.LinearLayout;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/** Apps tab: one card per profile target (Home screen, shade, Recents, every launcher app); scrolls with the page. */
final class TabApps {
    private TabApps() {}

    static View build(MainActivity a, Ink.Pal k) {
        PackageManager pm = a.getPackageManager();
        List<Ui.Card> cards = new ArrayList<>();
        cards.add(card(a, k, "Home screen", Profiles.SYSTEM));
        cards.add(card(a, k, "Notification shade", Profiles.SHADE));
        cards.add(card(a, k, "Recents", Profiles.RECENTS));
        Intent launcher = new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER);
        List<ResolveInfo> apps = pm.queryIntentActivities(launcher, 0);
        Collections.sort(apps, (x, y) -> x.loadLabel(pm).toString().compareToIgnoreCase(y.loadLabel(pm).toString()));
        Set<String> seen = new HashSet<>();
        for (ResolveInfo ri : apps) {
            String pkg = ri.activityInfo.packageName;
            if (pkg.equals(a.getPackageName()) || !seen.add(pkg)) continue;
            cards.add(card(a, k, ri.loadLabel(pm).toString(), pkg));
        }
        LinearLayout box = new LinearLayout(a);
        box.setOrientation(LinearLayout.VERTICAL);
        float widthDp = a.getResources().getDisplayMetrics().widthPixels / a.getResources().getDisplayMetrics().density;
        int cols = Eink.clamp((int) Math.floor(widthDp / 165f), 3, 5);   // 4 at 408 dpi, 5 at 350
        box.addView(Ui.grid(a, cols, 8, 92, false, cards.toArray(new View[0])));
        return box;
    }

    private static Ui.Card card(MainActivity a, Ink.Pal k, String label, String key) {
        Ui.Card[] self = new Ui.Card[1];
        self[0] = Ui.card(a, k, label, Profiles.summary(a, Profiles.get(a, key)), false, () -> a.startActivity(new Intent(a, ProfileActivity.class)
                .putExtra(ProfileActivity.EXTRA_KEY, key).putExtra(ProfileActivity.EXTRA_LABEL, label)));
        self[0].subLines(2);
        self[0].wrapTitle();
        a.appCards.put(key, self[0]);
        return self[0];
    }
}
