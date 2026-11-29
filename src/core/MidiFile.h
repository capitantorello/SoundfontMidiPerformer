#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace sint {

struct MidiNote {
    long long startTick = 0;
    long long endTick = 0;
    int channel = 0;   // 0..15
    int note = 0;      // 0..127
    int velocity = 0;  // 1..127
};

struct MidiMetaText {
    long long tick = 0;
    int type = 1;  // 1=testo, 3=nome traccia, 5=lyrics, 6=marker, 7=cue
    std::string text;
};

struct MidiProgramChange {
    long long tick = 0;
    int channel = 0;
    int program = 0;  // 0..127
};

struct MidiControlChange {
    long long tick = 0;
    int channel = 0;
    int cc = 0;
    int value = 0;
};

struct ParsedMidi {
    int format = 0;
    int ticksPerQuarter = 480;
    long long lastTick = 0;
    bool karaoke = false;  // true per i file .kar (SMF con testi karaoke)
    std::string title;
    std::vector<MidiNote> notes;
    std::vector<MidiMetaText> texts;
    std::vector<MidiProgramChange> programs;
    std::vector<MidiControlChange> controls;
};

// Parser SMF format 0/1/2: supporta running status, note on vel=0 come note off,
// meta event di testo/marker/lyrics e program/control change. I file .kar sono
// SMF con testi karaoke e vengono riconosciuti dall'estensione. Nessuna
// dipendenza esterna: il file viene letto una volta e i dati restano in memoria.
bool parseMidiFile(const std::string& path, ParsedMidi* out, std::string* error);

}  // namespace sint
