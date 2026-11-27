package io.github.popzol.heavenfall;

/** The fixed texts the screens use outside the presenters' lists (titles, dialogs, the folder chooser). */
public final class ScreenTexts {
    private ScreenTexts() {
    }

    public static final Text MORE_TITLE = new Text("hf_more_title");
    public static final Text BACK = new Text("hf_btn_back");
    public static final Text CONTINUE = new Text("hf_btn_continue");
    public static final Text CANCEL = new Text("hf_btn_cancel");
    /** Shown under the bar while a job runs. */
    public static final Text JOB_HINT = new Text("hf_job_hint");
    /** Under the bar of a build, once, on a brand whose cleaner ends apps swiped from the recent apps. */
    public static final Text JOB_TIP_LOCK = new Text("hf_job_tip_lock");
    /** Above the bar of a build Home started by itself after the phone cut it. */
    public static final Text JOB_RESUMED = new Text("hf_job_resumed");
    /** The question before the app asks Android to leave it out of battery optimisation; its button asks. */
    public static final Text BATTERY_TITLE = new Text("hf_battery_title");
    public static final Text BATTERY_TEXT = new Text("hf_battery_text");
    public static final Text ALLOW_BATTERY = new Text("hf_btn_allow_battery");
    /** The question before the app asks Android to allow installs. */
    public static final Text ALLOW_TITLE = new Text("hf_allow_installs_title");
    public static final Text ALLOW_TEXT = new Text("hf_allow_installs_text");
    public static final Text ALLOW = new Text("hf_btn_allow");
    public static final Text NOT_NOW = new Text("hf_btn_not_now");
    /** The question before the app asks Android to show notifications (Android 13 and later); its button asks. */
    public static final Text NOTIFY_TITLE = new Text("hf_notify_title");
    public static final Text NOTIFY_TEXT = new Text("hf_notify_text");
    public static final Text ALLOW_NOTIFICATIONS = new Text("hf_btn_allow_notifications");
    /** Resume's Discard: its question, its button and what a Discard that could not delete everything says. */
    public static final Text DISCARD_TITLE = new Text("hf_discard_title");
    public static final Text DISCARD_TEXT = new Text("hf_discard_text");
    public static final Text DISCARD = new Text("hf_btn_discard");
    public static final Text DISCARD_FAILED = new Text("hf_toast_discard_failed");
    /** The folder chooser: its title, the line for a folder that holds a game file, the line for the others. */
    public static final Text FOLDER_TITLE = new Text("hf_folder_title");
    public static final Text FOLDER_HERE = new Text("hf_folder_here");
    public static final Text FOLDER_LOOK = new Text("hf_folder_look");
    public static final Text FOLDER_FAILED = new Text("hf_toast_folder_failed");
    public static final Text LANGUAGE_TITLE = new Text("hf_lang_title");
    /** More > Controllers: how to connect a controller, what it does in the game, and the controllers connected now. */
    public static final Text PAD_TITLE = new Text("hf_pad_title");
    public static final Text PAD_TEXT = new Text("hf_pad_text");
    public static final Text PAD_NONE = new Text("hf_pad_none");
    public static final Text BLUETOOTH = new Text("hf_btn_bluetooth");
    public static final Text CLOSE = new Text("hf_btn_close");
    /** What the assistant says when every required step is right. */
    public static final Text ASSISTANT_DONE_TEXT = new Text("hf_assistant_done_text");

    /** The line with the app's version and the installed mod's ("-" when none). */
    public static Text versions(String appVersion, Installed installed) {
        return new Text("hf_home_versions", appVersion.isEmpty() ? "-" : appVersion,
                installed == null ? "-" : installed.modVersion);
    }
}
