package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

/** The one-time tip about the phone's cleaner, and the hint's new words. */
public class CleanerTipTest {
    private final Tuning.KeepAlive keep = Support.tuning().keepAlive;

    /**
     * Catches (A20) a brand missing from the list (the player who lost the build had an Infinix, Transsion's), and a
     * name matched inside a longer word (a phone made by "Intel" is not an itel).
     */
    @Test
    public void theBrandsOfCleanersThatKillOnASwipe() {
        for (String maker : new String[] {"INFINIX MOBILITY LIMITED", "TECNO", "itel", "Xiaomi", "OPPO", "realme", "OnePlus", "vivo",
                "HUAWEI", "HONOR", "samsung", "Transsion Holdings"}) {
            assertTrue(maker, CleanerTip.matches(keep.cleanerBrands, maker));
        }
        assertTrue("the brand says Redmi, POCO or iQOO where the maker says Xiaomi or vivo",
                CleanerTip.matches(keep.cleanerBrands, "unknown", "Redmi")
                        && CleanerTip.matches(keep.cleanerBrands, "unknown", "POCO")
                        && CleanerTip.matches(keep.cleanerBrands, "unknown", "iQOO"));
        assertFalse(CleanerTip.matches(keep.cleanerBrands, "Google", "google"));
        assertFalse(CleanerTip.matches(keep.cleanerBrands, "Motorola", "motorola"));
        assertFalse("a part of a longer word", CleanerTip.matches(keep.cleanerBrands, "Intel Corporation"));
        assertFalse(CleanerTip.matches(keep.cleanerBrands, null, ""));
    }

    /** Catches a tip shown again after a whole build went by with it, or one shown on a brand that does not need it. */
    @Test
    public void dueOnlyOnTheBrandsAndOnlyUntilItWasShown() {
        assertTrue(CleanerTip.due(keep, false, "INFINIX", "Infinix"));
        assertFalse(CleanerTip.due(keep, true, "INFINIX", "Infinix"));
        assertFalse(CleanerTip.due(keep, false, "Google", "google"));
    }

    /** Catches the job's hint still asking the player to leave the app (the cleaner then ends the build). */
    @Test
    public void theHintNoLongerAsksToLeaveTheApp() {
        assertEquals("hf_job_tip_lock", ScreenTexts.JOB_TIP_LOCK.key);
        String en = Support.read("src/main/res/values/strings_heavenfall.xml");
        assertTrue(en.contains("You can use other apps, but don\\'t close Heavenfall from the recent apps. Keep it plugged in."));
        assertFalse("the old advice to leave the app", en.contains("You can leave the app"));
        String es = Support.read("src/main/res/values-es/strings_heavenfall.xml");
        assertTrue(es.contains("Puedes usar otras apps, pero no cierres Heavenfall desde las apps recientes."));
        assertFalse("the old advice to leave the app", es.contains("Puedes salir de la app"));
    }
}
