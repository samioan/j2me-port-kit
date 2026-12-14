// See soft_synth.h.
#include "soft_synth.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace j2mehost {

namespace {

constexpr int kVoices = 32;
constexpr float kPi = 3.14159265358979f;

// PolyBLEP: removes most of the aliasing of a naive saw or square edge.
float polyBlep(float t, float dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

enum Wave { Sine, Triangle, Saw, Square, Pulse25, Noise };

// How a melodic instrument family sounds: the oscillator, its envelope (seconds) and a low-pass.
struct Patch {
    Wave wave;
    float attack, decay, sustain, release;  // decay: seconds to fall to the sustain level (exponential)
    float bright;                            // low-pass cutoff as a multiple of the note's frequency (0: none)
    float gain;
};

Patch patchFor(int program) {
    switch (program / 8) {
        case 0: return {Triangle, 0.002f, 1.6f, 0.0f, 0.12f, 6.0f, 1.0f};    // piano
        case 1: return {Sine, 0.001f, 0.7f, 0.0f, 0.15f, 0.0f, 0.9f};        // chromatic percussion
        case 2: return {Square, 0.008f, 0.1f, 0.85f, 0.06f, 5.0f, 0.55f};   // organ
        case 3: return {Saw, 0.002f, 1.0f, 0.0f, 0.10f, 5.0f, 0.7f};        // guitar
        case 4: return {Triangle, 0.004f, 1.2f, 0.5f, 0.08f, 0.0f, 1.1f};   // bass
        case 5: case 6: return {Saw, 0.06f, 0.5f, 0.8f, 0.25f, 4.0f, 0.55f}; // strings, ensemble
        case 7: return {Saw, 0.02f, 0.3f, 0.75f, 0.10f, 6.0f, 0.6f};        // brass
        case 8: return {Square, 0.015f, 0.3f, 0.75f, 0.08f, 4.0f, 0.5f};    // reed
        case 9: return {Triangle, 0.02f, 0.3f, 0.8f, 0.10f, 0.0f, 0.9f};    // pipe
        case 10: return {program == 81 ? Saw : Square, 0.003f, 0.2f, 0.8f, 0.05f, 0.0f, 0.5f}; // synth lead
        case 11: return {Saw, 0.15f, 0.8f, 0.7f, 0.40f, 3.0f, 0.5f};        // synth pad
        case 12: return {Pulse25, 0.05f, 0.8f, 0.5f, 0.30f, 4.0f, 0.5f};    // synth effects
        case 13: return {Saw, 0.002f, 0.8f, 0.0f, 0.10f, 4.0f, 0.7f};       // ethnic (plucked)
        case 14: return {Sine, 0.001f, 0.4f, 0.0f, 0.10f, 0.0f, 1.0f};      // percussive
        default: return {Noise, 0.01f, 0.5f, 0.3f, 0.20f, 0.0f, 0.4f};      // sound effects
    }
}

// A General MIDI drum (channel 10) by note: a pitched body that sweeps down and/or noise.
struct Drum {
    float startHz, endHz, sweep;  // body pitch and how fast it falls (s)
    float tone, noise;            // mix
    float decay;                  // s
    bool highPass;                // cymbals and hats
};

Drum drumFor(int note) {
    switch (note) {
        case 35: case 36: return {160, 45, 0.05f, 1.0f, 0.05f, 0.30f, false};          // kick
        case 37: return {800, 600, 0.02f, 0.4f, 0.6f, 0.05f, true};                     // side stick
        case 38: case 40: return {220, 160, 0.04f, 0.45f, 0.75f, 0.18f, false};         // snare
        case 39: return {0, 0, 1, 0.0f, 1.0f, 0.14f, true};                              // clap
        case 42: case 44: return {0, 0, 1, 0.0f, 0.7f, 0.05f, true};                     // closed / pedal hat
        case 46: return {0, 0, 1, 0.0f, 0.7f, 0.30f, true};                              // open hat
        case 49: case 52: case 55: case 57: return {0, 0, 1, 0.0f, 0.8f, 1.10f, true};  // crash, china, splash
        case 51: case 53: case 59: return {0, 0, 1, 0.1f, 0.5f, 0.60f, true};           // ride
        case 41: case 43: case 45: case 47: case 48: case 50: {                          // toms, low to high
            const float hz = 90.0f + (note - 41) * 22.0f;
            return {hz * 1.5f, hz, 0.08f, 1.0f, 0.1f, 0.35f, false};
        }
        default: return {400, 300, 0.05f, 0.4f, 0.6f, 0.12f, false};
    }
}

struct Voice {
    bool active = false, held = false, sustained = false, drum = false;
    int channel = 0, note = 0;
    unsigned age = 0;
    // oscillator
    Wave wave = Sine;
    float phase = 0, hz = 0;
    // envelope
    Patch patch{};
    int stage = 0;         // 0 attack, 1 decay/sustain, 2 release
    float level = 0, velocity = 0;
    // drum
    Drum d{};
    float drumTime = 0;
    // filters and noise
    float lp = 0, hpIn = 0, hpOut = 0;
    std::uint32_t noise = 0x12345u;
};

struct Channel {
    int program = 0;
    int volume = 100, expression = 127, pan = 64;
    float bend = 0;        // semitones
    bool sustain = false;
};

float noteHz(float note) { return 440.0f * std::pow(2.0f, (note - 69.0f) / 12.0f); }

} // namespace

struct SoftSynth::Impl {
    mutable std::mutex mutex;
    int rate;
    float volume = 0.8f;
    float songGain = 1, waveGain = 1;   // the game's levels
    // song
    std::shared_ptr<const MidiSong> song;
    std::size_t next = 0;
    double ms = 0;
    int loopsLeft = 0;
    Channel channels[16];
    Voice voices[kVoices];
    unsigned ageCounter = 0;
    // wave
    std::vector<float> wave;    // interleaved stereo at waveRate
    double wavePos = 0, waveStep = 1;
    int waveLoops = 0;

