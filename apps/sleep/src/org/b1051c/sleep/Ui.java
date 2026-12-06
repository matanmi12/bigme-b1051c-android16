package org.b1051c.sleep;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.graphics.Color;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.util.function.Consumer;
import java.util.function.IntConsumer;

/**
 * Shared building blocks of the two screens (MainActivity, MoreActivity), on Ink.pill / Ink.shape: cards, chips,
 * rows and grids, the header. E-ink rules: no ripples, no animations, no shadows; pressed = silver, selected = a
 * thicker ink outline and the "on" fill (pal.controlOn) with a label color that reads on it in both palettes.
 */
final class Ui {
    private Ui() {}

    static int dp(Context c, float v) { return Math.round(Ink.dp(c, v)); }

    /** A tappable box with a title and an optional subtitle; {@link #set} switches the selected look. */
    static final class Card extends LinearLayout {
        private final Ink.Pal k;
        private final TextView title, sub;
        private final float radius;
        private boolean selected;

        Card(Context c, Ink.Pal k, String t, String s, float radiusDp, int titleSp) {
            super(c);
            this.k = k;
            this.radius = radiusDp;
            setOrientation(VERTICAL);
            setGravity(Gravity.CENTER_VERTICAL);
            setClickable(true);
            setPadding(dp(c, 12), dp(c, 8), dp(c, 12), dp(c, 8));
            title = new TextView(c);
            title.setText(t);
            title.setTextSize(titleSp);
            title.setTypeface(Ink.font(c, 600));
            title.setSingleLine(false);
            addView(title);
            sub = new TextView(c);
            sub.setTextSize(13);
            sub.setTypeface(Ink.mutedFont(c));
            sub.setVisibility(GONE);
            addView(sub);
            setSubtitle(s);
            set(false);
        }

        void setSubtitle(String s) {
            sub.setText(s);
            sub.setVisibility(s == null || s.isEmpty() ? GONE : VISIBLE);
        }

        void setTitle(String t) { title.setText(t); }

        /** Centre the title (and subtitle) text horizontally inside the card. */
        void centerText() {
            for (TextView tv : new TextView[] {title, sub}) {
                tv.setGravity(Gravity.CENTER_HORIZONTAL);
                tv.setLayoutParams(new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
            }
        }

        boolean isOn() { return selected; }

        void set(boolean on) {
            selected = on;
            Context c = getContext();
            // selected: label in cream on a dark "on" fill (light palette), in black on the light gold (dark palette)
            int onText = Color.luminance(k.controlOn) < 0.35f ? k.cream : 0xFF000000;
            StateListDrawable s = new StateListDrawable();
            s.addState(new int[] {android.R.attr.state_pressed}, Ink.shape(c, k.pressed, radius, k.line));
            GradientDrawable base = Ink.shape(c, on ? k.controlOn : k.card, radius, k.line);
            if (on) base.setStroke(dp(c, 4.5f), k.line);
            s.addState(new int[0], base);
            setBackground(s);
            title.setTextColor(on ? onText : k.ink);
            sub.setTextColor(on ? onText : k.muted);
        }
    }

    /** card(title, subtitle, selected, onClick): a selectable option box. */
    static Card card(Context c, Ink.Pal k, String title, String subtitle, boolean selected, Runnable onClick) {
        Card x = new Card(c, k, title, subtitle, 14, 17);
        x.set(selected);
        x.setOnClickListener(v -> onClick.run());
        return x;
    }

    /** chip(label, on, onToggle): a compact on/off pill; it flips itself and reports the new value. */
    static Card chip(Context c, Ink.Pal k, String label, boolean on, Consumer<Boolean> onToggle) {
        Card x = new Card(c, k, label, null, 999, 16);
        x.setGravity(Gravity.CENTER);
        x.centerText();
        x.set(on);
        x.setOnClickListener(v -> { x.set(!x.isOn()); onToggle.accept(x.isOn()); });
        return x;
    }

