package javax.microedition.media;

import com.nokia.mid.sound.Sound;
import javax.microedition.media.control.VolumeControl;

/**
 * Oracle-only Player: plays on its audio channel until stopped or replaced, like engine_check (the
 * channels are com.nokia.mid.sound.Sound's: one, or music and effects with oracle.audio "mixed").
 */
final class PlayerImpl implements Player {
    int state = UNREALIZED;
    final boolean wave;
    int channel;
    final VolumeControl volume = new javax.microedition.media.control.VolumeControlImpl();
    PlayerImpl(boolean wave) { this.wave = wave; }
    public void realize() { if (state < REALIZED) state = REALIZED; }
    public void prefetch() { if (state < PREFETCHED) state = PREFETCHED; }
    public void setLoopCount(int n) {}
    public void start() {
        if (state == CLOSED) throw new IllegalStateException();
        channel = Sound.channelOf(wave);
        Sound.channelOwner[channel] = this;
        Sound.channelPlaying[channel] = true;
        state = STARTED;
    }
    public void stop() {
        if (state == STARTED) {
            if (Sound.channelOwner[channel] == this) Sound.channelPlaying[channel] = false;
            state = PREFETCHED;
        }
    }
    public void deallocate() { if (state == STARTED) stop(); if (state == PREFETCHED) state = REALIZED; }
    public void close() {
        if (state == STARTED && Sound.channelOwner[channel] == this) Sound.channelPlaying[channel] = false;
        state = CLOSED;
    }
    public int getState() {
        if (state == STARTED && (Sound.channelOwner[channel] != this || !Sound.channelPlaying[channel])) state = PREFETCHED;
        return state;
    }
    public long setMediaTime(long t) { return t; }
    public long getMediaTime() { return 0; }
    public long getDuration() { return -1; }
    public String getContentType() { return wave ? "audio/x-wav" : "audio/midi"; }
    public Control getControl(String name) { return name != null && name.indexOf("VolumeControl") >= 0 ? volume : null; }
    public Control[] getControls() { return new Control[]{volume}; }
    public void addPlayerListener(PlayerListener l) {}
    public void removePlayerListener(PlayerListener l) {}
}