    explicit Impl(int r) : rate(r) {}

    void resetChannels() {
        for (auto& c : channels) c = Channel();
        for (auto& v : voices) v.active = false;
    }

    void noteOn(int ch, int note, int vel) {
        Voice* slot = nullptr;
        for (auto& v : voices) if (!v.active) { slot = &v; break; }
        if (!slot) {  // steal the oldest released voice, else the oldest
            for (auto& v : voices) if (v.stage == 2 && (!slot || v.age < slot->age)) slot = &v;
            if (!slot) for (auto& v : voices) if (!slot || v.age < slot->age) slot = &v;
        }
        Voice& v = *slot;
        const std::uint32_t seed = v.noise;
        v = Voice();
        v.noise = seed ? seed * 1664525u + 1013904223u : 0x12345u;
        v.active = v.held = true;
        v.channel = ch;
        v.note = note;
        v.age = ++ageCounter;
        v.velocity = vel / 127.0f;
        v.drum = ch == 9;
        if (v.drum) {
            v.d = drumFor(note);
            v.level = 1;
            v.stage = 1;
        } else {
            v.patch = patchFor(channels[ch].program);
            v.wave = v.patch.wave;
        }
    }
    void noteOff(int ch, int note) {
        for (auto& v : voices) {
            if (!v.active || v.channel != ch || v.note != note || !v.held) continue;
            v.held = false;
            if (channels[ch].sustain) v.sustained = true;
            else if (!v.drum) v.stage = 2;
        }
    }
    void allOff(int ch, bool hard) {
        for (auto& v : voices) {
            if (!v.active || v.channel != ch) continue;
            if (hard) v.active = false;
            else { v.held = v.sustained = false; if (!v.drum) v.stage = 2; }
        }
    }