    /** Equal-width cells in one row. */
    static LinearLayout row(Context c, int gapDp, int heightDp, View... cells) {
        LinearLayout r = new LinearLayout(c);
        r.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < cells.length; i++) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, heightDp > 0 ? dp(c, heightDp) : LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
            if (i > 0) lp.leftMargin = dp(c, gapDp);
            r.addView(cells[i], lp);
        }
        return r;
    }

    /** Cells in `cols` columns, rows of equal height. */
    static LinearLayout grid(Context c, int cols, int gapDp, int cellHeightDp, View... cells) {
        LinearLayout g = new LinearLayout(c);
        g.setOrientation(LinearLayout.VERTICAL);
        for (int i = 0; i < cells.length; i += cols) {
            View[] part = new View[cols];
            for (int j = 0; j < cols; j++) part[j] = i + j < cells.length ? cells[i + j] : new View(c);
            LinearLayout r = row(c, gapDp, cellHeightDp, part);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            if (i > 0) lp.topMargin = dp(c, gapDp);
            g.addView(r, lp);
        }
        return g;
    }

    /** Section label above a group of cards. */
    static TextView label(Context c, Ink.Pal k, String t) {
        TextView tv = new TextView(c);
        tv.setText(t);
        tv.setTextSize(17);
        tv.setTextColor(k.heading);
        tv.setTypeface(Ink.font(c, 600));
        tv.setPadding(dp(c, 2), dp(c, 8), 0, dp(c, 4));
        return tv;
    }

    static TextView note(Context c, Ink.Pal k, String t) {
        TextView tv = new TextView(c);
        tv.setText(t);
        tv.setTextSize(14);
        tv.setTextColor(k.muted);
        tv.setTypeface(Ink.mutedFont(c));
        tv.setPadding(dp(c, 2), dp(c, 6), dp(c, 2), dp(c, 2));
        return tv;
    }

    /** A small pill button (secondary actions, the header's More / Back). */
    static TextView pillButton(Context c, Ink.Pal k, String t, Runnable onClick) {
        TextView b = new TextView(c);
        b.setText(t);
        b.setTextSize(16);
        b.setTypeface(Ink.font(c, 600));
        b.setTextColor(k.ink);
        b.setGravity(Gravity.CENTER);
        b.setClickable(true);
        b.setPadding(dp(c, 16), 0, dp(c, 16), 0);
        Drawable d = Ink.pill(c, k, k.card, 999);
        b.setBackground(d);
        b.setMinHeight(dp(c, 48));
        b.setOnClickListener(v -> onClick.run());
        return b;
    }

    /** Header: compact brand over the screen title, and one pill at the right (More) or left (Back). */
    static LinearLayout header(Context c, Ink.Pal k, String title, String buttonLabel, Runnable onButton, boolean buttonLeft) {
        LinearLayout h = new LinearLayout(c);
        h.setOrientation(LinearLayout.HORIZONTAL);
        h.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout names = new LinearLayout(c);
        names.setOrientation(LinearLayout.VERTICAL);
        TextView brand = new TextView(c);
        android.text.SpannableStringBuilder s = new android.text.SpannableStringBuilder("InKognito");
        int split = c.getResources().getInteger(R.integer.brand_split);
        s.setSpan(new android.text.style.ForegroundColorSpan(k.brandInk), 0, split, 0);
        s.setSpan(new android.text.style.ForegroundColorSpan(k.brandOgnito), split, 9, 0);
        brand.setText(s);
        brand.setTextSize(15);
        brand.setTypeface(Ink.display(c));
        names.addView(brand);
        TextView tv = new TextView(c);
        tv.setText(title);
        tv.setTextSize(30);
        tv.setTextColor(k.display);
        tv.setTypeface(Ink.display(c));
        names.addView(tv);
        TextView b = pillButton(c, k, buttonLabel, onButton);
        LinearLayout.LayoutParams nl = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        LinearLayout.LayoutParams bl = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        if (buttonLeft) { bl.rightMargin = dp(c, 14); h.addView(b, bl); h.addView(names, nl); }
        else { h.addView(names, nl); h.addView(b, bl); }
        return h;
    }

    /** A box that keeps a 3:4 portrait shape (the page is 1860 x 2480). */
    static final class AspectBox extends FrameLayout {
        AspectBox(Context c) { super(c); }

        @Override
        protected void onMeasure(int w, int h) {
            int width = MeasureSpec.getSize(w);
            super.onMeasure(MeasureSpec.makeMeasureSpec(width, MeasureSpec.EXACTLY),
                    MeasureSpec.makeMeasureSpec(width * 4 / 3, MeasureSpec.EXACTLY));
        }
    }

    /** A single-choice dialog (instead of a Spinner); a tap picks and closes. */
    static void choose(Activity a, String title, String[] labels, int selected, IntConsumer onPick) {
        AlertDialog d = new AlertDialog.Builder(a).setTitle(title)
                .setSingleChoiceItems(labels, selected, (dlg, which) -> { dlg.dismiss(); onPick.accept(which); })
                .setNegativeButton("Cancel", null).show();
        Ink.bodyWeight(d);
    }
}
