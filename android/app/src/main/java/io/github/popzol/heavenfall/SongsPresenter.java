package io.github.popzol.heavenfall;

import java.util.List;

/** The texts of More > My songs. */
public final class SongsPresenter {
    public static final Text TITLE = new Text(HomeModel.More.MY_SONGS.labelKey());
    /** When a change is heard. */
    public static final Text NEXT_START = new Text("hf_songs_next_start");
    public static final Text NONE = new Text("hf_songs_none");
    /** The songs' folder is switched off among the game's mods. */
    public static final Text OFF = new Text("hf_songs_off");
    public static final Text ADD = new Text("hf_songs_add");
    public static final Text RENAME = new Text("hf_songs_rename");
    public static final Text REMOVE = new Text("hf_songs_remove");
    public static final Text SAVE = new Text("hf_songs_save");
    public static final Text BROKEN = new Text("hf_songs_broken");
    public static final Text LOOP_TITLE = new Text("hf_songs_loop_title");
    public static final Text LOOP_TEXT = new Text("hf_songs_loop_text");
    public static final Text LOOP_WHOLE = new Text("hf_songs_loop_whole");
    public static final Text LOOP_AUTO = new Text("hf_songs_loop_auto");
    public static final Text READING = new Text("hf_songs_reading");
    public static final Text MAKING = new Text("hf_songs_making");
    /** Cancel was pressed while the kernel runs, which cannot be stopped: its song is thrown away when it ends. */
    public static final Text STOPPING = new Text("hf_songs_stopping");
    public static final Text REMOVE_TITLE = new Text("hf_songs_remove_title");
    public static final Text NO_PICKER = new Text("hf_songs_no_picker");
    public static final Text GAME_OPEN = new Text("hf_more_why_game_open");
    public static final Text JOB_RUNS = new Text("hf_more_why_job");
    /** A song is being made: what would end the app or take its memory waits. */
    public static final Text BUSY = new Text("hf_state_song");
    /** The installed mod is from before the songs. */
    public static final Text OLD_MOD = new Text("hf_songs_old_mod");

    private SongsPresenter() {
    }

    public static Text count(List<SongLibrary.Song> songs, SongSettings settings) {
        return new Text("hf_songs_count", String.valueOf(songs.size()), String.valueOf(settings.slots));
    }

    public static boolean full(List<SongLibrary.Song> songs, SongSettings settings) {
        return songs.size() >= settings.slots;
    }

    public static Text removeText(SongLibrary.Song song) {
        return new Text("hf_songs_remove_text", song.name);
    }

    /** The record of the songs cannot be read, or a later app wrote it: nothing is offered that would write over it. */
    public static Text damaged(boolean later) {
        return new Text(later ? "hf_songs_record_later" : "hf_songs_record_damaged");
    }

    /** The app was closed while the song was being made. */
    public static Text cut(String title) {
        return new Text("hf_songs_cut", title);
    }

    /** {@code fellBack}: the loop was to be found and none was, so the whole song repeats. */
    public static Text added(SongLibrary.Song song, boolean fellBack) {
        return new Text(fellBack ? "hf_songs_added_whole" : "hf_songs_added", song.name);
    }
}