    void message(std::uint32_t msg) {
        const int status = msg & 0xff, ch = status & 15, a = (msg >> 8) & 0x7f, b = (msg >> 16) & 0x7f;
        Channel& c = channels[ch];
        switch (status & 0xf0) {
            case 0x80: noteOff(ch, a); break;
            case 0x90: if (b) noteOn(ch, a, b); else noteOff(ch, a); break;
            case 0xb0:
                switch (a) {
                    case 7: c.volume = b; break;
                    case 10: c.pan = b; break;
                    case 11: c.expression = b; break;
                    case 64:
                        c.sustain = b >= 64;
                        if (!c.sustain)
                            for (auto& v : voices)
                                if (v.active && v.channel == ch && v.sustained) { v.sustained = false; if (!v.drum) v.stage = 2; }
                        break;
                    case 120: allOff(ch, true); break;
                    case 121: c = Channel{c.program}; break;
                    case 123: allOff(ch, false); break;
                    default: break;
                }
                break;
            case 0xc0: c.program = a; break;
            case 0xe0: c.bend = ((a | (b << 7)) - 8192) / 8192.0f * 2.0f; break;
            default: break;
        }
    }

    float white(Voice& v) {
        v.noise ^= v.noise << 13;
        v.noise ^= v.noise >> 17;
        v.noise ^= v.noise << 5;
        return static_cast<float>(v.noise) / 2147483648.0f - 1.0f;
    }

    // One sample of a voice (mono), advancing it.
    float sample(Voice& v) {
        const float dtSec = 1.0f / rate;
        float out;
        if (v.drum) {
            const Drum& d = v.d;
            const float hz = d.endHz + (d.startHz - d.endHz) * std::exp(-v.drumTime / d.sweep);
            v.phase += hz * dtSec;
            v.phase -= std::floor(v.phase);
            float n = white(v);
            if (d.highPass) {  // one-pole high-pass: cymbals hiss
                const float y = 0.85f * (v.hpOut + n - v.hpIn);
                v.hpIn = n;
                v.hpOut = y;
                n = y * 1.6f;
            }
            out = d.tone * std::sin(2 * kPi * v.phase) + d.noise * n;
            v.level = std::exp(-v.drumTime / (d.decay * 0.35f));
            v.drumTime += dtSec;
            if (v.drumTime > d.decay * 2.5f) v.active = false;
            return out * v.level;
        }
        const Channel& c = channels[v.channel];
        const float hz = noteHz(v.note + c.bend);
        const float dt = std::min(0.45f, hz * dtSec);
        v.phase += dt;
        if (v.phase >= 1) v.phase -= 1;
        const float t = v.phase;
        switch (v.wave) {
            case Sine: out = std::sin(2 * kPi * t); break;
            case Triangle: out = 4.0f * std::fabs(t - 0.5f) - 1.0f; break;
            case Saw: out = 2 * t - 1 - polyBlep(t, dt); break;
            case Square: {
                float t2 = t + 0.5f;
                if (t2 >= 1) t2 -= 1;
                out = (t < 0.5f ? 1.0f : -1.0f) + polyBlep(t, dt) - polyBlep(t2, dt);
                break;
            }
            case Pulse25: {
                float t2 = t + 0.75f;
                if (t2 >= 1) t2 -= 1;
                out = (t < 0.25f ? 1.0f : -1.0f) + polyBlep(t, dt) - polyBlep(t2, dt);
                break;
            }
            default: out = white(v); break;
        }
        if (v.patch.bright > 0) {  // soften the buzz: a one-pole low-pass that follows the note
            const float cutoff = std::min(0.49f * rate, hz * v.patch.bright);
            const float k = 1.0f - std::exp(-2 * kPi * cutoff * dtSec);
            v.lp += (out - v.lp) * k;
            out = v.lp;
        }
        // envelope
        const Patch& p = v.patch;
        switch (v.stage) {
            case 0:
                v.level += dtSec / std::max(p.attack, 0.0005f);
                if (v.level >= 1) { v.level = 1; v.stage = 1; }
                break;
            case 1:
                v.level = p.sustain + (v.level - p.sustain) * std::exp(-dtSec / (p.decay * 0.35f));
                if (p.sustain <= 0 && v.level < 0.001f) v.active = false;
                break;
            default:
                v.level *= std::exp(-dtSec / (p.release * 0.35f));
                if (v.level < 0.001f) v.active = false;
                break;
        }
        return out * v.level * p.gain;
    }

