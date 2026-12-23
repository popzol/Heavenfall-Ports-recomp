package io.github.popzol.heavenfall.app;

import android.content.Context;
import android.media.MediaCodec;
import android.media.MediaExtractor;
import android.media.MediaFormat;
import android.net.Uri;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.concurrent.atomic.AtomicBoolean;

import io.github.popzol.heavenfall.SongPcm;
import io.github.popzol.heavenfall.SongProblem;
import io.github.popzol.heavenfall.Tuning;

/**
 * The first audio track of a file (an audio file or a video) decoded by the phone's own codecs into a file of 16-bit
 * samples, one or two channels. The samples never stay in memory: ten minutes are about 115 MB.
 */
final class SongDecoder {
    private static final long WAIT_US = 10_000;
    private static final int SPACE_EVERY = 8 << 20;

    interface Progress {
        /** How much of the file is read, 0 to 1000; never called for a file that does not say how long it is. */
        void at(int permille);
    }

    /** Why the file cannot be a song. */
    static final class ProblemException extends Exception {
        final SongProblem problem;

        ProblemException(SongProblem problem, String detail) {
            super(detail);
            this.problem = problem;
        }

        ProblemException(SongProblem problem, Throwable cause) {
            super(cause);
            this.problem = problem;
        }
    }

    static final class CancelledException extends Exception {
    }

    /** What the file of samples holds. */
    static final class Decoded {
        final long frames;
        final int rate, channels;

        Decoded(long frames, int rate, int channels) {
            this.frames = frames;
            this.rate = rate;
            this.channels = channels;
        }
    }

    private final File out;
    private final Tuning.Songs tuning;
    private final AtomicBoolean cancel;
    private final Progress progress;

    private FileOutputStream stream;
    private byte[] buffer = new byte[0];
    private int rate, channels, encoding;   // of what the decoder gives; 0: not known yet
    private long frames, sinceSpace;

    private SongDecoder(File out, Tuning.Songs tuning, AtomicBoolean cancel, Progress progress) {
        this.out = out;
        this.tuning = tuning;
        this.cancel = cancel;
        this.progress = progress;
    }

    static Decoded decode(Context c, Uri source, File out, Tuning.Songs tuning, AtomicBoolean cancel, Progress progress)
            throws ProblemException, CancelledException {
        return new SongDecoder(out, tuning, cancel, progress).run(c, source);
    }

    private Decoded run(Context c, Uri source) throws ProblemException, CancelledException {
        MediaExtractor extractor = new MediaExtractor();
        MediaCodec codec = null;
        try (FileOutputStream file = new FileOutputStream(out)) {
            stream = file;
            extractor.setDataSource(c, source, null);
            MediaFormat format = null;
            for (int i = 0; i < extractor.getTrackCount() && format == null; i++) {
                MediaFormat f = extractor.getTrackFormat(i);
                String mime = f.getString(MediaFormat.KEY_MIME);
                if (mime == null || !mime.startsWith("audio/")) continue;
                extractor.selectTrack(i);
                format = f;
            }
            if (format == null) throw new ProblemException(SongProblem.UNREADABLE, "no audio track");
            long durationUs = format.containsKey(MediaFormat.KEY_DURATION) ? format.getLong(MediaFormat.KEY_DURATION) : 0;
            if (durationUs > tuning.maxSourceSeconds * 1_000_000) throw new ProblemException(SongProblem.LONG, durationUs + " us");
            codec = MediaCodec.createDecoderByType(format.getString(MediaFormat.KEY_MIME));
            codec.configure(format, null, null, 0);
            codec.start();
            pump(extractor, codec, durationUs);
        } catch (IOException | RuntimeException e) {   // (the codecs answer a file they cannot take with either)
            throw new ProblemException(SongProblem.UNREADABLE, e);
        } finally {
            if (codec != null) codec.release();
            extractor.release();
        }
        if (frames == 0) throw new ProblemException(SongProblem.UNREADABLE, "no samples");
        return new Decoded(frames, rate, SongPcm.channelsOut(channels));
    }

