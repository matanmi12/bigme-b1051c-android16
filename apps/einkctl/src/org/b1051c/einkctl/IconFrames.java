package org.b1051c.einkctl;

import android.content.Context;
import android.content.pm.LauncherActivityInfo;
import android.content.pm.LauncherApps;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffXfermode;
import android.graphics.RectF;
import android.graphics.drawable.AdaptiveIconDrawable;
import android.graphics.drawable.Drawable;
import android.util.Log;
import java.io.File;
import java.io.FileOutputStream;

/**
 * InKognito frames for the icon pack (Lawnchair has no iconback/iconmask/iconupon yet): every launchable
 * app's own icon, cropped to the icon set's superellipse on white, with a black ring
 * (4/120 of the tile) on the edge. Output: files/frames/<package>__<activity>.png + files/frames/index.json,
 * pulled by tools/scripts/build-iconpack.py. Icons that the RRO module already replaced come out as the set's icon;
 * the pack builder uses the set's drawable for those instead of the frame.
 */
final class IconFrames {
    private IconFrames() {}

    /**
     * InKognito frame outline: the superellipse (n 3.2) of the icon set (work/icons-inkognito-min, generator tools/gen_min.py),
     * 120-unit viewport, start point then 40 cubic segments (c1x, c1y, c2x, c2y, x, y). The icons' own frame path, so the
     * device-rendered frames match the vector icons exactly.
     */
    private static final float[] SUPER = {
        120f, 60f,
        120f, 66.27f, 119.85f, 74.02f, 119.54f, 78.82f,
        119.23f, 83.62f, 118.77f, 85.83f, 118.15f, 88.8f,
        117.53f, 91.77f, 116.76f, 94.25f, 115.82f, 96.63f,
        114.89f, 99f, 113.81f, 101.1f, 112.56f, 103.04f,
        111.3f, 104.99f, 109.9f, 106.73f, 108.31f, 108.31f,
        106.73f, 109.9f, 104.99f, 111.3f, 103.04f, 112.56f,
        101.1f, 113.81f, 99f, 114.89f, 96.63f, 115.82f,
        94.25f, 116.76f, 91.77f, 117.53f, 88.8f, 118.15f,
        85.83f, 118.77f, 83.62f, 119.23f, 78.82f, 119.54f,
        74.02f, 119.85f, 66.27f, 120f, 60f, 120f,
        53.73f, 120f, 45.98f, 119.85f, 41.18f, 119.54f,
        36.38f, 119.23f, 34.17f, 118.77f, 31.2f, 118.15f,
        28.23f, 117.53f, 25.75f, 116.76f, 23.37f, 115.82f,
        21f, 114.89f, 18.9f, 113.81f, 16.96f, 112.56f,
        15.01f, 111.3f, 13.27f, 109.9f, 11.69f, 108.31f,
        10.1f, 106.73f, 8.7f, 104.99f, 7.44f, 103.04f,
        6.19f, 101.1f, 5.11f, 99f, 4.18f, 96.63f,
        3.24f, 94.25f, 2.47f, 91.77f, 1.85f, 88.8f,
        1.23f, 85.83f, 0.77f, 83.62f, 0.46f, 78.82f,
        0.15f, 74.02f, 0f, 66.27f, 0f, 60f,
        0f, 53.73f, 0.15f, 45.98f, 0.46f, 41.18f,
        0.77f, 36.38f, 1.23f, 34.17f, 1.85f, 31.2f,
        2.47f, 28.23f, 3.24f, 25.75f, 4.18f, 23.37f,
        5.11f, 21f, 6.19f, 18.9f, 7.44f, 16.96f,
        8.7f, 15.01f, 10.1f, 13.27f, 11.69f, 11.69f,
        13.27f, 10.1f, 15.01f, 8.7f, 16.96f, 7.44f,
        18.9f, 6.19f, 21f, 5.11f, 23.37f, 4.18f,
        25.75f, 3.24f, 28.23f, 2.47f, 31.2f, 1.85f,
        34.17f, 1.23f, 36.38f, 0.77f, 41.18f, 0.46f,
        45.98f, 0.15f, 53.73f, 0f, 60f, 0f,
        66.27f, 0f, 74.02f, 0.15f, 78.82f, 0.46f,
        83.62f, 0.77f, 85.83f, 1.23f, 88.8f, 1.85f,
        91.77f, 2.47f, 94.25f, 3.24f, 96.63f, 4.18f,
        99f, 5.11f, 101.1f, 6.19f, 103.04f, 7.44f,
        104.99f, 8.7f, 106.73f, 10.1f, 108.31f, 11.69f,
        109.9f, 13.27f, 111.3f, 15.01f, 112.56f, 16.96f,
        113.81f, 18.9f, 114.89f, 21f, 115.82f, 23.37f,
        116.76f, 25.75f, 117.53f, 28.23f, 118.15f, 31.2f,
        118.77f, 34.17f, 119.23f, 36.38f, 119.54f, 41.18f,
        119.85f, 45.98f, 120f, 53.73f, 120f, 60f
    };

