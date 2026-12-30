package com.mh4u.port;

import android.app.Activity;
import android.app.Dialog;
import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.util.DisplayMetrics;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.Window;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.Locale;

/**
 * The app's screens in the game's style (the colours and shapes of GameFolderActivity, SaveActivity and the rest):
 * wine-dark plates with a bronze edge, gold titles, cream text. notice() is the game-styled notice the screens use:
 * it never comes out wider than the screen, and its buttons stack when there are more than two, so a long label is
 * never cut.
 */
final class Look {
    // Heavenfall palette (kept across upstream 1.2's palette names so every screen stays wine/bronze/cream/gold)
    static final int WINE = Color.rgb(38, 18, 14), PANEL = Color.rgb(26, 12, 9), CREAM = Color.rgb(240, 228, 200);
    static final int GOLD = Color.rgb(226, 182, 92), BRONZE = Color.rgb(62, 38, 22), EDGE = Color.rgb(196, 150, 70);
    static final int ALERT = Color.rgb(255, 150, 120);
    // BEGIN heavenfall: a pad's focus ring (A22). The plate gets a thick gold edge and a lighter fill while it has the focus
    // (the D-pad and the left stick move it, A presses): the default ring is lost with the plate's own background
    static final int FOCUS_FILL = Color.rgb(96, 60, 30);
    // END heavenfall

    /** Upstream 1.2 palette aliases mapped to Heavenfall's palette. */
    static final int PAGE = WINE;
    static final int TEXT = CREAM;
    static final int DIM = Color.rgb(186, 174, 152);
    static final int BUTTON = BRONZE;
    static final int BUTTON_LIT = FOCUS_FILL;
    static final int GLOW = GOLD;
    static final int OFF = Color.rgb(142, 130, 114);

    private Look() {}

    static boolean es() { return "es".equals(Locale.getDefault().getLanguage()); }

