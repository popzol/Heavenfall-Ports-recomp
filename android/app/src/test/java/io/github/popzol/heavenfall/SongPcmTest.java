package io.github.popzol.heavenfall;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Arrays;

import org.junit.Test;

/** A decoder's samples as the kernel takes them. */
public class SongPcmTest {
    private static short[] convert(ByteBuffer in, int encoding, int channels) {
        in.flip();
        byte[] out = new byte[in.remaining() * 4];
        int n = SongPcm.convert(in, encoding, channels, out);
        short[] samples = new short[n / 2];
        ByteBuffer.wrap(out).order(ByteOrder.LITTLE_ENDIAN).asShortBuffer().get(samples);
        return samples;
    }

    private static ByteBuffer buffer() {
        return ByteBuffer.allocate(256).order(ByteOrder.LITTLE_ENDIAN);
    }

    /** Catches noise from a wrong byte order, sign or scale in any encoding, and a full-scale float that wraps round. */
    @Test
    public void everyEncodingGivesTheSameSamples() {
        short[] want = {0, 256, -256, 32512, -32768};
        ByteBuffer b16 = buffer(), b8 = buffer(), b24 = buffer(), b32 = buffer(), real = buffer();
        for (short v : want) {
            b16.putShort(v);
            b8.put((byte) ((v >> 8) + 128));
            b24.put((byte) 0).putShort(v);
            b32.putInt(v << 16);
            real.putFloat(v / 32768f);
        }
        assertArrayEquals(want, convert(b16, SongPcm.BITS_16, 1));
        assertArrayEquals(want, convert(b8, SongPcm.BITS_8, 1));
        assertArrayEquals(want, convert(b24, SongPcm.BITS_24, 1));
        assertArrayEquals(want, convert(b32, SongPcm.BITS_32, 1));
        assertArrayEquals(want, convert(real, SongPcm.FLOAT, 1));
        ByteBuffer loud = buffer();
        loud.putFloat(1f).putFloat(-3f).putFloat(Float.NaN);
        assertArrayEquals(new short[] {32767, -32768, 0}, convert(loud, SongPcm.FLOAT, 1));
    }

    /** Catches the sides swapped, a surround file's voice (its centre) lost, a mix past full scale or a half frame taken. */
    @Test
    public void moreChannelsAreMixedIntoTwo() {
        ByteBuffer stereo = buffer();
        stereo.putShort((short) 1).putShort((short) 2).putShort((short) 3).putShort((short) 4).putShort((short) 5);
        assertArrayEquals(new short[] {1, 2, 3, 4}, convert(stereo, SongPcm.BITS_16, 2));
        for (int channels : new int[] {3, 4, 5, 6, 7, 8}) {
            ByteBuffer full = buffer(), left = buffer();
            for (int c = 0; c < channels; c++) {
                full.putShort((short) 32767);
                left.putShort((short) (c == 0 ? 20000 : 0));
            }
            for (short v : convert(full, SongPcm.BITS_16, channels)) assertEquals(channels + " channels", 32767, v, 1);
            short[] sides = convert(left, SongPcm.BITS_16, channels);
            assertEquals(2, sides.length);
            assertEquals(channels + " channels: " + Arrays.toString(sides), true, sides[0] > 5000 && sides[1] == 0);
        }
        ByteBuffer voice = buffer();
        for (int c = 0; c < 6; c++) voice.putShort((short) (c == 2 ? 20000 : 0));
        short[] both = convert(voice, SongPcm.BITS_16, 6);
        assertEquals(both[0], both[1]);
        assertEquals(true, both[0] > 5000);
    }
}