    private static Path squircle(float size, float inset) {
        Path p = new Path();
        p.moveTo(SUPER[0], SUPER[1]);
        for (int i = 2; i + 5 < SUPER.length; i += 6) {
            p.cubicTo(SUPER[i], SUPER[i + 1], SUPER[i + 2], SUPER[i + 3], SUPER[i + 4], SUPER[i + 5]);
        }
        p.close();
        Matrix m = new Matrix();
        m.setRectToRect(new RectF(0, 0, 120, 120), new RectF(inset, inset, size - inset, size - inset), Matrix.ScaleToFit.FILL);
        p.transform(m);
        return p;
    }

    static Bitmap frame(Drawable icon, int size) {
        Bitmap art = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888);
        Canvas c = new Canvas(art);
        c.drawColor(Color.WHITE);
        if (icon instanceof AdaptiveIconDrawable) {
            // the adaptive icon's visible 72/108 area fills the tile: draw the full layers 1.5x around it
            int extra = size / 4;
            AdaptiveIconDrawable a = (AdaptiveIconDrawable) icon;
            if (a.getBackground() != null) { a.getBackground().setBounds(-extra, -extra, size + extra, size + extra); a.getBackground().draw(c); }
            if (a.getForeground() != null) { a.getForeground().setBounds(-extra, -extra, size + extra, size + extra); a.getForeground().draw(c); }
        } else {
            int pad = Math.round(size * 0.14f);                            // legacy icon centred on white
            icon.setBounds(pad, pad, size - pad, size - pad);
            icon.draw(c);
        }
        // anti-aliased squircle crop (DST_IN with an AA mask), then the ring on its edge
        Bitmap out = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888);
        Canvas o = new Canvas(out);
        Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
        o.drawPath(squircle(size, 0), fill);
        Paint in = new Paint(Paint.FILTER_BITMAP_FLAG);
        in.setXfermode(new PorterDuffXfermode(PorterDuff.Mode.SRC_IN));
        o.drawBitmap(art, 0, 0, in);
        float sw = size * 4f / 120f;
        Paint ring = new Paint(Paint.ANTI_ALIAS_FLAG);
        ring.setStyle(Paint.Style.STROKE);
        ring.setStrokeWidth(sw);
        ring.setColor(Color.BLACK);
        o.drawPath(squircle(size, sw / 2), ring);
        art.recycle();
        return out;
    }

    static void renderAll(Context c, int size) {
        File dir = new File(c.getFilesDir(), "frames");
        File[] old = dir.listFiles();
        if (old != null) for (File f : old) f.delete();
        dir.mkdirs();
        LauncherApps la = c.getSystemService(LauncherApps.class);
        org.json.JSONArray index = new org.json.JSONArray();
        for (LauncherActivityInfo ai : la.getActivityList(null, android.os.Process.myUserHandle())) {
            String pkg = ai.getComponentName().getPackageName(), cls = ai.getComponentName().getClassName();
            String name = (pkg + "__" + cls).replaceAll("[^A-Za-z0-9_.]", "_") + ".png";
            try {
                Bitmap b = frame(ai.getIcon(640), size);
                try (FileOutputStream os = new FileOutputStream(new File(dir, name))) { b.compress(Bitmap.CompressFormat.PNG, 100, os); }
                b.recycle();
                index.put(new org.json.JSONObject().put("package", pkg).put("activity", cls)
                        .put("label", String.valueOf(ai.getLabel())).put("file", name));
            } catch (Exception e) {
                Log.w("einkctl", "frame failed for " + pkg + ": " + e);
            }
        }
        try (FileOutputStream os = new FileOutputStream(new File(dir, "index.json"))) {
            os.write(index.toString(1).getBytes(java.nio.charset.StandardCharsets.UTF_8));
        } catch (Exception e) {
            Log.w("einkctl", "index failed: " + e);
        }
        Log.i("einkctl", "frames rendered: " + index.length() + " apps -> " + dir);
    }
}