    static int dp(Context c, int v) {
        return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, c.getResources().getDisplayMetrics());
    }

    static TextView text(Context c, CharSequence s, int sp, int color, boolean bold) {
        TextView t = new TextView(c);
        t.setText(s);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        return t;
    }

    static GradientDrawable plate(Context c, int fill, int radius) {
        return plate(c, fill, radius, EDGE, 2);
    }

    static GradientDrawable plate(Context c, int fill, int radius, int edge, int width) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fill);
        d.setStroke(dp(c, width), edge);
        d.setCornerRadius(dp(c, radius));
        return d;
    }

    // BEGIN heavenfall: a pad's focus ring (A22)
    static GradientDrawable focusPlate(Context c, int radius) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(FOCUS_FILL);
        d.setStroke(dp(c, 4), GOLD);
        d.setCornerRadius(dp(c, radius));
        return d;
    }

    /** The button's background: its plate, and the focus ring and a pressed plate when it is in focus or held. */
    static StateListDrawable buttonBackground(Context c) {
        StateListDrawable states = new StateListDrawable();
        states.addState(new int[] {android.R.attr.state_focused}, focusPlate(c, 6));
        states.addState(new int[] {android.R.attr.state_pressed}, focusPlate(c, 6));
        states.addState(new int[0], plate(c, BRONZE, 6));
        return states;
    }
    // END heavenfall

    /**
     * A button's face in every state: bronze plate with the gold edge; held or focused, lit bronze with a gold edge;
     * greyed while it does nothing. Call it after the label's colour is set.
     */
    static void dress(Button b, int radius) {
        Context c = b.getContext();
        StateListDrawable s = new StateListDrawable();
        s.addState(new int[] {-android.R.attr.state_enabled}, plate(c, BUTTON, radius, Color.argb(110, 196, 150, 70), 2));
        s.addState(new int[] {android.R.attr.state_pressed}, plate(c, BUTTON_LIT, radius, GLOW, 2));
        s.addState(new int[] {android.R.attr.state_focused}, plate(c, BUTTON_LIT, radius, GLOW, 3));
        s.addState(new int[] {}, plate(c, BUTTON, radius));
        b.setBackground(s);
        b.setDefaultFocusHighlightEnabled(false);
        b.setTextColor(new ColorStateList(new int[][] {{-android.R.attr.state_enabled}, {android.R.attr.state_pressed},
                {android.R.attr.state_focused}, {}}, new int[] {OFF, TEXT, TEXT, b.getCurrentTextColor()}));
    }

    static Button button(Context c, String s, boolean main) {
        Button b = new Button(c);
        b.setText(s);
        b.setAllCaps(false);
        b.setTextColor(main ? GOLD : CREAM);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        if (main) b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setBackground(buttonBackground(c));   // heavenfall: the plate with a focus ring (a pad)
        b.setDefaultFocusHighlightEnabled(false);
        b.setFocusable(true);
        b.setPadding(dp(c, 18), 0, dp(c, 18), 0);
        return b;
    }

    /**
     * (1.1) A button's place that grows with its label: at least minDp high, taller when the label takes two lines.
     * With a weight, as high as the row's tallest (its row not baseline aligned).
     */
    static LinearLayout.LayoutParams fit(Context c, Button b, int width, float weight, int minDp) {
        b.setMinHeight(dp(c, minDp));
        b.setMinimumHeight(dp(c, minDp));
        b.setPadding(b.getPaddingLeft(), dp(c, 6), b.getPaddingRight(), dp(c, 6));
        return weight > 0 ? new LinearLayout.LayoutParams(width, LinearLayout.LayoutParams.MATCH_PARENT, weight)
                          : new LinearLayout.LayoutParams(width, LinearLayout.LayoutParams.WRAP_CONTENT);
    }

    /** One button of a notice: its label, whether it is the main one (gold), and what it does (the notice closes first). */
    static final class Choice {
        final String label;
        final boolean main;
        final Runnable action;
        Choice(String label, boolean main, Runnable action) { this.label = label; this.main = main; this.action = action; }
    }

    /**
     * A notice over `a`: a gold title, the text (it scrolls on a short screen), then the choices. The system's Back
     * presses the last one; a touch outside does nothing. Shown at once; the dialog is returned.
     */
    static Dialog notice(Activity a, String title, CharSequence body, Choice... choices) {
        return notice(a, title, body, (Runnable) null, choices);
    }

    /** The same, where Back does {@code close} instead of pressing the last choice. */
    static Dialog notice(Activity a, String title, CharSequence body, Runnable close, Choice... choices) {
        Dialog d = new Dialog(a);
        d.requestWindowFeature(Window.FEATURE_NO_TITLE);
        d.setCancelable(false);
        LinearLayout box = new LinearLayout(a);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setBackground(plate(a, WINE, 8));
        box.setPadding(dp(a, 22), dp(a, 14), dp(a, 22), dp(a, 16));
        TextView head = text(a, title, 18, GOLD, true);
        head.setGravity(Gravity.CENTER);
        box.addView(head);
        View rule = new View(a);
        rule.setBackgroundColor(EDGE);
        LinearLayout.LayoutParams ruleSize = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(a, 1));
        ruleSize.setMargins(0, dp(a, 8), 0, dp(a, 10));
        box.addView(rule, ruleSize);
        TextView t = text(a, body, 15, CREAM, false);
        t.setLineSpacing(dp(a, 2), 1);
        ScrollView scroll = new ScrollView(a);
        scroll.addView(t);
        box.addView(scroll, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));
        LinearLayout row = new LinearLayout(a);
        boolean stacked = choices.length > 2;
        row.setOrientation(stacked ? LinearLayout.VERTICAL : LinearLayout.HORIZONTAL);
        row.setBaselineAligned(false);  // (its buttons as high as the tallest: Look.fit)
        row.setPadding(0, dp(a, 12), 0, 0);
        Button first = null;
        for (Choice ch : choices) {
            Button b = button(a, ch.label, ch.main);
            b.setOnClickListener(v -> {
                d.dismiss();
                if (ch.action != null) ch.action.run();
            });
            LinearLayout.LayoutParams lp = stacked ? fit(a, b, LinearLayout.LayoutParams.MATCH_PARENT, 0, 44) : fit(a, b, 0, 1, 46);
            lp.setMargins(stacked ? 0 : dp(a, 5), dp(a, stacked ? 3 : 0), stacked ? 0 : dp(a, 5), dp(a, stacked ? 3 : 0));
            row.addView(b, lp);
            if (first == null) first = b;
        }
        box.addView(row);
        final Choice last = choices.length > 0 ? choices[choices.length - 1] : null;
        d.setOnKeyListener((dlg, key, event) -> {  // (Back, or a pad's B: the last choice, "Cancel" / "Later" / "Exit"; A presses the one in focus)
            if (key == KeyEvent.KEYCODE_BUTTON_A) {   // heavenfall (A22): the framework leaves A to the app
                View focus = d.getCurrentFocus();
                if (focus == null || !focus.isEnabled()) return false;
                if (event.getAction() == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0) focus.setPressed(true);
                if (event.getAction() == KeyEvent.ACTION_UP) {
                    focus.setPressed(false);
                    focus.performClick();
                }
                return true;
            }
            if (key != KeyEvent.KEYCODE_BACK && key != KeyEvent.KEYCODE_BUTTON_B && key != KeyEvent.KEYCODE_ESCAPE) return false;
            if (event.getAction() == KeyEvent.ACTION_UP && (close != null || last != null)) {
                d.dismiss();
                Runnable back = close != null ? close : last.action;
                if (back != null) back.run();
            }
            return true;
        });
        d.setContentView(box);
        Window w = d.getWindow();
        if (w != null) {
            w.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
            DisplayMetrics m = a.getResources().getDisplayMetrics();
            w.setLayout(Math.min(dp(a, 600), (int) (m.widthPixels * .92f)), android.view.WindowManager.LayoutParams.WRAP_CONTENT);
        }
        // (a box taller than the screen: the window's height is at most the screen's, and the text shrinks and scrolls
        // while the buttons stay: the weighted ScrollView takes what is left)
        d.show();
        if (first != null) first.requestFocus();  // (a pad: A presses the first)
        return d;
    }
}
