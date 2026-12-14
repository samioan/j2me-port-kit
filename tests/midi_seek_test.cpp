// Headless check of starting a MIDI song part of the way in (games that keep every sound in one file
// and seek with Player.setMediaTime): no device, no game data.
#include "host_midi.h"

#include <cstdio>

using namespace j2mehost;

static int g_failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++g_failures;                                                        \
        }                                                                        \
    } while (0)

int main() {
    // Two sounds in one song; the second is meant to be at 1000 ms and is a rounding error early.
    MidiSong song;
    song.events = {
        {0, 0x05c0},            // channel 0: program 5
        {0, 0x4607b0},          // channel 0: volume 70
        {0, 0x643c90},          // note on: first sound
        {100, 0x1000e0},        // two bends: only the last counts
        {200, 0x4000e0},
        {300, 0x3c80},
        {999.985, 0x09c0},      // second sound: program 9, note on
        {999.985, 0x644090},
        {1200, 0x4080},
    };
    song.lengthMs = 1300;
    std::vector<std::uint32_t> setup;

    CHECK(seekMidi(song, 0, setup) == 0);
    CHECK(setup.empty());

    CHECK(seekMidi(song, 1000, setup) == 6);   // its first events play, rounding and all
    CHECK((setup == std::vector<std::uint32_t>{0x05c0, 0x4607b0, 0x4000e0}));   // state, and no notes

    CHECK(seekMidi(song, 1100, setup) == 8);
    CHECK(setup.size() == 4 && setup[2] == 0x09c0);
    CHECK(seekMidi(song, 5000, setup) == song.events.size());

    if (g_failures) return 1;
    std::printf("midi seek: ok\n");
    return 0;
}