    void renderVoices(float* out, int frames) {
        float gainL[16], gainR[16];
        for (int c = 0; c < 16; ++c) {
            const float vol = channels[c].volume / 127.0f, expr = channels[c].expression / 127.0f;
            const float g = vol * vol * expr * expr;
            const float pan = channels[c].pan / 127.0f;
            gainL[c] = g * std::sqrt(1 - pan) * 1.41421f * 0.5f;
            gainR[c] = g * std::sqrt(pan) * 1.41421f * 0.5f;
        }
        for (auto& v : voices) {
            if (!v.active) continue;
            const float vel = v.velocity * v.velocity;
            for (int i = 0; i < frames && v.active; ++i) {
                const float s = sample(v) * vel;
                out[2 * i] += s * gainL[v.channel];
                out[2 * i + 1] += s * gainR[v.channel];
            }
        }
    }

    void renderSong(float* out, int frames) {
        const double msPerFrame = 1000.0 / rate;
        int done = 0;
        while (done < frames) {
            if (song) {
                while (next < song->events.size() && song->events[next].ms <= ms) message(song->events[next++].msg);
                if (next >= song->events.size() && ms >= song->lengthMs) {
                    if (song->lengthMs >= 1 && (loopsLeft < 0 || --loopsLeft > 0)) {
                        next = 0;
                        ms = 0;
                        for (int c = 0; c < 16; ++c) allOff(c, false);
                        continue;
                    }
                    song.reset();
                    for (int c = 0; c < 16; ++c) allOff(c, false);
                }
            }
            int run = frames - done;
            if (song) {
                const double at = next < song->events.size() ? song->events[next].ms : song->lengthMs;
                const int until = static_cast<int>(std::ceil((at - ms) / msPerFrame));
                run = std::clamp(until, 1, run);
            }
            renderVoices(out + 2 * done, run);
            done += run;
            ms += run * msPerFrame;
        }
    }

    void renderWave(float* out, int frames) {
        const std::size_t n = wave.size() / 2;
        for (int i = 0; i < frames && !wave.empty(); ++i) {
            std::size_t p = static_cast<std::size_t>(wavePos);
            if (p + 1 >= n) {
                if (waveLoops < 0 || --waveLoops > 0) { wavePos = 0; p = 0; }
                else { wave.clear(); break; }
            }
            const float f = static_cast<float>(wavePos - p);
            out[2 * i] += (wave[2 * p] + (wave[2 * p + 2] - wave[2 * p]) * f) * waveGain;
            out[2 * i + 1] += (wave[2 * p + 1] + (wave[2 * p + 3] - wave[2 * p + 1]) * f) * waveGain;
            wavePos += waveStep;
        }
    }

    bool anyVoice() const {
        for (const auto& v : voices) if (v.active) return true;
        return false;
    }
};

SoftSynth::SoftSynth(int sampleRate) : impl_(std::make_unique<Impl>(sampleRate > 0 ? sampleRate : 44100)) {}
SoftSynth::~SoftSynth() = default;

void SoftSynth::play(std::shared_ptr<const MidiSong> song, int loops, double startMs, int gain) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->resetChannels();
    impl_->song = std::move(song);
    impl_->next = 0;
    impl_->ms = std::max(startMs, 0.0);
    impl_->songGain = std::clamp(gain, 0, 255) / 255.0f;
    if (impl_->song && startMs > 0) {
        std::vector<std::uint32_t> setup;
        impl_->next = seekMidi(*impl_->song, startMs, setup);
        for (std::uint32_t msg : setup) impl_->message(msg);
    }
    impl_->loopsLeft = loops == 0 ? 1 : loops;
}

