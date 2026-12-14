package org.b1051c.einkctl;

import android.service.quicksettings.TileService;
import java.util.List;

/** Front-light preset (the predefined ones, the Manual slot, then the user's own in creation order): a tap opens a list to pick from, like Color. */
public class TileLightPreset extends TileService {
    @Override public void onStartListening() { update(); }

    @Override
    public void onClick() {
        List<Presets.Profile> ps = Presets.list(this, Presets.LIGHT);
        String[] names = new String[ps.size()], subs = new String[ps.size()];
        for (int i = 0; i < names.length; i++) { names[i] = ps.get(i).name; subs[i] = Presets.sub(ps.get(i), true); }
        Tiles.choose(this, "Light preset", null, names, subs, Presets.indexOf(ps, Presets.selected(this, Presets.LIGHT)), i -> {
            Eink.selectLight(this, ps.get(i).id);
            update();
        });
    }

    private void update() {
        boolean on = Eink.prefs(this).getBoolean("light_on", false);
        Tiles.show(this, "Light", Presets.current(this, Presets.LIGHT).name, on);
    }
}
