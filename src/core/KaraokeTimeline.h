#pragma once

#include <string>
#include <vector>

#include "MidiFile.h"

namespace sint {

struct KaraokeEvent {
    long long tick = 0;
    int kind = 0;  // 0=Note On, 1=Note Off, 2=CC, 3=Program Change
    int channel = 0;
    int data1 = 0;
    int data2 = 0;
};

struct KaraokeSyllable {
    std::string text;
    long long startTick = 0;
    long long endTick = 0;
};

struct KaraokeLine {
    long long startTick = 0;
    long long endTick = 0;
    std::vector<KaraokeSyllable> syllables;
};

// Timeline non-UI di un file MIDI/Karaoke: eventi ordinati e tempi delle
// sillabe. Usata dal tab "Lettore Karaoke" e testabile senza Qt/audio.
class KaraokeTimeline {
public:
    bool load(const ParsedMidi& midi);
    void clear();

    const std::vector<KaraokeEvent>& events() const { return events_; }
    const std::vector<KaraokeLine>& lines() const { return lines_; }
    long long durationTicks() const { return lastTick_; }
    int ticksPerQuarter() const { return ticksPerQuarter_; }
    bool empty() const { return events_.empty(); }

    double secondsPerTickAt(long long tick) const;
    long long advanceTicks(long long fromTick, double seconds, double speed) const;
    void barBeatAt(long long tick, int* bar, int* beat) const;
    long long tickForBarBeat(int bar, int beat) const;
    int tempoBpmAt(long long tick) const;

private:
    std::vector<KaraokeEvent> events_;
    std::vector<KaraokeLine> lines_;
    std::vector<MidiTempoChange> tempos_;
    std::vector<MidiTimeSignature> timeSignatures_;
    long long lastTick_ = 0;
    int ticksPerQuarter_ = 480;
};

}  // namespace sint
