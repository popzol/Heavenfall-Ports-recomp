package io.github.popzol.heavenfall;

import java.util.Arrays;
import java.util.Collections;
import java.util.List;

/**
 * The variants of Heavenfall's sets: the default (Single Screen on, HUD 100) and the sets that hold only what differs
 * from it, for the HUD sizes 90, 80, 70 and 60 and for Single Screen off (TwoScreens, HUD 100). A variant's set is
 * applied over its default set of the same MH XX state; the names are the release's ({@code HeavenfallBeta-android-USA
 * [-XX][-<Variant>].hfpatch}, editions.json's keys {@code usa}, {@code usa_xx}, {@code usa.HUD80}, {@code usa_xx.HUD80}).
 * The app's own copy of the names stays here, behind {@link #of} and {@link #setKey}: the release decides which exist
 * ({@link #effective}).
 */
public final class Variants {
    /** The default variant: today's set names. */
    public static final String DEFAULT = "";
    public static final String TWO_SCREENS = "TwoScreens";
    public static final int HUD_DEFAULT = 100;
    /** The HUD sizes the page offers, in percent, the default first. */
    public static final List<Integer> HUD_SIZES = Collections.unmodifiableList(Arrays.asList(100, 90, 80, 70, 60, 50));

    private Variants() {
    }

    public static boolean isHudSize(int percent) {
        return HUD_SIZES.contains(percent);
    }

    /**
     * The variant these options need: TwoScreens with Single Screen off (the HUD size has no say there), "HUD90" ...
     * "HUD50" for a smaller HUD, the default otherwise.
     */
    public static String of(HeavenfallOptions o) {
        if (!o.singleScreen) return TWO_SCREENS;
        return o.hudSize == HUD_DEFAULT ? DEFAULT : "HUD" + o.hudSize;
    }

    /** Every variant but the default, in the release's order. */
    public static List<String> others() {
        return Arrays.asList("HUD90", "HUD80", "HUD70", "HUD60", "HUD50", TWO_SCREENS);
    }

    /** A name the app knows (the default included). */
    public static boolean isKnown(String variant) {
        return DEFAULT.equals(variant) || others().contains(variant);
    }

    /** The key of editions.json's {@code sets}: {@code usa}, {@code usa_xx}, {@code usa.HUD80}, {@code usa_xx.HUD80}. */
    public static String setKey(String region, boolean withXx, String variant) {
        return setKey(region, withXx, false, variant);
    }

    public static String setKey(String region, boolean withXx, boolean withMh4g, String variant) {
        String base = region + (withXx ? "_xx" : "") + (withMh4g ? "_4g" : "");
        return variant == null || variant.isEmpty() ? base : base + "." + variant;
    }

    /**
     * The variant to install: {@code wanted} when the release carries its set ({@code carried}), else the default (the
     * release is older than the options, or made without it): the player is told by a note, never refused.
     */
    public static String effective(String wanted, boolean carried) {
        return wanted == null || wanted.isEmpty() || !carried ? DEFAULT : wanted;
    }
}
