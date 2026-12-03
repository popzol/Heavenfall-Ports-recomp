package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.util.Collections;
import java.util.HashSet;
import java.util.Set;

import org.junit.Test;

public class SelfUpdateRulesTest {
    private static final String PKG = "io.github.popzol.heavenfall";

    private static Set<String> set(String... values) {
        return new HashSet<>(java.util.Arrays.asList(values));
    }

    private static UpdateFailure check(String apkPkg, long apkCode, Set<String> apkSigners, Set<String> own) {
        return SelfUpdateRules.check(PKG, 10000, own, apkPkg, apkCode, apkSigners);
    }

    /** Only this app, newer, signed by the very same certificates may replace it. */
    @Test
    public void theGoodApkPasses() {
        assertNull(check(PKG, 10001, set("a"), set("a")));
        assertNull(check(PKG, 10001, set("a", "b"), set("b", "a")));
    }

    @Test
    public void anotherAppIsRefused() {
        assertEquals(UpdateFailure.SELF_OTHER_APP, check(PKG + ".test", 10001, set("a"), set("a")));
        assertEquals(UpdateFailure.SELF_UNREADABLE, check(null, 10001, set("a"), set("a")));
    }

    /** The same version or an older one is refused (a downgrade is never an update). */
    @Test
    public void notNewerIsRefused() {
        assertEquals(UpdateFailure.SELF_NOT_NEWER, check(PKG, 10000, set("a"), set("a")));
        assertEquals(UpdateFailure.SELF_NOT_NEWER, check(PKG, 9999, set("a"), set("a")));
    }

    /** Another certificate, an extra one, a missing one, or none at all: refused before Android is asked. */
    @Test
    public void otherSignersAreRefused() {
        assertEquals(UpdateFailure.SELF_OTHER_SIGNER, check(PKG, 10001, set("x"), set("a")));
        assertEquals(UpdateFailure.SELF_OTHER_SIGNER, check(PKG, 10001, set("a", "x"), set("a")));
        assertEquals(UpdateFailure.SELF_OTHER_SIGNER, check(PKG, 10001, set("a"), set("a", "b")));
        assertEquals(UpdateFailure.SELF_OTHER_SIGNER, check(PKG, 10001, Collections.<String>emptySet(), set("a")));
        assertEquals(UpdateFailure.SELF_OTHER_SIGNER, check(PKG, 10001, null, set("a")));
        assertEquals(UpdateFailure.SELF_OTHER_SIGNER, check(PKG, 10001, Collections.<String>emptySet(),
                Collections.<String>emptySet()));
    }

    @Test
    public void certificateHashIsSha256Hex() {
        // SHA-256 of the empty input
        assertEquals("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
                SelfUpdateRules.certificateSha256(new byte[0]));
        assertTrue(Json.isSha256(SelfUpdateRules.certificateSha256(new byte[] {1, 2, 3})));
    }

    /** Every install result has its failure, the unknown ones the generic one. */
    @Test
    public void everyStatusHasAFailure() {
        assertEquals(UpdateFailure.SELF_INVALID, SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_INVALID, "x"));
        assertEquals(UpdateFailure.SELF_CONFLICT, SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_CONFLICT, "x"));
        assertEquals(UpdateFailure.SELF_STORAGE, SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_STORAGE, "x"));
        assertEquals(UpdateFailure.SELF_INCOMPATIBLE, SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_INCOMPATIBLE, "x"));
        assertEquals(UpdateFailure.SELF_NO_ANSWER, SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_TIMEOUT, "x"));
        assertEquals(UpdateFailure.SELF_FAILED, SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE, "x"));
        assertEquals(UpdateFailure.SELF_FAILED, SelfUpdateRules.forStatus(99, "x"));
    }

    /**
     * B367: HyperOS answers ABORTED "Permission denied" to the silent session the app commits for itself, with nobody
     * having been asked. That is the phone's refusal (SELF_REFUSED: the player is shown the installer button), never
     * "not confirmed, try again" (which sent the player out of the app again and again).
     */
    @Test
    public void aPhonesAbortIsARefusalNotThePlayersNo() {
        assertEquals(UpdateFailure.SELF_REFUSED, SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_ABORTED,
                "INSTALL_FAILED_ABORTED: Permission denied"));
        assertEquals(UpdateFailure.SELF_REFUSED, SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_ABORTED, null));
        assertEquals(UpdateFailure.SELF_REFUSED, SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_ABORTED, ""));
        assertEquals("a policy block is the phone's refusal as well", UpdateFailure.SELF_REFUSED,
                SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_BLOCKED, "INSTALL_FAILED_USER_RESTRICTED"));
    }

    /** AOSP's own text for a declined confirmation, or any abort after a confirmation was shown, is the player's no. */
    @Test
    public void aDeclinedConfirmationStaysAborted() {
        assertEquals(UpdateFailure.SELF_ABORTED, SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_ABORTED,
                "INSTALL_FAILED_ABORTED: User rejected permissions"));
        assertEquals(UpdateFailure.SELF_ABORTED, SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_ABORTED,
                "install_failed_aborted: USER REJECTED permissions"));
        assertEquals(UpdateFailure.SELF_ABORTED, SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_ABORTED,
                "INSTALL_FAILED_ABORTED: Permission denied", true));
        assertEquals(UpdateFailure.SELF_REFUSED, SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_ABORTED,
                "INSTALL_FAILED_ABORTED: Permission denied", false));
    }

    /** The brands that install by hand: compared lower-case with the brand and the manufacturer, either one. */
    @Test
    public void theBrandListChoosesTheByHandInstall() {
        java.util.List<String> brands = java.util.Arrays.asList("xiaomi", "redmi", "poco");
        assertTrue(SelfUpdateRules.installsByHand(brands, "POCO", "Xiaomi"));
        assertTrue(SelfUpdateRules.installsByHand(brands, "samsung", "Xiaomi"));
        assertTrue(SelfUpdateRules.installsByHand(brands, "Redmi", null));
        assertTrue(SelfUpdateRules.installsByHand(brands, null, "XIAOMI"));
        assertFalse(SelfUpdateRules.installsByHand(brands, "samsung", "samsung"));
        assertFalse(SelfUpdateRules.installsByHand(brands, "", ""));
        assertFalse(SelfUpdateRules.installsByHand(brands, null, null));
        assertFalse(SelfUpdateRules.installsByHand(java.util.Collections.<String>emptyList(), "xiaomi", "xiaomi"));
    }

    @Test
    public void buildStagesHaveFailures() {
        assertEquals(UpdateFailure.BUILD_SPACE, BuildFailures.forStage("space"));
        assertEquals(UpdateFailure.BUILD_MEMORY, BuildFailures.forStage("memory"));
        assertEquals(UpdateFailure.BUILD_TOOLS, BuildFailures.forStage("download"));
        assertEquals(UpdateFailure.BUILD_GAME_FILES, BuildFailures.forStage("extract"));
        assertEquals(UpdateFailure.BUILD_COMPILE, BuildFailures.forStage("link"));
        assertEquals(UpdateFailure.BUILD_INSTALL, BuildFailures.forStage("dest"));
        assertEquals(UpdateFailure.BUILD_FAILED, BuildFailures.forStage("something new"));
        assertEquals(UpdateFailure.BUILD_FAILED, BuildFailures.forStage(null));
    }
}
