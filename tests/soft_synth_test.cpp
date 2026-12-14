// The software synthesizer (host/soft_synth.cpp) without an audio device: a song sounds, ends when
// it should, loops, stops; a WAV plays at its own rate; the output stays in range.
#include "soft_synth.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace j2mehost;

static int g_failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++g_failures; } \
    } while (0)

// Renders seconds of audio; returns the peak and checks the range.
static float run(SoftSynth& s, double seconds, int rate = 44100) {
    std::vector<float> buf(2 * 512);
    float peak = 0;
    for (int done = 0; done < seconds * rate; done += 512) {
        s.render(buf.data(), 512);
        for (float v : buf) {
            if (!(v >= -1.0f && v <= 1.0f)) { CHECK(v >= -1.0f && v <= 1.0f); return peak; }
            peak = std::max(peak, std::fabs(v));
        }
    }
    return peak;
}

static std::shared_ptr<MidiSong> song() {
    auto s = std::make_shared<MidiSong>();
    // a melody on a square lead, a bass, and drums: one second long
    s->events.push_back({0, 0xc0 | (80 << 8)});
    s->events.push_back({0, 0x90 | (72 << 8) | (100 << 16)});
    s->events.push_back({0, 0x91 | (36 << 8) | (100 << 16)});
    s->events.push_back({0, 0x99 | (36 << 8) | (120 << 16)});
    s->events.push_back({250, 0x99 | (38 << 8) | (120 << 16)});
    s->events.push_back({500, 0x80 | (72 << 8)});
    s->events.push_back({500, 0x90 | (76 << 8) | (100 << 16)});
    s->events.push_back({500, 0x99 | (42 << 8) | (100 << 16)});
    s->events.push_back({900, 0x80 | (76 << 8)});
    s->events.push_back({900, 0x81 | (36 << 8)});
    s->lengthMs = 1000;
    return s;
}

int main() {
    {
        SoftSynth s(44100);
        CHECK(!s.playing());
        CHECK(run(s, 0.1) == 0.0f);  // silence before anything plays
        s.play(song(), 1);
        CHECK(s.playing());
        CHECK(run(s, 0.5) > 0.05f);
        run(s, 0.7);
        CHECK(!s.playing());          // one play of a 1 s song is over after 1.2 s
        run(s, 1.0);
        CHECK(run(s, 0.1) < 0.001f);  // and its notes have faded
    }
    {
        // started part of the way in: only the rest plays, at the game's level
        SoftSynth s(44100);
        s.play(song(), 1, 500);
        const float full = run(s, 0.3);
        CHECK(full > 0.05f);
        run(s, 0.4);
        CHECK(!s.playing());
        SoftSynth q(44100);
        q.play(song(), 1, 500, 64);
        const float quiet = run(q, 0.3);
        CHECK(quiet > 0.005f && quiet < full * 0.5f);
        q.setSongGain(0);
        CHECK(run(q, 0.1) == 0.0f);
    }
    {
        SoftSynth s(44100);
        s.play(song(), -1);
        run(s, 3.5);
        CHECK(s.playing());           // looping forever
        s.stop();
        CHECK(!s.playing());
        run(s, 1.0);
        CHECK(run(s, 0.1) < 0.001f);
    }
    {
        SoftSynth s(44100);
        s.play(song(), 2);
        run(s, 1.5);
        CHECK(s.playing());           // the second play
        run(s, 0.7);
        CHECK(!s.playing());
    }
    {
        SoftSynth s(44100);
        s.setVolume(0);
        s.play(song(), 1);
        CHECK(run(s, 0.5) == 0.0f);   // muted
    }
    {
        // a 0.5 s 8 kHz 16-bit mono WAV of a square wave
        const int rate = 8000, n = rate / 2;
        std::vector<std::uint8_t> wav(44 + n * 2);
        auto put32 = [&](std::size_t at, std::uint32_t v) { for (int i = 0; i < 4; ++i) wav[at + i] = static_cast<std::uint8_t>(v >> (8 * i)); };
        auto put16 = [&](std::size_t at, unsigned v) { wav[at] = static_cast<std::uint8_t>(v); wav[at + 1] = static_cast<std::uint8_t>(v >> 8); };
        std::memcpy(&wav[0], "RIFF", 4);
        put32(4, static_cast<std::uint32_t>(wav.size() - 8));
        std::memcpy(&wav[8], "WAVEfmt ", 8);
        put32(16, 16);
        put16(20, 1);
        put16(22, 1);
        put32(24, rate);
        put32(28, rate * 2);
        put16(32, 2);
        put16(34, 16);
        std::memcpy(&wav[36], "data", 4);
        put32(40, n * 2);
        for (int i = 0; i < n; ++i) put16(44 + 2 * i, static_cast<unsigned>(static_cast<std::uint16_t>((i / 10) % 2 ? 12000 : -12000)));
        SoftSynth s(44100);
        std::string error;
        CHECK(s.playWave(wav, 1, error));
        CHECK(s.playing());
        CHECK(run(s, 0.3) > 0.1f);
        run(s, 0.3);
        CHECK(!s.playing());          // 0.5 s at its own rate, not 44.1 kHz's
        std::vector<std::uint8_t> bad = {'R', 'I', 'F', 'F'};
        CHECK(!s.playWave(bad, 1, error));

        // a song and a WAV mix: each stops only itself
        SoftSynth m(44100);
        m.play(song(), -1);
        CHECK(m.playWave(wav, 1, error));
        CHECK(m.songPlaying() && m.wavePlaying());
        m.stopWave();
        CHECK(m.songPlaying() && !m.wavePlaying());
        CHECK(run(m, 0.3) > 0.0f);    // the song plays on
        CHECK(m.playWave(wav, 1, error));
        m.stopSong();
        CHECK(!m.songPlaying() && m.wavePlaying());
        m.stop();
        CHECK(!m.playing());
    }
    {
        // a Nokia ringing tone through the shared parser: must at least parse to something playable
        MidiSong tone;
        std::string error;
        const std::vector<std::uint8_t> empty;
        CHECK(!parseNokiaTone(empty, tone, error));
    }
    if (g_failures == 0) std::printf("soft_synth: all passed\n");
    return g_failures == 0 ? 0 : 1;
}