bool SoftSynth::playWave(const std::vector<std::uint8_t>& data, int loops, std::string& error, int gain) {
    auto u16 = [&](std::size_t p) { return static_cast<unsigned>(data[p] | data[p + 1] << 8); };
    auto u32 = [&](std::size_t p) { return static_cast<std::uint32_t>(u16(p) | static_cast<std::uint32_t>(u16(p + 2)) << 16); };
    if (data.size() < 12 || std::memcmp(data.data(), "RIFF", 4) != 0 || std::memcmp(data.data() + 8, "WAVE", 4) != 0) {
        error = "not a WAV file";
        return false;
    }
    std::size_t p = 12, fmt = 0, body = 0, bodySize = 0;
    while (p + 8 <= data.size()) {
        const std::uint32_t size = u32(p + 4);
        if (std::memcmp(&data[p], "fmt ", 4) == 0 && size >= 16 && p + 8 + 16 <= data.size()) fmt = p + 8;
        if (std::memcmp(&data[p], "data", 4) == 0) { body = p + 8; bodySize = std::min<std::size_t>(size, data.size() - body); break; }
        p += 8 + static_cast<std::size_t>(size) + (size & 1);
    }
    if (!fmt || !body) { error = "unreadable WAV"; return false; }
    const unsigned format = u16(fmt), channels = u16(fmt + 2), bits = u16(fmt + 14);
    const std::uint32_t rate = u32(fmt + 4);
    if (format != 1 || (bits != 8 && bits != 16) || channels < 1 || channels > 2 || rate == 0) {
        error = "WAV format " + std::to_string(format) + ", " + std::to_string(bits) + " bit, " + std::to_string(channels) + " channels is not supported";
        return false;
    }
    const std::size_t bytesPerFrame = channels * bits / 8;
    const std::size_t frames = bodySize / bytesPerFrame;
    std::vector<float> pcm;
    pcm.reserve((frames + 1) * 2);
    for (std::size_t i = 0; i < frames; ++i) {
        float s[2];
        for (unsigned c = 0; c < channels; ++c) {
            const std::size_t at = body + i * bytesPerFrame + c * bits / 8;
            s[c] = bits == 16 ? static_cast<std::int16_t>(u16(at)) / 32768.0f : (data[at] - 128) / 128.0f;
        }
        pcm.push_back(s[0]);
        pcm.push_back(channels == 2 ? s[1] : s[0]);
    }
    pcm.push_back(0);  // a silent last frame for the interpolation
    pcm.push_back(0);
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->wave.swap(pcm);
    impl_->wavePos = 0;
    impl_->waveGain = std::clamp(gain, 0, 255) / 255.0f;
    impl_->waveStep = static_cast<double>(rate) / impl_->rate;
    impl_->waveLoops = loops == 0 ? 1 : loops;
    return true;
}

void SoftSynth::setSongGain(int gain) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->songGain = std::clamp(gain, 0, 255) / 255.0f;
}

void SoftSynth::setWaveGain(int gain) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->waveGain = std::clamp(gain, 0, 255) / 255.0f;
}

void SoftSynth::stop() {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->song.reset();
    impl_->wave.clear();
    for (int c = 0; c < 16; ++c) impl_->allOff(c, false);  // released notes fade instead of clicking
}

void SoftSynth::stopSong() {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->song.reset();
    for (int c = 0; c < 16; ++c) impl_->allOff(c, false);
}

void SoftSynth::stopWave() {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->wave.clear();
}

bool SoftSynth::playing() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->song != nullptr || !impl_->wave.empty();
}

bool SoftSynth::songPlaying() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->song != nullptr;
}

bool SoftSynth::wavePlaying() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return !impl_->wave.empty();
}

void SoftSynth::setVolume(int volume) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->volume = std::clamp(volume, 0, 100) / 100.0f;
}

void SoftSynth::render(float* stereo, int frames) {
    std::fill(stereo, stereo + 2 * frames, 0.0f);
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->song || impl_->anyVoice()) impl_->renderSong(stereo, frames);
    if (impl_->songGain != 1) for (int i = 0; i < 2 * frames; ++i) stereo[i] *= impl_->songGain;
    if (!impl_->wave.empty()) impl_->renderWave(stereo, frames);
    const float master = impl_->volume * impl_->volume * 0.6f;
    for (int i = 0; i < 2 * frames; ++i) {
        const float x = stereo[i] * master;
        stereo[i] = std::clamp(x * 1.5f / (1.0f + std::fabs(x) * 0.5f), -1.0f, 1.0f);  // soft knee, no hard clicks
    }
}

} // namespace j2mehost
