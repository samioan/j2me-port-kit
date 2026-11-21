// Music and sounds for hosts without a system MIDI synthesizer (the SDL host: Linux, macOS, PS Vita):
// a small General MIDI software synthesizer that plays runtime/host_midi.h's MidiSong (Standard MIDI
// Files and Nokia ringing tones, already parsed), and 8/16-bit PCM WAV, mixed into float stereo.
//
// One sound at a time, like the Windows host: starting a song or a WAV stops what was playing.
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

    // loops: -1 forever, otherwise the number of plays.
    void play(std::shared_ptr<const MidiSong> song, int loops);
    // A RIFF WAVE file (PCM 8 or 16 bit, mono or stereo, any rate). False if it cannot be read.
    bool playWave(const std::vector<std::uint8_t>& wav, int loops, std::string& error);
    void stop();
    bool playing() const;
    void setVolume(int volume);   // 0..100

    // Adds nothing, writes frames * 2 interleaved samples (-1..1).
    void render(float* stereo, int frames);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace j2mehost
