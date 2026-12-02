package io.github.popzol.heavenfall;

/**
 * What an update job does about the save before it writes anything of the app or the mod ({@link UpdateRunner}): keeps
 * a copy of the save data the game uses, named after the version the update replaces ({@link UpdateBackups}). A copy
 * that cannot be made stops the update with {@link UpdateFailure#BACKUP_FAILED}; nothing to copy (no save yet) is not
 * a failure.
 */
public interface SaveBackup {
    /** No backup (a job whose caller has none: the tests of the other steps). */
    SaveBackup NONE = new SaveBackup() {
        @Override
        public void beforeUpdate(String modVersion, String appVersion) {
        }
    };

    /**
     * Keeps the save as it is now, for the update of the mod {@code modVersion} ("none" when no mod is recorded) and the
     * app {@code appVersion}, which are the versions being replaced.
     */
    void beforeUpdate(String modVersion, String appVersion) throws UpdateException;
}
