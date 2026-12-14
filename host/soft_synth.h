// Music and sounds for hosts without a system MIDI synthesizer (the SDL host: Linux, macOS, PS Vita):
// a small General MIDI software synthesizer that plays runtime/host_midi.h's MidiSong (Standard MIDI
// Files and Nokia ringing tones, already parsed), and 8/16-bit PCM WAV, mixed into float stereo.
//
// One song and one WAV, mixed: starting a song replaces the song, a WAV the WAV (the host decides
// whether one should stop the other: runtime/midp.h's audio channels).
// Every instrument family has a simple voice (band-limited saw/square, triangle, sine, plucked and
// decaying shapes); channel 10 is synthesized drums. Phone music was written for buzzers and tiny
// wavetable chips, so this is close to what the handsets played.
//
// Thread safety: render() runs on the audio thread, everything else on the game's threads; an
// internal mutex covers both.
#pragma once
#include "host_midi.h"

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace j2mehost {

class SoftSynth {
public:
    explicit SoftSynth(int sampleRate);
    ~SoftSynth();
    SoftSynth(const SoftSynth&) = delete;
    SoftSynth& operator=(const SoftSynth&) = delete;

    // loops: -1 forever, otherwise the number of plays. startMs: where the first play begins (repeats
    // play the whole song). gain: the game's level for the sound, 0..255 (amplitude).
    void play(std::shared_ptr<const MidiSong> song, int loops, double startMs = 0, int gain = 255);
    // A RIFF WAVE file (PCM 8 or 16 bit, mono or stereo, any rate). False if it cannot be read.
    bool playWave(const std::vector<std::uint8_t>& wav, int loops, std::string& error, int gain = 255);
    void setSongGain(int gain);
    void setWaveGain(int gain);
    void stop();               // both
    void stopSong();
    void stopWave();
    bool playing() const;      // either
    bool songPlaying() const;
    bool wavePlaying() const;
    void setVolume(int volume);   // 0..100

    // Adds nothing, writes frames * 2 interleaved samples (-1..1).
    void render(float* stereo, int frames);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace j2mehost
