// Music: Standard MIDI File and Nokia ringing tone parsing for every host, and for the Windows host a
// small sequencer on its own thread, sending to the system MIDI synthesizer (midiOut). It replaces
// MCI, whose synchronous open of every track stalled the game each time music started, looped or a
// jingle interrupted it.
//
// Tracks play as the game mixed them; only the user's volume scales their channel volumes (CC7).
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace j2mehost {

struct MidiSong {
    struct Event {
        double ms;            // from the start of the song
        std::uint32_t msg;    // packed short message: status | data1 << 8 | data2 << 16
    };
    std::vector<Event> events;
    double lengthMs = 0;      // end of the longest track
};

// Parses a format 0/1 SMF. Returns false for anything that is not one.
bool parseMidi(const std::vector<std::uint8_t>& data, MidiSong& out, std::string& error);

// Converts a Nokia Smart Messaging ringing tone (com.nokia.mid.sound.Sound FORMAT_TONE: patterns of
// notes with scale, style, tempo and volume instructions) to MIDI events on a square-wave lead, the
// closest General MIDI voice to the phones' buzzer.
bool parseNokiaTone(const std::vector<std::uint8_t>& data, MidiSong& out, std::string& error);

// A song as a format 0 Standard MIDI File (a tick is a millisecond), for players that take files
// (Android's MediaPlayer).
std::vector<std::uint8_t> writeMidiFile(const MidiSong& song);

// The Windows player (midiOut). Android plays writeMidiFile's output with MediaPlayer; the SDL host
// renders songs with host/soft_synth.h.
class MidiPlayer {
public:
    MidiPlayer();
    ~MidiPlayer();
    MidiPlayer(const MidiPlayer&) = delete;
    MidiPlayer& operator=(const MidiPlayer&) = delete;
    // loops: -1 forever, otherwise the number of plays. Never blocks on the device.
    void play(std::shared_ptr<const MidiSong> song, int loops);
    void stop();
    bool playing() const;
    // volume 0..100 (amplitude), applied to the song currently playing as well.
    void setVolume(int volume);
    // Messages for the host log, collected from the player thread.
    std::vector<std::string> takeLog();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace j2mehost