    private void pump(MediaExtractor extractor, MediaCodec codec, long durationUs) throws ProblemException, CancelledException {
        MediaCodec.BufferInfo info = new MediaCodec.BufferInfo();
        boolean read = false;
        // the time waited for a decoder that gives nothing, as the empty waits add up: a clock would go on while the phone
        // sleeps or Android freezes the app
        long waitedUs = 0;
        while (true) {
            if (cancel.get()) throw new CancelledException();
            if (!read) {
                int in = codec.dequeueInputBuffer(WAIT_US);
                if (in >= 0) {
                    ByteBuffer data = codec.getInputBuffer(in);
                    int n = data == null ? -1 : extractor.readSampleData(data, 0);
                    if (n < 0) {
                        codec.queueInputBuffer(in, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM);
                        read = true;
                    } else {
                        codec.queueInputBuffer(in, 0, n, extractor.getSampleTime(), 0);
                        extractor.advance();
                    }
                    waitedUs = 0;
                }
            }
            int at = codec.dequeueOutputBuffer(info, WAIT_US);
            if (at == MediaCodec.INFO_TRY_AGAIN_LATER) {
                waitedUs += WAIT_US;
            } else if (at == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                format(codec.getOutputFormat());
            } else if (at >= 0) {
                if (info.size > 0) {
                    if (rate == 0) format(codec.getOutputFormat());
                    ByteBuffer data = codec.getOutputBuffer(at);
                    if (data != null) {
                        data.position(info.offset);
                        data.limit(info.offset + info.size);
                        take(data);
                    }
                    if (durationUs > 0) progress.at((int) Math.max(0, Math.min(1000, info.presentationTimeUs * 1000 / durationUs)));
                }
                codec.releaseOutputBuffer(at, false);
                if ((info.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0) return;
                waitedUs = 0;
            }
            if (waitedUs > tuning.decoderStallMs * 1000) {
                throw new ProblemException(SongProblem.UNREADABLE, "the decoder gives nothing");
            }
        }
    }

    private void format(MediaFormat f) throws ProblemException {
        int r = f.getInteger(MediaFormat.KEY_SAMPLE_RATE), n = f.getInteger(MediaFormat.KEY_CHANNEL_COUNT);
        int e = f.containsKey(MediaFormat.KEY_PCM_ENCODING) ? f.getInteger(MediaFormat.KEY_PCM_ENCODING) : SongPcm.BITS_16;
        if (r <= 0 || n <= 0 || SongPcm.bytesOf(e) == 0) {
            throw new ProblemException(SongProblem.UNREADABLE, "rate " + r + ", channels " + n + ", encoding " + e);
        }
        // (the samples already written keep theirs: a file that changes half way has no one rate)
        if (frames > 0 && (r != rate || SongPcm.channelsOut(n) != SongPcm.channelsOut(channels))) {
            throw new ProblemException(SongProblem.UNREADABLE, "the audio changes from " + rate + " to " + r + " Hz");
        }
        rate = r;
        channels = n;
        encoding = e;
    }

    private void take(ByteBuffer data) throws ProblemException {
        data.order(ByteOrder.LITTLE_ENDIAN);
        int most = data.remaining() / (SongPcm.bytesOf(encoding) * channels) * 2 * SongPcm.channelsOut(channels);
        if (buffer.length < most) buffer = new byte[most];
        int n = SongPcm.convert(data, encoding, channels, buffer);
        sinceSpace -= n;
        if (sinceSpace < 0) {
            if (out.getParentFile().getUsableSpace() < tuning.freeMarginBytes) throw new ProblemException(SongProblem.SPACE, "margin");
            sinceSpace = SPACE_EVERY;
        }
        try {
            stream.write(buffer, 0, n);
        } catch (IOException e) {
            throw new ProblemException(SongProblem.SPACE, e);
        }
        frames += n / (2 * SongPcm.channelsOut(channels));
        if (frames > tuning.maxSourceSeconds * rate) throw new ProblemException(SongProblem.LONG, frames + " frames");
    }
}
