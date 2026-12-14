// Music: Standard MIDI File and Nokia ringing tone parsing for every host, and for the Windows host a
// small sequencer on its own thread, sending to the system MIDI synthesizer (midiOut). It replaces
// MCI, whose synchronous open of every track stalled the game each time music started, looped or a
// jingle interrupted it.
//
// Tracks play as the game mixed them; the user's volume and the game's own level for the sound (its
// VolumeControl) scale their channel volumes (CC7).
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

// Starting a song at startMs: the index of the first event to play, and in `setup` the messages that
// put the channels in the state the song has there (programs, controllers, pitch bend; no notes).
// Songs that hold several sounds are cut where the next one's first notes are, and the tempo map's
// rounding can put those a fraction of a millisecond early, so events up to 1 ms before count as in.
std::size_t seekMidi(const MidiSong& song, double startMs, std::vector<std::uint32_t>& setup);

// The Windows player (midiOut). Android plays writeMidiFile's output with MediaPlayer; the SDL host
// renders songs with host/soft_synth.h.
class MidiPlayer {
public:
    MidiPlayer();
    ~MidiPlayer();
    MidiPlayer(const MidiPlayer&) = delete;
    MidiPlayer& operator=(const MidiPlayer&) = delete;
    // loops: -1 forever, otherwise the number of plays. startMs: where the first play begins
    // (repeats play the whole song). gain: the game's level for it, 0..255 (amplitude). Never blocks
    // on the device.
    void play(std::shared_ptr<const MidiSong> song, int loops, double startMs = 0, int gain = 255);
    void setGain(int gain);   // of the song currently playing
    // Holds the song where it is, silent, and goes on from there.
    void setPaused(bool paused);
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
