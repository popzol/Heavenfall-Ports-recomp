package io.github.popzol.heavenfall;

import java.nio.ByteBuffer;

/**
 * A decoder's samples as the song kernel takes them: 16 bits, little endian, one or two channels. The encodings are the
 * numbers of Android's {@code AudioFormat}; more than two channels are mixed into two.
 */
public final class SongPcm {
    public static final int BITS_16 = 2, BITS_8 = 3, FLOAT = 4, BITS_24 = 21, BITS_32 = 22;
    /** The share a centre or rear channel has in each side (-3 dB). */
    private static final float SIDE = 0.70710678f;

    private SongPcm() {
    }

    /** The bytes of one sample of one channel; 0 for an encoding this app does not read. */
    public static int bytesOf(int encoding) {
        switch (encoding) {
            case BITS_8: return 1;
            case BITS_16: return 2;
            case BITS_24: return 3;
            case FLOAT:
            case BITS_32: return 4;
            default: return 0;
        }
    }

    /** The channels {@link #convert} writes. */
    public static int channelsOut(int channels) {
        return channels == 1 ? 1 : 2;
    }

    /**
     * The whole frames of {@code in} (little endian, from its position to its limit) into {@code out} from its start; the
     * bytes written: 2 x {@link #channelsOut} a frame.
     */
    public static int convert(ByteBuffer in, int encoding, int channels, byte[] out) {
        int width = bytesOf(encoding), base = in.position(), at = 0;
        if (width == 0 || channels < 1) throw new IllegalArgumentException("encoding " + encoding + ", channels " + channels);
        int frames = in.remaining() / (width * channels);
        int[] sides = channels > 2 ? sides(channels) : null;
        for (int f = 0; f < frames; f++, base += width * channels) {
            if (sides == null) {
                for (int c = 0; c < channels; c++) at = put(out, at, sample(in, base + c * width, encoding));
                continue;
            }
            for (int side = 0; side < 2; side++) {
                float sum = sample(in, base + side * width, encoding), share = 1;
                for (int i = side; i < sides.length; i += 2) {
                    sum += SIDE * sample(in, base + sides[i] * width, encoding);
                    share += SIDE;
                }
                at = put(out, at, sum / share);
            }
        }
        return at;
    }

    /** The channels beside the front pair that go into the left and the right side, in turns, in Android's channel order. */
    private static int[] sides(int channels) {
        switch (channels) {
            case 3: return new int[] {2, 2};                    // front pair, centre
            case 4: return new int[] {2, 3};                    // front pair, rear pair
            case 5: return new int[] {2, 2, 3, 4};              // front pair, centre, rear pair
            case 6: return new int[] {2, 2, 4, 5};              // 5.1: the low effects channel is left out
            case 8: return new int[] {2, 2, 4, 5, 6, 7};        // 7.1
            default: return new int[0];                         // the front pair alone
        }
    }

    /** A sample in the 16-bit range. */
    private static float sample(ByteBuffer in, int at, int encoding) {
        switch (encoding) {
            case BITS_16: return (short) ((in.get(at) & 0xFF) | in.get(at + 1) << 8);
            case BITS_8: return ((in.get(at) & 0xFF) - 128) * 256;
            case BITS_24: return ((in.get(at) & 0xFF) << 8 | (in.get(at + 1) & 0xFF) << 16 | in.get(at + 2) << 24) / 65536f;
            default: break;
        }
        int bits = (in.get(at) & 0xFF) | (in.get(at + 1) & 0xFF) << 8 | (in.get(at + 2) & 0xFF) << 16 | in.get(at + 3) << 24;
        return encoding == FLOAT ? Float.intBitsToFloat(bits) * 32768f : bits / 65536f;
    }

    private static int put(byte[] out, int at, float value) {
        int v = Math.max(-32768, Math.min(32767, Math.round(value)));   // (a float that is not a number rounds to 0)
        out[at] = (byte) v;
        out[at + 1] = (byte) (v >> 8);
        return at + 2;
    }
}
