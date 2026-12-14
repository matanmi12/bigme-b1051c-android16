package org.b1051c.einkctl;

import android.service.quicksettings.TileService;
import java.util.List;

/** Global color preset (the predefined ones, the Manual slot, then the user's own in creation order): a tap opens a list to pick from. */
public class TileColour extends TileService {
    @Override public void onStartListening() { update(); }

    @Override
    public void onClick() {
        String own = Tiles.foregroundPreset(this), note = null;
        if (own != null) note = Tiles.foregroundName(this) + " keeps its own colors (" + Presets.nameOfRef(this, Presets.COLOR, own)
                + "). This choice is for all other apps.";
        List<Presets.Profile> ps = Presets.list(this, Presets.COLOR);
        String[] names = new String[ps.size()], subs = new String[ps.size()];
        for (int i = 0; i < names.length; i++) { names[i] = ps.get(i).name; subs[i] = Presets.sub(ps.get(i), true); }
        Tiles.choose(this, "Color", note, names, subs, Presets.indexOf(ps, Presets.selected(this, Presets.COLOR)), i -> {
            Eink.selectProfile(this, ps.get(i).id);
            update();
        });
    }

    private void update() {
        Presets.Profile p = Presets.current(this, Presets.COLOR);
        Tiles.show(this, "Color", p.name, !Presets.IDS[Presets.COLOR][0].equals(p.id));
    }
}
