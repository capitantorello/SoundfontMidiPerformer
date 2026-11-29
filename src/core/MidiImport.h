#pragma once

#include <array>
#include <string>
#include <vector>

#include "Types.h"

namespace sint {

struct MidiSectionInfo {
    std::string name;
    long long startTick = 0;
    long long endTick = 0;
    std::vector<std::string> texts;
    std::vector<long long> textStartTicks;  // parallelo a texts
    std::vector<long long> textEndTicks;    // parallelo a texts
    std::vector<std::string> chords;
    std::vector<long long> chordTicks;      // parallelo a chords, -1 se calcolato
};

// Risultato della sola analisi: non scrive file, così è testabile in isolation.
struct MidiImportResult {
    std::string title;
    std::vector<MidiSectionInfo> sections;  // già fuse fino al limite richiesto
    std::string scoreText;                   // TXT UTF-8: solo testi e accordi allineati sopra le parole
    std::array<Scene, kScenes> scenes;
    int sceneCount = 0;
    int linesPerPage = 32;
    int charsPerLine = 100;
};

// Analizza un SMF (format 0/1) e produce sezioni, spartito TXT e snapshot scena.
// Non riproduce il MIDI: l'app resta un expander, non un sequencer.
bool importMidiFile(const std::string& path, int maxScenes, MidiImportResult* out,
                    std::string* error);

// Come importMidiFile, ma crea anche il file TXT in %APPDATA% e restituisce una
// Registration pronta da aggiungere alle impostazioni.
bool createRegistrationFromMidi(const std::string& path, int maxScenes, Registration* out,
                                std::string* error);

}  // namespace sint
