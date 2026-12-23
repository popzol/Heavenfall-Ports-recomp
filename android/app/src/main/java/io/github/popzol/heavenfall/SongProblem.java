package io.github.popzol.heavenfall;

/** Why a file did not become a song, each with the sentence the player reads. */
public enum SongProblem {
    /** The finished song is over the limit. */
    LONG("hf_songs_fail_long"),
    SILENT("hf_songs_fail_silent"),
    /** Under the shortest loop. */
    SHORT("hf_songs_fail_short"),
    /** No audio in it, a kind this phone does not decode, a protected or damaged file. */
    UNREADABLE("hf_songs_fail_unreadable"),
    MEMORY("hf_songs_fail_memory"),
    SPACE("hf_songs_fail_space"),
    /** Every slot has a song. */
    FULL("hf_songs_full"),
    /** The song could not be made or kept, for a reason that is not the file's. */
    FAILED("hf_songs_fail_other");

    private final String key;

    SongProblem(String key) {
        this.key = key;
    }

    public Text text(SongSettings settings) {
        switch (this) {
            case LONG: return new Text(key, String.valueOf(settings.maxSeconds / 60));
            case SHORT: return new Text(key, String.valueOf(settings.minLoopSeconds));
            case FULL: return new Text(key, String.valueOf(settings.slots));
            default: return new Text(key);
        }
    }

    /** What the native call answered (hf_song.h's and hf_song_file.h's codes); null when the song is made. */
    public static SongProblem of(int status) {
        switch (status) {
            case 0: return null;
            case 1: return UNREADABLE;    // a rate or a length no song can have
            case 2: return MEMORY;
            case 4: return SILENT;
            case 5: return LONG;
            case 6: return SHORT;
            case -2: return SPACE;
            default: return FAILED;
        }
    }
}
