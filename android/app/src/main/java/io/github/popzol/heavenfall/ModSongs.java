package io.github.popzol.heavenfall;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;

/**
 * Whether the installed mod plays the player's own songs. No version number is needed for it: the mod's executable reads
 * the songs' index by its path, which stands in it as plain text.
 */
public final class ModSongs {
    private ModSongs() {
    }

    /** False for a mod from before the songs; true too when its executable cannot be read (nothing is said then). */
    public static boolean plays(File modDir, SongSettings settings) {
        byte[] path = ("rom:/" + settings.indexPath()).getBytes(StandardCharsets.US_ASCII);
        byte[] buffer = new byte[1 << 18];
        try (InputStream in = new FileInputStream(new File(modDir, "exefs/code.bin"))) {
            int kept = 0;
            for (int n; (n = in.read(buffer, kept, buffer.length - kept)) > 0; ) {
                int end = kept + n;
                if (holds(buffer, end, path)) return true;
                kept = Math.min(end, path.length - 1);
                System.arraycopy(buffer, end - kept, buffer, 0, kept);
            }
            return false;
        } catch (IOException e) {
            return true;
        }
    }

    private static boolean holds(byte[] data, int end, byte[] what) {
        for (int i = 0; i + what.length <= end; i++) {
            if (data[i] != what[0]) continue;
            int k = 1;
            while (k < what.length && data[i + k] == what[k]) k++;
            if (k == what.length) return true;
        }
        return false;
    }
}
