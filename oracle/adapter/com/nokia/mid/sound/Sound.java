package com.nokia.mid.sound;

/**
 * Oracle-only Nokia Sound sharing the audio channels with Player, like the native engine (midp.h):
 * one channel, or with oracle.audio "mixed" (port.json) sampled audio on a channel of its own beside
 * the music. A channel plays until stopped or replaced, as engine_check's.
 */
public class Sound {
    public static final int FORMAT_TONE = 1, FORMAT_WAV = 5, SOUND_PLAYING = 0, SOUND_STOPPED = 1, SOUND_UNINITIALIZED = 3;
    public static final boolean mixed = "mixed".equals(System.getProperty("oracle.audio"));
    public static final Object[] channelOwner = new Object[2];
    public static final boolean[] channelPlaying = new boolean[2];
    /** The channel a source plays on: 1 (effects) for WAV when mixed, else 0 (music). */
    public static int channelOf(boolean wave) { return mixed && wave ? 1 : 0; }
    byte[] data;
    boolean started;
    int type = FORMAT_TONE;
    int channel;
    int gain = 255;
    public Sound(byte[] d, int type) { init(d, type); }
    public Sound(int freq, long duration) { init(freq, duration); }
    public void init(byte[] d, int type) { if (d == null) throw new NullPointerException(); data = d; this.type = type; }
    public void init(int freq, long duration) { data = new byte[0]; type = FORMAT_TONE; }
    public void play(int loops) {
        if (data.length == 0) return;
        channel = channelOf(type == FORMAT_WAV);
        channelOwner[channel] = this;
        channelPlaying[channel] = true;
        started = true;
    }
    public void stop() {
        if (started && channelOwner[channel] == this) channelPlaying[channel] = false;
        started = false;
    }
    public void resume() {}
    public void release() { stop(); }
    public int getState() {
        if (data.length == 0) return SOUND_UNINITIALIZED;
        if (started && (channelOwner[channel] != this || !channelPlaying[channel])) started = false;
        return started ? SOUND_PLAYING : SOUND_STOPPED;
    }
    public void setGain(int g) { gain = Math.max(0, Math.min(255, g)); }
    public int getGain() { return gain; }
    public static int getConcurrentSoundCount(int type) { return 1; }
    public static int[] getSupportedFormats() { return new int[]{FORMAT_TONE, FORMAT_WAV}; }
}
