package org.b1051c.einkctl;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.SeekBar;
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
        private final int titleSp;
        private boolean wrap, optionalSub;
        private static final int TITLE_MIN = 13, SUB_MAX = 13, SUB_MIN = 10;

        Card(Context c, Ink.Pal k, String t, String s, float radiusDp, int titleSp) {
            super(c);
            this.k = k;
            this.radius = radiusDp;
            this.titleSp = titleSp;
            setOrientation(VERTICAL);
            setGravity(Gravity.CENTER_VERTICAL);
            setClickable(true);
            setPadding(dp(c, 9), dp(c, 8), dp(c, 9), dp(c, 8));
            title = new TextView(c);
            title.setText(t);
            title.setTextSize(titleSp);
            title.setTypeface(Ink.font(c, 600));
            fit(title, titleSp, 10);
            addView(title);
            sub = new TextView(c);
            sub.setTextSize(13);
            sub.setTypeface(Ink.mutedFont(c));
            fit(sub, 13, 10);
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

        /** Let the title wrap (up to 3 lines) instead of shrinking on one line (long app names). */
        void wrapTitle() {
            wrap = true;
            title.setAutoSizeTextTypeWithDefaults(TextView.AUTO_SIZE_TEXT_TYPE_NONE);
            title.setTextSize(15);
            title.setMaxLines(2);
            title.setEllipsize(android.text.TextUtils.TruncateAt.END);
            sub.setAutoSizeTextTypeWithDefaults(TextView.AUTO_SIZE_TEXT_TYPE_NONE);
            sub.setTextSize(SUB_MAX);
        }

        /** The subtitle is hidden when it does not fit on one line at the group's smallest size. */
        void optionalSub() { optionalSub = true; }

        /** Largest whole sp (max down to min) at which the text fits on one line in the card's width. */
        private int fitSp(TextView tv, int max, int min) {
            CharSequence t = tv.getText();
            int avail = getMeasuredWidth() - getPaddingLeft() - getPaddingRight();
            if (t == null || t.length() == 0 || avail <= 0) return max;
            android.text.TextPaint tp = new android.text.TextPaint(tv.getPaint());
            float sd = getResources().getDisplayMetrics().scaledDensity;
            for (int sp = max; sp > min; sp--) {
                tp.setTextSize(sp * sd);
                if (tp.measureText(t, 0, t.length()) <= avail) return sp;
            }
            return min;
        }

        private boolean subFits(int sp) {
            CharSequence t = sub.getText();
            android.text.TextPaint tp = new android.text.TextPaint(sub.getPaint());
            tp.setTextSize(sp * getResources().getDisplayMetrics().scaledDensity);
            return tp.measureText(t, 0, t.length()) <= getMeasuredWidth() - getPaddingLeft() - getPaddingRight();
        }

        /** Make every card under g use the same title size and the same subtitle size: the largest at which every
         *  one fits on one line (titles never below 13 sp; subtitles down to 10). Cards that wrap are left alone. */
        static void unify(ViewGroup g) {
            java.util.ArrayList<Card> cs = new java.util.ArrayList<>();
            collect(g, cs);
            int t = Integer.MAX_VALUE, sb = SUB_MAX, tmax = 0;
            for (Card c : cs) {
                if (c.wrap) continue;
                t = Math.min(t, c.fitSp(c.title, c.titleSp, TITLE_MIN));
                tmax = Math.max(tmax, c.titleSp);
            }
            if (t == Integer.MAX_VALUE) return;
            for (Card c : cs) {
                if (c.wrap || c.sub.getVisibility() == GONE && !c.optionalSub) continue;
                if (c.optionalSub && c.sub.getText().length() > 0) c.sub.setVisibility(VISIBLE);
                if (c.sub.getVisibility() == VISIBLE && !(c.optionalSub && !c.subFits(SUB_MIN)))
                    sb = Math.min(sb, c.fitSp(c.sub, SUB_MAX, SUB_MIN));
            }
            for (Card c : cs) {
                if (c.wrap) continue;
                c.title.setAutoSizeTextTypeWithDefaults(TextView.AUTO_SIZE_TEXT_TYPE_NONE);
                c.title.setTextSize(t);
                c.sub.setAutoSizeTextTypeWithDefaults(TextView.AUTO_SIZE_TEXT_TYPE_NONE);
                c.sub.setTextSize(sb);
                if (c.optionalSub && c.sub.getText().length() > 0)
                    c.sub.setVisibility(c.subFits(sb) ? VISIBLE : GONE);
            }
        }

        /** Pills (pillButton) in the same group get one size too. */
        static void unifyPills(ViewGroup g) {
            java.util.ArrayList<TextView> ps = new java.util.ArrayList<>();
            collectPills(g, ps);
            if (ps.size() < 2) return;
            int best = 16;
            for (TextView b : ps) {
                int avail = b.getMeasuredWidth() - b.getPaddingLeft() - b.getPaddingRight();
                if (avail <= 0) continue;
                android.text.TextPaint tp = new android.text.TextPaint(b.getPaint());
                float sd = b.getResources().getDisplayMetrics().scaledDensity;
                int sp = 16;
                for (; sp > TITLE_MIN; sp--) {
                    tp.setTextSize(sp * sd);
                    if (tp.measureText(b.getText(), 0, b.getText().length()) <= avail) break;
                }
                best = Math.min(best, sp);
            }
            for (TextView b : ps) {
                b.setAutoSizeTextTypeWithDefaults(TextView.AUTO_SIZE_TEXT_TYPE_NONE);
                b.setTextSize(best);
            }
        }

        private static void collectPills(ViewGroup g, java.util.List<TextView> out) {
            for (int i = 0; i < g.getChildCount(); i++) {
                View v = g.getChildAt(i);
                if (v instanceof TextView && "pill".equals(v.getTag())) out.add((TextView) v);
                else if (v instanceof ViewGroup) collectPills((ViewGroup) v, out);
            }
        }

        private static void collect(ViewGroup g, java.util.List<Card> out) {
            for (int i = 0; i < g.getChildCount(); i++) {
                View v = g.getChildAt(i);
                if (v instanceof Card) out.add((Card) v);
                else if (v instanceof ViewGroup) collect((ViewGroup) v, out);
            }
        }

        /** Limit the subtitle to n lines (ellipsized). */
        void subLines(int n) {
            sub.setMaxLines(n);
            sub.setEllipsize(android.text.TextUtils.TruncateAt.END);
        }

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

    /** One line that shrinks (maxSp down to minSp) instead of wrapping. */
    static void fit(TextView tv, int maxSp, int minSp) {
        tv.setMaxLines(1);
        tv.setEllipsize(android.text.TextUtils.TruncateAt.END);
        tv.setAutoSizeTextTypeUniformWithConfiguration(minSp, maxSp, 1, android.util.TypedValue.COMPLEX_UNIT_SP);
    }

    /** Split a name into {title, subtitle} for cards: "A2 (black/white)" -> A2 / Black and white, "Same as the app" ->
     *  App mode / Same as the app, "Same as typing" -> As typing / Same as typing mode, "X (Y)" -> X / Y. */
    static String[] titleSub(String n) {
        switch (n) {
            case "A2 (black/white)": return new String[] {"A2", "Black and white"};
            case "Same as the app": return new String[] {"App mode", "Same as the app"};
            case "Same as typing": return new String[] {"As typing", "Same as typing mode"};
            default:
        }
        int i = n.indexOf(" (");
        if (i > 0 && n.endsWith(")")) {
            String s = n.substring(i + 2, n.length() - 1);
            return new String[] {n.substring(0, i), Character.toUpperCase(s.charAt(0)) + s.substring(1)};
        }
        return new String[] {n, null};
    }

    /** card(title, subtitle, selected, onClick): a selectable option box. */
    static Card card(Context c, Ink.Pal k, String title, String subtitle, boolean selected, Runnable onClick) {
        Card x = new Card(c, k, title, subtitle, 14, 17);
        x.set(selected);
        x.setOnClickListener(v -> onClick.run());
        return x;
    }

    /** toggleCard(title, subtitle, on, onToggle): a full-width on/off card; it flips itself and reports the new value. */
    static Card toggleCard(Context c, Ink.Pal k, String title, String subtitle, boolean on, Consumer<Boolean> onToggle) {
        Card x = new Card(c, k, title, subtitle, 14, 17);
        x.setMinimumHeight(dp(c, 64));
        x.set(on);
        x.setOnClickListener(v -> { x.set(!x.isOn()); onToggle.accept(x.isOn()); });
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

    /** Equal-width cells in one row. heightDp is a minimum: the row grows to its tallest cell (larger display
     *  density, longer labels), and every cell is stretched to that height. */
    static LinearLayout row(Context c, int gapDp, int heightDp, View... cells) {
        LinearLayout r = new LinearLayout(c);
        r.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < cells.length; i++) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, heightDp > 0 ? LinearLayout.LayoutParams.MATCH_PARENT : LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
            if (heightDp > 0) cells[i].setMinimumHeight(dp(c, heightDp));
            if (i > 0) lp.leftMargin = dp(c, gapDp);
            r.addView(cells[i], lp);
        }
        return r;
    }

    /** A vertical stack whose rows are all as tall as the tallest one (a card with a subtitle next to plain ones). */
    static final class EqualRows extends LinearLayout {
        EqualRows(Context c) { super(c); }

        @Override
        protected void onMeasure(int w, int h) {
            int n = getChildCount();
            for (int i = 0; i < n; i++) getChildAt(i).getLayoutParams().height = LayoutParams.WRAP_CONTENT;
            super.onMeasure(w, h);
            Card.unify(this);
            Card.unifyPills(this);
            super.onMeasure(w, h);
            int max = 0;
            for (int i = 0; i < n; i++) max = Math.max(max, getChildAt(i).getMeasuredHeight());
            for (int i = 0; i < n; i++) getChildAt(i).getLayoutParams().height = max;
            super.onMeasure(w, h);
        }
    }

    /** Cells in `cols` columns, rows of equal height; the last row's cells share the full width (no orphan cell). */
    static LinearLayout grid(Context c, int cols, int gapDp, int cellHeightDp, View... cells) {
        return grid(c, cols, gapDp, cellHeightDp, true, cells);
    }

    /** fillLast false keeps a short last row at column width (long app lists). */
    static LinearLayout grid(Context c, int cols, int gapDp, int cellHeightDp, boolean fillLast, View... cells) {
        LinearLayout g = new EqualRows(c);
        g.setOrientation(LinearLayout.VERTICAL);
        for (int i = 0; i < cells.length; i += cols) {
            int n = fillLast ? Math.min(cols, cells.length - i) : cols;
            View[] part = new View[n];
            for (int j = 0; j < n; j++) part[j] = i + j < cells.length ? cells[i + j] : new View(c);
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
        fit(b, 16, 12);
        b.setTag("pill");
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
        LinearLayout.LayoutParams nl = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        LinearLayout.LayoutParams bl = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        if (buttonLabel == null) { h.addView(names, nl); return h; }
        TextView b = pillButton(c, k, buttonLabel, onButton);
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

    // ---- additions for E-Ink Control ------------------------------------------------------------------------

    /** LayoutParams helper: match-parent width, fixed height in dp (0 = wrap), top margin in dp. */
    static LinearLayout.LayoutParams lp(Context c, int heightDp, int topDp) {
        LinearLayout.LayoutParams l = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
                heightDp > 0 ? dp(c, heightDp) : LinearLayout.LayoutParams.WRAP_CONTENT);
        l.topMargin = dp(c, topDp);
        return l;
    }

    /** A pill in the primary look (bordeaux fill, cream text). */
    static TextView primaryButton(Context c, Ink.Pal k, String t, Runnable onClick) {
        TextView b = pillButton(c, k, t, onClick);
        b.setBackground(Ink.pill(c, k, k.primary, 999));
        b.setTextColor(k.onPrimary);
        return b;
    }

    /** Two columns side by side; out[0] = left, out[1] = right. */
    static LinearLayout twoCols(Context c, float leftWeight, LinearLayout[] out) {
        LinearLayout body = new LinearLayout(c);
        body.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < 2; i++) {
            LinearLayout col = new LinearLayout(c);
            col.setOrientation(LinearLayout.VERTICAL);
            LinearLayout.LayoutParams l = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT,
                    i == 0 ? leftWeight : 1f - leftWeight);
            if (i == 0) l.rightMargin = dp(c, 18);
            body.addView(col, l);
            out[i] = col;
        }
        return body;
    }

    /** A grid of selectable cards with single selection; onPick runs only when the choice changes. */
    static final class Choices extends LinearLayout {
        final Card[] cards;
        int cur;

        Choices(Context c, Ink.Pal k, String[] titles, String[] subs, int cur, int cols, int cellDp, IntConsumer onPick) {
            super(c);
            setOrientation(VERTICAL);
            this.cur = cur;
            cards = new Card[titles.length];
            for (int i = 0; i < cards.length; i++) {
                final int idx = i;
                String[] ts = subs == null ? titleSub(titles[i]) : new String[] {titles[i], subs[i]};
                cards[i] = card(c, k, ts[0], ts[1], i == cur, () -> {
                    if (idx == this.cur) return;
                    select(idx);
                    onPick.accept(idx);
                });
            }
            addView(grid(c, cols, 10, cellDp, cards));
        }

        /** Subtitles that do not fit on one line at the group's size are hidden instead of cut. */
        Choices optionalSubs() {
            for (Card c : cards) c.optionalSub();
            return this;
        }

        /** Move the selected look without calling onPick. */
        void select(int i) {
            cur = i;
            for (int j = 0; j < cards.length; j++) cards[j].set(j == i);
        }
    }

    static Choices choices(Context c, Ink.Pal k, String[] titles, String[] subs, int cur, int cols, int cellDp, IntConsumer onPick) {
        return new Choices(c, k, titles, subs, cur, cols, cellDp, onPick);
    }

    /** One row of equal pill chips, single selection (the selected one looks like a selected chip). */
    static LinearLayout tabs(Context c, Ink.Pal k, String[] labels, int selected, IntConsumer onSelect) {
        Card[] cs = new Card[labels.length];
        for (int i = 0; i < cs.length; i++) {
            final int idx = i;
            cs[i] = new Card(c, k, labels[i], null, 999, 16);
            cs[i].setGravity(Gravity.CENTER);
            cs[i].centerText();
            cs[i].set(i == selected);
            cs[i].setOnClickListener(v -> {
                for (int j = 0; j < cs.length; j++) cs[j].set(j == idx);
                onSelect.accept(idx);
            });
        }
        LinearLayout g = new EqualRows(c);
        g.setOrientation(LinearLayout.VERTICAL);
        g.addView(row(c, 8, 50, cs), new LinearLayout.LayoutParams(-1, -2));
        return g;
    }

    /** A labelled badge slider: the value is saved to prefs {@code key} and {@code cb} runs on touch release
     *  (one e-ink refresh, not dozens), or 400 ms after the last change from keyboard / TalkBack / Switch Access. */
    static final class Slider extends LinearLayout {
        final SeekBar bar;
        final TextView text;
        private Runnable pending;                                    // the debounced save of a non-touch change

        /** Set the value from code (a preset was chosen): drops a save still waiting from an earlier non-touch change
         *  (keyboard / TalkBack: 400 ms debounce), which would otherwise run after the new value and its callback
         *  (Custom) was applied. Writes nothing itself. */
        void setValue(int v) {
            if (pending != null) bar.removeCallbacks(pending);
            bar.setProgress(v);
        }

        Slider(Context c, Ink.Pal k, SharedPreferences p, String label, String key, int min, int max, int def, int fill, IntConsumer cb) {
            super(c);
            setOrientation(VERTICAL);
            text = new TextView(c);
            text.setText(label + ": " + p.getInt(key, def));
            text.setTextSize(16);
            fit(text, 16, 12);
            text.setTextColor(k.ink);
            text.setTypeface(Ink.font(c, 400));
            text.setPadding(dp(c, 2), dp(c, 6), 0, 0);
            addView(text);
            SeekBar sb = new SeekBar(c);
            bar = sb;
            sb.setMin(min);
            sb.setMax(max);
            sb.setProgress(p.getInt(key, def));
            Ink.styleSeekBar(sb, k, fill);
            sb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                private boolean touching;
                private final Runnable apply = () -> { p.edit().putInt(key, sb.getProgress()).apply(); cb.accept(sb.getProgress()); };
                { pending = apply; }
                @Override public void onProgressChanged(SeekBar s, int v, boolean user) {
                    text.setText(label + ": " + v);
                    if (user && !touching) { s.removeCallbacks(apply); s.postDelayed(apply, 400); }
                }
                @Override public void onStartTrackingTouch(SeekBar s) { touching = true; s.removeCallbacks(apply); }
                @Override public void onStopTrackingTouch(SeekBar s) { touching = false; apply.run(); }
            });
            addView(sb);
        }
    }

    static Slider slider(Context c, Ink.Pal k, SharedPreferences p, String label, String key, int min, int max, int def, int fill, IntConsumer cb) {
        return new Slider(c, k, p, label, key, min, max, def, fill, cb);
    }

    /** The test card: color bars, a 16-step gray ramp, a smooth gradient, sample text (black on white, white on black). */
    static final class SampleView extends View {
        private final Ink.Pal k;
        private final boolean compact;
        private final Paint paint = new Paint();
        private final Typeface face;
        private final float d;

        SampleView(Context c, Ink.Pal k, boolean compact) {
            super(c);
            this.k = k;
            this.compact = compact;
            this.d = c.getResources().getDisplayMetrics().density;
            this.face = Ink.font(c, 400);
            paint.setAntiAlias(true);
        }

        // heights in dp
        private float barsH() { return compact ? 44 : 96; }
        private float rampH() { return compact ? 24 : 56; }
        private float gradH() { return compact ? 16 : 40; }
        private float textH() { return compact ? 52 : 84; }
        private float gap() { return compact ? 4 : 8; }

        @Override
        protected void onMeasure(int w, int h) {
            float total = barsH() + rampH() + gradH() + (compact ? 0 : 40) + 2 * textH() + (compact ? 4 : 5) * gap();
            setMeasuredDimension(MeasureSpec.getSize(w), Math.round(total * d));
        }

        @Override
        protected void onDraw(Canvas cv) {
            float w = getWidth(), y = 0, g = gap() * d;
            paint.setStyle(Paint.Style.FILL);
            // saturated bars: R G B C M Y + the palette's brand colors
            int[] bars = {0xFFFF0000, 0xFF00FF00, 0xFF0000FF, 0xFF00FFFF, 0xFFFF00FF, 0xFFFFFF00,
                    getContext().getColor(R.color.teal), getContext().getColor(R.color.gold),
                    getContext().getColor(R.color.steel), getContext().getColor(R.color.bordeaux)};
            float bw = w / bars.length;
            for (int i = 0; i < bars.length; i++) {
                paint.setColor(bars[i]);
                cv.drawRect(i * bw, y, (i + 1) * bw, y + barsH() * d, paint);
            }
            y += barsH() * d + g;
            // 16 neutral grays, 0x00 .. 0xFF in steps of 17 (R = G = B)
            float rw = w / 16f;
            for (int i = 0; i < 16; i++) {
                int v = i * 17;
                paint.setColor(0xFF000000 | v << 16 | v << 8 | v);
                cv.drawRect(i * rw, y, (i + 1) * rw, y + rampH() * d, paint);
            }
            y += rampH() * d + g;
            // smooth color gradient
            paint.setShader(new LinearGradient(0, 0, w, 0, new int[] {0xFFFF0000, 0xFFFFFF00, 0xFF00FF00, 0xFF00FFFF,
                    0xFF0000FF, 0xFFFF00FF, 0xFFFF0000}, null, Shader.TileMode.CLAMP));
            cv.drawRect(0, y, w, y + gradH() * d, paint);
            paint.setShader(null);
            y += gradH() * d + g;
            if (!compact) {                                          // large only: a smooth black to white strip
                paint.setShader(new LinearGradient(0, 0, w, 0, 0xFF000000, 0xFFFFFFFF, Shader.TileMode.CLAMP));
                cv.drawRect(0, y, w, y + 40 * d, paint);
                paint.setShader(null);
                y += 40 * d + g;
            }
            // text: black on white, then white on black
            float[] sizes = compact ? new float[] {17, 11} : new float[] {26, 16, 12};
            for (int blk = 0; blk < 2; blk++) {
                int bg = blk == 0 ? 0xFFFFFFFF : 0xFF000000, fg = blk == 0 ? 0xFF000000 : 0xFFFFFFFF;
                paint.setColor(bg);
                cv.drawRect(0, y, w, y + textH() * d, paint);
                if (blk == 0) {                                      // keep the white block visible on a white card
                    paint.setStyle(Paint.Style.STROKE);
                    paint.setStrokeWidth(d);
                    paint.setColor(0xFF000000);
                    cv.drawRect(0.5f * d, y + 0.5f * d, w - 0.5f * d, y + textH() * d - 0.5f * d, paint);
                    paint.setStyle(Paint.Style.FILL);
                }
                paint.setColor(fg);
                paint.setTypeface(face);
                float ty = y + 4 * d;
                for (float sp : sizes) {
                    String line = blk == 0 ? "Quick brown fox 0123" : "Jumps over a lazy dog";
                    paint.setTextSize(sp * d);
                    float room = w - 12 * d, wide = paint.measureText(line);   // same 6 dp margin on both sides
                    if (wide > room) paint.setTextSize(sp * d * room / wide);  // shrink to fit: no clipped last character
                    ty += sp * d * 1.05f;
                    cv.drawText(line, 6 * d, ty, paint);
                    ty += sp * d * 0.2f;
                }
                y += textH() * d + g;
            }
        }
    }

    /** The test card in a card frame like Lock & Sleep's preview (6 dp radius, 4 dp padding). */
    static View sample(Context c, Ink.Pal k, boolean compact) {
        FrameLayout box = new FrameLayout(c);
        box.setBackground(Ink.shape(c, k.card, 6, k.line));
        int p = dp(c, 4);
        box.setPadding(p, p, p, p);
        box.addView(new SampleView(c, k, compact), new FrameLayout.LayoutParams(-1, -2));
        return box;
    }
}
