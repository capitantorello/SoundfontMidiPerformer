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

struct MidiTempoChange {
    long long tick = 0;
    int microsPerQuarter = 500000;
};

struct MidiTimeSignature {
    long long tick = 0;
    int numerator = 4;
    int denominator = 4;
};

struct ParsedMidi {
    int format = 0;
    int ticksPerQuarter = 480;
    long long lastTick = 0;
    bool karaoke = false;  // true se il file è .kar oppure contiene testi karaoke
    std::string title;
    std::vector<MidiNote> notes;
    std::vector<MidiMetaText> texts;
    std::vector<MidiProgramChange> programs;
    std::vector<MidiControlChange> controls;
    std::vector<MidiTempoChange> tempos;
    std::vector<MidiTimeSignature> timeSignatures;
};

// Riconosce un meta event di testo contenente parole karaoke: type 5, oppure
// type 1 con il separatore '/' tipico dei .kar storici. Esclude gli accordi
// scritti con slash (per esempio "C / G"), così un .mid normale non diventa
// karaoke solo perché contiene un accordo alternato.
bool isKaraokeLyricText(const MidiMetaText& text);

// Parser SMF format 0/1/2: supporta running status, note on vel=0 come note off,
// meta event di testo/marker/lyrics e program/control change. I testi karaoke
// vengono rilevati dal contenuto (anche nei .mid) o dall'estensione .kar.
// Nessuna dipendenza esterna: il file viene letto una volta e i dati restano in memoria.
bool parseMidiFile(const std::string& path, ParsedMidi* out, std::string* error);

}  // namespace sint
